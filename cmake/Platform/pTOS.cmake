# The first ParaMac target links static ELF executables with the SDK driver.
set(CMAKE_EXECUTABLE_SUFFIX ".elf")
set_property(GLOBAL PROPERTY TARGET_SUPPORTS_SHARED_LIBS FALSE)
