#pragma once
#include <stdbool.h>
#include "esp_err.h"

typedef struct {
    char filename[64];   // e.g. "track01.wav" — just the filename, no path
    char title[64];
    char artist[64];
} track_info_t;

// Load tracklist from SD card. File is a simple CSV: filename,title,artist
// e.g:  track01.wav,Sunblind,Iron & Wine
//       track02.mp3,Lua,Bright Eyes
esp_err_t tracklist_load(const char *filename);

int                  tracklist_count(void);
bool                 tracklist_has_next(void);
bool                 tracklist_has_prev(void);
const track_info_t  *tracklist_current(void);
esp_err_t            tracklist_advance(void);
esp_err_t            tracklist_rewind(void);
void                 tracklist_reset(void);

