#include "legacy_text.hpp"
#include "unicode_text.hpp"
#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>

namespace eu4unicode {
namespace {
constexpr std::array<std::uint32_t,32> cp1252={
    0x20ac,0x81,0x201a,0x192,0x201e,0x2026,0x2020,0x2021,
    0x2c6,0x2030,0x160,0x2039,0x152,0x8d,0x17d,0x8f,
    0x90,0x2018,0x2019,0x201c,0x201d,0x2022,0x2013,0x2014,
    0x2dc,0x2122,0x161,0x203a,0x153,0x9d,0x17e,0x178};
struct LexerHintSlot {
    const void* lexer=nullptr;
    LegacyHint hint=LegacyHint::script_auto;
    bool raw_bytes=false;
    std::uint64_t age=0;
};
thread_local std::array<LexerHintSlot,16> lexer_hints{};
thread_local std::uint64_t lexer_hint_age=0;
std::atomic<std::uint64_t> consumer_fallbacks{0};

LexerHintSlot* find_lexer_hint(const void* lexer) noexcept {
    if(!lexer) return nullptr;
    for(auto& slot:lexer_hints) if(slot.lexer==lexer) return &slot;
    return nullptr;
}
LexerHintSlot* acquire_lexer_hint(const void* lexer) noexcept {
    if(auto* slot=find_lexer_hint(lexer)) return slot;
    auto* oldest=&lexer_hints[0];
    for(auto& slot:lexer_hints) {
        if(!slot.lexer) return &slot;
        if(slot.age<oldest->age) oldest=&slot;
    }
    oldest->lexer=lexer;oldest->hint=LegacyHint::script_auto;oldest->raw_bytes=false;
    return oldest;
}
void touch_lexer_hint(LexerHintSlot& slot) noexcept { slot.age=++lexer_hint_age; }


bool payload_byte(std::uint32_t scalar,unsigned& byte) {
    if(scalar<0x80||(scalar>=0xa0&&scalar<=0xff)) {byte=scalar;return true;}
    for(unsigned i=0;i<cp1252.size();++i) if(cp1252[i]==scalar) {byte=0x80+i;return true;}
    return false;
}

bool strict_cp1252_wrapped(std::string_view text) noexcept {
    for(std::size_t i=0;i<text.size();) {
        const auto marker=static_cast<unsigned char>(text[i]);
        if(marker<0x10||marker>0x13) {
            const auto scalar=decode(text.substr(i));
            if(!scalar.valid) return false;
            i+=scalar.bytes;
            continue;
        }
        ++i;
        for(int payload=0;payload<2;++payload) {
            if(i>=text.size()) return false;
            const auto byte=static_cast<unsigned char>(text[i]);
            if(byte>=0x10&&byte<=0x13) return false;
            const auto scalar=decode(text.substr(i));
            unsigned ignored=0;
            if(!scalar.valid||!payload_byte(scalar.value,ignored)) return false;
            i+=scalar.bytes;
        }
    }
    return true;
}

LegacyText decode_cp1252_mixed(std::string_view text) {
    LegacyText result;
    result.text.reserve(text.size());
    for(std::size_t i=0;i<text.size();) {
        const auto scalar=decode(text.substr(i));
        if(scalar.valid) {
            result.text.append(text.substr(i,scalar.bytes));i+=scalar.bytes;
        } else {
            result.text+=encode(cp1252_scalar(static_cast<unsigned char>(text[i])));
            ++i;result.modified=true;result.cp1252=true;
        }
    }
    return result;
}
LegacyText decode_wrapped(std::string_view text,LegacyHint hint,bool lexer_raw_bytes) {
    const bool text_valid=valid_utf8(text);
    if((hint==LegacyHint::script_auto||hint==LegacyHint::binary_save||hint==LegacyHint::consumer_guard)&&
       lexer_raw_bytes&&!text_valid) {
        const auto raw=decode_legacy_text(text,LegacyPayload::raw_bytes);
        if(raw.error==LegacyError::none) return raw;
    }
    const auto cp=decode_legacy_text(text,LegacyPayload::cp1252_in_utf8);
    const auto raw=decode_legacy_text(text,LegacyPayload::raw_bytes);
    if((hint==LegacyHint::script_auto||hint==LegacyHint::binary_save||hint==LegacyHint::consumer_guard)&&
       !strict_cp1252_wrapped(text)) return raw;

    if(cp.error==LegacyError::none&&
       (hint==LegacyHint::script_utf8_bom||hint==LegacyHint::localization_yml||
        ((hint==LegacyHint::script_auto||hint==LegacyHint::binary_save||hint==LegacyHint::consumer_guard)&&
         text_valid))) {
        return cp;
    }
    if(!text_valid||cp.error!=LegacyError::none) {
        if(raw.error==LegacyError::none) return raw;
        if(cp.error!=LegacyError::none) return cp;
        return raw;
    }
    return cp;
}
LegacyText import_token_buffer(char* buffer,std::size_t capacity,LegacyHint hint,const void* lexer) {
    LegacyText result;
    const auto end=static_cast<const char*>(std::memchr(buffer,0,capacity));
    if(!end) {result.error=LegacyError::unterminated_token;}
    else {
        const std::string_view value(buffer,static_cast<std::size_t>(end-buffer));
        if(contains_legacy_escape(value)) {
            result=decode_wrapped(value,hint,lexer_seen_raw_bytes(lexer));
            if(result.error==LegacyError::none) {
                result.modified=result.sequences!=0||result.text!=value;
                result.wrapped=result.sequences!=0;
                const auto cp=decode_legacy_text(value,LegacyPayload::cp1252_in_utf8);
                result.cp1252=cp.error==LegacyError::none&&result.text==cp.text;
                result.raw=result.wrapped&&!result.cp1252;
            }
        } else result=normalize_legacy_text(value,hint);
        if(contains_legacy_escape(value)) {
            result.wrapped=result.error==LegacyError::none;
            if(result.error==LegacyError::none&&result.text.size()>=capacity)
                result.error=LegacyError::token_overflow;
        } else if(result.modified&&result.text.size()>=capacity) {
            result.text.clear();
            result.error=LegacyError::none;
            result.cp1252_overflow=true;
            result.modified=true;
            return result;
        }
    }
    if(result.error!=LegacyError::none) {if(capacity) buffer[0]=0;}
    else if(result.modified) std::memcpy(buffer,result.text.c_str(),result.text.size()+1);
    return result;
}
}
std::uint32_t cp1252_scalar(unsigned char byte) noexcept {
    return byte<0x80||byte>=0xa0?byte:cp1252[byte-0x80];
}
bool contains_legacy_escape(std::string_view text) noexcept {
    return text.find_first_of("\x10\x11\x12\x13")!=std::string_view::npos;
}
bool has_non_format_legacy_bytes(std::string_view text) noexcept {
    if(contains_legacy_escape(text)) return true;
    if(valid_utf8(text)) return false;
    for(const auto byte: text) {
        const auto value=static_cast<unsigned char>(byte);
        if(value>=0x80&&value!=0xa3&&value!=0xa4&&value!=0xa7) return true;
    }
    return false;
}
LegacyText decode_legacy_text(std::string_view text,LegacyPayload payload) {
    LegacyText result;
    if(!contains_legacy_escape(text)&&payload==LegacyPayload::raw_bytes) {
        result.text.assign(text);return result;
    }
    result.text.reserve(text.size());
    std::uint32_t high_surrogate=0;
    std::size_t surrogate_offset=0;
    const auto fail=[&](LegacyError error,std::size_t offset) {
        result.error=error;result.error_offset=offset;result.text.clear();
    };
    std::size_t i=0;
    while(i<text.size()) {
        const auto start=i;
        const auto marker=static_cast<unsigned char>(text[i]);
        if(marker<0x10||marker>0x13) {
            if(high_surrogate) {fail(LegacyError::unpaired_surrogate,surrogate_offset);return result;}
            const auto scalar=decode(text.substr(i));
            if(scalar.valid) {
                result.text.append(text.substr(i,scalar.bytes));i+=scalar.bytes;
            } else if(payload==LegacyPayload::raw_bytes) {
                result.text+=encode(cp1252_scalar(marker));++i;
            } else {fail(LegacyError::invalid_utf8,i);return result;}
            continue;
        }
        ++i;
        unsigned bytes[2]{};
        for(auto& byte:bytes) {
            if(i==text.size()) {fail(LegacyError::truncated_escape,start);return result;}
            if(payload==LegacyPayload::raw_bytes) byte=static_cast<unsigned char>(text[i++]);
            else {
                const auto scalar=decode(text.substr(i));
                if(!scalar.valid) {fail(LegacyError::invalid_utf8,i);return result;}
                if(!payload_byte(scalar.value,byte)) {fail(LegacyError::invalid_payload,i);return result;}
                i+=scalar.bytes;
            }
        }
        constexpr int shifts[]={0,-0xe,0x900,0x8f2};
        const int unit=static_cast<int>((bytes[1]<<8)+bytes[0])+shifts[marker-0x10];
        if(unit<0x100||unit>0xffff) {fail(LegacyError::invalid_unit,start);return result;}
        auto scalar=static_cast<std::uint32_t>(unit);
        ++result.sequences;
        if(scalar>0xe100&&scalar<0xea00) {scalar-=0xe000;++result.relocated;}
        if(high_surrogate) {
            if(scalar<0xdc00||scalar>0xdfff) {fail(LegacyError::unpaired_surrogate,surrogate_offset);return result;}
            result.text+=encode(0x10000+((high_surrogate-0xd800)<<10)+scalar-0xdc00);
            high_surrogate=0;
        } else if(scalar>=0xd800&&scalar<=0xdbff) {
            high_surrogate=scalar;surrogate_offset=start;
        } else if(scalar>=0xdc00&&scalar<=0xdfff) {
            fail(LegacyError::unpaired_surrogate,start);return result;
        } else result.text+=encode(scalar);
    }
    if(high_surrogate) fail(LegacyError::unpaired_surrogate,surrogate_offset);
    return result;
}
LegacyText normalize_legacy_text(std::string_view text,LegacyHint hint) {
    if(!contains_legacy_escape(text)) {
        if(valid_utf8(text)) {LegacyText result;result.text.assign(text);return result;}
        return decode_cp1252_mixed(text);
    }
    auto result=decode_wrapped(text,hint,false);
    if(result.error==LegacyError::none) {
        result.modified=result.sequences!=0||result.text!=text;
        result.wrapped=result.sequences!=0;
        const auto cp=decode_legacy_text(text,LegacyPayload::cp1252_in_utf8);
        result.cp1252=cp.error==LegacyError::none&&result.text==cp.text;
        result.raw=result.wrapped&&!result.cp1252;
    }
    return result;
}
void reset_lexer_hint(const void* lexer,bool utf8_bom) noexcept {
    if(!lexer) return;
    auto& slot=*acquire_lexer_hint(lexer);
    slot.lexer=lexer;slot.hint=utf8_bom?LegacyHint::script_utf8_bom:LegacyHint::script_auto;
    slot.raw_bytes=false;touch_lexer_hint(slot);
}
LegacyHint lexer_hint(const void* lexer) noexcept {
    if(const auto* slot=find_lexer_hint(lexer)) return slot->hint;
    return LegacyHint::script_auto;
}
void note_lexer_raw_bytes(const void* lexer) noexcept {
    if(!lexer) return;
    auto& slot=*acquire_lexer_hint(lexer);
    slot.lexer=lexer;slot.raw_bytes=true;touch_lexer_hint(slot);
}
bool lexer_seen_raw_bytes(const void* lexer) noexcept {
    if(const auto* slot=find_lexer_hint(lexer)) return slot->raw_bytes;
    return false;
}
void record_legacy_consumer_fallback() noexcept { consumer_fallbacks.fetch_add(1,std::memory_order_relaxed); }
std::uint64_t legacy_consumer_fallback_count() noexcept { return consumer_fallbacks.load(std::memory_order_relaxed); }
LegacyText import_legacy_script_buffer(char* buffer,std::size_t capacity,unsigned token_type,LegacyHint hint,const void* lexer) {
    if(token_type!=2&&token_type!=15) return {};
    return import_token_buffer(buffer,capacity,hint,lexer);
}
LegacyText import_legacy_binary_buffer(char* buffer,std::size_t capacity,unsigned token_type,LegacyHint hint,const void* lexer) {
    if(token_type!=12&&token_type!=15) return {};
    return import_token_buffer(buffer,capacity,hint,lexer);
}
const char* legacy_error_name(LegacyError error) noexcept {
    switch(error) {
    case LegacyError::none:return "none";
    case LegacyError::invalid_utf8:return "invalid UTF-8";
    case LegacyError::truncated_escape:return "truncated legacy escape";
    case LegacyError::invalid_payload:return "invalid CP1252 payload character";
    case LegacyError::invalid_unit:return "invalid legacy UTF-16 unit";
    case LegacyError::unpaired_surrogate:return "unpaired legacy surrogate";
    case LegacyError::unterminated_token:return "unterminated script token";
    case LegacyError::token_overflow:return "converted script token exceeds native buffer";
    }
    return "unknown legacy decoding error";
}
}
