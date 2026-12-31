#pragma once
namespace ets1 {
bool initTextRenderer();
bool textRendererReady();
void drawText(const char* text,float x,float y,float scale,float r,float g,float b);
void shutdownTextRenderer();
}
