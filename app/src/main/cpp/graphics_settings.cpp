#include "graphics_settings.h"

#include <GLES2/gl2.h>
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <sys/sysinfo.h>

namespace ets1 {
namespace {

Preset parsePreset(const std::string& value) {
    if (value == "very_low") return Preset::VeryLow;
    if (value == "low") return Preset::Low;
    if (value == "medium") return Preset::Medium;
    if (value == "high") return Preset::High;
    if (value == "ultra") return Preset::Ultra;
    if (value == "custom") return Preset::Custom;
    return Preset::Auto;
}

const char* presetId(Preset preset) {
    switch (preset) {
        case Preset::VeryLow: return "very_low";
        case Preset::Low: return "low";
        case Preset::Medium: return "medium";
        case Preset::High: return "high";
        case Preset::Ultra: return "ultra";
        case Preset::Custom: return "custom";
        case Preset::Auto: default: return "auto";
    }
}

int clampInt(int value, int low, int high) {
    return std::max(low, std::min(value, high));
}

} // namespace

DeviceCapabilities detectDeviceCapabilities() {
    DeviceCapabilities device;
    GLint maxTexture = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxTexture);
    device.maxTextureSize = static_cast<int>(maxTexture);

    const char* version = reinterpret_cast<const char*>(glGetString(GL_VERSION));
    if (version) {
        const std::string glVersion(version);
        device.hasEs3 = glVersion.find("OpenGL ES 3") != std::string::npos;
        if (device.hasEs3) device.glMajor = 3;
    }

    // Use a conservative fraction of physical RAM as a proxy for the app memory
    // budget. Android's exact per-app memory class requires a Java ActivityManager.
    struct sysinfo info {};
    if (sysinfo(&info) == 0) {
        const unsigned long long totalBytes =
            static_cast<unsigned long long>(info.totalram) * info.mem_unit;
        const unsigned long long totalMb = totalBytes / (1024ULL * 1024ULL);
        device.memoryClassMb = static_cast<int>(std::min<unsigned long long>(totalMb / 4ULL, 2048ULL));
    }
    return device;
}

GraphicsSettings detectGraphicsPreset(const DeviceCapabilities& d) {
    GraphicsSettings s;
    if (d.memoryClassMb >= 768 && d.hasEs3 && d.maxTextureSize >= 4096) {
        s.preset = Preset::High;
        s.renderScalePercent = 100;
        s.textureQuality = 2;
        s.shadowQuality = 2;
        s.antiAliasing = 2;
    } else if (d.memoryClassMb >= 384 && d.maxTextureSize >= 2048) {
        s.preset = Preset::Medium;
        s.renderScalePercent = 85;
        s.textureQuality = 1;
        s.shadowQuality = 1;
        s.antiAliasing = 0;
    } else {
        s.preset = Preset::Low;
        s.renderScalePercent = 70;
        s.textureQuality = 0;
        s.shadowQuality = 0;
        s.antiAliasing = 0;
    }
    return s;
}

GraphicsSettings loadGraphicsSettings(const std::string& path, const DeviceCapabilities& device) {
    GraphicsSettings settings = detectGraphicsPreset(device);
    std::ifstream input(path);
    if (!input) return settings;

    std::string line;
    bool hasPreset = false;
    while (std::getline(input, line)) {
        const auto separator = line.find('=');
        if (separator == std::string::npos) continue;
        const std::string key = line.substr(0, separator);
        const std::string value = line.substr(separator + 1);
        try {
            if (key == "preset") {
                settings.preset = parsePreset(value);
                hasPreset = true;
            } else if (key == "render_scale") {
                settings.renderScalePercent = clampInt(std::stoi(value), 50, 150);
            } else if (key == "texture_quality") {
                settings.textureQuality = clampInt(std::stoi(value), 0, 3);
            } else if (key == "shadow_quality") {
                settings.shadowQuality = clampInt(std::stoi(value), 0, 3);
            } else if (key == "anti_aliasing") {
                settings.antiAliasing = clampInt(std::stoi(value), 0, 4);
            } else if (key == "vsync") {
                settings.vsync = value == "1";
            }
        } catch (...) {
            // Ignore malformed values and keep the safe default.
        }
    }

    // An old or malformed "auto" setting should be re-detected on launch.
    if (!hasPreset || settings.preset == Preset::Auto) {
        settings = detectGraphicsPreset(device);
    }
    return settings;
}

bool saveGraphicsSettings(const std::string& path, const GraphicsSettings& settings) {
    std::ofstream output(path, std::ios::trunc);
    if (!output) return false;
    output << "preset=" << presetId(settings.preset) << '\n'
           << "render_scale=" << clampInt(settings.renderScalePercent, 50, 150) << '\n'
           << "texture_quality=" << clampInt(settings.textureQuality, 0, 3) << '\n'
           << "shadow_quality=" << clampInt(settings.shadowQuality, 0, 3) << '\n'
           << "anti_aliasing=" << clampInt(settings.antiAliasing, 0, 4) << '\n'
           << "vsync=" << (settings.vsync ? 1 : 0) << '\n';
    return output.good();
}

const char* presetName(Preset p) {
    switch (p) {
        case Preset::Auto: return "Auto Detect";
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
