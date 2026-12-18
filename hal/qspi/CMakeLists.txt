message(STATUS "hal_qspi available at: ${CMAKE_CURRENT_LIST_FILE}")
add_library(hal_qspi INTERFACE)

target_sources(hal_qspi INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/qspi.c
)

if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/qspi.pio.h")
    message(STATUS "Pio Header for qspi.pio.h already exists, skipping generation.")
else()
    pico_generate_pio_header(hal_qspi ${CMAKE_CURRENT_LIST_DIR}/qspi.pio OUTPUT_DIR ${CMAKE_CURRENT_LIST_DIR})
endif()

target_link_libraries(hal_qspi INTERFACE
    pico_stdlib
    hardware_gpio
    hardware_clocks
    hardware_pio
)

target_include_directories(hal_qspi INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/../..
)
