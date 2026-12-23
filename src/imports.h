#ifndef SETDLL_SRC_IMPORTS_H_
#define SETDLL_SRC_IMPORTS_H_

#include <windows.h>

#include <filesystem>
#include <string>
#include <vector>

// Whether `dll` exports ordinal #1, which an added import asks for. A bare file
// name is looked up the way Windows looks up DLLs.
bool ExportsOrdinal1(const std::filesystem::path& dll);

// Returns the DLLs setdll added to `program`.
std::vector<std::string> GetAddedDlls(const std::filesystem::path& program);

// These replace what setdll added to `program` before, and keep the previous
// file beside it with `~` at the end of its name. They return a Windows error
// code.
DWORD AddDll(const std::filesystem::path& program, const std::string& dll);
DWORD RemoveAddedDlls(const std::filesystem::path& program);

#endif  // SETDLL_SRC_IMPORTS_H_
