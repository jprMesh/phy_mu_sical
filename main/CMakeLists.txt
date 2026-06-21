idf_component_register(SRCS "bt_app_core.c"
                            "display.c"
                            "sd_wav.c"
                            "main.c"
                    INCLUDE_DIRS "."
                    REQUIRES fatfs sdmmc nvs_flash bt driver u8g2)
