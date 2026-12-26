#pragma once
#include "text_operations.hpp"

namespace eu4unicode {
// GetTruncatedName has a column budget but no font. The synchronous text
// setter copies its result before calling the font. Carry the one-line intent
// to that next fit only, dropping it on a mismatch. Never retain engine data.
class PendingLabel {
public:
    void produced(std::string_view bytes) {
        if(bytes.size()<=32000) label_.assign(bytes);
        else label_.clear();
    }
    bool consume(std::string_view bytes) noexcept {
        if(label_.empty()) return false;
        const bool same=bytes==label_;
        label_.clear();
        return same;
    }
private:
    std::string label_;
};
inline thread_local PendingLabel pending_unit_label;

// Both hosts have a dedicated single-row editor draw and a separate editable
// document. A wrapped row is only a view. Never shorten a focused document.
struct EditorLabel {
    bool focused,masked,accepts_breaks,multiline;
    int max_rows,height,line_height;
    bool single_line_preview() const noexcept {
        return !focused&&!masked&&!accepts_breaks&&!multiline&&max_rows<=1&&
            line_height>0&&height>0&&height/line_height<2;
    }
};
}
