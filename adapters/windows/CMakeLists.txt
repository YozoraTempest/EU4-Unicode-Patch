# Optional, hook-free adapters for Windows hosts with their own loader.
cmake_minimum_required(VERSION 3.24)
project(EU4TextWindows LANGUAGES CXX)
if(NOT WIN32 OR NOT TARGET EU4Text::Core)
    message(FATAL_ERROR "Add core first and configure these adapters for Windows")
endif()
get_filename_component(root "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(api "${CMAKE_CURRENT_BINARY_DIR}/include")
set(public_headers "${api}/eu4text/windows")

# Keep the include surface restricted to these adapters. Existing source
# consumers also use their unqualified names, including in nested headers.
function(eu4text_windows_library name)
    add_library(eu4text_${name} STATIC)
    add_library(EU4Text::${name} ALIAS eu4text_${name})
    foreach(module IN LISTS ARGN)
        target_sources(eu4text_${name} PRIVATE "${root}/src/${module}.cpp")
        configure_file("${root}/include/${module}.hpp" "${public_headers}/${module}.hpp" COPYONLY)
    endforeach()
    target_include_directories(eu4text_${name}
        PRIVATE "${root}/include"
        PUBLIC "${api}" "${public_headers}" "${root}/core/include/eu4text")
    set_target_properties(eu4text_${name} PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED YES)
    if(MSVC)
        target_compile_options(eu4text_${name} PRIVATE /utf-8 /EHsc)
    endif()
endfunction()

configure_file("${root}/include/engine_string.hpp" "${public_headers}/engine_string.hpp" COPYONLY)
eu4text_windows_library(Windows native_color_strip native_editor_text native_editor_selection
    native_text_event native_script_bom native_legacy_import native_steam_presence
    native_yaml yaml_input glyph_registry localized_format name_policy)
target_include_directories(eu4text_Windows PRIVATE "${EU4TEXT_UTFCPP_DIR}")
target_link_libraries(eu4text_Windows PUBLIC EU4Text::Core)

if(TARGET EU4Text::Search)
    eu4text_windows_library(WindowsSearch native_search search_resources)
    target_include_directories(eu4text_WindowsSearch PRIVATE "${EU4TEXT_UTFCPP_DIR}")
    target_link_libraries(eu4text_WindowsSearch PUBLIC EU4Text::Windows EU4Text::Search)
endif()

eu4text_windows_library(DirectWrite unicode_layout shaped_paragraph formatted_paragraph font_atlas_assets)
target_compile_definitions(eu4text_DirectWrite PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_link_libraries(eu4text_DirectWrite PUBLIC EU4Text::Format dwrite d2d1 windowscodecs ole32)
