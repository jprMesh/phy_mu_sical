#include "app_state.h"
#include "bt_audio.h"
#include "audio_source.h"
#include "tracklist.h"
#include "display.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_log.h"
#include <string.h>

static const char *TAG = "APP_STATE";

// ---- internal message types ----

typedef enum {
    MSG_EVENT,
    MSG_ACTION,
} msg_type_t;

typedef struct {
    msg_type_t type;
    union {
        app_event_t  event;
        app_action_t action;
    };
} app_msg_t;

// ---- state ----

static app_state_t s_state = APP_STATE_BOOT;
static QueueHandle_t s_queue = NULL;
static bool s_loop_enabled = false;

// ---- helpers ----

static const char *state_name(app_state_t s) {
    switch (s) {
    case APP_STATE_BOOT:         return "BOOT";
    case APP_STATE_NO_CARD:      return "NO_CARD";
    case APP_STATE_SEARCHING:    return "SEARCHING";
    case APP_STATE_PLAYING:      return "PLAYING";
    case APP_STATE_PAUSED:       return "PAUSED";
    case APP_STATE_RECONNECTING: return "RECONNECTING";
    case APP_STATE_ERROR:        return "ERROR";
    default:                     return "UNKNOWN";
    }
}

static void transition(app_state_t new_state) {
    if (new_state == s_state) return;
    ESP_LOGI(TAG, "%s → %s", state_name(s_state), state_name(new_state));
    s_state = new_state;
    display_show_state(new_state);
}

// Open the current track and start media. Centralised so both
// initial play and track-advance go through the same path.
static void start_current_track(void) {
    const track_info_t *track = tracklist_current();
    if (track == NULL) {
        ESP_LOGE(TAG, "No current track");
        transition(APP_STATE_ERROR);
        return;
    }
    audio_source_close();
    if (audio_source_open(track->filename) != ESP_OK) {
        ESP_LOGE(TAG, "Failed to open track: %s", track->filename);
        transition(APP_STATE_ERROR);
        return;
    }
    ESP_LOGI(TAG, "Now playing: %s — %s", track->title, track->artist);
    bt_audio_media_start();
    transition(APP_STATE_SEARCHING); // waiting for MEDIA_STARTED confirmation
}

// ---- bt_audio event callback (called from BT task — only post to queue) ----

void app_state_bt_event_handler(bt_audio_event_t evt) {
    app_event_t app_evt;
    switch (evt) {
    case BT_AUDIO_EVT_CONNECTED:     app_evt = APP_EVT_BT_CONNECTED;     break;
    case BT_AUDIO_EVT_DISCONNECTED:  app_evt = APP_EVT_BT_DISCONNECTED;  break;
    case BT_AUDIO_EVT_MEDIA_STARTED: app_evt = APP_EVT_BT_MEDIA_STARTED; break;
    case BT_AUDIO_EVT_MEDIA_STOPPED: app_evt = APP_EVT_BT_MEDIA_STOPPED; break;
    case BT_AUDIO_EVT_TRACK_ENDED:   app_evt = APP_EVT_TRACK_ENDED;      break;
    default: return;
    }
    app_state_post_event(app_evt);
}

// ---- state machine ----

static void handle_event(app_event_t evt)
{
    switch (s_state) {

    case APP_STATE_BOOT:
        if (evt == APP_EVT_INIT_DONE) {
            if (tracklist_count() > 0) {
                transition(APP_STATE_SEARCHING);
                // bt_audio_init already started discovery in main
            } else {
                transition(APP_STATE_NO_CARD);
            }
        }
        break;

    case APP_STATE_NO_CARD:
        if (evt == APP_EVT_CARD_READY) {
            transition(APP_STATE_SEARCHING);
            bt_audio_media_start(); // may already be connected if bt was running
        }
        break;

    case APP_STATE_SEARCHING:
        if (evt == APP_EVT_BT_CONNECTED) {
            // A2DP connected — now start media
            start_current_track();
        } else if (evt == APP_EVT_BT_MEDIA_STARTED) {
            transition(APP_STATE_PLAYING);
        }
        break;

    case APP_STATE_PLAYING:
        if (evt == APP_EVT_BT_DISCONNECTED) {
            // don't touch audio_source — keep position
            transition(APP_STATE_RECONNECTING);

        } else if (evt == APP_EVT_BT_MEDIA_STARTED) {
            // already playing, no-op
            break;

        } else if (evt == APP_EVT_TRACK_ENDED) {
            if (tracklist_has_next()) {
                tracklist_advance();
                start_current_track();
            } else if (s_loop_enabled) {
                tracklist_reset();
                start_current_track();
            } else {
                bt_audio_media_stop();
                transition(APP_STATE_PAUSED);
            }

        } else if (evt == APP_EVT_BT_MEDIA_STOPPED) {
            transition(APP_STATE_PAUSED);
        }
        break;

    case APP_STATE_PAUSED:
        if (evt == APP_EVT_BT_DISCONNECTED) {
            transition(APP_STATE_RECONNECTING);
        } else if (evt == APP_EVT_BT_MEDIA_STARTED) {
            transition(APP_STATE_PLAYING);
        }
        break;

    case APP_STATE_RECONNECTING:
        // bt_audio auto-retries — just wait for CONNECTED
        if (evt == APP_EVT_BT_CONNECTED) {
            start_current_track();
            transition(APP_STATE_SEARCHING);
        }
        break;

    case APP_STATE_ERROR:
        // nothing to do until reset
        break;

    default:
        break;
    }

    // card-removed can happen from any state
    if (evt == APP_EVT_CARD_REMOVED) {
        audio_source_close();
        bt_audio_media_stop();
        transition(APP_STATE_NO_CARD);
    }
}

static void handle_action(app_action_t action)
{
    switch (action) {

    case APP_ACTION_PLAY_PAUSE:
        if (s_state == APP_STATE_PLAYING) {
            bt_audio_media_stop();
            // transition happens when MEDIA_STOPPED event arrives
        } else if (s_state == APP_STATE_PAUSED) {
            bt_audio_media_start();
            // transition happens when MEDIA_STARTED event arrives
        }
        break;

    case APP_ACTION_NEXT_TRACK:
        if (s_state == APP_STATE_PLAYING || s_state == APP_STATE_PAUSED) {
            if (tracklist_has_next()) {
                tracklist_advance();
                start_current_track();
            }
        }
        break;

    case APP_ACTION_PREV_TRACK:
        if (s_state == APP_STATE_PLAYING || s_state == APP_STATE_PAUSED) {
            if (tracklist_has_prev()) {
                tracklist_rewind();
                start_current_track();
            }
        }
        break;

    case APP_ACTION_VOLUME_UP:
    case APP_ACTION_VOLUME_DOWN:
        // TODO: bt_audio_set_volume() when AVRCP volume control is added
        ESP_LOGI(TAG, "volume action — AVRCP volume control not yet wired");
        break;

    case APP_ACTION_TOGGLE_LOOP:
        s_loop_enabled = !s_loop_enabled;
        ESP_LOGI(TAG, "Loop %s", s_loop_enabled ? "ON" : "OFF");
        break;

    case APP_ACTION_TOGGLE_SHUFFLE:
    case APP_ACTION_SELECT_DEVICE:
        ESP_LOGW(TAG, "action not yet implemented: %d", action);
        break;
    }
}

// ---- task ----

static void app_state_task(void *arg)
{
    app_msg_t msg;
    for (;;) {
        if (xQueueReceive(s_queue, &msg, portMAX_DELAY) == pdTRUE) {
            if (msg.type == MSG_EVENT) {
                ESP_LOGI(TAG, "event %d in state %s", msg.event, state_name(s_state));
                handle_event(msg.event);
            } else if (msg.type == MSG_ACTION) {
                ESP_LOGI(TAG, "action %d in state %s", msg.action, state_name(s_state));
                handle_action(msg.action);
            }
        }
    }
}

// ---- public API ----

esp_err_t app_state_init(void)
{
    s_queue = xQueueCreate(16, sizeof(app_msg_t));
    if (s_queue == NULL) {
        ESP_LOGE(TAG, "Failed to create queue");
        return ESP_ERR_NO_MEM;
    }
    xTaskCreate(app_state_task, "app_state", 4096, NULL, 5, NULL);
    ESP_LOGI(TAG, "State machine initialized");
    return ESP_OK;
}

void app_state_post_event(app_event_t event)
{
    app_msg_t msg = { .type = MSG_EVENT, .event = event };
    xQueueSend(s_queue, &msg, 0); // non-blocking — safe from BT task context
}

void app_state_post_action(app_action_t action)
{
    app_msg_t msg = { .type = MSG_ACTION, .action = action };
    xQueueSend(s_queue, &msg, 0);
}

app_state_t app_state_current(void)
{
    return s_state;
}

