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

# Pins and PIO clock of the CYW43 (Pico W, Pico 2 W, Raspberry Pi Radio Module 2) are set at runtime from the config
# header of the application (TRANSPORT_WIFI_GPIO_* / TRANSPORT_BT_GPIO_*, hal/transport/transport_cyw43.h), needs pico SDK
# 2.1 or newer. The defaults below only initialize the pin table of the SDK, they are needed on boards without own CYW43
# (e.g. pico or pico2 with the RM2, the project sets PICO_CYW43_SUPPORTED to 1 before pico_sdk_init()).
add_library(hal_transport_cyw43 INTERFACE)
target_compile_definitions(hal_transport_cyw43 INTERFACE
    CYW43_PIN_WL_DYNAMIC=1
    CYW43_PIO_CLOCK_DIV_DYNAMIC=1
    CYW43_DEFAULT_PIN_WL_REG_ON=23u
    CYW43_DEFAULT_PIN_WL_DATA_OUT=24u
    CYW43_DEFAULT_PIN_WL_DATA_IN=24u
    CYW43_DEFAULT_PIN_WL_HOST_WAKE=24u
    CYW43_DEFAULT_PIN_WL_CLOCK=29u
    CYW43_DEFAULT_PIN_WL_CS=25u
)

message(STATUS "hal_transport_wifi available at: ${CMAKE_CURRENT_LIST_FILE}")
add_library(hal_transport_wifi INTERFACE)

target_sources(hal_transport_wifi INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/transport_wifi.c
)

target_link_libraries(hal_transport_wifi INTERFACE
    hal_transport_cyw43
    pico_stdio_usb
    pico_unique_id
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
    hal_transport_cyw43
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

# ---- Config headers of the transports
# Each program, which links a transport (also through another library), gets its config header: if the folder of the
# program has no own file, the template of hal/transport/config is copied there at the end of the CMake configuration
# (existing files are never overwritten). The folder of the program is added to its include paths.
set_property(GLOBAL PROPERTY RP2_TRANSPORT_CONFIG_DIR ${CMAKE_CURRENT_SOURCE_DIR}/config)
set_property(GLOBAL PROPERTY RP2_TRANSPORT_CONFIG_MAP
    "hal_transport_wifi=transport_wifi_config.h"
    "hal_transport_bt=transport_bt_config.h"
    "hal_transport_eth_tcp=transport_eth_config.h"
    "hal_transport_eth_udp=transport_eth_config.h"
)

# Collects all libraries of a target (recursively, without generator expressions) into the variable out
function(_rp2_transport_collect_libs target out)
    set(todo ${target})
    set(seen "")
    while(todo)
        list(POP_FRONT todo item)
        if(NOT TARGET ${item} OR item IN_LIST seen)
            continue()
        endif()
        list(APPEND seen ${item})
        get_target_property(type ${item} TYPE)
        set(libs "")
        if(NOT type STREQUAL "INTERFACE_LIBRARY")
            get_target_property(direct ${item} LINK_LIBRARIES)
            if(direct)
                list(APPEND libs ${direct})
            endif()
        endif()
        get_target_property(iface ${item} INTERFACE_LINK_LIBRARIES)
        if(iface)
            list(APPEND libs ${iface})
        endif()
        foreach(lib ${libs})
            if(NOT lib MATCHES "^\\$<")
                list(APPEND todo ${lib})
            endif()
        endforeach()
    endwhile()
    set(${out} ${seen} PARENT_SCOPE)
endfunction()

# Collects the executables of a directory and its subdirectories into the variable out
function(_rp2_transport_collect_executables dir out)
    set(result "")
    get_property(targets DIRECTORY ${dir} PROPERTY BUILDSYSTEM_TARGETS)
    foreach(target ${targets})
        get_target_property(type ${target} TYPE)
        if(type STREQUAL "EXECUTABLE")
            list(APPEND result ${target})
        endif()
    endforeach()
    get_property(subdirs DIRECTORY ${dir} PROPERTY SUBDIRECTORIES)
    foreach(subdir ${subdirs})
        _rp2_transport_collect_executables(${subdir} sub)
        list(APPEND result ${sub})
    endforeach()
    set(${out} ${result} PARENT_SCOPE)
endfunction()

function(rp2_transport_provide_configs)
    get_property(template_dir GLOBAL PROPERTY RP2_TRANSPORT_CONFIG_DIR)
    get_property(config_map GLOBAL PROPERTY RP2_TRANSPORT_CONFIG_MAP)
    _rp2_transport_collect_executables(${CMAKE_SOURCE_DIR} executables)
    foreach(exe ${executables})
        _rp2_transport_collect_libs(${exe} libs)
        get_target_property(exe_dir ${exe} SOURCE_DIR)
        set(needs_include OFF)
        foreach(entry ${config_map})
            string(REPLACE "=" ";" pair "${entry}")
            list(GET pair 0 lib)
            list(GET pair 1 header)
            if(NOT lib IN_LIST libs)
                continue()
            endif()
            set(needs_include ON)
            if(NOT EXISTS ${exe_dir}/${header})
                file(COPY ${template_dir}/${header} DESTINATION ${exe_dir})
                message(WARNING "rp2_runtime_library: ${header} was created in ${exe_dir} (template for ${lib}), please adapt it")
            endif()
        endforeach()
        if(needs_include)
            target_include_directories(${exe} PRIVATE ${exe_dir})
        endif()
    endforeach()
endfunction()

get_property(_rp2_transport_deferred GLOBAL PROPERTY RP2_TRANSPORT_CONFIG_DEFERRED)
if(NOT _rp2_transport_deferred)
    set_property(GLOBAL PROPERTY RP2_TRANSPORT_CONFIG_DEFERRED ON)
    if(CMAKE_VERSION VERSION_LESS 3.19)
        message(STATUS "rp2_runtime_library: CMake < 3.19, copy the config headers of hal/transport/config into the program yourself")
    else()
        cmake_language(DEFER DIRECTORY ${CMAKE_SOURCE_DIR} CALL rp2_transport_provide_configs)
    endif()
endif()
