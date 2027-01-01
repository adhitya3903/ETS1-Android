#include <cstring>
#include <zlib.h>
#include "scs_model.h"
#include "scs_archive.h"
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
#include <unistd.h>
namespace {
void put16(std::vector<uint8_t>& b,size_t p,uint16_t v){b[p]=v&255;b[p+1]=(v>>8)&255;}
void put32(std::vector<uint8_t>& b,size_t p,uint32_t v){for(int i=0;i<4;i++)b[p+i]=(v>>(i*8))&255;}
void append16(std::vector<uint8_t>& b,uint16_t v){b.push_back(v&255);b.push_back((v>>8)&255);}
void append32(std::vector<uint8_t>& b,uint32_t v){for(int i=0;i<4;i++)b.push_back((v>>(i*8))&255);}
std::vector<uint8_t> makeArchive(const std::vector<uint8_t>& model){
 const std::string name="vehicle/test/model.pmg";std::vector<uint8_t> z;
 const uint32_t crc=crc32(0,reinterpret_cast<const Bytef*>(model.data()),model.size());
 append32(z,0x04034b50);append16(z,20);append16(z,0);append16(z,0);append16(z,0);append16(z,0);
 append32(z,crc);append32(z,model.size());append32(z,model.size());append16(z,name.size());append16(z,0);
 z.insert(z.end(),name.begin(),name.end());z.insert(z.end(),model.begin(),model.end());
 const uint32_t cd=static_cast<uint32_t>(z.size());
 append32(z,0x02014b50);append16(z,20);append16(z,20);append16(z,0);append16(z,0);
 append16(z,0);append16(z,0);append32(z,crc);append32(z,model.size());append32(z,model.size());
 append16(z,name.size());append16(z,0);append16(z,0);append16(z,0);append16(z,0);append32(z,0);append32(z,0);
 z.insert(z.end(),name.begin(),name.end());
 const uint32_t csize=static_cast<uint32_t>(z.size())-cd;
 append32(z,0x06054b50);append16(z,0);append16(z,0);append16(z,1);append16(z,1);
 append32(z,csize);append32(z,cd);append16(z,0);return z;
}
}
int main(){
 std::vector<uint8_t> model(246,0);
 put32(model,0,0x506d6714);put32(model,4,1);put32(model,76,104);
 put32(model,88,204);put32(model,92,36);put32(model,96,240);put32(model,100,6);
 const size_t p=104;put32(model,p,3);put32(model,p+4,3);
 put32(model,p+60,0xffffffff);put32(model,p+64,204);
 put32(model,p+68,0xffffffff);put32(model,p+72,0xffffffff);
 put32(model,p+76,0xffffffff);put32(model,p+80,0xffffffff);
 put32(model,p+84,0xffffffff);put32(model,p+88,240);
 put32(model,p+92,0xffffffff);put32(model,p+96,0xffffffff);
 const float v[9]={-1.f,0.f,0.f,1.f,0.f,0.f,0.f,1.f,0.f};
 for(size_t i=0;i<9;i++){uint32_t bits=0;std::memcpy(&bits,&v[i],4);put32(model,204+i*4,bits);}
 put16(model,240,0);put16(model,242,1);put16(model,244,2);
 const auto zip=makeArchive(model);char path[]="/tmp/ets1_pmg_test_XXXXXX";
 const int fd=mkstemp(path);if(fd<0)return 1;close(fd);
 {std::ofstream out(path,std::ios::binary);out.write(reinterpret_cast<const char*>(zip.data()),static_cast<std::streamsize>(zip.size()));}
 ets1::ScsArchive archive;std::string error;ets1::StaticMesh mesh;
 bool ok=archive.open(path,&error)&&ets1::loadPmgStaticMesh(archive,"vehicle/test/model.pmg",mesh,&error);
 ok=ok&&mesh.positions.size()==9&&mesh.indices.size()==3&&mesh.indices[2]==2&&mesh.positions[3]==1.f&&mesh.sections.size()==1&&mesh.sections[0].firstIndex==0&&mesh.sections[0].indexCount==3&&mesh.sections[0].pieceIndex==0;
 archive.close();std::remove(path);
 if(ok) {
   // Reject NaN coordinates before they can poison showroom bounds or GPU buffers.
   std::vector<uint8_t> invalidModel=model;
   put32(invalidModel,204,0x7fc00000u);
   const auto invalidZip=makeArchive(invalidModel);
   char invalidPath[]="/tmp/ets1_pmg_invalid_test_XXXXXX";
   const int invalidFd=mkstemp(invalidPath);
   if(invalidFd<0) ok=false;
   else {
     close(invalidFd);
     {std::ofstream out(invalidPath,std::ios::binary);out.write(reinterpret_cast<const char*>(invalidZip.data()),static_cast<std::streamsize>(invalidZip.size()));}
     ets1::ScsArchive invalidArchive;
     ets1::StaticMesh invalidMesh;
     std::string invalidError;
     const bool invalidLoaded=invalidArchive.open(invalidPath,&invalidError)&&
        ets1::loadPmgStaticMesh(invalidArchive,"vehicle/test/model.pmg",invalidMesh,&invalidError);
     ok=!invalidLoaded&&invalidError.find("non-finite")!=std::string::npos;
     invalidArchive.close();
     std::remove(invalidPath);
   }
 }
 if(ok) {
   // Build a separate legacy-layout fixture: its 116-byte header and
   // 104-byte piece descriptor place geometry after the descriptor table.
   std::vector<uint8_t> legacyModel(286,0);
   put32(legacyModel,0,0x506d6711u);
   put32(legacyModel,4,1);
   put32(legacyModel,72,116);
   put32(legacyModel,92,220); put32(legacyModel,96,36);
   put32(legacyModel,100,256); put32(legacyModel,104,24);
   put32(legacyModel,108,280); put32(legacyModel,112,6);
   const size_t lp=116;
   put32(legacyModel,lp,3); put32(legacyModel,lp+4,3); put32(legacyModel,lp+12,1);
   put32(legacyModel,lp+60,0xffffffff); put32(legacyModel,lp+64,220);
   put32(legacyModel,lp+68,0xffffffff); put32(legacyModel,lp+72,256);
   put32(legacyModel,lp+76,0xffffffff); put32(legacyModel,lp+80,0xffffffff);
   put32(legacyModel,lp+84,0xffffffff); put32(legacyModel,lp+88,280);
   put32(legacyModel,lp+92,0xffffffff); put32(legacyModel,lp+96,0xffffffff);
   const float lv[9]={-1.f,0.f,0.f,1.f,0.f,0.f,0.f,1.f,0.f};
   for(size_t i=0;i<9;i++){uint32_t bits=0;std::memcpy(&bits,&lv[i],4);put32(legacyModel,220+i*4,bits);}
   const float luv[6]={0.f,0.f,1.f,0.f,0.5f,1.f};
   for(size_t i=0;i<6;i++){uint32_t bits=0;std::memcpy(&bits,&luv[i],4);put32(legacyModel,256+i*4,bits);}
   put16(legacyModel,280,0); put16(legacyModel,282,1); put16(legacyModel,284,2);
   const auto legacyZip=makeArchive(legacyModel);
   char legacyPath[]="/tmp/ets1_pmg_legacy_test_XXXXXX";
   const int legacyFd=mkstemp(legacyPath);
   if(legacyFd<0) ok=false;
   else {
     close(legacyFd);
     {std::ofstream out(legacyPath,std::ios::binary);out.write(reinterpret_cast<const char*>(legacyZip.data()),static_cast<std::streamsize>(legacyZip.size()));}
     ets1::ScsArchive legacyArchive;
     ets1::StaticMesh legacyMesh;
     ok=legacyArchive.open(legacyPath,&error)&&
        ets1::loadPmgStaticMesh(legacyArchive,"vehicle/test/model.pmg",legacyMesh,&error)&&
        legacyMesh.positions.size()==9&&legacyMesh.indices.size()==3&&legacyMesh.texcoords.size()==6&&legacyMesh.texcoords[2]==1.f&&legacyMesh.texcoords[5]==1.f&&legacyMesh.sections.size()==1;
     legacyArchive.close();
     std::remove(legacyPath);
   }
 }
 if(ok) {
   // Mesh merging must reject invalid component indices/sections atomically.
   ets1::StaticMesh destination, source;
   destination.positions={0.f,0.f,0.f};
   destination.normals={0.f,0.f,1.f};
   destination.texcoords={0.f,0.f};
   destination.indices={0};
   destination.sections.push_back({0,1,0});
   source.positions={1.f,0.f,0.f};
   source.normals={0.f,0.f,1.f};
   source.texcoords={1.f,0.f};
   source.indices={1};
   source.sections.push_back({0,1,0});
   const bool rejected=!ets1::appendStaticMesh(destination,source,&error);
   ok=rejected && destination.positions.size()==3 && destination.indices.size()==1 &&
      destination.sections.size()==1;
   if(ok) {
     source.indices[0]=0;
     source.sections[0].firstIndex=2;
     const bool badSectionRejected=!ets1::appendStaticMesh(destination,source,&error);
     ok=badSectionRejected && destination.positions.size()==3 &&
        destination.indices.size()==1 && destination.sections.size()==1;
   }
   if(ok) {
     source.sections[0].firstIndex=0;
     ok=ets1::appendStaticMesh(destination,source,&error) &&
        destination.positions.size()==6 && destination.indices.size()==2 &&
        destination.indices[1]==1 && destination.sections.size()==2 &&
        destination.sections[1].firstIndex==1 && destination.sections[1].pieceIndex==1;
   }
 }
 if(!ok)std::cerr<<"PMG parser test failed: "<<error<<'\n';
 else std::cout<<"PMG 0x14 and legacy 0x11 static geometry tests passed\n";
 return ok?0:1;
}
