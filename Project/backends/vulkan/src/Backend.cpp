#include "Vk.h"

#include <ERHI/Explicit/Backend.h>
#include <ERHI/Vulkan/Backend.h>

namespace ERHI::Vulkan {

BackendEntry Backend() { return Explicit::MakeBackend("Vulkan", BackendKind::Vulkan, &CreateInstance); }

}
