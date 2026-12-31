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
int lobbyPage=0; // 0 lobby, 1 options, 2 load-game panel, 3 credits, 4 confirmation

bool dropdownOpen=false;
GLuint previewTexture=0;
GLuint previewProgram=0;
GLint previewPosition=-1, previewUv=-1, previewSampler=-1;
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
bool initRenderer(){
 glDisable(GL_DEPTH_TEST);
 const char* vs="attribute vec2 aPos; attribute vec2 aUv; varying vec2 vUv; void main(){ gl_Position=vec4(aPos,0.0,1.0); vUv=aUv; }";
 const char* fs="precision mediump float; varying vec2 vUv; uniform sampler2D uTex; void main(){ gl_FragColor=texture2D(uTex,vUv); }";
 GLuint v=glCreateShader(GL_VERTEX_SHADER), f=glCreateShader(GL_FRAGMENT_SHADER);
 glShaderSource(v,1,&vs,nullptr); glCompileShader(v); glShaderSource(f,1,&fs,nullptr); glCompileShader(f);
 GLint vok=GL_FALSE, fok=GL_FALSE; glGetShaderiv(v,GL_COMPILE_STATUS,&vok); glGetShaderiv(f,GL_COMPILE_STATUS,&fok);
 if(vok==GL_TRUE && fok==GL_TRUE){ previewProgram=glCreateProgram(); glAttachShader(previewProgram,v); glAttachShader(previewProgram,f); glLinkProgram(previewProgram); GLint ok=GL_FALSE; glGetProgramiv(previewProgram,GL_LINK_STATUS,&ok); if(ok!=GL_TRUE){glDeleteProgram(previewProgram);previewProgram=0;} }
 glDeleteShader(v); glDeleteShader(f);
 if(previewProgram){previewPosition=glGetAttribLocation(previewProgram,"aPos");previewUv=glGetAttribLocation(previewProgram,"aUv");previewSampler=glGetUniformLocation(previewProgram,"uTex");}
 glClearColor(.12f,.15f,.17f,1); return glGetError()==GL_NO_ERROR;
}
void setDiagnosticTexture(unsigned int texture){previewTexture=(GLuint)texture;}
void drawTexturePreview(){
 if(!previewTexture || !previewProgram || previewPosition<0 || previewUv<0 || previewSampler<0)return;
 const float x0=700.f*sx,x1=970.f*sx,y0=100.f*sy,y1=300.f*sy;
 const float l=2.f*x0/screenW-1.f,r=2.f*x1/screenW-1.f,t=1.f-2.f*y0/screenH,b=1.f-2.f*y1/screenH;
 const GLfloat vertices[]={l,b,0,1,r,b,1,1,l,t,0,0,r,t,1,0};
 glUseProgram(previewProgram); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D,previewTexture); glUniform1i(previewSampler,0);
 glEnableVertexAttribArray((GLuint)previewPosition); glEnableVertexAttribArray((GLuint)previewUv);
 glVertexAttribPointer((GLuint)previewPosition,2,GL_FLOAT,GL_FALSE,4*sizeof(GLfloat),vertices); glVertexAttribPointer((GLuint)previewUv,2,GL_FLOAT,GL_FALSE,4*sizeof(GLfloat),vertices+2);
 glDrawArrays(GL_TRIANGLE_STRIP,0,4); glDisableVertexAttribArray((GLuint)previewPosition); glDisableVertexAttribArray((GLuint)previewUv); glBindTexture(GL_TEXTURE_2D,0); glUseProgram(0);
}
void resizeRenderer(int width,int height){screenW=width;screenH=height;glViewport(0,0,width,height);sx=width/1024.f;sy=height/600.f;}
void drawFrame(const GraphicsSettings& s) {
    const float elapsed = std::chrono::duration<float>(std::chrono::steady_clock::now() - launchTime).count();
    // Phase 1: Hachiroku port splash. Phase 2: ETS1-style loading screen.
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
    if (elapsed < 6.4f) {
        const float loadingTime = elapsed - 2.8f;
        const float progress = std::min(1.0f, loadingTime / 3.6f);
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
      label("ETS1 TRUCK SHOWROOM",365,270,1.5f,.58f,.58f,.57f);
      label("3D ASSET PIPELINE NEXT",370,300,1.15f,.72f,.55f,.30f);
      const char* menu[]={"NEW GAME","LOAD GAME","OPTIONS","CREDITS","QUIT GAME"};
      const float mx[]={45,225,445,655,850};
      const float mw[]={145,165,130,125,145};
      for(int i=0;i<5;i++){
        label(menu[i],mx[i],493,1.55f,.95f,.57f,.08f);
        rect(mx[i],518,mw[i],2,.94f,.78f,.45f);
      }
      label("SCS SOFTWARE",445,555,1.0f,.45f,.45f,.44f);
      label("1.3",950,566,1.0f,.95f,.62f,.12f);
      return;
    }
    if (lobbyPage == 2) {
      rect(0,0,1024,600,1.f,1.f,1.f);
      label("EURO TRUCK",410,54,2.6f,1.0f,.61f,.02f);
      rect(285,105,454,385,.84f,.84f,.83f);
      rect(295,115,434,365,.98f,.98f,.97f);
      label("LOAD GAME",435,128,1.8f,.91f,.55f,.08f);
      rect(315,165,394,250,.55f,.55f,.54f);
      label("NO SAVE GAMES FOUND",385,270,1.5f,.95f,.95f,.95f);
      label("SAVE / LOAD SUPPORT IS COMING LATER",340,300,1.0f,.92f,.92f,.92f);
      label("CLOSE",315,445,1.3f,.35f,.35f,.35f);
      return;
    }
    if (lobbyPage == 3) {
      label("CREDITS",450,130,2.0f,.95f,.60f,.08f);
      label("HACHIROKU OFFICIAL",380,220,1.8f,.25f,.35f,.48f);
      label("UNOFFICIAL ANDROID PORT PROJECT",340,265,1.1f,.4f,.4f,.4f);
      label("BACK",60,540,1.4f,.35f,.35f,.35f);
      return;
    }
    if (lobbyPage == 4 || lobbyPage == 5) {
      rect(280,205,464,175,.78f,.78f,.77f);
      rect(290,215,444,155,.96f,.96f,.95f);
      label(lobbyPage==4?"QUIT GAME":"NEW GAME",425,250,1.8f,.25f,.25f,.25f);
      label(lobbyPage==4?"EXIT ACTION NOT CONNECTED":"GAME STARTUP NOT READY",350,280,1.0f,.45f,.45f,.45f);
      label("BACK",470,325,1.5f,.95f,.55f,.08f);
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
    if(previewTexture){ rect(690,80,290,235,.12f,.13f,.15f); label("DDS PREVIEW",710,85,1.2f,.95f,.78f,.40f); drawTexturePreview(); }
}
void handleTouch(float x,float y,int action,GraphicsSettings& s){
    if(action!=1)return;
    const float ux=x/sx, uy=y/sy;
    if(lobbyPage==0){
      if(uy>=475&&uy<=555){
        if(ux<205){lobbyPage=5;}
        else if(ux<420){lobbyPage=2;}
        else if(ux<625){lobbyPage=1;selectedTab=0;}
        else if(ux<825){lobbyPage=3;}
        else {lobbyPage=4;}
      }
      return;
    }
    if(lobbyPage==2 || lobbyPage==3){if(uy>420 || uy<80)lobbyPage=0;return;}
    if(lobbyPage==4 || lobbyPage==5){if(uy>285){lobbyPage=0;}return;}
    if(lobbyPage==1 && uy>=530 && ux<150){lobbyPage=0;return;}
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
void shutdownRenderer(){if(previewProgram){glDeleteProgram(previewProgram);previewProgram=0;}previewTexture=0;}
}
