#include "png_asset_texture.h"
#include <zlib.h>
#include <android/asset_manager.h>
#include <android/asset_manager_jni.h>
#include <android/log.h>
#include <algorithm>
#include <cstdint>
#include <cstring>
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
  val=(val<<6)|static_cast<int>(d); bits+=6;
  if(bits>=0){out.push_back(static_cast<uint8_t>((val>>bits)&255));bits-=8;}
 }
 return !out.empty();
}
uint32_t be32(const uint8_t* p){return (uint32_t(p[0])<<24)|(uint32_t(p[1])<<16)|(uint32_t(p[2])<<8)|p[3];}
uint8_t paeth(uint8_t a,uint8_t b,uint8_t c){
 const int p=int(a)+int(b)-int(c),pa=std::abs(p-int(a)),pb=std::abs(p-int(b)),pc=std::abs(p-int(c));
 return pa<=pb&&pa<=pc?a:(pb<=pc?b:c);
}
bool decodePng(const std::vector<uint8_t>& png,int& w,int& h,std::vector<uint8_t>& rgba){
 static const uint8_t sig[8]={137,80,78,71,13,10,26,10};
 if(png.size()<33||std::memcmp(png.data(),sig,8)!=0)return false;
 int depth=0,color=0,interlace=0;std::vector<uint8_t> compressed;size_t pos=8;
 while(pos+12<=png.size()){
  const uint32_t n=be32(&png[pos]); if(n>png.size()-pos-12)return false;
  const uint8_t* type=&png[pos+4];const uint8_t* data=&png[pos+8];
  if(std::memcmp(type,"IHDR",4)==0){w=(int)be32(data);h=(int)be32(data+4);depth=data[8];color=data[9];interlace=data[12];}
  else if(std::memcmp(type,"IDAT",4)==0)compressed.insert(compressed.end(),data,data+n);
  else if(std::memcmp(type,"IEND",4)==0)break;
  pos+=size_t(n)+12;
 }
 if(w<=0||h<=0||depth!=8||interlace!=0||(color!=2&&color!=6))return false;
 const int channels=color==6?4:3; const size_t stride=size_t(w)*channels;
 if(stride>64u*1024u*1024u||size_t(h)>64u*1024u*1024u/stride)return false;
 std::vector<uint8_t> raw((stride+1)*size_t(h));uLongf rawSize=(uLongf)raw.size();
 if(uncompress(raw.data(),&rawSize,compressed.data(),(uLong)compressed.size())!=Z_OK||rawSize!=raw.size())return false;
 std::vector<uint8_t> pixels(stride*size_t(h));
 for(int y=0;y<h;y++){
  const uint8_t filter=raw[size_t(y)*(stride+1)];const uint8_t* src=&raw[size_t(y)*(stride+1)+1];uint8_t* dst=&pixels[size_t(y)*stride];const uint8_t* prev=y?&pixels[size_t(y-1)*stride]:nullptr;
  for(size_t x=0;x<stride;x++){const uint8_t a=x>=size_t(channels)?dst[x-channels]:0;const uint8_t b=prev?prev[x]:0;const uint8_t c=(prev&&x>=size_t(channels))?prev[x-channels]:0;uint8_t v=src[x];
   if(filter==1)v=uint8_t(v+a);else if(filter==2)v=uint8_t(v+b);else if(filter==3)v=uint8_t(v+((int(a)+int(b))/2));else if(filter==4)v=uint8_t(v+paeth(a,b,c));else if(filter!=0)return false;dst[x]=v;
  }
 }
 rgba.resize(size_t(w)*size_t(h)*4);
 for(size_t i=0,j=0;i<pixels.size();i+=channels,j+=4){rgba[j]=pixels[i];rgba[j+1]=pixels[i+1];rgba[j+2]=pixels[i+2];rgba[j+3]=channels==4?pixels[i+3]:255;}
 return true;
}
}
GLuint loadPngAssetTexture(AAssetManager* manager,const char* assetName){
 if(!manager||!assetName)return 0;AAsset* asset=AAssetManager_open(manager,assetName,AASSET_MODE_BUFFER);if(!asset)return 0;
 const off_t len=AAsset_getLength(asset);std::string encoded;if(len<=0||len>8*1024*1024){AAsset_close(asset);return 0;}encoded.resize((size_t)len);const int got=AAsset_read(asset,&encoded[0],(size_t)len);AAsset_close(asset);if(got!=len)return 0;
 std::vector<uint8_t> png,rgba;int w=0,h=0;if(!decode64(encoded,png)||!decodePng(png,w,h,rgba)){__android_log_print(ANDROID_LOG_ERROR,TAG,"PNG decode failed: %s",assetName);return 0;}
 GLuint texture=0;glGenTextures(1,&texture);glBindTexture(GL_TEXTURE_2D,texture);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);glPixelStorei(GL_UNPACK_ALIGNMENT,1);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba.data());glBindTexture(GL_TEXTURE_2D,0);
 if(glGetError()!=GL_NO_ERROR){glDeleteTextures(1,&texture);return 0;}__android_log_print(ANDROID_LOG_INFO,TAG,"Loaded splash %s %dx%d",assetName,w,h);return texture;
}
}
