cmake_minimum_required(VERSION 3.18)

if(${CMAKE_SOURCE_DIR} STREQUAL ${CMAKE_BINARY_DIR})
    message(FATAL_ERROR "In-source build not allowed (for your own good)")
endif()

# Use packaged CMake modules for use with find_package(...), if and as needed
list(APPEND CMAKE_MODULE_PATH ${CMAKE_CURRENT_LIST_DIR}/cmake)

option(PARAMAC_PTOS_PREFLIGHT_ONLY "Check the pTOS SDK and generate runtime sources" OFF)
option(PARAMAC_HOST_TOOLS_ONLY "Build native source generators only" OFF)
option(PARAMAC_HOST_DEVELOPMENT "Enable hosted builds for development and tests" OFF)
if(PARAMAC_HOST_TOOLS_ONLY AND (CMAKE_TOOLCHAIN_FILE OR DEFINED ENV{CMAKE_TOOLCHAIN_FILE}))
    message(FATAL_ERROR "Use a separate native build directory for PARAMAC_HOST_TOOLS_ONLY")
endif()
if(NOT PARAMAC_HOST_TOOLS_ONLY AND NOT PARAMAC_HOST_DEVELOPMENT
   AND NOT CMAKE_TOOLCHAIN_FILE AND NOT DEFINED ENV{CMAKE_TOOLCHAIN_FILE})
    set(CMAKE_TOOLCHAIN_FILE "${CMAKE_CURRENT_SOURCE_DIR}/cmake/ptos-x32.cmake" CACHE FILEPATH
        "Toolchain for the supported pTOS runtime")
endif()

project(ParaMac VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(CMAKE_SYSTEM_NAME STREQUAL pTOS)
    include(cmake/CheckPTOS.cmake)
    set(PARAMAC_PTOS ON)
    # syn68k and the Toolbox use stack allocation without a libc declaration.
    add_compile_definitions(alloca=__builtin_alloca)
elseif(NOT PARAMAC_HOST_DEVELOPMENT AND NOT PARAMAC_HOST_TOOLS_ONLY)
    message(FATAL_ERROR "Runtime builds target pTOS. Use PARAMAC_HOST_DEVELOPMENT for host-side tests.")
endif()

if(PARAMAC_PTOS_PREFLIGHT_ONLY AND NOT PARAMAC_PTOS)
    message(FATAL_ERROR "PARAMAC_PTOS_PREFLIGHT_ONLY requires the pTOS toolchain")
endif()
include(cmake/HostGenerators.cmake)
if(PARAMAC_PTOS_PREFLIGHT_ONLY)
    include(cmake/GuestCPUs.cmake)
    set_target_properties(syn68k PowerCore PROPERTIES EXCLUDE_FROM_ALL TRUE)
    add_subdirectory(src)
    return()
endif()
if(PARAMAC_HOST_TOOLS_ONLY)
    return()
endif()

option(PARAMAC_ENABLE_CXMON "Build the GPL-2.0-or-later debugger and disassembler" OFF)
option(PARAMAC_ENABLE_CONTROL "Build the hosted agent control server and MCP client" OFF)
if(PARAMAC_PTOS)
    set(lmdb_default OFF)
else()
    set(lmdb_default ON)
endif()
option(PARAMAC_ENABLE_LMDB "Persist LocalVolume file IDs using LMDB" ${lmdb_default})
option(PARAMAC_BUILD_TESTS "Build host-side regression tests" ${PARAMAC_HOST_DEVELOPMENT})

if(WIN32)
    add_compile_definitions(
        # Don't warn if standard C library functions get used.
        # The alternatives suggested by Microsoft are an *optional* part of the
        # standard and many of them are actually not useful for us.
        _CRT_SECURE_NO_WARNINGS

        # Dont't warn if POSIX functions are used by their proper name.
        # There is really no need to rename POSIX standard functions that
        # aren't defined in C standard headers anyway and thus aren't subject
        # to the C standard's rules for naming non-standard identifiers.
        # Microsoft should know better, after all they're supplying <windows.h> as well...
        _CRT_NONSTDC_NO_WARNINGS
    )
endif()

if(CMAKE_GENERATOR STREQUAL "Xcode")
    add_compile_options($<$<CONFIG:Debug,RelWithDebInfo>:-g>)
endif()

enable_testing()

if(PARAMAC_PTOS)
    # The SDK links pt/libc's pthreads by default. CheckPTOS already links a
    # native std::thread probe. FindThreads assumes other POSIX pthread APIs.
    add_library(Threads::Threads INTERFACE IMPORTED)
else()
    find_package(Threads REQUIRED)
endif()
if(PARAMAC_ENABLE_CONTROL)
    find_path(ASIO_INCLUDE_DIR asio.hpp REQUIRED)
    find_package(nlohmann_json 3.11 CONFIG REQUIRED)
    add_library(paramac-control-deps INTERFACE)
    target_include_directories(paramac-control-deps SYSTEM INTERFACE "${ASIO_INCLUDE_DIR}")
    target_include_directories(paramac-control-deps INTERFACE "${PROJECT_SOURCE_DIR}/src")
    target_compile_definitions(paramac-control-deps INTERFACE ASIO_STANDALONE)
    target_link_libraries(paramac-control-deps INTERFACE nlohmann_json::nlohmann_json Threads::Threads)
endif()

if(PARAMAC_ENABLE_LMDB)
    configure_file(lmdbxx/lmdb++.h lmdbxx/lmdb++.h COPYONLY)
    add_library(lmdb
        lmdb/libraries/liblmdb/lmdb.h lmdb/libraries/liblmdb/mdb.c
        lmdb/libraries/liblmdb/midl.h lmdb/libraries/liblmdb/midl.c
        lmdbxx/lmdb++.h)
    target_include_directories(lmdb PUBLIC lmdb/libraries/liblmdb ${CMAKE_CURRENT_BINARY_DIR}/lmdbxx/)
endif()

include(cmrc/CMakeRC.cmake)
if(NOT PARAMAC_PTOS)
    set(browser_resources res/Browser res/Browser.ad res/godata.sav)
endif()
cmrc_add_resource_library(resources
        WHENCE res
        res/System
        res/System.ad
        ${browser_resources}
        res/Printer
        res/Printer.ad
        res/printdef.ini
        res/printers.ini

        res/about/1_License.txt
        res/about/2_Credits.txt
        res/about/3_Tips.txt
    )

include(cmake/GuestCPUs.cmake)
if(PARAMAC_ENABLE_CXMON)
    add_subdirectory(cxmon)
endif()
add_subdirectory(src)
if(PARAMAC_ENABLE_CXMON OR PARAMAC_ENABLE_CONTROL)
    add_subdirectory(tools)
endif()
if(PARAMAC_BUILD_TESTS)
    if(CMAKE_CROSSCOMPILING)
        message(FATAL_ERROR "The hosted CTest suite requires a native test build")
    endif()
    add_subdirectory(tests)
endif()

if(PARAMAC_PTOS)
    return()
endif()

macro(install_qt5_plugin _qt_plugin_name _qt_plugins_var _prefix)
    get_target_property(_qt_plugin_path "${_qt_plugin_name}" LOCATION)
    if(EXISTS "${_qt_plugin_path}")
        get_filename_component(_qt_plugin_file "${_qt_plugin_path}" NAME)
        get_filename_component(_qt_plugin_type "${_qt_plugin_path}" PATH)
        get_filename_component(_qt_plugin_type "${_qt_plugin_type}" NAME)
        set(_qt_plugin_dest "${_prefix}/${_qt_plugin_type}")
        install(FILES "${_qt_plugin_path}"
            DESTINATION "${_qt_plugin_dest}")
        set(${_qt_plugins_var}
            "${${_qt_plugins_var}};\$ENV{DEST_DIR}\${CMAKE_INSTALL_PREFIX}/${_qt_plugin_dest}/${_qt_plugin_file}")
    else()
        message(FATAL_ERROR "QT plugin ${_qt_plugin_name} not found")
    endif()
endmacro()

set(DIRS)
list(APPEND DIRS ${CMAKE_BINARY_DIR})

if(TARGET front-end-qt)
    find_package(Qt6 COMPONENTS Gui REQUIRED)
    get_target_property(QT_GUI_LOCATION Qt6::Gui LOCATION)
    get_filename_component(QT_GUI_LOCATION "${QT_GUI_LOCATION}" PATH)
    list(APPEND DIRS ${QT_GUI_LOCATION})
endif()



set(CPACK_PACKAGE_CONTACT "Wolfgang Thaller <wolfgang.thaller@gmx.net>")
set(CPACK_STRIP_FILES TRUE)
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS YES)
#set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_SOURCE_DIR}/COPYING")
set(CPACK_RESOURCE_FILE_README "${CMAKE_SOURCE_DIR}/README.md")


if(WIN32)
    set(CPACK_GENERATOR "ZIP")

    # This deployment path is Qt 5-specific: it looks up the Qt5 plugin target
    # and uses the LOCATION property, neither of which exists for Qt 6.  Skip
    # it for Qt 6 builds (which need qt_generate_deploy_app_script instead),
    # so that configuring a Qt 6 Windows build does not fail here.
    if(TARGET front-end-qt AND TARGET Qt5::QWindowsIntegrationPlugin)
        install_qt5_plugin("Qt5::QWindowsIntegrationPlugin" QT_PLUGINS "bin/")

        set(APPS "\${CMAKE_INSTALL_PREFIX}/bin/executor.exe")
        install(CODE "include(BundleUtilities)\nfixup_bundle(\"${APPS}\" \"${QT_PLUGINS}\" \"${DIRS}\")")
    endif()

    if(NOT MSVC)
        set(CPACK_SYSTEM_NAME win64-mingw)
    endif()
elseif(APPLE)
    set(CPACK_GENERATOR "DragNDrop")

    option(RUN_FIXUP_BUNDLE YES)
    if(TARGET front-end-qt AND RUN_FIXUP_BUNDLE)
        install_qt5_plugin("Qt5::QCocoaIntegrationPlugin" QT_PLUGINS "Executor 2000.app/Contents/PlugIns")

        set(APPS "\${CMAKE_INSTALL_PREFIX}/Executor\ 2000.app")
        install(CODE "include(BundleUtilities)\nfixup_bundle(\"${APPS}\" \"${QT_PLUGINS}\" \"${DIRS}\")")
    endif()

    set(CPACK_SYSTEM_NAME macOS)
    set(CPACK_DMG_VOLUME_NAME "Executor 2000")
    #set(CPACK_DMG_DS_STORE_SETUP_SCRIPT ${CMAKE_SOURCE_DIR}/icon/CMakeDSStore.applescript)
    set(CPACK_DMG_DS_STORE ${CMAKE_SOURCE_DIR}/icon/DS_Store)
else()
    set(CPACK_GENERATOR "TBZ2")
endif()


include(CPack)
