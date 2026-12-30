#include "renderer.h"
#include <GLES2/gl2.h>
#include <algorithm>
#include <cmath>
#include <chrono>

namespace ets1 {
namespace {
int screenW=1, screenH=1;
float sx=1.f, sy=1.f;
int selectedTab=0;
bool dropdownOpen=false;
int dropdownRow=-1;
float brightness=0.72f;
const auto launchTime = std::chrono::steady_clock::now();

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
    for(;*s;s++,x+=6*scale) glyph(*s,x,y,scale,r,g,b);
}
void dropdown(float x,float y,float w,const char* value) {
    rect(x,y,w,26,.20f,.20f,.21f); label(value,x+10,y+8,1.45f);
    rect(x+w-23,y+3,19,20,.58f,.58f,.58f); rect(x+w-17,y+10,7,2,.12f,.12f,.12f);
}
void slider(float x,float y,float w,float value) {
    rect(x,y,w,5,.84f,.84f,.84f); rect(x+value*w-5,y-5,10,15,.78f,.78f,.78f);
}
}
bool initRenderer(){ glDisable(GL_DEPTH_TEST); glClearColor(.12f,.15f,.17f,1); return glGetError()==GL_NO_ERROR; }
void resizeRenderer(int width,int height){screenW=width;screenH=height;glViewport(0,0,width,height);sx=width/1024.f;sy=height/600.f;}
void drawFrame(const GraphicsSettings& s) {
    const float elapsed = std::chrono::duration<float>(std::chrono::steady_clock::now() - launchTime).count();
    if (elapsed < 2.8f) {
        glClearColor(.025f,.045f,.065f,1); glClear(GL_COLOR_BUFFER_BIT);
        rect(0,0,1024,7,.68f,.52f,.28f);
        rect(160,145,704,310,.07f,.10f,.14f);
        rect(160,145,704,3,.68f,.52f,.28f);
        label("AN UNOFFICIAL ANDROID PROJECT",330,205,1.35f,.72f,.68f,.55f);
        label("EURO TRUCK SIMULATOR 1",300,255,2.0f,.94f,.94f,.91f);
        rect(375,300,274,2,.68f,.52f,.28f);
        label("MOBILE PORT",420,325,2.0f,.85f,.70f,.42f);
        label("A PORTING PROJECT BY",380,380,1.25f,.68f,.73f,.77f);
        label("HACHIROKU OFFICIAL",365,410,1.8f,.96f,.96f,.94f);
        label("BUILT FOR THE ROAD. REIMAGINED FOR ANDROID.",270,500,1.0f,.62f,.68f,.73f);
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
      label("RESOLUTION",85,110,1.45f); dropdown(315,102,190,"AUTO");
      label("VSYNC",85,150,1.45f); rect(315,145,20,20,.18f,.18f,.18f); if(s.vsync)rect(319,149,12,12,.82f,.82f,.82f);
      label("ANTIALIASING MODE",85,190,1.35f); dropdown(315,182,190,s.antiAliasing?"2X":"OFF");
      label("BRIGHTNESS",85,230,1.45f); slider(315,240,360,brightness);
      label("REFLECTION DETAIL",85,270,1.35f); dropdown(315,262,190,s.shadowQuality>=2?"HIGH":s.shadowQuality?"MEDIUM":"LOW");
      label("TEXTURE QUALITY",85,310,1.45f); dropdown(315,302,190,s.textureQuality>=2?"HIGH":s.textureQuality?"NORMAL":"LOW");
      label("ANISOTROPIC FILTERING",85,350,1.25f); slider(315,360,360,.5f);
      label("GRAPHICS PRESET",85,400,1.35f);
      const char* preset=presetName(s.preset); label(preset,315,400,1.45f,.98f,.78f,.38f);
      rect(315,430,120,25,.28f,.28f,.29f); label("APPLY",345,438,1.2f);
      rect(450,430,120,25,.28f,.28f,.29f); label("DEFAULTS",463,438,1.0f);
    } else {
      label("THIS OPTIONS PAGE IS UNDER CONSTRUCTION",85,160,1.7f,.95f,.88f,.62f);
      label("PC STYLE MENU - ANDROID TOUCH INPUT",85,205,1.4f);
    }
    rect(38,562,130,0,.8f,.8f,.8f);
    label("CLOSE",40,540,1.35f,.35f,.35f,.35f);
}
void handleTouch(float x,float y,int action,GraphicsSettings& s){
    if(action!=1)return;
    const float ux=x/sx, uy=y/sy;
    if(uy>=480&&uy<=520){if(ux<240)selectedTab=0;else if(ux<400)selectedTab=1;else if(ux<590)selectedTab=2;else if(ux<730)selectedTab=3;else selectedTab=4;return;}
    if(selectedTab!=0)return;
    if(ux>=315&&ux<=505&&uy>=102&&uy<=128){s.renderScalePercent=s.renderScalePercent>=100?75:100;s.preset=Preset::Custom;}
    else if(ux>=315&&ux<=355&&uy>=140&&uy<=170){s.vsync=!s.vsync;s.preset=Preset::Custom;}
    else if(ux>=315&&ux<=505&&uy>=182&&uy<=208){s.antiAliasing=s.antiAliasing?0:1;s.preset=Preset::Custom;}
    else if(ux>=315&&ux<=675&&uy>=225&&uy<=255){brightness=std::max(0.f,std::min(1.f,(ux-315)/360.f));s.preset=Preset::Custom;}
    else if(ux>=315&&ux<=505&&uy>=262&&uy<=288){s.shadowQuality=(s.shadowQuality+1)%4;s.preset=Preset::Custom;}
    else if(ux>=315&&ux<=505&&uy>=302&&uy<=328){s.textureQuality=(s.textureQuality+1)%4;s.preset=Preset::Custom;}
    else if(ux>=315&&ux<=675&&uy>=345&&uy<=375){s.renderScalePercent=50+(int)((ux-315)/360*100);s.preset=Preset::Custom;}
    else if(ux>=315&&ux<=440&&uy>=430&&uy<=460){/* Apply is persisted by activity layer. */}
    else if(ux>=450&&ux<=575&&uy>=430&&uy<=460){s=makePreset(Preset::Auto,detectDeviceCapabilities());}
}
void shutdownRenderer(){}
}
