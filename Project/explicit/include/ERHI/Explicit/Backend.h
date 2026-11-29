#pragma once

#include <ERHI/Backend.h>
#include <ERHI/Buffer.h>
#include <ERHI/Device.h>
#include <ERHI/L1/L1.h>
#include <ERHI/Texture.h>

#include <functional>

namespace ERHI::Explicit {

BackendEntry MakeBackend(const char* name, BackendKind kind, L1::InstanceFactory factory);

L1::Device* GetL1Device(const ERHI::Device& device);
L1::Buffer* GetL1Buffer(const ERHI::Buffer& buffer);
L1::Texture* GetL1Texture(const ERHI::Texture& texture);

bool WithL1(const ERHI::Device& device, const std::function<void(L1::Device&)>& code);

}
