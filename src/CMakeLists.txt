idf_component_register(
    SRCS "main.c" "keypad.c" "rom_library.c" "sd_storage.c" "selector_display.c"
         "gba_game.c" "gb_game.c" "save_file.c"
    PRIV_REQUIRES esp_driver_gpio esp_driver_sdspi esp_driver_spi esp_lcd esp_psram esp_timer fatfs gpsp heap log
)
