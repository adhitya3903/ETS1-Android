#include "scs_material.h"
#include <algorithm>
#include <cctype>
#include <cstring>
#include <unordered_set>
namespace ets1 { namespace {
void fail(std::string* e,const char* m){if(e)*e=m;}
uint32_t u32le(const std::vector<uint8_t>& b,size_t p){return uint32_t(b[p])|(uint32_t(b[p+1])<<8)|(uint32_t(b[p+2])<<16)|(uint32_t(b[p+3])<<24);}
int32_t i32le(const std::vector<uint8_t>& b,size_t p){return static_cast<int32_t>(u32le(b,p));}
std::string lower(std::string s){std::transform(s.begin(),s.end(),s.begin(),[](unsigned char c){return char(std::tolower(c));});return s;}
bool safePath(const std::string& p,const char* ext){if(p.empty()||p.size()>4096||p.find('\0')!=std::string::npos||p.find("..")!=std::string::npos)return false;const auto l=lower(p);const std::string e(ext);return l.size()>=e.size()&&l.compare(l.size()-e.size(),e.size(),e)==0;}
}
bool parsePmdMaterialReferences(const std::vector<uint8_t>& b,PmdMaterialReferences& out,std::string* error){
 constexpr size_t headerSize=64;
 if(b.size()<headerSize||b.size()>64u*1024u*1024u){fail(error,"PMD size is outside supported bounds");return false;}
 if(u32le(b,0)!=4u){fail(error,"Unsupported PMD version");return false;}
 // PMD v4 header layout verified against ConverterPIX's packed pmd_header_t:
 // +04 material count, +08 look count, +12 piece count, +16 variant count,
 // +20 part count, +24 attribute count, +28 attribute-value stride,
 // +32 material string-pool size, then six absolute section offsets at +36..+60.
 const uint32_t materialCount=u32le(b,4), lookCount=u32le(b,8),
   pieceCount=u32le(b,12), variantCount=u32le(b,16), partCount=u32le(b,20),
   attribCount=u32le(b,24), attribValueStride=u32le(b,28),
   materialBlockSize=u32le(b,32), lookOffset=u32le(b,36),
   variantOffset=u32le(b,40), partAttribOffset=u32le(b,44),
   attribValueOffset=u32le(b,48), attribOffset=u32le(b,52),
   materialOffset=u32le(b,56), materialDataOffset=u32le(b,60);
 (void)pieceCount;
 if(materialCount>4096||lookCount>4096||variantCount>4096||partCount>4096||attribCount>65536||
    static_cast<uint64_t>(materialCount)*lookCount>65536u||
    attribValueStride>16u*1024u*1024u||materialBlockSize>16u*1024u*1024u){
  fail(error,"PMD v4 header counts exceed supported limits");return false;
 }
 const auto section=[&](uint32_t off,uint64_t bytes)->bool{
  return bytes==0 ? (off==0 || (off>=headerSize&&off<=b.size())) :
    (off>=headerSize&&static_cast<uint64_t>(off)+bytes<=b.size());
 };
 const uint64_t lookBytes=static_cast<uint64_t>(lookCount)*8u;
 const uint64_t variantBytes=static_cast<uint64_t>(variantCount)*8u;
 const uint64_t partAttribBytes=static_cast<uint64_t>(partCount)*8u;
 const uint64_t attribBytes=static_cast<uint64_t>(attribCount)*16u;
 const uint64_t attribValueBytes=static_cast<uint64_t>(variantCount)*attribValueStride;
 const uint64_t materialTableCount=static_cast<uint64_t>(lookCount)*materialCount;
 const uint64_t materialTableBytes=materialTableCount*4u;
 if(!section(lookOffset,lookBytes)||!section(variantOffset,variantBytes)||
    !section(partAttribOffset,partAttribBytes)||!section(attribValueOffset,attribValueBytes)||
    !section(attribOffset,attribBytes)||!section(materialOffset,materialTableBytes)||
    !section(materialDataOffset,materialBlockSize)){
  fail(error,"PMD v4 section offsets or sizes are invalid");return false;
 }
 if(materialCount==0||lookCount==0||materialTableCount==0||materialBlockSize==0){
  fail(error,"PMD v4 contains no material look table");return false;
 }
 PmdMaterialReferences parsed;
 parsed.version=4; parsed.lookCount=lookCount; parsed.variantCount=variantCount;
 parsed.partCount=partCount; parsed.materialsPerLook=materialCount;
 parsed.descriptorCount=static_cast<uint32_t>(materialTableCount);
 parsed.materialTableOffset=materialOffset; parsed.materialDataOffset=materialDataOffset;
 const uint32_t fields[12]={lookCount,pieceCount,variantCount,partCount,attribCount,
   attribValueStride,materialBlockSize,lookOffset,variantOffset,partAttribOffset,attribValueOffset,attribOffset};
 for(size_t i=0;i<12;++i) parsed.headerFields[i]=fields[i];
 const auto readToken=[&](size_t at)->std::string{
  uint64_t value=static_cast<uint64_t>(u32le(b,at))|
    (static_cast<uint64_t>(u32le(b,at+4))<<32);
  static const char alphabet[]="\0" "0123456789" "abcdefghijklmnopqrstuvwxyz" "_";
  std::string name;
  while(value){
   const uint64_t digit=value%38u;
   if(digit>=38u)return {};
   name.push_back(alphabet[digit]);
   value/=38u;
  }
  return name;
 };
 for(uint32_t i=0;i<lookCount;++i) parsed.lookNames.push_back(readToken(static_cast<size_t>(lookOffset)+i*8u));
 for(uint32_t i=0;i<variantCount;++i) parsed.variantNames.push_back(readToken(static_cast<size_t>(variantOffset)+i*8u));
 // Part attribute links and definitions are parallel PMD v4 tables. Each
 // definition's value offset is relative to one variant's fixed-size value row.
 struct AttributeDef { std::string name; uint32_t type; uint32_t offset; };
 std::vector<AttributeDef> definitions;
 definitions.reserve(attribCount);
 for(uint32_t i=0;i<attribCount;++i){
  const size_t at=static_cast<size_t>(attribOffset)+static_cast<size_t>(i)*16u;
  const int32_t type=i32le(b,at+8u),valueOffset=i32le(b,at+12u);
  if(type<0||valueOffset<0||(variantCount&&static_cast<uint64_t>(valueOffset)+4u>attribValueStride)){
   fail(error,"PMD attribute definition has an invalid type or value offset");return false;
  }
  definitions.push_back({readToken(at),static_cast<uint32_t>(type),static_cast<uint32_t>(valueOffset)});
 }
 std::vector<std::pair<uint32_t,uint32_t>> partLinks;
 partLinks.reserve(partCount);
 for(uint32_t i=0;i<partCount;++i){
  const size_t at=static_cast<size_t>(partAttribOffset)+static_cast<size_t>(i)*8u;
  const int32_t from=i32le(b,at),to=i32le(b,at+4u);
  if(from<0||to<from||static_cast<uint32_t>(to)>attribCount){
   fail(error,"PMD part attribute link range is invalid");return false;
  }
  partLinks.push_back({static_cast<uint32_t>(from),static_cast<uint32_t>(to)});
 }
 parsed.variants.resize(variantCount);
 for(uint32_t variant=0;variant<variantCount;++variant){
  auto& decoded=parsed.variants[variant];decoded.name=parsed.variantNames[variant];
  decoded.parts.resize(partCount);
  for(uint32_t part=0;part<partCount;++part){
   auto& decodedPart=decoded.parts[part];
   for(uint32_t attribute=partLinks[part].first;attribute<partLinks[part].second;++attribute){
    const auto& def=definitions[attribute];
    const size_t valueAt=static_cast<size_t>(attribValueOffset)+
      static_cast<size_t>(variant)*attribValueStride+def.offset;
    const uint32_t bits=u32le(b,valueAt);
    PmdPartAttribute value;value.name=def.name;value.type=def.type;value.valueBits=bits;
    value.intValue=static_cast<int32_t>(bits);std::memcpy(&value.floatValue,&bits,sizeof(bits));
    if(value.name=="visible"&&value.type==0u)decodedPart.visible=(value.intValue!=0);
    decodedPart.attributes.push_back(std::move(value));
   }
  }
 }
 parsed.materialsByLook.resize(lookCount);
 std::unordered_set<std::string> allSeen;
 const uint64_t materialPoolEnd=static_cast<uint64_t>(materialDataOffset)+materialBlockSize;
 for(uint32_t look=0;look<lookCount;++look){
  auto& lookMaterials=parsed.materialsByLook[look];
  for(uint32_t material=0;material<materialCount;++material){
   const size_t tableAt=static_cast<size_t>(materialOffset)+(static_cast<size_t>(look)*materialCount+material)*4u;
   const uint32_t pathOffset=u32le(b,tableAt);
   if(pathOffset<materialDataOffset||pathOffset>=materialPoolEnd){
    fail(error,"PMD material path offset is outside its declared string pool");return false;
   }
   size_t finish=pathOffset;
   while(finish<materialPoolEnd&&b[finish]!=0&&finish-pathOffset<=4096)++finish;
   if(finish>=materialPoolEnd||finish-pathOffset>4096){
    fail(error,"PMD material path is not terminated inside its string pool");return false;
   }
   std::string path(reinterpret_cast<const char*>(b.data()+pathOffset),finish-pathOffset);
   if(!safePath(path,".mat")){
    fail(error,"PMD contains an invalid material path");return false;
   }
   // Preserve every slot in a look, including repeated MAT paths: PMG piece
   // material indices address slots, not a set of unique filenames.
   lookMaterials.push_back(path);
   if(allSeen.insert(lower(path)).second) parsed.materials.push_back(path);
  }
 }
 if(parsed.materials.empty()){fail(error,"PMD contains no material references");return false;}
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
     size_t pathStart=0;
     const size_t colon=token.find(':');
     if(token[0]!='/'&&token[0]!='\\'&&colon!=std::string::npos&&firstSlash!=std::string::npos&&colon<firstSlash)
      pathStart=firstSlash;
     const size_t pathEnd=suffix+5;
     if(pathStart<pathEnd){
      std::string candidate=token.substr(pathStart,pathEnd-pathStart);
      if(safePath(candidate,".tobj")) parsed.push_back(std::move(candidate));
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
 // ETS1 TOBJ stores the path byte count at +40. Some later SCS
 // variants place it at +44; accept that layout only when +40 is zero.
 uint32_t n=u32le(b,40);
 if(n==0)n=u32le(b,44);
 if(n==0||n>4096||pathOffset+n>b.size()){fail(error,"Invalid TOBJ texture path length");return false;}
 std::string candidate(reinterpret_cast<const char*>(b.data()+pathOffset),n);
 if(!safePath(candidate,".dds")){fail(error,"TOBJ texture path is not a safe DDS asset path");return false;}
 path=std::move(candidate);return true;
}
} // namespace ets1
