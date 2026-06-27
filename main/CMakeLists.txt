idf_component_register(
    SRCS "main.c" "app_state.c" "bt_app_core.c" "bt_audio.c" "display.c" "sd_card.c" "tracklist.c" "audio_source.c"
    INCLUDE_DIRS "."
    REQUIRES fatfs sdmmc nvs_flash bt driver u8g2
)

