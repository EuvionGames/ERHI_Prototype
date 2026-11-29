#pragma once
#include "Context.h"
#include "GL.h"

#include <ERHI/Features.h>
#include <ERHI/Limits.h>

#include <string>
#include <vector>

namespace ERHI::GL {

struct Caps {
    Flavor flavor = Flavor::Desktop;
    int major = 0, minor = 0;
    std::string vendor, renderer, version;
    std::vector<std::string> extensions;

    bool debug = false;
    bool anisotropy = false;
    bool programBinary = false;
    bool swapInterval = false;
    bool windowless = false;
    bool s3tc = false, etc2 = false, astc = false;
    bool colorBufferFloat = false;
    Limits limits;

    bool Has(const char* extension) const;
    bool AtLeast(int maj, int min) const { return major > maj || (major == maj && minor >= min); }
};

Caps QueryCaps(Flavor flavor);

class Checklist final : public FeatureChecklist {
public:
    explicit Checklist(const Caps& caps) : c_(caps) {}

    FeatureState DebugNames() const override { return c_.debug ? FeatureState::Native : FeatureState::Missing; }
    FeatureState PresentImmediate() const override {
        return c_.swapInterval ? FeatureState::Native : FeatureState::Missing;
    }
    FeatureState Windowless() const override { return c_.windowless ? FeatureState::Native : FeatureState::Missing; }
    FeatureState BaseVertex() const override {
        return c_.flavor == Flavor::Desktop ? FeatureState::Native : FeatureState::Emulated;
    }
    FeatureState BaseInstance() const override { return FeatureState::Emulated; }
    FeatureState GenerateMips() const override { return FeatureState::Native; }
    FeatureState TextureCopy() const override { return FeatureState::Emulated; }
    FeatureState Blit() const override { return FeatureState::Native; }
    FeatureState AnisotropicFiltering() const override { return Has(c_.anisotropy); }
    FeatureState BorderClamp() const override { return Has(c_.flavor == Flavor::Desktop); }
    FeatureState FloatRenderTargets() const override { return Has(c_.colorBufferFloat); }
    FeatureState TextureBC() const override { return Has(c_.s3tc); }
    FeatureState TextureETC2() const override { return Has(c_.etc2); }
    FeatureState TextureASTC() const override { return Has(c_.astc); }
    FeatureState RecordedLists() const override {
        return c_.flavor == Flavor::Web ? FeatureState::Overheaded : FeatureState::Emulated;
    }
    FeatureState Multisampling() const override { return FeatureState::Native; }
    FeatureState TransientAttachments() const override { return FeatureState::Emulated; }
    FeatureState OcclusionQueries() const override { return FeatureState::Native; }
    FeatureState TimestampQueries() const override { return Has(c_.flavor == Flavor::Desktop); }
    FeatureState PipelineCache() const override {
        return (c_.programBinary || c_.flavor == Flavor::Web) ? FeatureState::Native : FeatureState::Missing;
    }
    FeatureState SeveralSwapchains() const override {
        return c_.flavor == Flavor::Web ? FeatureState::Missing : FeatureState::Emulated;
    }

private:
    static FeatureState Has(bool b) { return b ? FeatureState::Native : FeatureState::Missing; }
    const Caps& c_;
};

}
