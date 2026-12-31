#pragma once
#include "graphics_settings.h"

namespace ets1 {
bool initRenderer();
void resizeRenderer(int width, int height);
void drawFrame(const GraphicsSettings& settings);
void handleTouch(float x, float y, int action, GraphicsSettings& settings);
void setDiagnosticTexture(unsigned int texture);
void shutdownRenderer();
}
