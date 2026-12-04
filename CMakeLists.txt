cmake_minimum_required(VERSION 3.25)
project(LSM VERSION 0.1.0 LANGUAGES CXX)

if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    message(FATAL_ERROR "LSM builds on Linux only.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
include(GNUInstallDirs)

# The LSM app (lsm-launcher) needs GTK 4.6 or newer. AUTO builds it when GTK is found.
set(LSM_LAUNCHER AUTO CACHE STRING "Build the LSM app (lsm-launcher): ON, OFF or AUTO")
set_property(CACHE LSM_LAUNCHER PROPERTY STRINGS ON OFF AUTO)

add_subdirectory(src/lsm)
if(NOT LSM_LAUNCHER STREQUAL "OFF")
    add_subdirectory(src/lsm-launcher)
endif()

include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
