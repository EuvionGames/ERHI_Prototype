#include <ERHI/Features.h>

namespace ERHI {

FeatureState FeatureChecklist::State(Feature f) const {
    switch (f) {
    case Feature::RecordedLists: return RecordedLists();
    case Feature::L1Access: return L1Access();
    case Feature::Compute: return Compute();
    case Feature::StorageResources: return StorageResources();
    case Feature::MemoryAliasing: return MemoryAliasing();
    case Feature::IndirectDraw: return IndirectDraw();
    case Feature::BaseVertex: return BaseVertex();
    case Feature::BaseInstance: return BaseInstance();
    case Feature::OcclusionQueries: return OcclusionQueries();
    case Feature::TimestampQueries: return TimestampQueries();
    case Feature::SeveralSwapchains: return SeveralSwapchains();
    case Feature::TextureCopy: return TextureCopy();
    case Feature::Blit: return Blit();
    case Feature::GenerateMips: return GenerateMips();
    case Feature::Multisampling: return Multisampling();
    case Feature::TransientAttachments: return TransientAttachments();
    case Feature::DebugNames: return DebugNames();
    case Feature::PipelineCache: return PipelineCache();
    case Feature::AnisotropicFiltering: return AnisotropicFiltering();
    case Feature::CubeMapArrays: return CubeMapArrays();
    case Feature::BorderClamp: return BorderClamp();
    case Feature::FloatRenderTargets: return FloatRenderTargets();
    case Feature::DepthClamp: return DepthClamp();
    case Feature::TextureBC: return TextureBC();
    case Feature::TextureETC2: return TextureETC2();
    case Feature::TextureASTC: return TextureASTC();
    case Feature::PresentMailbox: return PresentMailbox();
    case Feature::PresentImmediate: return PresentImmediate();
    case Feature::ComputeQueue: return ComputeQueue();
    case Feature::CopyQueue: return CopyQueue();
    case Feature::Windowless: return Windowless();
    case Feature::Count: break;
    }
    return FeatureState::Missing;
}

Outcome Match(Policy p, FeatureState s) {
    switch (p) {
    case Policy::Strict:
        return s == FeatureState::Native ? Outcome::Usable : Outcome::Unusable;
    case Policy::Efficient:
        return (s == FeatureState::Native || s == FeatureState::Emulated) ? Outcome::Usable : Outcome::Unusable;
    case Policy::Degrade:
        if (s == FeatureState::Missing) return Outcome::Unusable;
        return s == FeatureState::Overheaded ? Outcome::UsableWarning : Outcome::Usable;
    case Policy::Optional:
        if (s == FeatureState::Missing) return Outcome::Removed;
        return s == FeatureState::Overheaded ? Outcome::UsableWarning : Outcome::Usable;
    case Policy::Disabled:
        return Outcome::Off;
    }
    return Outcome::Unusable;
}

}
