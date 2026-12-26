#include "native_legacy_import.hpp"
#include "legacy_text.hpp"
#include "unicode_text.hpp"
#include <atomic>
#include <cstring>

namespace eu4unicode {
NativeTextRegistration register_imported_text=nullptr;
NativeScriptTokenRead original_script_token=nullptr;
NativeScriptTokenRead original_binary_token=nullptr;
LegacyImportDiagnostic legacy_import_diagnostic=nullptr;
namespace {
std::atomic<std::uint64_t> localization{0},script{0},binary{0},sequences{0},relocated{0},rejected{0};
std::atomic<std::uint64_t> script_wrapped{0},script_raw{0},script_cp1252{0},binary_raw{0},binary_cp1252{0},cp1252_overflow{0};
void diagnose(std::string_view source,int line,std::string_view key,std::size_t offset,const char* error) {
    rejected.fetch_add(1,std::memory_order_relaxed);
    if(legacy_import_diagnostic) legacy_import_diagnostic(source,line,key,offset,error);
}
void record(const LegacyText& decoded,std::atomic<std::uint64_t>& entries) {
    entries.fetch_add(1,std::memory_order_relaxed);
    sequences.fetch_add(decoded.sequences,std::memory_order_relaxed);
    relocated.fetch_add(decoded.relocated,std::memory_order_relaxed);
}
struct ScriptInputContext {
    void** vtable;
    int line;
    unsigned char last,pushback;
    char padding[10];
    EngineString filename;
};
static_assert(offsetof(ScriptInputContext,filename)==0x18);
void script_error(NativeScriptLexer* lexer,std::size_t offset,const char* error,const char* kind="script token") {
    const auto input=static_cast<const ScriptInputContext*>(lexer->input);
    const auto filename=input?std::string_view(input->filename.data(),static_cast<std::size_t>(input->filename.size)):
        std::string_view("script");
    diagnose(filename,input?input->line:0,kind,offset,error);
}
}
LegacyImportCounts legacy_import_counts() noexcept {
    return {localization.load(std::memory_order_relaxed),script.load(std::memory_order_relaxed),
            binary.load(std::memory_order_relaxed),
            sequences.load(std::memory_order_relaxed),relocated.load(std::memory_order_relaxed),
            rejected.load(std::memory_order_relaxed),script_wrapped.load(std::memory_order_relaxed),
            script_raw.load(std::memory_order_relaxed),script_cp1252.load(std::memory_order_relaxed),
            binary_raw.load(std::memory_order_relaxed),binary_cp1252.load(std::memory_order_relaxed),
            cp1252_overflow.load(std::memory_order_relaxed),legacy_consumer_fallback_count()};
}
void import_legacy_localization(const EngineString* key,const EngineString* value,
                               int version,int,const NativeLocalizationContext* context) noexcept {
    register_localization_value(key,value,version,context,LocalizationEncoding::mixed);
}
void register_localization_value(const EngineString* key,const EngineString* value,int version,
                                 const NativeLocalizationContext* context,LocalizationEncoding encoding) noexcept {
    const auto key_text=std::string_view(key->data(),static_cast<std::size_t>(key->size));
    const auto text=std::string_view(value->data(),static_cast<std::size_t>(value->size));
    try {
        if(encoding==LocalizationEncoding::utf8&&!valid_utf8(text)) {
            diagnose("localization",context->line,key_text,0,"invalid UTF-8");
            return;
        }
        const auto decoded=normalize_legacy_text(text,LegacyHint::localization_yml);
        if(decoded.error!=LegacyError::none) {
            diagnose("localization",context->line,key_text,decoded.error_offset,legacy_error_name(decoded.error));return;
        }
        if(decoded.modified) {
            // The native registration routine copies both C strings into its
            // collection; this buffer is borrowed only for the duration of it.
            register_imported_text(context->collection,key->data(),decoded.text.c_str(),
                                   context->line,version,context->replace);
            record(decoded,localization);
        } else if(valid_utf8(text)) {
            register_imported_text(context->collection,key->data(),value->data(),
                                   context->line,version,context->replace);
        } else diagnose("localization",context->line,key_text,0,"invalid UTF-8");
    } catch(...) {diagnose("localization",context->line,key_text,0,"text import failed");}
}
bool convert_legacy_script_token(NativeScriptLexer* lexer) noexcept {
    try {
        std::size_t length=0;while(length<sizeof(lexer->text)&&lexer->text[length]) ++length;
        const auto before=std::string_view(lexer->text,length);
        if(!valid_utf8(before)) note_lexer_raw_bytes(lexer);
        const auto decoded=import_legacy_script_buffer(lexer->text,sizeof(lexer->text),lexer->token_type,lexer_hint(lexer),lexer);
        if(decoded.error!=LegacyError::none) {
            script_error(lexer,decoded.error_offset,legacy_error_name(decoded.error));lexer->text[0]=0;return false;
        }
        if(decoded.cp1252_overflow) { ++cp1252_overflow; note_lexer_raw_bytes(lexer); return true; }
        if(decoded.modified||decoded.sequences) {
            if(decoded.wrapped) ++script_wrapped;
            if(decoded.raw) ++script_raw;
            if(decoded.cp1252) ++script_cp1252;
            record(decoded,script);
        }
        return true;
    } catch(...) {script_error(lexer,0,"text import failed");lexer->text[0]=0;return false;}
}
bool convert_legacy_binary_token(NativeScriptLexer* lexer) noexcept {
    try {
        const auto decoded=import_legacy_binary_buffer(lexer->text,sizeof(lexer->text),lexer->token_type,LegacyHint::binary_save,lexer);
        if(decoded.error!=LegacyError::none) {
            script_error(lexer,decoded.error_offset,legacy_error_name(decoded.error),"binary token");return false;
        }
        if(decoded.cp1252_overflow) { ++cp1252_overflow; return true; }
        if(decoded.modified||decoded.sequences) {
            if(decoded.raw) ++binary_raw;
            if(decoded.cp1252) ++binary_cp1252;
            record(decoded,binary);
        }
        return true;
    } catch(...) {
        script_error(lexer,0,"text import failed","binary token");lexer->text[0]=0;return false;
    }
}
int read_legacy_binary_token(NativeScriptLexer* lexer) {
    const auto result=original_binary_token(lexer);
    if(!result||!convert_legacy_binary_token(lexer)) return 0;
    return result;
}
int read_legacy_script_token(NativeScriptLexer* lexer) {
    const auto result=original_script_token(lexer);
    if(!result||!convert_legacy_script_token(lexer)) return 0;
    return result;
}
}
