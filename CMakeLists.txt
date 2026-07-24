cmake_minimum_required(VERSION 3.16)
project(emulator CXX)

# Require C++20 standard
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# find required libraries
find_package(SDL2 REQUIRED)

set(SOURCES
    src/main.cpp
    src/core/cpu.cpp
    src/devices/framebuffer.cpp
    src/devices/clint.cpp
    src/devices/plic.cpp
)

# target
add_executable(emulator.elf ${SOURCES})

# include directories
target_include_directories(emulator.elf PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${SDL2_INCLUDE_DIRS}
)

# Optimization Flags:
# -O3               : Aggressive optimizations
# -march=native     : CPU-specific vectorization / extensions
# -fomit-frame-pointer : Free up register frame pointer
# -funroll-loops    : Reduce branch overhead
target_compile_options(emulator.elf PRIVATE
    $<$<CONFIG:Release>:-O3;-march=native;-fomit-frame-pointer;-funroll-loops>
    $<$<CONFIG:Debug>:-g;-O0;-Wall;-Wextra>
)

# Enable Link-Time Optimization (LTO) in Release mode
include(CheckIPOSupported)
check_ipo_supported(RESULT ipo_supported OUTPUT ipo_error)
if(ipo_supported)
    set_property(TARGET emulator.elf PROPERTY INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
else()
    message(WARNING "IPO/LTO is not supported by the compiler: ${ipo_error}")
endif()

# Link SDL2 library
target_link_libraries(emulator.elf PRIVATE
    ${SDL2_LIBRARIES}
)