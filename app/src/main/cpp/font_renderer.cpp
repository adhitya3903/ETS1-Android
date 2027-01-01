#include "font_renderer.h"
#define STB_TRUETYPE_IMPLEMENTATION
#include "third_party/stb_truetype.h"
#include <GLES2/gl2.h>
#include <algorithm>
#include <cstdio>
#include <vector>

namespace ets1 {
namespace {
constexpr int kAtlasW=1024, kAtlasH=512, kFirst=32, kCount=96, kFontPx=32;
GLuint program=0, atlas=0;
GLint posLoc=-1, uvLoc=-1, colorLoc=-1, screenLoc=-1;
stbtt_packedchar chars[kCount]{};
bool ready=false;
const char* vs =
 "attribute vec2 aPos; attribute vec2 aUv; uniform vec2 uScreen; varying vec2 vUv;"
 "void main(){ vec2 p=vec2(aPos.x/uScreen.x*2.0-1.0,1.0-aPos.y/uScreen.y*2.0);"
 "gl_Position=vec4(p,0.0,1.0); vUv=aUv; }";
const char* fs =
 "precision mediump float; varying vec2 vUv; uniform sampler2D uTex; uniform vec3 uColor;"
 "void main(){ float a=texture2D(uTex,vUv).a; gl_FragColor=vec4(uColor,a); }";
GLuint compile(GLenum type,const char* code){
 GLuint s=glCreateShader(type); glShaderSource(s,1,&code,nullptr); glCompileShader(s);
 GLint ok=GL_FALSE; glGetShaderiv(s,GL_COMPILE_STATUS,&ok);
 if(ok!=GL_TRUE){glDeleteShader(s);return 0;} return s;
}
bool loadFont(std::vector<unsigned char>& bytes){
 const char* paths[]={"/system/fonts/Roboto-Regular.ttf","/system/fonts/RobotoStatic-Regular.ttf","/system/fonts/NotoSans-Regular.ttf"};
 for(const char* path:paths){
  FILE* f=fopen(path,"rb"); if(!f)continue;
  if(fseek(f,0,SEEK_END)!=0){fclose(f);continue;}
  long n=ftell(f); if(n<=0||n>16*1024*1024){fclose(f);continue;}
  rewind(f); bytes.resize((size_t)n);
  size_t got=fread(bytes.data(),1,bytes.size(),f); fclose(f);
  if(got==bytes.size())return true;
 }
 return false;
}
}
bool initTextRenderer(AAssetManager* assets){
 std::vector<unsigned char> bytes;
 if(assets){
  AAsset* a=AAssetManager_open(assets,"fonts/Poppins-Regular.ttf",AASSET_MODE_BUFFER);
  if(a){bytes.resize((size_t)AAsset_getLength(a));
   if(AAsset_read(a,bytes.data(),bytes.size())!=(int)bytes.size())bytes.clear();
   AAsset_close(a);}
 }
 if(bytes.empty()&&!loadFont(bytes))return false;
 std::vector<unsigned char> bitmap((size_t)kAtlasW*kAtlasH);
 stbtt_pack_context pack{};
 if(!stbtt_PackBegin(&pack,bitmap.data(),kAtlasW,kAtlasH,0,1,nullptr))return false;
 stbtt_PackSetOversampling(&pack,2,2);
 const int packed=stbtt_PackFontRange(&pack,bytes.data(),0,(float)kFontPx,kFirst,kCount,chars);
 stbtt_PackEnd(&pack);
 if(!packed)return false;
 GLuint v=compile(GL_VERTEX_SHADER,vs), f=compile(GL_FRAGMENT_SHADER,fs);
 if(!v||!f){if(v)glDeleteShader(v);if(f)glDeleteShader(f);return false;}
 program=glCreateProgram(); glAttachShader(program,v); glAttachShader(program,f); glLinkProgram(program);
 glDeleteShader(v);glDeleteShader(f);
 GLint linked=GL_FALSE;glGetProgramiv(program,GL_LINK_STATUS,&linked);
 if(linked!=GL_TRUE){glDeleteProgram(program);program=0;return false;}
 posLoc=glGetAttribLocation(program,"aPos");uvLoc=glGetAttribLocation(program,"aUv");
 colorLoc=glGetUniformLocation(program,"uColor");screenLoc=glGetUniformLocation(program,"uScreen");
 glGenTextures(1,&atlas);glBindTexture(GL_TEXTURE_2D,atlas);
 glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
 glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
 glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
 glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
 glPixelStorei(GL_UNPACK_ALIGNMENT,1);
 glTexImage2D(GL_TEXTURE_2D,0,GL_ALPHA,kAtlasW,kAtlasH,0,GL_ALPHA,GL_UNSIGNED_BYTE,bitmap.data());
 glBindTexture(GL_TEXTURE_2D,0);
 ready=glGetError()==GL_NO_ERROR && posLoc>=0 && uvLoc>=0 && colorLoc>=0 && screenLoc>=0;
 if(!ready){shutdownTextRenderer();return false;}
 return true;
}
bool textRendererReady(){return ready;}
static float mirrorAxis=-1.f;
void setTextMirror(float axisY){mirrorAxis=axisY;}
void drawText(const char* text,float x,float y,float scale,float r,float g,float b){
 if(!ready||!text)return;
 float penX=0.0f;
 const float fontScale=(9.0f*scale)/(float)kFontPx;
 glUseProgram(program);glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,atlas);
 glUniform1i(glGetUniformLocation(program,"uTex"),0);
 glUniform2f(screenLoc,1024.0f,600.0f);glUniform3f(colorLoc,r,g,b);
 glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
 std::vector<GLfloat> vertices;
 vertices.reserve(32);
 for(const unsigned char* p=(const unsigned char*)text;*p;++p){
  int c=*p; if(c<kFirst||c>=kFirst+kCount)c='?';
  stbtt_aligned_quad q{};float yy=0.0f;
  stbtt_GetPackedQuad(chars,kAtlasW,kAtlasH,c-kFirst,&penX,&yy,&q,1);
  const float x0=x+q.x0*fontScale, x1=x+q.x1*fontScale;
  float y0=y+9.0f*scale+q.y0*fontScale, y1=y+9.0f*scale+q.y1*fontScale;
  if(mirrorAxis>=0.f){y0=2.f*mirrorAxis-y0;y1=2.f*mirrorAxis-y1;}
  const GLfloat glyph[]={x0,y1,q.s0,q.t1,x1,y1,q.s1,q.t1,x0,y0,q.s0,q.t0,x0,y0,q.s0,q.t0,x1,y1,q.s1,q.t1,x1,y0,q.s1,q.t0};
  vertices.insert(vertices.end(),glyph,glyph+24);
 }
 glEnableVertexAttribArray((GLuint)posLoc);glEnableVertexAttribArray((GLuint)uvLoc);
 if(!vertices.empty()){
  glVertexAttribPointer((GLuint)posLoc,2,GL_FLOAT,GL_FALSE,4*sizeof(GLfloat),vertices.data());
  glVertexAttribPointer((GLuint)uvLoc,2,GL_FLOAT,GL_FALSE,4*sizeof(GLfloat),vertices.data()+2);
  glDrawArrays(GL_TRIANGLES,0,(GLsizei)(vertices.size()/4));
 }
 glDisableVertexAttribArray((GLuint)posLoc);glDisableVertexAttribArray((GLuint)uvLoc);
 glDisable(GL_BLEND);glBindTexture(GL_TEXTURE_2D,0);glUseProgram(0);
}
float textWidth(const char* text,float scale){
 if(!ready||!text)return 0.0f;
 float w=0.0f;
 for(const unsigned char* p=(const unsigned char*)text;*p;++p){
  int c=*p; if(c<kFirst||c>=kFirst+kCount)c='?';
  w+=chars[c-kFirst].xadvance;
 }
 return w*(9.0f*scale)/(float)kFontPx;
}
void shutdownTextRenderer(){
 if(atlas){glDeleteTextures(1,&atlas);atlas=0;}
 if(program){glDeleteProgram(program);program=0;}
 ready=false;
}
}
