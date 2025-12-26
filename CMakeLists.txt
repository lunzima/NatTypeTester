cmake_minimum_required(VERSION 3.15)
project(NatTypeTester LANGUAGES CXX)

# Use C++14
set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Allow out-of-source builds
if (CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
    message(WARNING "It's recommended to build out-of-source: mkdir build && cd build && cmake ..")
endif()

# Collect sources - exclude specific directories
file(GLOB NAT_SOURCES
    "${CMAKE_SOURCE_DIR}/*.cpp"
)

# Remove unwanted sources (Windows GUI files, WinStun, test files, etc.)
list(FILTER NAT_SOURCES EXCLUDE REGEX ".*CMakeCXXCompilerId\\.cpp")
list(FILTER NAT_SOURCES EXCLUDE REGEX ".*/MainDlg\\.cpp$")
list(FILTER NAT_SOURCES EXCLUDE REGEX ".*/WinMain\\.cpp$")
# Note: UnitTests.cpp is now included for RunBasicModuleUnitTests() function

add_executable(${PROJECT_NAME} ${NAT_SOURCES})

# Include directories (project root so includes like "Config.h" work)
target_include_directories(${PROJECT_NAME} PRIVATE "${CMAKE_SOURCE_DIR}")

# Linux/Unix specific configuration
# Note: This CMakeLists.txt is optimized for Linux builds
# For Windows builds, use the Visual Studio solution (NatTypeTester.sln)

find_package(Threads REQUIRED)
target_link_libraries(${PROJECT_NAME} PRIVATE Threads::Threads)

# Add rt library if available (for POSIX realtime extensions)
find_library(LIBRT rt)
if(LIBRT)
    target_link_libraries(${PROJECT_NAME} PRIVATE ${LIBRT})
endif()

# Add dl library if available (for dynamic loading)
find_library(LIBDL dl)
if(LIBDL)
    target_link_libraries(${PROJECT_NAME} PRIVATE ${LIBDL})
endif()

# Compiler warnings - suppress specific warnings for Linux build
target_compile_options(${PROJECT_NAME} PRIVATE 
    -Wall -Wextra -Wpedantic
    -Wno-unused-parameter
    -Wno-unused-function
    -Wno-sign-compare
)

# Install
install(TARGETS ${PROJECT_NAME} RUNTIME DESTINATION bin)

# Enable testing support
enable_testing()

# Build information
message(STATUS "  NatTypeTester - Linux Build Configuration")
message(STATUS "Project: ${PROJECT_NAME}")
message(STATUS "C++ Standard: C++${CMAKE_CXX_STANDARD}")
message(STATUS "Build Type: ${CMAKE_BUILD_TYPE}")
message(STATUS "Compiler: ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")
message(STATUS "")

# List source files
list(LENGTH NAT_SOURCES src_count)
message(STATUS "Source files (${src_count} total):")
foreach(src ${NAT_SOURCES})
    get_filename_component(src_name ${src} NAME)
    message(STATUS "  ? ${src_name}")
endforeach()
message(STATUS "")

# Build instructions
message(STATUS "Build commands:")
message(STATUS "  cmake -S . -B build -DCMAKE_BUILD_TYPE=Release")
message(STATUS "  cmake --build build -j")
message(STATUS "")
message(STATUS "For WSL builds from Windows:")
message(STATUS "  Use build-linux-wsl.bat")
message(STATUS "")
