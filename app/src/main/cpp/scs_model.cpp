#include "scs_model.h"
#include "scs_archive.h"
#include <algorithm>
#include <cstring>
#include <cstdio>
#include <limits>
#include <cmath>
#include <cctype>

namespace ets1 {
namespace {
uint32_t u32(const std::vector<uint8_t>& b, size_t p) {
    return static_cast<uint32_t>(b[p]) |
        (static_cast<uint32_t>(b[p+1])<<8) |
        (static_cast<uint32_t>(b[p+2])<<16) |
        (static_cast<uint32_t>(b[p+3])<<24);
}
int32_t i32(const std::vector<uint8_t>& b, size_t p) {
    return static_cast<int32_t>(u32(b,p));
}
uint16_t u16(const std::vector<uint8_t>& b, size_t p) {
    return static_cast<uint16_t>(b[p] | (static_cast<uint16_t>(b[p+1])<<8));
}
float f32(const std::vector<uint8_t>& b, size_t p) {
    const uint32_t bits=u32(b,p); float value=0; std::memcpy(&value,&bits,sizeof(value)); return value;
}
bool range(size_t offset, size_t bytes, size_t begin, size_t poolSize, size_t fileSize) {
    const uint64_t end=static_cast<uint64_t>(offset)+bytes;
    const uint64_t poolEnd=static_cast<uint64_t>(begin)+poolSize;
    return offset>=begin && end<=poolEnd && poolEnd<=fileSize;
}
void fail(std::string* error,const char* message){if(error)*error=message;}

std::string token38(const std::vector<uint8_t>& b,size_t p){
    uint64_t value=static_cast<uint64_t>(u32(b,p))|
        (static_cast<uint64_t>(u32(b,p+4))<<32);
    static const char alphabet[]="\0" "0123456789" "abcdefghijklmnopqrstuvwxyz" "_";
    std::string result;
    while(value){const uint64_t digit=value%38u;result.push_back(alphabet[digit]);value/=38u;}
    return result;
}
bool appendPiece14(const std::vector<uint8_t>& b,size_t piece,
                   size_t vertexPool,size_t vertexPoolSize,
                   size_t indexPool,size_t indexPoolSize,
                   StaticMesh& mesh,std::string* error,uint32_t pieceIndex){
    const size_t firstIndex=mesh.indices.size();
    const int32_t edges=i32(b,piece),verts=i32(b,piece+4),uvWidth=i32(b,piece+12);
    const int32_t material=i32(b,piece+16);
    const int32_t pos=i32(b,piece+64),normal=i32(b,piece+68),uv=i32(b,piece+72);
    const int32_t color=i32(b,piece+76),factor=i32(b,piece+80),tangent=i32(b,piece+84);
    const int32_t indices=i32(b,piece+88),boneIndex=i32(b,piece+92),boneWeight=i32(b,piece+96);
    if(edges<3||edges%3!=0||verts<3||verts>1000000)return true;
    if(pos<0){fail(error,"PMG 0x14 piece has no position stream");return false;}
    if(uvWidth<0||uvWidth>4){fail(error,"PMG 0x14 piece has invalid texture-coordinate width");return false;}
    if((boneIndex!=-1)!=(boneWeight!=-1)){fail(error,"PMG 0x14 piece has an incomplete skin stream pair");return false;}
    // SCS 0x14 stores all present vertex attributes interleaved. Each descriptor
    // offset is the attribute's first byte within the shared vertex pool; the
    // per-vertex advance is the sum of all enabled stream widths.
    size_t stride=0;
    if(pos>=0)stride+=12;
    if(normal>=0)stride+=12;
    if(tangent>=0)stride+=16;
    if(uv>=0){if(uvWidth==0){fail(error,"PMG 0x14 UV stream has zero channels");return false;}stride+=static_cast<size_t>(uvWidth)*8u;}
    if(color>=0)stride+=4;
    if(factor>=0)stride+=4;
    if(boneIndex>=0)stride+=4;
    if(boneWeight>=0)stride+=4;
    if(stride==0){fail(error,"PMG 0x14 piece has an empty vertex layout");return false;}
    if(boneIndex>=0){return true;} // skinned geometry is not yet CPU-skinned for the lobby.
    const size_t vertexCount=static_cast<size_t>(verts),triangleCount=static_cast<size_t>(edges/3);
    const size_t oldVertexCount=mesh.positions.size()/3;
    if(oldVertexCount+vertexCount>65535){fail(error,"PMG mesh exceeds the 16-bit OpenGL ES 2 index limit");return false;}
    const auto check=[&](int32_t offset,size_t width,const char* message)->bool{
        if(offset==-1)return true;
        const uint64_t bytes=static_cast<uint64_t>(vertexCount-1u)*stride+width;
        if(offset<0||!range(static_cast<size_t>(offset),static_cast<size_t>(bytes),vertexPool,vertexPoolSize,b.size())){
            fail(error,message);return false;
        }
        return true;
    };
    if(!check(pos,12,"PMG 0x14 position stream exceeds vertex pool")||
       !check(normal,12,"PMG 0x14 normal stream exceeds vertex pool")||
       !check(tangent,16,"PMG 0x14 tangent stream exceeds vertex pool")||
       !check(uv,static_cast<size_t>(uvWidth)*8u,"PMG 0x14 UV stream exceeds vertex pool")||
       !check(color,4,"PMG 0x14 color stream exceeds vertex pool")||
       !check(factor,4,"PMG 0x14 factor stream exceeds vertex pool"))return false;
    if(indices<0||!range(static_cast<size_t>(indices),triangleCount*6u,indexPool,indexPoolSize,b.size())){
        fail(error,"PMG 0x14 triangle indices exceed index pool");return false;
    }
    mesh.positions.reserve(mesh.positions.size()+vertexCount*3u);
    mesh.normals.reserve(mesh.normals.size()+vertexCount*3u);
    mesh.texcoords.reserve(mesh.texcoords.size()+vertexCount*2u);
    for(size_t n=0;n<vertexCount;++n){
        const size_t base=static_cast<size_t>(pos)+n*stride;
        for(size_t k=0;k<3;++k){const float v=f32(b,base+k*4u);if(!std::isfinite(v)){fail(error,"PMG position stream contains a non-finite value");return false;}mesh.positions.push_back(v);}
        if(normal>=0){const size_t at=static_cast<size_t>(normal)+n*stride;for(size_t k=0;k<3;++k){const float v=f32(b,at+k*4u);if(!std::isfinite(v)){fail(error,"PMG normal stream contains a non-finite value");return false;}mesh.normals.push_back(v);}}
        else mesh.normals.insert(mesh.normals.end(),{0.f,0.f,0.f});
        if(uv>=0){const size_t at=static_cast<size_t>(uv)+n*stride;const float u=f32(b,at),v=f32(b,at+4u);if(!std::isfinite(u)||!std::isfinite(v)){fail(error,"PMG UV stream contains a non-finite value");return false;}mesh.texcoords.push_back(u);mesh.texcoords.push_back(v);}
        else mesh.texcoords.insert(mesh.texcoords.end(),{0.f,0.f});
    }
    for(size_t n=0;n<triangleCount;++n){const size_t at=static_cast<size_t>(indices)+n*6u;for(size_t k=0;k<3;++k){const uint16_t index=u16(b,at+k*2u);if(index>=static_cast<uint32_t>(verts)){fail(error,"PMG contains an out-of-range triangle index");return false;}mesh.indices.push_back(static_cast<uint16_t>(oldVertexCount+index));}}
    const size_t added=mesh.indices.size()-firstIndex;
    if(added)mesh.sections.push_back({static_cast<uint32_t>(firstIndex),static_cast<uint32_t>(added),pieceIndex,material<0?0u:static_cast<uint32_t>(material)});
    return true;
}
// hanya untuk interior: potongan beranimasi (setir) digambar di posisi diam
thread_local bool keepSkinned=false;
bool appendPiece11(const std::vector<uint8_t>& b,size_t piece,
                   size_t geometryPool,size_t geometryPoolSize,
                   size_t uvPool,size_t uvPoolSize,
                   size_t trianglePool,size_t trianglePoolSize,
                   StaticMesh& mesh,std::string* error,uint32_t pieceIndex){
    const size_t firstIndex=mesh.indices.size();
    const int32_t edges=i32(b,piece),verts=i32(b,piece+4);
    const int32_t material=i32(b,piece+12); // +12 adalah indeks material, bukan jumlah UV
    const int32_t pos=i32(b,piece+56),normal=i32(b,piece+60);
    const int32_t uv=i32(b,piece+64),color=i32(b,piece+68);
    const int32_t factor=i32(b,piece+72),tangent=i32(b,piece+76);
    const int32_t indices=i32(b,piece+80),anim=i32(b,piece+84);
    const int32_t boneIndex=i32(b,piece+88),boneWeight=i32(b,piece+92);
    if(edges<3||edges%3!=0||verts<3||verts>1000000)return true;
    if(pos<0){fail(error,"PMG 0x11 piece has no position stream");return false;}
    if((boneIndex!=-1)!=(boneWeight!=-1)){fail(error,"PMG 0x11 piece has an incomplete skin stream pair");return false;}
    if(!keepSkinned&&(boneIndex>=0||anim>=0))return true;
    // lebar UV per vertex dihitung dari jarak ke stream warna sesudahnya
    size_t uvWidth=0u;
    if(uv>=0){
        uvWidth=8u;
        if(color>uv){
            const size_t gap=static_cast<size_t>(color-uv);
            const size_t count=static_cast<size_t>(verts);
            if(gap%count==0&&gap/count>=8u&&gap/count<=32u&&(gap/count)%8u==0)uvWidth=gap/count;
        }
    }
    const size_t vertexCount=static_cast<size_t>(verts),triangleBytes=static_cast<size_t>(edges)*2u;
    const size_t oldVertexCount=mesh.positions.size()/3u;
    if(oldVertexCount+vertexCount>65535u){fail(error,"PMG mesh exceeds the 16-bit OpenGL ES 2 index limit");return false;}
    const auto check=[&](int32_t offset,size_t width,size_t pool,size_t poolSize,const char* message)->bool{
        if(offset==-1)return true;
        const uint64_t bytes=static_cast<uint64_t>(vertexCount)*width;
        if(offset<0||!range(static_cast<size_t>(offset),static_cast<size_t>(bytes),pool,poolSize,b.size())){
            fail(error,message);return false;
        }
        return true;
    };
    // PMG 0x11 stores independent, tightly packed attribute arrays.
    if(!check(pos,12,geometryPool,geometryPoolSize,"PMG 0x11 position stream exceeds geometry pool")||
       !check(normal,12,geometryPool,geometryPoolSize,"PMG 0x11 normal stream exceeds geometry pool")||
       !check(tangent,16,geometryPool,geometryPoolSize,"PMG 0x11 tangent stream exceeds geometry pool")||
       !check(uv,uvWidth,uvPool,uvPoolSize,"PMG 0x11 UV stream exceeds UV pool")||
       !check(color,4,uvPool,uvPoolSize,"PMG 0x11 color stream exceeds UV pool")||
       !check(factor,4,uvPool,uvPoolSize,"PMG 0x11 factor stream exceeds UV pool"))return false;
    if(indices<0||!range(static_cast<size_t>(indices),triangleBytes,trianglePool,trianglePoolSize,b.size())){
        fail(error,"PMG 0x11 triangle indices exceed triangle pool");return false;
    }
    mesh.positions.reserve(mesh.positions.size()+vertexCount*3u);
    mesh.normals.reserve(mesh.normals.size()+vertexCount*3u);
    mesh.texcoords.reserve(mesh.texcoords.size()+vertexCount*2u);
    for(size_t n=0;n<vertexCount;++n){
        for(size_t k=0;k<3;++k){
            const float value=f32(b,static_cast<size_t>(pos)+n*12u+k*4u);
            if(!std::isfinite(value)){fail(error,"PMG 0x11 position stream contains a non-finite value");return false;}
            mesh.positions.push_back(value);
        }
        if(normal>=0){
            for(size_t k=0;k<3;++k){
                const float value=f32(b,static_cast<size_t>(normal)+n*12u+k*4u);
                if(!std::isfinite(value)){fail(error,"PMG 0x11 normal stream contains a non-finite value");return false;}
                mesh.normals.push_back(value);
            }
        }else mesh.normals.insert(mesh.normals.end(),{0.f,0.f,0.f});
        if(uv>=0){
            const float u=f32(b,static_cast<size_t>(uv)+n*uvWidth);
            const float v=f32(b,static_cast<size_t>(uv)+n*uvWidth+4u);
            if(!std::isfinite(u)||!std::isfinite(v)){fail(error,"PMG 0x11 UV stream contains a non-finite value");return false;}
            mesh.texcoords.push_back(u);mesh.texcoords.push_back(v);
        }else mesh.texcoords.insert(mesh.texcoords.end(),{0.f,0.f});
    }
    for(size_t n=0;n<static_cast<size_t>(edges/3);++n){
        const size_t at=static_cast<size_t>(indices)+n*6u;
        for(size_t k=0;k<3;++k){
            const uint16_t index=u16(b,at+k*2u);
            if(index>=static_cast<uint32_t>(verts)){fail(error,"PMG 0x11 contains an out-of-range triangle index");return false;}
            mesh.indices.push_back(static_cast<uint16_t>(oldVertexCount+index));
        }
    }
    const size_t added=mesh.indices.size()-firstIndex;
    if(added)mesh.sections.push_back({static_cast<uint32_t>(firstIndex),static_cast<uint32_t>(added),pieceIndex,material<0?0u:static_cast<uint32_t>(material)});
    return true;
}
bool appendPiece(const std::vector<uint8_t>& b, size_t piece,
                 bool v14, size_t vertexPool, size_t vertexPoolSize,
                 size_t indexPool, size_t indexPoolSize,
                 size_t geometryPool, size_t geometryPoolSize,
                 size_t uvPool, size_t uvPoolSize,
                 size_t trianglePool, size_t trianglePoolSize,
                 StaticMesh& mesh, std::string* error, uint32_t pieceIndex) {
    (void)vertexPool;
    (void)vertexPoolSize;
    const size_t firstIndex = mesh.indices.size();
    const int32_t edges=i32(b,piece);
    const int32_t verts=i32(b,piece+4);
    if(edges<3 || edges%3!=0 || verts<3 || verts>1000000) return true;

    const int32_t uvWidth=i32(b,piece+12);
    const int32_t material=v14?i32(b,piece+16):i32(b,piece+20);
    const int32_t boneCount=v14?0:i32(b,piece+16);
    const int32_t pos=i32(b,piece+64);
    const int32_t normal=i32(b,piece+68);
    const int32_t uv=i32(b,piece+72);
    const int32_t color=i32(b,piece+76);
    const int32_t factor=i32(b,piece+80);
    const int32_t tangent=i32(b,piece+84);
    const int32_t indices=i32(b,piece+88);
    const int32_t boneIndex=i32(b,piece+92);
    const int32_t boneWeight=i32(b,piece+96);
    const int32_t boneWeightStream=i32(b,piece+100);
    if(pos<0 || boneIndex!=-1 || boneWeight!=-1 || boneWeightStream!=-1 || boneCount>0) return true;
    if(uvWidth<0 || uvWidth>8) { fail(error,"PMG piece has an invalid UV stream count"); return false; }

    const size_t vertexCount=static_cast<size_t>(verts);
    const size_t oldVertexCount=mesh.positions.size()/3;
    if(oldVertexCount+vertexCount>65535) {
        fail(error,"PMG mesh exceeds the 16-bit OpenGL ES 2 index limit"); return false;
    }

    // Legacy PMG 0x11/0x13 static vertices use a shared per-vertex stride:
    // positions/normals/tangents live in the geometry pool while UVs live in
    // the UV pool, but both advance by the full unskinned vertex record width.
    size_t stride=0;
    if(pos!=-1)stride+=12;
    if(normal!=-1)stride+=12;
    if(tangent!=-1)stride+=16;
    if(uv!=-1){if(uvWidth==0){fail(error,"PMG texture-coordinate stream has zero channels");return false;}stride+=static_cast<size_t>(uvWidth)*8u;}
    if(color!=-1)stride+=4;
    if(factor!=-1)stride+=4;
    if(stride==0){fail(error,"PMG piece has an empty vertex layout");return false;}
    const auto checkStream=[&](int32_t offset,size_t width,size_t poolBegin,size_t poolSize,const char* message)->bool {
        if(offset==-1)return true;
        const uint64_t bytes=static_cast<uint64_t>(vertexCount-1u)*stride+width;
        if(offset<0||!range(static_cast<size_t>(offset),static_cast<size_t>(bytes),poolBegin,poolSize,b.size())){
            fail(error,message);return false;
        }
        return true;
    };
    if(!checkStream(pos,12,geometryPool,geometryPoolSize,"PMG position stream points outside its geometry pool")||
       !checkStream(normal,12,geometryPool,geometryPoolSize,"PMG normal stream points outside its geometry pool")||
       !checkStream(tangent,16,geometryPool,geometryPoolSize,"PMG tangent stream points outside its geometry pool")||
       !checkStream(color,4,uvPool,uvPoolSize,"PMG color stream points outside its UV pool")||
       !checkStream(factor,4,uvPool,uvPoolSize,"PMG factor stream points outside its UV pool")||
       !checkStream(uv,static_cast<size_t>(uvWidth)*8u,uvPool,uvPoolSize,"PMG texture-coordinate stream points outside its UV pool"))return false;

    const size_t triangleCount=static_cast<size_t>(edges/3);
    const size_t indexBytes=triangleCount*6;
    const size_t iPool=v14?indexPool:trianglePool;
    const size_t iSize=v14?indexPoolSize:trianglePoolSize;
    if(indices<0 || !range(static_cast<size_t>(indices),indexBytes,iPool,iSize,b.size())) {
        fail(error,"PMG triangle indices point outside their data pool"); return false;
    }

    mesh.positions.reserve(mesh.positions.size()+vertexCount*3);
    mesh.normals.reserve(mesh.normals.size()+vertexCount*3);
    mesh.texcoords.reserve(mesh.texcoords.size()+vertexCount*2);
    for(size_t n=0;n<vertexCount;n++) {
        const size_t at=static_cast<size_t>(pos)+n*stride;
        for(size_t k=0;k<3;k++) {
            const float value=f32(b,at+k*4);
            if(!std::isfinite(value)) {
                fail(error,"PMG position stream contains a non-finite value");
                return false;
            }
            mesh.positions.push_back(value);
        }
        if(normal!=-1) {
            const size_t na=static_cast<size_t>(normal)+n*stride;
            for(size_t k=0;k<3;k++) {
                const float value=f32(b,na+k*4);
                if(!std::isfinite(value)) {
                    fail(error,"PMG normal stream contains a non-finite value");
                    return false;
                }
                mesh.normals.push_back(value);
            }
        } else mesh.normals.insert(mesh.normals.end(),{0.f,0.f,0.f});
        if(uv!=-1) {
            const size_t ua=static_cast<size_t>(uv)+n*stride;
            const float u=f32(b,ua), v=f32(b,ua+4);
            if(!std::isfinite(u)||!std::isfinite(v)) {
                fail(error,"PMG texture-coordinate stream contains a non-finite value");
                return false;
            }
            mesh.texcoords.push_back(u);
            mesh.texcoords.push_back(v);
        } else mesh.texcoords.insert(mesh.texcoords.end(),{0.f,0.f});
    }
    for(size_t n=0;n<triangleCount;n++) {
        const size_t at=static_cast<size_t>(indices)+n*6;
        for(size_t k=0;k<3;k++) {
            const uint16_t index=u16(b,at+k*2);
            if(index>=static_cast<uint32_t>(verts)) {
                fail(error,"PMG contains an out-of-range triangle index"); return false;
            }
            mesh.indices.push_back(static_cast<uint16_t>(oldVertexCount+index));
        }
    }
    const size_t added=mesh.indices.size()-firstIndex;
    if(added!=0) mesh.sections.push_back({static_cast<uint32_t>(firstIndex),static_cast<uint32_t>(added),pieceIndex,material<0?0u:static_cast<uint32_t>(material)});
    return true;
}
} // namespace

bool loadPmgStaticMesh(const ScsArchive& archive,const std::string& path,
                       StaticMesh& mesh,std::string* error, bool includeSkinned) {
    keepSkinned=includeSkinned;
    mesh.clear();
    std::vector<uint8_t> b;
    if(!archive.readFile(path,b,error)) return false;
    if(b.size()<4) {fail(error,"PMG file is too small");return false;}
    const uint32_t version=u32(b,0);
    mesh.formatVersion=version;
    if(version==0x506d6714u) {
        if(b.size()<104) {fail(error,"PMG 0x14 header is truncated");return false;}
        const int32_t pieces=i32(b,4),parts=i32(b,8),bones=i32(b,12),locators=i32(b,20);
        const int32_t skeletonOffset=i32(b,64),partsOffset=i32(b,68),locatorsOffset=i32(b,72);
        const int32_t pieceOffset=i32(b,76),stringOffset=i32(b,80),stringSize=i32(b,84);
        const int32_t vertexOffset=i32(b,88),vertexSize=i32(b,92),indexOffset=i32(b,96),indexSize=i32(b,100);
        if(pieces<0||pieces>10000||parts<0||parts>10000||bones<0||bones>10000||locators<0||locators>10000||
           pieceOffset<104||vertexOffset<0||vertexSize<0||indexOffset<0||indexSize<0||
           stringOffset<0||stringSize<0||
           !range(static_cast<size_t>(pieceOffset),static_cast<size_t>(pieces)*100u,0,b.size(),b.size())||
           !range(static_cast<size_t>(vertexOffset),static_cast<size_t>(vertexSize),0,b.size(),b.size())||
           !range(static_cast<size_t>(indexOffset),static_cast<size_t>(indexSize),0,b.size(),b.size())||
           (parts&& (partsOffset<104||!range(static_cast<size_t>(partsOffset),static_cast<size_t>(parts)*24u,0,b.size(),b.size())))||
           (bones&& (skeletonOffset<104||!range(static_cast<size_t>(skeletonOffset),static_cast<size_t>(bones)*200u,0,b.size(),b.size())))||
           (locators&& (locatorsOffset<104||!range(static_cast<size_t>(locatorsOffset),static_cast<size_t>(locators)*44u,0,b.size(),b.size())))||
           (stringSize&& !range(static_cast<size_t>(stringOffset),static_cast<size_t>(stringSize),0,b.size(),b.size()))){
            fail(error,"PMG 0x14 header contains invalid section offsets or counts");return false;
        }
        for(int32_t i=0;i<parts;++i){
            const size_t at=static_cast<size_t>(partsOffset)+static_cast<size_t>(i)*24u;
            StaticMeshPart part;part.name=token38(b,at);const int32_t pc=i32(b,at+8),pi=i32(b,at+12),lc=i32(b,at+16),li=i32(b,at+20);
            if(pc<0||pi<0||lc<0||li<0||static_cast<uint64_t>(pi)+pc>static_cast<uint32_t>(pieces)||static_cast<uint64_t>(li)+lc>static_cast<uint32_t>(locators)){
                fail(error,"PMG 0x14 part references an invalid piece or locator range");return false;
            }
            part.firstPiece=static_cast<uint32_t>(pi);part.pieceCount=static_cast<uint32_t>(pc);
            part.firstLocator=static_cast<uint32_t>(li);part.locatorCount=static_cast<uint32_t>(lc);
            mesh.parts.push_back(std::move(part));
        }
        for(int32_t i=0;i<locators;++i){
            const size_t at=static_cast<size_t>(locatorsOffset)+static_cast<size_t>(i)*44u;
            StaticMeshLocator locator;locator.name=token38(b,at);
            for(size_t k=0;k<3;++k){locator.position[k]=f32(b,at+8u+k*4u);if(!std::isfinite(locator.position[k])){fail(error,"PMG locator position is non-finite");return false;}}
            locator.scale=f32(b,at+20u);if(!std::isfinite(locator.scale)||locator.scale<0.f){fail(error,"PMG locator scale is invalid");return false;}
            for(size_t k=0;k<4;++k){locator.rotation[k]=f32(b,at+24u+k*4u);if(!std::isfinite(locator.rotation[k])){fail(error,"PMG locator rotation is non-finite");return false;}}
            const int32_t hookup=i32(b,at+40u);
            if(hookup!=-1){
                if(hookup<0||stringSize<=0||static_cast<uint32_t>(hookup)>=static_cast<uint32_t>(stringSize)){fail(error,"PMG locator hookup offset is outside string pool");return false;}
                const size_t begin=static_cast<size_t>(stringOffset)+static_cast<size_t>(hookup),end=static_cast<size_t>(stringOffset)+static_cast<size_t>(stringSize);
                size_t finish=begin;while(finish<end&&b[finish]!=0&&finish-begin<=4096)++finish;
                if(finish==end||finish-begin>4096){fail(error,"PMG locator hookup string is unterminated");return false;}
                locator.hookup.assign(reinterpret_cast<const char*>(b.data()+begin),finish-begin);
            }
            mesh.locators.push_back(std::move(locator));
        }
        for(int32_t i=0;i<bones;++i){
            const size_t at=static_cast<size_t>(skeletonOffset)+static_cast<size_t>(i)*200u;
            StaticMeshBone bone;bone.name=token38(b,at);
            for(size_t k=0;k<16;++k){bone.transform[k]=f32(b,at+8u+k*4u);bone.inverseTransform[k]=f32(b,at+72u+k*4u);if(!std::isfinite(bone.transform[k])||!std::isfinite(bone.inverseTransform[k])){fail(error,"PMG bone matrix contains non-finite values");return false;}}
            bone.parent=b[at+196u];if(bone.parent!=0xffu&&bone.parent>=static_cast<uint32_t>(bones)){fail(error,"PMG bone parent index is invalid");return false;}if(bone.parent==static_cast<uint8_t>(i))bone.parent=0xffu;
            mesh.bones.push_back(std::move(bone));
        }
        for(int32_t i=0;i<pieces;i++){
            if(!appendPiece14(b,static_cast<size_t>(pieceOffset)+static_cast<size_t>(i)*100u,
                static_cast<size_t>(vertexOffset),static_cast<size_t>(vertexSize),
                static_cast<size_t>(indexOffset),static_cast<size_t>(indexSize),mesh,error,static_cast<uint32_t>(i)))return false;
        }
    } else if(version==0x506d6711u) {
        if(b.size()<116) {fail(error,"PMG 0x11 header is truncated");return false;}
        const int32_t pieces=i32(b,4),parts=i32(b,8),bones=i32(b,12),locators=i32(b,16);
        const int32_t skeletonOffset=i32(b,60),partsOffset=i32(b,64),locatorsOffset=i32(b,68);
        const int32_t pieceOffset=i32(b,72),stringOffset=i32(b,76),stringSize=i32(b,80);
        const int32_t geometryOffset=i32(b,92),geometrySize=i32(b,96);
        const int32_t uvOffset=i32(b,100),uvSize=i32(b,104);
        const int32_t triangleOffset=i32(b,108),triangleSize=i32(b,112);
        if(pieces<0||pieces>10000||parts<0||parts>10000||bones<0||bones>10000||locators<0||locators>10000||
           pieceOffset<116||geometryOffset<0||geometrySize<0||uvOffset<0||uvSize<0||
           triangleOffset<0||triangleSize<0||stringOffset<0||stringSize<0||
           !range(static_cast<size_t>(pieceOffset),static_cast<size_t>(pieces)*96u,0,b.size(),b.size())||
           !range(static_cast<size_t>(geometryOffset),static_cast<size_t>(geometrySize),0,b.size(),b.size())||
           !range(static_cast<size_t>(uvOffset),static_cast<size_t>(uvSize),0,b.size(),b.size())||
           !range(static_cast<size_t>(triangleOffset),static_cast<size_t>(triangleSize),0,b.size(),b.size())||
           (bones&&(skeletonOffset<116||!range(static_cast<size_t>(skeletonOffset),static_cast<size_t>(bones)*200u,0,b.size(),b.size())))||
           (parts&&(partsOffset<116||!range(static_cast<size_t>(partsOffset),static_cast<size_t>(parts)*24u,0,b.size(),b.size())))||
           (locators&&(locatorsOffset<116||!range(static_cast<size_t>(locatorsOffset),static_cast<size_t>(locators)*44u,0,b.size(),b.size())))||
           (stringSize&&!range(static_cast<size_t>(stringOffset),static_cast<size_t>(stringSize),0,b.size(),b.size()))){
            fail(error,"PMG 0x11 header contains invalid section offsets or counts");return false;
        }
        for(int32_t i=0;i<parts;++i){
            const size_t at=static_cast<size_t>(partsOffset)+static_cast<size_t>(i)*24u;
            StaticMeshPart part;part.name=token38(b,at);
            const int32_t pc=i32(b,at+8u),pi=i32(b,at+12u),lc=i32(b,at+16u),li=i32(b,at+20u);
            if(pc<0||pi<0||lc<0||li<0||static_cast<uint64_t>(pi)+pc>static_cast<uint32_t>(pieces)||
               static_cast<uint64_t>(li)+lc>static_cast<uint32_t>(locators)){
                fail(error,"PMG 0x11 part references an invalid piece or locator range");return false;
            }
            part.firstPiece=static_cast<uint32_t>(pi);part.pieceCount=static_cast<uint32_t>(pc);
            part.firstLocator=static_cast<uint32_t>(li);part.locatorCount=static_cast<uint32_t>(lc);
            mesh.parts.push_back(std::move(part));
        }
        for(int32_t i=0;i<locators;++i){
            const size_t at=static_cast<size_t>(locatorsOffset)+static_cast<size_t>(i)*44u;
            StaticMeshLocator locator;locator.name=token38(b,at);
            for(size_t k=0;k<3;++k){locator.position[k]=f32(b,at+8u+k*4u);if(!std::isfinite(locator.position[k])){fail(error,"PMG 0x11 locator position is non-finite");return false;}}
            locator.scale=f32(b,at+20u);if(!std::isfinite(locator.scale)||locator.scale<0.f){fail(error,"PMG 0x11 locator scale is invalid");return false;}
            for(size_t k=0;k<4;++k){locator.rotation[k]=f32(b,at+24u+k*4u);if(!std::isfinite(locator.rotation[k])){fail(error,"PMG 0x11 locator rotation is non-finite");return false;}}
            const int32_t hookup=i32(b,at+40u);
            if(hookup!=-1){
                if(hookup<0||stringSize<=0||static_cast<uint32_t>(hookup)>=static_cast<uint32_t>(stringSize)){fail(error,"PMG 0x11 locator hookup offset is invalid");return false;}
                const size_t begin=static_cast<size_t>(stringOffset)+static_cast<size_t>(hookup),end=static_cast<size_t>(stringOffset)+static_cast<size_t>(stringSize);
                size_t finish=begin;while(finish<end&&b[finish]!=0&&finish-begin<=4096)++finish;
                if(finish==end||finish-begin>4096){fail(error,"PMG 0x11 locator hookup is unterminated");return false;}
                locator.hookup.assign(reinterpret_cast<const char*>(b.data()+begin),finish-begin);
            }
            mesh.locators.push_back(std::move(locator));
        }
        for(int32_t i=0;i<pieces;++i){
            if(!appendPiece11(b,static_cast<size_t>(pieceOffset)+static_cast<size_t>(i)*96u,
                static_cast<size_t>(geometryOffset),static_cast<size_t>(geometrySize),
                static_cast<size_t>(uvOffset),static_cast<size_t>(uvSize),
                static_cast<size_t>(triangleOffset),static_cast<size_t>(triangleSize),mesh,error,static_cast<uint32_t>(i)))return false;
        }
    } else if(version==0x506d6713u) {
        if(b.size()<116) {fail(error,"PMG 0x13 header is truncated");return false;}
        const int32_t pieces=i32(b,4),parts=i32(b,8),bones=i32(b,12),locators=i32(b,16);
        const int32_t skeletonOffset=i32(b,60),partsOffset=i32(b,64),locatorsOffset=i32(b,68);
        const int32_t pieceOffset=i32(b,72),stringOffset=i32(b,76),stringSize=i32(b,80);
        const int32_t geometryOffset=i32(b,92),geometrySize=i32(b,96);
        const int32_t uvOffset=i32(b,100),uvSize=i32(b,104);
        const int32_t triangleOffset=i32(b,108),triangleSize=i32(b,112);
        if(pieces<0||pieces>10000||parts<0||parts>10000||bones<0||bones>10000||locators<0||locators>10000||
           pieceOffset<116||geometryOffset<0||geometrySize<0||uvOffset<0||uvSize<0||
           triangleOffset<0||triangleSize<0||stringOffset<0||stringSize<0||
           !range(static_cast<size_t>(pieceOffset),static_cast<size_t>(pieces)*104u,0,b.size(),b.size())||
           !range(static_cast<size_t>(geometryOffset),static_cast<size_t>(geometrySize),0,b.size(),b.size())||
           !range(static_cast<size_t>(uvOffset),static_cast<size_t>(uvSize),0,b.size(),b.size())||
           !range(static_cast<size_t>(triangleOffset),static_cast<size_t>(triangleSize),0,b.size(),b.size())||
           (bones&&(skeletonOffset<116||!range(static_cast<size_t>(skeletonOffset),static_cast<size_t>(bones)*200u,0,b.size(),b.size())))||
           (parts&&(partsOffset<116||!range(static_cast<size_t>(partsOffset),static_cast<size_t>(parts)*24u,0,b.size(),b.size())))||
           (locators&&(locatorsOffset<116||!range(static_cast<size_t>(locatorsOffset),static_cast<size_t>(locators)*44u,0,b.size(),b.size())))||
           (stringSize&&!range(static_cast<size_t>(stringOffset),static_cast<size_t>(stringSize),0,b.size(),b.size()))){
            fail(error,"PMG 0x13 header contains invalid section offsets or counts");return false;
        }
        for(int32_t i=0;i<parts;++i){
            const size_t at=static_cast<size_t>(partsOffset)+static_cast<size_t>(i)*24u;
            StaticMeshPart part;part.name=token38(b,at);
            const int32_t pc=i32(b,at+8u),pi=i32(b,at+12u),lc=i32(b,at+16u),li=i32(b,at+20u);
            if(pc<0||pi<0||lc<0||li<0||static_cast<uint64_t>(pi)+pc>static_cast<uint32_t>(pieces)||
               static_cast<uint64_t>(li)+lc>static_cast<uint32_t>(locators)){
                fail(error,"PMG 0x13 part references an invalid piece or locator range");return false;
            }
            part.firstPiece=static_cast<uint32_t>(pi);part.pieceCount=static_cast<uint32_t>(pc);
            part.firstLocator=static_cast<uint32_t>(li);part.locatorCount=static_cast<uint32_t>(lc);
            mesh.parts.push_back(std::move(part));
        }
        for(int32_t i=0;i<locators;++i){
            const size_t at=static_cast<size_t>(locatorsOffset)+static_cast<size_t>(i)*44u;
            StaticMeshLocator locator;locator.name=token38(b,at);
            for(size_t k=0;k<3;++k){locator.position[k]=f32(b,at+8u+k*4u);if(!std::isfinite(locator.position[k])){fail(error,"PMG 0x13 locator position is non-finite");return false;}}
            locator.scale=f32(b,at+20u);if(!std::isfinite(locator.scale)||locator.scale<0.f){fail(error,"PMG 0x13 locator scale is invalid");return false;}
            for(size_t k=0;k<4;++k){locator.rotation[k]=f32(b,at+24u+k*4u);if(!std::isfinite(locator.rotation[k])){fail(error,"PMG 0x13 locator rotation is non-finite");return false;}}
            const int32_t hookup=i32(b,at+40u);
            if(hookup!=-1){
                if(hookup<0||stringSize<=0||static_cast<uint32_t>(hookup)>=static_cast<uint32_t>(stringSize)){fail(error,"PMG 0x13 locator hookup offset is invalid");return false;}
                const size_t begin=static_cast<size_t>(stringOffset)+static_cast<size_t>(hookup),end=static_cast<size_t>(stringOffset)+static_cast<size_t>(stringSize);
                size_t finish=begin;while(finish<end&&b[finish]!=0&&finish-begin<=4096)++finish;
                if(finish==end||finish-begin>4096){fail(error,"PMG 0x13 locator hookup is unterminated");return false;}
                locator.hookup.assign(reinterpret_cast<const char*>(b.data()+begin),finish-begin);
            }
            mesh.locators.push_back(std::move(locator));
        }
        for(int32_t i=0;i<bones;++i){
            const size_t at=static_cast<size_t>(skeletonOffset)+static_cast<size_t>(i)*200u;
            StaticMeshBone bone;bone.name=token38(b,at);
            for(size_t k=0;k<16;++k){bone.transform[k]=f32(b,at+8u+k*4u);bone.inverseTransform[k]=f32(b,at+72u+k*4u);if(!std::isfinite(bone.transform[k])||!std::isfinite(bone.inverseTransform[k])){fail(error,"PMG 0x13 bone matrix contains non-finite values");return false;}}
            bone.parent=b[at+196u];if(bone.parent!=0xffu&&bone.parent>=static_cast<uint32_t>(bones)){fail(error,"PMG legacy bone parent index is invalid");return false;}if(bone.parent==static_cast<uint8_t>(i))bone.parent=0xffu;
            mesh.bones.push_back(std::move(bone));
        }
        for(int32_t i=0;i<pieces;i++){
            if(!appendPiece(b,static_cast<size_t>(pieceOffset)+static_cast<size_t>(i)*104u,false,
                0,0,0,0,static_cast<size_t>(geometryOffset),static_cast<size_t>(geometrySize),
                static_cast<size_t>(uvOffset),static_cast<size_t>(uvSize),
                static_cast<size_t>(triangleOffset),static_cast<size_t>(triangleSize),mesh,error,static_cast<uint32_t>(i)))return false;
        }
    } else {
        char message[112];
        std::snprintf(message, sizeof(message),
                      "Unsupported PMG version 0x%08X (supported: 0x506D6711, 0x506D6713, 0x506D6714)",
                      static_cast<unsigned int>(version));
        fail(error, message);
        return false;
    }
    if(mesh.positions.empty()||mesh.indices.empty()) {
        mesh.clear();fail(error,"PMG contains no supported unskinned triangle pieces");return false;
    }
    return true;
}

void setMeshTransformFromLocator(StaticMesh& mesh,const StaticMeshLocator& locator){
    float w=locator.rotation[0],x=locator.rotation[1],y=locator.rotation[2],z=locator.rotation[3];
    const float qlen=std::sqrt(w*w+x*x+y*y+z*z);
    if(!std::isfinite(qlen)||qlen<1.0e-6f){w=1.f;x=y=z=0.f;}
    else{w/=qlen;x/=qlen;y/=qlen;z/=qlen;}
    const float scale=locator.scale;
    auto& m=mesh.transform;
    m={1.f,0.f,0.f,0.f, 0.f,1.f,0.f,0.f, 0.f,0.f,1.f,0.f, 0.f,0.f,0.f,1.f};
    m[0]=(1.f-2.f*(y*y+z*z))*scale;
    m[1]=(2.f*(x*y+w*z))*scale;
    m[2]=(2.f*(x*z-w*y))*scale;
    m[4]=(2.f*(x*y-w*z))*scale;
    m[5]=(1.f-2.f*(x*x+z*z))*scale;
    m[6]=(2.f*(y*z+w*x))*scale;
    m[8]=(2.f*(x*z+w*y))*scale;
    m[9]=(2.f*(y*z-w*x))*scale;
    m[10]=(1.f-2.f*(x*x+y*y))*scale;
    m[12]=locator.position[0];m[13]=locator.position[1];m[14]=locator.position[2];
}
bool extractStaticMeshPart(const StaticMesh& source,const std::string& partName,
                           StaticMesh& out,std::string* error){
    out.clear();
    const auto lower=[](std::string value){std::transform(value.begin(),value.end(),value.begin(),
        [](unsigned char c){return static_cast<char>(std::tolower(c));});return value;};
    const std::string wanted=lower(partName);
    const StaticMeshPart* selected=nullptr;
    for(const auto& part:source.parts)if(lower(part.name)==wanted){selected=&part;break;}
    if(!selected){fail(error,"Requested PMG part name was not found");return false;}
    const uint64_t pieceEnd=static_cast<uint64_t>(selected->firstPiece)+selected->pieceCount;
    if(pieceEnd>std::numeric_limits<uint32_t>::max()){fail(error,"Requested PMG part range overflows");return false;}
    std::vector<int32_t> remap(source.positions.size()/3u,-1);
    for(const auto& section:source.sections){
        if(section.pieceIndex<selected->firstPiece||section.pieceIndex>=pieceEnd)continue;
        if(section.firstIndex>source.indices.size()||section.indexCount>source.indices.size()-section.firstIndex){
            fail(error,"Requested PMG part contains an invalid section");return false;
        }
        const uint32_t first=static_cast<uint32_t>(out.indices.size());
        for(size_t n=0;n<section.indexCount;++n){
            const uint16_t old=source.indices[section.firstIndex+n];
            if(old>=remap.size()){fail(error,"Requested PMG part index exceeds vertex stream");return false;}
            if(remap[old]<0){
                if(out.positions.size()/3u>=65535u){fail(error,"Requested PMG part exceeds 16-bit index limit");return false;}
                const uint16_t next=static_cast<uint16_t>(out.positions.size()/3u);remap[old]=next;
                out.positions.insert(out.positions.end(),source.positions.begin()+static_cast<size_t>(old)*3u,source.positions.begin()+static_cast<size_t>(old+1u)*3u);
                out.normals.insert(out.normals.end(),source.normals.begin()+static_cast<size_t>(old)*3u,source.normals.begin()+static_cast<size_t>(old+1u)*3u);
                out.texcoords.insert(out.texcoords.end(),source.texcoords.begin()+static_cast<size_t>(old)*2u,source.texcoords.begin()+static_cast<size_t>(old+1u)*2u);
            }
            out.indices.push_back(static_cast<uint16_t>(remap[old]));
        }
        out.sections.push_back({first,section.indexCount,section.pieceIndex,section.materialIndex});
    }
    if(out.indices.empty()){fail(error,"Requested PMG part contains no supported triangles");out.clear();return false;}
    return true;
}

bool applyPartVisibility(StaticMesh& mesh,uint32_t componentPieceBase,
                         const std::vector<bool>& partVisibility,std::string* error){
    std::vector<const StaticMeshPart*> componentParts;
    for(const auto& part:mesh.parts)if(part.componentPieceBase==componentPieceBase)componentParts.push_back(&part);
    if(componentParts.size()!=partVisibility.size()){
        fail(error,"PMD variant part count does not match its PMG component part table");
        return false;
    }
    std::vector<std::pair<uint32_t,uint32_t>> hiddenRanges;
    for(size_t i=0;i<componentParts.size();++i){
        const auto& part=*componentParts[i];
        if(static_cast<uint64_t>(part.firstPiece)+part.pieceCount>std::numeric_limits<uint32_t>::max()){
            fail(error,"PMG part piece range overflows");
            return false;
        }
        if(!partVisibility[i]&&part.pieceCount)hiddenRanges.push_back({part.firstPiece,part.firstPiece+part.pieceCount});
    }
    if(hiddenRanges.empty())return true;
    std::vector<uint16_t> filteredIndices;
    std::vector<StaticMeshSection> filteredSections;
    filteredIndices.reserve(mesh.indices.size());filteredSections.reserve(mesh.sections.size());
    for(const auto& section:mesh.sections){
        if(section.firstIndex>mesh.indices.size()||section.indexCount>mesh.indices.size()-section.firstIndex){
            fail(error,"Showroom mesh contains an invalid section while applying PMD visibility");
            return false;
        }
        bool hidden=false;
        for(const auto& range:hiddenRanges)if(section.pieceIndex>=range.first&&section.pieceIndex<range.second){hidden=true;break;}
        if(hidden)continue;
        const uint32_t first=static_cast<uint32_t>(filteredIndices.size());
        filteredIndices.insert(filteredIndices.end(),mesh.indices.begin()+section.firstIndex,
                               mesh.indices.begin()+section.firstIndex+section.indexCount);
        filteredSections.push_back({first,section.indexCount,section.pieceIndex,section.materialIndex});
    }
    mesh.indices=std::move(filteredIndices);mesh.sections=std::move(filteredSections);
    return true;
}

bool appendStaticMesh(StaticMesh& destination, const StaticMesh& source, std::string* error) {
    const size_t destinationVertices = destination.positions.size() / 3;
    const size_t sourceVertices = source.positions.size() / 3;
    if (destination.positions.size() % 3 != 0 || source.positions.size() % 3 != 0 ||
        destination.normals.size() != destination.positions.size() ||
        source.normals.size() != source.positions.size() ||
        destination.texcoords.size() != destinationVertices * 2 ||
        source.texcoords.size() != sourceVertices * 2 ||
        destinationVertices + sourceVertices > 65535 ||
        destination.indices.size() > std::numeric_limits<uint32_t>::max() ||
        source.indices.size() > std::numeric_limits<uint32_t>::max() - destination.indices.size() ||
        destination.sections.size() > std::numeric_limits<uint32_t>::max() - source.sections.size()) {
        fail(error, "Cannot merge showroom PMG meshes: incompatible streams or index limit exceeded");
        return false;
    }

    // Validate every source reference before changing destination. A malformed
    // component must never leave a half-appended truck mesh behind.
    for (uint16_t index : source.indices) {
        if (index >= sourceVertices) {
            fail(error, "Cannot merge showroom PMG meshes: source index is outside its vertex stream");
            return false;
        }
    }
    const uint32_t indexBase = static_cast<uint32_t>(destination.indices.size());
    uint32_t pieceBase = 0, materialBase = 0;
    for (const auto& section : destination.sections) {
        if (section.firstIndex > destination.indices.size() ||
            section.indexCount > destination.indices.size() - section.firstIndex ||
            section.pieceIndex == std::numeric_limits<uint32_t>::max() ||
            section.materialIndex == std::numeric_limits<uint32_t>::max()) {
            fail(error, "Cannot merge showroom PMG meshes: destination contains an invalid section");
            return false;
        }
        pieceBase = std::max(pieceBase, section.pieceIndex + 1);
        materialBase = std::max(materialBase, section.materialIndex + 1);
    }
    for (const auto& section : source.sections) {
        if (section.firstIndex > source.indices.size() ||
            section.indexCount > source.indices.size() - section.firstIndex ||
            section.pieceIndex > std::numeric_limits<uint32_t>::max() - pieceBase ||
            section.materialIndex > std::numeric_limits<uint32_t>::max() - materialBase ||
            indexBase > std::numeric_limits<uint32_t>::max() - section.firstIndex) {
            fail(error, "Cannot merge showroom PMG meshes: invalid source section");
            return false;
        }
    }

    const uint32_t locatorBase=static_cast<uint32_t>(destination.locators.size());
    for(const auto& part:source.parts){
        if(part.firstPiece>std::numeric_limits<uint32_t>::max()-pieceBase||
           part.firstLocator>std::numeric_limits<uint32_t>::max()-locatorBase){
            fail(error,"Cannot merge PMG metadata: part reference overflows");return false;
        }
    }
    if(source.parts.size()>std::numeric_limits<uint32_t>::max()-destination.parts.size()||
       source.locators.size()>std::numeric_limits<uint32_t>::max()-destination.locators.size()||
       source.bones.size()>std::numeric_limits<uint32_t>::max()-destination.bones.size()){
        fail(error,"Cannot merge PMG metadata: metadata count overflows");return false;
    }

    // Reserve all streams only after validation, then append without further
    // capacity changes. The destination remains logically unchanged on reject.
    destination.positions.reserve(destination.positions.size() + source.positions.size());
    destination.normals.reserve(destination.normals.size() + source.normals.size());
    destination.texcoords.reserve(destination.texcoords.size() + source.texcoords.size());
    destination.indices.reserve(destination.indices.size() + source.indices.size());
    destination.sections.reserve(destination.sections.size() + source.sections.size());
    destination.parts.reserve(destination.parts.size()+source.parts.size());
    destination.locators.reserve(destination.locators.size()+source.locators.size());
    destination.bones.reserve(destination.bones.size()+source.bones.size());
    destination.positions.insert(destination.positions.end(), source.positions.begin(), source.positions.end());
    destination.normals.insert(destination.normals.end(), source.normals.begin(), source.normals.end());
    destination.texcoords.insert(destination.texcoords.end(), source.texcoords.begin(), source.texcoords.end());
    for (uint16_t index : source.indices)
        destination.indices.push_back(static_cast<uint16_t>(destinationVertices + index));
    for (const auto& section : source.sections) {
        destination.sections.push_back({indexBase + section.firstIndex, section.indexCount,
                                        pieceBase + section.pieceIndex, materialBase + section.materialIndex});
    }
    for(auto part:source.parts){
        part.firstPiece+=pieceBase;part.firstLocator+=locatorBase;part.componentPieceBase=pieceBase;
        destination.parts.push_back(std::move(part));
    }
    for(auto locator:source.locators){locator.componentPieceBase=pieceBase;destination.locators.push_back(std::move(locator));}
    destination.bones.insert(destination.bones.end(),source.bones.begin(),source.bones.end());
    return true;
}

} // namespace ets1
