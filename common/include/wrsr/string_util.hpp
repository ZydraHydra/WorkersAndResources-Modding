#pragma once

#include <string>
#include <string_view>

namespace wrsr {

/// Converts a UTF-16 wide string to UTF-8.
std::string wideToUtf8(std::wstring_view ws);

/// Converts a UTF-8 string to UTF-16 wide string.
std::wstring utf8ToWide(std::string_view s);

/// Returns an ASCII-lowercased copy of `s`.
std::string toLowerAscii(std::string_view s);

/// Trims leading and trailing ASCII whitespace (` \t\r\n`).
std::string trimAscii(std::string_view s);

} // namespace wrsr
