#ifndef SETDLL_SRC_INJECT_H_
#define SETDLL_SRC_INJECT_H_

#include <windows.h>

#include <filesystem>
#include <optional>

#include "arch.h"

// Chrome++ Next goes by the name of a DLL in System32 that browsers don't use:
// their sandboxed processes can't load it and take Windows' DLL instead.
inline constexpr wchar_t kChromePlusDll[] = L"lz32.dll";

// Returns the Chrome++ Next to add to `program`: the one for `arch` that came
// with the setdll in `setdll_dir`, or else the one beside `program`.
std::optional<std::filesystem::path> FindChromePlus(
    const std::filesystem::path& setdll_dir,
    const std::filesystem::path& program,
    Arch arch);

// Whether a DLL with the file name of `dll` was added to `program`.
bool IsInjected(const std::filesystem::path& program,
                const std::filesystem::path& dll);

// Copies `dll` beside `program` and adds it. Returns a Windows error code.
DWORD Inject(const std::filesystem::path& program,
             const std::filesystem::path& dll);

#endif  // SETDLL_SRC_INJECT_H_
