#include "scs_model.h"
#include "scs_archive.h"
#include <algorithm>
#include <cstring>
#include <cstdio>
#include <limits>
#include <cmath>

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

bool appendPiece(const std::vector<uint8_t>& b, size_t piece,
                 bool v14, size_t vertexPool, size_t vertexPoolSize,
                 size_t indexPool, size_t indexPoolSize,
                 size_t geometryPool, size_t geometryPoolSize,
                 size_t uvPool, size_t uvPoolSize,
                 size_t trianglePool, size_t trianglePoolSize,
                 StaticMesh& mesh, std::string* error, uint32_t pieceIndex) {
    const size_t firstIndex = mesh.indices.size();
    const int32_t edges=i32(b,piece);
    const int32_t verts=i32(b,piece+4);
    if(edges<3 || edges%3!=0 || verts<3 || verts>1000000) return true;

    const int32_t uvWidth=i32(b,piece+12);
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
    if(pos<0 || boneIndex!=-1 || boneWeight!=-1 || boneCount>0) return true;
    if(uvWidth<0 || uvWidth>8) { fail(error,"PMG piece has an invalid UV stream count"); return false; }

    const size_t vertexCount=static_cast<size_t>(verts);
    const size_t oldVertexCount=mesh.positions.size()/3;
    if(oldVertexCount+vertexCount>65535) {
        fail(error,"PMG mesh exceeds the 16-bit OpenGL ES 2 index limit"); return false;
    }

    // PMG stores offsets for individual vertex streams. They are not an
    // interleaved record stride: each stream advances by its own element size.
    const size_t geometryBegin=v14?vertexPool:geometryPool;
    const size_t geometrySize=v14?vertexPoolSize:geometryPoolSize;
    const auto checkStream=[&](int32_t offset,size_t bytes,const char* message)->bool {
        if(offset==-1) return true;
        if(offset<0 || !range(static_cast<size_t>(offset),bytes,geometryBegin,geometrySize,b.size())) {
            fail(error,message); return false;
        }
        return true;
    };
    if(!checkStream(pos,vertexCount*12,"PMG position stream points outside its data pool") ||
       !checkStream(normal,vertexCount*12,"PMG normal stream points outside its data pool") ||
       !checkStream(tangent,vertexCount*16,"PMG tangent stream points outside its data pool") ||
       !checkStream(color,vertexCount*4,"PMG color stream points outside its data pool") ||
       !checkStream(factor,vertexCount*4,"PMG factor stream points outside its data pool")) return false;

    if(uv!=-1) {
        const size_t uvBegin=v14?vertexPool:uvPool;
        const size_t uvSize=v14?vertexPoolSize:uvPoolSize;
        const size_t uvBytes=vertexCount*static_cast<size_t>(uvWidth)*8;
        if(uvWidth==0 || !range(static_cast<size_t>(uv),uvBytes,uvBegin,uvSize,b.size())) {
            fail(error,"PMG texture-coordinate stream points outside its data pool"); return false;
        }
    }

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
        const size_t at=static_cast<size_t>(pos)+n*12;
        for(size_t k=0;k<3;k++) {
            const float value=f32(b,at+k*4);
            if(!std::isfinite(value)) {
                fail(error,"PMG position stream contains a non-finite value");
                return false;
            }
            mesh.positions.push_back(value);
        }
        if(normal!=-1) {
            const size_t na=static_cast<size_t>(normal)+n*12;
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
            const size_t ua=static_cast<size_t>(uv)+n*static_cast<size_t>(uvWidth)*8;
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
    if(added!=0) mesh.sections.push_back({static_cast<uint32_t>(firstIndex),static_cast<uint32_t>(added),pieceIndex});
    return true;
}
} // namespace

bool loadPmgStaticMesh(const ScsArchive& archive,const std::string& path,
                       StaticMesh& mesh,std::string* error) {
    mesh.clear();
    std::vector<uint8_t> b;
    if(!archive.readFile(path,b,error)) return false;
    if(b.size()<4) {fail(error,"PMG file is too small");return false;}
    const uint32_t version=u32(b,0);
    if(version==0x506d6714u) {
        if(b.size()<104) {fail(error,"PMG 0x14 header is truncated");return false;}
        const int32_t pieces=i32(b,4);
        const int32_t pieceOffset=i32(b,76);
        const int32_t vertexOffset=i32(b,88);
        const int32_t vertexSize=i32(b,92);
        const int32_t indexOffset=i32(b,96);
        const int32_t indexSize=i32(b,100);
        if(pieces<0||pieces>10000||pieceOffset<104||vertexOffset<0||vertexSize<0||
           indexOffset<0||indexSize<0||
           !range(static_cast<size_t>(pieceOffset),static_cast<size_t>(pieces)*100,0,b.size(),b.size())||
           !range(static_cast<size_t>(vertexOffset),static_cast<size_t>(vertexSize),0,b.size(),b.size())||
           !range(static_cast<size_t>(indexOffset),static_cast<size_t>(indexSize),0,b.size(),b.size())) {
            fail(error,"PMG 0x14 header contains invalid offsets or counts");return false;
        }
        for(int32_t i=0;i<pieces;i++) {
            if(!appendPiece(b,static_cast<size_t>(pieceOffset)+static_cast<size_t>(i)*100,true,
                static_cast<size_t>(vertexOffset),static_cast<size_t>(vertexSize),
                static_cast<size_t>(indexOffset),static_cast<size_t>(indexSize),
                0,0,0,0,0,0,mesh,error,static_cast<uint32_t>(i))) return false;
        }
    } else if(version==0x506d6711u || version==0x506d6713u) {
        if(b.size()<116) {fail(error,"PMG 0x11/0x13 header is truncated");return false;}
        const int32_t pieces=i32(b,4), pieceOffset=i32(b,72);
        const int32_t geometryOffset=i32(b,92), geometrySize=i32(b,96);
        const int32_t uvOffset=i32(b,100), uvSize=i32(b,104);
        const int32_t triangleOffset=i32(b,108), triangleSize=i32(b,112);
        if(pieces<0||pieces>10000||pieceOffset<116||geometryOffset<0||geometrySize<0||
           uvOffset<0||uvSize<0||triangleOffset<0||triangleSize<0||
           !range(static_cast<size_t>(pieceOffset),static_cast<size_t>(pieces)*104,0,b.size(),b.size())||
           !range(static_cast<size_t>(geometryOffset),static_cast<size_t>(geometrySize),0,b.size(),b.size())||
           !range(static_cast<size_t>(uvOffset),static_cast<size_t>(uvSize),0,b.size(),b.size())||
           !range(static_cast<size_t>(triangleOffset),static_cast<size_t>(triangleSize),0,b.size(),b.size())) {
            fail(error,"PMG 0x11/0x13 header contains invalid offsets or counts");return false;
        }
        for(int32_t i=0;i<pieces;i++) {
            if(!appendPiece(b,static_cast<size_t>(pieceOffset)+static_cast<size_t>(i)*104,false,
                0,0,0,0,static_cast<size_t>(geometryOffset),static_cast<size_t>(geometrySize),
                static_cast<size_t>(uvOffset),static_cast<size_t>(uvSize),
                static_cast<size_t>(triangleOffset),static_cast<size_t>(triangleSize),mesh,error,static_cast<uint32_t>(i))) return false;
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
    uint32_t pieceBase = 0;
    for (const auto& section : destination.sections) {
        if (section.firstIndex > destination.indices.size() ||
            section.indexCount > destination.indices.size() - section.firstIndex ||
            section.pieceIndex == std::numeric_limits<uint32_t>::max()) {
            fail(error, "Cannot merge showroom PMG meshes: destination contains an invalid section");
            return false;
        }
        pieceBase = std::max(pieceBase, section.pieceIndex + 1);
    }
    for (const auto& section : source.sections) {
        if (section.firstIndex > source.indices.size() ||
            section.indexCount > source.indices.size() - section.firstIndex ||
            section.pieceIndex > std::numeric_limits<uint32_t>::max() - pieceBase ||
            indexBase > std::numeric_limits<uint32_t>::max() - section.firstIndex) {
            fail(error, "Cannot merge showroom PMG meshes: invalid source section");
            return false;
        }
    }

    // Reserve all streams only after validation, then append without further
    // capacity changes. The destination remains logically unchanged on reject.
    destination.positions.reserve(destination.positions.size() + source.positions.size());
    destination.normals.reserve(destination.normals.size() + source.normals.size());
    destination.texcoords.reserve(destination.texcoords.size() + source.texcoords.size());
    destination.indices.reserve(destination.indices.size() + source.indices.size());
    destination.sections.reserve(destination.sections.size() + source.sections.size());
    destination.positions.insert(destination.positions.end(), source.positions.begin(), source.positions.end());
    destination.normals.insert(destination.normals.end(), source.normals.begin(), source.normals.end());
    destination.texcoords.insert(destination.texcoords.end(), source.texcoords.begin(), source.texcoords.end());
    for (uint16_t index : source.indices)
        destination.indices.push_back(static_cast<uint16_t>(destinationVertices + index));
    for (const auto& section : source.sections) {
        destination.sections.push_back({indexBase + section.firstIndex, section.indexCount,
                                        pieceBase + section.pieceIndex});
    }
    return true;
}

} // namespace ets1
