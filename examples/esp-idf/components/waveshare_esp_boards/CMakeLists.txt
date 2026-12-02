set(COMMON "${CMAKE_CURRENT_LIST_DIR}/../../../common")
set(GENERATED_SRCS "")
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    idf_component_get_property(BM_DIR espressif__esp_board_manager COMPONENT_DIR)
    idf_build_get_property(PYTHON PYTHON)
    set(GEN_ROOT "${CMAKE_BINARY_DIR}/board_config")
    execute_process(COMMAND "${PYTHON}" "${CMAKE_CURRENT_LIST_DIR}/tools/generate_board.py"
        --manager "${BM_DIR}" --output "${GEN_ROOT}"
        RESULT_VARIABLE GEN_RESULT)
    if(NOT GEN_RESULT EQUAL 0)
        message(FATAL_ERROR "Board Manager code generation failed")
    endif()
    file(GLOB GENERATED_SRCS "${GEN_ROOT}/components/gen_bmgr_codes/*.c")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_LIST_DIR}/boards/esp32_s3_touch_lcd_5_ls/board_devices.yaml"
        "${CMAKE_CURRENT_LIST_DIR}/boards/esp32_s3_touch_lcd_5_ls/board_peripherals.yaml")
endif()
idf_component_register(SRCS "waveshare_board.c" "waveshare_expander.c" "waveshare_rtc.c" "waveshare_touch_config.c" "waveshare_touch_recovery.c" "${COMMON}/board_tests.c" "${COMMON}/ethernet_speed.c" ${GENERATED_SRCS}
    INCLUDE_DIRS "include" "${COMMON}"
    REQUIRES esp_board_manager esp_lcd_touch_gt911 esp_eth esp_netif esp_event
        esp_driver_gpio esp_driver_spi esp_driver_uart esp_driver_sdspi esp_driver_twai
        fatfs sdmmc esp_timer nvs_flash esp_wifi lwip
    WHOLE_ARCHIVE)
