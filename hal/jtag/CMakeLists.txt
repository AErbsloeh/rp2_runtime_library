message(STATUS "hal_jtag available at: ${CMAKE_CURRENT_LIST_FILE}")
add_library(hal_jtag INTERFACE)

target_sources(hal_jtag INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/jtag.c
)

target_link_libraries(hal_jtag INTERFACE
    pico_stdlib
    hardware_gpio
    hardware_clocks
)

target_include_directories(hal_jtag INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/../..
)
