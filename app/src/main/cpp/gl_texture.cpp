#include "gl_texture.h"

#include <cstddef>
#include <limits>

namespace ets1 {
namespace {
void setError(std::string* error, const char* message) {
    if (error) *error = message;
}
}

GLuint uploadDdsTexture(const DecodedTexture& texture, std::string* error) {
    if (texture.info.width == 0 || texture.info.height == 0 ||
        texture.info.width > static_cast<uint32_t>(std::numeric_limits<GLsizei>::max()) ||
        texture.info.height > static_cast<uint32_t>(std::numeric_limits<GLsizei>::max())) {
        setError(error, "Invalid DDS texture dimensions");
        return 0;
    }

    const uint64_t expected = static_cast<uint64_t>(texture.info.width) *
                              static_cast<uint64_t>(texture.info.height) * 4u;
    if (expected > static_cast<uint64_t>(texture.rgba.size())) {
        setError(error, "DDS RGBA buffer is smaller than its dimensions require");
        return 0;
    }

    GLint maxSize = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxSize);
    if (maxSize <= 0 || texture.info.width > static_cast<uint32_t>(maxSize) ||
        texture.info.height > static_cast<uint32_t>(maxSize)) {
        setError(error, "DDS texture exceeds the GPU maximum texture size");
        return 0;
    }

    while (glGetError() != GL_NO_ERROR) {}
    GLint previousAlignment = 4;
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &previousAlignment);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

    GLuint handle = 0;
    glGenTextures(1, &handle);
    if (handle != 0) {
        glBindTexture(GL_TEXTURE_2D, handle);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        // UV model ETS1 bisa di luar 0..1. GLES2 hanya mengizinkan REPEAT
        // untuk tekstur berukuran pangkat dua.
        const bool powerOfTwo = (texture.info.width & (texture.info.width - 1u)) == 0 &&
                                (texture.info.height & (texture.info.height - 1u)) == 0;
        const GLint wrap = powerOfTwo ? GL_REPEAT : GL_CLAMP_TO_EDGE;
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA,
                     static_cast<GLsizei>(texture.info.width),
                     static_cast<GLsizei>(texture.info.height), 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, texture.rgba.data());
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, previousAlignment);

    if (handle == 0 || glGetError() != GL_NO_ERROR) {
        if (handle != 0) glDeleteTextures(1, &handle);
        setError(error, "OpenGL ES failed to upload DDS texture");
        return 0;
    }
    return handle;
}

void destroyGlTexture(GLuint texture) {
    if (texture != 0) glDeleteTextures(1, &texture);
}

} // namespace ets1
