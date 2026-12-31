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
 if(b.size()<8||b.size()>64u*1024u*1024u){fail(error,"PMD size is outside supported bounds");return false;}
 if(u32le(b,0)!=4u){fail(error,"Unsupported PMD version");return false;}
 PmdMaterialReferences parsed;parsed.version=4;size_t p=4;
 while(p<b.size()){
  if(b[p]!='/'){++p;continue;}const size_t start=p;
  while(p<b.size()&&b[p]!=0&&p-start<=4096)++p;
  if(p==b.size()||p-start>4096)continue;
  std::string candidate(reinterpret_cast<const char*>(b.data()+start),p-start);
  if(safePath(candidate,".mat"))parsed.materials.push_back(candidate);
  ++p;
 }
 { std::unordered_set<std::string> seen; std::vector<std::string> ordered; for (auto& item : parsed.materials) if (seen.insert(item).second) ordered.push_back(std::move(item)); parsed.materials=std::move(ordered); }
 if(parsed.materials.empty()){fail(error,"No supported .mat references found in PMD");return false;}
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
