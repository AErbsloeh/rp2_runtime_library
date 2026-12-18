message(STATUS "peri_si5351 available at: ${CMAKE_CURRENT_LIST_FILE}")
add_library(peri_si5351 INTERFACE)

target_sources(peri_si5351 INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/si5351.c
)

target_link_libraries(peri_si5351 INTERFACE
    pico_stdlib
    hardware_i2c
    hardware_gpio
    hal_i2c
)

target_include_directories(peri_si5351 INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/../..
)
