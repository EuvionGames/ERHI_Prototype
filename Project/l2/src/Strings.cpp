#include <ERHI/Backend.h>
#include <ERHI/Device.h>
#include <ERHI/Features.h>
#include <ERHI/Limits.h>
#include <ERHI/Message.h>

namespace ERHI {

const char* ToString(Severity s) {
    switch (s) {
    case Severity::Info: return "info";
    case Severity::Warning: return "warning";
    case Severity::Error: return "error";
    }
    return "?";
}

const char* ToString(BackendKind k) {
    switch (k) {
    case BackendKind::Null: return "Null";
    case BackendKind::GL: return "GL";
    case BackendKind::Vulkan: return "Vulkan";
    case BackendKind::D3D12: return "D3D12";
    case BackendKind::Metal: return "Metal";
    case BackendKind::WebGPU: return "WebGPU";
    }
    return "?";
}

const char* ToString(FeatureState s) {
    switch (s) {
    case FeatureState::Native: return "Native";
    case FeatureState::Emulated: return "Emulated";
    case FeatureState::Overheaded: return "Overheaded";
    case FeatureState::Missing: return "Missing";
    }
    return "?";
}

const char* ToString(Policy p) {
    switch (p) {
    case Policy::Strict: return "Strict";
    case Policy::Efficient: return "Efficient";
    case Policy::Degrade: return "Degrade";
    case Policy::Optional: return "Optional";
    case Policy::Disabled: return "Disabled";
    }
    return "?";
}

const char* ToString(Outcome o) {
    switch (o) {
    case Outcome::Usable: return "usable";
    case Outcome::UsableWarning: return "usable, one warning";
    case Outcome::Removed: return "removed";
    case Outcome::Off: return "off";
    case Outcome::Unusable: return "backend unusable";
    }
    return "?";
}

const char* ToString(Feature f) {
    switch (f) {
    case Feature::RecordedLists: return "RecordedLists";
    case Feature::L1Access: return "L1Access";
    case Feature::Compute: return "Compute";
    case Feature::StorageResources: return "StorageResources";
    case Feature::MemoryAliasing: return "MemoryAliasing";
    case Feature::IndirectDraw: return "IndirectDraw";
    case Feature::BaseVertex: return "BaseVertex";
    case Feature::BaseInstance: return "BaseInstance";
    case Feature::OcclusionQueries: return "OcclusionQueries";
    case Feature::TimestampQueries: return "TimestampQueries";
    case Feature::SeveralSwapchains: return "SeveralSwapchains";
    case Feature::TextureCopy: return "TextureCopy";
    case Feature::Blit: return "Blit";
    case Feature::GenerateMips: return "GenerateMips";
    case Feature::Multisampling: return "Multisampling";
    case Feature::TransientAttachments: return "TransientAttachments";
    case Feature::DebugNames: return "DebugNames";
    case Feature::PipelineCache: return "PipelineCache";
    case Feature::AnisotropicFiltering: return "AnisotropicFiltering";
    case Feature::CubeMapArrays: return "CubeMapArrays";
    case Feature::BorderClamp: return "BorderClamp";
    case Feature::FloatRenderTargets: return "FloatRenderTargets";
    case Feature::DepthClamp: return "DepthClamp";
    case Feature::TextureBC: return "TextureBC";
    case Feature::TextureETC2: return "TextureETC2";
    case Feature::TextureASTC: return "TextureASTC";
    case Feature::PresentMailbox: return "PresentMailbox";
    case Feature::PresentImmediate: return "PresentImmediate";
    case Feature::ComputeQueue: return "ComputeQueue";
    case Feature::CopyQueue: return "CopyQueue";
    case Feature::Windowless: return "Windowless";
    case Feature::Count: break;
    }
    return "?";
}

const char* ToString(Limit l) {
    switch (l) {
    case Limit::MaxTextureSize2D: return "MaxTextureSize2D";
    case Limit::MaxTextureSizeCube: return "MaxTextureSizeCube";
    case Limit::MaxTextureLayers: return "MaxTextureLayers";
    case Limit::MaxColorAttachments: return "MaxColorAttachments";
    case Limit::MaxVertexAttributes: return "MaxVertexAttributes";
    case Limit::MaxVertexBuffers: return "MaxVertexBuffers";
    case Limit::MaxUniformBufferSize: return "MaxUniformBufferSize";
    case Limit::MaxConstantsSize: return "MaxConstantsSize";
    case Limit::MaxSamples: return "MaxSamples";
    case Limit::MaxAnisotropy: return "MaxAnisotropy";
    case Limit::MaxBoundTextures: return "MaxBoundTextures";
    case Limit::Count: break;
    }
    return "?";
}

const char* ToString(ListMode m) {
    switch (m) {
    case ListMode::BackendDefault: return "BackendDefault";
    case ListMode::Immediate: return "Immediate";
    case ListMode::Recorded: return "Recorded";
    }
    return "?";
}

const char* ToString(Event e) {
    switch (e) {
    case Event::Suspended: return "Suspended";
    case Event::Resumed: return "Resumed";
    case Event::SurfaceLost: return "SurfaceLost";
    case Event::DeviceLost: return "DeviceLost";
    case Event::ContextLost: return "ContextLost";
    case Event::ContextRestored: return "ContextRestored";
    }
    return "?";
}

}
