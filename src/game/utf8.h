// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <optional>
#include <string>
#include <string_view>

namespace psii {
// Strict. No overlong forms, surrogates or values past the end of Unicode.
inline std::optional<std::u32string> decode_utf8(std::string_view text) {
    std::u32string result;
    for(std::size_t i=0;i<text.size();) {
        const auto first=static_cast<unsigned char>(text[i++]);
        const unsigned more=first<0x80?0:first>=0xc2 && first<0xe0?1:(first&0xf0)==0xe0?2:first>=0xf0 && first<0xf5?3:4;
        if(more==4 || text.size()-i<more) return {};
        char32_t value=more?first&(0x3fu>>more):first;
        for(unsigned k=0;k<more;++k) {
            const auto next=static_cast<unsigned char>(text[i++]);
            if((next&0xc0)!=0x80) return {};
            value=value<<6|(next&0x3f);
        }
        if((more==2 && value<0x800) || (more==3 && value<0x10000) || value>0x10ffff || (value>=0xd800 && value<0xe000)) return {};
        result+=value;
    }
    return result;
}
} // namespace psii
