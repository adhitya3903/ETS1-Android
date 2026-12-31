#pragma once
#include <android/asset_manager.h>
#include <GLES2/gl2.h>
namespace ets1 {
GLuint loadPngAssetTexture(AAssetManager* manager, const char* assetName);
}
