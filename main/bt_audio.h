#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

typedef int32_t (*bt_audio_data_cb_t)(uint8_t *data, int32_t len);

typedef enum {
    BT_AUDIO_EVT_CONNECTED,
    BT_AUDIO_EVT_DISCONNECTED,
    BT_AUDIO_EVT_MEDIA_STARTED,
    BT_AUDIO_EVT_MEDIA_STOPPED,
    BT_AUDIO_EVT_TRACK_ENDED,
} bt_audio_event_t;

typedef void (*bt_audio_event_cb_t)(bt_audio_event_t event);

// data_cb:  called by BT stack to pull PCM bytes (pass audio_source_read)
// event_cb: called by bt_audio to notify app_state of connection/media events
esp_err_t bt_audio_init(const char *target_device_name,
                         bt_audio_data_cb_t data_cb,
                         bt_audio_event_cb_t event_cb);

// Initiate media start/stop — dispatched safely to BT task internally.
// These are async: completion fires BT_AUDIO_EVT_MEDIA_STARTED/STOPPED.
void bt_audio_media_start(void);
void bt_audio_media_stop(void);

bool bt_audio_is_connected(void);
bool bt_audio_media_is_playing(void);

