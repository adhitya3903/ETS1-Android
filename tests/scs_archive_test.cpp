#include "scs_archive.h"
#include <zlib.h>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
#include <unistd.h>

namespace {
void u16(std::vector<uint8_t>& b, uint16_t v) {
    b.push_back(static_cast<uint8_t>(v));
    b.push_back(static_cast<uint8_t>(v >> 8));
}
void u32(std::vector<uint8_t>& b, uint32_t v) {
    for (int i=0;i<4;i++) b.push_back(static_cast<uint8_t>(v >> (8*i)));
}
std::vector<uint8_t> deflateRaw(const std::string& input) {
    z_stream z{};
    if (deflateInit2(&z, Z_BEST_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) != Z_OK)
        return {};
    std::vector<uint8_t> out(compressBound(input.size()) + 32);
    z.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(input.data()));
    z.avail_in = static_cast<uInt>(input.size());
    z.next_out = out.data();
    z.avail_out = static_cast<uInt>(out.size());
    const int result = deflate(&z, Z_FINISH);
    const size_t size = z.total_out;
    deflateEnd(&z);
    if (result != Z_STREAM_END) return {};
    out.resize(size);
    return out;
}
void addEntry(std::vector<uint8_t>& zip, const std::string& name,
              const std::string& data, bool compressed) {
    const auto packed = compressed ? deflateRaw(data) :
        std::vector<uint8_t>(data.begin(), data.end());
    const uint16_t method = compressed ? 8 : 0;
    const uint32_t crc = crc32(0, reinterpret_cast<const Bytef*>(data.data()),
                               static_cast<uInt>(data.size()));
    const uint32_t offset = static_cast<uint32_t>(zip.size());
    u32(zip,0x04034b50); u16(zip,20); u16(zip,0); u16(zip,method);
    u16(zip,0); u16(zip,0); u32(zip,crc); u32(zip,packed.size());
    u32(zip,data.size()); u16(zip,name.size()); u16(zip,0);
    zip.insert(zip.end(),name.begin(),name.end());
    zip.insert(zip.end(),packed.begin(),packed.end());

    const uint32_t centralOffset = static_cast<uint32_t>(zip.size());
    u32(zip,0x02014b50); u16(zip,20); u16(zip,20); u16(zip,0); u16(zip,method);
    u16(zip,0); u16(zip,0); u32(zip,crc); u32(zip,packed.size()); u32(zip,data.size());
    u16(zip,name.size()); u16(zip,0); u16(zip,0); u16(zip,0); u16(zip,0); u32(zip,0);
    u32(zip,offset);
    zip.insert(zip.end(),name.begin(),name.end());
    const uint32_t centralSize = static_cast<uint32_t>(zip.size()) - centralOffset;
    const uint32_t endOffset = static_cast<uint32_t>(zip.size());
    u32(zip,0x06054b50); u16(zip,0); u16(zip,0); u16(zip,1); u16(zip,1);
    u32(zip,centralSize); u32(zip,centralOffset); u16(zip,0);
    (void)endOffset;
}
}
int main() {
    char path[]="/tmp/ets1_scs_test_XXXXXX";
    const int fd=mkstemp(path);
    if(fd<0) return 1;
    close(fd);
    std::vector<uint8_t> zip;
    addEntry(zip,"sound/music/main.ogg","stored-audio-payload",false);
    addEntry(zip,"deflated/model.pmg","deflated-model-payload",true);
    { std::ofstream out(path,std::ios::binary); out.write(reinterpret_cast<const char*>(zip.data()),zip.size()); }
    ets1::ScsArchive archive;
    std::string error;
    bool ok=archive.open(path,&error);
    std::vector<uint8_t> data;
    ok=ok && archive.readFile("sound/music/main.ogg",data,&error) &&
       std::string(data.begin(),data.end())=="stored-audio-payload";
    ok=ok && archive.readFile("deflated/model.pmg",data,&error) &&
       std::string(data.begin(),data.end())=="deflated-model-payload";
    ok=ok && archive.readPrefix("deflated/model.pmg",8,data,&error) &&
       std::string(data.begin(),data.end())=="deflated";
    archive.close();
    std::remove(path);
    if(!ok) std::cerr<<"SCS archive test failed: "<<error<<'\n';
    else std::cout<<"SCS stored/deflate archive tests passed\n";
    return ok?0:1;
}
