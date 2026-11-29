#pragma once

#include <ERHI/Detail/Backend.h>
#include <ERHI/Instance.h>

#include <array>
#include <atomic>
#include <memory>
#include <vector>

namespace ERHI::detail {

using FeatureStates = std::array<FeatureState, static_cast<size_t>(Feature::Count)>;

struct DeviceState {
    std::unique_ptr<IDevice> impl;
    std::shared_ptr<const Reporter> reporter;
    AdapterInfo adapter;
    FeatureStates states{};
    Limits limits;
    ListMode defaultListMode = ListMode::Immediate;
    EventCallback events;
    struct InstanceState* instance = nullptr;
    size_t backendIndex = 0;
    uint64_t frame = 0;
    bool inFrame = false;
    std::atomic<int> liveObjects{0};
    std::atomic<int> openImmediate{0};
    std::array<std::atomic<bool>, static_cast<size_t>(Feature::Count)> skipWarned{};

    ~DeviceState();
};

inline void WarnOnce(DeviceState& device, Feature feature, const std::string& message) {
    if (!device.skipWarned[static_cast<size_t>(feature)].exchange(true)) device.reporter->Warn(message);
}

inline bool SkipMissing(DeviceState& device, Feature feature, const char* what) {
    if (device.states[static_cast<size_t>(feature)] != FeatureState::Missing) return false;
    WarnOnce(device, feature, std::string(ToString(feature)) + " is Missing on " +
                                  ToString(device.adapter.backend) + "; " + what + " skipped");
    return true;
}

}
