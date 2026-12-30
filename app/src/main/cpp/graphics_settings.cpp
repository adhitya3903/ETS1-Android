#include "graphics_settings.h"
#include <algorithm>

namespace ets1 {

GraphicsSettings detectGraphicsPreset(const DeviceCapabilities& d) {
    GraphicsSettings s;
    // Conservative starting point. Refine with on-device GPU benchmark data.
    if (d.memoryClassMb >= 256 && d.hasEs3 && d.maxTextureSize >= 4096) {
        s.preset = Preset::High;
        s.renderScalePercent = 100;
        s.textureQuality = 2;
        s.shadowQuality = 2;
    } else if (d.memoryClassMb >= 192 && d.maxTextureSize >= 2048) {
        s.preset = Preset::Medium;
        s.renderScalePercent = 85;
        s.textureQuality = 1;
        s.shadowQuality = 1;
    } else {
        s.preset = Preset::Low;
        s.renderScalePercent = 70;
        s.textureQuality = 0;
        s.shadowQuality = 0;
    }
    return s;
}

const char* presetName(Preset p) {
    switch (p) {
        case Preset::Auto: return "Auto";
        case Preset::VeryLow: return "Very Low";
        case Preset::Low: return "Low";
        case Preset::Medium: return "Medium";
        case Preset::High: return "High";
        case Preset::Ultra: return "Ultra";
        case Preset::Custom: return "Custom";
    }
    return "Unknown";
}

} // namespace ets1
