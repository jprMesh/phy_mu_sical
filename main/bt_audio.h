#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

typedef int32_t (*bt_audio_data_cb_t)(uint8_t *data, int32_t len);

esp_err_t bt_audio_init(const char *target_device_name, bt_audio_data_cb_t data_cb);
bool bt_audio_is_connected(void);

