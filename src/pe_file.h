#ifndef SETDLL_SRC_PE_FILE_H_
#define SETDLL_SRC_PE_FILE_H_

#include <windows.h>

#include <cstddef>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

enum class Arch { kX86, kX64, kArm64 };

const wchar_t* ArchName(Arch arch);

// A Windows program or DLL, for any architecture.
class PeFile {
 public:
  // Returns a Windows error code when it can't.
  static std::expected<PeFile, DWORD> Read(const std::filesystem::path& path);
  static std::optional<PeFile> Parse(std::vector<BYTE> bytes);

  const std::vector<BYTE>& bytes() const { return bytes_; }
  Arch arch() const { return arch_; }
  bool IsDll() const;
  bool ExportsOrdinal1() const;

  // Makes the program load `dll`, which must export ordinal #1, in place of any
  // added before. Returns false and adds nothing when there is no room.
  bool AddDll(std::string_view dll);

  // Gives back the original file. One changed by setdll 3.0.0 or older keeps a
  // cleared checksum.
  void RemoveAddedDll();

  // Returns the DLL added, or an empty string.
  std::string GetAddedDll() const;

 private:
  struct Addition;

  PeFile(std::vector<BYTE> bytes, Arch arch)
      : bytes_(std::move(bytes)), arch_(arch) {}

  // Returns null when the file ends before.
  template <typename T, typename Self>
  auto* At(this Self& self, size_t offset, size_t count = 1) {
    using Item = std::conditional_t<std::is_const_v<Self>, const T, T>;
    const size_t size = self.bytes_.size();
    return offset <= size && count <= (size - offset) / sizeof(T)
               ? reinterpret_cast<Item*>(self.bytes_.data() + offset)
               : nullptr;
  }

  // The fields used are at the same place in 32-bit headers.
  auto& Headers(this auto& self) {
    return *self.template At<IMAGE_NT_HEADERS64>(
        self.template At<IMAGE_DOS_HEADER>(0)->e_lfanew);
  }

  bool Is64Bit() const {
    return Headers().OptionalHeader.Magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC;
  }

  size_t DirectoriesOffset() const;
  auto& Directory(this auto& self, int index) {
    return self.template At<IMAGE_DATA_DIRECTORY>(
        self.DirectoriesOffset())[index];
  }

  size_t SectionsOffset() const;
  auto& Section(this auto& self, size_t index) {
    return self.template At<IMAGE_SECTION_HEADER>(self.SectionsOffset())[index];
  }

  // Where what the loader puts at `rva` is in the file.
  std::optional<size_t> OffsetOf(DWORD rva) const;
  template <typename T>
  auto* AtRva(this auto& self, DWORD rva, size_t count = 1) {
    return self.template At<T>(self.OffsetOf(rva).value_or(MAXSIZE_T), count);
  }

  bool HasRoomForSection() const;
  const Addition* FindAddition() const;
  // What setdll 3.0.0 and older added, with Microsoft Detours.
  void RemoveDetours();

  std::vector<BYTE> bytes_;
  Arch arch_;
};

#endif  // SETDLL_SRC_PE_FILE_H_
