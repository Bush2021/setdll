#ifndef SETDLL_SRC_ANSI_H_
#define SETDLL_SRC_ANSI_H_

#include <string>
#include <string_view>

// Converts to the ANSI code page, which import tables use for DLL names.
std::string ToAnsi(std::wstring_view text);

#endif  // SETDLL_SRC_ANSI_H_
