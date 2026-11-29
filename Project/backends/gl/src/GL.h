#pragma once

#if defined(__EMSCRIPTEN__) || defined(__ANDROID__)
#define ERHI_GLES 1
#include <GLES3/gl3.h>
#else
#define ERHI_GLES 0
#include <glad/gl.h>
#endif
