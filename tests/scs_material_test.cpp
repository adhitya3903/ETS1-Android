#include "scs_material.h"
#include <iostream>
#include <string>
#include <vector>

static void put32(std::vector<uint8_t>& bytes, size_t pos, uint32_t value) {
    for (int i = 0; i < 4; ++i) bytes[pos + static_cast<size_t>(i)] = uint8_t(value >> (i * 8));
}
static void put64(std::vector<uint8_t>& bytes,size_t pos,uint64_t value){
    for(int i=0;i<8;++i)bytes[pos+static_cast<size_t>(i)]=uint8_t(value>>(i*8));
}
static uint64_t token38(const std::string& value){
    uint64_t encoded=0,multiplier=1;
    for(char c:value){
        const uint64_t digit=c>='0'&&c<='9'?static_cast<uint64_t>(c-'0'+1):
            c>='a'&&c<='z'?static_cast<uint64_t>(c-'a'+11):c=='_'?37u:0u;
        encoded+=digit*multiplier;multiplier*=38u;
    }
    return encoded;
}

int main() {
    const std::string first = "/automat/a2/e7ac1b.mat";
    const std::string second = "/automat/95/844d7d.mat";
    // Verified PMD v4 header/table layout: 64-byte header, one look token,
    // two material offsets, then a bounded material string pool.
    const uint32_t materialDataOffset = 80;
    const uint32_t materialBlockSize = static_cast<uint32_t>(first.size() + 1 + second.size() + 1);
    std::vector<uint8_t> pmd(materialDataOffset + materialBlockSize, 0);
    put32(pmd, 0, 4);
    put32(pmd, 4, 2);  // material count per look
    put32(pmd, 8, 1);  // look count
    put32(pmd, 32, materialBlockSize);
    put32(pmd, 36, 64); // look token array
    put32(pmd, 56, 72); // look_count * material_count offset table
    put32(pmd, 60, materialDataOffset);
    put32(pmd, 72, materialDataOffset);
    put32(pmd, 76, materialDataOffset + static_cast<uint32_t>(first.size() + 1));
    size_t pos = materialDataOffset;
    for (char ch : first) pmd[pos++] = uint8_t(ch);
    pmd[pos++] = 0;
    for (char ch : second) pmd[pos++] = uint8_t(ch);
    pmd[pos++] = 0;

    ets1::PmdMaterialReferences refs;
    std::string error;
    if (!ets1::parsePmdMaterialReferences(pmd, refs, &error) ||
        refs.version != 4 || refs.lookCount != 1 || refs.materialsPerLook != 2 ||
        refs.materialsByLook.size() != 1 || refs.materials.size() != 2) {
        std::cerr << "PMD test failed: " << error << '\n';
        return 1;
    }

    // One PMD v4 variant with a single part and visible=0. This verifies
    // the variant/part attribute links and per-variant value-row offsets.
    const std::string variantMaterial="/vehicle/truck/test.mat";
    const uint32_t variantData=112;
    std::vector<uint8_t> variantPmd(variantData+variantMaterial.size()+1,0);
    put32(variantPmd,0,4);put32(variantPmd,4,1);put32(variantPmd,8,1);
    put32(variantPmd,16,1);put32(variantPmd,20,1);put32(variantPmd,24,1);
    put32(variantPmd,28,4);put32(variantPmd,32,static_cast<uint32_t>(variantMaterial.size()+1));
    put32(variantPmd,36,64);put32(variantPmd,40,72);put32(variantPmd,44,80);
    put32(variantPmd,48,88);put32(variantPmd,52,92);put32(variantPmd,56,108);put32(variantPmd,60,variantData);
    put64(variantPmd,64,token38("default"));put64(variantPmd,72,token38("stock"));
    put32(variantPmd,80,0);put32(variantPmd,84,1);put32(variantPmd,88,0);
    put64(variantPmd,92,token38("visible"));put32(variantPmd,100,0);put32(variantPmd,104,0);
    put32(variantPmd,108,variantData);
    for(size_t i=0;i<variantMaterial.size();++i)variantPmd[variantData+i]=static_cast<uint8_t>(variantMaterial[i]);
    ets1::PmdMaterialReferences variantRefs;
    if(!ets1::parsePmdMaterialReferences(variantPmd,variantRefs,&error)||
       variantRefs.variants.size()!=1||variantRefs.variants[0].name!="stock"||
       variantRefs.variants[0].parts.size()!=1||variantRefs.variants[0].parts[0].visible||
       variantRefs.variants[0].parts[0].attributes.size()!=1||
       variantRefs.variants[0].parts[0].attributes[0].name!="visible"||
       variantRefs.variants[0].parts[0].attributes[0].intValue!=0){
        std::cerr<<"PMD variant test failed: "<<error<<'\n';return 1;
    }

    const std::string matText =
        "material : \"test\" { texture : \"base\" { source : "
        "\"/vehicle/truck/test/base.tobj\" } texture : \"normal\" "
        "{ source : \"/vehicle/truck/test/normal.tobj\" } }";
    const std::vector<uint8_t> mat(matText.begin(), matText.end());
    std::vector<std::string> tobjs;
    if (!ets1::parseMatTextureReferences(mat, tobjs, &error) ||
        tobjs.size() != 2 || tobjs[0] != "/vehicle/truck/test/base.tobj") {
        std::cerr << "MAT test failed: " << error << '\n';
        return 1;
    }

    const std::string texture = "/vehicle/truck/scania_rcab/color.dds";
    std::vector<uint8_t> tobj(48 + texture.size(), 0);
    put32(tobj, 0, 0x70B10A01u);
    // ETS1 0x11 wheel TOBJ fixture: length is stored at byte offset 40.
    put32(tobj, 40, uint32_t(texture.size()));
    for (size_t i = 0; i < texture.size(); ++i) {
        tobj[48 + i] = uint8_t(texture[i]);
    }

    std::string parsed;
    if (!ets1::parseTobjTexturePath(tobj, parsed, &error) || parsed != texture) {
        std::cerr << "TOBJ test failed: " << error << '\n';
        return 1;
    }
    put32(tobj, 40, 0xffffffffu);
    if (ets1::parseTobjTexturePath(tobj, parsed, nullptr)) {
        std::cerr << "TOBJ bounds test failed\n";
        return 1;
    }

    const std::string unquoted = "texture_path /vehicle/truck/test/cabin.tobj";
    const std::vector<uint8_t> unquotedBytes(unquoted.begin(), unquoted.end());
    if (!ets1::parseMatTextureReferences(unquotedBytes, tobjs, &error) ||
        tobjs.size() != 1 || tobjs[0] != "/vehicle/truck/test/cabin.tobj") {
        std::cerr << "MAT unquoted path test failed: " << error << '\n';
        return 1;
    }

    const std::string relativeMat = "texture_path vehicle/truck/test/cabin.tobj";
    const std::vector<uint8_t> relativeMatBytes(relativeMat.begin(),relativeMat.end());
    if(!ets1::parseMatTextureReferences(relativeMatBytes,tobjs,&error)||
       tobjs.size()!=1||tobjs[0]!="vehicle/truck/test/cabin.tobj"){
        std::cerr<<"MAT relative path test failed: "<<error<<'\n';return 1;
    }

    const std::string bad = "source : \"../../escape.tobj\"";
    const std::vector<uint8_t> invalid(bad.begin(), bad.end());
    if (ets1::parseMatTextureReferences(invalid, tobjs, nullptr)) {
        std::cerr << "MAT traversal test failed\n";
        return 1;
    }

    std::cout << "PMD, MAT and TOBJ reference tests passed\n";
    return 0;
}
