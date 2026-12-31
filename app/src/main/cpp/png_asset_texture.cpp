#include "png_asset_texture.h"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#include "third_party/stb_image.h"
#include <android/asset_manager.h>
#include <android/log.h>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>

namespace ets1 {
namespace {
const char* TAG="ETS1Splash";
bool decode64(const std::string& input,std::vector<uint8_t>& out){
 static const std::string chars="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
 int val=0,bits=-8;
 out.clear(); out.reserve(input.size()*3/4);
 for(unsigned char c:input){ if(c=='=' ) break; if(c=='\n'||c=='\r'||c==' '||c=='\t') continue;
  const size_t d=chars.find(static_cast<char>(c)); if(d==std::string::npos)return false;
  val=((val<<6)|static_cast<int>(d))&0xFFFFFF; bits+=6;
  if(bits>=0){out.push_back(static_cast<uint8_t>((val>>bits)&255));bits-=8;}
 }
 return !out.empty();
}

GLuint loadImageAssetTexture(AAssetManager* manager,const char* assetName){
 if(!manager||!assetName)return 0;AAsset* asset=AAssetManager_open(manager,assetName,AASSET_MODE_BUFFER);if(!asset)return 0;
 const off_t len=AAsset_getLength(asset);std::string encoded;if(len<=0||len>8*1024*1024){AAsset_close(asset);return 0;}encoded.resize((size_t)len);const int got=AAsset_read(asset,&encoded[0],(size_t)len);AAsset_close(asset);if(got!=len)return 0;
 std::vector<uint8_t> encodedBytes; if(!decode64(encoded,encodedBytes)){__android_log_print(ANDROID_LOG_ERROR,TAG,"Base64 decode failed: %s",assetName);return 0;}
 int w=0,h=0,sourceChannels=0;
 if(!stbi_info_from_memory(encodedBytes.data(),static_cast<int>(encodedBytes.size()),&w,&h,&sourceChannels)||w<=0||h<=0||w>8192||h>8192||static_cast<uint64_t>(w)*static_cast<uint64_t>(h)>16000000ULL){__android_log_print(ANDROID_LOG_ERROR,TAG,"Unsupported or oversized image: %s",assetName);return 0;}
 stbi_uc* decoded=stbi_load_from_memory(encodedBytes.data(),static_cast<int>(encodedBytes.size()),&w,&h,&sourceChannels,4);
 if(!decoded){__android_log_print(ANDROID_LOG_ERROR,TAG,"JPEG/PNG decode failed: %s (%s)",assetName,stbi_failure_reason());return 0;}
 std::vector<uint8_t> rgba(decoded,decoded+static_cast<size_t>(w)*static_cast<size_t>(h)*4);stbi_image_free(decoded);
 GLuint texture=0;glGenTextures(1,&texture);glBindTexture(GL_TEXTURE_2D,texture);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);glPixelStorei(GL_UNPACK_ALIGNMENT,1);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba.data());glBindTexture(GL_TEXTURE_2D,0);
 if(glGetError()!=GL_NO_ERROR){glDeleteTextures(1,&texture);return 0;}__android_log_print(ANDROID_LOG_INFO,TAG,"Loaded splash image %s %dx%d",assetName,w,h);return texture;
}
}
