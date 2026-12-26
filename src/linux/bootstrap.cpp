#include "linux/native.hpp"
#include "icu_runtime.hpp"
#include "linux/editor_layout.hpp"
#include "linux/editor_mutation.hpp"
#include "linux/font_pages.hpp"
#include "linux/ime_presentation.hpp"
#include "linux/script_legacy.hpp"
#include "linux/plugin_runtime.hpp"
#include <dlfcn.h>
#include <elf.h>
#include <picosha2.h>
#include <array>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <unistd.h>

namespace eu4unicode::linux_native {
namespace {
using Main=int(*)(int,char**,char**);
Main game_main=nullptr;
// The plugin and trampolines live until process exit. Teardown runs after the
// engine has finished; no unhooking races with native worker threads.
Hooks* hooks=nullptr;
FILE* logfile=nullptr;
int patched_main(int argc,char** argv,char** envp) {
    if(!verify_executable()) return 1;
    try {
        prepare_environment(resource_directory());
        icu_runtime::ensure_loaded();
        verify_profile();
        hooks=new Hooks;
        prepare_localization(*hooks);
        prepare_script_bom(*hooks);
        prepare_script_legacy(*hooks);
        prepare_localized_format(*hooks);
        prepare_bitmap_fonts(*hooks);
        prepare_font_pages(*hooks);
        prepare_font_draw(*hooks);
        prepare_text_layout(*hooks);
        prepare_text_operations(*hooks);
        prepare_map_names(*hooks);
        prepare_mod_registry(*hooks);
        prepare_editor_layout(*hooks);
        prepare_editor_input(*hooks);
        prepare_editor_mutation(*hooks);
        prepare_multiplayer_name(*hooks);
        prepare_save_names(*hooks);
        prepare_search(*hooks);
        prepare_ime(*hooks);
        prepare_ime_presentation(*hooks);
        prepare_name_presence(*hooks);
        hooks->enable();
        configure_ime();
        log("Linux native hooks enabled; profile=EU4-1.37.5-x86_64");
    } catch(const std::exception& error) {
        log("Refused: %s",error.what());
        if(hooks) hooks->clear();
        return 1;
    }
    const int result=game_main(argc,argv,envp);
    report_text_counts();
    report_layout_counts();
    report_font_page_counts();
    report_font_draw_counts();
    report_map_counts();
    report_script_counts();
    report_script_legacy_counts();
    report_localized_format_counts();
    report_input_counts();
    report_editor_layout_counts();
    report_editor_mutation_counts();
    report_ime_counts();
    report_ime_presentation_counts();
    report_name_presence_counts();
    return result;
}
}
void log(const char* format, ...) noexcept {
    if(!logfile) logfile=std::fopen("eu4_unicode_linux.log","a");
    va_list args;
    va_start(args,format);
    if(logfile) {
        std::fputs("[EU4UnicodePatch] ",logfile);
        std::vfprintf(logfile,format,args);
        std::fputc('\n',logfile);
        std::fflush(logfile);
    }
    va_end(args);
}
bool verify_executable() {
    std::ifstream file("/proc/self/exe",std::ios::binary);
    Elf64_Ehdr header{};
    file.read(reinterpret_cast<char*>(&header),sizeof(header));
    if(!file||std::memcmp(header.e_ident,ELFMAG,SELFMAG)||
       header.e_ident[EI_CLASS]!=ELFCLASS64||header.e_machine!=EM_X86_64||
       header.e_type!=ET_EXEC) {log("Refused: unsupported ELF ABI");return false;}
    file.seekg(0);
    // The executable exports legacy OpenSSL functions. Do not mix their
    // context ABI with a system crypto library through ELF interposition.
    picosha2::hash256_one_by_one context;
    std::array<char,65536> bytes{};
    while(file.read(bytes.data(),bytes.size())||file.gcount())
        context.process(bytes.begin(),bytes.begin()+file.gcount());
    if(!file.eof()) return false;
    context.finish();
    std::array<unsigned char,picosha2::k_digest_size> digest{};
    context.get_hash_bytes(digest.begin(),digest.end());
    char hash[65]{};
    for(std::size_t i=0;i<digest.size();++i)
        std::snprintf(hash+i*2,3,"%02x",static_cast<unsigned int>(digest[i]));
    log("Executable SHA256=%s",hash);
    // As on Windows, the digest identifies the image for diagnostics. The
    // mapped image and every native instruction are checked before installing.
    // SafetyHook's Linux backend does not suspend other threads. Install all
    // hooks before main, and refuse a preloader that has already started workers.
    unsigned int threads=0;
    std::ifstream status("/proc/self/status");
    std::string line;
    while(std::getline(status,line)) if(line.starts_with("Threads:"))
        threads=static_cast<unsigned int>(std::stoul(line.substr(8)));
    if(threads!=1) {log("Refused: startup has %u threads",threads);return false;}
    return true;
}
SafetyHookInline& Hooks::add_inline(std::uintptr_t address,void* destination) {
    verify_site(address);
    auto result=SafetyHookInline::create(reinterpret_cast<void*>(address),destination,
                                         SafetyHookInline::StartDisabled);
    if(!result) throw std::runtime_error("Inline hook preparation failed at "+std::to_string(address));
    inline_.push_back(std::make_unique<SafetyHookInline>(std::move(*result)));
    return *inline_.back();
}
void Hooks::add_mid(std::uintptr_t address,safetyhook::MidHookFn destination) {
    verify_site(address);
    auto result=SafetyHookMid::create(reinterpret_cast<void*>(address),destination,
                                     SafetyHookMid::StartDisabled);
    if(!result) throw std::runtime_error("Mid hook preparation failed at "+std::to_string(address));
    mid_.push_back(std::move(*result));
}
void Hooks::enable() {
    for(auto& hook:inline_) if(!hook->enable()) throw std::runtime_error("Inline hook installation failed");
    for(auto& hook:mid_) if(!hook.enable()) throw std::runtime_error("Mid hook installation failed");
    log("Installed inline=%zu mid=%zu",inline_.size(),mid_.size());
}
void Hooks::clear() noexcept {mid_.clear();inline_.clear();}
}

// The Steam runtime wrapper also launches shell/helper executables. Interpose
// only the game's main; other programs are forwarded without touching memory.
extern "C" int __libc_start_main(int(*main)(int,char**,char**),int argc,char** argv,
    void(*init)(),void(*fini)(),void(*rtld_fini)(),void* stack_end) {
    using Start=int(*)(int(*)(int,char**,char**),int,char**,void(*)(),void(*)(),void(*)(),void*);
    // Resolve the versioned glibc entry directly. Another preloader can
    // interpose dlsym and change the caller used for RTLD_NEXT resolution.
    const auto original=reinterpret_cast<Start>(dlvsym(RTLD_NEXT,"__libc_start_main","GLIBC_2.2.5"));
    if(!original) _exit(127);
    char path[4096]{};
    const auto length=readlink("/proc/self/exe",path,sizeof(path)-1);
    const char* basename=length>0?std::strrchr(path,'/'):nullptr;
    if(basename&&std::strcmp(basename+1,"eu4")==0) {
        eu4unicode::linux_native::game_main=main;
        main=eu4unicode::linux_native::patched_main;
    }
    return original(main,argc,argv,init,fini,rtld_fini,stack_end);
}
