#include "linux/native.hpp"
#include "linux/plugin_runtime.hpp"
#include "unicode_search.hpp"
#include "unicode_text.hpp"
#include "legacy_text.hpp"
#include "search_resources.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <iterator>
#include <string_view>
#include <atomic>
#include <string>

namespace eu4unicode::linux_native {
namespace {
SafetyHookInline *find_hook=nullptr,*distance_hook=nullptr,*lower_hook=nullptr,*clean_hook=nullptr;
std::atomic<unsigned long long> matches{0};
bool search_normalization(std::uintptr_t caller) noexcept {
    constexpr std::uintptr_t sites[]={0x1cacbc4,0x1cacbcc,0x1cacbf6,0x1cacbfe,
        0x1cacd94,0x1cacd9c,0x1cacef6,0x1cacefe,0x1cad042,0x1cad04c,
        0x1a8bcdb,0x1a8bce3,0x1a87fc9,0x1a87fd1};
    return std::find(std::begin(sites),std::end(sites),caller)!=std::end(sites);
}
void normalize(String* value,SafetyHookInline* original,std::uintptr_t caller) {
    if(!search_normalization(caller)) { original->call<void>(value);return; }
    const auto converted=normalize_legacy_text(value->view(),LegacyHint::consumer_guard);
    if(converted.error!=LegacyError::none) { original->call<void>(value);return; }
    if(converted.modified) eu4unicode::record_legacy_consumer_fallback();
    const auto key=latin_search_key(converted.text);
    reinterpret_cast<void*(*)(void*,std::size_t,std::size_t,const char*,std::size_t)>(
        0x25a3f30)(value,0,value->size,key.data(),key.size());
}
void lower(String* value) {
    normalize(value,lower_hook,reinterpret_cast<std::uintptr_t>(__builtin_return_address(0)));
}
void clean(String* value) {
    normalize(value,clean_hook,reinterpret_cast<std::uintptr_t>(__builtin_return_address(0)));
}
int find(const String* name,const String* query,int start) {
    const auto caller=reinterpret_cast<std::uintptr_t>(__builtin_return_address(0));
    if(caller!=0x1a8bcf5&&caller!=0x1cad0d1&&caller!=0x1cad166)
        return find_hook->call<int>(name,query,start);
    try {
    if(start<0||static_cast<std::size_t>(start)>name->size) return -1;
    const auto converted_name=normalize_legacy_text(name->view().substr(start),LegacyHint::consumer_guard);
    const auto converted_query=normalize_legacy_text(query->view(),LegacyHint::consumer_guard);
    if(converted_name.error!=LegacyError::none||converted_query.error!=LegacyError::none) return -1;
    if(converted_name.modified||converted_query.modified) eu4unicode::record_legacy_consumer_fallback();
    const auto candidate=std::string_view(converted_name.text);
    const auto query_text=std::string_view(converted_query.text);
    bool found;
    if(caller==0x1a8bcf5) found=display_search_contains(candidate,query_text);
    else {
        // Goto's Find branch is the strict filter or its preferred substring
        // tier. Tolerant pinyin belongs in the following native distance tier;
        // treating it as a direct hit bypasses ranking and exact-only mode.
        const auto quality=display_search_distance(candidate,query_text);
        found=quality>=0&&quality<=1;
    }
    if(found) matches.fetch_add(1,std::memory_order_relaxed);
    // Verified consumers use only found/not-found, never the returned offset.
    return found?0:-1;
    } catch(...) { return -1; }
}
int distance(const String* name,const String* query) {
    const auto caller=reinterpret_cast<std::uintptr_t>(__builtin_return_address(0));
    if(caller!=0x1cad1e1&&caller!=0x1cad206)
        return distance_hook->call<int>(name,query);
    try {
    const auto normalized_name=normalize_legacy_text(name->view(),LegacyHint::consumer_guard);
    const auto normalized_query=normalize_legacy_text(query->view(),LegacyHint::consumer_guard);
    if(normalized_name.error!=LegacyError::none||normalized_query.error!=LegacyError::none) return -1;
    if(normalized_name.modified||normalized_query.modified) eu4unicode::record_legacy_consumer_fallback();
    const auto matched=display_search_distance(normalized_name.text,normalized_query.text);
    if(matched>=0) return matched;
    const auto keys=display_search_latin_keys(normalized_name.text,normalized_query.text);
    const auto name_key=borrowed_string(keys.first),query_key=borrowed_string(keys.second);
    return distance_hook->call<int>(&name_key,&query_key);
    } catch(...) { return -1; }
}
}
void prepare_search(Hooks& hooks) {
    try {
        const auto custom=load_search_resources(resource_directory());
        const auto options=search_options();
        log("Search resources loaded: custom-dictionary=%d typo-tolerance=%d fuzzy-pinyin=%d",
            custom,options.typo_tolerance,options.fuzzy_pinyin);
    } catch(const std::exception& error) {log("Search resources rejected: %s",error.what());}
    verify_site(0x25a3f30);
    // OnFilterOpinions normalizes the query before the result loop sees it.
    // Its bytewise Latin-1 cleanup must share the candidate's UTF-8 policy.
    verify_site(0x1a87fc4);verify_site(0x1a87fcc);
    find_hook=&hooks.add_inline(0x254c402,reinterpret_cast<void*>(find));
    distance_hook=&hooks.add_inline(0x2557227,reinterpret_cast<void*>(distance));
    lower_hook=&hooks.add_inline(0x254ceb2,reinterpret_cast<void*>(lower));
    clean_hook=&hooks.add_inline(0x254cd44,reinterpret_cast<void*>(clean));
    log("Chinese and pinyin country/province search prepared");
}
}
