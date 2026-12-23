#include "inject.h"

#include <windows.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <vector>

#include "arch.h"
#include "gtest/gtest.h"
#include "imports.h"

namespace {

namespace fs = std::filesystem;

std::string ReadAll(const fs::path& path) {
  std::ifstream file(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(file), {}};
}

fs::path OwnPath() {
  wchar_t path[MAX_PATH];
  ::GetModuleFileNameW(nullptr, path, MAX_PATH);
  return path;
}

fs::path SystemDll(const wchar_t* name) {
  wchar_t dir[MAX_PATH];
  ::GetSystemDirectoryW(dir, MAX_PATH);
  return fs::path(dir) / name;
}

// Runs `program` and returns its exit code. Windows doesn't start a program
// whose imports it can't load.
std::optional<DWORD> RunProgram(const fs::path& program) {
  std::wstring command = L"\"" + program.native() + L"\" --gtest_list_tests";
  STARTUPINFOW startup = {.cb = sizeof(startup),
                          .dwFlags = STARTF_USESTDHANDLES};
  PROCESS_INFORMATION process;
  if (!::CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW, nullptr, nullptr, &startup,
                        &process)) {
    return std::nullopt;
  }
  ::WaitForSingleObject(process.hProcess, INFINITE);
  DWORD exit_code = 0;
  ::GetExitCodeProcess(process.hProcess, &exit_code);
  ::CloseHandle(process.hThread);
  ::CloseHandle(process.hProcess);
  return exit_code;
}

// `program_` is a copy of this test program.
class InjectTest : public testing::Test {
 protected:
  void SetUp() override {
    // Not a missing import, in a message box, but an exit code.
    ::SetErrorMode(SEM_FAILCRITICALERRORS);
    dir_ = fs::temp_directory_path() /
           (L"setdll 测试 " + std::to_wstring(::GetCurrentProcessId()));
    setdll_dir_ = dir_ / L"setdll";
    program_ = dir_ / L"browser" / L"program.exe";
    fs::create_directories(program_.parent_path());
    fs::create_directories(setdll_dir_ / ArchName(kOwnArch));
    fs::copy_file(OwnPath(), program_);
    // Any DLL with ordinal #1 will do for Chrome++ Next.
    fs::copy_file(SystemDll(kChromePlusDll), PackedDll());
  }

  void TearDown() override {
    std::error_code error;
    fs::remove_all(dir_, error);
  }

  fs::path PackedDll() const {
    return setdll_dir_ / ArchName(kOwnArch) / kChromePlusDll;
  }

  fs::path dir_;
  fs::path setdll_dir_;
  fs::path program_;
};

TEST_F(InjectTest, InjectedProgramStarts) {
  ASSERT_EQ(Inject(program_, PackedDll()), DWORD{ERROR_SUCCESS});

  EXPECT_EQ(GetAddedDlls(program_), std::vector<std::string>{"lz32.dll"});
  EXPECT_TRUE(IsInjected(program_, PackedDll()));
  EXPECT_EQ(RunProgram(program_), 0u);
  const fs::path copy = program_.parent_path() / kChromePlusDll;
  EXPECT_EQ(ReadAll(copy), ReadAll(PackedDll()));
}

TEST_F(InjectTest, RestoredProgramStarts) {
  ASSERT_EQ(AddDll(program_, "missing.dll"), DWORD{ERROR_SUCCESS});
  EXPECT_NE(RunProgram(program_), 0u);
  ASSERT_EQ(RemoveAddedDlls(program_), DWORD{ERROR_SUCCESS});

  EXPECT_TRUE(GetAddedDlls(program_).empty());
  EXPECT_EQ(RunProgram(program_), 0u);
}

TEST_F(InjectTest, KeepsThePreviousProgram) {
  const std::string original = ReadAll(program_);
  ASSERT_EQ(Inject(program_, PackedDll()), DWORD{ERROR_SUCCESS});

  fs::path backup = program_;
  backup += L"~";
  EXPECT_EQ(ReadAll(backup), original);
}

TEST_F(InjectTest, ReplacesTheDllAddedBefore) {
  ASSERT_EQ(AddDll(program_, "version-x64.dll"), DWORD{ERROR_SUCCESS});
  EXPECT_FALSE(IsInjected(program_, PackedDll()));
  ASSERT_EQ(Inject(program_, PackedDll()), DWORD{ERROR_SUCCESS});

  EXPECT_EQ(GetAddedDlls(program_), std::vector<std::string>{"lz32.dll"});
}

TEST_F(InjectTest, UpdatesChromePlusButNoOtherDll) {
  const fs::path old_chrome_plus = program_.parent_path() / kChromePlusDll;
  std::ofstream(old_chrome_plus) << "old";
  const fs::path own_dll = program_.parent_path() / L"winhttp.dll";
  std::ofstream(own_dll) << "own";

  ASSERT_EQ(Inject(program_, PackedDll()), DWORD{ERROR_SUCCESS});
  EXPECT_EQ(ReadAll(old_chrome_plus), ReadAll(PackedDll()));
  ASSERT_EQ(Inject(program_, SystemDll(L"winhttp.dll")), DWORD{ERROR_SUCCESS});
  EXPECT_EQ(ReadAll(own_dll), "own");
}

TEST_F(InjectTest, LeavesOtherFilesAlone) {
  const fs::path text = program_.parent_path() / L"text.exe";
  std::ofstream(text) << "text";

  EXPECT_NE(AddDll(text, "lz32.dll"), DWORD{ERROR_SUCCESS});
  EXPECT_EQ(ReadAll(text), "text");
  EXPECT_FALSE(fs::exists(program_.parent_path() / L"text.exe#"));
  EXPECT_FALSE(fs::exists(program_.parent_path() / L"text.exe~"));
}

TEST_F(InjectTest, FindsThePackedDllFirst) {
  const fs::path beside = program_.parent_path() / kChromePlusDll;
  EXPECT_EQ(FindChromePlus(setdll_dir_, program_, kOwnArch), PackedDll());
  fs::copy_file(PackedDll(), beside);
  EXPECT_EQ(FindChromePlus(setdll_dir_, program_, kOwnArch), PackedDll());
  fs::remove(PackedDll());
  EXPECT_EQ(FindChromePlus(setdll_dir_, program_, kOwnArch), beside);
  fs::remove(beside);
  EXPECT_EQ(FindChromePlus(setdll_dir_, program_, kOwnArch), std::nullopt);
}

TEST(ExportsOrdinal1Test, ReadsTheExports) {
  EXPECT_TRUE(ExportsOrdinal1(SystemDll(L"lz32.dll")));
  EXPECT_FALSE(ExportsOrdinal1(SystemDll(L"winmm.dll")));
}

TEST(ReadArchTest, ReadsTheArchitecture) {
  EXPECT_EQ(ReadArch(OwnPath()), kOwnArch);
  EXPECT_EQ(ReadArch(SystemDll(L"drivers\\etc\\hosts")), std::nullopt);
}

}  // namespace
