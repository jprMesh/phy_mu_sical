#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

// Open a file for playback. Detects format from extension (.wav / .mp3).
// Filename only — no path prefix (SD_MOUNT_POINT is prepended internally).
esp_err_t audio_source_open(const char *filename);

void audio_source_close(void);
bool audio_source_is_open(void);

// Read decoded PCM bytes. Matches bt_audio_data_cb_t exactly.
// Returns 0 at end of track (does NOT loop — caller decides what to do).
int32_t audio_source_read(uint8_t *data, int32_t len);

