# ESP32_GENERIC_S3 without what QEMU lacks: flash in QIO mode, and the RTC memory,
# which ESP-IDF would otherwise add to its heap.
include(boards/mpconfigboard_esp32s3_common.cmake)
list(APPEND SDKCONFIG_DEFAULTS ${CMAKE_CURRENT_LIST_DIR}/sdkconfig)
