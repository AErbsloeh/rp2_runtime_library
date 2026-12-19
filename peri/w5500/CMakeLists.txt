message(STATUS "peri_w5500_tcp / peri_w5500_udp available at: ${CMAKE_CURRENT_LIST_FILE}")

# Common part (chip, network, socket access), linked by the TCP and the UDP library
add_library(peri_w5500_common INTERFACE)
target_sources(peri_w5500_common INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/w5500_common.c
    ${CMAKE_CURRENT_SOURCE_DIR}/w5500_dhcp.c
    ${CMAKE_CURRENT_SOURCE_DIR}/w5500_discovery.c
)
target_link_libraries(peri_w5500_common INTERFACE
    pico_stdlib
    hardware_gpio
    hardware_spi
    hal_spi
)
target_include_directories(peri_w5500_common INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/../..
)

# TCP server: #include "peri/w5500/w5500_tcp.h"
add_library(peri_w5500_tcp INTERFACE)
target_sources(peri_w5500_tcp INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/w5500_tcp.c
)
target_link_libraries(peri_w5500_tcp INTERFACE
    peri_w5500_common
)

# UDP: #include "peri/w5500/w5500_udp.h"
add_library(peri_w5500_udp INTERFACE)
target_sources(peri_w5500_udp INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/w5500_udp.c
)
target_link_libraries(peri_w5500_udp INTERFACE
    peri_w5500_common
)
