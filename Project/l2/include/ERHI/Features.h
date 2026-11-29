#pragma once
#include <cstdint>
#include <vector>

namespace ERHI {

enum class FeatureState : uint8_t {
    Native,
    Emulated,
    Overheaded,
    Missing,
};

enum class Policy : uint8_t {
    Strict,
    Efficient,
    Degrade,
    Optional,
    Disabled,
};

enum class Feature : uint16_t {
    RecordedLists,
    L1Access,
    Compute,
    StorageResources,
    MemoryAliasing,
    IndirectDraw,
    BaseVertex,
    BaseInstance,
    OcclusionQueries,
    TimestampQueries,
    SeveralSwapchains,
    TextureCopy,
    Blit,
    GenerateMips,
    Multisampling,
    TransientAttachments,
    DebugNames,
    PipelineCache,
    AnisotropicFiltering,
    CubeMapArrays,
    BorderClamp,
    FloatRenderTargets,
    DepthClamp,
    TextureBC,
    TextureETC2,
    TextureASTC,
    PresentMailbox,
    PresentImmediate,
    ComputeQueue,
    CopyQueue,
    Windowless,
    Count
};

const char* ToString(Feature);
const char* ToString(FeatureState);
const char* ToString(Policy);

class FeatureChecklist {
public:
    virtual ~FeatureChecklist() = default;

    virtual FeatureState RecordedLists() const { return FeatureState::Missing; }
    virtual FeatureState L1Access() const { return FeatureState::Missing; }
    virtual FeatureState Compute() const { return FeatureState::Missing; }
    virtual FeatureState StorageResources() const { return FeatureState::Missing; }
    virtual FeatureState MemoryAliasing() const { return FeatureState::Missing; }
    virtual FeatureState IndirectDraw() const { return FeatureState::Missing; }
    virtual FeatureState BaseVertex() const { return FeatureState::Missing; }
    virtual FeatureState BaseInstance() const { return FeatureState::Missing; }
    virtual FeatureState OcclusionQueries() const { return FeatureState::Missing; }
    virtual FeatureState TimestampQueries() const { return FeatureState::Missing; }
    virtual FeatureState SeveralSwapchains() const { return FeatureState::Missing; }
    virtual FeatureState TextureCopy() const { return FeatureState::Missing; }
    virtual FeatureState Blit() const { return FeatureState::Missing; }
    virtual FeatureState GenerateMips() const { return FeatureState::Missing; }
    virtual FeatureState Multisampling() const { return FeatureState::Missing; }
    virtual FeatureState TransientAttachments() const { return FeatureState::Missing; }
    virtual FeatureState DebugNames() const { return FeatureState::Missing; }
    virtual FeatureState PipelineCache() const { return FeatureState::Missing; }
    virtual FeatureState AnisotropicFiltering() const { return FeatureState::Missing; }
    virtual FeatureState CubeMapArrays() const { return FeatureState::Missing; }
    virtual FeatureState BorderClamp() const { return FeatureState::Missing; }
    virtual FeatureState FloatRenderTargets() const { return FeatureState::Missing; }
    virtual FeatureState DepthClamp() const { return FeatureState::Missing; }
    virtual FeatureState TextureBC() const { return FeatureState::Missing; }
    virtual FeatureState TextureETC2() const { return FeatureState::Missing; }
    virtual FeatureState TextureASTC() const { return FeatureState::Missing; }
    virtual FeatureState PresentMailbox() const { return FeatureState::Missing; }
    virtual FeatureState PresentImmediate() const { return FeatureState::Missing; }
    virtual FeatureState ComputeQueue() const { return FeatureState::Missing; }
    virtual FeatureState CopyQueue() const { return FeatureState::Missing; }
    virtual FeatureState Windowless() const { return FeatureState::Missing; }

    FeatureState State(Feature f) const;
};

struct FeatureRequest {
    Feature feature;
    Policy policy;
};

enum class Outcome : uint8_t {
    Usable,
    UsableWarning,
    Removed,
    Off,
    Unusable,
};

Outcome Match(Policy, FeatureState);
const char* ToString(Outcome);

}
