#include "command_line.h"

#include <windows.h>

#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>

#include "ansi.h"
#include "arch.h"
#include "console.h"
#include "imports.h"

namespace {

int PrintUsage() {
  PrintLine(
      L"Usage:\r\n"
      L"    setdll [options] binary_files\r\n"
      L"Options:\r\n"
      L"    /d:file.dll  : Inject specified DLL into target binaries\r\n"
      L"    /r           : Remove extra DLLs from binaries\r\n"
      L"    /t:file.exe  : Show PE file architecture information\r\n"
      L"    /?           : Display help information");
  return 1;
}

int PrintArch(const std::filesystem::path& program) {
  const std::optional<Arch> arch = ReadArch(program);
  if (!arch) {
    PrintLine(L"Unknown PE format or not a valid PE file");
    return 1;
  }
  switch (*arch) {
    case Arch::kX86:
      PrintLine(L"PE32 executable (i386), for MS Windows");
      break;
    case Arch::kX64:
      PrintLine(L"PE32+ executable (x86-64), for MS Windows");
      break;
    case Arch::kArm64:
      PrintLine(L"PE32+ executable (ARM64), for MS Windows");
      break;
  }
  return 0;
}

// A path is imported as an absolute one. Windows looks for a bare name in the
// program's folder first.
std::filesystem::path GetImportName(std::wstring_view dll) {
  if (dll.find_first_of(L":\\") == std::wstring_view::npos) {
    return dll;
  }
  std::error_code error;
  return std::filesystem::absolute(dll, error);
}

}  // namespace

bool IsOption(const wchar_t* arg) {
  return arg[0] == L'/' || arg[0] == L'-';
}

int RunCommandLine(std::span<const wchar_t* const> args) {
  std::filesystem::path dll;
  bool remove = false;
  for (const wchar_t* arg : args) {
    if (!IsOption(arg)) {
      continue;
    }
    const std::wstring_view option = arg + 1;
    const size_t separator = option.find_first_of(L":=");
    const std::wstring_view value = separator == std::wstring_view::npos
                                        ? std::wstring_view()
                                        : option.substr(separator + 1);
    switch (option.empty() ? L'\0' : option.front()) {
      case L'd':
      case L'D':
        dll = GetImportName(value);
        break;
      case L'r':
      case L'R':
        remove = true;
        break;
      case L't':
      case L'T':
        return value.empty() ? PrintUsage() : PrintArch(value);
      case L'?':
        return PrintUsage();
      default:
        PrintLine(L"Bad argument: " + std::wstring(option));
        return PrintUsage();
    }
  }
  if (!remove && dll.empty()) {
    return PrintUsage();
  }

  if (remove) {
    PrintLine(L"Removing extra DLLs from binary files.");
  } else if (ExportsOrdinal1(dll)) {
    PrintLine(L"Adding " + dll.native() + L" to binary files.");
  } else {
    PrintLine(L"Error: " + dll.native() +
              L" does not export function with ordinal #1.");
    return 2;
  }

  int exit_code = 0;
  for (const wchar_t* arg : args) {
    if (IsOption(arg)) {
      continue;
    }
    const DWORD error =
        remove ? RemoveAddedDlls(arg) : AddDll(arg, ToAnsi(dll.native()));
    if (error == ERROR_SUCCESS) {
      PrintLine(L"  " + std::wstring(arg));
    } else {
      PrintLine(L"  " + std::wstring(arg) + L": failed with error " +
                std::to_wstring(error));
      exit_code = 1;
    }
  }
  return exit_code;
}
