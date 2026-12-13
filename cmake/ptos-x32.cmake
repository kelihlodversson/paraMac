set(CMAKE_SYSTEM_NAME pTOS)
set(CMAKE_SYSTEM_PROCESSOR x86_64)

set(PTOS_SDK_ROOT "" CACHE PATH "pTOS x32 SDK prefix (the directory above bin)")
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES PTOS_SDK_ROOT)

set(ptos_triple x86_64-unknown-ptos-elfx32)
if(PTOS_SDK_ROOT)
    set(CMAKE_C_COMPILER "${PTOS_SDK_ROOT}/bin/${ptos_triple}-gcc")
    set(CMAKE_CXX_COMPILER "${PTOS_SDK_ROOT}/bin/${ptos_triple}-g++")
else()
    find_program(CMAKE_C_COMPILER NAMES ${ptos_triple}-gcc NO_CMAKE_FIND_ROOT_PATH)
    find_program(CMAKE_CXX_COMPILER NAMES ${ptos_triple}-g++ NO_CMAKE_FIND_ROOT_PATH)
endif()
if(NOT CMAKE_C_COMPILER OR NOT EXISTS "${CMAKE_C_COMPILER}" OR
   NOT CMAKE_CXX_COMPILER OR NOT EXISTS "${CMAKE_CXX_COMPILER}")
    message(FATAL_ERROR
        "ParaMac requires the pTOS x32 gcc and g++ drivers. Set PTOS_SDK_ROOT or add their bin directory to PATH. "
        "The x32 SDK 1.0.3 package contains only gcc. The port also needs a target C++ runtime. "
        "See docs/ptos-m1.md.")
endif()

execute_process(COMMAND "${CMAKE_C_COMPILER}" -print-sysroot
    RESULT_VARIABLE ptos_sysroot_status OUTPUT_VARIABLE ptos_sysroot
    OUTPUT_STRIP_TRAILING_WHITESPACE)
if(NOT ptos_sysroot_status EQUAL 0 OR NOT IS_DIRECTORY "${ptos_sysroot}")
    message(FATAL_ERROR "The pTOS x32 compiler did not report an installed sysroot")
endif()
get_filename_component(ptos_sysroot "${ptos_sysroot}" REALPATH)
list(APPEND CMAKE_FIND_ROOT_PATH "${ptos_sysroot}")
list(REMOVE_DUPLICATES CMAKE_FIND_ROOT_PATH)

# CMake's compiler identification links without libstdc++. Check it separately
# with the C++ standard and ABI the port actually needs.
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_LIST_DIR}")
list(REMOVE_DUPLICATES CMAKE_MODULE_PATH)
