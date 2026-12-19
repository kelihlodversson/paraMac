set(PTOS_NATIVE_INCLUDE_DIR "" CACHE PATH "Directory containing the pTOS CUIS/CDIS headers")

add_library(front-end-ptos clipboard.cpp native.cpp ptos.cpp surfaces.cpp)
target_include_directories(front-end-ptos PUBLIC .)
target_link_libraries(front-end-ptos PUBLIC romlib)

# SDK 1.0.7 needs the public include directory from the matching kernel.
# Use -idirafter so kernel headers cannot shadow standard libc headers.
if(PTOS_NATIVE_INCLUDE_DIR)
    target_compile_options(front-end-ptos PRIVATE "-idirafter" "${PTOS_NATIVE_INCLUDE_DIR}")
endif()
