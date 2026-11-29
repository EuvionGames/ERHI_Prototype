#include "Caps.h"

#include <algorithm>
#include <cstring>
#include <initializer_list>
#include <string>

#ifndef GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT 0x84FF
#endif

namespace ERHI::GL {

bool Caps::Has(const char* extension) const {
    return std::find(extensions.begin(), extensions.end(), extension) != extensions.end();
}

static const char* Str(GLenum name) {
    const GLubyte* s = glGetString(name);
    return s ? reinterpret_cast<const char*>(s) : "";
}

static uint32_t Int(GLenum name) {
    GLint v = 0;
    glGetIntegerv(name, &v);
    return v > 0 ? static_cast<uint32_t>(v) : 0;
}

Caps QueryCaps(Flavor flavor) {
    Caps c;
    c.flavor = flavor;
    c.vendor = Str(GL_VENDOR);
    c.renderer = Str(GL_RENDERER);
    c.version = Str(GL_VERSION);
    GLint major = 0, minor = 0;
    glGetIntegerv(GL_MAJOR_VERSION, &major);
    glGetIntegerv(GL_MINOR_VERSION, &minor);
    c.major = major;
    c.minor = minor;

    GLint count = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &count);
    for (GLint i = 0; i < count; ++i) {
        const GLubyte* e = glGetStringi(GL_EXTENSIONS, static_cast<GLuint>(i));
        if (e) c.extensions.emplace_back(reinterpret_cast<const char*>(e));
    }

    if (flavor == Flavor::Desktop) {
        c.debug = c.AtLeast(4, 3) || c.Has("GL_KHR_debug");
        c.programBinary = c.AtLeast(4, 1) || c.Has("GL_ARB_get_program_binary");
    } else if (flavor == Flavor::ES) {
        c.debug = c.Has("GL_KHR_debug");
        c.programBinary = true;
    }
    c.anisotropy = c.Has("GL_EXT_texture_filter_anisotropic") || c.Has("EXT_texture_filter_anisotropic") ||
                   c.Has("GL_ARB_texture_filter_anisotropic");

    auto any = [&](std::initializer_list<const char*> names) {
        for (const char* n : names) {
            if (c.Has(n) || c.Has((std::string("GL_") + n).c_str())) return true;
        }
        return false;
    };
    c.s3tc = any({"EXT_texture_compression_s3tc", "WEBGL_compressed_texture_s3tc"});
    c.etc2 = flavor == Flavor::ES || c.AtLeast(4, 3) || any({"ARB_ES3_compatibility", "WEBGL_compressed_texture_etc"});
    c.astc = any({"KHR_texture_compression_astc_ldr", "WEBGL_compressed_texture_astc"});
    c.colorBufferFloat = flavor == Flavor::Desktop || any({"EXT_color_buffer_float"});

    Limits& l = c.limits;
    l[Limit::MaxTextureSize2D] = Int(GL_MAX_TEXTURE_SIZE);
    l[Limit::MaxTextureSizeCube] = Int(GL_MAX_CUBE_MAP_TEXTURE_SIZE);
    l[Limit::MaxTextureLayers] = Int(GL_MAX_ARRAY_TEXTURE_LAYERS);
    l[Limit::MaxColorAttachments] = std::min(Int(GL_MAX_COLOR_ATTACHMENTS), Int(GL_MAX_DRAW_BUFFERS));
    l[Limit::MaxVertexAttributes] = Int(GL_MAX_VERTEX_ATTRIBS);
    l[Limit::MaxVertexBuffers] = Int(GL_MAX_VERTEX_ATTRIBS);
    l[Limit::MaxUniformBufferSize] = Int(GL_MAX_UNIFORM_BLOCK_SIZE);
    l[Limit::MaxConstantsSize] = 128;
    l[Limit::MaxSamples] = Int(GL_MAX_SAMPLES);
    l[Limit::MaxBoundTextures] = std::min<uint32_t>(Int(GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS), 32);
    if (c.anisotropy) {
        GLfloat a = 1;
        glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &a);
        l[Limit::MaxAnisotropy] = static_cast<uint32_t>(a);
    } else {
        l[Limit::MaxAnisotropy] = 1;
    }
    while (glGetError() != GL_NO_ERROR) {
    }
    return c;
}

}
