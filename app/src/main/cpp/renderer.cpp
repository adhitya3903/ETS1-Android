#include <cstdio>
#include <map>
#include "renderer.h"
#include <GLES2/gl2.h>
#include <algorithm>
#include <cmath>
#include <limits>
#include <chrono>
#include <string>
#include <vector>
#include "scs_asset_catalog.h"
#include "font_renderer.h"
#include "frame_stats.h"
#include "png_asset_texture.h"
#include "scs_model.h"
#include <android/log.h>

namespace ets1 {
namespace {
int screenW=1, screenH=1;
float sx=1.f, sy=1.f;
int selectedTab=0;
int lobbyPage=0; // 0 lobby, 1 options, 2 load-game panel, 3 credits, 4 confirmation, 5 new game, 6 asset browser
std::vector<std::string> browserAssets;
std::vector<std::string> saveGameSlots;
std::vector<DriverProfile> driverProfiles;
std::string activeProfileId;
std::string requestedProfileId;
bool profileSelectionRequested=false;
size_t selectedSaveSlot=0;
size_t savePage=0;
bool deleteSaveRequested=false;
bool loadSaveRequested=false;
bool newProfileRequested=false;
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

float brightness=0.72f;
auto launchTime = std::chrono::steady_clock::now();
FrameStats frameStats;


GLuint rectProgram=0;
GLuint lobbyVertexBuffer=0, lobbyIndexBuffer=0, lobbyModelProgram=0;
GLint lobbyPosition=-1, lobbyNormal=-1, lobbyUv=-1, lobbyMvp=-1, lobbyModelUniform=-1, lobbySampler=-1, lobbyHasTexture=-1, lobbyAlpha=-1, lobbyReflection=-1;
GLuint lobbyMaterialTexture=0;
struct TexStyle { float r=1.f,g=1.f,b=1.f,a=1.f; int mode=0; };
std::map<GLuint,TexStyle> textureStyles;
GLint lobbyTint=-1, lobbyMode=-1;
TexStyle styleOf(GLuint t){const auto it=textureStyles.find(t);return it==textureStyles.end()?TexStyle{}:it->second;}
void applyStyle(GLuint t){const TexStyle s=styleOf(t);glUniform4f(lobbyTint,s.r,s.g,s.b,s.a);glUniform1f(lobbyMode,static_cast<float>(s.mode));}
std::vector<GLuint> lobbyMaterialTextures;
GLsizei lobbyIndexCount=0;
std::vector<StaticMeshSection> lobbySubmeshes;
struct LobbyDetachedPart {
    GLuint vertexBuffer=0; GLuint indexBuffer=0; GLsizei indexCount=0;
    std::vector<StaticMeshSection> sections;
    std::array<float,16> transform = {1.f,0.f,0.f,0.f, 0.f,1.f,0.f,0.f,
                                      0.f,0.f,1.f,0.f, 0.f,0.f,0.f,1.f};
};
std::vector<LobbyDetachedPart> lobbyDetachedParts;
float lobbyCenter[3]={0,0,0};
float lobbyModelScale=1.f;
float lobbyFloor=-1.5f;
float lobbyHalfDepth=2.25f;
float lobbyHalfWidth=0.85f;
float lobbyYaw=0.20f; // updated from a gentle automatic showroom sway
bool lobbyModelReady=false;
std::string showroomStatus="SCANNING BASE.SCS FOR TRUCK MODEL";
GLint rectPosition=-1, rectColor=-1;
// kotak digambar sebagai quad, jadi alpha benar-benar transparan
void rect(float x,float y,float w,float h,float r,float g,float b,float a=1.f) {
    if(!rectProgram)return;
    const float x0=x/512.f-1.f, x1=(x+w)/512.f-1.f, y0=1.f-y/300.f, y1=1.f-(y+h)/300.f;
    const GLfloat v[]={x0,y0, x1,y0, x0,y1, x1,y1};
    glUseProgram(rectProgram);
    glUniform4f(rectColor,r,g,b,a);
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glEnableVertexAttribArray((GLuint)rectPosition);
    glVertexAttribPointer((GLuint)rectPosition,2,GL_FLOAT,GL_FALSE,0,v);
    glDrawArrays(GL_TRIANGLE_STRIP,0,4);
    glDisableVertexAttribArray((GLuint)rectPosition);
    glDisable(GL_BLEND);
}
void multiply4(float* out,const float* a,const float* b){
    float r[16]={};
    for(int col=0;col<4;col++)for(int row=0;row<4;row++)
      for(int k=0;k<4;k++)r[col*4+row]+=a[k*4+row]*b[col*4+k];
    std::copy(r,r+16,out);
}
void identity4(float* m){std::fill(m,m+16,0.f);m[0]=m[5]=m[10]=m[15]=1.f;}
void translate4(float* m,float x,float y,float z){identity4(m);m[12]=x;m[13]=y;m[14]=z;}
void scale4(float* m,float s){identity4(m);m[0]=m[5]=m[10]=s;}
void rotateY4(float* m,float a){identity4(m);const float c=std::cos(a),s=std::sin(a);m[0]=c;m[2]=-s;m[8]=s;m[10]=c;}
void rotateX4(float* m,float a){identity4(m);const float c=std::cos(a),s=std::sin(a);m[5]=c;m[6]=s;m[9]=-s;m[10]=c;}
void perspective4(float* m,float aspect){
    std::fill(m,m+16,0.f);const float f=1.f/std::tan(0.48f);
    m[0]=f/std::max(.1f,aspect);m[5]=f;m[10]=(100.f+.1f)/(.1f-100.f);
    m[11]=-1.f;m[14]=(2.f*100.f*.1f)/(.1f-100.f);
}
void initLobbyModelProgram(){
    const char* vs="attribute vec3 aPosition; attribute vec3 aNormal; attribute vec2 aUv; uniform mat4 uMvp; uniform mat4 uModel; varying vec3 vNormal; varying vec2 vUv; varying float vReflectFade; void main(){vec4 world=uModel*vec4(aPosition,1.0);vNormal=mat3(uModel)*aNormal;vUv=aUv;vReflectFade=1.0-clamp((-world.y-1.2)/1.2,0.0,1.0);gl_Position=uMvp*vec4(aPosition,1.0);}";
    const char* fs="precision mediump float; varying vec3 vNormal; varying vec2 vUv; varying float vReflectFade; uniform sampler2D uTexture; uniform float uHasTexture; uniform float uAlpha; uniform float uReflection; uniform vec4 uTint; uniform float uMode; void main(){if(uReflection<-0.5){gl_FragColor=vec4(0.22,0.22,0.23,1.0);return;}vec3 n=normalize(vNormal);float l=0.34+0.66*max(dot(n,normalize(vec3(-0.45,0.8,0.5))),0.0);vec4 base=mix(vec4(0.66,0.69,0.72,1.0),texture2D(uTexture,vUv),uHasTexture);float fade=mix(1.0,vReflectFade,uReflection);if(uMode>2.5){vec2 d=abs(vUv*2.0-1.0);float a=(1.0-smoothstep(0.55,1.0,d.x))*(1.0-smoothstep(0.7,1.0,d.y));gl_FragColor=vec4(0.0,0.0,0.0,a*0.8);return;}if(uMode>0.5){gl_FragColor=vec4(mix(base.rgb,uTint.rgb,0.7)*(0.6+0.4*l),uTint.a*uAlpha*fade);return;}gl_FragColor=vec4(base.rgb*uTint.rgb*l,uAlpha*fade);}";
    GLuint v=glCreateShader(GL_VERTEX_SHADER),f=glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(v,1,&vs,nullptr);glCompileShader(v);
    glShaderSource(f,1,&fs,nullptr);glCompileShader(f);
    GLint vertexOk=GL_FALSE,fragmentOk=GL_FALSE;
    glGetShaderiv(v,GL_COMPILE_STATUS,&vertexOk);
    glGetShaderiv(f,GL_COMPILE_STATUS,&fragmentOk);
    if(vertexOk!=GL_TRUE||fragmentOk!=GL_TRUE){
        char log[1024]={};
        GLsizei written=0;
        glGetShaderInfoLog(vertexOk!=GL_TRUE?v:f,sizeof(log)-1,&written,log);
        __android_log_print(ANDROID_LOG_ERROR,"ETS1Showroom",
            "Showroom shader compile failed (vertex=%d fragment=%d): %s",
            vertexOk,fragmentOk,log);
        glDeleteShader(v);glDeleteShader(f);
        return;
    }
    lobbyModelProgram=glCreateProgram();glAttachShader(lobbyModelProgram,v);glAttachShader(lobbyModelProgram,f);
    glBindAttribLocation(lobbyModelProgram,0,"aPosition");glBindAttribLocation(lobbyModelProgram,1,"aNormal");glBindAttribLocation(lobbyModelProgram,2,"aUv");
    glLinkProgram(lobbyModelProgram);glDeleteShader(v);glDeleteShader(f);
    GLint ok=GL_FALSE;glGetProgramiv(lobbyModelProgram,GL_LINK_STATUS,&ok);
    if(ok!=GL_TRUE){
        char log[1024]={};
        GLsizei written=0;
        glGetProgramInfoLog(lobbyModelProgram,sizeof(log)-1,&written,log);
        __android_log_print(ANDROID_LOG_ERROR,"ETS1Showroom","Showroom shader link failed: %s",log);
        glDeleteProgram(lobbyModelProgram);lobbyModelProgram=0;return;
    }
    lobbyPosition=glGetAttribLocation(lobbyModelProgram,"aPosition");
    lobbyNormal=glGetAttribLocation(lobbyModelProgram,"aNormal");
    lobbyUv=glGetAttribLocation(lobbyModelProgram,"aUv");
    lobbySampler=glGetUniformLocation(lobbyModelProgram,"uTexture");
    lobbyHasTexture=glGetUniformLocation(lobbyModelProgram,"uHasTexture");
    lobbyMvp=glGetUniformLocation(lobbyModelProgram,"uMvp");
    lobbyModelUniform=glGetUniformLocation(lobbyModelProgram,"uModel");
    lobbyAlpha=glGetUniformLocation(lobbyModelProgram,"uAlpha");
    lobbyReflection=glGetUniformLocation(lobbyModelProgram,"uReflection");
    lobbyTint=glGetUniformLocation(lobbyModelProgram,"uTint");
    lobbyMode=glGetUniformLocation(lobbyModelProgram,"uMode");
}
void drawLobbyModel(int pass=0){
    const bool reflection=pass==1||pass==2;
    // lobbyFloor = titik terendah model setelah diskalakan
    if(!lobbyModelReady||!lobbyModelProgram||!lobbyVertexBuffer||!lobbyIndexBuffer||lobbyIndexCount<=0)return;
    float t[16],r[16],s[16],tr[16],model[16],view[16],viewTilt[16],proj[16],modelView[16],mvp[16];
    translate4(tr,-lobbyCenter[0],-lobbyCenter[1],-lobbyCenter[2]);
    scale4(s,lobbyModelScale);multiply4(t,s,tr);
    const float elapsed=std::chrono::duration<float>(std::chrono::steady_clock::now()-launchTime).count();
    // Model SCS menghadap -Z, jadi diputar ~180 derajat supaya bagian depan
    // menghadap kamera (tampak 3/4 seperti versi PC), lalu bergoyang halus.
    lobbyYaw=3.14159f+0.55f*std::sin(elapsed*0.42f);
    rotateY4(r,lobbyYaw);multiply4(model,r,t);
    if(reflection){
        float mirrorScale[16],mirrorOffset[16],mirror[16],reflected[16];
        identity4(mirrorScale);mirrorScale[5]=-1.f;
        // Reflect around the showroom floor plane (truck-local Y ~= -1.5).
        translate4(mirrorOffset,0.f,2.f*lobbyFloor,0.f);multiply4(mirror,mirrorOffset,mirrorScale);
        multiply4(reflected,mirror,model);std::copy(reflected,reflected+16,model);
    }
    if(pass==3){ // gepengkan model ke lantai
        float flat[16],offset[16],combined[16],shadow[16];
        identity4(flat);flat[5]=0.f;
        translate4(offset,0.f,lobbyFloor,0.f);multiply4(combined,offset,flat);
        multiply4(shadow,combined,model);std::copy(shadow,shadow+16,model);
    }
    float camera[16];translate4(camera,0.f,-1.15f-lobbyFloor-0.10f*lobbyHalfDepth,-(5.1f+lobbyHalfDepth));
    rotateX4(viewTilt,-0.10f);multiply4(view,camera,viewTilt);
    perspective4(proj,static_cast<float>(screenW)/static_cast<float>(std::max(1,screenH)));
    multiply4(modelView,view,model);multiply4(mvp,proj,modelView);
    glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LEQUAL);
    if(pass!=2)glClear(GL_DEPTH_BUFFER_BIT); // pass 2 memakai depth dari pass 1
    if(reflection){glFrontFace(GL_CW);}
    if(pass==1){glColorMask(GL_FALSE,GL_FALSE,GL_FALSE,GL_FALSE);}
    if(pass==2){glEnable(GL_BLEND);glBlendFuncSeparate(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ZERO,GL_ONE);glDepthMask(GL_FALSE);}
    glUseProgram(lobbyModelProgram);glUniform1f(lobbyAlpha,reflection?0.45f:1.f);glUniform1f(lobbyReflection,pass==3?-1.f:(reflection?1.f:0.f));glUniformMatrix4fv(lobbyMvp,1,GL_FALSE,mvp);
    glUniformMatrix4fv(lobbyModelUniform,1,GL_FALSE,model);
    glActiveTexture(GL_TEXTURE0);
    glUniform1i(lobbySampler,0);
    glBindBuffer(GL_ARRAY_BUFFER,lobbyVertexBuffer);
    glEnableVertexAttribArray(static_cast<GLuint>(lobbyPosition));
    glEnableVertexAttribArray(static_cast<GLuint>(lobbyNormal));glEnableVertexAttribArray(static_cast<GLuint>(lobbyUv));
    glVertexAttribPointer(static_cast<GLuint>(lobbyPosition),3,GL_FLOAT,GL_FALSE,8*sizeof(float),nullptr);
    glVertexAttribPointer(static_cast<GLuint>(lobbyNormal),3,GL_FLOAT,GL_FALSE,8*sizeof(float),reinterpret_cast<const void*>(3*sizeof(float)));
    glVertexAttribPointer(static_cast<GLuint>(lobbyUv),2,GL_FLOAT,GL_FALSE,8*sizeof(float),reinterpret_cast<const void*>(6*sizeof(float)));
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,lobbyIndexBuffer);
    // Coalesce adjacent PMG sections that share a texture. Their index ranges
    // are contiguous because the parser appends pieces in source order, so this
    // preserves material boundaries while reducing GL state changes and draw calls.
    if(pass==0){ // bayangan kolong: bidang di lantai, digambar sebelum truk
        const float w=lobbyHalfWidth*1.15f,d=lobbyHalfDepth*1.02f,y=lobbyFloor+0.01f;
        const float quad[]={-w,y,-d,0,1,0,0,0,  w,y,-d,0,1,0,1,0,  -w,y,d,0,1,0,0,1,  w,y,d,0,1,0,1,1};
        float sm[16],smv[16];multiply4(sm,view,r);multiply4(smv,proj,sm);
        glUniformMatrix4fv(lobbyMvp,1,GL_FALSE,smv);glUniformMatrix4fv(lobbyModelUniform,1,GL_FALSE,r);
        glBindBuffer(GL_ARRAY_BUFFER,0);
        glVertexAttribPointer(static_cast<GLuint>(lobbyPosition),3,GL_FLOAT,GL_FALSE,8*sizeof(float),quad);
        glVertexAttribPointer(static_cast<GLuint>(lobbyNormal),3,GL_FLOAT,GL_FALSE,8*sizeof(float),quad+3);
        glVertexAttribPointer(static_cast<GLuint>(lobbyUv),2,GL_FLOAT,GL_FALSE,8*sizeof(float),quad+6);
        glUniform1f(lobbyMode,3.f);glUniform1f(lobbyHasTexture,0.f);
        glDisable(GL_DEPTH_TEST);glEnable(GL_BLEND);glBlendFuncSeparate(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ZERO,GL_ONE);
        glDrawArrays(GL_TRIANGLE_STRIP,0,4);
        glDisable(GL_BLEND);glEnable(GL_DEPTH_TEST);
        glUniformMatrix4fv(lobbyMvp,1,GL_FALSE,mvp);glUniformMatrix4fv(lobbyModelUniform,1,GL_FALSE,model);
        glBindBuffer(GL_ARRAY_BUFFER,lobbyVertexBuffer);
        glVertexAttribPointer(static_cast<GLuint>(lobbyPosition),3,GL_FLOAT,GL_FALSE,8*sizeof(float),nullptr);
        glVertexAttribPointer(static_cast<GLuint>(lobbyNormal),3,GL_FLOAT,GL_FALSE,8*sizeof(float),reinterpret_cast<const void*>(3*sizeof(float)));
        glVertexAttribPointer(static_cast<GLuint>(lobbyUv),2,GL_FLOAT,GL_FALSE,8*sizeof(float),reinterpret_cast<const void*>(6*sizeof(float)));
    }
    GLuint boundTexture = static_cast<GLuint>(~0u);
    size_t sectionIndex = 0;
    while (sectionIndex < lobbySubmeshes.size()) {
        const auto& first = lobbySubmeshes[sectionIndex];
        const uint32_t availableIndices = lobbyIndexCount > 0
            ? static_cast<uint32_t>(lobbyIndexCount) : 0u;
        if (first.indexCount == 0 || first.firstIndex > availableIndices ||
            first.indexCount > availableIndices - first.firstIndex) {
            ++sectionIndex;
            continue;
        }
        const GLuint pieceTexture = !lobbyMaterialTextures.empty()
            ? (first.materialIndex < lobbyMaterialTextures.size()
                ? lobbyMaterialTextures[first.materialIndex] : 0u)
            : lobbyMaterialTexture;
        uint32_t firstIndex = first.firstIndex;
        uint32_t indexCount = first.indexCount;
        ++sectionIndex;
        while (sectionIndex < lobbySubmeshes.size()) {
            const auto& next = lobbySubmeshes[sectionIndex];
            const GLuint nextTexture = !lobbyMaterialTextures.empty()
                ? (next.materialIndex < lobbyMaterialTextures.size()
                    ? lobbyMaterialTextures[next.materialIndex] : 0u)
                : lobbyMaterialTexture;
            if (next.indexCount == 0 || nextTexture != pieceTexture ||
                next.firstIndex != firstIndex + indexCount ||
                next.firstIndex > availableIndices ||
                next.indexCount > availableIndices - next.firstIndex)
                break;
            indexCount += next.indexCount;
            ++sectionIndex;
        }
        const int mode=styleOf(pieceTexture).mode;
        if ((pass==0 && mode!=0) || (pass!=0 && mode==2)) continue; // digambar belakangan
        if (boundTexture != pieceTexture) {
            applyStyle(pieceTexture);
            glBindTexture(GL_TEXTURE_2D, pieceTexture);
            glUniform1f(lobbyHasTexture, pieceTexture ? 1.f : 0.f);
            boundTexture = pieceTexture;
        }
        glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(indexCount), GL_UNSIGNED_SHORT,
            reinterpret_cast<const void*>(static_cast<uintptr_t>(firstIndex) * sizeof(uint16_t)));
    }
    // Detached wheel/component meshes own independent GPU buffers and index
    // spaces. They share the truck's showroom root transform but never consume
    // the body's 16-bit vertex budget.
    for (const auto& part : lobbyDetachedParts) {
        if (!part.vertexBuffer || !part.indexBuffer || part.indexCount <= 0) continue;
        float partModel[16], partModelView[16], partMvp[16];
        multiply4(partModel, model, part.transform.data());
        multiply4(partModelView, view, partModel);
        multiply4(partMvp, proj, partModelView);
        glUniformMatrix4fv(lobbyMvp,1,GL_FALSE,partMvp);
        glUniformMatrix4fv(lobbyModelUniform,1,GL_FALSE,partModel);
        glBindBuffer(GL_ARRAY_BUFFER, part.vertexBuffer);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, part.indexBuffer);
        glVertexAttribPointer(static_cast<GLuint>(lobbyPosition),3,GL_FLOAT,GL_FALSE,8*sizeof(float),nullptr);
        glVertexAttribPointer(static_cast<GLuint>(lobbyNormal),3,GL_FLOAT,GL_FALSE,8*sizeof(float),reinterpret_cast<const void*>(3*sizeof(float)));
        glVertexAttribPointer(static_cast<GLuint>(lobbyUv),2,GL_FLOAT,GL_FALSE,8*sizeof(float),reinterpret_cast<const void*>(6*sizeof(float)));
        GLuint partBoundTexture = static_cast<GLuint>(~0u);
        for (const auto& section : part.sections) {
            if (section.indexCount == 0 || section.firstIndex > static_cast<uint32_t>(part.indexCount) ||
                section.indexCount > static_cast<uint32_t>(part.indexCount) - section.firstIndex) continue;
            const GLuint texture = !lobbyMaterialTextures.empty()
                ? (section.materialIndex < lobbyMaterialTextures.size() ? lobbyMaterialTextures[section.materialIndex] : 0u)
                : lobbyMaterialTexture;
            if (texture != partBoundTexture) {
                applyStyle(texture);
                glBindTexture(GL_TEXTURE_2D, texture);
                glUniform1f(lobbyHasTexture, texture ? 1.f : 0.f);
                partBoundTexture = texture;
            }
            glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(section.indexCount), GL_UNSIGNED_SHORT,
                reinterpret_cast<const void*>(static_cast<uintptr_t>(section.firstIndex) * sizeof(uint16_t)));
        }
    }
    // bayangan dulu, lalu kaca: keduanya tembus pandang, tanpa menulis depth
    if(pass==0){
        glUniformMatrix4fv(lobbyMvp,1,GL_FALSE,mvp);glUniformMatrix4fv(lobbyModelUniform,1,GL_FALSE,model);
        glBindBuffer(GL_ARRAY_BUFFER,lobbyVertexBuffer);glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,lobbyIndexBuffer);
        glVertexAttribPointer(static_cast<GLuint>(lobbyPosition),3,GL_FLOAT,GL_FALSE,8*sizeof(float),nullptr);
        glVertexAttribPointer(static_cast<GLuint>(lobbyNormal),3,GL_FLOAT,GL_FALSE,8*sizeof(float),reinterpret_cast<const void*>(3*sizeof(float)));
        glVertexAttribPointer(static_cast<GLuint>(lobbyUv),2,GL_FLOAT,GL_FALSE,8*sizeof(float),reinterpret_cast<const void*>(6*sizeof(float)));
        glEnable(GL_BLEND);glBlendFuncSeparate(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ZERO,GL_ONE);glDepthMask(GL_FALSE);
        for(int wanted : {1}) for(const auto& s : lobbySubmeshes){
            const GLuint texture=s.materialIndex<lobbyMaterialTextures.size()?lobbyMaterialTextures[s.materialIndex]:0u;
            if(styleOf(texture).mode!=wanted || s.firstIndex>static_cast<uint32_t>(lobbyIndexCount) ||
               s.indexCount>static_cast<uint32_t>(lobbyIndexCount)-s.firstIndex) continue;
            glBindTexture(GL_TEXTURE_2D,texture);glUniform1f(lobbyHasTexture,1.f);applyStyle(texture);
            glDrawElements(GL_TRIANGLES,static_cast<GLsizei>(s.indexCount),GL_UNSIGNED_SHORT,
                reinterpret_cast<const void*>(static_cast<uintptr_t>(s.firstIndex)*sizeof(uint16_t)));
        }
    }
    glDisableVertexAttribArray(static_cast<GLuint>(lobbyPosition));glDisableVertexAttribArray(static_cast<GLuint>(lobbyNormal));glDisableVertexAttribArray(static_cast<GLuint>(lobbyUv));
    glBindBuffer(GL_ARRAY_BUFFER,0);glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,0);glUniform1f(lobbyAlpha,1.f);glUniform1f(lobbyReflection,0.f);glUseProgram(0);glDisable(GL_DEPTH_TEST);
    glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);glDepthMask(GL_TRUE);glFrontFace(GL_CCW);glDisable(GL_BLEND);
}
void initRectProgram(){
    const char* vs="attribute vec2 aPos; void main(){ gl_Position=vec4(aPos,0.0,1.0); }";
    const char* fs="precision mediump float; uniform vec4 uColor; void main(){ gl_FragColor=uColor; }";
    GLuint v=glCreateShader(GL_VERTEX_SHADER), f=glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(v,1,&vs,nullptr); glCompileShader(v); glShaderSource(f,1,&fs,nullptr); glCompileShader(f);
    rectProgram=glCreateProgram(); glAttachShader(rectProgram,v); glAttachShader(rectProgram,f); glLinkProgram(rectProgram);
    glDeleteShader(v); glDeleteShader(f);
    GLint ok=GL_FALSE; glGetProgramiv(rectProgram,GL_LINK_STATUS,&ok);
    if(ok!=GL_TRUE){glDeleteProgram(rectProgram);rectProgram=0;return;}
    rectPosition=glGetAttribLocation(rectProgram,"aPos"); rectColor=glGetUniformLocation(rectProgram,"uColor");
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
int gp[6]={0,1,0,0,0,0}; // bahasa, transmisi, indikator, spion, lelah, tutorial
std::string prefsPath;
const char* tr(const char* s){
  static const std::map<std::string,const char*> id={
  {"New Game","Game Baru"},
  {"Load Game","Muat Game"},
  {"Options","Opsi"},
  {"Credits","Kredit"},
  {"Quit Game","Keluar"},
  {"Confirmation","Konfirmasi"},
  {"Are you sure you want to exit the game?","Yakin mau keluar dari game?"},
  {"Yes","Ya"},
  {"No","Tidak"},
  {"Continue","Lanjut"},
  {"Start a new profile?","Mulai profil baru?"},
  {"Driving core is still under development.","Sistem menyetir masih dikembangkan."},
  {"Close","Tutup"},
  {"Apply","Terapkan"},
  {"Defaults","Bawaan"},
  {"Display","Tampilan"},
  {"Gameplay","Permainan"},
  {"Controller","Kontroler"},
  {"Audio","Suara"},
  {"Render scale","Skala render"},
  {"Antialiasing mode","Mode antialiasing"},
  {"Brightness","Kecerahan"},
  {"Reflection detail","Detail pantulan"},
  {"Texture quality","Kualitas tekstur"},
  {"Anisotropic filtering","Filter anisotropik"},
  {"Language","Bahasa"},
  {"Transmission","Transmisi"},
  {"Gauges","Indikator"},
  {"Interior mirrors","Spion dalam"},
  {"Fatigue simulation","Simulasi lelah"},
  {"Tutorial","Tutorial"},
  {"Automatic","Otomatis"},
  {"Manual","Manual"},
  {"Enable","Aktif"},
  {"Disable","Nonaktif"},
  {"Load","Muat"},
  {"Delete","Hapus"},
  {"No save games found","Belum ada save game"},
  {"Master volume","Volume utama"},
  {"Music volume","Volume musik"},
  {"Effects volume","Volume efek"},
  {"Music","Musik"},
  {"Off","Mati"},
  {"Low","Rendah"},
  {"Medium","Sedang"},
  {"High","Tinggi"}};
  if(gp[0]!=1)return s;
  const auto it=id.find(s); return it==id.end()?s:it->second;
}
void savePrefs(){
  if(prefsPath.empty())return;
  if(FILE* f=std::fopen(prefsPath.c_str(),"w")){for(int v:gp)std::fprintf(f,"%d ",v);std::fprintf(f,"%f",brightness);std::fclose(f);}
}
void loadUiPrefsImpl(const std::string& path){
  prefsPath=path;
  if(FILE* f=std::fopen(path.c_str(),"r")){
    int v[6]; float b;
    if(std::fscanf(f,"%d %d %d %d %d %d %f",v,v+1,v+2,v+3,v+4,v+5,&b)==7){
      for(int i=0;i<6;i++)gp[i]=v[i]==1?1:0;
      brightness=std::max(0.f,std::min(1.f,b));
    }
    std::fclose(f);
  }
}
void label(const char* s,float x,float y,float scale,float r=.96f,float g=.96f,float b=.96f){
    s=tr(s);
    y-=2.4f*scale; // baseline Poppins lebih rendah, naikkan ke tengah kotak
    if(textRendererReady()){ drawText(s,x,y,scale*1.22f,r,g,b); return; }
    for(;*s;s++,x+=6*scale) glyph(*s,x,y,scale,r,g,b);
}

// teks rata tengah pada titik cx
void labelC(const char* s,float cx,float y,float scale,float r=.96f,float g=.96f,float b=.96f){
    s=tr(s);
    const float w=textRendererReady()?textWidth(s,scale*1.22f):6*scale*std::string(s).size();
    label(s,cx-w/2,y,scale,r,g,b);
}
// latar lobby + menu bawah; active = indeks menu terpilih (-1 = tidak ada)
void drawLobby(int active){
    if(lobbyPage==0 && lobbyModelReady){
        glClearColor(.985f,.985f,.985f,1.f);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        // Clean white showroom wall fading into a soft grey floor.
        for(int band=0;band<22;++band){
            const float f=static_cast<float>(band)/21.f;
            const float c=.995f-.19f*f;
            rect(0,394.f+band*6.2f,1024,6.4f,c,c,c,1.f);
        }
        drawLobbyModel(1);
        drawLobbyModel(2);
        drawLobbyModel(0);
        rect(0,0,1024,530,.96f,.96f,.96f,.10f);
        for(int i=0;i<14;i++){const float c=.86f+.007f*i; rect(0,530+i*5.f,1024,5,c,c,c);}
    } else {
        for(int i=0;i<24;i++){const float c=.99f-.0035f*i; rect(0,i*19.8f,1024,20,c,c,c);}
        for(int i=0;i<25;i++){const float c=.82f+.007f*i; rect(0,475+i*5.f,1024,5,c,c,c);}
        rect(0,540,1024,60,.91f,.91f,.91f);
    }
    labelC("EURO TRUCK",512,42,2.8f,1.f,.60f,0.f);
    rect(440,88,144,28,.72f,.08f,.10f);
    labelC("SIMULATOR",512,95,1.4f);
    if(lobbyPage==0 && !lobbyModelReady) labelC(showroomStatus.c_str(),512,285,1.05f,.42f,.42f,.42f);
    const char* menu[]={"New Game","Load Game","Options","Credits","Quit Game"};
    const float cx[]={92,283,480,688,908};
    for(int i=0;i<5;i++){
        const bool on=i==active;
        const float size=on?2.15f:1.75f, y=on?499.f:502.f;
        // pantulan dulu (dibalik terhadap garis tepat di bawah huruf), lalu teks tebal
        setTextMirror(520.f);
        labelC(menu[i],cx[i],y,size,.93f,.80f,.62f);
        setTextMirror(-1.f);
        for(float bold : {0.f,0.5f,1.0f}) labelC(menu[i],cx[i]+bold-0.5f,y,size,.97f,.58f,.05f);
    }
}
void drawDialog(const char* title){
    rect(251,99,522,283,.86f,.86f,.85f);
    rect(253,101,518,279,1.f,1.f,1.f);
    labelC(title,512,102,1.8f,.96f,.58f,.08f);
    rect(272,126,481,218,.36f,.36f,.36f);
    rect(272,126,481,16,.62f,.62f,.62f);
    rect(272,328,481,16,.62f,.62f,.62f);
}
void drawPerformanceHud() {
    const std::string value = frameStats.ready()
        ? "FPS " + std::to_string(frameStats.fps()) + "  " +
          std::to_string(static_cast<int>(frameStats.averageFrameMs() * 10.0f) / 10.0f) + " MS"
        : "FPS --  MEASURING";
    rect(824, 2, 190, 22, .08f, .10f, .12f, .88f);
    label(value.c_str(), 835, 9, .95f, .78f, .91f, .82f);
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
void loadUiPrefs(const std::string& path){ loadUiPrefsImpl(path); }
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
 // splash hanya sekali; setelah minimize langsung kembali ke menu
 static bool splashStarted=false;
 if(!splashStarted){launchTime=std::chrono::steady_clock::now();splashStarted=true;}
 initRectProgram();
 initLobbyModelProgram();
 glClearColor(.12f,.15f,.17f,1); initTextRenderer(assetManager);
 hachirokuSplashTexture=loadImageAssetTexture(assetManager,"hachiroku_splash.png.b64");
 if(!hachirokuSplashTexture) __android_log_print(ANDROID_LOG_ERROR,"ETS1Splash","Hachiroku splash texture unavailable; using fallback");
 return glGetError()==GL_NO_ERROR;
}
void setShowroomStatus(const std::string& status){ showroomStatus=status; }
bool setLobbyModel(const StaticMesh& mesh){
    for (auto& part : lobbyDetachedParts) { if(part.vertexBuffer) glDeleteBuffers(1,&part.vertexBuffer); if(part.indexBuffer) glDeleteBuffers(1,&part.indexBuffer); }
    lobbyDetachedParts.clear();
    if(lobbyVertexBuffer)glDeleteBuffers(1,&lobbyVertexBuffer);
    if(lobbyIndexBuffer)glDeleteBuffers(1,&lobbyIndexBuffer);
    lobbyVertexBuffer=lobbyIndexBuffer=0;lobbyIndexCount=0;lobbySubmeshes.clear();lobbyModelReady=false;
    if(mesh.positions.size()<9||mesh.indices.size()<3||mesh.positions.size()%3!=0)return false;

    const size_t count=mesh.positions.size()/3;
    if (count > 65535u ||
        mesh.indices.size() > static_cast<size_t>(std::numeric_limits<GLsizei>::max()) ||
        mesh.indices.size() % 3u != 0u) {
        __android_log_print(ANDROID_LOG_ERROR,"ETS1Showroom",
            "Rejecting mesh: invalid vertex/index count (vertices=%zu indices=%zu)",
            count, mesh.indices.size());
        return false;
    }
    for (uint16_t index : mesh.indices) {
        if (index >= count) {
            __android_log_print(ANDROID_LOG_ERROR,"ETS1Showroom",
                "Rejecting mesh: index %u exceeds vertex count %zu",
                static_cast<unsigned int>(index), count);
            return false;
        }
    }
    std::vector<float> normals=mesh.normals;
    if(normals.size()!=mesh.positions.size()) normals.assign(mesh.positions.size(),0.f);
    std::vector<float> generated(normals.size(),0.f);
    for(size_t i=0;i+2<mesh.indices.size();i+=3){
        const size_t ia=mesh.indices[i], ib=mesh.indices[i+1], ic=mesh.indices[i+2];
        if(ia>=count||ib>=count||ic>=count) continue;
        const float ax=mesh.positions[ib*3]-mesh.positions[ia*3];
        const float ay=mesh.positions[ib*3+1]-mesh.positions[ia*3+1];
        const float az=mesh.positions[ib*3+2]-mesh.positions[ia*3+2];
        const float bx=mesh.positions[ic*3]-mesh.positions[ia*3];
        const float by=mesh.positions[ic*3+1]-mesh.positions[ia*3+1];
        const float bz=mesh.positions[ic*3+2]-mesh.positions[ia*3+2];
        const float nx=ay*bz-az*by, ny=az*bx-ax*bz, nz=ax*by-ay*bx;
        for(size_t v:{ia,ib,ic}){generated[v*3]+=nx;generated[v*3+1]+=ny;generated[v*3+2]+=nz;}
    }

    std::vector<float> interleaved;
    interleaved.reserve(count*8);
    float minV[3]={std::numeric_limits<float>::max(),std::numeric_limits<float>::max(),std::numeric_limits<float>::max()};
    float maxV[3]={-std::numeric_limits<float>::max(),-std::numeric_limits<float>::max(),-std::numeric_limits<float>::max()};
    for(size_t i=0;i<count;i++)for(size_t k=0;k<3;k++){
        const float v=mesh.positions[i*3+k];
        if(!std::isfinite(v)){__android_log_print(ANDROID_LOG_ERROR,"ETS1Showroom","Rejecting mesh: non-finite position at vertex %zu",i);return false;}
        minV[k]=std::min(minV[k],v);maxV[k]=std::max(maxV[k],v);
    }
    for(size_t i=0;i<count;i++){
        for(size_t k=0;k<3;k++)interleaved.push_back(mesh.positions[i*3+k]);
        float nx=normals[i*3],ny=normals[i*3+1],nz=normals[i*3+2];
        const float n2=nx*nx+ny*ny+nz*nz;
        if(!std::isfinite(n2)||n2<1.0e-10f){nx=generated[i*3];ny=generated[i*3+1];nz=generated[i*3+2];}
        const float length=std::sqrt(std::max(1.0e-20f,nx*nx+ny*ny+nz*nz));
        interleaved.push_back(nx/length);interleaved.push_back(ny/length);interleaved.push_back(nz/length);
        const float u=i*2<mesh.texcoords.size()?mesh.texcoords[i*2]:0.f;
        const float v=i*2+1<mesh.texcoords.size()?mesh.texcoords[i*2+1]:0.f;
        interleaved.push_back(std::isfinite(u)?u:0.f);interleaved.push_back(std::isfinite(v)?v:0.f);
    }
    for(int k=0;k<3;k++)lobbyCenter[k]=(minV[k]+maxV[k])*.5f;
    const float maxDim=std::max({maxV[0]-minV[0],maxV[1]-minV[1],maxV[2]-minV[2],.01f});
    lobbyModelScale=4.5f/maxDim;
    lobbyFloor=(minV[1]-lobbyCenter[1])*lobbyModelScale;
    // Clear unrelated earlier GL errors so upload diagnostics identify this mesh.
    while (glGetError() != GL_NO_ERROR) {}
    glGenBuffers(1,&lobbyVertexBuffer);
    glBindBuffer(GL_ARRAY_BUFFER,lobbyVertexBuffer);
    glBufferData(GL_ARRAY_BUFFER,interleaved.size()*sizeof(float),interleaved.data(),GL_STATIC_DRAW);
    glGenBuffers(1,&lobbyIndexBuffer);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,lobbyIndexBuffer);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,mesh.indices.size()*sizeof(uint16_t),mesh.indices.data(),GL_STATIC_DRAW);
    const GLenum uploadError = glGetError();
    glBindBuffer(GL_ARRAY_BUFFER,0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,0);
    if (lobbyVertexBuffer == 0 || lobbyIndexBuffer == 0 || uploadError != GL_NO_ERROR) {
        __android_log_print(ANDROID_LOG_ERROR,"ETS1Showroom",
            "GPU buffer upload failed: vertex=%u index=%u glError=0x%04X",
            lobbyVertexBuffer,lobbyIndexBuffer,static_cast<unsigned int>(uploadError));
        if (lobbyVertexBuffer) glDeleteBuffers(1,&lobbyVertexBuffer);
        if (lobbyIndexBuffer) glDeleteBuffers(1,&lobbyIndexBuffer);
        lobbyVertexBuffer=lobbyIndexBuffer=0;
        return false;
    }
    lobbyIndexCount=static_cast<GLsizei>(mesh.indices.size());
    lobbySubmeshes.clear();
    for (const auto& section : mesh.sections) {
        if (section.firstIndex <= mesh.indices.size() &&
            section.indexCount <= mesh.indices.size() - section.firstIndex &&
            section.indexCount != 0u) {
            lobbySubmeshes.push_back(section);
        }
    }
    // A broken material section must not hide otherwise valid truck geometry.
    if(lobbySubmeshes.empty())
        lobbySubmeshes.push_back({0u,static_cast<uint32_t>(mesh.indices.size()),0u});
    lobbyModelReady=true;
    __android_log_print(ANDROID_LOG_INFO,"ETS1Showroom","Prepared mesh: vertices=%zu triangles=%zu sections=%zu scale=%.4f",
        count,mesh.indices.size()/3,lobbySubmeshes.size(),lobbyModelScale);
    return true;
}
bool setLobbyModelParts(const StaticMesh& body, const std::vector<StaticMesh>& detachedParts) {
    if (!setLobbyModel(body)) return false;
    float boundsMin[3]={std::numeric_limits<float>::max(),std::numeric_limits<float>::max(),std::numeric_limits<float>::max()};
    float boundsMax[3]={-std::numeric_limits<float>::max(),-std::numeric_limits<float>::max(),-std::numeric_limits<float>::max()};
    const auto addBounds=[&](const StaticMesh& m){
        const auto& t=m.transform;
        for(uint16_t index : m.indices){
            const float* p=&m.positions[static_cast<size_t>(index)*3u];
            for(int k=0;k<3;++k){
                const float v=t[k]*p[0]+t[4+k]*p[1]+t[8+k]*p[2]+t[12+k];
                if(!std::isfinite(v)) continue;
                boundsMin[k]=std::min(boundsMin[k],v);boundsMax[k]=std::max(boundsMax[k],v);
            }
        }
    };
    addBounds(body);
    for (size_t partIndex = 0; partIndex < detachedParts.size(); ++partIndex) {
        const auto& mesh = detachedParts[partIndex];
        const size_t count = mesh.positions.size() / 3u;
        bool transformValid = true;
        for (float value : mesh.transform)
            if (!std::isfinite(value) || std::fabs(value) > 1000000.f) transformValid = false;
        // Column-major affine matrix: reject perspective/projective transforms
        // in component nodes rather than corrupting the showroom projection.
        if (std::fabs(mesh.transform[3]) > 1.0e-4f ||
            std::fabs(mesh.transform[7]) > 1.0e-4f ||
            std::fabs(mesh.transform[11]) > 1.0e-4f ||
            std::fabs(mesh.transform[15] - 1.f) > 1.0e-4f) transformValid = false;
        if (!transformValid) {
            __android_log_print(ANDROID_LOG_WARN,"ETS1Showroom",
                "Detached component %zu rejected: invalid affine transform",partIndex);
            continue;
        }
        if (count < 3u || count > 65535u || mesh.positions.size() % 3u != 0u ||
            mesh.indices.size() < 3u || mesh.indices.size() % 3u != 0u ||
            mesh.indices.size() > static_cast<size_t>(std::numeric_limits<GLsizei>::max())) {
            __android_log_print(ANDROID_LOG_WARN,"ETS1Showroom",
                "Detached component %zu rejected: invalid mesh dimensions",partIndex);
            continue;
        }
        bool valid = true;
        for (uint16_t index : mesh.indices) if (index >= count) { valid = false; break; }
        if (!valid) {
            __android_log_print(ANDROID_LOG_WARN,"ETS1Showroom",
                "Detached component %zu rejected: index outside local vertex buffer",partIndex);
            continue;
        }
        std::vector<float> interleaved;
        interleaved.reserve(count * 8u);
        for (size_t vertex = 0; vertex < count; ++vertex) {
            for (size_t axis = 0; axis < 3; ++axis) {
                const float value = mesh.positions[vertex * 3u + axis];
                if (!std::isfinite(value)) { valid = false; break; }
                interleaved.push_back(value);
            }
            if (!valid) break;
            float nx=0.f, ny=1.f, nz=0.f;
            if (mesh.normals.size() == mesh.positions.size()) {
                nx=mesh.normals[vertex*3u]; ny=mesh.normals[vertex*3u+1u]; nz=mesh.normals[vertex*3u+2u];
                const float n2=nx*nx+ny*ny+nz*nz;
                if (!std::isfinite(n2) || n2 < 1.0e-10f) { nx=0.f; ny=1.f; nz=0.f; }
                else { const float inv=1.f/std::sqrt(n2); nx*=inv; ny*=inv; nz*=inv; }
            }
            interleaved.push_back(nx); interleaved.push_back(ny); interleaved.push_back(nz);
            const float u=vertex*2u<mesh.texcoords.size()?mesh.texcoords[vertex*2u]:0.f;
            const float v=vertex*2u+1u<mesh.texcoords.size()?mesh.texcoords[vertex*2u+1u]:0.f;
            interleaved.push_back(std::isfinite(u)?u:0.f); interleaved.push_back(std::isfinite(v)?v:0.f);
        }
        if (!valid) continue;
        LobbyDetachedPart part;
        part.transform = mesh.transform;
        // Do not let an unrelated earlier GL error reject a valid component.
        while (glGetError() != GL_NO_ERROR) {}
        glGenBuffers(1,&part.vertexBuffer);
        glBindBuffer(GL_ARRAY_BUFFER,part.vertexBuffer);
        glBufferData(GL_ARRAY_BUFFER,interleaved.size()*sizeof(float),interleaved.data(),GL_STATIC_DRAW);
        glGenBuffers(1,&part.indexBuffer);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,part.indexBuffer);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER,mesh.indices.size()*sizeof(uint16_t),mesh.indices.data(),GL_STATIC_DRAW);
        if (!part.vertexBuffer || !part.indexBuffer || glGetError()!=GL_NO_ERROR) {
            if(part.vertexBuffer) glDeleteBuffers(1,&part.vertexBuffer);
            if(part.indexBuffer) glDeleteBuffers(1,&part.indexBuffer);
            continue;
        }
        part.indexCount=static_cast<GLsizei>(mesh.indices.size());
        for (const auto& section : mesh.sections)
            if(section.indexCount && section.firstIndex<=mesh.indices.size() &&
               section.indexCount<=mesh.indices.size()-section.firstIndex) part.sections.push_back(section);
        if(part.sections.empty()) part.sections.push_back({0u,static_cast<uint32_t>(mesh.indices.size()),0u});
        lobbyDetachedParts.push_back(std::move(part));
        addBounds(mesh);
        __android_log_print(ANDROID_LOG_INFO,"ETS1Showroom",
            "Detached component %zu uploaded: vertices=%zu triangles=%zu sections=%zu",
            partIndex,count,mesh.indices.size()/3u,lobbyDetachedParts.back().sections.size());
    }
    glBindBuffer(GL_ARRAY_BUFFER,0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,0);
    // roda lebih rendah dari badan: lantai pantulan harus menyentuh ban
    for(const auto& part:detachedParts){
        const auto& m=part.transform;
        for(size_t n=0;n+2<part.positions.size();n+=3){
            const float y=m[1]*part.positions[n]+m[5]*part.positions[n+1]+m[9]*part.positions[n+2]+m[13];
            if(std::isfinite(y))lobbyFloor=std::min(lobbyFloor,(y-lobbyCenter[1])*lobbyModelScale);
        }
    }
    if(boundsMax[0]>=boundsMin[0]){
        for(int k=0;k<3;++k)lobbyCenter[k]=(boundsMin[k]+boundsMax[k])*.5f;
        // Skala berdasarkan tinggi supaya semua merk tampil seukuran seperti di PC.
        lobbyModelScale=2.4f/std::max(.01f,boundsMax[1]-boundsMin[1]);
        lobbyFloor=-1.2f;
        lobbyHalfDepth=(boundsMax[2]-boundsMin[2])*.5f*lobbyModelScale;
        lobbyHalfWidth=(boundsMax[0]-boundsMin[0])*.5f*lobbyModelScale;
    }
    return true;
}
void setDiagnosticTexture(unsigned int texture){previewTexture=(GLuint)texture;}
void setLobbyMaterialTexture(unsigned int texture){lobbyMaterialTexture=(GLuint)texture;}
void setTextureStyle(unsigned int t,float r,float g,float b,float a,int mode){textureStyles[t]={r,g,b,a,mode};}
void setLobbyMaterialTextures(const std::vector<unsigned int>& texturesByPiece){
    if(texturesByPiece.empty()) textureStyles.clear();
    lobbyMaterialTextures.clear();
    lobbyMaterialTextures.reserve(texturesByPiece.size());
    for (unsigned int texture : texturesByPiece) lobbyMaterialTextures.push_back(static_cast<GLuint>(texture));
    if (!lobbyMaterialTextures.empty() && lobbyMaterialTextures[0] != 0)
        lobbyMaterialTexture = lobbyMaterialTextures[0];
}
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
GLuint logoTexture=0; int logoW=0, logoH=0;
void setLogoFile(const char* path){
    if(logoTexture){glDeleteTextures(1,&logoTexture);logoTexture=0;}
    logoTexture=loadImageFileTexture(path,&logoW,&logoH);
}
// gambar logo pas di dalam kotak, rasio tetap
bool drawLogo(float cx,float top,float maxW,float maxH){
    if(!logoTexture||!previewProgram)return false;
    const float k=std::min(maxW/logoW,maxH/logoH), w=logoW*k, h=logoH*k;
    const float x0=(cx-w/2)/512.f-1.f, x1=(cx+w/2)/512.f-1.f, y0=1.f-top/300.f, y1=1.f-(top+h)/300.f;
    const GLfloat v[]={x0,y1,0,1, x1,y1,1,1, x0,y0,0,0, x1,y0,1,0};
    glUseProgram(previewProgram); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D,logoTexture); glUniform1i(previewSampler,0);
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glEnableVertexAttribArray((GLuint)previewPosition); glEnableVertexAttribArray((GLuint)previewUv);
    glVertexAttribPointer((GLuint)previewPosition,2,GL_FLOAT,GL_FALSE,16,v);
    glVertexAttribPointer((GLuint)previewUv,2,GL_FLOAT,GL_FALSE,16,v+2);
    glDrawArrays(GL_TRIANGLE_STRIP,0,4);
    glDisableVertexAttribArray((GLuint)previewPosition); glDisableVertexAttribArray((GLuint)previewUv);
    glDisable(GL_BLEND); glBindTexture(GL_TEXTURE_2D,0);
    return true;
}
const char* const GP[6][2]={{"English","Bahasa Indonesia"},{"Manual","Automatic"},{"Analog","Digital"},{"Enable","Disable"},{"Enable","Disable"},{"Enable","Disable"}};
void drawScene(const GraphicsSettings& s) {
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
    if (!startupFinished || elapsed < 5.8f) {
        float progress = std::max(0.0f, std::min(1.0f, startupProgress));
        // bar tetap merayap saat satu tahap loading memakan waktu lama
        if (!startupFinished && progress < .97f)
            progress += (.97f - progress) * (1.f - std::exp(-std::max(0.f, elapsed - 2.8f) / 25.f));
        // seperti PC: bar selalu berjalan dari 0, mengisi penuh dalam ~2.8 detik
        progress = std::min(progress, std::max(0.f, std::min(1.f, (elapsed - 2.8f) / 2.8f)));
        const int dots = static_cast<int>(elapsed * 2.5f) % 3 + 1;
        glClearColor(1.f,1.f,1.f,1.f); glClear(GL_COLOR_BUFFER_BIT);
        if (!drawLogo(512,115,290,225)) {
            labelC("EURO TRUCK",512,200,3.4f,1.f,.62f,0.f);
            rect(437,262,150,36,.72f,.08f,.08f);
            labelC("SIMULATOR",512,270,1.8f);
        }
        rect(409,353,12,2,1.f,.64f,0.f); rect(409,353,2,26,1.f,.64f,0.f); rect(409,377,12,2,1.f,.64f,0.f);
        rect(602,353,12,2,1.f,.64f,0.f); rect(612,353,2,26,1.f,.64f,0.f); rect(602,377,12,2,1.f,.64f,0.f);
        rect(425,353,173,2,.78f,.78f,.78f); rect(425,377,173,2,.78f,.78f,.78f);
        const std::string loading = std::string(gp[0]==1?"Memuat ":"Loading ") + std::string(dots,'.');
        const float left = 512.f - (textRendererReady()?textWidth("Loading ...",1.8f*1.22f):120.f)/2;
        label(loading.c_str(),left,355,1.8f,.30f,.30f,.30f);
        rect(388,411,248,15,1.f,.86f,.62f);
        rect(388,411,248*progress,15,1.f,.64f,0.f);
        return;
    }
    glClearColor(1.f,1.f,1.f,1.f); glClear(GL_COLOR_BUFFER_BIT);
    if (lobbyPage == 0) {
        drawLobby(-1);
        rect(805,28,180,34,.86f,.86f,.86f);
        labelC("Asset Browser",895,39,1.1f,.35f,.35f,.35f);
        rect(28,28,180,34,.86f,.86f,.86f);
        labelC("Driver Profiles",118,39,1.1f,.35f,.35f,.35f);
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
      drawLobby(1);
      rect(291,82,442,398,.86f,.86f,.85f); rect(293,84,438,394,1.f,1.f,1.f);
      labelC("Load Game",512,82,1.8f,.96f,.58f,.08f);
      rect(312,103,400,345,.60f,.60f,.60f);
      const size_t pageCount=std::max<size_t>(1,(saveGameSlots.size()+3)/4);
      const size_t first=savePage*4;
      if (saveGameSlots.empty()) labelC("No save games found",512,260,1.6f);
      for (size_t row=0; row<4 && first+row<saveGameSlots.size(); ++row) {
        const size_t index=first+row;
        const float y=114+row*70.f; const bool on=index==selectedSaveSlot;
        if(on){rect(312,y,400,66,.45f,.45f,.45f); rect(320,y+4,110,58,.96f,.70f,.35f);}
        rect(322,y+6,106,54,.25f,.25f,.25f);
        label(saveGameSlots[index].c_str(),448,y+25,1.25f);
      }
      if(pageCount>1) {
        rect(420,399,72,27,.34f,.34f,.35f); labelC("PREV",456,406,0.85f);
        rect(532,399,72,27,.34f,.34f,.35f); labelC("NEXT",568,406,0.85f);
        labelC((std::to_string(savePage+1)+" / "+std::to_string(pageCount)).c_str(),512,406,0.9f,.35f,.35f,.35f);
      }
      label("Close",313,449,1.6f,.45f,.45f,.45f);
      rect(447,450,130,16,.45f,.45f,.45f); labelC("Load",512,448,1.6f);
      labelC("Delete",688,449,1.6f,.45f,.45f,.45f);
      drawPerformanceHud();
      return;
    }
    if (lobbyPage == 3) {
      drawLobby(3);
      label("CREDITS",450,130,2.0f,.95f,.60f,.08f);
      label("HACHIROKU OFFICIAL",380,220,1.8f,.25f,.35f,.48f);
      label("UNOFFICIAL ANDROID PORT PROJECT",340,265,1.1f,.4f,.4f,.4f);
      label("BACK",60,540,1.4f,.35f,.35f,.35f);
        drawPerformanceHud();
        return;
    }
    if (lobbyPage == 8) {
      rect(0,0,1024,600,.08f,.09f,.10f,.55f);
      rect(250,65,524,480,.94f,.94f,.93f);
      labelC("SELECT DRIVER PROFILE",512,82,1.8f,.78f,.42f,.08f);
      const size_t first=0;
      if(driverProfiles.empty()) labelC("NO DRIVER PROFILES",512,270,1.4f,.30f,.30f,.30f);
      for(size_t i=0;i<driverProfiles.size() && i<8;i++) {
        const float y=130.f+static_cast<float>(i)*43.f;
        const bool active=driverProfiles[i].id==activeProfileId;
        rect(290,y,444,36,active?.72f:.78f,active?.82f:.78f,active?.68f:.78f);
        label(driverProfiles[i].displayName.c_str(),312,y+11,1.35f,.15f,.15f,.15f);
        if(active) label("ACTIVE",650,y+11,0.9f,.20f,.42f,.18f);
      }
      rect(430,500,164,30,.28f,.28f,.29f); labelC("BACK",512,508,1.2f);
      drawPerformanceHud(); return;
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
      const bool quit=lobbyPage==4;
      drawLobby(quit?4:0);
      drawDialog(quit?"Confirmation":"New Game");
      labelC(quit?"Are you sure you want to exit the game?":"Start a new profile?",512,224,1.6f);
      if(!quit) labelC("Driving core is still under development.",512,260,1.2f,.98f,.80f,.45f);
      label(quit?"Yes":"Continue",272,346,1.6f,.45f,.45f,.45f);
      labelC("No",738,346,1.6f,.45f,.45f,.45f);
      drawPerformanceHud();
      return;
    }
    drawLobby(2);
    rect(147,55,733,377,.86f,.86f,.85f);
    rect(149,57,729,373,1.f,1.f,1.f);
    labelC("Options",512,54.f+8,1.8f,.96f,.58f,.08f);
    rect(168,82,691,314,.52f,.52f,.52f);
    auto text=[](const char* v,float x,float cy){label(v,x,cy-10.f,1.6f);};
    auto drop=[&](float x,float cy,float w,const char* v){
      rect(x,cy-9,w,18,.30f,.30f,.30f); text(v,x+9,cy);
      rect(x+w-18,cy-7,14,14,.62f,.62f,.62f); rect(x+w-15,cy-2,8,2,.15f,.15f,.15f); rect(x+w-13,cy+2,4,2,.15f,.15f,.15f);
    };
    auto slide=[](float cy,float v){rect(443,cy-9,361,18,.30f,.30f,.30f); rect(453,cy-1,341,3,.90f,.90f,.90f); rect(449+v*341,cy-4,9,9,.72f,.72f,.72f);};
    auto check=[](float cy,bool on){rect(443,cy-9,22,18,.30f,.30f,.30f); if(on)rect(450,cy-4,8,8,1.f,1.f,1.f);};
    if(selectedTab==0){
      text("Render scale",214,123); drop(443,123,190,(std::to_string(s.renderScalePercent)+"%").c_str());
      drop(655,123,149,presetName(s.preset));
      text("VSync",214,155); check(155,s.vsync);
      text("Antialiasing mode",214,186); drop(443,186,190,s.antiAliasing?(s.antiAliasing>1?"4X":"2X"):"Off");
      text("Brightness",214,217); slide(217,brightness);
      text("Reflection detail",214,248); drop(443,248,190,s.shadowQuality>=2?"High":s.shadowQuality?"Medium":"Low");
      text("Texture quality",214,280); drop(443,280,190,s.textureQuality>=2?"High":s.textureQuality?"Normal":"Low");
      text("Anisotropic filtering",214,311); slide(311,.5f);
    } else if(selectedTab==3){
      text("Sound effects volume",214,123); slide(123,s.effectsVolume/100.f);
      text("Music volume",214,155); slide(155,s.musicVolume/100.f);
      text("Reverse stereo",214,186); check(186,s.reverseStereo);
      text("Sound effects",214,217); check(217,s.soundEffectsEnabled);
      text("Music",214,248); check(248,s.musicEnabled);
    } else if(selectedTab==4){
      const char* names[]={"Language","Transmission","Gauges","Interior mirrors","Fatigue simulation","Tutorial"};
      for(int i=0;i<6;i++){text(names[i],214,123+i*31.f); drop(443,123+i*31.f,190,GP[i][gp[i]]);}
      rect(699,401,159,18,.50f,.50f,.50f); labelC("Defaults",778,400,1.6f);
    } else {
      text("Controls and gameplay settings",214,123);
      text("are not available yet.",214,155);
    }
    label("Close",169,401,1.6f,.45f,.45f,.45f);
    if(selectedTab==0){
      rect(530,401,158,18,.50f,.50f,.50f); labelC("Apply",609,400,1.6f);
      rect(699,401,159,18,.50f,.50f,.50f); labelC("Defaults",778,400,1.6f);
    } else if(selectedTab==3) {
      rect(699,401,159,18,.50f,.50f,.50f); labelC("Defaults",778,400,1.6f);
    }
    rect(226,430,575,20,.30f,.30f,.30f);
    const char* tabs[]={"Display","Keyboard","Controller","Audio","Gameplay"};
    for(int i=0;i<5;i++) labelC(tabs[i],283.5f+i*115,430,1.6f,.96f,selectedTab==i?.60f:.96f,selectedTab==i?.08f:.96f);
    if (dropdownOpen && selectedTab == 0 && dropdownRow >= 0) {
      static const char* v[5][6]={{"50%","75%","100%","125%","150%"},{"Off","2X","4X"},{"Low","Medium","High"},{"Low","Normal","High","Ultra"},{"Auto","Very low","Low","Medium","High","Ultra"}};
      const int count[]={5,3,3,4,6}; const float top[]={132,195,257,289,132};
      const float px=dropdownRow==4?655.f:443.f, pw=dropdownRow==4?149.f:190.f;
      rect(px,top[dropdownRow],pw,count[dropdownRow]*24.f,.30f,.30f,.30f);
      for(int i=0;i<count[dropdownRow];i++) text(v[dropdownRow][i],px+9,top[dropdownRow]+i*24.f+12);
    }
    if (dropdownOpen && selectedTab == 4 && dropdownRow >= 0) {
      const float top=132+dropdownRow*31.f;
      rect(443,top,190,48,.20f,.20f,.20f);
      for(int i=0;i<2;i++) text(GP[dropdownRow][i],452,top+12+i*24);
    }
    drawPerformanceHud();
}
void drawFrame(const GraphicsSettings& s){
    drawScene(s);
    const float d=brightness-.72f;
    if(d<-.01f)rect(0,0,1024,600,0,0,0,-d*.85f);
    else if(d>.01f)rect(0,0,1024,600,1,1,1,d*.9f);
}
void touchImpl(float x,float y,int action,GraphicsSettings& s){
    if (!startupFinished) return;
    const float ux=x/sx, uy=y/sy;
    // Audio sliders support tap-to-set and continuous drag; the full track is
    // interactive, so the user does not need to hit the small knob precisely.
    if (lobbyPage == 1 && selectedTab == 3 &&
        (action == 0 || action == 2 || action == 1)) {
        const bool onTrack = ux >= 443.f && ux <= 804.f;
        int* target = nullptr;
        if (uy >= 108.f && uy < 139.f) target = &s.effectsVolume;
        else if (uy >= 139.f && uy < 171.f) target = &s.musicVolume;
        if (onTrack && target) {
            *target = std::max(0, std::min(100,
                static_cast<int>(std::lround((ux - 453.f) / 341.f * 100.f))));
            return;
        }
        if (action == 2) return;
    }
    if (action == 0 || action == 2) return;
    if(action!=1)return;
    if(lobbyPage==0){
      if(ux>=800&&uy>=20&&uy<=75){lobbyPage=6;browserPage=0;return;}
      if(ux>=28&&ux<=208&&uy>=20&&uy<=75){lobbyPage=8;return;}
      // Keep the menu hit area only 1% taller than its current bounds; label size stays unchanged.
      // Keep the original lobby touch target with only a 1% increase.
      if(uy>=447.3f&&uy<=585.7f){
        if(ux<188){lobbyPage=5;}
        else if(ux<382){lobbyPage=2;}
        else if(ux<584){lobbyPage=1;selectedTab=0;}
        else if(ux<798){lobbyPage=3;}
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
      const bool bottom=uy>=444&&uy<=476;
      if(bottom&&ux>=300&&ux<=390){lobbyPage=0;return;}
      if(bottom&&ux>=447&&ux<=577&&!saveGameSlots.empty()){loadSaveRequested=true;return;}
      if(bottom&&ux>=645&&ux<=730&&!saveGameSlots.empty()){lobbyPage=7;return;}
      if(uy>=399&&uy<=432&&ux>=420&&ux<=492){if(savePage>0)--savePage;return;}
      if(uy>=399&&uy<=432&&ux>=532&&ux<=604){const size_t pages=(saveGameSlots.size()+3)/4;if(savePage+1<pages)++savePage;return;}
      if(ux>=312&&ux<=712&&uy>=114&&uy<394){
        const size_t row=static_cast<size_t>((uy-114)/70);
        const size_t index=savePage*4+row;
        if(row<4&&index<saveGameSlots.size())selectedSaveSlot=index;
      }
      return;
    }
    if(lobbyPage==3){if(uy>420||uy<80)lobbyPage=0;return;}
    if(lobbyPage==8){
      if(uy>=495&&uy<=545&&ux>=420&&ux<=600){lobbyPage=0;return;}
      if(uy>=130&&uy<474&&ux>=290&&ux<=734){
        const size_t index=static_cast<size_t>((uy-130)/43.f);
        if(index<driverProfiles.size() && index<8){requestedProfileId=driverProfiles[index].id;profileSelectionRequested=true;lobbyPage=0;}
      }
      return;
    }
    if(lobbyPage==7){
      if(uy>=320&&uy<=385&&ux>=300&&ux<=480){deleteSaveRequested=true;lobbyPage=2;return;}
      if(uy>=320&&uy<=385&&ux>=540&&ux<=720){lobbyPage=2;return;}
      return;
    }
    if(lobbyPage==4||lobbyPage==5){
      if(uy>=334&&uy<=372&&ux>=260&&ux<=390){if(lobbyPage==4)quitRequested=true;else {newProfileRequested=true;lobbyPage=0;}return;}
      if(uy>=334&&uy<=372&&ux>=680&&ux<=765)lobbyPage=0;
      return;
    }
    if(uy>=397&&uy<=424&&ux>=160&&ux<=240){lobbyPage=0;dropdownOpen=false;dropdownRow=-1;return;}
    if(uy>=426&&uy<=460&&ux>=226&&ux<801){selectedTab=(int)((ux-226)/115);dropdownOpen=false;dropdownRow=-1;return;}
    if (dropdownOpen && selectedTab == 0 && dropdownRow >= 0) {
      const int count[]={5,3,3,4,6}; const float top[]={132,195,257,289,132};
      const float px=dropdownRow==4?655.f:443.f, pw=dropdownRow==4?149.f:190.f;
      if(ux>=px&&ux<=px+pw&&uy>=top[dropdownRow]&&uy<top[dropdownRow]+count[dropdownRow]*24.f){
        const int choice=(int)((uy-top[dropdownRow])/24.f);
        if(dropdownRow==4){ const Preset values[]={Preset::Auto,Preset::VeryLow,Preset::Low,Preset::Medium,Preset::High,Preset::Ultra}; s=makePreset(values[choice],detectDeviceCapabilities()); }
        else {
          if(dropdownRow==0){ const int values[]={50,75,100,125,150}; s.renderScalePercent=values[choice]; }
          else if(dropdownRow==1) s.antiAliasing=choice;
          else if(dropdownRow==2) s.shadowQuality=choice;
          else s.textureQuality=choice;
          s.preset=Preset::Custom;
        }
      }
      dropdownOpen=false; dropdownRow=-1; return;
    }
    if(selectedTab==4){
      if(dropdownOpen&&dropdownRow>=0){
        const float top=132+dropdownRow*31.f;
        if(ux>=443&&ux<=633&&uy>=top&&uy<top+48)gp[dropdownRow]=(int)((uy-top)/24);
        dropdownOpen=false;dropdownRow=-1;return;
      }
      if(ux>=699&&ux<=858&&uy>=397&&uy<=424){const int d[6]={0,1,0,0,0,0};for(int i=1;i<6;i++)gp[i]=d[i];return;}
      const int row=(int)((uy-108)/31);
      if(ux>=443&&ux<=633&&uy>=108&&row<6){dropdownOpen=true;dropdownRow=row;}
      return;
    }
    const bool mid=ux>=443&&ux<=633;
    if(selectedTab==3){
      const int vol=std::max(0,std::min(100,(int)((ux-453)/341*100)));
      const bool bar=ux>=443&&ux<=804, box=ux>=435&&ux<=480;
      if(bar&&uy>=108&&uy<139)s.effectsVolume=vol;
      else if(bar&&uy>=139&&uy<171)s.musicVolume=vol;
      else if(box&&uy>=171&&uy<202)s.reverseStereo=!s.reverseStereo;
      else if(box&&uy>=202&&uy<233)s.soundEffectsEnabled=!s.soundEffectsEnabled;
      else if(box&&uy>=233&&uy<265)s.musicEnabled=!s.musicEnabled;
      else if(ux>=699&&ux<=858&&uy>=397&&uy<=424) {
        s.effectsVolume=100; s.musicVolume=75; s.reverseStereo=false;
        s.soundEffectsEnabled=true; s.musicEnabled=true; s.preset=Preset::Custom;
      }
      return;
    }
    if(selectedTab!=0)return;
    auto row=[&](float cy){return uy>=cy-15&&uy<cy+15;};
    int open=-1;
    if(mid&&row(123))open=0; else if(mid&&row(186))open=1; else if(mid&&row(248))open=2;
    else if(mid&&row(280))open=3; else if(ux>=655&&ux<=804&&row(123))open=4;
    if(open>=0){dropdownOpen=true;dropdownRow=open;return;}
    if(ux>=435&&ux<=480&&row(155)){s.vsync=!s.vsync;s.preset=Preset::Custom;}
    else if(ux>=443&&ux<=804&&row(217)){brightness=std::max(0.f,std::min(1.f,(ux-453)/341.f));s.preset=Preset::Custom;}
    else if(ux>=699&&ux<=858&&uy>=397&&uy<=424){s=makePreset(Preset::Auto,detectDeviceCapabilities());}
}
void handleTouch(float x,float y,int action,GraphicsSettings& s){touchImpl(x, y, action, s);savePrefs();}
std::string takeSelectedAssetPath() {
    std::string path = selectedAssetPath;
    selectedAssetPath.clear();
    return path;
}
void setStartupProgress(float progress, bool finished) { startupProgress=std::max(0.0f,std::min(1.0f,progress)); startupFinished=finished; }
bool consumeDeleteSaveRequest(){const bool v=deleteSaveRequested;deleteSaveRequested=false;return v;}
bool consumeLoadSaveRequest(){const bool v=loadSaveRequested;loadSaveRequested=false;return v;}
bool consumeNewProfileRequest(){const bool v=newProfileRequested;newProfileRequested=false;return v;}
size_t selectedSaveGameIndex(){return selectedSaveSlot;}
void removeSaveGameSlot(size_t index){if(index<saveGameSlots.size()){saveGameSlots.erase(saveGameSlots.begin()+static_cast<std::ptrdiff_t>(index));if(selectedSaveSlot>=saveGameSlots.size())selectedSaveSlot=saveGameSlots.empty()?0:saveGameSlots.size()-1;}}
void setDriverProfiles(const std::vector<DriverProfile>& profiles, const std::string& activeId) {
    driverProfiles = profiles;
    activeProfileId = activeId;
}
bool consumeProfileSelectionRequest(std::string& profileId) {
    if (!profileSelectionRequested) return false;
    profileId = requestedProfileId;
    requestedProfileId.clear();
    profileSelectionRequested = false;
    return true;
}
void setSaveGameSlots(const std::vector<std::string>& slots) {
    saveGameSlots = slots;
    selectedSaveSlot = 0;
    savePage = 0;
}
void setAssetBrowserData(const std::vector<std::string>& assets, const AssetCatalog& catalog) {
    browserAssets = assets;
    browserCatalog = catalog;
    const size_t pageCount = (browserAssets.size() + 8) / 9;
    if (pageCount == 0) browserPage = 0;
    else if (browserPage >= pageCount) browserPage = pageCount - 1;
}
bool consumeQuitRequest(){const bool requested=quitRequested;quitRequested=false;return requested;}
void shutdownRenderer(){for(auto& part:lobbyDetachedParts){if(part.vertexBuffer)glDeleteBuffers(1,&part.vertexBuffer);if(part.indexBuffer)glDeleteBuffers(1,&part.indexBuffer);}lobbyDetachedParts.clear();lobbyMaterialTexture=0;lobbyMaterialTextures.clear();if(lobbyVertexBuffer){glDeleteBuffers(1,&lobbyVertexBuffer);lobbyVertexBuffer=0;}if(lobbyIndexBuffer){glDeleteBuffers(1,&lobbyIndexBuffer);lobbyIndexBuffer=0;}if(lobbyModelProgram){glDeleteProgram(lobbyModelProgram);lobbyModelProgram=0;}lobbyModelReady=false;lobbyIndexCount=0;if(logoTexture){glDeleteTextures(1,&logoTexture);logoTexture=0;}if(rectProgram){glDeleteProgram(rectProgram);rectProgram=0;}shutdownTextRenderer();if(hachirokuSplashTexture){glDeleteTextures(1,&hachirokuSplashTexture);hachirokuSplashTexture=0;}if(previewProgram){glDeleteProgram(previewProgram);previewProgram=0;}previewTexture=0;browserAssets.clear();}
}
