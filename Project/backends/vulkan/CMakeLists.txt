include(FetchContent)
FetchContent_Declare(VulkanHeaders
    GIT_REPOSITORY https://github.com/KhronosGroup/Vulkan-Headers.git
    GIT_TAG vulkan-sdk-1.3.296.0
    GIT_SHALLOW TRUE
    SOURCE_SUBDIR do-not-build)
FetchContent_Declare(volk
    GIT_REPOSITORY https://github.com/zeux/volk.git
    GIT_TAG vulkan-sdk-1.3.296.0
    GIT_SHALLOW TRUE
    SOURCE_SUBDIR do-not-build)
FetchContent_MakeAvailable(VulkanHeaders volk)

erhi_module(Vulkan
    SOURCES
        src/Backend.cpp
        src/Commands.cpp
        src/Device.cpp
        src/Formats.cpp
        src/Instance.cpp
        src/Module.cpp
        src/Swapchain.cpp
        ${volk_SOURCE_DIR}/volk.c
    PUBLIC_DEPS ERHI::L2 ERHI::L1 ERHI::Explicit
)
target_include_directories(ERHI_Vulkan PRIVATE ${vulkanheaders_SOURCE_DIR}/include ${volk_SOURCE_DIR})
target_compile_definitions(ERHI_Vulkan PRIVATE VK_NO_PROTOTYPES)
if(WIN32)
    target_compile_definitions(ERHI_Vulkan PRIVATE VK_USE_PLATFORM_WIN32_KHR WIN32_LEAN_AND_MEAN NOMINMAX)
elseif(ANDROID)
    target_compile_definitions(ERHI_Vulkan PRIVATE VK_USE_PLATFORM_ANDROID_KHR)
    target_link_libraries(ERHI_Vulkan PRIVATE android dl)
endif()
set_source_files_properties(${volk_SOURCE_DIR}/volk.c PROPERTIES COMPILE_OPTIONS "-w")
if(NOT MSVC)
    target_compile_options(ERHI_Vulkan PRIVATE -Wno-missing-field-initializers)
endif()
