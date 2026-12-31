#include "png_asset_texture.h"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#include "third_party/stb_image.h"

#include <android/asset_manager.h>
#include <android/log.h>
#include <cstdint>
#include <string>
#include <vector>

namespace ets1 {
namespace {
constexpr const char* TAG = "ETS1Splash";

bool decodeBase64(const std::string& input, std::vector<uint8_t>& output) {
    static const std::string alphabet =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    int value = 0;
    int bits = -8;
    output.clear();
    output.reserve(input.size() * 3 / 4);
    for (unsigned char ch : input) {
        if (ch == '=' ) break;
        if (ch == '\n' || ch == '\r' || ch == ' ' || ch == '\t') continue;
        const size_t index = alphabet.find(static_cast<char>(ch));
        if (index == std::string::npos) return false;
        value = ((value << 6) | static_cast<int>(index)) & 0xFFFFFF;
        bits += 6;
        if (bits >= 0) {
            output.push_back(static_cast<uint8_t>((value >> bits) & 0xFF));
            bits -= 8;
        }
    }
    return !output.empty();
}
} // namespace

GLuint loadImageFileTexture(const char* path, int* width, int* height) {
    int w=0,h=0,n=0;
    if(!stbi_info(path,&w,&h,&n)||w<=0||h<=0||w>2048||h>2048)return 0;
    stbi_uc* px=stbi_load(path,&w,&h,&n,4);
    if(!px)return 0;
    GLuint t=0; glGenTextures(1,&t); glBindTexture(GL_TEXTURE_2D,t);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,px);
    stbi_image_free(px); glBindTexture(GL_TEXTURE_2D,0);
    *width=w; *height=h; return t;
}

GLuint loadImageAssetTexture(AAssetManager* manager, const char* assetName) {
    if (!manager || !assetName) return 0;
    AAsset* asset = AAssetManager_open(manager, assetName, AASSET_MODE_BUFFER);
    if (!asset) return 0;

    const off_t length = AAsset_getLength(asset);
    if (length <= 0 || length > 8 * 1024 * 1024) {
        AAsset_close(asset);
        return 0;
    }

    std::string encoded(static_cast<size_t>(length), '\0');
    const int bytesRead = AAsset_read(asset, encoded.data(), static_cast<size_t>(length));
    AAsset_close(asset);
    if (bytesRead != length) return 0;

    std::vector<uint8_t> imageBytes;
    if (!decodeBase64(encoded, imageBytes)) {
        __android_log_print(ANDROID_LOG_ERROR, TAG, "Base64 decode failed: %s", assetName);
        return 0;
    }

    int width = 0, height = 0, sourceChannels = 0;
    if (!stbi_info_from_memory(imageBytes.data(), static_cast<int>(imageBytes.size()),
                               &width, &height, &sourceChannels) ||
        width <= 0 || height <= 0 || width > 8192 || height > 8192 ||
        static_cast<uint64_t>(width) * static_cast<uint64_t>(height) > 16000000ULL) {
        __android_log_print(ANDROID_LOG_ERROR, TAG, "Unsupported or oversized image: %s", assetName);
        return 0;
    }

    stbi_uc* decoded = stbi_load_from_memory(imageBytes.data(),
        static_cast<int>(imageBytes.size()), &width, &height, &sourceChannels, 4);
    if (!decoded) {
        __android_log_print(ANDROID_LOG_ERROR, TAG, "Image decode failed: %s (%s)",
                            assetName, stbi_failure_reason());
        return 0;
    }

    const size_t rgbaSize = static_cast<size_t>(width) * static_cast<size_t>(height) * 4;
    std::vector<uint8_t> rgba(decoded, decoded + rgbaSize);
    stbi_image_free(decoded);

    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    glBindTexture(GL_TEXTURE_2D, 0);

    if (glGetError() != GL_NO_ERROR) {
        glDeleteTextures(1, &texture);
        return 0;
    }
    __android_log_print(ANDROID_LOG_INFO, TAG, "Loaded splash image %s %dx%d",
                        assetName, width, height);
    return texture;
}
} // namespace ets1
