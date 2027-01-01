# Register the board's PIO controller before Zephyr collects driver libraries.
if(CONFIG_W6300_PIO)
    set(pio_sources
        ${CMAKE_CURRENT_LIST_DIR}/../src/w6300_pio.c
        ${CMAKE_CURRENT_LIST_DIR}/../src/w6300_frame.c)
    target_sources(drivers__spi PRIVATE ${pio_sources})
    if(CONFIG_SPEED_OPTIMIZATIONS AND CMAKE_C_COMPILER_ID STREQUAL "GNU")
        set_property(SOURCE ${pio_sources} TARGET_DIRECTORY drivers__spi
                     APPEND PROPERTY COMPILE_OPTIONS -O3)
    endif()
endif()
