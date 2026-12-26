#include <eu4text/formatted_text.hpp>
#include <eu4text/legacy_text.hpp>
#include <eu4text/text_operations.hpp>
#include <eu4text/unicode_editor.hpp>
#ifdef EXAMPLE_WITH_SEARCH
#include <eu4text/unicode_search.hpp>
#endif
#include <iostream>

int main() {
    using namespace eu4unicode;
    const auto text=normalize_legacy_text("\xa3" "no §Y港口§!\xb7£adm£\n£yes 首都",LegacyHint::consumer_guard);
    if(text.error!=LegacyError::none) return 1;
    const auto rows=condition_parts(text.text);
    if(rows.size()!=2||rows[0]!="no §Y港口§!·£adm£\n"||rows[1]!="yes 首都") return 2;
    const auto name=abbreviated_label("1北方远征军",8,LabelKind::name);
    if(name!="1北方...") return 3;
    if(grapheme_prefix("e\u0301x",2)!=0||FormattedText("A£dip£").prefix(4)!=1) return 4;
    const auto old=decode_legacy_text("\x10-N",LegacyPayload::raw_bytes);
    if(old.error!=LegacyError::none||old.text!="中") return 5;
#ifdef EXAMPLE_WITH_SEARCH
    if(!display_search_contains("法兰西","flx")) return 6;
#endif
    std::cout<<"External consumer passed\n";
}
