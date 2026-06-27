
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <inttypes.h>
#include <math.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/timers.h"
#include "esp_system.h"
#include "esp_log.h"

#include "app_state.h"
#include "audio_source.h"
#include "bt_audio.h"
#include "display.h"
#include "sd_card.h"
#include "tracklist.h"

#define HEADPHONES_DEVICE "SOUNDPEATS Q30 HD"

static const char *TAG = "PHYMU_MAIN";

#include <dirent.h>

void list_sdcard_files(const char *path)
{
    DIR *dir = opendir(path);
    if (!dir) {
        ESP_LOGE(TAG, "Failed to open directory: %s", path);
        return;
    }
    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL) {
        ESP_LOGI(TAG, "%s", entry->d_name);
    }
    closedir(dir);
}

/*********************************
 * MAIN ENTRY POINT
 ********************************/

void app_main(void)
{
    ESP_ERROR_CHECK(app_state_init());
    ESP_ERROR_CHECK(display_init());

    if (sd_card_init() == ESP_OK) {
        list_sdcard_files("/sdcard/");
        if (tracklist_load("tracklist.csv") == ESP_OK &&
            tracklist_current() != NULL &&
            audio_source_open(tracklist_current()->filename) == ESP_OK) {
            app_state_post_event(APP_EVT_CARD_READY);
        } else {
            ESP_LOGW(TAG, "SD mounted but tracklist/audio failed — treating as no card");
            app_state_post_event(APP_EVT_ERROR);
        }
    }

    ESP_ERROR_CHECK(bt_audio_init(HEADPHONES_DEVICE,
                                  audio_source_read,
                                  app_state_bt_event_handler));
    app_state_post_event(APP_EVT_INIT_DONE);
}
