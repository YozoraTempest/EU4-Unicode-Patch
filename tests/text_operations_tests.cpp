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
    check(name("A£adm£BBBBB",6)=="A£adm£...","icon cut");
    check(name("A@FRABBBBB",6)=="A@FRA...","flag cut");
    check(name("A\xb7中abcdef",5)=="A\xb7...","mixed encoding offset");
    check(idea("Long modifier: +10%",8)=="Long ...: +10%","modifier suffix");
    check(!idea("无冒号的完整说明",5),"no suffix");
    check(idea("甲: 乙丙丁戊己庚: +5%",9)=="甲: 乙...: +5%","last colon");
    check(!idea("文艺使节威望: +10%",27),"short modifier");
    check(FormattedText("城£adm£港").prefix(7)==3,"hard byte boundary cut an icon");
    std::cout<<"PASS: condition grammar and display budgets\n";
}
