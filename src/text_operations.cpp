#include "text_operations.hpp"
#include "formatted_text_cache.hpp"
#ifdef _WIN32
#include <icu.h>
#else
#include <unicode/uchar.h>
#endif
#include <algorithm>

namespace eu4unicode {
std::vector<std::string_view> condition_parts(std::string_view source) {
    std::vector<std::string_view> parts;
    std::size_t start=0;
    for(std::size_t i=0;i<source.size();) {
        const auto unit=native_text_unit(source,i);
        if(unit.kind==TextUnitKind::icon) {
            const auto label=native_scalar_next(source,i);
            const auto name=source.substr(label,unit.end-label);
            if(name=="yes "||name=="no ") {
                if(start<i) parts.push_back(source.substr(start,i-start));
                start=label;
            }
        }
        i=unit.end;
    }
    if(start<source.size()) parts.push_back(source.substr(start));
    return parts;
}

namespace {
// A display column approximates one Latin glyph. Combining sequences and
// joined emoji consume the widest member's width, not a sum per code point.
int columns(const TextUnit& unit) {
    if(unit.kind!=TextUnitKind::glyph) return 2;
    if(unit.scalar<128) return 1;
    const auto width=u_getIntPropertyValue(unit.scalar,UCHAR_EAST_ASIAN_WIDTH);
    return width==U_EA_WIDE||width==U_EA_FULLWIDTH||
           u_hasBinaryProperty(unit.scalar,UCHAR_EMOJI_PRESENTATION)?2:1;
}
}

std::optional<std::string> abbreviated_label(std::string_view source,int limit,LabelKind kind) {
    if(limit<3) return std::nullopt;
    const auto colon=kind==LabelKind::modifier?source.rfind(':'):source.size();
    if(colon==source.npos) return std::nullopt;
    const auto body=source.substr(0,colon);
    const auto budget=static_cast<std::size_t>(limit);
    if(body.size()<=budget&&body.find_first_of("\xa3\xa4")==body.npos) return std::nullopt;
    if(std::all_of(body.begin(),body.end(),[](unsigned char c){return c<128&&c!='@'&&c!='{';})) {
        if(body.size()<=budget) return std::nullopt;
        return std::string(body.substr(0,budget-3))+"..."+std::string(source.substr(colon));
    }

    thread_local FormattedTextCache cache;
    const auto layout=cache.get(body);
    const auto& boundaries=layout->prefixes();
    auto boundary=boundaries.begin();
    std::size_t used=0,cut=0;
    int cluster=0;
    std::string_view reset,cut_reset;
    for(std::size_t i=0;i<body.size();) {
        const auto unit=native_text_unit(body,i);
        if(unit.kind==TextUnitKind::color) {
            if(body[unit.end-1]=='!') reset={};
            else reset=unit.end-i==3?"§!":"\xa7!";
        } else cluster=std::max(cluster,columns(unit));
        i=unit.end;
        while(boundary!=boundaries.end()&&*boundary<i) ++boundary;
        if(!cluster||boundary==boundaries.end()||*boundary!=i) continue;
        used+=cluster;
        cluster=0;
        if(used<=budget-3) {cut=i;cut_reset=reset;}
        if(used>budget) {
            std::string result(body.substr(0,cut));
            result.append("...");
            result.append(cut_reset);
            result.append(source.substr(colon));
            return result;
        }
    }
    return std::nullopt;
}
}
