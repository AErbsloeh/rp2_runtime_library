message(STATUS "peri_bq25188 available at: ${CMAKE_CURRENT_LIST_FILE}")
add_library(peri_bq25188 INTERFACE)

target_sources(peri_bq25188 INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/bq25188.c
)

target_link_libraries(peri_bq25188 INTERFACE
    pico_stdlib
    hardware_i2c
    hal_i2c
)

target_include_directories(peri_bq25188 INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/../..
)
