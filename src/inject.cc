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

std::wstring ChromePlusDll(Arch arch) {
  return std::wstring(L"version-") + ArchName(arch) + L".dll";
}

std::optional<std::filesystem::path> FindChromePlus(
    const std::filesystem::path& setdll_dir,
    const std::filesystem::path& program,
    Arch arch) {
  for (const std::filesystem::path& dir : {program.parent_path(), setdll_dir}) {
    std::filesystem::path dll = dir / ChromePlusDll(arch);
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
  return AddDll(program, ToAnsi(dll.filename().native()));
}
