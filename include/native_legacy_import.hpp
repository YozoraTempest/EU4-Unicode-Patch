#pragma once
#include "engine_string.hpp"
#include "yaml_input.hpp"
#include "native_script_bom.hpp"
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace eu4unicode {
struct NativeLocalizationContext {
    int line;
    bool replace;
    char padding[11];
    void* collection;
};
static_assert(offsetof(NativeLocalizationContext,collection)==16);
using NativeTextRegistration=void(*)(void*,const char*,const char*,int,int,bool);
using NativeScriptTokenRead=int(*)(NativeScriptLexer*);
using LegacyImportDiagnostic=void(*)(std::string_view source,int line,
                                    std::string_view key,std::size_t offset,const char* error);
extern NativeTextRegistration register_imported_text;
extern NativeScriptTokenRead original_script_token;
extern NativeScriptTokenRead original_binary_token;
extern LegacyImportDiagnostic legacy_import_diagnostic;
struct LegacyImportCounts {
    std::uint64_t localization,script,binary,sequences,relocated,rejected;
    std::uint64_t script_wrapped,script_raw,script_cp1252,binary_raw,binary_cp1252,cp1252_overflow,consumer_fallback;
};
LegacyImportCounts legacy_import_counts() noexcept;
void record_legacy_consumer_fallback() noexcept;
void register_localization_value(const EngineString* key,const EngineString* value,int version,
                                 const NativeLocalizationContext* context,LocalizationEncoding encoding) noexcept;
void import_legacy_localization(const EngineString* key,const EngineString* value,
                               int version,int unused,const NativeLocalizationContext* context) noexcept;
// Decode only completed text tokens. The native lexer retains ownership of
// its input, token classification, fixed buffer and lookahead state.
bool convert_legacy_script_token(NativeScriptLexer* lexer) noexcept;
int read_legacy_script_token(NativeScriptLexer* lexer);
bool convert_legacy_binary_token(NativeScriptLexer* lexer) noexcept;
int read_legacy_binary_token(NativeScriptLexer* lexer);
}
