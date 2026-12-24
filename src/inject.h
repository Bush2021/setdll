#ifndef SETDLL_SRC_INJECT_H_
#define SETDLL_SRC_INJECT_H_

#include <windows.h>

#include <filesystem>
#include <optional>
#include <string_view>

#include "pe_file.h"

// Chrome++ Next goes by the name of a DLL in System32 that browsers don't use:
// their sandboxed processes can't load it and take Windows' DLL instead.
inline constexpr wchar_t kChromePlusDll[] = L"lz32.dll";

// The folder setdll.exe is in.
std::filesystem::path GetSetdllDir();

// Returns the Chrome++ Next to add to `program`, built for `arch`: the one that
// came with the setdll in `setdll_dir`, or else the one beside `program`.
std::optional<std::filesystem::path> FindChromePlus(
    const std::filesystem::path& setdll_dir,
    const std::filesystem::path& program,
    Arch arch);

bool HasChromePlus(const PeFile& program);

// These return a Windows error code. A program that is running goes on from its
// previous file, which stays beside it with `~` at the end of its name.
DWORD AddChromePlus(const std::filesystem::path& setdll_dir,
                    const std::filesystem::path& program);
DWORD AddDll(const std::filesystem::path& program, std::string_view dll);
DWORD RemoveAddedDll(const std::filesystem::path& program);

// Whether `program` was running when it was changed.
bool RunsPreviousFile(const std::filesystem::path& program);

// Whether only an administrator can change `program`.
bool NeedsAdministrator(const std::filesystem::path& program);

#endif  // SETDLL_SRC_INJECT_H_
