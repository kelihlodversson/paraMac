find_program(PERL_COMMAND perl REQUIRED)
find_program(BISON_COMMAND bison REQUIRED)
find_program(RUBY_EXECUTABLE NAMES ruby ruby3.3 REQUIRED)

file(GLOB api_yaml_files
    CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/../multiversal/defs/*.yaml)

file(GLOB multiversal_ruby_sources
    ${CMAKE_CURRENT_SOURCE_DIR}/../multiversal/*.rb)


set(api_headers)
set(structdump_sources ${CMAKE_CURRENT_BINARY_DIR}/structdump/ReferenceAllStructDumps.cpp)
set(trap_entry_sources ${CMAKE_CURRENT_BINARY_DIR}/trap_entries/ReferenceAllEntries.cpp)
foreach(interfaceModule ${api_yaml_files})
    get_filename_component(base ${interfaceModule} NAME_WE)

        # Special case: MacTypes.h is still around on modern macs.
        # Let's rename our version to avoid conflicts.
    if(${base} STREQUAL MacTypes)
        set(base ExMacTypes)
    endif()
    list(APPEND api_headers ${CMAKE_CURRENT_BINARY_DIR}/api/${base}.h)
    list(APPEND structdump_sources ${CMAKE_CURRENT_BINARY_DIR}/structdump/${base}.cpp)
    list(APPEND trap_entry_sources ${CMAKE_CURRENT_BINARY_DIR}/trap_entries/${base}.cpp)
endforeach()

add_custom_command(
    OUTPUT ${api_headers} ${structdump_sources} ${trap_entry_sources}
    DEPENDS
        ${api_yaml_files}
        ${multiversal_ruby_sources}
    COMMAND ${RUBY_EXECUTABLE} make-multiverse.rb -G Executor -o "${CMAKE_CURRENT_BINARY_DIR}/"
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/../multiversal
)

set(MAP_FILES
        wind/active.map                 ctl/arrow_down_inactive.map
        ctl/arrow_right_active.map      ctl/arrow_up_inactive.map
        wind/ractive.map                wind/zoom.map
        menu/apple.map                  ctl/arrow_left_active.map
        ctl/arrow_right_inactive.map    wind/go_away.map
        ctl/thumb_horiz.map             ctl/arrow_down_active.map
        ctl/arrow_left_inactive.map     ctl/arrow_up_active.map
        wind/grow.map                   ctl/thumb_vert.map
    )
set(GENERATED_FILES)
foreach(mapfile ${MAP_FILES})
    get_filename_component(base ${mapfile} NAME_WE)
    add_custom_command(
        OUTPUT ${base}.cmap
        DEPENDS map_to_c ${mapfile}
        COMMAND $<TARGET_FILE:map_to_c> < ${CMAKE_CURRENT_SOURCE_DIR}/${mapfile} > ${base}.cmap
        )
    list(APPEND GENERATED_FILES ${base}.cmap)
endforeach()


add_custom_command(OUTPUT parse.tab.cpp
        DEPENDS prefs/parse.ypp
        COMMAND ${BISON_COMMAND} ${CMAKE_CURRENT_SOURCE_DIR}/prefs/parse.ypp)
list(APPEND GENERATED_FILES parse.tab.cpp)

add_custom_command(OUTPUT seedtables.ctable
    DEPENDS mkseedtables COMMAND $<TARGET_FILE:mkseedtables> > seedtables.ctable)
add_custom_command(OUTPUT ultable.ctable
    DEPENDS mkultable COMMAND $<TARGET_FILE:mkultable> > ultable.ctable)
add_custom_command(OUTPUT sspairtable.ctable
    DEPENDS mksspairtable COMMAND $<TARGET_FILE:mksspairtable> > sspairtable.ctable)
list(APPEND GENERATED_FILES seedtables.ctable ultable.ctable sspairtable.ctable)

add_custom_command(OUTPUT rawpatstubs.ctable
    DEPENDS quickdraw/makerawblt.pl quickdraw/pat-blitters.tmpl
    COMMAND ${PERL_COMMAND} ${CMAKE_CURRENT_SOURCE_DIR}/quickdraw/makerawblt.pl
        < ${CMAKE_CURRENT_SOURCE_DIR}/quickdraw/pat-blitters.tmpl
        > rawpatstubs.ctable)

add_custom_command(OUTPUT rawsrcstubs.ctable
    DEPENDS quickdraw/makerawblt.pl quickdraw/src-blitters.tmpl
    COMMAND ${PERL_COMMAND} ${CMAKE_CURRENT_SOURCE_DIR}/quickdraw/makerawblt.pl
        < ${CMAKE_CURRENT_SOURCE_DIR}/quickdraw/src-blitters.tmpl
        > rawsrcstubs.ctable)
list(APPEND GENERATED_FILES rawpatstubs.ctable rawsrcstubs.ctable)

list(TRANSFORM GENERATED_FILES PREPEND ${CMAKE_CURRENT_BINARY_DIR}/)
