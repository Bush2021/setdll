#include "arch.h"

#include <windows.h>

#include <filesystem>
#include <optional>

namespace {

template <typename T>
bool ReadAt(HANDLE file, LONG offset, T& value) {
  DWORD read = 0;
  return ::SetFilePointer(file, offset, nullptr, FILE_BEGIN) !=
             INVALID_SET_FILE_POINTER &&
         ::ReadFile(file, &value, sizeof(value), &read, nullptr) &&
         read == sizeof(value);
}

WORD ReadMachine(HANDLE file) {
  IMAGE_DOS_HEADER dos_header;
  struct {
    DWORD signature;
    IMAGE_FILE_HEADER file_header;
  } pe_header;
  if (!ReadAt(file, 0, dos_header) ||
      dos_header.e_magic != IMAGE_DOS_SIGNATURE ||
      !ReadAt(file, dos_header.e_lfanew, pe_header) ||
      pe_header.signature != IMAGE_NT_SIGNATURE) {
    return IMAGE_FILE_MACHINE_UNKNOWN;
  }
  return pe_header.file_header.Machine;
}

}  // namespace

const wchar_t* ArchName(Arch arch) {
  switch (arch) {
    case Arch::kX86:
      return L"x86";
    case Arch::kX64:
      return L"x64";
    case Arch::kArm64:
      return L"arm64";
  }
}

std::optional<Arch> ReadArch(const std::filesystem::path& program) {
  const HANDLE file =
      ::CreateFileW(program.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                    OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE) {
    return std::nullopt;
  }
  const WORD machine = ReadMachine(file);
  ::CloseHandle(file);
  switch (machine) {
    case IMAGE_FILE_MACHINE_I386:
      return Arch::kX86;
    case IMAGE_FILE_MACHINE_AMD64:
      return Arch::kX64;
    case IMAGE_FILE_MACHINE_ARM64:
      return Arch::kArm64;
    default:
      return std::nullopt;
  }
}
