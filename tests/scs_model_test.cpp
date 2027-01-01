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
void put64(std::vector<uint8_t>& b,size_t p,uint64_t v){for(int i=0;i<8;i++)b[p+i]=static_cast<uint8_t>(v>>(i*8));}
uint64_t token38(const std::string& s){uint64_t value=0,multiplier=1;for(char c:s){uint64_t digit=c>='0'&&c<='9'?static_cast<uint64_t>(c-'0'+1):c>='a'&&c<='z'?static_cast<uint64_t>(c-'a'+11):c=='_'?37u:0u;value+=digit*multiplier;multiplier*=38u;}return value;}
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
 put32(model,p+84,0xffffffff);put32(model,p+88,240);put32(model,p+92,0xffffffff);put32(model,p+96,0xffffffff);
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
   // PMG 0x14 metadata fixture: one named part, one named locator and
   // interleaved position/normal streams with a hookup string.
   const size_t partAt=104, locatorAt=128, pieceAt=172, stringAt=272, vertexAt=278, indexAt=350;
   std::vector<uint8_t> metadataModel(indexAt+6,0);
   put32(metadataModel,0,0x506d6714);put32(metadataModel,4,1);put32(metadataModel,8,1);
   put32(metadataModel,20,1);put32(metadataModel,68,partAt);put32(metadataModel,72,locatorAt);
   put32(metadataModel,76,pieceAt);put32(metadataModel,80,stringAt);put32(metadataModel,84,6);
   put32(metadataModel,88,vertexAt);put32(metadataModel,92,72);put32(metadataModel,96,indexAt);put32(metadataModel,100,6);
   put64(metadataModel,partAt,token38("wheel"));put32(metadataModel,partAt+8,1);put32(metadataModel,partAt+12,0);
   put32(metadataModel,partAt+16,1);put32(metadataModel,partAt+20,0);
   put64(metadataModel,locatorAt,token38("wheel_left"));
   const float locatorValues[8]={-1.f,0.f,0.f,1.f,1.f,0.f,0.f,0.f};
   for(size_t i=0;i<8;i++){uint32_t bits=0;std::memcpy(&bits,&locatorValues[i],4);put32(metadataModel,locatorAt+8+i*4,bits);}
   put32(metadataModel,locatorAt+40,0);
   const char hookup[]="wheel";std::memcpy(metadataModel.data()+stringAt,hookup,sizeof(hookup));
   put32(metadataModel,pieceAt,3);put32(metadataModel,pieceAt+4,3);put32(metadataModel,pieceAt+12,0);put32(metadataModel,pieceAt+16,2);
   put32(metadataModel,pieceAt+64,vertexAt);put32(metadataModel,pieceAt+68,vertexAt+12);
   put32(metadataModel,pieceAt+72,0xffffffff);put32(metadataModel,pieceAt+76,0xffffffff);
   put32(metadataModel,pieceAt+80,0xffffffff);put32(metadataModel,pieceAt+84,0xffffffff);
   put32(metadataModel,pieceAt+88,indexAt);put32(metadataModel,pieceAt+92,0xffffffff);put32(metadataModel,pieceAt+96,0xffffffff);
   const float interleaved[18]={-1.f,0.f,0.f,0.f,0.f,1.f, 1.f,0.f,0.f,0.f,0.f,1.f, 0.f,1.f,0.f,0.f,0.f,1.f};
   for(size_t i=0;i<18;i++){uint32_t bits=0;std::memcpy(&bits,&interleaved[i],4);put32(metadataModel,vertexAt+i*4,bits);}
   put16(metadataModel,indexAt,0);put16(metadataModel,indexAt+2,1);put16(metadataModel,indexAt+4,2);
   const auto metadataZip=makeArchive(metadataModel);
   char metadataPath[]="/tmp/ets1_pmg_metadata_test_XXXXXX";
   const int metadataFd=mkstemp(metadataPath);
   if(metadataFd<0)ok=false;
   else{
     close(metadataFd);
     {std::ofstream out(metadataPath,std::ios::binary);out.write(reinterpret_cast<const char*>(metadataZip.data()),static_cast<std::streamsize>(metadataZip.size()));}
     ets1::ScsArchive metadataArchive;ets1::StaticMesh metadataMesh;std::string metadataError;
     ok=metadataArchive.open(metadataPath,&metadataError)&&
        ets1::loadPmgStaticMesh(metadataArchive,"vehicle/test/model.pmg",metadataMesh,&metadataError)&&
        metadataMesh.formatVersion==0x506d6714u&&metadataMesh.positions.size()==9&&metadataMesh.normals.size()==9&&metadataMesh.normals[5]==1.f&&
        metadataMesh.sections.size()==1&&metadataMesh.sections[0].materialIndex==2&&
        metadataMesh.parts.size()==1&&metadataMesh.parts[0].name=="wheel"&&metadataMesh.parts[0].pieceCount==1&&
        metadataMesh.locators.size()==1&&metadataMesh.locators[0].name=="wheel_left"&&
        metadataMesh.locators[0].hookup=="wheel"&&metadataMesh.locators[0].position[0]==-1.f&&
        metadataMesh.locators[0].rotation[0]==1.f;
     if(ok){
       ets1::StaticMesh transformed;
       ets1::setMeshTransformFromLocator(transformed,metadataMesh.locators[0]);
       ok=transformed.transform[0]==1.f&&transformed.transform[5]==1.f&&
          transformed.transform[10]==1.f&&transformed.transform[12]==-1.f&&
          transformed.transform[13]==0.f&&transformed.transform[14]==0.f;
     }
     if(!ok)error=metadataError;
     metadataArchive.close();std::remove(metadataPath);
   }
 }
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
   // PMG 0x11 uses 96-byte piece descriptors and separate planar pools.
   std::vector<uint8_t> legacyModel(610,0);
   put32(legacyModel,0,0x506d6711u);put32(legacyModel,4,2);put32(legacyModel,8,1);put32(legacyModel,16,1);
   const size_t lpart=116,llocator=140,lp=184,lstrings=376,lgeometry=382,luvpool=526,ltriangles=598;
   put32(legacyModel,64,lpart);put32(legacyModel,68,llocator);put32(legacyModel,72,lp);
   put32(legacyModel,76,lstrings);put32(legacyModel,80,6);
   put32(legacyModel,92,lgeometry);put32(legacyModel,96,144);
   put32(legacyModel,100,luvpool);put32(legacyModel,104,72);
   put32(legacyModel,108,ltriangles);put32(legacyModel,112,12);
   put64(legacyModel,lpart,token38("wheel"));put32(legacyModel,lpart+8,2);put32(legacyModel,lpart+12,0);
   put32(legacyModel,lpart+16,1);put32(legacyModel,lpart+20,0);
   put64(legacyModel,llocator,token38("wheel_f_0_0"));
   const float legacyLocator[8]={-1.f,0.f,0.f,1.f,1.f,0.f,0.f,0.f};
   for(size_t i=0;i<8;i++){uint32_t bits=0;std::memcpy(&bits,&legacyLocator[i],4);put32(legacyModel,llocator+8+i*4,bits);}
   put32(legacyModel,llocator+40,0);
   const char legacyHookup[]="wheel";std::memcpy(legacyModel.data()+lstrings,legacyHookup,sizeof(legacyHookup));
   for(size_t piece=0;piece<2;piece++){
     const size_t p=lp+piece*96u,vertexBase=lgeometry+piece*72u,uvBase=luvpool+piece*36u,indexBase=ltriangles+piece*6u;
     put32(legacyModel,p,3);put32(legacyModel,p+4,3);put32(legacyModel,p+12,0);
     put32(legacyModel,p+56,vertexBase);put32(legacyModel,p+60,vertexBase+36u);
     put32(legacyModel,p+64,uvBase);put32(legacyModel,p+68,uvBase+24u);
     put32(legacyModel,p+72,0xffffffff);put32(legacyModel,p+76,0xffffffff);
     put32(legacyModel,p+80,indexBase);put32(legacyModel,p+84,0xffffffff);
     put32(legacyModel,p+88,0xffffffff);put32(legacyModel,p+92,0xffffffff);
     const float lv[9]={-1.f,0.f,0.f,1.f,0.f,0.f,0.f,1.f,0.f};
     const float ln[9]={0.f,0.f,1.f,0.f,0.f,1.f,0.f,0.f,1.f};
     const float luv[6]={0.f,0.f,1.f,0.f,0.5f,1.f};
     for(size_t i=0;i<9;i++){
       uint32_t bits=0;std::memcpy(&bits,&lv[i],4);put32(legacyModel,vertexBase+i*4,bits);
       std::memcpy(&bits,&ln[i],4);put32(legacyModel,vertexBase+36u+i*4,bits);
     }
     for(size_t i=0;i<6;i++){uint32_t bits=0;std::memcpy(&bits,&luv[i],4);put32(legacyModel,uvBase+i*4,bits);}
     put16(legacyModel,indexBase,0);put16(legacyModel,indexBase+2,1);put16(legacyModel,indexBase+4,2);
   }
   const auto legacyZip=makeArchive(legacyModel);
   char legacyPath[]="/tmp/ets1_pmg_legacy_test_XXXXXX";
   const int legacyFd=mkstemp(legacyPath);
   if(legacyFd<0) ok=false;
   else {
     close(legacyFd);
     {std::ofstream out(legacyPath,std::ios::binary);out.write(reinterpret_cast<const char*>(legacyZip.data()),static_cast<std::streamsize>(legacyZip.size()));}
     ets1::ScsArchive legacyArchive;ets1::StaticMesh legacyMesh;
     ok=legacyArchive.open(legacyPath,&error)&&
        ets1::loadPmgStaticMesh(legacyArchive,"vehicle/test/model.pmg",legacyMesh,&error)&&
        legacyMesh.formatVersion==0x506d6711u&&legacyMesh.positions.size()==18&&
        legacyMesh.indices.size()==6&&legacyMesh.texcoords.size()==12&&
        legacyMesh.texcoords[2]==1.f&&legacyMesh.texcoords[5]==1.f&&
        legacyMesh.sections.size()==2&&legacyMesh.sections[0].pieceIndex==0&&
        legacyMesh.sections[1].pieceIndex==1&&legacyMesh.sections[0].materialIndex==0&&
        legacyMesh.parts.size()==1&&legacyMesh.parts[0].name=="wheel"&&
        legacyMesh.parts[0].pieceCount==2&&legacyMesh.locators.size()==1&&
        legacyMesh.locators[0].name=="wheel_f_0_0"&&legacyMesh.locators[0].hookup=="wheel";
     legacyArchive.close();std::remove(legacyPath);
   }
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
 if(ok) {
   ets1::StaticMesh visibilityMesh;
   visibilityMesh.positions={0,0,0,1,0,0,0,1,0, 2,0,0,3,0,0,2,1,0};
   visibilityMesh.normals={0,0,1,0,0,1,0,0,1, 0,0,1,0,0,1,0,0,1};
   visibilityMesh.texcoords={0,0,1,0,0,1, 0,0,1,0,0,1};
   visibilityMesh.indices={0,1,2,3,4,5};
   visibilityMesh.sections={{0,3,0},{3,3,1}};
   visibilityMesh.parts={{"cab",0,1,0,0,0},{"chassis",1,1,0,0,0}};
   ok=ets1::applyPartVisibility(visibilityMesh,0,std::vector<bool>{false,true},&error)&&
      visibilityMesh.sections.size()==1&&visibilityMesh.sections[0].pieceIndex==1&&
      visibilityMesh.indices.size()==3&&visibilityMesh.indices[0]==3;
   if(ok){
     ets1::StaticMesh extracted;
     ok=ets1::extractStaticMeshPart(visibilityMesh,"chassis",extracted,&error)&&
        extracted.positions.size()==9&&extracted.indices.size()==3&&
        extracted.sections.size()==1&&extracted.sections[0].pieceIndex==1;
   }
 }
 if(!ok)std::cerr<<"PMG parser test failed: "<<error<<'\n';
 else std::cout<<"PMG 0x14 and legacy 0x11 static geometry tests passed\n";
 return ok?0:1;
}
