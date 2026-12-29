// Words and figures for the screen, in UTF-8. Standard C++ only, so that the Windows program and the phone version say
// the same things the same way.
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace rp::words {

// Capitals and small letters of the Latin, Greek and Cyrillic scripts; everything else stays as it is
std::string upper(const std::string& text);
std::string lower(const std::string& text);
// Small letters, with a capital at the start and after every space and hyphen: "E-DISTRICT" -> "E-District"
std::string capitalized(const std::string& text);

std::string percent(double share);                             // 0.43 -> "43%"
std::string number(int value);                                 // 4022 -> "4,022"

// "RING %1 IS %2 M OFF" with the parts in the places of %1, %2 and so on
std::string filled(std::string_view pattern, const std::vector<std::string>& parts);

inline std::string part(const std::string& text) { return text; }
inline std::string part(const char* text) { return text; }
inline std::string part(int value) { return std::to_string(value); }
template <class... Parts> std::string say(std::string_view pattern, const Parts&... parts) { return filled(pattern, {part(parts)...}); }

} // namespace rp::words
