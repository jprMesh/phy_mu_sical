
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

#include "audio_source.h"
#include "bt_audio.h"
#include "display.h"
#include "sd_card.h"
#include "tracklist.h"


#define HEADPHONES_DEVICE "SOUNDPEATS Q30 HD"


/*********************************
 * MAIN ENTRY POINT
 ********************************/

void app_main(void)
{

    ESP_ERROR_CHECK(sd_card_init());
    ESP_ERROR_CHECK(tracklist_load("tracklist.csv"));
    ESP_ERROR_CHECK(audio_source_open(tracklist_current()->filename));
    ESP_ERROR_CHECK(display_init());
    ESP_ERROR_CHECK(bt_audio_init(HEADPHONES_DEVICE, audio_source_read));


    display_hello();

    // when track ends (audio_source_read returns 0):
    audio_source_close();
    tracklist_next();
    audio_source_open(tracklist_current()->filename);
    // bt_audio keeps streaming — the data callback just starts returning
    // bytes from the new file, no reconnect needed

}
