#include "u8g2.h"
#include "driver/spi_master.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_rom_sys.h"  // for esp_rom_delay_us
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "display.h"
#include "app_state.h"

static const char *TAG = "DISPLAY";

#define PIN_SCK   14
#define PIN_MOSI  13
#define PIN_CS    27
#define PIN_DC    26
#define PIN_RST   25

static spi_device_handle_t spi_handle;
static u8g2_t u8g2;

// ---- u8g2 HAL: byte transfer over hardware SPI ----
static uint8_t u8x8_byte_hw_spi(u8x8_t *u8x8, uint8_t msg, uint8_t arg_int, void *arg_ptr)
{
    switch (msg) {
        case U8X8_MSG_BYTE_SEND: {
            spi_transaction_t t = {
                .length = arg_int * 8,
                .tx_buffer = arg_ptr,
            };
            spi_device_polling_transmit(spi_handle, &t);
            break;
        }
        case U8X8_MSG_BYTE_INIT:
            // SPI bus already initialized in display_init()
            break;
        case U8X8_MSG_BYTE_SET_DC:
            gpio_set_level(PIN_DC, arg_int);
            break;
        case U8X8_MSG_BYTE_START_TRANSFER:
            gpio_set_level(PIN_CS, 0);
            break;
        case U8X8_MSG_BYTE_END_TRANSFER:
            gpio_set_level(PIN_CS, 1);
            break;
        default:
            return 0;
    }
    return 1;
}

// ---- u8g2 HAL: GPIO + delay ----
static uint8_t u8x8_gpio_and_delay(u8x8_t *u8x8, uint8_t msg, uint8_t arg_int, void *arg_ptr)
{
    switch (msg) {
        case U8X8_MSG_GPIO_AND_DELAY_INIT:
            gpio_set_direction(PIN_DC, GPIO_MODE_OUTPUT);
            gpio_set_direction(PIN_CS, GPIO_MODE_OUTPUT);
            gpio_set_direction(PIN_RST, GPIO_MODE_OUTPUT);
            gpio_set_level(PIN_RST, 1);  // idle high before reset sequence begins
            gpio_set_level(PIN_CS, 1);   // idle deselected
            break;
        case U8X8_MSG_GPIO_DC:
            gpio_set_level(PIN_DC, arg_int);
            break;
        case U8X8_MSG_GPIO_CS:
            gpio_set_level(PIN_CS, arg_int);
            break;
        case U8X8_MSG_GPIO_RESET:
            gpio_set_level(PIN_RST, arg_int);
            break;
        case U8X8_MSG_DELAY_MILLI:
            vTaskDelay(pdMS_TO_TICKS(arg_int));
            break;
        case U8X8_MSG_DELAY_NANO:
            esp_rom_delay_us(1);
            break;
        case U8X8_MSG_DELAY_10MICRO:
            esp_rom_delay_us(10);
            break;
        case U8X8_MSG_DELAY_100NANO:
            esp_rom_delay_us(1);  // round up, sub-microsecond isn't achievable anyway
            break;
        default:
            return 0;
    }
    return 1;
}

esp_err_t display_init(void)
{
    spi_bus_config_t bus_cfg = {
        .mosi_io_num = PIN_MOSI,
        .miso_io_num = -1,    // write-only display, no MISO needed
        .sclk_io_num = PIN_SCK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = 16384,
    };

    esp_err_t ret = spi_bus_initialize(HSPI_HOST, &bus_cfg, SPI_DMA_DISABLED);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "spi_bus_initialize failed: %s", esp_err_to_name(ret));
        return ret;
    }

    spi_device_interface_config_t dev_cfg = {
        .clock_speed_hz = 1000 * 1000,  // 1MHz to start — safe, can raise later
        .mode = 0,
        .spics_io_num = -1,  // CS is bit-banged manually in u8x8_byte_hw_spi
        .queue_size = 1,
    };

    ret = spi_bus_add_device(HSPI_HOST, &dev_cfg, &spi_handle);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "spi_bus_add_device failed: %s", esp_err_to_name(ret));
        return ret;
    }

    u8g2_Setup_sh1122_256x64_f(&u8g2, U8G2_R0, u8x8_byte_hw_spi, u8x8_gpio_and_delay);
    u8g2_InitDisplay(&u8g2);
    u8g2_SetPowerSave(&u8g2, 0);
    u8g2_ClearBuffer(&u8g2);
    u8g2_SendBuffer(&u8g2);

    ESP_LOGI(TAG, "Display initialized");
    return ESP_OK;
}

void display_test_pattern(void)
{
    u8g2_ClearBuffer(&u8g2);
    u8g2_SetDrawColor(&u8g2, 1);
    u8g2_DrawBox(&u8g2, 0, 0, 256, 64);  // fill entire screen
    u8g2_SendBuffer(&u8g2);
}

void display_hello(void)
{
    u8g2_ClearBuffer(&u8g2);
    u8g2_SetFont(&u8g2, u8g2_font_helvR14_tf);
    u8g2_DrawStr(&u8g2, 10, 30, "Hello!");
    u8g2_SendBuffer(&u8g2);
}

void display_show_state(app_state_t state)
{
    const char *label;
    switch (state) {
        case APP_STATE_BOOT:         label = "Booting...";     break;
        case APP_STATE_NO_CARD:      label = "No card";        break;
        case APP_STATE_SEARCHING:    label = "Connecting...";  break;
        case APP_STATE_PLAYING:      label = "Playing";        break;
        case APP_STATE_PAUSED:       label = "Paused";         break;
        case APP_STATE_RECONNECTING: label = "Reconnecting...";break;
        case APP_STATE_ERROR:        label = "Error";          break;
        default:                     label = "Unknown";        break;
    }

    u8g2_ClearBuffer(&u8g2);
    u8g2_SetFont(&u8g2, u8g2_font_helvR14_tf);
    u8g2_DrawStr(&u8g2, 10, 30, label);
    u8g2_SendBuffer(&u8g2);
}

