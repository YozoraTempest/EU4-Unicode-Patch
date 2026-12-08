#include "linux/script_legacy.hpp"
#include "legacy_text.hpp"
#include "unicode_text.hpp"
#include <atomic>
#include <cstddef>
#include <cstring>
#include <string_view>
namespace eu4unicode::linux_native {
namespace {
SafetyHookInline* token_hook=nullptr;
SafetyHookInline* binary_hook=nullptr;
std::atomic<unsigned long long> imported{0},sequences{0},rejected{0};
std::atomic<unsigned long long> binary_imported{0},binary_sequences{0},binary_rejected{0};
std::atomic<unsigned long long> script_wrapped{0},script_raw{0},script_cp1252{0},binary_raw{0},binary_cp1252{0},cp1252_overflow{0};
int token(ScriptLexer* lexer) {
    const auto result=token_hook->call<int>(lexer);
    return result&&import_script_token(*lexer)?result:0;
}
int binary_token(ScriptLexer* lexer) {
    const auto result=binary_hook->call<int>(lexer);
    return result&&import_binary_token(*lexer)?result:0;
}
}
bool import_script_token(ScriptLexer& lexer) noexcept {
    try {
        const auto before=std::string_view(lexer.text,strnlen(lexer.text,sizeof(lexer.text)));
        if(!valid_utf8(before)) note_lexer_raw_bytes(&lexer);
        const auto result=import_legacy_script_buffer(lexer.text,sizeof(lexer.text),lexer.token_type,lexer_hint(&lexer),&lexer);
        if(result.error!=LegacyError::none) {
            int line=0;
            if(lexer.input) std::memcpy(&line,static_cast<const char*>(lexer.input)+8,sizeof(line));
            if(rejected.fetch_add(1)<10) log("Script legacy rejected line=%d offset=%zu error=%s",
                line,result.error_offset,legacy_error_name(result.error));
            return false;
        }
        if(result.cp1252_overflow) { ++cp1252_overflow; note_lexer_raw_bytes(&lexer); return true; }
        if(result.modified||result.sequences) {
            ++imported;sequences.fetch_add(result.sequences);
            if(result.wrapped) ++script_wrapped;
            if(result.raw) ++script_raw;
            if(result.cp1252) ++script_cp1252;
        }
        return true;
    } catch(...) {lexer.text[0]=0;++rejected;return false;}
}
bool import_binary_token(ScriptLexer& lexer) noexcept {
    try {
        const auto result=import_legacy_binary_buffer(lexer.text,sizeof(lexer.text),lexer.token_type,LegacyHint::binary_save,&lexer);
        if(result.error!=LegacyError::none) {
            if(binary_rejected.fetch_add(1)<10) log("Binary legacy rejected offset=%zu error=%s",
                result.error_offset,legacy_error_name(result.error));
            return false;
        }
        if(result.cp1252_overflow) { ++cp1252_overflow; note_lexer_raw_bytes(&lexer); return true; }
        if(result.modified||result.sequences) {
            ++binary_imported;binary_sequences.fetch_add(result.sequences);
            if(result.raw) ++binary_raw;
            if(result.cp1252) ++binary_cp1252;
        }
        return true;
    } catch(...) {lexer.text[0]=0;++binary_rejected;return false;}
}
void prepare_script_legacy(Hooks& hooks) {
    token_hook=&hooks.add_inline(0x255e44e,reinterpret_cast<void*>(token));
    binary_hook=&hooks.add_inline(0x255ecca,reinterpret_cast<void*>(binary_token));
}
void report_script_legacy_counts() noexcept {
    log("Native legacy script tokens=%llu sequences=%llu rejected=%llu",imported.load(),sequences.load(),rejected.load());
    log("Native legacy binary tokens=%llu sequences=%llu rejected=%llu",binary_imported.load(),binary_sequences.load(),binary_rejected.load());
    log("Native legacy script wrapped=%llu raw=%llu cp1252=%llu binary_raw=%llu binary_cp1252=%llu cp1252_overflow=%llu consumer_fallback=%llu",
        script_wrapped.load(),script_raw.load(),script_cp1252.load(),binary_raw.load(),binary_cp1252.load(),cp1252_overflow.load(),legacy_consumer_fallback_count());
}
}
