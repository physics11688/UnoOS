# UnoOS as a MicroPython user module (rp2 and esp32).
get_filename_component(UNOOS_DIR ${CMAKE_CURRENT_LIST_DIR}/.. ABSOLUTE)
add_library(usermod_unoos INTERFACE)
target_sources(usermod_unoos INTERFACE
    ${CMAKE_CURRENT_LIST_DIR}/module.c
    ${CMAKE_CURRENT_LIST_DIR}/shell.cpp
    ${UNOOS_DIR}/UnoOS/kernel.cpp
    ${UNOOS_DIR}/UnoOS/editor.cpp
    ${UNOOS_DIR}/UnoOS/learning.cpp
    ${UNOOS_DIR}/UnoOS/runtime.cpp
    ${UNOOS_DIR}/UnoOS/files.cpp
)
target_include_directories(usermod_unoos INTERFACE
    ${CMAKE_CURRENT_LIST_DIR} ${UNOOS_DIR}/UnoOS ${UNOOS_DIR}/integration
)
target_compile_definitions(usermod_unoos INTERFACE UNOOS_FILES=1)
# Let the editor start the boot program over USB, without the board's buttons.
if(DEFINED ENV{UNOOS_EMULATOR})
    target_compile_definitions(usermod_unoos INTERFACE MICROPY_HW_ENABLE_USBDEV=0 MICROPY_HW_ESP_USB_SERIAL_JTAG=0)
elseif(IDF_TARGET STREQUAL "esp32s3")
    target_compile_definitions(usermod_unoos INTERFACE MICROPY_HW_USB_CDC_DTR_RTS_BOOTLOADER=1)
elseif(NOT DEFINED IDF_TARGET)
    target_compile_definitions(usermod_unoos INTERFACE MICROPY_HW_USB_CDC_1200BPS_TOUCH=1)
endif()
target_compile_options(usermod_unoos INTERFACE $<$<COMPILE_LANGUAGE:CXX>:-std=gnu++17>)
target_link_libraries(usermod INTERFACE usermod_unoos)
