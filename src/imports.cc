#include "imports.h"

#include <windows.h>

#include <filesystem>
#include <string>
#include <utility>
#include <vector>

#include "detours.h"

namespace {

class ScopedFile {
 public:
  explicit ScopedFile(HANDLE handle) : handle_(handle) {}
  ScopedFile(const ScopedFile&) = delete;
  ScopedFile& operator=(const ScopedFile&) = delete;
  ~ScopedFile() { Close(); }

  bool IsValid() const { return handle_ != INVALID_HANDLE_VALUE; }
  HANDLE Get() const { return handle_; }
  void Close() {
    if (IsValid()) {
      ::CloseHandle(std::exchange(handle_, INVALID_HANDLE_VALUE));
    }
  }

 private:
  HANDLE handle_;
};

class ScopedBinary {
 public:
  explicit ScopedBinary(PDETOUR_BINARY binary) : binary_(binary) {}
  ScopedBinary(const ScopedBinary&) = delete;
  ScopedBinary& operator=(const ScopedBinary&) = delete;
  ~ScopedBinary() {
    if (binary_) {
      ::DetourBinaryClose(binary_);
    }
  }

  PDETOUR_BINARY Get() const { return binary_; }

 private:
  PDETOUR_BINARY binary_;
};

HANDLE OpenProgram(const std::filesystem::path& program) {
  return ::CreateFileW(program.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                       OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
}

BOOL CALLBACK FindOrdinal1(PVOID found, ULONG ordinal, LPCSTR, PVOID) {
  if (ordinal == 1) {
    *static_cast<bool*>(found) = true;
  }
  return TRUE;
}

// Detours calls these for each DLL added before, and with a null `dll` wherever
// another can go.
BOOL CALLBACK ListAddedDll(PVOID dlls, LPCSTR dll, LPCSTR* new_dll) {
  *new_dll = dll;
  if (dll) {
    static_cast<std::vector<std::string>*>(dlls)->emplace_back(dll);
  }
  return TRUE;
}

BOOL CALLBACK InsertDll(PVOID context, LPCSTR dll, LPCSTR* new_dll) {
  auto& dll_to_add = *static_cast<const char**>(context);
  *new_dll = dll ? dll : std::exchange(dll_to_add, nullptr);
  return TRUE;
}

// Writes `program` to `copy` with only `dll` added, or nothing when it is null.
DWORD WriteChanged(const std::filesystem::path& program,
                   const std::filesystem::path& copy,
                   const char* dll) {
  ScopedFile input(OpenProgram(program));
  if (!input.IsValid()) {
    return ::GetLastError();
  }
  const ScopedBinary binary(::DetourBinaryOpen(input.Get()));
  if (!binary.Get()) {
    return ::GetLastError();
  }
  input.Close();
  if (!::DetourBinaryResetImports(binary.Get())) {
    return ::GetLastError();
  }
  if (dll && !::DetourBinaryEditImports(binary.Get(), &dll, InsertDll, nullptr,
                                        nullptr, nullptr)) {
    return ::GetLastError();
  }

  const ScopedFile output(::CreateFileW(
      copy.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
      FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, nullptr));
  if (!output.IsValid() || !::DetourBinaryWrite(binary.Get(), output.Get())) {
    return ::GetLastError();
  }
  return ERROR_SUCCESS;
}

// A program that is running can be renamed, but not written to.
DWORD Replace(const std::filesystem::path& program,
              const std::filesystem::path& copy) {
  std::filesystem::path backup = program;
  backup += L"~";
  if (!::MoveFileExW(program.c_str(), backup.c_str(),
                     MOVEFILE_REPLACE_EXISTING)) {
    return ::GetLastError();
  }
  if (!::MoveFileW(copy.c_str(), program.c_str())) {
    const DWORD error = ::GetLastError();
    ::MoveFileW(backup.c_str(), program.c_str());
    return error;
  }
  return ERROR_SUCCESS;
}

DWORD ChangeAddedDlls(const std::filesystem::path& program, const char* dll) {
  std::filesystem::path copy = program;
  copy += L"#";
  DWORD error = WriteChanged(program, copy, dll);
  if (error == ERROR_SUCCESS) {
    error = Replace(program, copy);
  }
  if (error != ERROR_SUCCESS) {
    ::DeleteFileW(copy.c_str());
  }
  return error;
}

}  // namespace

bool ExportsOrdinal1(const std::filesystem::path& dll) {
  const HMODULE module =
      ::LoadLibraryExW(dll.c_str(), nullptr, DONT_RESOLVE_DLL_REFERENCES);
  if (!module) {
    return false;
  }
  bool found = false;
  ::DetourEnumerateExports(module, &found, FindOrdinal1);
  ::FreeLibrary(module);
  return found;
}

std::vector<std::string> GetAddedDlls(const std::filesystem::path& program) {
  std::vector<std::string> dlls;
  const ScopedFile file(OpenProgram(program));
  if (!file.IsValid()) {
    return dlls;
  }
  const ScopedBinary binary(::DetourBinaryOpen(file.Get()));
  if (binary.Get()) {
    ::DetourBinaryEditImports(binary.Get(), &dlls, ListAddedDll, nullptr,
                              nullptr, nullptr);
  }
  return dlls;
}

DWORD AddDll(const std::filesystem::path& program, const std::string& dll) {
  return ChangeAddedDlls(program, dll.c_str());
}

DWORD RemoveAddedDlls(const std::filesystem::path& program) {
  return ChangeAddedDlls(program, nullptr);
}
