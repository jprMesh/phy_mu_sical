#include <stdio.h>
#include <string.h>
#include "esp_vfs_fat.h"
#include "driver/sdspi_host.h"
#include "sdmmc_cmd.h"
#include "esp_log.h"

#include "sd_wav.h"

static const char *TAG = "SD_WAV_TEST";

#define PIN_NUM_MISO 19
#define PIN_NUM_MOSI 23
#define PIN_NUM_CLK  18
#define PIN_NUM_CS   5

#define MOUNT_POINT "/sdcard"


static bool parse_wav_header(FILE *f, wav_info_t *info)
{
    char chunk_id[5] = {0};
    uint32_t chunk_size;

    // RIFF header
    fread(chunk_id, 1, 4, f);
    if (strncmp(chunk_id, "RIFF", 4) != 0) {
        ESP_LOGE(TAG, "Not a RIFF file");
        return false;
    }
    fseek(f, 4, SEEK_CUR); // skip overall file size
    fread(chunk_id, 1, 4, f);
    if (strncmp(chunk_id, "WAVE", 4) != 0) {
        ESP_LOGE(TAG, "Not a WAVE file");
        return false;
    }

    bool found_fmt = false;
    bool found_data = false;

    while (!feof(f) && !(found_fmt && found_data)) {
        if (fread(chunk_id, 1, 4, f) != 4) break;
        if (fread(&chunk_size, 4, 1, f) != 1) break;

        if (strncmp(chunk_id, "fmt ", 4) == 0) {
            uint16_t audio_format, num_channels, block_align, bits_per_sample;
            uint32_t sample_rate, byte_rate;

            fread(&audio_format, 2, 1, f);
            fread(&num_channels, 2, 1, f);
            fread(&sample_rate, 4, 1, f);
            fread(&byte_rate, 4, 1, f);
            fread(&block_align, 2, 1, f);
            fread(&bits_per_sample, 2, 1, f);

            info->sample_rate = sample_rate;
            info->num_channels = num_channels;
            info->bits_per_sample = bits_per_sample;

            // skip any extra fmt bytes beyond the 16 standard ones
            if (chunk_size > 16) {
                fseek(f, chunk_size - 16, SEEK_CUR);
            }
            found_fmt = true;

        } else if (strncmp(chunk_id, "data", 4) == 0) {
            info->data_offset = ftell(f);
            info->data_size = chunk_size;
            found_data = true;
            // don't seek past it yet, we want the offset

        } else {
            // unknown chunk (LIST, fact, etc.) — skip it
            fseek(f, chunk_size, SEEK_CUR);
        }
    }

    return found_fmt && found_data;
}

bool sd_wav_mount_and_open(const char *path, FILE **f_out, wav_info_t *info_out)
{
    ESP_LOGI(TAG, "Initializing SD card");

    sdmmc_host_t host = SDSPI_HOST_DEFAULT();
    host.slot = SPI3_HOST;
    host.max_freq_khz = 4000;
    spi_bus_config_t bus_cfg = {
        .mosi_io_num = PIN_NUM_MOSI,
        .miso_io_num = PIN_NUM_MISO,
        .sclk_io_num = PIN_NUM_CLK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = 4000,
    };

    esp_err_t ret = spi_bus_initialize(host.slot, &bus_cfg, SDSPI_DEFAULT_DMA);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to init SPI bus: %s", esp_err_to_name(ret));
        return false;
    }

    sdspi_device_config_t slot_config = SDSPI_DEVICE_CONFIG_DEFAULT();
    slot_config.gpio_cs = PIN_NUM_CS;
    slot_config.host_id = host.slot;

    esp_vfs_fat_sdmmc_mount_config_t mount_config = {
        .format_if_mount_failed = false,
        .max_files = 5,
        .allocation_unit_size = 16 * 1024,
    };

    sdmmc_card_t *card;
    ret = esp_vfs_fat_sdspi_mount(MOUNT_POINT, &host, &slot_config, &mount_config, &card);

    if (ret != ESP_OK) {
        if (ret == ESP_FAIL) {
            ESP_LOGE(TAG, "Failed to mount filesystem");
        } else {
            ESP_LOGE(TAG, "Failed to init SD card: %s", esp_err_to_name(ret));
        }
        return false;
    }

    sdmmc_card_print_info(stdout, card);

    // ---- open and parse the WAV file ----
    *f_out = fopen(path, "rb");
    if (f_out == NULL) {
        ESP_LOGE(TAG, "Failed to open %s", path);
        return false;
    }

    if (parse_wav_header(*f_out, info_out)) {
        ESP_LOGI(TAG, "WAV parsed OK:");
        ESP_LOGI(TAG, "  sample_rate    = %lu Hz", info_out->sample_rate);
        ESP_LOGI(TAG, "  channels       = %u", info_out->num_channels);
        ESP_LOGI(TAG, "  bits_per_sample= %u", info_out->bits_per_sample);
        ESP_LOGI(TAG, "  data_offset    = %lu", info_out->data_offset);
        ESP_LOGI(TAG, "  data_size      = %lu bytes", info_out->data_size);
    } else {
        ESP_LOGE(TAG, "Failed to parse WAV header");
    }

    return true;
}
