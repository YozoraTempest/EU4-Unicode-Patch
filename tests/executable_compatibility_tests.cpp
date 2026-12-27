#include "executable_compatibility.hpp"
#include "../src/script_token_contract.hpp"
#include <cstdio>
#include <array>
#include <cstring>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
void require(bool value,const char* message) {if(!value) throw std::runtime_error(message);}
struct Fixture {
    std::byte* image;
    IMAGE_DOS_HEADER* dos=nullptr;IMAGE_NT_HEADERS64* nt=nullptr;IMAGE_SECTION_HEADER* sections=nullptr;
    explicit Fixture(std::size_t size=0x9000)
        :image(static_cast<std::byte*>(VirtualAlloc(nullptr,size,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE))) {
        require(image!=nullptr,"Allocate test image");
        dos=reinterpret_cast<IMAGE_DOS_HEADER*>(image);dos->e_magic=IMAGE_DOS_SIGNATURE;dos->e_lfanew=0x80;
        nt=reinterpret_cast<IMAGE_NT_HEADERS64*>(image+0x80);nt->Signature=IMAGE_NT_SIGNATURE;
        nt->FileHeader.Machine=IMAGE_FILE_MACHINE_AMD64;nt->FileHeader.NumberOfSections=4;
        nt->FileHeader.Characteristics=IMAGE_FILE_EXECUTABLE_IMAGE;
        nt->FileHeader.SizeOfOptionalHeader=sizeof(IMAGE_OPTIONAL_HEADER64);
        nt->OptionalHeader.Magic=IMAGE_NT_OPTIONAL_HDR64_MAGIC;nt->OptionalHeader.SizeOfHeaders=0x1000;
        nt->OptionalHeader.SizeOfImage=0x5000;nt->OptionalHeader.SectionAlignment=0x1000;
        sections=IMAGE_FIRST_SECTION(nt);
        for(unsigned i=0;i<4;++i) {
            sections[i].VirtualAddress=(i+1)*0x1000;sections[i].Misc.VirtualSize=0x1000;
            sections[i].SizeOfRawData=0x1000;sections[i].Characteristics=IMAGE_SCN_MEM_READ;
        }
        sections[0].Characteristics|=IMAGE_SCN_MEM_EXECUTE;sections[2].Characteristics|=IMAGE_SCN_MEM_WRITE;
        image[0x1010]=std::byte{0x48};image[0x1011]=std::byte{0x89};image[0x2010]=std::byte{8};
        protect(0x1000,PAGE_EXECUTE_READWRITE);
    }
    ~Fixture() {if(image) VirtualFree(image,0,MEM_RELEASE);}
    void protect(std::size_t offset,DWORD access) {
        DWORD before=0;require(VirtualProtect(image+offset,0x1000,access,&before)!=0,"Protect test page");
    }
};
eu4unicode::ImageProfile profile() {
    using eu4unicode::ImageAccess;
    return {"test layout",{{0x1000,0x1000,ImageAccess::code,"text"},{0x2000,0x1000,ImageAccess::read,"constants"},
        {0x3000,0x1000,ImageAccess::write,"globals"}},
        {{0x1010,"4889","test hook"},{0x2010,"08","constant",ImageAccess::read}},
        {{0x3010,8,ImageAccess::write,"manager"}}};
}
void script_token_checks() {
    using namespace eu4unicode;
    using namespace eu4unicode::gettok;
    constexpr unsigned end=0x2600000;
    Fixture f(end);
    f.nt->OptionalHeader.SizeOfImage=end;
    const DWORD starts[]{0x1000,0x1b66000,0x1fb0000,0x2500000,end};
    for(int i=0;i<4;++i) {
        auto& section=f.sections[i];
        section.VirtualAddress=starts[i];
        section.Misc.VirtualSize=section.SizeOfRawData=starts[i+1]-starts[i];
        if(i==0||i==3) {
            section.Characteristics|=IMAGE_SCN_MEM_EXECUTE;
            DWORD before;
            require(VirtualProtect(f.image+starts[i],section.Misc.VirtualSize,PAGE_EXECUTE_READWRITE,&before)!=0,
                    "Prepare code sections");
        }
    }
    const auto& p=eu4_1375_profile();
    const auto check=[&](const ImageCheck* initial=nullptr){return check_executable_image(f.image,p,initial);};
    auto put=[&](std::size_t at,const auto& value){std::memcpy(f.image+at,&value,sizeof(value));};
    auto hex=[&](std::size_t at,const char* bytes) {
        for(;*bytes;bytes+=2) {
            unsigned value;
            require(sscanf_s(bytes,"%2x",&value)==1,"Read profile bytes");
            f.image[at++]=static_cast<std::byte>(value);
        }
    };
    for(const auto& site:p.sites) hex(site.rva,site.expected);
    put(original,adapter);put(0x1a6ba88,classify);put(0x1a775bc,wide_call);
    put(0x1b66550,std::uintptr_t{0x1faf54a});put(0x1faf54c,"GetStringTypeW");
    constexpr std::size_t table=0x1c29ac2,reader=0x170e700,helper=0x25e01c0;
    put(slot,f.image+table);
    for(auto c:{9,10,11,12,13,32}) f.image[table+c*2]=std::byte{8};
    const auto stock=check();
    require(stock.compatible&&stock.checked_sites==379&&stock.script_token.classifier==original,"Stock lexer");
    auto reject_flip=[&](std::size_t at) {
        f.image[at]^=std::byte{1};
        const auto result=check();
        f.image[at]^=std::byte{1};
        if(result.compatible||result.error.empty()) throw std::runtime_error("Accepted change at "+std::to_string(at));
    };
    for(const auto& site:p.sites) if(site.rule==ImageRule::exact) reject_flip(site.rva);
    // History layout relies on the stack operands, reset setter's tail jump,
    // wrapped-row read and destruction of that same instance.
    for(const auto at:{0x108bc6a,0x108bc6e,0x108bc73,0x1536671,0x108bc8d,0x108bdee})
        reject_flip(at);
    for(const auto at:{original+1,original+6,0x1a6ba88ull+36,0x1a775bcull,0x1b66550ull,0x1faf54cull})
        reject_flip(at);
    auto relative=[&](std::size_t next,std::size_t dest) {
        put(next-4,static_cast<std::int32_t>(static_cast<std::int64_t>(dest)-static_cast<std::int64_t>(next)));
    };
    auto optimize=[&](std::size_t at) {
        relative(reader+0x59,at);relative(reader+0x279,at);
        hex(at,"85c90f8800000000488b05000000000fb7044883e008c3");
        relative(at+8,original);relative(at+15,slot);
    };
    relative(reader+0x59,helper);
    require(!check().compatible,"Optimized prefix with original loop");
    optimize(helper);
    hex(reader+0x24a,"410fbece85c97822488b056f2f8b00f6044808754f8d41df83f85c771a4180bc0524eb700100743ceb0de8");
    hex(reader+0x279,"85c0753190909090");
    require(!check().compatible,"Old back edge into optimized loop");
    hex(reader+0x2ad,"9c");
    const auto fast=check();
    require(fast.compatible&&fast.checked_sites==379&&check(&fast).compatible,"Inline ASCII path");
    require(!check(&stock).compatible,"Implementation replaced before activation");
    relative(reader+0x59,original);
    require(!check().compatible,"Original prefix with optimized loop");
    relative(reader+0x59,helper);
    for(auto off:{0,8,0x14,0x29,0x42,0xa3,0x105,0x24c,0x251,0x255,0x25c,0x26b,0x271,0x275,
                  0x283,0x28d,0x2ad,0x2d8,0x2f4,0x35e,0x36f,0x38f,0x41c,0x424,0x48c})
        reject_flip(reader+off);
    for(unsigned i=0;i<23;++i) reject_flip(helper+i);
    f.image[table+2]^=std::byte{1};
    require(check(&fast).compatible,"Unrelated classification bits are immaterial");
    for(auto c:{9,32,65,127}) {
        f.image[table+c*2]^=std::byte{8};
        require(!check().compatible,"Whitespace bit changed");
        f.image[table+c*2]^=std::byte{8};
    }
    std::memcpy(f.image+table+0x400,f.image+table,256);
    put(slot,f.image+table+0x400);
    require(check().compatible&&!check(&fast).compatible,"Table may move only across launches");
    put(slot,std::uintptr_t{0});
    require(!check().compatible,"Missing table");
    put(slot,f.image+end-1);
    require(!check().compatible,"Truncated table");
    put(slot,f.image+table);
    optimize(helper+0x100);
    require(check().compatible&&!check(&fast).compatible,"Relocated helper accepted only across launches");
    relative(reader+0x279,helper);
    require(!check().compatible,"Two different valid helpers");
    optimize(0x1c29000);
    require(!check().compatible,"Valid helper bytes in non-code section");
    put(reader+0x55,0x80000220u);put(reader+0x275,0x80000000u);
    require(!check().compatible,"Negative leading call target");
    for(auto dest:{end-1,end+0x100,0x80000000u}) {
        relative(reader+0x59,dest);relative(reader+0x279,dest);
        require(!check().compatible,"Inaccessible or non-code helper");
    }
    optimize(helper);
    f.protect(helper&~0xfffull,PAGE_NOACCESS);
    require(!check().compatible,"Unreadable helper");
}
}
int main(int argc,char** argv) {
    try {
        Fixture f;auto p=profile();
        const auto check=[&]{return eu4unicode::check_executable_image(f.image,p);};
        require(check().compatible&&check().checked_sites==2,"Supported mapped image passes");
        std::array<std::byte,0x5000> before{};std::memcpy(before.data(),f.image,before.size());
        check();require(std::memcmp(before.data(),f.image,before.size())==0,"Preflight never modifies image");
        f.image[0x4010]=std::byte{0xff};require(check().compatible,"Unrelated resource change passes");
        f.image[0x1080]=std::byte{0x90};require(check().compatible,"Unrelated code change passes");
        f.nt->OptionalHeader.CheckSum=123;f.nt->OptionalHeader.ImageBase=0x180000000;
        require(check().compatible,"PE checksum and preferred address are not compatibility gates");
        f.nt->FileHeader.NumberOfSections=5;f.nt->OptionalHeader.SizeOfImage=0x6000;
        f.sections[4]=f.sections[2];f.sections[4].VirtualAddress=0x5000;
        require(check().compatible,"New non-overlapping section and larger image pass");
        f.sections[4].VirtualAddress=0x3000;require(!check().compatible,"Overlapping added section rejected");
        f.sections[4].VirtualAddress=0x5000;
        f.image[0x1011]=std::byte{0x90};const auto conflict=check();
        require(!conflict.compatible&&conflict.error.find("test hook at RVA 0x1011")!=std::string::npos&&
            conflict.error.find("actual byte: 0x90")!=std::string::npos,"Critical code reports exact mismatch");
        f.image[0x1011]=std::byte{0x89};f.image[0x2010]=std::byte{9};
        require(!check().compatible,"Critical data change rejected");f.image[0x2010]=std::byte{8};
        f.nt->FileHeader.Machine=IMAGE_FILE_MACHINE_I386;require(!check().compatible,"x86 rejected");
        f.nt->FileHeader.Machine=IMAGE_FILE_MACHINE_AMD64;f.nt->OptionalHeader.Magic=IMAGE_NT_OPTIONAL_HDR32_MAGIC;
        require(!check().compatible,"PE32 rejected");f.nt->OptionalHeader.Magic=IMAGE_NT_OPTIONAL_HDR64_MAGIC;
        f.nt->FileHeader.Characteristics|=IMAGE_FILE_DLL;require(!check().compatible,"DLL image rejected");
        f.nt->FileHeader.Characteristics&=~IMAGE_FILE_DLL;
        f.sections[0].VirtualAddress=0x6000;require(!check().compatible,"Out-of-image section rejected");
        f.sections[0].VirtualAddress=0x1000;
        f.sections[0].Characteristics=IMAGE_SCN_MEM_READ;require(!check().compatible,"Non-executable code section rejected");
        f.sections[0].Characteristics|=IMAGE_SCN_MEM_EXECUTE;
        p.sites[0].rva=0x9000;require(!check().compatible,"Out-of-image site rejected before dereference");
        p=profile();p.ranges[0].size=(std::numeric_limits<std::size_t>::max)();
        require(!check().compatible,"Overflowing required range rejected");p=profile();
        f.protect(0x1000,PAGE_NOACCESS);require(!check().compatible,"Unreadable code rejected without access violation");
        f.protect(0x1000,PAGE_GUARD|PAGE_EXECUTE_READWRITE);require(!check().compatible,"Guard page rejected without consuming guard");
        MEMORY_BASIC_INFORMATION region{};VirtualQuery(f.image+0x1000,&region,sizeof(region));
        require((region.Protect&PAGE_GUARD)!=0,"Preflight did not access guard page");
        f.protect(0x1000,PAGE_READWRITE);require(!check().compatible,"Non-executable memory rejected");
        f.protect(0x1000,PAGE_EXECUTE_READWRITE);
        f.protect(0x3000,PAGE_READONLY);require(!check().compatible,"Read-only global storage rejected");
        f.protect(0x3000,PAGE_READWRITE);
        f.nt->FileHeader.NumberOfSections=97;require(!check().compatible,"Excessive section count rejected");
        f.nt->FileHeader.NumberOfSections=5;f.nt->OptionalHeader.SizeOfHeaders=0x100;
        require(!check().compatible,"Truncated headers rejected");f.nt->OptionalHeader.SizeOfHeaders=0x1000;
        f.dos->e_lfanew=(std::numeric_limits<LONG>::max)();require(!check().compatible,"Overflowing NT header address rejected");
        f.dos->e_lfanew=0x80;f.protect(0,PAGE_NOACCESS);
        require(!check().compatible,"Unreadable DOS header rejected");f.protect(0,PAGE_READWRITE);
        require(!eu4unicode::check_executable_image(nullptr,p).compatible,"Null image rejected");
        require(!eu4unicode::check_executable_image(reinterpret_cast<void*>(1),p).compatible,"Invalid image pointer rejected");
        require(check().compatible,"Valid image still passes after rejected cases");
        script_token_checks();
        if(argc==2&&std::strcmp(argv[1],"--image-only")==0) {
            std::cout<<"Executable layout, all exact sites and GetTok contracts passed.\n";
            return 0;
        }
        const auto path=std::filesystem::temp_directory_path()/("eu4-unicode-hash-"+std::to_string(GetCurrentProcessId())+".tmp");
        {std::ofstream out(path,std::ios::binary);out<<"abc";}
        const auto hash=eu4unicode::executable_hash(path);
        std::filesystem::remove(path);
        require(hash.error.empty()&&hash.sha256=="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad","SHA-256 diagnostic is correct");
        const auto missing=eu4unicode::executable_hash(path);
        require(missing.sha256.empty()&&missing.error.find("cannot open")!=std::string::npos,"File error has a distinct diagnostic");
        require(check().compatible,"Diagnostic file failure does not change image compatibility");
        std::cout<<"Executable compatibility: layout, unrelated changes, conflicts, bounds, protected pages and diagnostic hashing passed.\n";
        return 0;
    } catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
}
