#ifndef SETDLL_TESTS_TEST_FILES_H_
#define SETDLL_TESTS_TEST_FILES_H_

#include <windows.h>

#include <filesystem>
#include <optional>
#include <string>

#include "gtest/gtest.h"

std::string ReadAll(const std::filesystem::path& path);

// Returns the path of a file from System32: the one this program, which is
// 32-bit, gets, or the one Windows' own programs get.
std::filesystem::path System32BitFile(const wchar_t* name);
std::filesystem::path SystemNativeFile(const wchar_t* name);

// Runs `program` and returns its exit code. Windows doesn't start a program
// whose imports it can't load.
std::optional<DWORD> RunProgram(const std::filesystem::path& program);

// Has a folder like the ones users have: with setdll, the Chrome++ Next that
// comes with it, and a browser, which is a copy of one of Windows' programs.
class ProgramTest : public testing::Test {
 protected:
  void SetUp() override;
  void TearDown() override;

  std::filesystem::path dir_;
  std::filesystem::path setdll_dir_;
  std::filesystem::path program_;
};

#endif  // SETDLL_TESTS_TEST_FILES_H_
