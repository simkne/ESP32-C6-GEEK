set(SOURCES
    "./main.c"
    "./images/home_nebula_lvgl.c"
    "./wifi_station.c"
    "./i2c_sensor_hub.c"
    "./board_button.c"
    "./LCD_Driver/lcd_st7789.c"
    "./LVGL_Driver/LVGL_Driver.c"
)

set(INCLUDE_DIRS 
    "./LCD_Driver"  
    "./LVGL_Driver" 
    "."
)

idf_component_register(
    SRCS ${SOURCES}
    INCLUDE_DIRS ${INCLUDE_DIRS}
    REQUIRES esp_wifi esp_netif nvs_flash esp_event esp_driver_i2c espressif__button lvgl__lvgl espressif__esp_lvgl_port
)
