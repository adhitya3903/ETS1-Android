#include "renderer.h"
#include <GLES2/gl2.h>
#include <algorithm>
#include <cmath>
#include <chrono>
#include <string>
#include <vector>
#include "scs_asset_catalog.h"
#include "font_renderer.h"
#include "frame_stats.h"
#include "png_asset_texture.h"
#include <android/log.h>

namespace ets1 {
namespace {
int screenW=1, screenH=1;
float sx=1.f, sy=1.f;
int selectedTab=0;
int lobbyPage=0; // 0 lobby, 1 options, 2 load-game panel, 3 credits, 4 confirmation, 5 new game, 6 asset browser
std::vector<std::string> browserAssets;
std::vector<std::string> saveGameSlots;
size_t selectedSaveSlot=0;
bool deleteSaveRequested=false;
bool loadSaveRequested=false;
float startupProgress=0.0f;
bool startupFinished=false;
std::string selectedAssetPath;
AssetCatalog browserCatalog;
size_t browserPage=0;

bool dropdownOpen=false;
int dropdownRow=-1;
bool quitRequested=false;
GLuint previewTexture=0;
GLuint hachirokuSplashTexture=0;
GLuint previewProgram=0;
GLint previewPosition=-1, previewUv=-1, previewSampler=-1;
int dropdownRow=-1;
float brightness=0.72f;
auto launchTime = std::chrono::steady_clock::now();
FrameStats frameStats;


void rect(float x,float y,float w,float h,float r,float g,float b,float a=1.f) {
    int left=(int)(x*sx), top=(int)(y*sy);
    int right=(int)((x+w)*sx), bottom=(int)((y+h)*sy);
    glEnable(GL_SCISSOR_TEST);
    glScissor(left,screenH-bottom,std::max(1,right-left),std::max(1,bottom-top));
    glClearColor(r,g,b,a);
    glClear(GL_COLOR_BUFFER_BIT);
    glDisable(GL_SCISSOR_TEST);
}
void glyph(char c,float x,float y,float scale,float r,float g,float b) {
    static const unsigned char font[36][7]={
      {14,17,17,31,17,17,17},{30,17,17,30,17,17,30},{14,17,16,16,16,17,14},
      {30,17,17,17,17,17,30},{31,16,16,30,16,16,31},{31,16,16,30,16,16,16},
      {14,17,16,23,17,17,15},{17,17,17,31,17,17,17},{14,4,4,4,4,4,14},
      {7,2,2,2,18,18,12},{17,18,20,24,20,18,17},{16,16,16,16,16,16,31},
      {17,27,21,21,17,17,17},{17,25,21,19,17,17,17},{14,17,17,17,17,17,14},
      {30,17,17,30,16,16,16},{14,17,17,17,21,18,13},{30,17,17,30,20,18,17},
      {15,16,16,14,1,1,30},{31,4,4,4,4,4,4},{17,17,17,17,17,17,14},
      {17,17,17,17,17,10,4},{17,17,17,21,21,21,10},{17,17,10,4,10,17,17},
      {17,17,10,4,4,4,4},{31,1,2,4,8,16,31},
      {14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},
      {30,1,1,14,1,1,30},{2,6,10,18,31,2,2},{31,16,16,30,1,1,30},
      {14,16,16,30,17,17,14},{31,1,2,4,8,8,8},{14,17,17,14,17,17,14},
      {14,17,17,15,1,1,14}
    };
    if(c==' '){return;} if(c>='a'&&c<='z') c=(char)(c-32);
    int idx=-1;
    if(c>='A'&&c<='Z') idx=c-'A'; else if(c>='0'&&c<='9') idx=26+c-'0';
    if(idx<0)return;
    for(int row=0;row<7;row++) for(int col=0;col<5;col++)
      if(font[idx][row]&(1<<(4-col))) rect(x+col*scale,y+row*scale,scale,scale,r,g,b);
}
void label(const char* s,float x,float y,float scale,float r=.96f,float g=.96f,float b=.96f){
    if(textRendererReady()){ drawText(s,x,y,scale*1.22f,r,g,b); return; }
    for(;*s;s++,x+=6*scale) glyph(*s,x,y,scale,r,g,b);
}

void drawPerformanceHud() {
    const std::string value = frameStats.ready()
        ? "FPS " + std::to_string(frameStats.fps()) + "  " +
          std::to_string(static_cast<int>(frameStats.averageFrameMs() * 10.0f) / 10.0f) + " MS"
        : "FPS --  MEASURING";
    rect(824, 8, 190, 24, .08f, .10f, .12f, .88f);
    label(value.c_str(), 835, 15, .95f, .78f, .91f, .82f);
}
void dropdown(float x,float y,float w,const char* value) {
    rect(x,y,w,26,.20f,.20f,.21f); label(value,x+10,y+8,1.45f);
    rect(x+w-23,y+3,19,20,.58f,.58f,.58f); rect(x+w-17,y+10,7,2,.12f,.12f,.12f);
}
void slider(float x,float y,float w,float value) {
    rect(x,y,w,5,.84f,.84f,.84f); rect(x+value*w-5,y-5,10,15,.78f,.78f,.78f);
}
Preset nextPreset(Preset current) {
    switch (current) {
        case Preset::Auto: return Preset::VeryLow;
        case Preset::VeryLow: return Preset::Low;
        case Preset::Low: return Preset::Medium;
        case Preset::Medium: return Preset::High;
        case Preset::High: return Preset::Ultra;
        case Preset::Ultra: return Preset::Custom;
        case Preset::Custom: default: return Preset::Auto;
    }
}
}
bool initRenderer(AAssetManager* assetManager){
 glDisable(GL_DEPTH_TEST);
 const char* vs="attribute vec2 aPos; attribute vec2 aUv; varying vec2 vUv; void main(){ gl_Position=vec4(aPos,0.0,1.0); vUv=aUv; }";
 const char* fs="precision mediump float; varying vec2 vUv; uniform sampler2D uTex; void main(){ gl_FragColor=texture2D(uTex,vUv); }";
 GLuint v=glCreateShader(GL_VERTEX_SHADER), f=glCreateShader(GL_FRAGMENT_SHADER);
 glShaderSource(v,1,&vs,nullptr); glCompileShader(v); glShaderSource(f,1,&fs,nullptr); glCompileShader(f);
 GLint vok=GL_FALSE, fok=GL_FALSE; glGetShaderiv(v,GL_COMPILE_STATUS,&vok); glGetShaderiv(f,GL_COMPILE_STATUS,&fok);
 if(vok==GL_TRUE && fok==GL_TRUE){ previewProgram=glCreateProgram(); glAttachShader(previewProgram,v); glAttachShader(previewProgram,f); glLinkProgram(previewProgram); GLint ok=GL_FALSE; glGetProgramiv(previewProgram,GL_LINK_STATUS,&ok); if(ok!=GL_TRUE){glDeleteProgram(previewProgram);previewProgram=0;} }
 glDeleteShader(v); glDeleteShader(f);
 if(previewProgram){previewPosition=glGetAttribLocation(previewProgram,"aPos");previewUv=glGetAttribLocation(previewProgram,"aUv");previewSampler=glGetUniformLocation(previewProgram,"uTex");}
 launchTime = std::chrono::steady_clock::now();
 glClearColor(.12f,.15f,.17f,1); initTextRenderer();
 hachirokuSplashTexture=loadImageAssetTexture(assetManager,"hachiroku_splash.png.b64");
 if(!hachirokuSplashTexture) __android_log_print(ANDROID_LOG_ERROR,"ETS1Splash","Hachiroku splash texture unavailable; using fallback");
 return glGetError()==GL_NO_ERROR;
}
void setDiagnosticTexture(unsigned int texture){previewTexture=(GLuint)texture;}
void drawTexturePreviewAt(float x,float y,float w,float h){
 if(!previewTexture || !previewProgram || previewPosition<0 || previewUv<0 || previewSampler<0)return;
 const float x0=x*sx,x1=(x+w)*sx,y0=y*sy,y1=(y+h)*sy;
 const float l=2.f*x0/screenW-1.f,r=2.f*x1/screenW-1.f,t=1.f-2.f*y0/screenH,b=1.f-2.f*y1/screenH;
 const GLfloat vertices[]={l,b,0,1,r,b,1,1,l,t,0,0,r,t,1,0};
 glUseProgram(previewProgram); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D,previewTexture); glUniform1i(previewSampler,0);
 glEnableVertexAttribArray((GLuint)previewPosition); glEnableVertexAttribArray((GLuint)previewUv);
 glVertexAttribPointer((GLuint)previewPosition,2,GL_FLOAT,GL_FALSE,4*sizeof(GLfloat),vertices); glVertexAttribPointer((GLuint)previewUv,2,GL_FLOAT,GL_FALSE,4*sizeof(GLfloat),vertices+2);
 glDrawArrays(GL_TRIANGLE_STRIP,0,4); glDisableVertexAttribArray((GLuint)previewPosition); glDisableVertexAttribArray((GLuint)previewUv); glBindTexture(GL_TEXTURE_2D,0); glUseProgram(0);
}
void resizeRenderer(int width,int height){screenW=width;screenH=height;glViewport(0,0,width,height);sx=width/1024.f;sy=height/600.f;}
void drawFrame(const GraphicsSettings& s) {
    const auto frameNow = std::chrono::steady_clock::now();
    frameStats.frame(static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(frameNow.time_since_epoch()).count()));
    const float elapsed = std::chrono::duration<float>(std::chrono::steady_clock::now() - launchTime).count();
    // Phase 1: Hachiroku port splash. Phase 2: ETS1-style loading screen.
    if (elapsed < 2.8f) {
        glClearColor(.025f,.045f,.065f,1); glClear(GL_COLOR_BUFFER_BIT);
        if (hachirokuSplashTexture && previewProgram && previewPosition>=0 && previewUv>=0 && previewSampler>=0) {
            const GLfloat vertices[]={-1.f,-1.f,0.f,1.f, 1.f,-1.f,1.f,1.f, -1.f,1.f,0.f,0.f, 1.f,1.f,1.f,0.f};
            glUseProgram(previewProgram); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D,hachirokuSplashTexture); glUniform1i(previewSampler,0);
            glEnableVertexAttribArray((GLuint)previewPosition); glEnableVertexAttribArray((GLuint)previewUv);
            glVertexAttribPointer((GLuint)previewPosition,2,GL_FLOAT,GL_FALSE,4*sizeof(GLfloat),vertices);
            glVertexAttribPointer((GLuint)previewUv,2,GL_FLOAT,GL_FALSE,4*sizeof(GLfloat),vertices+2);
            glDrawArrays(GL_TRIANGLE_STRIP,0,4);
            glDisableVertexAttribArray((GLuint)previewPosition); glDisableVertexAttribArray((GLuint)previewUv); glBindTexture(GL_TEXTURE_2D,0); glUseProgram(0);
        } else {
            rect(0,0,1024,7,.68f,.52f,.28f);
            rect(160,145,704,310,.07f,.10f,.14f);
            label("HACHIROKU OFFICIAL",365,255,1.8f,.96f,.96f,.94f);
            label("EURO TRUCK SIMULATOR 1",300,300,1.6f,.94f,.94f,.91f);
        }
        return;
    }
    if (elapsed < 6.4f) {
        const float loadingTime = elapsed - 2.8f;
        const float progress = std::max(0.0f, std::min(1.0f, startupProgress));
        const int dots = (static_cast<int>(loadingTime * 2.0f) % 3) + 1;
        glClearColor(1.f,1.f,1.f,1.f); glClear(GL_COLOR_BUFFER_BIT);
        label("EURO TRUCK",374,194,3.0f,1.0f,.61f,.02f);
        label("SIMULATOR",438,250,2.5f,.70f,.05f,.08f);
        label("LOADING",454,340,1.8f,.35f,.35f,.35f);
        if (dots >= 1) label(".",535,340,1.8f,.35f,.35f,.35f);
        if (dots >= 2) label(".",547,340,1.8f,.35f,.35f,.35f);
        if (dots >= 3) label(".",559,340,1.8f,.35f,.35f,.35f);
        rect(388,395,248,4,.80f,.80f,.80f);
        rect(388,395,248*progress,4,.95f,.62f,.02f);
        rect(388,395,4,30,.95f,.62f,.02f);
        rect(632,395,4,30,.95f,.62f,.02f);
        rect(388,421,248,4,.80f,.80f,.80f);
        drawPerformanceHud();
        return;
    }
    glClearColor(1.f,1.f,1.f,1.f); glClear(GL_COLOR_BUFFER_BIT);
    // ETS1 PC-inspired main lobby. The original 3D truck stage will be connected
    // after the legacy PMG/PMD model and material pipeline is implemented.
    if (lobbyPage == 0) {
      // Soft floor band and subtle stage grid.
      rect(0,475,1024,125,.93f,.93f,.92f);
      for(int gx=330;gx<700;gx+=28) rect((float)gx,180,1,300,.91f,.91f,.90f);
      for(int gy=180;gy<480;gy+=28) rect(300,(float)gy,420,1,.92f,.92f,.91f);
      label("EURO TRUCK",410,54,2.6f,1.0f,.61f,.02f);
      label("SIMULATOR",442,92,1.8f,.72f,.08f,.10f);
      // Temporary stage marker: no fake 3D truck is drawn while the real game model
      // loader is still being built.
      // The showroom workbench displays a real decoded DDS when available.
      // A PMG/PMD decoder is still required before drawing the actual truck mesh.
      rect(350,155,324,245,.90f,.90f,.89f);
      rect(360,165,304,225,.98f,.98f,.97f);
      label("TRUCK SHOWROOM",405,175,1.5f,.42f,.42f,.40f);
      if (previewTexture) {
        rect(385,210,250,145,.12f,.13f,.15f);
        drawTexturePreviewAt(390,215,240,135);
      } else {
        label("WAITING FOR GAME TEXTURE",390,255,1.1f,.55f,.55f,.53f);
      }
      label("MODEL MESH DECODER IN PROGRESS",365,370,1.0f,.72f,.55f,.30f);
      rect(805,28,180,34,.25f,.30f,.35f);
      label("ASSET BROWSER",820,39,1.1f,.98f,.82f,.52f);
      const char* menu[]={"NEW GAME","LOAD GAME","OPTIONS","CREDITS","QUIT GAME"};
      const float mx[]={45,225,445,655,850};
      const float mw[]={145,165,130,125,145};
      for(int i=0;i<5;i++){
        label(menu[i],mx[i],493,1.55f,.95f,.57f,.08f);
        rect(mx[i],518,mw[i],2,.94f,.78f,.45f);
      }
      label("SCS SOFTWARE",445,555,1.0f,.45f,.45f,.44f);
      label("1.3",950,566,1.0f,.95f,.62f,.12f);
        drawPerformanceHud();
        return;
    }
    if (lobbyPage == 6) {
      rect(0,0,1024,600,.94f,.94f,.93f);
      rect(28,24,968,552,.99f,.99f,.98f);
      label("ETS1 ASSET BROWSER",55,45,2.0f,.85f,.53f,.12f);
      label("READING BASE SCS DIRECTLY - NO FULL EXTRACTION",55,78,1.0f,.38f,.38f,.38f);
      rect(48,110,480,410,.78f,.78f,.77f);
      rect(56,118,464,394,.91f,.91f,.90f);
      label("MODEL AND TEXTURE FILES",72,130,1.2f,.30f,.30f,.30f);
      const size_t start = browserPage * 9;
      for (size_t row=0; row<9; ++row) {
        const size_t index=start+row;
        const float yy=164.f+row*36.f;
        if (index < browserAssets.size()) {
          if (browserAssets[index] == selectedAssetPath) rect(66,yy-5,444,30,.82f,.75f,.62f);
          label(browserAssets[index].c_str(),76,yy,0.95f,.18f,.18f,.18f);
        } else {
          label("NO MORE ASSETS",76,yy,0.95f,.55f,.55f,.55f);
        }
      }
      rect(550,110,420,410,.18f,.20f,.22f);
      label("ASSET SUMMARY",575,135,1.4f,.98f,.80f,.48f);
      label("PMG GEOMETRY",575,180,1.0f); label(std::to_string(browserCatalog.modelGeometry).c_str(),850,180,1.0f,.95f,.78f,.45f);
      label("PMD DESCRIPTORS",575,212,1.0f); label(std::to_string(browserCatalog.modelDescriptors).c_str(),850,212,1.0f,.95f,.78f,.45f);
      label("PMA ANIMATIONS",575,244,1.0f); label(std::to_string(browserCatalog.animations).c_str(),850,244,1.0f,.95f,.78f,.45f);
      label("DDS TEXTURES",575,276,1.0f); label(std::to_string(browserCatalog.textures).c_str(),850,276,1.0f,.95f,.78f,.45f);
      label("TOBJ REFERENCES",575,308,1.0f); label(std::to_string(browserCatalog.textureRefs).c_str(),850,308,1.0f,.95f,.78f,.45f);
      label("MAT MATERIALS",575,340,1.0f); label(std::to_string(browserCatalog.materials).c_str(),850,340,1.0f,.95f,.78f,.45f);
      label("TOTAL ARCHIVE ENTRIES",575,385,1.0f); label(std::to_string(browserCatalog.total).c_str(),850,385,1.0f,.95f,.78f,.45f);
      label("TEXTURE PREVIEW",575,430,1.0f,.98f,.80f,.48f);
      if (previewTexture) drawTexturePreviewAt(650,405,280,105);
      else label("SELECT A DDS TO PREVIEW",575,462,0.9f,.90f,.90f,.90f);
      if (!selectedAssetPath.empty()) label(selectedAssetPath.c_str(),575,495,0.65f,.78f,.78f,.74f);
      rect(55,535,110,28,.25f,.25f,.26f); label("BACK",85,544,1.1f);
      rect(185,535,110,28,.25f,.25f,.26f); label("PREV",215,544,1.1f);
      rect(310,535,110,28,.25f,.25f,.26f); label("NEXT",340,544,1.1f);
      label("PAGE",450,544,1.0f,.3f,.3f,.3f);
      label(std::to_string(browserPage+1).c_str(),500,544,1.0f,.3f,.3f,.3f);
        drawPerformanceHud();
        return;
    }
    if (lobbyPage == 2) {
      rect(0,0,1024,600,1.f,1.f,1.f);
      label("EURO TRUCK",410,54,2.6f,1.0f,.61f,.02f);
      rect(285,105,454,385,.84f,.84f,.83f);
      rect(295,115,434,365,.98f,.98f,.97f);
      label("LOAD GAME",435,128,1.8f,.91f,.55f,.08f);
      rect(315,165,394,250,.55f,.55f,.54f);
      if (saveGameSlots.empty()) {
        label("NO SAVE GAMES FOUND",385,255,1.5f,.35f,.35f,.35f);
        label("PLACE YOUR ETS1 SAVE FILES IN DOCUMENTS/SAVE",330,292,0.9f,.45f,.45f,.45f);
      } else {
        const size_t visible = std::min<size_t>(saveGameSlots.size(), 7);
        for (size_t i=0; i<visible; ++i) {
          const float rowY=180.0f+static_cast<float>(i)*32.0f;
          if (i==selectedSaveSlot) rect(330,rowY-5,360,27,.83f,.76f,.62f);
          label(saveGameSlots[i].c_str(),345,rowY,1.05f,.22f,.22f,.22f);
        }
        label("SAVE FILES DETECTED - LOAD PARSER NOT CONNECTED",330,410,0.82f,.58f,.38f,.18f);
      }
      rect(315,430,105,32,.28f,.28f,.29f); label("LOAD",345,440,1.1f);
      rect(435,430,105,32,.48f,.20f,.18f); label("DELETE",450,440,1.0f);
      rect(555,430,105,32,.28f,.28f,.29f); label("CLOSE",575,440,1.0f);
        drawPerformanceHud();
        return;
    }
    if (lobbyPage == 3) {
      label("CREDITS",450,130,2.0f,.95f,.60f,.08f);
      label("HACHIROKU OFFICIAL",380,220,1.8f,.25f,.35f,.48f);
      label("UNOFFICIAL ANDROID PORT PROJECT",340,265,1.1f,.4f,.4f,.4f);
      label("BACK",60,540,1.4f,.35f,.35f,.35f);
        drawPerformanceHud();
        return;
    }
    if (lobbyPage == 7) {
      rect(0,0,1024,600,.08f,.09f,.10f,.55f);
      rect(270,190,484,220,.94f,.94f,.93f);
      label("DELETE SAVE GAME?",390,225,1.6f,.72f,.18f,.12f);
      if(selectedSaveSlot<saveGameSlots.size()) label(saveGameSlots[selectedSaveSlot].c_str(),330,275,1.0f,.25f,.25f,.25f);
      rect(315,330,150,42,.55f,.18f,.15f); label("DELETE",360,345,1.2f);
      rect(555,330,150,42,.28f,.28f,.29f); label("CANCEL",590,345,1.2f);
      drawPerformanceHud(); return;
    }
    if (lobbyPage == 4 || lobbyPage == 5) {
      // ETS1-style modal confirmation over the showroom lobby.
      rect(0,0,1024,600,.10f,.12f,.14f,.36f);
      rect(245,125,534,350,.82f,.82f,.81f);
      rect(255,135,514,330,.98f,.98f,.97f);
      rect(255,135,514,34,.68f,.68f,.67f);
      label(lobbyPage==4?"CONFIRMATION":"NEW GAME",440,146,1.55f,.92f,.57f,.12f);
      label("EURO TRUCK",405,205,2.0f,1.0f,.61f,.02f);
      label("SIMULATOR",430,240,1.45f,.72f,.08f,.10f);
      label(lobbyPage==4?"Are you sure you want to exit the game?":"Start a new ETS1 profile?",330,300,1.15f,.22f,.22f,.22f);
      rect(290,390,170,38,.28f,.28f,.29f);
      rect(565,390,170,38,.28f,.28f,.29f);
      label(lobbyPage==4?"YES":"CONTINUE",345,403,1.25f,.96f,.96f,.96f);
      label("NO",640,403,1.25f,.96f,.96f,.96f);
      if(lobbyPage==5) label("Driving core is still under development.",330,345,1.0f,.58f,.40f,.20f);
      drawPerformanceHud();
      return;
    }
    glClearColor(.84f,.84f,.82f,1); glClear(GL_COLOR_BUFFER_BIT);
    // PC-inspired translucent options window, with safe margins for portrait and landscape.
    rect(26,24,972,552,.98f,.98f,.97f);
    rect(38,38,948,524,.72f,.72f,.71f);
    rect(38,38,948,40,.88f,.88f,.86f);
    label("OPTIONS",460,51,1.8f,.78f,.57f,.24f);
    const char* tabs[]={"DISPLAY","KEYBOARD","CONTROLLER","AUDIO","GAMEPLAY"};
    const float tabX[]={105,255,405,595,735};
    for(int i=0;i<5;i++){rect(tabX[i],480, i==2?145: i==4?155:135,34,selectedTab==i?.27f:.34f,selectedTab==i?.27f:.34f,selectedTab==i?.28f:.35f);label(tabs[i],tabX[i]+10,492,1.15f);}
    if(selectedTab==0){
      label("RENDER SCALE",85,110,1.45f);
      const std::string scaleLabel = std::to_string(s.renderScalePercent) + "%";
      dropdown(315,102,190,scaleLabel.c_str());
      label("VSYNC",85,150,1.45f); rect(315,145,20,20,.18f,.18f,.18f); if(s.vsync)rect(319,149,12,12,.82f,.82f,.82f);
      label("ANTIALIASING MODE",85,190,1.35f); dropdown(315,182,190,s.antiAliasing?"2X":"OFF");
      label("BRIGHTNESS",85,230,1.45f); slider(315,240,360,brightness);
      label("REFLECTION DETAIL",85,270,1.35f); dropdown(315,262,190,s.shadowQuality>=2?"HIGH":s.shadowQuality?"MEDIUM":"LOW");
      label("TEXTURE QUALITY",85,310,1.45f); dropdown(315,302,190,s.textureQuality>=2?"HIGH":s.textureQuality?"NORMAL":"LOW");
      label("ANISOTROPIC FILTERING",85,350,1.25f); slider(315,360,360,.5f);
      label("GRAPHICS PRESET",85,400,1.35f);
      dropdown(315,392,190,presetName(s.preset));
      rect(315,430,120,25,.28f,.28f,.29f); label("APPLY",345,438,1.2f);
      rect(450,430,120,25,.28f,.28f,.29f); label("DEFAULTS",463,438,1.0f);
    } else if (selectedTab == 3) {
      label("AUDIO SETTINGS",85,105,1.65f,.25f,.25f,.25f);
      label("MASTER VOLUME",85,120,1.25f,.22f,.22f,.22f);
      slider(350,130,390,s.masterVolume/100.0f);
      label((std::to_string(s.masterVolume)+"%").c_str(),770,120,1.1f,.28f,.28f,.28f);
      label("MUSIC VOLUME",85,175,1.25f,.22f,.22f,.22f);
      slider(350,185,390,s.musicVolume/100.0f);
      label((std::to_string(s.musicVolume)+"%").c_str(),770,175,1.1f,.28f,.28f,.28f);
      label("SOUND EFFECTS VOLUME",85,230,1.15f,.22f,.22f,.22f);
      slider(350,240,390,s.effectsVolume/100.0f);
      label((std::to_string(s.effectsVolume)+"%").c_str(),770,230,1.1f,.28f,.28f,.28f);
      label("REVERSE STEREO",85,305,1.2f,.22f,.22f,.22f);
      rect(350,297,24,24,.18f,.18f,.18f); if(s.reverseStereo)rect(355,302,14,14,.92f,.92f,.92f);
      label(s.reverseStereo?"ON":"OFF",395,305,1.05f,.25f,.25f,.25f);
      label("SOUND EFFECTS",85,350,1.2f,.22f,.22f,.22f);
      rect(350,342,24,24,.18f,.18f,.18f); if(s.soundEffectsEnabled)rect(355,347,14,14,.92f,.92f,.92f);
      label(s.soundEffectsEnabled?"ON":"OFF",395,350,1.05f,.25f,.25f,.25f);
      label("MUSIC",85,395,1.2f,.22f,.22f,.22f);
      rect(350,387,24,24,.18f,.18f,.18f); if(s.musicEnabled)rect(355,392,14,14,.92f,.92f,.92f);
      label(s.musicEnabled?"ON":"OFF",395,395,1.05f,.25f,.25f,.25f);
      label("Preferences are saved on this device.",85,430,1.0f,.42f,.42f,.42f);
      label("Audio playback engine is not connected yet.",85,455,1.0f,.62f,.42f,.22f);
    } else {
      label("CONTROLS AND GAMEPLAY CONFIGURATION",85,150,1.45f,.25f,.25f,.25f);
      label("This section is reserved for the complete ETS1",85,205,1.1f,.42f,.42f,.42f);
      label("keyboard, controller and gameplay settings.",85,232,1.1f,.42f,.42f,.42f);
    }
    if (dropdownOpen && selectedTab == 0 && dropdownRow >= 0) {
      const char* choices[6] = {};
      int count = 0;
      if (dropdownRow == 0) { const char* v[]={"50%","75%","100%","125%","150%"}; for(int i=0;i<5;i++)choices[i]=v[i]; count=5; }
      else if (dropdownRow == 1) { const char* v[]={"OFF","2X","4X"}; for(int i=0;i<3;i++)choices[i]=v[i]; count=3; }
      else if (dropdownRow == 2) { const char* v[]={"LOW","MEDIUM","HIGH"}; for(int i=0;i<3;i++)choices[i]=v[i]; count=3; }
      else if (dropdownRow == 3) { const char* v[]={"LOW","NORMAL","HIGH","ULTRA"}; for(int i=0;i<4;i++)choices[i]=v[i]; count=4; }
      else if (dropdownRow == 4) { const char* v[]={"AUTO","VERY LOW","LOW","MEDIUM","HIGH","ULTRA"}; for(int i=0;i<6;i++)choices[i]=v[i]; count=6; }
      const float popupY = dropdownRow==0?130.f:dropdownRow==1?210.f:dropdownRow==2?290.f:dropdownRow==3?330.f:420.f;
      rect(315,popupY,190,static_cast<float>(count)*30.f,.16f,.17f,.18f);
      for(int i=0;i<count;i++) {
        rect(318,popupY+static_cast<float>(i)*30.f,184,29,.23f,.24f,.25f);
        label(choices[i],330,popupY+static_cast<float>(i)*30.f+9,1.1f,.98f,.98f,.96f);
      }
    }
    rect(38,562,130,0,.8f,.8f,.8f);
    label("CLOSE",40,540,1.35f,.35f,.35f,.35f);
    if(previewTexture){ rect(690,80,290,235,.12f,.13f,.15f); label("DDS PREVIEW",710,85,1.2f,.95f,.78f,.40f); drawTexturePreviewAt(700,115,270,190); }
    drawPerformanceHud();
}
void handleTouch(float x,float y,int action,GraphicsSettings& s){
    if(action!=1)return;
    const float ux=x/sx, uy=y/sy;
    if(lobbyPage==0){
      if(ux>=800&&uy>=20&&uy<=75){lobbyPage=6;browserPage=0;return;}
      if(uy>=475&&uy<=555){
        if(ux<205){lobbyPage=5;}
        else if(ux<420){lobbyPage=2;}
        else if(ux<625){lobbyPage=1;selectedTab=0;}
        else if(ux<825){lobbyPage=3;}
        else {lobbyPage=4;}
      }
      return;
    }
    if (lobbyPage == 6) {
      // Select an archive entry from the visible list; DDS entries are decoded on demand.
      if (ux >= 66 && ux <= 510 && uy >= 158 && uy < 488) {
        const size_t row = static_cast<size_t>((uy - 158) / 36);
        const size_t index = browserPage * 9 + row;
        if (index < browserAssets.size()) selectedAssetPath = browserAssets[index];
        return;
      }
      // Asset Browser navigation: BACK, PREV and NEXT controls.
      if (uy >= 530 && uy <= 570) {
        if (ux >= 55 && ux <= 165) {
          lobbyPage = 0;
          return;
        }
        if (ux >= 185 && ux <= 295) {
          if (browserPage > 0) --browserPage;
          return;
        }
        if (ux >= 310 && ux <= 420) {
          const size_t pageCount = (browserAssets.size() + 8) / 9;
          if (browserPage + 1 < pageCount) ++browserPage;
          return;
        }
      }
      return;
    }
    if(lobbyPage==2){
      if(uy>=430&&uy<=470&&ux>=315&&ux<=420&&!saveGameSlots.empty()){loadSaveRequested=true;return;}
      if(uy>=430&&uy<=470&&ux>=435&&ux<=540&&!saveGameSlots.empty()){lobbyPage=7;return;}
      if(uy>=430&&uy<=470&&ux>=555&&ux<=660){lobbyPage=0;return;}
      if(uy>=175&&uy<405&&!saveGameSlots.empty()){
        const size_t row=static_cast<size_t>((uy-175)/32);
        if(row<saveGameSlots.size()&&row<7)selectedSaveSlot=row;
        return;
      }
      if(uy>420||uy<80)lobbyPage=0;
      return;
    }
    if(lobbyPage==3){if(uy>420||uy<80)lobbyPage=0;return;}
    if(lobbyPage==7){
      if(uy>=320&&uy<=385&&ux>=300&&ux<=480){deleteSaveRequested=true;lobbyPage=2;return;}
      if(uy>=320&&uy<=385&&ux>=540&&ux<=720){lobbyPage=2;return;}
      return;
    }
    if(lobbyPage==4){
      if(uy>=380&&uy<=440&&ux>=280&&ux<=470){quitRequested=true;return;}
      if(uy>=380&&uy<=440&&ux>=550&&ux<=750){lobbyPage=0;return;}
      return;
    }
    if(lobbyPage==5){
      if(uy>=380&&uy<=440&&ux>=550&&ux<=750){lobbyPage=0;return;}
      if(uy>=380&&uy<=440&&ux>=280&&ux<=470){lobbyPage=0;return;}
      return;
    }
    if(lobbyPage==1 && uy>=530 && ux<150){lobbyPage=0;return;}
    if(uy>=480&&uy<=520){if(ux<240)selectedTab=0;else if(ux<400)selectedTab=1;else if(ux<590)selectedTab=2;else if(ux<730)selectedTab=3;else selectedTab=4;dropdownOpen=false;dropdownRow=-1;return;}
    if (dropdownOpen && selectedTab == 0 && dropdownRow >= 0) {
      const float popupY = dropdownRow==0?130.f:dropdownRow==1?210.f:dropdownRow==2?290.f:dropdownRow==3?330.f:420.f;
      const int count = dropdownRow==0?5:dropdownRow==1?3:dropdownRow==2?3:dropdownRow==3?4:6;
      if (ux>=315 && ux<=505 && uy>=popupY && uy<popupY+count*30.f) {
        const int choice=static_cast<int>((uy-popupY)/30.f);
        if(dropdownRow==0){ const int values[]={50,75,100,125,150}; s.renderScalePercent=values[choice]; }
        else if(dropdownRow==1) s.antiAliasing=choice==0?0:choice==1?1:2;
        else if(dropdownRow==2) s.shadowQuality=choice+1;
        else if(dropdownRow==3) s.textureQuality=choice;
        else { const Preset values[]={Preset::Auto,Preset::VeryLow,Preset::Low,Preset::Medium,Preset::High,Preset::Ultra}; s=makePreset(values[choice],detectDeviceCapabilities()); }
        s.preset=Preset::Custom;
      }
      dropdownOpen=false; dropdownRow=-1; return;
    }
    if (selectedTab == 3) {
      if (uy >= 105 && uy <= 150 && ux >= 350 && ux <= 740) s.masterVolume = std::max(0, std::min(100, static_cast<int>((ux-350)/390*100)));
      else if (uy >= 160 && uy <= 205 && ux >= 350 && ux <= 740) s.musicVolume = std::max(0, std::min(100, static_cast<int>((ux-350)/390*100)));
      else if (uy >= 225 && uy <= 270 && ux >= 350 && ux <= 740) s.effectsVolume = std::max(0, std::min(100, static_cast<int>((ux-350)/390*100)));
      else if (uy >= 285 && uy <= 325 && ux >= 340 && ux <= 470) s.reverseStereo = !s.reverseStereo;
      else if (uy >= 330 && uy <= 370 && ux >= 340 && ux <= 470) s.soundEffectsEnabled = !s.soundEffectsEnabled;
      else if (uy >= 375 && uy <= 415 && ux >= 340 && ux <= 470) s.musicEnabled = !s.musicEnabled;
      return;
    }
    if(selectedTab!=0)return;
    if(ux>=315&&ux<=505&&uy>=102&&uy<=128){dropdownOpen=true;dropdownRow=0;return;}
    else if(ux>=315&&ux<=505&&uy>=182&&uy<=208){dropdownOpen=true;dropdownRow=1;return;}
    else if(ux>=315&&ux<=505&&uy>=262&&uy<=288){dropdownOpen=true;dropdownRow=2;return;}
    else if(ux>=315&&ux<=505&&uy>=302&&uy<=328){dropdownOpen=true;dropdownRow=3;return;}
    else if(ux>=315&&ux<=505&&uy>=392&&uy<=420){dropdownOpen=true;dropdownRow=4;return;}
    else if(ux>=315&&ux<=355&&uy>=140&&uy<=170){s.vsync=!s.vsync;s.preset=Preset::Custom;}
    else if(ux>=315&&ux<=675&&uy>=225&&uy<=255){brightness=std::max(0.f,std::min(1.f,(ux-315)/360.f));s.preset=Preset::Custom;}
    else if(ux>=315&&ux<=675&&uy>=345&&uy<=375){s.renderScalePercent=50+(int)((ux-315)/360*100);s.preset=Preset::Custom;}
    else if(ux>=315&&ux<=440&&uy>=430&&uy<=460){/* Settings are saved by the activity layer after each touch. */}
    else if(ux>=450&&ux<=575&&uy>=430&&uy<=460){s=makePreset(Preset::Auto,detectDeviceCapabilities());}
}
std::string takeSelectedAssetPath() {
    std::string path = selectedAssetPath;
    selectedAssetPath.clear();
    return path;
}
void setStartupProgress(float progress, bool finished) { startupProgress=std::max(0.0f,std::min(1.0f,progress)); startupFinished=finished; }
bool consumeDeleteSaveRequest(){const bool v=deleteSaveRequested;deleteSaveRequested=false;return v;}
bool consumeLoadSaveRequest(){const bool v=loadSaveRequested;loadSaveRequested=false;return v;}
size_t selectedSaveGameIndex(){return selectedSaveSlot;}
void removeSaveGameSlot(size_t index){if(index<saveGameSlots.size()){saveGameSlots.erase(saveGameSlots.begin()+static_cast<std::ptrdiff_t>(index));if(selectedSaveSlot>=saveGameSlots.size())selectedSaveSlot=saveGameSlots.empty()?0:saveGameSlots.size()-1;}}
void setSaveGameSlots(const std::vector<std::string>& slots) {
    saveGameSlots = slots;
    selectedSaveSlot = 0;
}
void setAssetBrowserData(const std::vector<std::string>& assets, const AssetCatalog& catalog) {
    browserAssets = assets;
    browserCatalog = catalog;
    const size_t pageCount = (browserAssets.size() + 8) / 9;
    if (pageCount == 0) browserPage = 0;
    else if (browserPage >= pageCount) browserPage = pageCount - 1;
}
bool consumeQuitRequest(){const bool requested=quitRequested;quitRequested=false;return requested;}
void shutdownRenderer(){shutdownTextRenderer();if(hachirokuSplashTexture){glDeleteTextures(1,&hachirokuSplashTexture);hachirokuSplashTexture=0;}if(previewProgram){glDeleteProgram(previewProgram);previewProgram=0;}previewTexture=0;browserAssets.clear();}
}
