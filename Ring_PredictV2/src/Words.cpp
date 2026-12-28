#include "Words.h"

#include <cmath>

namespace rp::words {

namespace {

// One letter of UTF-8 text from `at` on, which moves past it. A byte that is not UTF-8 is handed back as it is, marked.
const char32_t kRaw = 0x80000000;
char32_t next(const std::string& s, size_t& at) {
    const unsigned char first = static_cast<unsigned char>(s[at++]);
    const int more = first < 0x80 ? 0 : first >= 0xF0 && first < 0xF8 ? 3 : first >= 0xE0 && first < 0xF0 ? 2 : first >= 0xC2 && first < 0xE0 ? 1 : -1;
    if (more == 0) return first;
    if (more < 0 || at + size_t(more) > s.size()) return kRaw | first;
    char32_t letter = first & (0x3F >> more);
    for (int i = 0; i < more; ++i) {
        const unsigned char c = static_cast<unsigned char>(s[at + size_t(i)]);
        if ((c & 0xC0) != 0x80) return kRaw | first;
        letter = letter << 6 | (c & 0x3F);
    }
    at += size_t(more);
    return letter;
}
void append(std::string& out, char32_t c) {
    if (c & kRaw) out += static_cast<char>(c & 0xFF);
    else if (c < 0x80) out += static_cast<char>(c);
    else if (c < 0x800) { out += static_cast<char>(0xC0 | c >> 6); out += static_cast<char>(0x80 | (c & 0x3F)); }
    else if (c < 0x10000) { out += static_cast<char>(0xE0 | c >> 12); out += static_cast<char>(0x80 | (c >> 6 & 0x3F)); out += static_cast<char>(0x80 | (c & 0x3F)); }
    else { out += static_cast<char>(0xF0 | c >> 18); out += static_cast<char>(0x80 | (c >> 12 & 0x3F)); out += static_cast<char>(0x80 | (c >> 6 & 0x3F)); out += static_cast<char>(0x80 | (c & 0x3F)); }
}

// In these stretches of the alphabet capital and small letter take turns; the capital is the even or the odd one
bool within(char32_t c, char32_t from, char32_t to) { return c >= from && c <= to; }
bool evenPairs(char32_t c) {
    return within(c, 0x100, 0x12F) || within(c, 0x132, 0x137) || within(c, 0x14A, 0x177) || within(c, 0x1A0, 0x1A5) || within(c, 0x1DE, 0x1EF) || within(c, 0x1F8, 0x21F)
        || within(c, 0x222, 0x233) || within(c, 0x460, 0x481) || within(c, 0x48A, 0x4BF) || within(c, 0x4D0, 0x52F) || within(c, 0x1E00, 0x1E95) || within(c, 0x1EA0, 0x1EFF);
}
bool oddPairs(char32_t c) { return within(c, 0x139, 0x148) || within(c, 0x179, 0x17E) || within(c, 0x1AF, 0x1B0) || within(c, 0x1CD, 0x1DC) || within(c, 0x4C1, 0x4CE); }

char32_t capital(char32_t c) {
    if (c >= 'a' && c <= 'z') return c - 32;
    if (c < 0xB5) return c;
    if (c == 0xB5) return 0x39C;                                 // the micro sign is a Greek m
    if (c >= 0xE0 && c <= 0xFE && c != 0xF7) return c - 32;
    if (c == 0xFF) return 0x178;
    if (c == 0x131) return 'I';
    if (c == 0x17F) return 'S';
    if (evenPairs(c)) return c & ~char32_t(1);
    if (oddPairs(c)) return c % 2 ? c : c - 1;
    if (c == 0x3AC) return 0x386;
    if (c >= 0x3AD && c <= 0x3AF) return c - 37;
    if (c == 0x3C2) return 0x3A3;                                // an s at the end of a Greek word
    if (c >= 0x3B1 && c <= 0x3CB) return c - 32;
    if (c == 0x3CC) return 0x38C;
    if (c == 0x3CD || c == 0x3CE) return c - 63;
    if (c >= 0x430 && c <= 0x44F) return c - 32;
    if (c >= 0x450 && c <= 0x45F) return c - 80;
    if (c == 0x4CF) return 0x4C0;
    return c;
}
char32_t small(char32_t c) {
    if (c >= 'A' && c <= 'Z') return c + 32;
    if (c < 0xC0) return c;
    if (c >= 0xC0 && c <= 0xDE && c != 0xD7) return c + 32;
    if (c == 0x178) return 0xFF;
    if (evenPairs(c)) return c | 1;
    if (oddPairs(c)) return c % 2 ? c + 1 : c;
    if (c == 0x386) return 0x3AC;
    if (c >= 0x388 && c <= 0x38A) return c + 37;
    if (c == 0x38C) return 0x3CC;
    if (c == 0x38E || c == 0x38F) return c + 63;
    if (c >= 0x391 && c <= 0x3AB && c != 0x3A2) return c + 32;
    if (c >= 0x400 && c <= 0x40F) return c + 80;
    if (c >= 0x410 && c <= 0x42F) return c + 32;
    if (c == 0x4C0) return 0x4CF;
    return c;
}

} // namespace

std::string upper(const std::string& text) {
    std::string out;
    for (size_t at = 0; at < text.size();) {
        const char32_t c = next(text, at);
        if (c == 0xDF) out += "SS";
        else append(out, capital(c));
    }
    return out;
}

std::string lower(const std::string& text) {
    std::string out;
    for (size_t at = 0; at < text.size();) append(out, small(next(text, at)));
    return out;
}

std::string capitalized(const std::string& text) {
    std::string out;
    bool first = true;
    for (size_t at = 0; at < text.size();) {
        const char32_t c = next(text, at);
        if (first && c == 0xDF) out += "SS";
        else append(out, first ? capital(c) : small(c));
        first = c == '-' || c == ' ' || (c >= '\t' && c <= '\r') || c == 0x85 || c == 0xA0 || c == 0x1680 || (c >= 0x2000 && c <= 0x200A) || c == 0x2028 || c == 0x2029 || c == 0x202F || c == 0x205F || c == 0x3000;
    }
    return out;
}

std::string percent(double share) { return std::to_string(int(std::lround(share * 100))) + "%"; }

std::string number(int value) {
    std::string digits = std::to_string(std::abs(static_cast<long long>(value)));
    for (size_t at = digits.size(); at > 3;) digits.insert(at -= 3, ",");
    return value < 0 ? "-" + digits : digits;
}

std::string filled(std::string_view pattern, const std::vector<std::string>& parts) {
    std::string out;
    for (size_t i = 0; i < pattern.size(); ++i) {
        const size_t which = pattern[i] == '%' && i + 1 < pattern.size() && pattern[i + 1] >= '1' && pattern[i + 1] <= '9' ? size_t(pattern[i + 1] - '0') : 0;
        if (which && which <= parts.size()) { out += parts[which - 1]; ++i; }
        else out += pattern[i];
    }
    return out;
}

} // namespace rp::words
