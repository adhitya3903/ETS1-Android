#include "scs_material.h"
#include <algorithm>
#include <cctype>
#include <unordered_set>
namespace ets1 { namespace {
void fail(std::string* e,const char* m){if(e)*e=m;}
uint32_t u32le(const std::vector<uint8_t>& b,size_t p){return uint32_t(b[p])|(uint32_t(b[p+1])<<8)|(uint32_t(b[p+2])<<16)|(uint32_t(b[p+3])<<24);}
std::string lower(std::string s){std::transform(s.begin(),s.end(),s.begin(),[](unsigned char c){return char(std::tolower(c));});return s;}
bool safePath(const std::string& p,const char* ext){if(p.empty()||p.size()>4096||p.find('\0')!=std::string::npos||p.find("..")!=std::string::npos)return false;const auto l=lower(p);const std::string e(ext);return l.size()>=e.size()&&l.compare(l.size()-e.size(),e.size(),e)==0;}
}
bool parsePmdMaterialReferences(const std::vector<uint8_t>& b,PmdMaterialReferences& out,std::string* error){
 if(b.size()<4||b.size()>64u*1024u*1024u){fail(error,"PMD size is outside supported bounds");return false;}
 if(u32le(b,0)!=4u){fail(error,"Unsupported PMD version");return false;}
 PmdMaterialReferences parsed; parsed.version=4;
 // PMD v4 descriptors seen in the field may use different layouts. First try
 // the offset-table interpretation only when its bounds are self-consistent.
 if(b.size()>=64){
  const uint32_t materialCount=u32le(b,4);
  const uint32_t tableOffset=u32le(b,56);
  const uint32_t dataOffset=u32le(b,60);
  if(materialCount>0&&materialCount<=4096&&tableOffset>=64&&dataOffset>=tableOffset&&
     static_cast<uint64_t>(tableOffset)+static_cast<uint64_t>(materialCount)*4u<=dataOffset&&dataOffset<=b.size()){
   parsed.descriptorCount=materialCount; parsed.materialTableOffset=tableOffset; parsed.materialDataOffset=dataOffset;
   for(size_t i=0;i<parsed.headerFields.size();++i) parsed.headerFields[i]=u32le(b,8+i*4);
   std::unordered_set<std::string> seen;
   for(uint32_t i=0;i<materialCount;++i){
    const uint32_t offset=u32le(b,static_cast<size_t>(tableOffset)+static_cast<size_t>(i)*4u);
    if(offset<dataOffset||offset>=b.size()) { parsed.materials.clear(); break; }
    size_t finish=offset;
    while(finish<b.size()&&b[finish]!=0&&finish-offset<=4096)++finish;
    if(finish==b.size()||finish-offset>4096) { parsed.materials.clear(); break; }
    std::string path(reinterpret_cast<const char*>(b.data()+offset),finish-offset);
    if(!safePath(path,".mat")) { parsed.materials.clear(); break; }
    if(seen.insert(lower(path)).second) parsed.materials.push_back(std::move(path));
   }
   if(parsed.materials.empty()) parsed.descriptorCount=0;
  }
 }
 // Compatibility fallback for compact/legacy v4 descriptors: collect bounded
 // NUL-terminated MAT references without pretending they form a decoded node table.
 if(parsed.materials.empty()){
  std::unordered_set<std::string> seen;
  for(size_t p=4;p<b.size();){
   while(p<b.size()&&(b[p]==0||b[p]<0x20||b[p]>0x7e))++p;
   const size_t begin=p;
   while(p<b.size()&&b[p]>=0x20&&b[p]<=0x7e)++p;
   if(p>begin&&p-begin<=4096){
    std::string token(reinterpret_cast<const char*>(b.data()+begin),p-begin);
    if(safePath(token,".mat")&&seen.insert(lower(token)).second) parsed.materials.push_back(std::move(token));
   }
   if(p==begin)++p;
  }
 }
 if(parsed.materials.empty()){fail(error,"PMD contains no safe MAT references");return false;}
 if(parsed.descriptorCount==0) parsed.descriptorCount=static_cast<uint32_t>(parsed.materials.size());
 out=std::move(parsed);return true;
}
bool parseMatTextureReferences(const std::vector<uint8_t>& b,std::vector<std::string>& out,std::string* error){
 if(b.empty()||b.size()>4u*1024u*1024u){fail(error,"MAT size is outside supported bounds");return false;}
 std::vector<std::string> parsed;
 // MAT files can contain binary metadata around printable asset paths. Scan
 // bounded printable tokens rather than requiring a quoted text-only layout.
 size_t p=0;
 while(p<b.size()){
  while(p<b.size() && (b[p]<0x21 || b[p]>0x7e)) ++p;
  const size_t start=p;
  while(p<b.size() && b[p]>=0x21 && b[p]<=0x7e && b[p]!='"' && b[p]!='\'' &&
        b[p]!='{' && b[p]!='}' && b[p]!=',' && b[p]!=';') ++p;
  if(p>start && p-start<=4096){
   std::string token(reinterpret_cast<const char*>(b.data()+start),p-start);
   const std::string tokenLower=lower(token);
   const size_t suffix=tokenLower.find(".tobj");
   if(suffix!=std::string::npos){
    const size_t firstSlash=token.find_first_of("/\\");
    if(firstSlash!=std::string::npos){
     const size_t pathEnd=suffix+5;
     if(firstSlash<pathEnd){
      std::string candidate=token.substr(firstSlash,pathEnd-firstSlash);
      if(safePath(candidate,".tobj")) parsed.push_back(std::move(candidate));
     }
    }
   }
  } else if(p==start) ++p;
 }
 { std::unordered_set<std::string> seen; std::vector<std::string> ordered; for (auto& item : parsed) if (seen.insert(lower(item)).second) ordered.push_back(std::move(item)); parsed=std::move(ordered); }
 if(parsed.empty()){fail(error,"No safe .tobj path strings found in MAT");return false;}
 out=std::move(parsed);return true;
}
bool parseTobjTexturePath(const std::vector<uint8_t>& b,std::string& path,std::string* error){
 constexpr size_t pathOffset=48;
 if(b.size()<pathOffset||b.size()>1024u*1024u){fail(error,"TOBJ size is outside supported bounds");return false;}
 if(u32le(b,0)!=0x70B10A01u){fail(error,"Unsupported TOBJ signature");return false;}
 const uint32_t n=u32le(b,44);
 if(n==0||n>4096||pathOffset+n>b.size()){fail(error,"Invalid TOBJ texture path length");return false;}
 std::string candidate(reinterpret_cast<const char*>(b.data()+pathOffset),n);
 if(!safePath(candidate,".dds")){fail(error,"TOBJ texture path is not a safe DDS asset path");return false;}
 path=std::move(candidate);return true;
}
} // namespace ets1
