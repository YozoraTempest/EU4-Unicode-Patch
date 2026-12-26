#include "text_operations.hpp"
#include "formatted_text.hpp"
#include <cstdlib>
#include <iostream>
#include <string>
using namespace eu4unicode;
namespace {
void check(bool ok,const char* message) {
    if(!ok) {std::cerr<<"FAIL: "<<message<<'\n';std::exit(1);}
}
}
int main() {
    for(const auto cp:{0xe3u,0xe4u,0xe7u,0x53e3u,0x5927u,0x53e4u,0x20023u})
        check(!inspect_format_byte(cp,encode(cp).size()),"glyph mistaken for a format lead");
    for(const auto cp:{0xa3u,0xa4u,0xa7u})
        check(inspect_format_byte(cp,1)&&inspect_format_byte(cp,2),"missing native or UTF-8 command");
    check(decode_mixed("\x93").value==0x201c&&decode_mixed("\x93").bytes==1,"Windows-1252 mapping");
    check(FormattedText("\x93港口\x94").visible_text()=="“港口”","mixed visible text");
    std::string scratch="§Y口古大çäã£adm|1£ @TAG ¤2§! £5, §正文";
    const auto native=native_marker_text(scratch,scratch);
    check(native=="\xa7Y口古大çäã\xa3" "adm|1\xa3 @TAG \xa4" "2\xa7! £5, §正文","normalization alias or literal lost");
    check(native_marker_text(native,scratch)==native,"normalization not idempotent");
    std::string long_text;
    for(int i=0;i<128;++i) long_text+="甲「乙」丙，丁§!\r\n";
    const FormattedText lines(long_text);
    check(!lines.wrap_after(5)&&!lines.wrap_after(8)&&lines.wrap_after(11),"opening or closing punctuation");
    check(!lines.wrap_after(14)&&lines.wrap_after(17)&&lines.wrap_after(20),"word submission before hard break");
    const std::string head="\xa3" "no ";
    for(const std::string body:{"海口有船","正门","棉布","口yes 伪条件","𠀣","古大控","çäã","图£adm£标","§Y口§!*","£5"}) {
        const auto s=head+body+"\n£yes 据点";
        auto p=condition_parts(s);
        check(p.size()==2&&p[0]=="no "+body+"\n"&&p[1]=="yes 据点","lost a condition or split a scalar");
    }
    const std::string flags="\xa3" "yes §G城§! £adm|1£ @FRA \xa3" "dip\xa3\xa3" "no 野外*";
    const auto parts=condition_parts(flags);
    check(parts.size()==2&&parts[0]=="yes §G城§! £adm|1£ @FRA \xa3" "dip\xa3"&&parts[1]=="no 野外*","compiled and UTF-8 icons");
    check(condition_parts("abc£no£yes x").size()==1,"closing marker became a prefix");
    check(condition_parts("普通£adm£文本").front()=="普通£adm£文本","ordinary icon lost");
    check(condition_parts("£yes first£no second").size()==2,"adjacent conditions");
    check(condition_parts("£no 前\xb7后\xa3" "yes 末").size()==2,"mixed bytes");
    const auto name=[](std::string_view s,int n){return abbreviated_label(s,n,LabelKind::name);};
    const auto idea=[](std::string_view s,int n){return abbreviated_label(s,n,LabelKind::modifier);};
    check(name("English banner",10)=="English...","English byte budget changed");
    check(!name("abc",3)&&!name("abcd",2)&&name("abcd",3)=="...","short budgets");
    check(!name("1紫金北路第一骑兵卫队",21),"fitting CJK name cut");
    check(name("1紫金北路第一骑兵卫队增援",21)=="1紫金北路第一骑兵...","numbered CJK name");
    check(name("a\u0301bcdefg",5)=="a\u0301b...","combining mark split");
    check(name("甲👩‍🚀乙丙丁",7)=="甲👩‍🚀...","emoji cluster split");
    check(name("1🇫🇷1234567",6)=="1🇫🇷...","regional pair split");
    check(name("§Y红蓝绿白§!",6)=="§Y红...§!","unclosed UTF-8 color");
    check(name("\xa7Y红蓝绿白\xa7!",6)=="\xa7Y红...\xa7!","unclosed native color");
    check(name("§Y\xa7G红蓝绿白\xa7!§!",6)=="§Y\xa7G红...\xa7!§!","nested mixed resets");
    check(name("§R§Y红蓝绿白§!",6)=="§R§Y红...§!","extra reset added");
    check(name("§Y红蓝\xa7G绿白\xa7!§!",6)=="§Y红...§!","discarded style leaked");
    check(name("A£adm£BBBBB",6)=="A£adm£...","icon cut");
    check(name("A@FRABBBBB",6)=="A@FRA...","flag cut");
    check(name("A\xb7中abcdef",5)=="A\xb7...","mixed encoding offset");
    check(idea("Long modifier: +10%",8)=="Long ...: +10%","modifier suffix");
    check(!idea("无冒号的完整说明",5),"no suffix");
    check(idea("甲: 乙丙丁戊己庚: +5%",9)=="甲: 乙...: +5%","last colon");
    check(!idea("文艺使节威望: +10%",27),"short modifier");
    check(!idea("甲乙e\u0301, 丙丁: +5%",16),"combining mark inflated compound width");
    check(!idea("甲乙👩‍🚀, 丙丁: +5%",17),"joined emoji inflated compound width");
    const std::string permission="允许编组新卫队军, 近卫军团的兵力加成: §G+25.0%§!";
    check(!idea(permission,45),"wide permission label cut");
    check(idea(permission,27)=="允许编…, 近卫军团…: §G+25.0%§!","permission consumed numeric suffix");
    const std::string pair="甲乙丙丁戊己: \xa7G+25.0%\xa7!, 海港守备新奖励: §G+25.0%§!";
    check(!idea(pair,45),"compound modifier shortened despite fitting");
    check(idea(pair,27)=="甲…: \xa7G+25.0%\xa7!, 海港…: §G+25.0%§!","compound value cut");
    check(idea("Quality: +2, Discipline: +4",15)=="Quality: +2,...: +4","English compound");
    check(FormattedText("城£adm£港").prefix(7)==3,"hard byte boundary cut an icon");
    // A column fit can still exceed a proportional font by one pixel.
    const auto measure=[](std::string_view text) {
        int pixels=0;
        for(std::size_t i=0;i<text.size();) {
            const auto unit=native_text_unit(text,i);
            if(unit.kind!=TextUnitKind::color)
                pixels+=unit.scalar=='.'?4:unit.scalar<128?7:14;
            i=unit.end;
        }
        return pixels;
    };
    const std::string narrow="1紫金北路第一骑兵卫队";
    check(!fit_label_pixels(narrow,147,true,measure),"exact pixel fit changed");
    check(fit_label_pixels(narrow,146,true,measure)=="1紫金北路第一骑兵卫...","one-pixel overflow");
    check(fit_label_pixels("ABCD EFGH...",48,true,measure)=="ABCD...","duplicated dots or space");
    check(fit_label_pixels("§Y城£adm£港口§!",40,true,measure)=="§Y城£adm£...§!","pixel icon or reset");
    check(fit_label_pixels("£adm 海岸线",26,true,measure)=="£adm ...","space-terminated icon");
    check(!fit_label_pixels("first\nsecond",15,true,measure),"multiline preview changed");
    check(!fit_label_pixels("wide",8,true,measure),"dots wider than box");
    check(fit_label_pixels("Ae\u0301BCD",40,false,measure)=="Ae\u0301...","pixel grapheme split");
    std::cout<<"PASS: condition grammar and display budgets\n";
}
