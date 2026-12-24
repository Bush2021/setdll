#include "command_line.h"

#include <windows.h>

#include <expected>
#include <filesystem>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>

#include "ansi.h"
#include "console.h"
#include "inject.h"
#include "pe_file.h"

namespace {

int PrintUsage() {
  PrintLine(
      L"Usage:\r\n"
      L"    setdll [options] binary_files\r\n"
      L"Options:\r\n"
      L"    /a           : Add Chrome++ Next to target binaries\r\n"
      L"    /d:file.dll  : Inject specified DLL into target binaries\r\n"
      L"    /r           : Remove extra DLLs from binaries\r\n"
      L"    /t:file.exe  : Show PE file architecture information\r\n"
      L"    /?           : Display help information");
  return 1;
}

int PrintArch(const std::filesystem::path& program) {
  const std::expected<PeFile, DWORD> file = PeFile::Read(program);
  if (!file) {
    PrintLine(L"Unknown PE format or not a valid PE file");
    return 1;
  }
  switch (file->arch()) {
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

// Looks a bare name up in the current folder, Windows' folders and the path.
bool ExportsOrdinal1(const std::filesystem::path& dll) {
  wchar_t path[MAX_PATH];
  if (!::SearchPathW(nullptr, dll.c_str(), nullptr, MAX_PATH, path, nullptr)) {
    return false;
  }
  const std::expected<PeFile, DWORD> file = PeFile::Read(path);
  return file && file->ExportsOrdinal1();
}

}  // namespace

bool IsOption(const wchar_t* arg) {
  return arg[0] == L'/' || arg[0] == L'-';
}

int RunCommandLine(std::span<const wchar_t* const> args) {
  std::function<DWORD(const std::filesystem::path&)> change;
  std::wstring description;
  for (const wchar_t* arg : args) {
    if (!IsOption(arg)) {
      continue;
    }
    const std::wstring_view option = arg + 1;
    const size_t separator = option.find_first_of(L":=");
    const std::wstring_view value = separator == std::wstring_view::npos
                                        ? std::wstring_view()
                                        : option.substr(separator + 1);
    switch (option.empty() ? L'\0' : ::towlower(option.front())) {
      case L'a':
        description = L"Adding Chrome++ Next to binary files.";
        change = std::bind_front(AddChromePlus, GetSetdllDir());
        break;
      case L'd': {
        const std::filesystem::path dll = GetImportName(value);
        if (dll.empty()) {
          return PrintUsage();
        }
        if (!ExportsOrdinal1(dll)) {
          PrintLine(L"Error: " + dll.native() +
                    L" does not export function with ordinal #1.");
          return 2;
        }
        description = L"Adding " + dll.native() + L" to binary files.";
        change = [name = ToAnsi(dll.native())](
                     const std::filesystem::path& program) {
          return AddDll(program, name);
        };
        break;
      }
      case L'r':
        description = L"Removing extra DLLs from binary files.";
        change = RemoveAddedDll;
        break;
      case L't':
        return value.empty() ? PrintUsage() : PrintArch(value);
      case L'?':
        return PrintUsage();
      default:
        PrintLine(L"Bad argument: " + std::wstring(option));
        return PrintUsage();
    }
  }
  if (!change) {
    return PrintUsage();
  }

  PrintLine(description);
  int exit_code = 0;
  for (const wchar_t* arg : args) {
    if (IsOption(arg)) {
      continue;
    }
    if (const DWORD error = change(arg); error == ERROR_SUCCESS) {
      PrintLine(L"  " + std::wstring(arg));
    } else {
      PrintLine(L"  " + std::wstring(arg) + L": failed with error " +
                std::to_wstring(error));
      exit_code = 1;
    }
  }
  return exit_code;
}
