cmake_minimum_required(VERSION 3.22)

# Zephyr v4.5.1 spi_bitbang does not serialize callers, which can hang the board.
option(W6300_GPIO_SPI "Use the Zephyr GPIO SPI driver instead of PIO" OFF)
if(NOT W6300_GPIO_SPI AND NOT DEFINED DTC_OVERLAY_FILE)
    set(DTC_OVERLAY_FILE
        "${CMAKE_CURRENT_SOURCE_DIR}/app.overlay;${CMAKE_CURRENT_SOURCE_DIR}/config/pio.overlay")
endif()
list(APPEND EXTRA_ZEPHYR_MODULES "${CMAKE_CURRENT_SOURCE_DIR}")
include(cmake/xip.cmake)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(w6300_opener)

set(OPENER ${CMAKE_CURRENT_SOURCE_DIR}/upstream/OpENer/source/src)
if(NOT EXISTS "${OPENER}/opener_api.h")
    message(FATAL_ERROR "Run git submodule update --init")
endif()
set(OPENER_TICK_MS 10)
if(CONFIG_OPENER_IO_TICK_1MS)
    set(OPENER_TICK_MS 1)
endif()
set(OPENER_CONFIG_DIR "${CMAKE_CURRENT_BINARY_DIR}/opener-config")
include(cmake/opener_tick.cmake)
opener_configure_tick("${OPENER}/ports/POSIX/sample_application" "${OPENER_CONFIG_DIR}" "${OPENER_TICK_MS}")
opener_configure_eds("${CMAKE_CURRENT_SOURCE_DIR}/eds/W6300-Virtual-IO.eds"
    "${CMAKE_CURRENT_BINARY_DIR}/W6300-Virtual-IO.eds" "${OPENER_TICK_MS}")
set(W6300_IO_BACKEND "src/virtual_io.c;src/io_platform.c;src/usb_io.c" CACHE STRING "Sources implementing io_hal.h")
file(GLOB opener_sources CONFIGURE_DEPENDS
    "${OPENER}/cip/*.c" "${OPENER}/enet_encap/*.c" "${OPENER}/utils/*.c")
target_sources(app PRIVATE src/main.c src/port.c src/application.c src/usb_device.c src/eip_status.c src/tcp_guard.c
    ${W6300_IO_BACKEND} ${opener_sources}
    ${OPENER}/ports/generic_networkhandler.c ${OPENER}/ports/socket_timer.c)
target_include_directories(app PRIVATE "${OPENER_CONFIG_DIR}" src ${OPENER} ${OPENER}/cip
    ${OPENER}/enet_encap ${OPENER}/utils ${OPENER}/ports
    ${OPENER}/ports/POSIX ${OPENER}/ports/POSIX/sample_application)
target_compile_definitions(app PRIVATE RESTRICT=restrict PC_OPENER_ETHERNET_BUFFER_SIZE=2048
    OPENER_CONSUMED_DATA_HAS_RUN_IDLE_HEADER)
set_source_files_properties("${OPENER}/ports/generic_networkhandler.c" PROPERTIES
    COMPILE_DEFINITIONS TCP_GUARD_WRAP
    COMPILE_OPTIONS "-include;${CMAKE_CURRENT_SOURCE_DIR}/src/zephyr_socket_compat.h;-include;${CMAKE_CURRENT_SOURCE_DIR}/src/tcp_guard.h")

zephyr_ld_options(-Wl,--wrap=NotifyMessageRouter -Wl,--wrap=CheckIoConnectionEvent -Wl,--wrap=RunIdleChanged)

# Zephyr supplies -O2 via the interface target. Source flags follow it.
if(CONFIG_SPEED_OPTIMIZATIONS AND CMAKE_C_COMPILER_ID STREQUAL "GNU")
    get_target_property(speed_sources app SOURCES)
    set_property(SOURCE ${speed_sources} APPEND PROPERTY COMPILE_OPTIONS -O3)
endif()
