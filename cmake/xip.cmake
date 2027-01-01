# GNU ld otherwise inherits SHF_WRITE from newlib's .init_array.00000
# and marks the entire XIP code segment RWX. Keep Zephyr's ordering and
# symbols, changing only the output section attribute in our build tree.
set(_base "${ZEPHYR_BASE}")
if(NOT _base)
    set(_base "$ENV{ZEPHYR_BASE}")
endif()
if(NOT _base OR DEFINED BOARD_LINKER_SCRIPT OR NOT BOARD MATCHES "^w6300_evb_pico2")
    return()
endif()
set(_inc "${_base}/include/zephyr")
set(_script "${_inc}/arch/arm/cortex_m/scripts/linker.ld")
set(_rom "${_inc}/linker/common-rom.ld")
set(_init "${_inc}/linker/common-rom/common-rom-init.ld")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_script}" "${_rom}" "${_init}")
file(READ "${_script}" _ld_text)
file(READ "${_rom}" _rom_text)
file(READ "${_init}" _init_text)
if(NOT _init_text MATCHES "SECTION_PROLOGUE\\(init_array,,\\)")
    return()
endif()
string(REPLACE "SECTION_PROLOGUE(init_array,,)"
    "#if defined(CONFIG_XIP) && defined(__GCC_LINKER_CMD__)\n SECTION_PROLOGUE(init_array,(READONLY),)\n#else\n SECTION_PROLOGUE(init_array,,)\n#endif"
    _init_text "${_init_text}")
string(REPLACE "#include <zephyr/linker/common-rom/common-rom-init.ld>" "${_init_text}" _rom_text "${_rom_text}")
string(REPLACE "#include <zephyr/linker/common-rom.ld>" "${_rom_text}" _ld_text "${_ld_text}")
set(BOARD_LINKER_SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/w6300-xip.ld")
file(CONFIGURE OUTPUT "${BOARD_LINKER_SCRIPT}" CONTENT "@_ld_text@" @ONLY)
