#include "ansi.h"

#include <windows.h>

#include <string>
#include <string_view>

std::string ToAnsi(std::wstring_view text) {
  const int length = static_cast<int>(text.size());
  std::string ansi(::WideCharToMultiByte(CP_ACP, 0, text.data(), length,
                                         nullptr, 0, nullptr, nullptr),
                   '\0');
  ::WideCharToMultiByte(CP_ACP, 0, text.data(), length, ansi.data(),
                        static_cast<int>(ansi.size()), nullptr, nullptr);
  return ansi;
}
