#include <windows.h>

#include <filesystem>
#include <fstream>
#include <string>

#include "gtest/gtest.h"
#include "inject.h"
#include "pe_file.h"
#include "test_files.h"

namespace {

namespace fs = std::filesystem;

struct Result {
  DWORD exit_code;
  std::string output;
};

// Runs the setdll.exe built beside this program with its output in a pipe.
Result RunSetdll(const std::wstring& args) {
  SECURITY_ATTRIBUTES inherit = {.nLength = sizeof(inherit),
                                 .bInheritHandle = TRUE};
  HANDLE read_end = nullptr;
  HANDLE write_end = nullptr;
  ::CreatePipe(&read_end, &write_end, &inherit, 0);
  std::wstring command =
      L"\"" + (GetSetdllDir() / L"setdll.exe").native() + L"\" " + args;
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

class CommandLineTest : public ProgramTest {
 protected:
  std::wstring Quoted() const { return L"\"" + program_.native() + L"\""; }
};

TEST_F(CommandLineTest, WritesTheArchitectureToAPipe) {
  const Result result = RunSetdll(L"/t:" + Quoted());

  EXPECT_EQ(result.exit_code, 0u);
  EXPECT_TRUE(result.output.starts_with("PE32")) << result.output;
}

TEST_F(CommandLineTest, AddsAndRemoves) {
  const std::string original = ReadAll(program_);
  fs::copy_file(SystemNativeFile(kChromePlusDll),
                program_.parent_path() / kChromePlusDll);

  for (const wchar_t* option : {L"/a ", L"/d:lz32.dll "}) {
    EXPECT_EQ(RunSetdll(option + Quoted()).exit_code, 0u);
    EXPECT_TRUE(HasChromePlus(*PeFile::Read(program_)));
    EXPECT_EQ(RunSetdll(L"/r " + Quoted()).exit_code, 0u);
    EXPECT_EQ(ReadAll(program_), original);
  }
}

TEST_F(CommandLineTest, RefusesDllsWithoutOrdinal1) {
  EXPECT_EQ(RunSetdll(L"/d:winmm.dll " + Quoted()).exit_code, 2u);
  EXPECT_EQ(RunSetdll(L"/d:missing.dll " + Quoted()).exit_code, 2u);
}

TEST_F(CommandLineTest, ReportsProgramsItCannotChange) {
  std::ofstream(program_) << "text";

  const Result result = RunSetdll(L"/r " + Quoted());
  EXPECT_EQ(result.exit_code, 1u);
  EXPECT_NE(result.output.find("failed"), std::string::npos) << result.output;
}

TEST_F(CommandLineTest, ExplainsBadArguments) {
  const Result result = RunSetdll(L"/x");

  EXPECT_EQ(result.exit_code, 1u);
  EXPECT_NE(result.output.find("Usage:"), std::string::npos) << result.output;
}

}  // namespace
