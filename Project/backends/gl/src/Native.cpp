#include "Device.h"

#include <ERHI/Detail/State.h>
#include <ERHI/GL/Native.h>

namespace ERHI::GL {

void* NativeContext(const ERHI::Device& device) {
    if (!device) return nullptr;
    auto* gl = dynamic_cast<GL::Device*>(device.Internal()->impl.get());
    return gl ? gl->GetContext().NativeHandle() : nullptr;
}

}
