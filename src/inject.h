#ifndef SETDLL_SRC_INJECT_H_
#define SETDLL_SRC_INJECT_H_

#include <windows.h>

#include <filesystem>
#include <optional>
#include <string>

#include "arch.h"

// The name Chrome++ Next for `arch` comes under.
std::wstring ChromePlusDll(Arch arch);

// Returns the Chrome++ Next to add to `program`: the one beside it, or else the
// one that came with the setdll in `setdll_dir`.
std::optional<std::filesystem::path> FindChromePlus(
    const std::filesystem::path& setdll_dir,
    const std::filesystem::path& program,
    Arch arch);

// Whether a DLL with the file name of `dll` was added to `program`.
bool IsInjected(const std::filesystem::path& program,
                const std::filesystem::path& dll);

// Adds `dll` by its file name. Returns a Windows error code.
DWORD Inject(const std::filesystem::path& program,
             const std::filesystem::path& dll);

#endif  // SETDLL_SRC_INJECT_H_
