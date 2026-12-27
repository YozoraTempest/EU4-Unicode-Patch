#pragma once
#include "executable_compatibility.hpp"
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <sstream>

namespace eu4unicode {
namespace gettok {
// The original iswspace adapter passes mask 8 to iswctype. The latter checks
// WEOF first, indexes the word table for bytes and calls GetStringTypeW for
// other UTF-16 values (including sign-extended input bytes).
inline constexpr std::size_t original=0x1a5b23c, slot=0x1fc18c8;
inline constexpr unsigned char adapter[]{
    0xba,0x08,0x00,0x00,0x00,0xe9,0x42,0x08,0x01,0x00,
};
inline constexpr unsigned char classify[]{
    0x48,0x89,0x5c,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0xb8,0xff,0xff,0x00,0x00,0x0f,
    0xb7,0xda,0x66,0x3b,0xc8,0x74,0x48,0xb8,0x00,0x01,0x00,0x00,0x66,0x3b,0xc8,0x73,
    0x12,0x48,0x8b,0x05,0x18,0x5e,0x55,0x00,0x0f,0xb7,0xc9,0x0f,0xb7,0x04,0x48,0x23,
    0xc3,0xeb,0x2e,0x33,0xff,0x66,0x89,0x4c,0x24,0x40,0x4c,0x8d,0x4c,0x24,0x30,0x66,
    0x89,0x7c,0x24,0x30,0x48,0x8d,0x54,0x24,0x40,0x8d,0x4f,0x01,0x44,0x8b,0xc1,0xe8,
    0xe0,0xba,0x00,0x00,0x85,0xc0,0x74,0x07,0x0f,0xb7,0x44,0x24,0x30,0xeb,0xd0,0x33,
    0xc0,0x48,0x8b,0x5c,0x24,0x38,0x48,0x83,0xc4,0x20,0x5f,0xc3,
};
inline constexpr unsigned char wide_call[]{
    0x48,0xff,0x25,0x8d,0xef,0x0e,0x00,
};
// rel32 fields are read only after validating the containing instruction range.
inline std::int64_t target(const unsigned char* image,std::size_t next) {
    std::int32_t displacement;
    std::memcpy(&displacement,image+next-4,sizeof(displacement));
    return static_cast<std::int64_t>(next)+displacement;
}
}

template<class Valid>
std::string check_script_token(const unsigned char* image,std::size_t rva,
                               const std::vector<unsigned char>& reference,
                               const Valid& valid,ScriptTokenLayout& layout) {
    using namespace gettok;
    auto refuse=[](std::size_t at,const char* reason) {
        std::ostringstream out;
        out<<"Refused: CTextLexer::GetTok at RVA 0x"<<std::hex<<at<<": "<<reason<<'.';
        return out.str();
    };
    if(rva!=0x170e700||reference.size()!=0x4f0||!valid(rva,reference.size(),ImageAccess::code))
        return refuse(rva,"invalid token reader extent");
    const auto code=image+rva;
    // The wrapper calls the native reader once, then converts completed type
    // 2/15 tokens in place. Keep the common blocks and dispatch tables exact.
    struct Block {std::size_t begin,end;const char* reason;};
    constexpr Block blocks[]{
        {0,0x22,"entry or previous-token replay (+10/+21c)"},
        {0x22,0x55,"input (+8), read/EOF or leading whitespace call"},
        {0x59,0xf1,"whitespace loop, EOF or punctuation dispatch"},
        {0xf1,0x24a,"quoted text, token type (+14) or first byte"},
        {0x281,0x2ad,"512-byte append, next byte or loop condition"},
        {0x2ae,0x2f9,"delimiter pushback or text termination (+18/+217)"},
        {0x2f9,0x390,"token classification or return"},
        {0x390,0x4f0,"punctuation and delimiter tables"}
    };
    for(const auto& block:blocks)
        for(auto i=block.begin;i<block.end;++i)
            if(code[i]!=reference[i]) return refuse(rva+i,block.reason);

    const auto first=target(image,rva+0x59);
    if(first==original) {
        if(std::memcmp(code+0x24a,reference.data()+0x24a,0x281-0x24a)||code[0x2ad]!=reference[0x2ad])
            return refuse(rva+0x24a,"original whitespace loop or back edge changed");
    } else {
        // movsx/test/js sends negative bytes to the same helper. For ASCII,
        // test mask 8, then use the original !..} table directly. Its index
        // zero means stop (+2ae), one means append (+281). Re-enter at +24a.
        constexpr unsigned char fast[]{
            0x41,0x0f,0xbe,0xce,0x85,0xc9,0x78,0x22,0x48,0x8b,0x05
        };
        constexpr unsigned char delimiter[]{
            0xf6,0x04,0x48,0x08,0x75,0x4f,0x8d,0x41,0xdf,0x83,0xf8,0x5c,0x77,0x1a,
            0x41,0x80,0xbc,0x05,0x24,0xeb,0x70,0x01,0x00,0x74,0x3c,0xeb,0x0d,0xe8
        };
        constexpr unsigned char resume[]{0x85,0xc0,0x75,0x31,0x90,0x90,0x90,0x90};
        if(std::memcmp(code+0x24a,fast,sizeof(fast))||target(image,rva+0x259)!=slot||
           std::memcmp(code+0x259,delimiter,sizeof(delimiter))||
           std::memcmp(code+0x279,resume,sizeof(resume))||code[0x2ad]!=0x9c)
            return refuse(rva+0x24a,"unknown inline whitespace, delimiter or back edge");
        if(first<0||target(image,rva+0x279)!=first)
            return refuse(rva+0x274,"leading and negative-byte classifiers disagree");
        const auto helper=static_cast<std::size_t>(first);
        if(!valid(helper,23,ImageAccess::code)) return refuse(helper,"inaccessible whitespace helper");
        // test ecx,ecx / js original / mov rax,[slot] / movzx / and 8 / ret
        constexpr unsigned char negative[]{0x85,0xc9,0x0f,0x88};
        constexpr unsigned char load[]{0x48,0x8b,0x05};
        constexpr unsigned char mask[]{0x0f,0xb7,0x04,0x48,0x83,0xe0,0x08,0xc3};
        if(std::memcmp(image+helper,negative,sizeof(negative))||target(image,helper+8)!=original||
           std::memcmp(image+helper+8,load,sizeof(load))||target(image,helper+15)!=slot||
           std::memcmp(image+helper+15,mask,sizeof(mask)))
            return refuse(helper,"whitespace helper fallback, table or mask changed");
    }

    auto matches=[&](std::size_t at,const auto& bytes) {
        return valid(at,sizeof(bytes),ImageAccess::code)&&!std::memcmp(image+at,bytes,sizeof(bytes));
    };
    if(!matches(original,adapter)) return refuse(original,"original whitespace adapter changed");
    if(!matches(0x1a6ba88,classify)) return refuse(0x1a6ba88,"original character classification changed");
    if(!matches(0x1a775bc,wide_call)) return refuse(0x1a775bc,"wide classification thunk changed");
    constexpr std::size_t iat=0x1b66550,import=0x1faf54a;
    std::uintptr_t address;
    if(!valid(iat,sizeof(address),ImageAccess::read)) return refuse(iat,"unreadable wide classification import");
    std::memcpy(&address,image+iat,sizeof(address));
    if(image==reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr))) {
        const auto api=GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"GetStringTypeW");
        if(!api||address!=reinterpret_cast<std::uintptr_t>(api))
            return refuse(iat,"unexpected GetStringTypeW binding");
    } else if(address!=import||!valid(import+2,sizeof("GetStringTypeW"),ImageAccess::read)||
              std::memcmp(image+import+2,"GetStringTypeW",sizeof("GetStringTypeW")))
        return refuse(iat,"unexpected unresolved GetStringTypeW import");

    if(!valid(slot,sizeof(address),ImageAccess::read)) return refuse(slot,"unreadable classification table pointer");
    std::memcpy(&address,image+slot,sizeof(address));
    const auto base=reinterpret_cast<std::uintptr_t>(image);
    if(address<base||!valid(address-base,128*2,ImageAccess::read))
        return refuse(slot,"ASCII classification table outside readable image");
    const auto table=address-base;
    for(unsigned c=0;c<128;++c)
        if(((image[table+c*2]&8)!=0)!=(c==32||(c>=9&&c<=13)))
            return refuse(table+c*2,"ASCII whitespace bit changed");
    layout={static_cast<std::size_t>(first),table};
    return {};
}
}
