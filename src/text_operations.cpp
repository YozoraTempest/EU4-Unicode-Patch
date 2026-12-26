#include "text_operations.hpp"
#include "formatted_text_cache.hpp"
#ifdef _WIN32
#include <icu.h>
#else
#include <unicode/uchar.h>
#endif
#include <algorithm>
#include <stdexcept>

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

std::optional<std::string> ellipsize(std::string_view body,std::size_t budget,bool compact=false) {
    const auto dots=compact?"…":"...";
    const auto prefix_budget=budget-(compact?1:3);
    if(body.size()<=budget&&body.find_first_of("\xa3\xa4")==body.npos) return std::nullopt;
    if(std::all_of(body.begin(),body.end(),[](unsigned char c){return c<128&&c!='@'&&c!='{';})) {
        if(body.size()<=budget) return std::nullopt;
        return std::string(body.substr(0,prefix_budget))+dots;
    }

    thread_local FormattedTextCache cache;
    std::shared_ptr<const FormattedText> layout;
    // If ICU cannot prepare a boundary iterator the engine still owns a
    // complete, displayable name. Never hand an ICU exception to the caller.
    try {layout=cache.get(body);}
    catch(const std::runtime_error&) {return std::nullopt;}
    const auto& boundaries=layout->prefixes();
    auto boundary=boundaries.begin();
    std::size_t used=0,cut=0;
    int cluster=0;
    std::size_t colors=0,cut_colors=0;
    for(std::size_t i=0;i<body.size();) {
        const auto unit=native_text_unit(body,i);
        if(unit.kind==TextUnitKind::color) {
            if(body[unit.end-1]!='!') ++colors;
            else if(colors) --colors;
        } else cluster=std::max(cluster,columns(unit));
        i=unit.end;
        while(boundary!=boundaries.end()&&*boundary<i) ++boundary;
        if(!cluster||boundary==boundaries.end()||*boundary!=i) continue;
        used+=cluster;
        cluster=0;
        if(used<=prefix_budget) {cut=i;cut_colors=colors;}
        if(used>budget) {
            std::string result(body.substr(0,cut));
            result.append(dots);
            // Preserve exactly the resets that closed retained text. A run
            // of colour codes may have one reset; a discarded inner span
            // consumes its own reset. Keep each command's original encoding.
            std::size_t nested=0;
            for(auto j=cut;cut_colors&&j<body.size();) {
                const auto tail=native_text_unit(body,j);
                j=tail.end;
                if(tail.kind!=TextUnitKind::color) continue;
                if(body[j-1]!='!') ++nested;
                else if(nested) --nested;
                else {
                    result.append(body.substr(tail.begin,j-tail.begin));
                    --cut_colors;
                }
            }
            return result;
        }
    }
    return std::nullopt;
}

// A compound modifier has a numeric value after *each* name. Leaving just
// the final suffix outside the budget lets the next native fitting pass cut
// through it. Reserve the original values, styles and separators first.
std::optional<std::string> compound_label(std::string_view source,std::size_t budget) {
    struct Field {std::string_view name,suffix;std::size_t width;};
    std::vector<Field> fields;
    std::size_t fixed=0,total=0;
    bool wide=false;
    for(std::size_t begin=0;begin<source.size();) {
        const auto colon=source.find(':',begin);
        if(colon==source.npos||colon==begin) return std::nullopt;
        const auto separator=source.find(", ",colon);
        const auto end=separator==source.npos?source.size():separator+2;
        Field field{source.substr(begin,colon-begin),source.substr(colon,end-colon),0};
        bool numeric=false;
        for(auto i=begin;i<end;) {
            const auto unit=native_text_unit(source,i);
            i=unit.end;
            if(unit.kind==TextUnitKind::color) continue;
            const auto width=columns(unit);
            if(unit.begin<colon) {
                field.width+=width;
                wide|=unit.kind==TextUnitKind::glyph&&width==2;
            } else {
                fixed+=width;
                numeric|=unit.scalar>='0'&&unit.scalar<='9';
            }
        }
        if(!numeric||!field.width) return std::nullopt;
        total+=field.width;
        fields.push_back(field);
        begin=end;
    }
    if(!wide||fields.size()<2||total+fixed<=budget||fixed+3*fields.size()>budget)
        return std::nullopt;
    std::string result;
    auto available=budget-fixed,remaining=fields.size();
    for(const auto& field:fields) {
        const auto share=std::min(field.width,available/remaining);
        const auto name=ellipsize(field.name,share,true);
        result.append(name?std::string_view(*name):field.name);
        result.append(field.suffix);
        available-=share;
        --remaining;
    }
    return result;
}
}

std::optional<std::string> abbreviated_label(std::string_view source,int limit,LabelKind kind) {
    if(limit<3) return std::nullopt;
    const auto budget=static_cast<std::size_t>(limit);
    if(kind==LabelKind::name) return ellipsize(source,budget);
    const auto colon=source.rfind(':');
    if(colon==source.npos) return std::nullopt;
    if(source.find(':')!=colon&&source.find(", ")!=source.npos)
        if(auto combined=compound_label(source,budget)) return combined;
    auto label=ellipsize(source.substr(0,colon),budget);
    if(label) label->append(source.substr(colon));
    return label;
}
}
