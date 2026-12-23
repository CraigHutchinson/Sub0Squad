#pragma once
/// @file text_util.hpp
/// The small text operations several units share. No project includes, so any layer may use them.

#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad::text {

/// The lines of `text`, without their ends (`\n` or `\r\n`).
[[nodiscard]] inline std::vector<std::string> linesOf(const std::string& text)
{
    std::vector<std::string> v;
    std::istringstream in(text);
    for (std::string l; std::getline(in, l);) { if (!l.empty() && l.back() == '\r') l.pop_back(); v.push_back(l); }
    return v;
}

/// `l` without the spaces and tabs at either end.
[[nodiscard]] inline std::string trimmed(const std::string& l)
{
    const auto a = l.find_first_not_of(" \t");
    return a == std::string::npos ? std::string{} : l.substr(a, l.find_last_not_of(" \t") - a + 1);
}

/// The last part of a qualified name (`ns::Class.member` is `member`).
[[nodiscard]] inline std::string leafName(const std::string& name)
{
    const auto c = name.find_last_of(":.");
    return c == std::string::npos ? name : name.substr(c + 1);
}

/// `bytes` as valid UTF-8: each byte that is not part of a well-formed character becomes U+FFFD, and nothing else changes. A compiler's or a model's output
/// may hold any bytes; a store that takes text only must not lose the whole record for one of them.
[[nodiscard]] inline std::string validUtf8(std::string_view bytes)
{
    std::string out;
    out.reserve(bytes.size());
    for (std::size_t i = 0; i < bytes.size();) {
        const auto lead = static_cast<unsigned char>(bytes[i]);
        const std::size_t length = lead < 0x80 ? 1 : lead >= 0xC2 && lead <= 0xDF ? 2 : (lead & 0xF0) == 0xE0 ? 3 : lead >= 0xF0 && lead <= 0xF4 ? 4 : 0;
        bool whole = length != 0 && i + length <= bytes.size();
        for (std::size_t k = 1; whole && k < length; ++k) whole = (static_cast<unsigned char>(bytes[i + k]) & 0xC0) == 0x80;
        if (whole && length > 2) {   // no overlong form, no surrogate, nothing past U+10FFFF
            const auto second = static_cast<unsigned char>(bytes[i + 1]);
            whole = !(lead == 0xE0 && second < 0xA0) && !(lead == 0xED && second > 0x9F) && !(lead == 0xF0 && second < 0x90) && !(lead == 0xF4 && second > 0x8F);
        }
        if (whole) { out.append(bytes.substr(i, length)); i += length; }
        else { out += "\xEF\xBF\xBD"; ++i; }
    }
    return out;
}

}  // namespace sub0squad::text
