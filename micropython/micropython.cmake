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
target_compile_options(usermod_unoos INTERFACE $<$<COMPILE_LANGUAGE:CXX>:-std=gnu++17>)
target_link_libraries(usermod INTERFACE usermod_unoos)
