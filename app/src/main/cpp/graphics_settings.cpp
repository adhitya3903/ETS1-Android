#include "graphics_settings.h"

#include <GLES2/gl2.h>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <string>
#include <sys/sysinfo.h>
#include <sched.h>
#include <unistd.h>

namespace ets1 {
namespace {

int clampInt(int value, int low, int high) {
    return std::max(low, std::min(value, high));
}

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

void clampSettings(GraphicsSettings& s) {
    s.renderScalePercent = clampInt(s.renderScalePercent, 50, 150);
    s.textureQuality = clampInt(s.textureQuality, 0, 3);
    s.shadowQuality = clampInt(s.shadowQuality, 0, 3);
    s.antiAliasing = clampInt(s.antiAliasing, 0, 4);
    s.masterVolume = clampInt(s.masterVolume, 0, 100);
    s.musicVolume = clampInt(s.musicVolume, 0, 100);
    s.effectsVolume = clampInt(s.effectsVolume, 0, 100);
    s.engineVolume = clampInt(s.engineVolume, 0, 100);
}

} // namespace

DeviceCapabilities detectDeviceCapabilities() {
    DeviceCapabilities d;
    // Respect the CPU set exposed by Android/the emulator. A container or
    // emulator may advertise more host CPUs than the app can actually use;
    // sched_getaffinity gives the effective process set when supported.
    cpu_set_t allowed;
    CPU_ZERO(&allowed);
    if (sched_getaffinity(0, sizeof(allowed), &allowed) == 0) {
        int count = 0;
        for (int cpu = 0; cpu < CPU_SETSIZE; ++cpu)
            if (CPU_ISSET(cpu, &allowed)) ++count;
        if (count > 0) d.cpuCores = count;
    } else {
        const long online = sysconf(_SC_NPROCESSORS_ONLN);
        if (online > 0) d.cpuCores = static_cast<int>(std::min<long>(online, 256));
    }
    GLint maxTexture = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxTexture);
    d.maxTextureSize = static_cast<int>(maxTexture);

    const char* renderer = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
    const char* vendor = reinterpret_cast<const char*>(glGetString(GL_VENDOR));
    if (renderer) d.glRenderer = renderer;
    if (vendor) d.glVendor = vendor;
    std::string rendererLower = d.glRenderer;
    std::transform(rendererLower.begin(), rendererLower.end(), rendererLower.begin(),
        [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    d.softwareRenderer = rendererLower.find("swiftshader") != std::string::npos ||
        rendererLower.find("llvmpipe") != std::string::npos ||
        rendererLower.find("softpipe") != std::string::npos ||
        rendererLower.find("lavapipe") != std::string::npos ||
        rendererLower.find("software rasterizer") != std::string::npos;

    const char* version = reinterpret_cast<const char*>(glGetString(GL_VERSION));
    if (version) {
        const std::string v(version);
        d.hasEs3 = v.find("OpenGL ES 3") != std::string::npos;
        d.glMajor = d.hasEs3 ? 3 : 2;
        const auto dot = v.find('.', v.find("OpenGL ES ") + 10);
        if (dot != std::string::npos && dot + 1 < v.size() && v[dot + 1] >= '0' && v[dot + 1] <= '9')
            d.glMinor = v[dot + 1] - '0';
    }

    struct sysinfo info {};
    if (sysinfo(&info) == 0) {
        const unsigned long long bytes =
            static_cast<unsigned long long>(info.totalram) * info.mem_unit;
        d.totalRamMb = static_cast<int>(std::min<unsigned long long>(
            bytes / (1024ULL * 1024ULL), 1024ULL * 1024ULL));
        d.memoryClassMb = std::min(d.totalRamMb / 4, 2048);
    }
    return d;
}

GraphicsSettings makePreset(Preset preset, const DeviceCapabilities& d) {
    GraphicsSettings s;
    s.preset = preset;
    switch (preset) {
        case Preset::VeryLow:
            s.renderScalePercent = 55; s.textureQuality = 0; s.shadowQuality = 0; s.antiAliasing = 0; break;
        case Preset::Low:
            s.renderScalePercent = 70; s.textureQuality = 0; s.shadowQuality = 0; s.antiAliasing = 0; break;
        case Preset::Medium:
            s.renderScalePercent = 85; s.textureQuality = 1; s.shadowQuality = 1; s.antiAliasing = 0; break;
        case Preset::High:
            s.renderScalePercent = 100; s.textureQuality = 2; s.shadowQuality = 2; s.antiAliasing = 1; break;
        case Preset::Ultra:
            s.renderScalePercent = 100; s.textureQuality = 3; s.shadowQuality = 3; s.antiAliasing = 2; break;
        case Preset::Custom:
            s.preset = Preset::Custom; break;
        case Preset::Auto:
        default:
            // Software GL (common in unaccelerated x86/x64 emulators) can report
            // generous RAM and texture limits while still being fill-rate bound.
            // Keep it on Low; ABI alone is not a reliable performance signal.
            if (d.softwareRenderer || d.maxTextureSize < 2048)
                return makePreset(Preset::Low, d);
            if (d.memoryClassMb >= 768 && d.cpuCores >= 4 && d.hasEs3 && d.maxTextureSize >= 4096)
                return makePreset(Preset::High, d);
            if (d.memoryClassMb >= 384 && d.cpuCores >= 2 && d.maxTextureSize >= 2048)
                return makePreset(Preset::Medium, d);
            return makePreset(Preset::Low, d);
    }
    return s;
}

GraphicsSettings detectGraphicsPreset(const DeviceCapabilities& d) {
    return makePreset(Preset::Auto, d);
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
                const Preset requested = parsePreset(value);
                settings = requested == Preset::Auto ? detectGraphicsPreset(device)
                                                     : makePreset(requested, device);
                hasPreset = true;
            } else if (key == "render_scale") settings.renderScalePercent = clampInt(std::stoi(value), 50, 150);
            else if (key == "texture_quality") settings.textureQuality = clampInt(std::stoi(value), 0, 3);
            else if (key == "shadow_quality") settings.shadowQuality = clampInt(std::stoi(value), 0, 3);
            else if (key == "anti_aliasing") settings.antiAliasing = clampInt(std::stoi(value), 0, 4);
            else if (key == "vsync") settings.vsync = value == "1";
            else if (key == "master_volume") settings.masterVolume = clampInt(std::stoi(value), 0, 100);
            else if (key == "music_volume") settings.musicVolume = clampInt(std::stoi(value), 0, 100);
            else if (key == "effects_volume") settings.effectsVolume = clampInt(std::stoi(value), 0, 100);
            else if (key == "engine_volume") settings.engineVolume = clampInt(std::stoi(value), 0, 100);
            else if (key == "reverse_stereo") settings.reverseStereo = value == "1";
            else if (key == "sound_effects_enabled") settings.soundEffectsEnabled = value == "1";
            else if (key == "music_enabled") settings.musicEnabled = value == "1";
        } catch (...) {
            // Ignore malformed individual values and retain the safe default.
        }
    }
    if (!hasPreset) settings = detectGraphicsPreset(device);
    clampSettings(settings);
    return settings;
}

bool saveGraphicsSettings(const std::string& path, const GraphicsSettings& settings) {
    GraphicsSettings safe = settings;
    clampSettings(safe);
    const std::string temporary = path + ".tmp";
    {
        std::ofstream output(temporary, std::ios::trunc);
        if (!output) return false;
        output << "preset=" << presetId(safe.preset) << '\n'
               << "render_scale=" << safe.renderScalePercent << '\n'
               << "texture_quality=" << safe.textureQuality << '\n'
               << "shadow_quality=" << safe.shadowQuality << '\n'
               << "anti_aliasing=" << safe.antiAliasing << '\n'
               << "vsync=" << (safe.vsync ? 1 : 0) << '\n'
               << "master_volume=" << safe.masterVolume << '\n'
               << "music_volume=" << safe.musicVolume << '\n'
               << "effects_volume=" << safe.effectsVolume << '\n'
               << "engine_volume=" << safe.engineVolume << '\n'
               << "reverse_stereo=" << (safe.reverseStereo ? 1 : 0) << '\n'
               << "sound_effects_enabled=" << (safe.soundEffectsEnabled ? 1 : 0) << '\n'
               << "music_enabled=" << (safe.musicEnabled ? 1 : 0) << '\n';
        if (!output.good()) return false;
    }
    if (std::rename(temporary.c_str(), path.c_str()) != 0) {
        std::remove(temporary.c_str());
        return false;
    }
    return true;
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
