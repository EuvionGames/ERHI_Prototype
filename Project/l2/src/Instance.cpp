#include "InstanceState.h"

#include <algorithm>
#include <cstdio>
#include <string>

namespace ERHI {
namespace detail {

void Reporter::Send(Severity s, std::string_view m) const {
    if (cb_) {
        cb_(s, m);
    } else if (s != Severity::Info) {
        std::fprintf(stderr, "ERHI %s: %.*s\n", ToString(s), static_cast<int>(m.size()), m.data());
    }
}

DeviceState::~DeviceState() {
    impl.reset();
    if (instance) --instance->liveDevices;
}

static int TypeRank(AdapterType t) {
    switch (t) {
    case AdapterType::Discrete: return 0;
    case AdapterType::Integrated: return 1;
    case AdapterType::Unknown: return 2;
    case AdapterType::Software: return 3;
    }
    return 4;
}

}

using namespace detail;


Surface::Surface() = default;
Surface::~Surface() = default;
Surface::Surface(Surface&&) noexcept = default;
Surface& Surface::operator=(Surface&&) noexcept = default;

const NativeWindow& Surface::Window() const { return s_->window; }


const AdapterInfo& Adapter::Info() const { return r_->impl->Info(); }
const FeatureChecklist& Adapter::Features() const { return r_->impl->Features(); }
const Limits& Adapter::GetLimits() const { return r_->impl->GetLimits(); }


Instance::Instance() = default;
Instance::~Instance() {
    if (s_ && s_->liveDevices > 0) {
        s_->reporter->Error("Instance destroyed while " + std::to_string(s_->liveDevices) +
                            " device(s) still exist; destroy devices first");
    }
}
Instance::Instance(Instance&&) noexcept = default;
Instance& Instance::operator=(Instance&&) noexcept = default;

Instance Instance::Create(const InstanceDesc& desc) {
    auto state = std::make_unique<InstanceState>();
    state->reporter = std::make_shared<Reporter>(desc.messages, desc.validation);
    const Reporter& r = *state->reporter;

    for (const BackendEntry& e : desc.backends) {
        if (e.interfaceVersion != InterfaceVersion) {
            r.Warn(std::string("backend ") + e.name + " was built against interface version " +
                   std::to_string(e.interfaceVersion) + ", this ERHI_L2 has " +
                   std::to_string(InterfaceVersion) + "; skipping it");
            continue;
        }
        if (!e.create) {
            r.Warn(std::string("backend ") + e.name + " has no create function; skipping it");
            continue;
        }
        BackendCreateInfo info{&r, &desc};
        std::unique_ptr<IBackendInstance> inst = e.create(info);
        if (!inst) {
            r.Warn(std::string("backend ") + e.name + " could not start; skipping it");
            continue;
        }
        state->backends.push_back({e, std::move(inst)});
    }

    if (state->backends.empty()) {
        r.Error("no backend in InstanceDesc::backends could start");
        return {};
    }
    Instance result;
    result.s_ = std::move(state);
    return result;
}

Surface Instance::CreateSurface(const NativeWindow& window) {
    if (!s_) return {};
    if (window.kind == NativeWindow::Kind::None) {
        s_->reporter->Error("CreateSurface: the NativeWindow is empty");
        return {};
    }
    Surface result;
    result.s_ = std::make_unique<SurfaceState>();
    result.s_->instance = s_.get();
    result.s_->window = window;
    result.s_->perBackend.resize(s_->backends.size());
    result.s_->tried.resize(s_->backends.size(), false);
    return result;
}

std::vector<Adapter> Instance::EnumerateAdapters(const Surface* compatible) {
    std::vector<Adapter> result;
    if (!s_) return result;
    SurfaceState* surface = (compatible && *compatible) ? compatible->s_.get() : nullptr;

    for (size_t b = 0; b < s_->backends.size(); ++b) {
        bool known = false;
        for (const auto& rec : s_->adapters) {
            if (rec->backend == b && rec->surface == surface) {
                result.push_back(Adapter(rec.get()));
                known = true;
            }
        }
        if (known) continue;

        BackendSlot& slot = s_->backends[b];
        ISurface* native = nullptr;
        if (surface) {
            if (!surface->tried[b]) {
                surface->tried[b] = true;
                surface->perBackend[b] = slot.instance->CreateSurface(surface->window);
                if (!surface->perBackend[b]) {
                    s_->reporter->Info(std::string(slot.entry.name) + ": cannot use this window; skipping");
                }
            }
            native = surface->perBackend[b].get();
            if (!native) continue;
        }

        std::vector<std::unique_ptr<IAdapter>> found = slot.instance->EnumerateAdapters(native);
        std::stable_sort(found.begin(), found.end(), [](const auto& a, const auto& c) {
            return TypeRank(a->Info().type) < TypeRank(c->Info().type);
        });
        for (auto& a : found) {
            auto rec = std::make_unique<AdapterRecord>();
            rec->backend = b;
            rec->surface = surface;
            rec->impl = std::move(a);
            result.push_back(Adapter(rec.get()));
            s_->adapters.push_back(std::move(rec));
        }
    }
    return result;
}

static bool Evaluate(const Reporter& r, const DeviceDesc& desc, IAdapter& adapter, bool windowless,
                     DeviceCreateInfo& info, FeatureStates& states, std::string& why) {
    const FeatureChecklist& list = adapter.Features();
    const std::string who = adapter.Info().name + " (" + ToString(adapter.Info().backend) + ")";

    for (size_t i = 0; i < states.size(); ++i) {
        states[i] = list.State(static_cast<Feature>(i));
        info.enabled[i] = states[i] != FeatureState::Missing;
    }

    std::vector<FeatureRequest> requests = desc.features;
    if (windowless) requests.push_back({Feature::Windowless, Policy::Degrade});

    std::vector<std::string> warnings;
    for (const FeatureRequest& req : requests) {
        const size_t i = static_cast<size_t>(req.feature);
        const Outcome o = Match(req.policy, states[i]);
        switch (o) {
        case Outcome::Usable: break;
        case Outcome::UsableWarning:
            warnings.push_back(std::string(ToString(req.feature)) + " is Overheaded on " + who);
            break;
        case Outcome::Removed:
        case Outcome::Off:
            states[i] = FeatureState::Missing;
            info.enabled[i] = false;
            break;
        case Outcome::Unusable:
            why = who + ": " + ToString(req.feature) + " is " + ToString(states[i]) + ", policy " +
                  ToString(req.policy);
            return false;
        }
    }

    info.limits = adapter.GetLimits();
    for (const LimitRequest& req : desc.limits) {
        const uint32_t have = info.limits[req.limit];
        if (req.value <= have) continue;
        const std::string what = std::string(ToString(req.limit)) + " " + std::to_string(req.value) +
                                 " requested, " + std::to_string(have) + " available on " + who;
        switch (req.policy) {
        case LimitPolicy::Required:
            why = what + " (Required)";
            return false;
        case LimitPolicy::Simulated:
            warnings.push_back(what + "; no simulation exists for it, clamped");
            break;
        case LimitPolicy::Clamped:
            warnings.push_back(what + "; clamped");
            break;
        }
    }

    for (const std::string& w : warnings) r.Warn(w);
    return true;
}

void Instance::CreateDevice(const DeviceDesc& desc, std::function<void(Device)> done) {
    if (!s_) {
        done(Device{});
        return;
    }
    const Reporter& r = *s_->reporter;
    const bool windowless = desc.surface == nullptr || !*desc.surface;

    std::vector<Adapter> candidates;
    if (desc.adapter) {
        candidates.push_back(*desc.adapter);
    } else {
        candidates = EnumerateAdapters(desc.surface);
    }

    std::string reasons;
    for (const Adapter& a : candidates) {
        AdapterRecord* rec = const_cast<AdapterRecord*>(a.r_);
        DeviceCreateInfo info;
        info.desc = &desc;
        info.reporter = &r;
        info.surface = (!windowless && desc.surface->s_->instance == s_.get())
                           ? desc.surface->s_->perBackend[rec->backend].get()
                           : nullptr;
        if (!windowless && !info.surface) {
            reasons += "\n  " + a.Info().name + ": no surface for this window";
            continue;
        }

        FeatureStates states{};
        std::string why;
        if (!Evaluate(r, desc, *rec->impl, windowless, info, states, why)) {
            r.Info("skipping " + why);
            reasons += "\n  " + why;
            continue;
        }

        std::unique_ptr<IDevice> impl = rec->impl->CreateDevice(info);
        if (!impl) {
            reasons += "\n  " + a.Info().name + ": device creation failed";
            continue;
        }

        auto ds = std::make_unique<DeviceState>();
        ds->impl = std::move(impl);
        ds->reporter = s_->reporter;
        ds->adapter = a.Info();
        ds->states = states;
        ds->limits = info.limits;
        ds->events = desc.events;
        ds->instance = s_.get();
        ds->backendIndex = rec->backend;
        ds->defaultListMode = desc.defaultListMode == ListMode::BackendDefault ? rec->impl->DefaultListMode()
                                                                                : desc.defaultListMode;
        if (ds->defaultListMode == ListMode::Recorded &&
            states[static_cast<size_t>(Feature::RecordedLists)] == FeatureState::Overheaded) {
            r.Warn("Recorded lists are Overheaded on " + a.Info().name +
                   ": commands are stored and replayed on one thread");
        }
        ++s_->liveDevices;
        r.Info("device created on " + a.Info().name + " (" + ToString(a.Info().backend) + ")");

        Device d;
        d.s_ = std::move(ds);
        done(std::move(d));
        return;
    }

    r.Error("no usable backend for this device:" + (reasons.empty() ? std::string(" no adapters") : reasons));
    done(Device{});
}

}
