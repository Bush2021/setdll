#include <windows.h>

#include <filesystem>
#include <fstream>
#include <string>

#include "gtest/gtest.h"

namespace {

namespace fs = std::filesystem;

struct Result {
  DWORD exit_code;
  std::string output;
};

fs::path OwnPath() {
  wchar_t path[MAX_PATH];
  ::GetModuleFileNameW(nullptr, path, MAX_PATH);
  return path;
}

// Runs the setdll.exe built beside this program with its output in a pipe.
Result RunSetdll(const std::wstring& args) {
  SECURITY_ATTRIBUTES inherit = {.nLength = sizeof(inherit),
                                 .bInheritHandle = TRUE};
  HANDLE read_end = nullptr;
  HANDLE write_end = nullptr;
  ::CreatePipe(&read_end, &write_end, &inherit, 0);
  std::wstring command = L"\"" +
                         (OwnPath().parent_path() / L"setdll.exe").native() +
                         L"\" " + args;
  STARTUPINFOW startup = {.cb = sizeof(startup),
                          .dwFlags = STARTF_USESTDHANDLES,
                          .hStdOutput = write_end,
                          .hStdError = write_end};
  PROCESS_INFORMATION process = {};
  const BOOL started =
      ::CreateProcessW(nullptr, command.data(), nullptr, nullptr, TRUE, 0,
                       nullptr, nullptr, &startup, &process);
  ::CloseHandle(write_end);
  Result result = {.exit_code = static_cast<DWORD>(-1)};
  if (started) {
    char buffer[4096];
    DWORD read = 0;
    while (::ReadFile(read_end, buffer, sizeof(buffer), &read, nullptr) &&
           read) {
      result.output.append(buffer, read);
    }
    ::WaitForSingleObject(process.hProcess, INFINITE);
    ::GetExitCodeProcess(process.hProcess, &result.exit_code);
    ::CloseHandle(process.hThread);
    ::CloseHandle(process.hProcess);
  }
  ::CloseHandle(read_end);
  return result;
}

fs::path CopyOwnProgram(const wchar_t* name) {
  const fs::path copy =
      fs::path(testing::TempDir()) /
      (std::to_wstring(::GetCurrentProcessId()) + L" " + name);
  fs::copy_file(OwnPath(), copy, fs::copy_options::overwrite_existing);
  return copy;
}

void RemoveWithBackup(const fs::path& program) {
  fs::path backup = program;
  backup += L"~";
  std::error_code error;
  fs::remove(program, error);
  fs::remove(backup, error);
}

TEST(CommandLineTest, WritesTheArchitectureToAPipe) {
  const Result result = RunSetdll(L"\"/t:" + OwnPath().native() + L"\"");

  EXPECT_EQ(result.exit_code, 0u);
  EXPECT_TRUE(result.output.starts_with("PE32")) << result.output;
}

TEST(CommandLineTest, AddsAndRemoves) {
  const fs::path program = CopyOwnProgram(L"program.exe");
  const std::wstring quoted = L"\"" + program.native() + L"\"";

  EXPECT_EQ(RunSetdll(L"/d:lz32.dll " + quoted).exit_code, 0u);
  EXPECT_NE(fs::file_size(program), fs::file_size(OwnPath()));
  EXPECT_EQ(RunSetdll(L"/r " + quoted).exit_code, 0u);
  RemoveWithBackup(program);
}

TEST(CommandLineTest, ReportsProgramsItCannotChange) {
  const fs::path text = CopyOwnProgram(L"text.exe");
  std::ofstream(text) << "text";

  const Result result = RunSetdll(L"/r \"" + text.native() + L"\"");
  EXPECT_EQ(result.exit_code, 1u);
  EXPECT_NE(result.output.find("failed"), std::string::npos) << result.output;
  RemoveWithBackup(text);
}

TEST(CommandLineTest, ExplainsBadArguments) {
  const Result result = RunSetdll(L"/x");

  EXPECT_EQ(result.exit_code, 1u);
  EXPECT_NE(result.output.find("Usage:"), std::string::npos) << result.output;
}

}  // namespace
