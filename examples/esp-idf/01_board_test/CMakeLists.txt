cmake_minimum_required(VERSION 3.16)
set(IDF_TARGET esp32s3)
# The shared component compiles its own generated configuration in the build tree.
# A manual `idf.py bmgr -b` may leave another copy here; never link both copies.
list(APPEND EXCLUDE_COMPONENTS gen_bmgr_codes)
set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/../components/waveshare_esp_boards")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(01_board_test)
