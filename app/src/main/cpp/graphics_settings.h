#pragma once

#include <string>

namespace ets1 {

enum class Preset { Auto, VeryLow, Low, Medium, High, Ultra, Custom };

struct GraphicsSettings {
    Preset preset = Preset::Auto;
    int renderScalePercent = 100;
    int textureQuality = 1;
    int shadowQuality = 1;
    int antiAliasing = 0;
    bool vsync = true;
};

struct DeviceCapabilities {
    int memoryClassMb = 0;
    int maxTextureSize = 0;
    int glMajor = 2;
    int glMinor = 0;
    bool hasEs3 = false;
};

DeviceCapabilities detectDeviceCapabilities();
GraphicsSettings detectGraphicsPreset(const DeviceCapabilities& device);
GraphicsSettings loadGraphicsSettings(const std::string& path, const DeviceCapabilities& device);
bool saveGraphicsSettings(const std::string& path, const GraphicsSettings& settings);
const char* presetName(Preset preset);

} // namespace ets1
