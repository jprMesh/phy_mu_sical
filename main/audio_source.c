#include "audio_source.h"
#include "sd_card.h"
#include <stdio.h>
#include <string.h>
#include "esp_log.h"
#include "freertos/ringbuf.h"

#define READAHEAD_BUF_SIZE  (4 * 1024)
#define READAHEAD_CHUNK     (1 * 1024)

static const char *TAG = "AUDIO_SOURCE";

// ---- internal state ----
typedef enum {
    FORMAT_NONE,
    FORMAT_WAV,
    FORMAT_MP3,
} audio_format_t;

static FILE          *s_file   = NULL;
static audio_format_t s_format = FORMAT_NONE;
static uint32_t       s_data_offset = 0;  // WAV: byte offset of PCM data start

// ---- WAV internals ----

typedef struct {
    uint32_t sample_rate;
    uint16_t bits_per_sample;
    uint16_t num_channels;
    uint32_t data_offset;
    uint32_t data_size;
} wav_info_t;

static RingbufHandle_t s_ringbuf = NULL;
static TaskHandle_t    s_readahead_task = NULL;
static bool            s_eof = false;

static void readahead_task(void *arg)
{
    uint8_t chunk[READAHEAD_CHUNK];
    while (true) {
        if (!audio_source_is_open() || s_eof) {
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }
        size_t n = fread(chunk, 1, READAHEAD_CHUNK, s_file);
        if (n > 0) {
            // blocks if ring buffer is full — that's fine, 
            // we just wait until the BT side drains some
            xRingbufferSend(s_ringbuf, chunk, n, portMAX_DELAY);
        }
        if (n < READAHEAD_CHUNK) {
            s_eof = true;  // app_state will handle track advance via callback
        }
    }
}

static bool wav_parse_header(FILE *f, wav_info_t *info)
{
    char chunk_id[5] = {0};
    uint32_t chunk_size;

    fread(chunk_id, 1, 4, f);
    if (strncmp(chunk_id, "RIFF", 4) != 0) { ESP_LOGE(TAG, "Not a RIFF file"); return false; }
    fseek(f, 4, SEEK_CUR);
    fread(chunk_id, 1, 4, f);
    if (strncmp(chunk_id, "WAVE", 4) != 0) { ESP_LOGE(TAG, "Not a WAVE file"); return false; }

    bool found_fmt = false, found_data = false;
    while (!feof(f) && !(found_fmt && found_data)) {
        if (fread(chunk_id, 1, 4, f) != 4) break;
        if (fread(&chunk_size, 4, 1, f) != 1) break;

        if (strncmp(chunk_id, "fmt ", 4) == 0) {
            uint16_t audio_format, num_channels, block_align, bits_per_sample;
            uint32_t sample_rate, byte_rate;
            fread(&audio_format,    2, 1, f);
            fread(&num_channels,    2, 1, f);
            fread(&sample_rate,     4, 1, f);
            fread(&byte_rate,       4, 1, f);
            fread(&block_align,     2, 1, f);
            fread(&bits_per_sample, 2, 1, f);
            info->sample_rate     = sample_rate;
            info->num_channels    = num_channels;
            info->bits_per_sample = bits_per_sample;
            if (chunk_size > 16) fseek(f, chunk_size - 16, SEEK_CUR);
            found_fmt = true;
        } else if (strncmp(chunk_id, "data", 4) == 0) {
            info->data_offset = ftell(f);
            info->data_size   = chunk_size;
            found_data = true;
        } else {
            fseek(f, chunk_size, SEEK_CUR);
        }
    }
    return found_fmt && found_data;
}

static esp_err_t wav_open(const char *path)
{
    s_file = fopen(path, "rb");
    if (s_file == NULL) {
        ESP_LOGE(TAG, "fopen failed: %s", path);
        return ESP_FAIL;
    }

    wav_info_t info;
    if (!wav_parse_header(s_file, &info)) {
        ESP_LOGE(TAG, "WAV parse failed: %s", path);
        fclose(s_file);
        s_file = NULL;
        return ESP_FAIL;
    }

    s_data_offset = info.data_offset;
    // file is already positioned at data_offset after parsing
    ESP_LOGI(TAG, "WAV: %"PRIu32" Hz, %u ch, %u bit, %"PRIu32" bytes PCM",
             info.sample_rate, info.num_channels,
             info.bits_per_sample, info.data_size);
    return ESP_OK;
}

static int32_t wav_read(uint8_t *data, int32_t len)
{
    if (s_eof && xRingbufferGetMaxItemSize(s_ringbuf) == 0) {
        return 0;  // truly empty + EOF
    }
    size_t received = 0;
    uint8_t *item = xRingbufferReceiveUpTo(s_ringbuf, &received, 
                                            pdMS_TO_TICKS(5), len);
    if (item == NULL) {
        // buffer momentarily dry but not EOF — return silence
        memset(data, 0, len);
        return len;
    }
    memcpy(data, item, received);
    vRingbufferReturnItem(s_ringbuf, item);
    return (int32_t)received;
}

// ---- MP3 stub ----

static esp_err_t mp3_open(const char *path)
{
    ESP_LOGW(TAG, "MP3 not yet supported: %s", path);
    return ESP_ERR_NOT_SUPPORTED;
}

static int32_t mp3_read(uint8_t *data, int32_t len)
{
    return 0;
}

// ---- extension detection ----

static const char *get_extension(const char *filename)
{
    const char *dot = strrchr(filename, '.');
    return (dot && dot != filename) ? dot + 1 : "";
}

// ---- public API ----

esp_err_t audio_source_open(const char *filename)
{
    audio_source_close();

    char path[128];
    snprintf(path, sizeof(path), "%s/%s", SD_MOUNT_POINT, filename);
    const char *ext = get_extension(filename);

    s_eof = false;
    ESP_LOGI(TAG, "Free heap before ringbuf: %lu", esp_get_free_heap_size());
    s_ringbuf = xRingbufferCreate(READAHEAD_BUF_SIZE, RINGBUF_TYPE_BYTEBUF);
    xTaskCreate(readahead_task, "readahead", 4096, NULL, 5, &s_readahead_task);

    if (strcasecmp(ext, "wav") == 0) {
        esp_err_t ret = wav_open(path);
        if (ret == ESP_OK) s_format = FORMAT_WAV;
        return ret;
    } else if (strcasecmp(ext, "mp3") == 0) {
        esp_err_t ret = mp3_open(path);
        if (ret == ESP_OK) s_format = FORMAT_MP3;
        return ret;
    }

    ESP_LOGE(TAG, "Unsupported format: .%s (%s)", ext, filename);
    return ESP_ERR_NOT_SUPPORTED;
}

void audio_source_close(void)
{
    if (s_file != NULL) {
        fclose(s_file);
        s_file = NULL;
    }
    s_format      = FORMAT_NONE;
    s_data_offset = 0;
    if (s_readahead_task) {
        vTaskDelete(s_readahead_task);
        s_readahead_task = NULL;
    }
    if (s_ringbuf) {
        vRingbufferDelete(s_ringbuf);
        s_ringbuf = NULL;
    }
}

bool audio_source_is_open(void)
{
    return s_file != NULL && s_format != FORMAT_NONE;
}

int32_t audio_source_read(uint8_t *data, int32_t len)
{
    if (!audio_source_is_open() || data == NULL || len <= 0) {
        return 0;
    }
    switch (s_format) {
        case FORMAT_WAV: return wav_read(data, len);
        case FORMAT_MP3: return mp3_read(data, len);
        default:         return 0;
    }
}

