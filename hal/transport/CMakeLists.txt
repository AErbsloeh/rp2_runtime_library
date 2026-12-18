message(STATUS "hal_transport available at: ${CMAKE_CURRENT_LIST_FILE}")
add_library(hal_transport INTERFACE)

target_include_directories(hal_transport INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/../..
)

message(STATUS "hal_transport_usb available at: ${CMAKE_CURRENT_LIST_FILE}")
add_library(hal_transport_usb INTERFACE)

target_sources(hal_transport_usb INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/transport_usb.c
)

target_link_libraries(hal_transport_usb INTERFACE
    hal_transport
    hal_usb
)

target_include_directories(hal_transport_usb INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/../..
)

message(STATUS "hal_transport_wifi available at: ${CMAKE_CURRENT_LIST_FILE}")
add_library(hal_transport_wifi INTERFACE)

target_sources(hal_transport_wifi INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/transport_wifi.c
)

target_link_libraries(hal_transport_wifi INTERFACE
    pico_stdio_usb
    hal_transport
    hal_wifi_tcp
)

target_include_directories(hal_transport_wifi INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/../..
)

message(STATUS "hal_transport_bt available at: ${CMAKE_CURRENT_LIST_FILE}")
add_library(hal_transport_bt INTERFACE)

target_sources(hal_transport_bt INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/transport_bt.c
)

target_link_libraries(hal_transport_bt INTERFACE
    pico_stdio_usb
    hal_transport
    hal_btspp
)

target_include_directories(hal_transport_bt INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/../..
)

# Ethernet with the W5500 (peri/w5500), configuration in transport_eth_config.h of the application
message(STATUS "hal_transport_eth_tcp / hal_transport_eth_udp available at: ${CMAKE_CURRENT_LIST_FILE}")
add_library(hal_transport_eth_tcp INTERFACE)

target_sources(hal_transport_eth_tcp INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/transport_eth.c
)

target_compile_definitions(hal_transport_eth_tcp INTERFACE TRANSPORT_ETH_USE_UDP=0)

target_link_libraries(hal_transport_eth_tcp INTERFACE
    pico_stdio_usb
    hal_transport
    hal_spi
    pico_unique_id
    peri_w5500_tcp
)

add_library(hal_transport_eth_udp INTERFACE)

target_sources(hal_transport_eth_udp INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/transport_eth.c
)

target_compile_definitions(hal_transport_eth_udp INTERFACE TRANSPORT_ETH_USE_UDP=1)

target_link_libraries(hal_transport_eth_udp INTERFACE
    pico_stdio_usb
    hal_transport
    hal_spi
    pico_unique_id
    peri_w5500_udp
)
