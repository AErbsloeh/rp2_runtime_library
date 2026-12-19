message(STATUS "sens_bme680 available at: ${CMAKE_CURRENT_LIST_FILE}")
add_library(sens_bme680_i2c INTERFACE)

target_sources(sens_bme680_i2c INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/bme680_i2c.c
    ${CMAKE_CURRENT_SOURCE_DIR}/bme680_compensation.c
)

target_link_libraries(sens_bme680_i2c INTERFACE
	pico_stdlib
	hardware_gpio
    hardware_i2c
    hal_i2c
)

target_include_directories(sens_bme680_i2c INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/../..
)
