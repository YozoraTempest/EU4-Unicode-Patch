#pragma once
#include "text_operations.hpp"
#include "unicode_text.hpp"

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
    std::optional<int> take_width(std::string_view bytes,int width,int padding,bool breaks) noexcept {
        if(label_.empty()) return {};
        if(bytes!=label_) {label_.clear();return {};}
        // A preliminary multiline fit of the same text is not the final draw.
        if(breaks||width<=0||padding<0||padding>(width-1)/2) return {};
        label_.clear();
        return width-2*padding;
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
    bool single_line() const noexcept {
        return !accepts_breaks&&!multiline&&(max_rows==-1||max_rows==1)&&
            line_height>0&&height>0&&height/line_height<2;
    }
    // Native Home/End operate on the current visual row. Keep the native
    // selection and hit-testing model, choosing the document edge row first.
    std::optional<int> edge_row(std::string_view text,bool end,int last) const noexcept {
        if(!focused||masked||!keep_overflow(text)||last<0||last>65535) return std::nullopt;
        return end?last:0;
    }
    bool single_line_preview() const noexcept {return !focused&&!masked&&single_line();}
    // Write has already enforced the hard input capacity and filtered the
    // payload. A soft line break in a one-row viewport must not delete text.
    bool keep_overflow(std::string_view text) const noexcept {
        return single_line()&&!text.empty()&&text.find_first_of("\r\n")==text.npos&&valid_utf8(text);
    }
};
}
