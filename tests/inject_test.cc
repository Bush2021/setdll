#include "inject.h"

#include <windows.h>

#include <filesystem>
#include <fstream>
#include <optional>

#include "gtest/gtest.h"
#include "pe_file.h"
#include "test_files.h"

namespace {

namespace fs = std::filesystem;

class InjectTest : public ProgramTest {
 protected:
  fs::path Beside() const { return program_.parent_path() / kChromePlusDll; }
  fs::path Packed() const {
    return *FindChromePlus(setdll_dir_, program_, ReadProgram().arch());
  }
  PeFile ReadProgram() const { return *PeFile::Read(program_); }
};

TEST_F(InjectTest, ProgramWithChromePlusStarts) {
  ASSERT_EQ(AddChromePlus(setdll_dir_, program_), DWORD{ERROR_SUCCESS});

  EXPECT_TRUE(HasChromePlus(ReadProgram()));
  EXPECT_EQ(ReadAll(Beside()), ReadAll(Packed()));
  EXPECT_EQ(RunProgram(program_), 0u);
}

TEST_F(InjectTest, OtherArchitectureStarts) {
  fs::copy_file(System32BitFile(L"hostname.exe"), program_,
                fs::copy_options::overwrite_existing);
  fs::copy_file(System32BitFile(kChromePlusDll), Beside());
  ASSERT_EQ(AddChromePlus(setdll_dir_, program_), DWORD{ERROR_SUCCESS});

  EXPECT_EQ(RunProgram(program_), 0u);
}

TEST_F(InjectTest, RestoredProgramStarts) {
  const std::string original = ReadAll(program_);
  ASSERT_EQ(AddDll(program_, "missing.dll"), DWORD{ERROR_SUCCESS});
  EXPECT_NE(RunProgram(program_), 0u);
  ASSERT_EQ(RemoveAddedDll(program_), DWORD{ERROR_SUCCESS});

  EXPECT_EQ(ReadAll(program_), original);
  EXPECT_EQ(RunProgram(program_), 0u);
}

TEST_F(InjectTest, UpdatesChromePlus) {
  std::ofstream(Beside()) << "old";
  ASSERT_EQ(AddChromePlus(setdll_dir_, program_), DWORD{ERROR_SUCCESS});

  EXPECT_EQ(ReadAll(Beside()), ReadAll(Packed()));
}

TEST_F(InjectTest, LeavesNoOtherFiles) {
  ASSERT_EQ(AddChromePlus(setdll_dir_, program_), DWORD{ERROR_SUCCESS});
  ASSERT_EQ(RemoveAddedDll(program_), DWORD{ERROR_SUCCESS});

  EXPECT_FALSE(RunsPreviousFile(program_));
  int count = 0;
  for ([[maybe_unused]] const auto& entry :
       fs::directory_iterator(program_.parent_path())) {
    ++count;
  }
  EXPECT_EQ(count, 2);
}

TEST_F(InjectTest, ChangesARunningProgram) {
  fs::copy_file(System32BitFile(L"hostname.exe"), program_,
                fs::copy_options::overwrite_existing);
  fs::copy_file(System32BitFile(kChromePlusDll), Beside());
  // Windows holds on to the file of a DLL in use as it does to a program's.
  const HMODULE running =
      ::LoadLibraryExW(program_.c_str(), nullptr, DONT_RESOLVE_DLL_REFERENCES);
  ASSERT_TRUE(running);
  EXPECT_EQ(AddChromePlus(setdll_dir_, program_), DWORD{ERROR_SUCCESS});
  EXPECT_TRUE(HasChromePlus(ReadProgram()));
  EXPECT_TRUE(RunsPreviousFile(program_));

  ::FreeLibrary(running);
  EXPECT_EQ(RemoveAddedDll(program_), DWORD{ERROR_SUCCESS});
  EXPECT_FALSE(RunsPreviousFile(program_));
}

TEST_F(InjectTest, LeavesOtherFilesAlone) {
  const fs::path text = program_.parent_path() / L"text.exe";
  std::ofstream(text) << "text";

  EXPECT_EQ(AddDll(text, "lz32.dll"), DWORD{ERROR_BAD_EXE_FORMAT});
  EXPECT_EQ(AddChromePlus(setdll_dir_, text), DWORD{ERROR_BAD_EXE_FORMAT});
  EXPECT_EQ(ReadAll(text), "text");
  EXPECT_FALSE(fs::exists(Beside()));
}

TEST_F(InjectTest, FindsThePackedDllFirst) {
  const Arch arch = ReadProgram().arch();
  const fs::path packed = setdll_dir_ / ArchName(arch) / kChromePlusDll;
  fs::copy_file(packed, Beside());
  EXPECT_EQ(FindChromePlus(setdll_dir_, program_, arch), packed);
  fs::remove(packed);
  EXPECT_EQ(FindChromePlus(setdll_dir_, program_, arch), Beside());
  fs::remove(Beside());
  EXPECT_EQ(FindChromePlus(setdll_dir_, program_, arch), std::nullopt);
  EXPECT_EQ(AddChromePlus(setdll_dir_, program_), DWORD{ERROR_MOD_NOT_FOUND});
}

TEST_F(InjectTest, UsersCanChangeTheirOwnPrograms) {
  EXPECT_FALSE(NeedsAdministrator(program_));
}

}  // namespace
