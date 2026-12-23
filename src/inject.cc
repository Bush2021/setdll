#include "inject.h"

#include <windows.h>

#include <algorithm>
#include <filesystem>
#include <optional>
#include <string>
#include <system_error>

#include "ansi.h"
#include "arch.h"
#include "imports.h"

namespace {

DWORD CopyBesideProgram(const std::filesystem::path& program,
                        const std::filesystem::path& dll) {
  const std::filesystem::path copy = program.parent_path() / dll.filename();
  std::error_code error;
  if (std::filesystem::equivalent(dll, copy, error)) {
    return ERROR_SUCCESS;
  }
  // Any other DLL of that name may be the program's own.
  const bool is_chrome_plus =
      ::_wcsicmp(dll.filename().c_str(), kChromePlusDll) == 0;
  if (::CopyFileW(dll.c_str(), copy.c_str(), !is_chrome_plus)) {
    return ERROR_SUCCESS;
  }
  const DWORD copy_error = ::GetLastError();
  return copy_error == ERROR_FILE_EXISTS ? ERROR_SUCCESS : copy_error;
}

}  // namespace

std::optional<std::filesystem::path> FindChromePlus(
    const std::filesystem::path& setdll_dir,
    const std::filesystem::path& program,
    Arch arch) {
  for (const std::filesystem::path& dir :
       {setdll_dir / ArchName(arch), program.parent_path()}) {
    std::filesystem::path dll = dir / kChromePlusDll;
    std::error_code error;
    if (std::filesystem::exists(dll, error)) {
      return dll;
    }
  }
  return std::nullopt;
}

bool IsInjected(const std::filesystem::path& program,
                const std::filesystem::path& dll) {
  const std::string name = ToAnsi(dll.filename().native());
  return std::ranges::any_of(
      GetAddedDlls(program), [&](const std::string& added) {
        const std::string added_name =
            std::filesystem::path(added).filename().string();
        return ::_stricmp(added_name.c_str(), name.c_str()) == 0;
      });
}

DWORD Inject(const std::filesystem::path& program,
             const std::filesystem::path& dll) {
  const DWORD error = CopyBesideProgram(program, dll);
  return error == ERROR_SUCCESS
             ? AddDll(program, ToAnsi(dll.filename().native()))
             : error;
}
