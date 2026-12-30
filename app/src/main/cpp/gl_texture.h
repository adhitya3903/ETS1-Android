#pragma once

#include "dds_asset_loader.h"
#include <GLES2/gl2.h>
#include <string>

namespace ets1 {

// Must be called on the thread with the active OpenGL ES 2 context.
// Returns 0 on failure; caller owns the returned texture and must delete it.
GLuint uploadDdsTexture(const DecodedTexture& texture, std::string* error = nullptr);
void destroyGlTexture(GLuint texture);

} // namespace ets1
