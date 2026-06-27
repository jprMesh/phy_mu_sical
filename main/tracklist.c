#include "tracklist.h"
#include "sd_card.h"
#include <stdio.h>
#include <string.h>
#include "esp_log.h"

static const char *TAG = "TRACKLIST";

#define MAX_TRACKS 64

static track_info_t s_tracks[MAX_TRACKS];
static int          s_count   = 0;
static int          s_current = 0;

// Parse one CSV line into a track_info_t.
// Format: filename[,title[,artist]]
// Title and artist are optional.
static void parse_line(const char *line, track_info_t *track)
{
    memset(track, 0, sizeof(*track));

    // copy line so we can tokenise it without modifying the original
    char buf[192];
    strncpy(buf, line, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';

    // strip trailing newline/CR
    size_t len = strlen(buf);
    while (len > 0 && (buf[len - 1] == '\n' || buf[len - 1] == '\r')) {
        buf[--len] = '\0';
    }

    char *saveptr = NULL;
    char *token = strtok_r(buf, ",", &saveptr);
    if (token) strncpy(track->filename, token, sizeof(track->filename) - 1);

    token = strtok_r(NULL, ",", &saveptr);
    if (token) strncpy(track->title, token, sizeof(track->title) - 1);

    token = strtok_r(NULL, ",", &saveptr);
    if (token) strncpy(track->artist, token, sizeof(track->artist) - 1);
}

esp_err_t tracklist_load(const char *filename)
{
    s_count   = 0;
    s_current = 0;
    memset(s_tracks, 0, sizeof(s_tracks));

    char path[128];
    snprintf(path, sizeof(path), "%s/%s", SD_MOUNT_POINT, filename);

    FILE *f = fopen(path, "r");
    if (f == NULL) {
        ESP_LOGE(TAG, "Could not open tracklist: %s", path);
        return ESP_FAIL;
    }

    char line[192];
    while (s_count < MAX_TRACKS && fgets(line, sizeof(line), f) != NULL) {
        // skip empty lines and comment lines starting with #
        if (line[0] == '\n' || line[0] == '\r' || line[0] == '#') {
            continue;
        }
        parse_line(line, &s_tracks[s_count]);
        if (strlen(s_tracks[s_count].filename) > 0) {
            ESP_LOGI(TAG, "Track %d: %s — %s (%s)",
                     s_count + 1,
                     s_tracks[s_count].filename,
                     s_tracks[s_count].title[0]  ? s_tracks[s_count].title  : "(no title)",
                     s_tracks[s_count].artist[0] ? s_tracks[s_count].artist : "(no artist)");
            s_count++;
        }
    }

    fclose(f);

    if (s_count == 0) {
        ESP_LOGE(TAG, "Tracklist is empty");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Loaded %d tracks", s_count);
    return ESP_OK;
}

int tracklist_count(void)    { return s_count; }
bool tracklist_has_next(void) { return s_current < s_count - 1; }
bool tracklist_has_prev(void) { return s_current > 0; }

const track_info_t *tracklist_current(void)
{
    if (s_count == 0) return NULL;
    return &s_tracks[s_current];
}

esp_err_t tracklist_advance(void)
{
    if (!tracklist_has_next()) {
        ESP_LOGW(TAG, "Already at last track");
        return ESP_ERR_INVALID_STATE;
    }
    s_current++;
    ESP_LOGI(TAG, "Advanced to track %d: %s", s_current + 1, s_tracks[s_current].filename);
    return ESP_OK;
}

esp_err_t tracklist_rewind(void)
{
    if (!tracklist_has_prev()) {
        ESP_LOGW(TAG, "Already at first track");
        return ESP_ERR_INVALID_STATE;
    }
    s_current--;
    ESP_LOGI(TAG, "Rewound to track %d: %s", s_current + 1, s_tracks[s_current].filename);
    return ESP_OK;
}

void tracklist_reset(void)
{
    s_current = 0;
}

