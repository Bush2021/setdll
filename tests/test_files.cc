#include "test_files.h"

#include <windows.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <system_error>

#include "inject.h"
#include "pe_file.h"

namespace fs = std::filesystem;

std::string ReadAll(const fs::path& path) {
  std::ifstream file(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(file), {}};
}

fs::path System32BitFile(const wchar_t* name) {
  wchar_t dir[MAX_PATH];
  ::GetSystemWow64DirectoryW(dir, MAX_PATH);
  return fs::path(dir) / name;
}

fs::path SystemNativeFile(const wchar_t* name) {
  wchar_t dir[MAX_PATH];
  ::GetWindowsDirectoryW(dir, MAX_PATH);
  return fs::path(dir) / L"Sysnative" / name;
}

std::optional<DWORD> RunProgram(const fs::path& program) {
  std::wstring command = L"\"" + program.native() + L"\"";
  STARTUPINFOW startup = {.cb = sizeof(startup),
                          .dwFlags = STARTF_USESTDHANDLES};
  PROCESS_INFORMATION process;
  // Not a missing import, in a message box, but an exit code.
  ::SetErrorMode(SEM_FAILCRITICALERRORS);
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

void ProgramTest::SetUp() {
  // Not the last test's folder: Windows on ARM may still hold a program that
  // just ran there, which keeps it from being deleted.
  dir_ = fs::temp_directory_path() /
         (L"setdll 测试 " + std::to_wstring(::GetCurrentProcessId()));
  dir_ += std::string(".") +
          testing::UnitTest::GetInstance()->current_test_info()->name();
  setdll_dir_ = dir_ / L"setdll";
  program_ = dir_ / L"browser" / L"hostname.exe";
  fs::create_directories(program_.parent_path());
  fs::copy_file(SystemNativeFile(L"hostname.exe"), program_);
  const fs::path dll_dir =
      setdll_dir_ / ArchName(PeFile::Read(program_)->arch());
  fs::create_directories(dll_dir);
  // Any DLL with ordinal #1 will do for Chrome++ Next.
  fs::copy_file(SystemNativeFile(kChromePlusDll), dll_dir / kChromePlusDll);
}

void ProgramTest::TearDown() {
  std::error_code error;
  fs::remove_all(dir_, error);
}
