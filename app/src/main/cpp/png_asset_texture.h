#pragma once
#include <android/asset_manager.h>
#include <GLES2/gl2.h>
namespace ets1 {
GLuint loadImageFileTexture(const char* path, int* width, int* height);
GLuint loadImageAssetTexture(AAssetManager* manager, const char* assetName);
}
