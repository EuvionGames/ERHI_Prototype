#include <ERHI/L1/L1.h>

namespace ERHI::L1 {

const char* ToString(Layout l) {
    switch (l) {
    case Layout::Undefined: return "Undefined";
    case Layout::RenderTarget: return "RenderTarget";
    case Layout::DepthWrite: return "DepthWrite";
    case Layout::DepthRead: return "DepthRead";
    case Layout::ShaderRead: return "ShaderRead";
    case Layout::Storage: return "Storage";
    case Layout::CopySrc: return "CopySrc";
    case Layout::CopyDst: return "CopyDst";
    case Layout::Present: return "Present";
    }
    return "?";
}

}
