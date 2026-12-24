#include "inject.h"

#include <windows.h>

#include <expected>
#include <filesystem>
#include <optional>
#include <span>
#include <string_view>
#include <system_error>

#include "ansi.h"
#include "pe_file.h"

namespace {

std::filesystem::path WithSuffix(std::filesystem::path path, wchar_t suffix) {
  path += suffix;
  return path;
}

DWORD WriteNewFile(const std::filesystem::path& path,
                   std::span<const BYTE> bytes) {
  const HANDLE file =
      ::CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                    FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE) {
    return ::GetLastError();
  }
  DWORD written = 0;
  const DWORD error =
      ::WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()),
                  &written, nullptr)
          ? ERROR_SUCCESS
          : ::GetLastError();
  ::CloseHandle(file);
  return error;
}

// A file in use can't be written to or deleted, but it can be renamed.
DWORD Replace(const std::filesystem::path& path, std::span<const BYTE> bytes) {
  const std::filesystem::path next = WithSuffix(path, L'#');
  const std::filesystem::path previous = WithSuffix(path, L'~');
  DWORD error = WriteNewFile(next, bytes);
  if (error == ERROR_SUCCESS &&
      !::MoveFileExW(path.c_str(), previous.c_str(),
                     MOVEFILE_REPLACE_EXISTING) &&
      ::GetLastError() != ERROR_FILE_NOT_FOUND) {
    error = ::GetLastError();
  }
  if (error == ERROR_SUCCESS && !::MoveFileW(next.c_str(), path.c_str())) {
    error = ::GetLastError();
    ::MoveFileW(previous.c_str(), path.c_str());
  }
  ::DeleteFileW(error == ERROR_SUCCESS ? previous.c_str() : next.c_str());
  return error;
}

}  // namespace

std::filesystem::path GetSetdllDir() {
  wchar_t path[MAX_PATH];
  ::GetModuleFileNameW(nullptr, path, MAX_PATH);
  return std::filesystem::path(path).parent_path();
}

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

bool HasChromePlus(const PeFile& program) {
  return ::_stricmp(program.GetAddedDll().c_str(),
                    ToAnsi(kChromePlusDll).c_str()) == 0;
}

DWORD AddChromePlus(const std::filesystem::path& setdll_dir,
                    const std::filesystem::path& program) {
  std::expected<PeFile, DWORD> file = PeFile::Read(program);
  if (!file) {
    return file.error();
  }
  const std::optional<std::filesystem::path> source =
      FindChromePlus(setdll_dir, program, file->arch());
  if (!source) {
    return ERROR_MOD_NOT_FOUND;
  }
  if (!file->AddDll(ToAnsi(kChromePlusDll))) {
    return ERROR_BAD_EXE_FORMAT;
  }
  const std::filesystem::path copy = program.parent_path() / kChromePlusDll;
  std::error_code ignored;
  if (!std::filesystem::equivalent(*source, copy, ignored)) {
    const std::expected<PeFile, DWORD> dll = PeFile::Read(*source);
    const DWORD error = dll ? Replace(copy, dll->bytes()) : dll.error();
    if (error != ERROR_SUCCESS) {
      return error;
    }
  }
  return Replace(program, file->bytes());
}

DWORD AddDll(const std::filesystem::path& program, std::string_view dll) {
  std::expected<PeFile, DWORD> file = PeFile::Read(program);
  if (!file) {
    return file.error();
  }
  return file->AddDll(dll) ? Replace(program, file->bytes())
                           : ERROR_BAD_EXE_FORMAT;
}

DWORD RemoveAddedDll(const std::filesystem::path& program) {
  std::expected<PeFile, DWORD> file = PeFile::Read(program);
  if (!file) {
    return file.error();
  }
  file->RemoveAddedDll();
  return Replace(program, file->bytes());
}

bool RunsPreviousFile(const std::filesystem::path& program) {
  std::error_code error;
  return std::filesystem::exists(WithSuffix(program, L'~'), error);
}

bool NeedsAdministrator(const std::filesystem::path& program) {
  const HANDLE file =
      ::CreateFileW(program.c_str(), DELETE,
                    FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                    nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE) {
    return ::GetLastError() == ERROR_ACCESS_DENIED;
  }
  ::CloseHandle(file);
  return false;
}
