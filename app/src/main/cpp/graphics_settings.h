#pragma once

#include <string>

namespace ets1 {

enum class Preset { Auto, VeryLow, Low, Medium, High, Ultra, Custom };

struct GraphicsSettings {
    Preset preset = Preset::Auto;
    int renderScalePercent = 100;
    int textureQuality = 1; // 0=low, 1=normal, 2=high, 3=ultra
    int shadowQuality = 1;  // 0=off, 1=low, 2=medium, 3=high
    int antiAliasing = 0;   // GLES2 renderer currently supports 0; future renderer levels reserved
    bool vsync = true;
    int masterVolume = 100;
    int musicVolume = 80;
    int effectsVolume = 100;
    int engineVolume = 100;
    bool reverseStereo = false;
    bool soundEffectsEnabled = true;
    bool musicEnabled = true;
};

struct DeviceCapabilities {
    int memoryClassMb = 0; // conservative physical-RAM proxy until Java ActivityManager is added
    int cpuCores = 1; // online cores visible to the app/emulator guest
    int totalRamMb = 0;
    int maxTextureSize = 0;
    int glMajor = 2;
    int glMinor = 0;
    bool hasEs3 = false;
    bool softwareRenderer = false;
    std::string glRenderer;
    std::string glVendor;
};

DeviceCapabilities detectDeviceCapabilities();
GraphicsSettings detectGraphicsPreset(const DeviceCapabilities& device);
GraphicsSettings makePreset(Preset preset, const DeviceCapabilities& device);
GraphicsSettings loadGraphicsSettings(const std::string& path, const DeviceCapabilities& device);
bool saveGraphicsSettings(const std::string& path, const GraphicsSettings& settings);
const char* presetName(Preset preset);

} // namespace ets1
