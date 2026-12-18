message(STATUS "peri_lp873300 available at: ${CMAKE_CURRENT_LIST_FILE}")
add_library(peri_lp873300 INTERFACE)

target_sources(peri_lp873300 INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/lp873300.c
)

target_link_libraries(peri_lp873300 INTERFACE
    pico_stdlib
    hardware_i2c
    hal_i2c
)

target_include_directories(peri_lp873300 INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/../..
)
