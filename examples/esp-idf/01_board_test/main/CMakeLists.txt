idf_component_register(SRCS "main.c" "../../../common/test_ui.c"
    INCLUDE_DIRS "." "../../../common"
    REQUIRES waveshare_esp_boards esp_lvgl_adapter lvgl)
