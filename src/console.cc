#include "console.h"

#include <windows.h>

#include <string>

#include "ansi.h"

namespace {

HANDLE OpenOutput() {
  const HANDLE output = ::GetStdHandle(STD_OUTPUT_HANDLE);
  if (::GetFileType(output) != FILE_TYPE_UNKNOWN) {
    return output;
  }
  ::AttachConsole(ATTACH_PARENT_PROCESS);
  return ::CreateFileW(L"CONOUT$", GENERIC_READ | GENERIC_WRITE,
                       FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                       OPEN_EXISTING, 0, nullptr);
}

}  // namespace

void PrintLine(std::wstring line) {
  static const HANDLE output = OpenOutput();
  line += L"\r\n";
  DWORD written = 0;
  if (::WriteConsoleW(output, line.data(), static_cast<DWORD>(line.size()),
                      &written, nullptr)) {
    return;
  }
  const std::string bytes = ToAnsi(line);
  ::WriteFile(output, bytes.data(), static_cast<DWORD>(bytes.size()), &written,
              nullptr);
}
