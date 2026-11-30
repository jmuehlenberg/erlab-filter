idf_component_register(
    SRCS "main.c" "board.c" "net.c" "captair.c" "ui.c"
    INCLUDE_DIRS "."
    EMBED_FILES "fonts/Montserrat-Medium.ttf"
    REQUIRES esp_http_client esp_eth esp_netif esp_event esp_timer nvs_flash esp_lcd esp_hw_support
             esp_driver_ledc esp_driver_i2c esp_driver_gpio
)
