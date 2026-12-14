include(CheckCXXSourceCompiles)
# Check link support as well as headers. A freestanding C++ compiler can pass
# an archive-only test even with the target C++ standard library missing.
set(CMAKE_TRY_COMPILE_TARGET_TYPE EXECUTABLE)
check_cxx_source_compiles([=[
    #if !defined(__ptos__) || !defined(__x86_64__) || !defined(__ILP32__)
    #error Expected the native pTOS x32 ABI
    #endif
    #include <span>
    #include <stdexcept>
    #include <string>

    extern "C" int main(int argc, char **argv)
    {
        try
        {
            std::span args(argv, argc);
            throw std::runtime_error(std::string(args.front()));
        }
        catch (const std::exception&)
        {
            return 0;
        }
    }
]=] PARAMAC_PTOS_CXX_LINKS)
if(NOT PARAMAC_PTOS_CXX_LINKS)
    message(FATAL_ERROR
        "The pTOS x32 compiler cannot compile and link a C++20 program with exceptions. "
        "Install ptos-cxx-x86-64 from the same pTOS SDK 1.0.5 release as ptos-sdk-x86-64. "
        "See docs/ptos-m1.md.")
endif()
