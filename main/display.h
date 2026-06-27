#pragma once
#include "esp_err.h"
#include "app_state.h"

esp_err_t display_init(void);
void display_hello(void);
void display_test_pattern(void);
void display_show_state(app_state_t state);

