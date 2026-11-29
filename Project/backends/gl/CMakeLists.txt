erhi_module(GL
    SOURCES
        src/Backend.cpp
        src/Caps.cpp
        src/CommandList.cpp
        src/Debug.cpp
        src/Module.cpp
        src/Native.cpp
        src/Readback.cpp
        src/Resources.cpp
        src/Textures.cpp
    PUBLIC_DEPS ERHI::L2
)

if(WIN32)
    target_sources(ERHI_GL PRIVATE
        src/ContextWin32.cpp
        external/glad/src/gl.c
        external/glad/src/wgl.c)
    target_include_directories(ERHI_GL PRIVATE external/glad/include)
    target_link_libraries(ERHI_GL PRIVATE gdi32 opengl32)
elseif(EMSCRIPTEN)
    target_sources(ERHI_GL PRIVATE src/ContextWeb.cpp)
    target_link_options(ERHI_GL INTERFACE "-sMIN_WEBGL_VERSION=2" "-sMAX_WEBGL_VERSION=2")
elseif(ANDROID)
    target_sources(ERHI_GL PRIVATE src/ContextEGL.cpp)
    target_link_libraries(ERHI_GL PRIVATE EGL GLESv3 android)
else()
    message(FATAL_ERROR "ERHI_GL: no context code for this platform yet")
endif()
