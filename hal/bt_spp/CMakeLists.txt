message(STATUS "hal_btspp available at: ${CMAKE_CURRENT_LIST_FILE}")
add_library(hal_btspp INTERFACE)

# Pins of the CYW43 (Pico W, Pico 2 W, Raspberry Pi Radio Module 2): TRANSPORT_BT_GPIO_* in transport_bt_config.h of the
# application (hal_transport_bt, hal/transport/transport_cyw43.h)
if(PICO_BTSTACK_ENABLED)
    target_sources(hal_btspp INTERFACE
        ${CMAKE_CURRENT_SOURCE_DIR}/bl_spp.c
    )
    target_link_libraries(hal_btspp INTERFACE
        pico_stdlib
        pico_btstack_classic
        pico_btstack_cyw43
        pico_cyw43_arch_none
    )
    # btstack_config.h is found by the BTstack sources through this folder
    target_include_directories(hal_btspp INTERFACE
        ${CMAKE_CURRENT_SOURCE_DIR}
    )

endif()

target_include_directories(hal_btspp INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/../..
)
