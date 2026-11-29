#pragma once
#include <cstdint>

struct ANativeWindow;

namespace ERHI {

struct NativeWindow {
    enum class Kind : uint8_t { None, Win32, Android, Web };

    Kind kind = Kind::None;
    void* handle = nullptr;
    void* instance = nullptr;
    const char* canvas = nullptr;

    static NativeWindow Win32(void* hwnd, void* hinstance = nullptr) {
        return {Kind::Win32, hwnd, hinstance, nullptr};
    }
    static NativeWindow Android(ANativeWindow* window) {
        return {Kind::Android, window, nullptr, nullptr};
    }
    static NativeWindow Web(const char* canvasSelector) {
        return {Kind::Web, nullptr, nullptr, canvasSelector};
    }
};

}
