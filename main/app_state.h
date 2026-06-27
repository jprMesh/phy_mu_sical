#pragma once
#include <stdbool.h>
#include "esp_err.h"
#include "bt_audio.h"

typedef enum {
    APP_STATE_BOOT,
    APP_STATE_NO_CARD,
    APP_STATE_SEARCHING,     // scanning + connecting + media-starting
    APP_STATE_PLAYING,
    APP_STATE_PAUSED,
    APP_STATE_RECONNECTING,
    APP_STATE_ERROR,
} app_state_t;

typedef enum {
    APP_EVT_INIT_DONE,
    APP_EVT_CARD_READY,
    APP_EVT_CARD_REMOVED,
    APP_EVT_BT_CONNECTED,
    APP_EVT_BT_DISCONNECTED,
    APP_EVT_BT_MEDIA_STARTED,
    APP_EVT_BT_MEDIA_STOPPED,
    APP_EVT_TRACK_ENDED,
    APP_EVT_ACTION,
    APP_EVT_ERROR,
} app_event_t;

typedef enum {
    APP_ACTION_PLAY_PAUSE,
    APP_ACTION_NEXT_TRACK,
    APP_ACTION_PREV_TRACK,
    APP_ACTION_VOLUME_UP,
    APP_ACTION_VOLUME_DOWN,
    APP_ACTION_TOGGLE_LOOP,
    APP_ACTION_TOGGLE_SHUFFLE,    // stub
    APP_ACTION_SELECT_DEVICE,     // stub
} app_action_t;

esp_err_t   app_state_init(void);
void        app_state_post_event(app_event_t event);
void        app_state_post_action(app_action_t action);
app_state_t app_state_current(void);
void        app_state_bt_event_handler(bt_audio_event_t evt);

