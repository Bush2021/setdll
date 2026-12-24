#include "pe_file.h"

#include <windows.h>

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

constexpr char kSectionName[IMAGE_SIZEOF_SHORT_NAME] = ".setdll";

// The start of the section Microsoft Detours adds.
struct DetoursSection {
  static constexpr char kName[IMAGE_SIZEOF_SHORT_NAME] = ".detour";
  static constexpr DWORD kSignature = 0x00727444;

  DWORD size;
  DWORD signature;
  DWORD data_offset;
  DWORD data_size;
  IMAGE_DATA_DIRECTORY imports;
  IMAGE_DATA_DIRECTORY bound_imports;
  IMAGE_DATA_DIRECTORY import_addresses;
  DWORD size_of_image;
  DWORD dos_stub_size;
  DWORD clr_flags;
  DWORD reserved[3];
};
static_assert(sizeof(DetoursSection) == 64);

bool IsNamed(const IMAGE_SECTION_HEADER& section, const char (&name)[8]) {
  return std::memcmp(section.Name, name, sizeof(name)) == 0;
}

DWORD AlignUp(size_t value, DWORD alignment) {
  return static_cast<DWORD>((value + alignment - 1) / alignment * alignment);
}

std::optional<Arch> ToArch(WORD machine) {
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

}  // namespace

// The section that makes a program load the DLL: this, a copy of the headers
// from before and an import table with the DLL ahead of the program's own.
struct PeFile::Addition {
  char name[sizeof(kSectionName)];
  DWORD file_size;
  DWORD headers_size;
  char dll[MAX_PATH];
  // Null-terminated lists. In a 32-bit program, whose items are half as long,
  // the upper half of the first one ends them.
  DWORD64 import_names[2];
  DWORD64 import_addresses[2];
};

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

std::expected<PeFile, DWORD> PeFile::Read(const std::filesystem::path& path) {
  const HANDLE file = ::CreateFileW(
      path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr,
      OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
  if (file == INVALID_HANDLE_VALUE) {
    return std::unexpected(::GetLastError());
  }
  std::vector<BYTE> bytes(::GetFileSize(file, nullptr));
  DWORD read = 0;
  const DWORD error =
      ::ReadFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &read,
                 nullptr)
          ? ERROR_SUCCESS
          : ::GetLastError();
  ::CloseHandle(file);
  if (error != ERROR_SUCCESS) {
    return std::unexpected(error);
  }
  std::optional<PeFile> pe_file = Parse(std::move(bytes));
  if (!pe_file) {
    return std::unexpected(DWORD{ERROR_BAD_EXE_FORMAT});
  }
  return std::move(*pe_file);
}

std::optional<PeFile> PeFile::Parse(std::vector<BYTE> bytes) {
  PeFile file(std::move(bytes), Arch::kX86);
  const auto* dos_header = file.At<IMAGE_DOS_HEADER>(0);
  if (!dos_header || dos_header->e_magic != IMAGE_DOS_SIGNATURE) {
    return std::nullopt;
  }
  const auto* headers = file.At<IMAGE_NT_HEADERS64>(dos_header->e_lfanew);
  if (!headers || headers->Signature != IMAGE_NT_SIGNATURE) {
    return std::nullopt;
  }
  const std::optional<Arch> arch = ToArch(headers->FileHeader.Machine);
  const IMAGE_OPTIONAL_HEADER64& optional = headers->OptionalHeader;
  if (!arch ||
      (optional.Magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC &&
       optional.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) ||
      !optional.FileAlignment || !optional.SectionAlignment ||
      optional.SizeOfHeaders > file.bytes_.size() ||
      !headers->FileHeader.NumberOfSections ||
      !file.At<IMAGE_DATA_DIRECTORY>(file.DirectoriesOffset(),
                                     IMAGE_NUMBEROF_DIRECTORY_ENTRIES) ||
      !file.At<IMAGE_SECTION_HEADER>(file.SectionsOffset(),
                                     headers->FileHeader.NumberOfSections)) {
    return std::nullopt;
  }
  file.arch_ = *arch;
  return file;
}

bool PeFile::IsDll() const {
  return Headers().FileHeader.Characteristics & IMAGE_FILE_DLL;
}

bool PeFile::ExportsOrdinal1() const {
  const auto* exports = AtRva<IMAGE_EXPORT_DIRECTORY>(
      Directory(IMAGE_DIRECTORY_ENTRY_EXPORT).VirtualAddress);
  if (!exports || exports->Base > 1 ||
      1 - exports->Base >= exports->NumberOfFunctions) {
    return false;
  }
  const auto* functions =
      AtRva<DWORD>(exports->AddressOfFunctions, exports->NumberOfFunctions);
  return functions && functions[1 - exports->Base];
}

bool PeFile::AddDll(std::string_view dll) {
  RemoveAddedDll();
  if (dll.size() >= MAX_PATH || !HasRoomForSection()) {
    return false;
  }
  std::vector<IMAGE_IMPORT_DESCRIPTOR> imports(1);
  if (DWORD rva = Directory(IMAGE_DIRECTORY_ENTRY_IMPORT).VirtualAddress) {
    for (;; rva += sizeof(imports[0])) {
      const auto* import = AtRva<IMAGE_IMPORT_DESCRIPTOR>(rva);
      if (!import) {
        return false;
      }
      if (!import->Name) {
        break;
      }
      imports.push_back(*import);
    }
  }
  imports.emplace_back();

  const DWORD headers_size = Headers().OptionalHeader.SizeOfHeaders;
  const DWORD64 ordinal1 =
      (Is64Bit() ? IMAGE_ORDINAL_FLAG64 : IMAGE_ORDINAL_FLAG32) | 1;
  Addition addition = {.file_size = static_cast<DWORD>(bytes_.size()),
                       .headers_size = headers_size,
                       .import_names = {ordinal1},
                       .import_addresses = {ordinal1}};
  std::ranges::copy(kSectionName, addition.name);
  std::ranges::copy(dll, addition.dll);

  WORD& section_count = Headers().FileHeader.NumberOfSections;
  const DWORD file_alignment = Headers().OptionalHeader.FileAlignment;
  const DWORD section_alignment = Headers().OptionalHeader.SectionAlignment;
  const IMAGE_SECTION_HEADER& last = Section(section_count - 1);
  const DWORD rva =
      AlignUp(size_t{last.VirtualAddress} +
                  (std::max)(last.Misc.VirtualSize, last.SizeOfRawData),
              section_alignment);
  imports[0] = {.OriginalFirstThunk =
                    rva + static_cast<DWORD>(offsetof(Addition, import_names)),
                .Name = rva + static_cast<DWORD>(offsetof(Addition, dll)),
                .FirstThunk = rva + static_cast<DWORD>(
                                        offsetof(Addition, import_addresses))};
  const DWORD imports_offset = AlignUp(sizeof(addition) + headers_size, 8);
  const DWORD imports_size =
      static_cast<DWORD>(imports.size() * sizeof(imports[0]));

  std::vector<BYTE> data(
      AlignUp(size_t{imports_offset} + imports_size, file_alignment));
  std::memcpy(data.data(), &addition, sizeof(addition));
  std::memcpy(data.data() + sizeof(addition), bytes_.data(), headers_size);
  std::memcpy(data.data() + imports_offset, imports.data(), imports_size);

  IMAGE_SECTION_HEADER section = {
      .Misc = {.VirtualSize = imports_offset + imports_size},
      .VirtualAddress = rva,
      .SizeOfRawData = static_cast<DWORD>(data.size()),
      .PointerToRawData = AlignUp(bytes_.size(), file_alignment),
      // Windows writes the import addresses.
      .Characteristics = IMAGE_SCN_CNT_INITIALIZED_DATA | IMAGE_SCN_MEM_READ |
                         IMAGE_SCN_MEM_WRITE};
  std::ranges::copy(kSectionName, section.Name);
  Section(section_count) = section;
  ++section_count;
  Headers().OptionalHeader.SizeOfImage =
      AlignUp(size_t{rva} + section.Misc.VirtualSize, section_alignment);
  Headers().OptionalHeader.CheckSum = 0;
  Directory(IMAGE_DIRECTORY_ENTRY_IMPORT) = {rva + imports_offset,
                                             imports_size};
  Directory(IMAGE_DIRECTORY_ENTRY_BOUND_IMPORT) = {};
  // The signature no longer matches the file. Windows trusts a program with a
  // bad one less than one with none.
  Directory(IMAGE_DIRECTORY_ENTRY_SECURITY) = {};

  bytes_.resize(section.PointerToRawData);
  bytes_.insert(bytes_.end(), data.begin(), data.end());
  return true;
}

void PeFile::RemoveAddedDll() {
  const Addition* addition = FindAddition();
  if (!addition) {
    RemoveDetours();
    return;
  }
  std::vector<BYTE> original(bytes_.begin(),
                             bytes_.begin() + addition->file_size);
  std::memcpy(original.data(), addition + 1, addition->headers_size);
  if (std::optional<PeFile> file = Parse(std::move(original))) {
    *this = std::move(*file);
  }
}

std::string PeFile::GetAddedDll() const {
  const Addition* addition = FindAddition();
  return addition ? std::string(addition->dll,
                                ::strnlen(addition->dll, sizeof(addition->dll)))
                  : std::string();
}

size_t PeFile::DirectoriesOffset() const {
  const size_t headers = At<IMAGE_DOS_HEADER>(0)->e_lfanew;
  return headers +
         (Is64Bit()
              ? offsetof(IMAGE_NT_HEADERS64, OptionalHeader.DataDirectory)
              : offsetof(IMAGE_NT_HEADERS32, OptionalHeader.DataDirectory));
}

size_t PeFile::SectionsOffset() const {
  return At<IMAGE_DOS_HEADER>(0)->e_lfanew +
         offsetof(IMAGE_NT_HEADERS64, OptionalHeader) +
         Headers().FileHeader.SizeOfOptionalHeader;
}

std::optional<size_t> PeFile::OffsetOf(DWORD rva) const {
  for (WORD i = 0; i < Headers().FileHeader.NumberOfSections; ++i) {
    const IMAGE_SECTION_HEADER& section = Section(i);
    if (rva >= section.VirtualAddress &&
        rva - section.VirtualAddress < section.SizeOfRawData) {
      return size_t{section.PointerToRawData} + rva - section.VirtualAddress;
    }
  }
  return std::nullopt;
}

bool PeFile::HasRoomForSection() const {
  const size_t offset =
      SectionsOffset() +
      Headers().FileHeader.NumberOfSections * sizeof(IMAGE_SECTION_HEADER);
  const size_t end = offset + sizeof(IMAGE_SECTION_HEADER);
  return end <= Headers().OptionalHeader.SizeOfHeaders &&
         std::all_of(bytes_.begin() + offset, bytes_.begin() + end,
                     [](BYTE byte) { return byte == 0; });
}

const PeFile::Addition* PeFile::FindAddition() const {
  const IMAGE_SECTION_HEADER& last =
      Section(Headers().FileHeader.NumberOfSections - 1);
  const auto* addition = At<Addition>(last.PointerToRawData);
  return IsNamed(last, kSectionName) && addition &&
                 std::ranges::equal(addition->name, kSectionName) &&
                 addition->file_size <= last.PointerToRawData &&
                 addition->headers_size <= addition->file_size &&
                 At<BYTE>(last.PointerToRawData + sizeof(Addition),
                          addition->headers_size)
             ? addition
             : nullptr;
}

void PeFile::RemoveDetours() {
  WORD& section_count = Headers().FileHeader.NumberOfSections;
  const IMAGE_SECTION_HEADER& last = Section(section_count - 1);
  const auto* added = At<DetoursSection>(last.PointerToRawData);
  const size_t headers_offset = At<IMAGE_DOS_HEADER>(0)->e_lfanew;
  const size_t headers_end =
      SectionsOffset() + section_count * sizeof(IMAGE_SECTION_HEADER);
  const size_t headers_size =
      headers_end - sizeof(IMAGE_SECTION_HEADER) - headers_offset;
  if (section_count < 2 || !IsNamed(last, DetoursSection::kName) || !added ||
      added->signature != DetoursSection::kSignature ||
      !At<BYTE>(last.PointerToRawData, last.SizeOfRawData) ||
      size_t{added->dos_stub_size} + headers_size > last.PointerToRawData ||
      sizeof(*added) + size_t{added->dos_stub_size} > last.SizeOfRawData) {
    return;
  }
  if (auto* clr_header = AtRva<IMAGE_COR20_HEADER>(
          Directory(IMAGE_DIRECTORY_ENTRY_COM_DESCRIPTOR).VirtualAddress)) {
    clr_header->Flags = added->clr_flags;
  }
  Headers().OptionalHeader.SizeOfImage = added->size_of_image;
  Directory(IMAGE_DIRECTORY_ENTRY_IMPORT) = added->imports;
  Directory(IMAGE_DIRECTORY_ENTRY_BOUND_IMPORT) = added->bound_imports;
  Directory(IMAGE_DIRECTORY_ENTRY_IAT) = added->import_addresses;
  --section_count;

  // Detours put a DOS stub of its own, and the headers right after it.
  const auto headers = bytes_.begin() + headers_offset;
  const auto section = bytes_.begin() + last.PointerToRawData;
  const auto dos_stub = section + sizeof(*added);
  std::vector<BYTE> original(dos_stub, dos_stub + added->dos_stub_size);
  original.insert(original.end(), headers, headers + headers_size);
  bytes_.erase(section, section + last.SizeOfRawData);
  std::fill(headers, bytes_.begin() + headers_end, BYTE{0});
  std::ranges::copy(original, bytes_.begin());
}
