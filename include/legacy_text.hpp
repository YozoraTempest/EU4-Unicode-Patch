#pragma once
#include "../core/include/eu4text/legacy_text.hpp"

namespace eu4unicode {
void reset_lexer_hint(const void* lexer,bool utf8_bom) noexcept;
LegacyHint lexer_hint(const void* lexer) noexcept;
void note_lexer_raw_bytes(const void* lexer) noexcept;
bool lexer_seen_raw_bytes(const void* lexer) noexcept;
void record_legacy_consumer_fallback() noexcept;
std::uint64_t legacy_consumer_fallback_count() noexcept;
// Native text and binary lexers expose completed tokens in a fixed buffer.
// Decode atomically and clear a rejected token before the engine can consume it.
LegacyText import_legacy_script_buffer(char* buffer,std::size_t capacity,unsigned token_type,
                                       LegacyHint hint=LegacyHint::script_auto,const void* lexer=nullptr);
LegacyText import_legacy_binary_buffer(char* buffer,std::size_t capacity,unsigned token_type,
                                       LegacyHint hint=LegacyHint::binary_save,const void* lexer=nullptr);
}
