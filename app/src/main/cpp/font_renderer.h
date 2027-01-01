#pragma once
#include <android/asset_manager.h>
namespace ets1 {
bool initTextRenderer(AAssetManager* assets);
float textWidth(const char* text,float scale);
bool textRendererReady();
void drawText(const char* text,float x,float y,float scale,float r,float g,float b);
void setTextMirror(float axisY); // -1 = normal
void shutdownTextRenderer();
}
