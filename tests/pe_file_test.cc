#include "pe_file.h"

#include <windows.h>

#include <algorithm>
#include <cstring>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "test_files.h"

namespace {

PeFile ReadSystemFile(const wchar_t* name) {
  return *PeFile::Read(System32BitFile(name));
}

IMAGE_NT_HEADERS32& Headers(std::vector<BYTE>& bytes) {
  return *reinterpret_cast<IMAGE_NT_HEADERS32*>(
      bytes.data() +
      reinterpret_cast<IMAGE_DOS_HEADER*>(bytes.data())->e_lfanew);
}

// Changes a 32-bit program the way Detours does, as far as undoing it goes.
std::vector<BYTE> AddWithDetours(std::vector<BYTE> bytes) {
  IMAGE_NT_HEADERS32* headers = &Headers(bytes);
  const IMAGE_DATA_DIRECTORY* directories =
      headers->OptionalHeader.DataDirectory;
  const IMAGE_DATA_DIRECTORY imports =
      directories[IMAGE_DIRECTORY_ENTRY_IMPORT];
  const IMAGE_DATA_DIRECTORY bound =
      directories[IMAGE_DIRECTORY_ENTRY_BOUND_IMPORT];
  const IMAGE_DATA_DIRECTORY addresses = directories[IMAGE_DIRECTORY_ENTRY_IAT];
  const DWORD headers_offset =
      reinterpret_cast<const IMAGE_DOS_HEADER*>(bytes.data())->e_lfanew;
  const WORD count = headers->FileHeader.NumberOfSections++;
  IMAGE_SECTION_HEADER* section = &IMAGE_FIRST_SECTION(headers)[count];
  const IMAGE_SECTION_HEADER& last = section[-1];
  *section = {.VirtualAddress = headers->OptionalHeader.SizeOfImage,
              .SizeOfRawData = 0x400,
              .PointerToRawData = last.PointerToRawData + last.SizeOfRawData};
  std::memcpy(section->Name, ".detour", 8);
  const DWORD fields[] = {
      64,
      0x00727444,
      0,
      0,
      imports.VirtualAddress,
      imports.Size,
      bound.VirtualAddress,
      bound.Size,
      addresses.VirtualAddress,
      addresses.Size,
      headers->OptionalHeader.SizeOfImage,
      headers_offset,
  };
  std::vector<BYTE> data(section->SizeOfRawData);
  std::memcpy(data.data(), fields, sizeof(fields));
  std::memcpy(data.data() + 64, bytes.data(), headers_offset);
  headers->OptionalHeader.SizeOfImage += 0x1000;
  headers->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT] = {1, 2};
  headers->OptionalHeader
      .DataDirectory[IMAGE_DIRECTORY_ENTRY_BOUND_IMPORT] = {};
  // The signature follows the sections.
  bytes.insert(bytes.begin() + section->PointerToRawData, data.begin(),
               data.end());
  constexpr DWORD kNewHeadersOffset = 0x80;
  const auto headers_begin = bytes.begin() + headers_offset;
  const auto section_header = headers_begin + sizeof(IMAGE_NT_HEADERS32) +
                              count * sizeof(IMAGE_SECTION_HEADER);
  const std::vector<BYTE> moved(headers_begin,
                                section_header + sizeof(IMAGE_SECTION_HEADER));
  std::fill_n(section_header, sizeof(IMAGE_SECTION_HEADER), BYTE{0});
  std::ranges::copy(moved, bytes.begin() + kNewHeadersOffset);
  std::fill(bytes.begin() + sizeof(IMAGE_DOS_HEADER),
            bytes.begin() + kNewHeadersOffset, BYTE{1});
  reinterpret_cast<IMAGE_DOS_HEADER*>(bytes.data())->e_lfanew =
      kNewHeadersOffset;
  return bytes;
}

TEST(PeFileTest, ReadsTheArchitecture) {
  EXPECT_EQ(ReadSystemFile(L"hostname.exe").arch(), Arch::kX86);
  EXPECT_NE(PeFile::Read(SystemNativeFile(L"hostname.exe"))->arch(),
            Arch::kX86);
}

TEST(PeFileTest, TellsProgramsFromDlls) {
  EXPECT_FALSE(ReadSystemFile(L"hostname.exe").IsDll());
  EXPECT_TRUE(ReadSystemFile(L"lz32.dll").IsDll());
}

TEST(PeFileTest, RefusesOtherFiles) {
  EXPECT_EQ(PeFile::Parse({}), std::nullopt);
  EXPECT_EQ(PeFile::Parse(std::vector<BYTE>(4096)), std::nullopt);
  std::vector<BYTE> cut_off = ReadSystemFile(L"hostname.exe").bytes();
  cut_off.resize(300);
  EXPECT_EQ(PeFile::Parse(std::move(cut_off)), std::nullopt);
  EXPECT_EQ(PeFile::Read(L"C:\\no such file.exe").error(),
            DWORD{ERROR_FILE_NOT_FOUND});
}

TEST(PeFileTest, FindsOrdinal1) {
  EXPECT_TRUE(ReadSystemFile(L"lz32.dll").ExportsOrdinal1());
  EXPECT_FALSE(ReadSystemFile(L"winmm.dll").ExportsOrdinal1());
  EXPECT_FALSE(ReadSystemFile(L"hostname.exe").ExportsOrdinal1());
}

TEST(PeFileTest, GivesBackTheOriginalFile) {
  for (const auto& path :
       {System32BitFile(L"hostname.exe"), SystemNativeFile(L"hostname.exe")}) {
    PeFile file = *PeFile::Read(path);
    const std::vector<BYTE> original = file.bytes();
    ASSERT_TRUE(file.AddDll("lz32.dll"));
    EXPECT_NE(file.bytes(), original);
    EXPECT_EQ(PeFile::Parse(file.bytes())->GetAddedDll(), "lz32.dll");

    file.RemoveAddedDll();
    EXPECT_EQ(file.bytes(), original);
    EXPECT_EQ(file.GetAddedDll(), "");
  }
}

TEST(PeFileTest, KeepsOneAddedDll) {
  PeFile once = ReadSystemFile(L"hostname.exe");
  PeFile twice = once;
  ASSERT_TRUE(once.AddDll("lz32.dll"));
  ASSERT_TRUE(twice.AddDll("version-x86.dll"));
  ASSERT_TRUE(twice.AddDll("lz32.dll"));

  EXPECT_EQ(twice.bytes(), once.bytes());
}

TEST(PeFileTest, RefusesHeadersWithoutRoom) {
  std::vector<BYTE> bytes = ReadSystemFile(L"hostname.exe").bytes();
  IMAGE_NT_HEADERS32& headers = Headers(bytes);
  IMAGE_FIRST_SECTION(&headers)
  [headers.FileHeader.NumberOfSections].Name[0] = 1;
  PeFile file = *PeFile::Parse(bytes);

  EXPECT_FALSE(file.AddDll("lz32.dll"));
  EXPECT_EQ(file.bytes(), bytes);
}

TEST(PeFileTest, UndoesDetours) {
  const std::vector<BYTE> original = ReadSystemFile(L"hostname.exe").bytes();
  PeFile file = *PeFile::Parse(AddWithDetours(original));
  EXPECT_NE(file.bytes(), original);

  file.RemoveAddedDll();
  EXPECT_EQ(file.bytes(), original);
}

}  // namespace
