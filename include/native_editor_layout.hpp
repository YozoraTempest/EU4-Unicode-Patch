#pragma once
#include "engine_string.hpp"
#include <cstddef>

namespace eu4unicode {
enum class EditorInsertSource { editor, temporary_layout, history };
EditorInsertSource editor_insert_source(std::size_t caller) noexcept;

using EditorInsert=void(*)(void*,const EngineString*);
// A handled layout write must not create a user selection, undo entry or caret.
bool try_layout_insert(EditorInsertSource source,void* widget,const EngineString* text,
                       const void* focused_editor,const void* active_commit,EditorInsert insert);
}
