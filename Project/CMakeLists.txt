cmake_minimum_required(VERSION 3.24)
project(ERHI VERSION 0.3.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(cmake/ERHIModule.cmake)
include(tools/shaders/ERHIShaders.cmake)

option(ERHI_WITH_GL "Build ERHI_GL" ON)
option(ERHI_WITH_VULKAN "Build ERHI_Vulkan with L1 and Explicit" OFF)

add_subdirectory(l2)

if(ERHI_WITH_GL)
    add_subdirectory(backends/gl)
endif()

if(ERHI_WITH_VULKAN)
    add_subdirectory(l1)
    add_subdirectory(explicit)
    add_subdirectory(backends/vulkan)
endif()
