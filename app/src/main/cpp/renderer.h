#pragma once
#include "graphics_settings.h"
#include "scs_asset_catalog.h"
#include <string>
#include <vector>

namespace ets1 {
bool initRenderer();
void resizeRenderer(int width, int height);
void drawFrame(const GraphicsSettings& settings);
void handleTouch(float x, float y, int action, GraphicsSettings& settings);
void setDiagnosticTexture(unsigned int texture);
void setAssetBrowserData(const std::vector<std::string>& assets, const AssetCatalog& catalog);
std::string takeSelectedAssetPath();
bool consumeQuitRequest();
void shutdownRenderer();
}
