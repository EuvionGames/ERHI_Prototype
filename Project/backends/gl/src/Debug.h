#pragma once
#include "Caps.h"

#include <ERHI/Detail/Backend.h>

namespace ERHI::GL::Debug {

void Install(const Caps& caps, const detail::Reporter* reporter);

void PushGroup(const Caps& caps, const char* name);
void PopGroup(const Caps& caps);
void Label(const Caps& caps, GLenum identifier, GLuint object, const char* name);

}
