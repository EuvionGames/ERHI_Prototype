#pragma once

#include <ERHI/Detail/State.h>

#include <memory>
#include <vector>

namespace ERHI::detail {

struct BackendSlot {
    BackendEntry entry;
    std::unique_ptr<IBackendInstance> instance;
};

struct AdapterRecord {
    size_t backend = 0;
    const SurfaceState* surface = nullptr;
    std::unique_ptr<IAdapter> impl;
};

struct InstanceState {
    std::shared_ptr<const Reporter> reporter;
    std::vector<BackendSlot> backends;
    std::vector<std::unique_ptr<AdapterRecord>> adapters;
    int liveDevices = 0;
};

struct SurfaceState {
    InstanceState* instance = nullptr;
    NativeWindow window;
    std::vector<std::unique_ptr<ISurface>> perBackend;
    std::vector<bool> tried;
};

}
