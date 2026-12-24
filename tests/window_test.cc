#include "window.h"

#include <windows.h>

#include <filesystem>
#include <string>

#include "gtest/gtest.h"
#include "inject.h"
#include "pe_file.h"
#include "test_files.h"

namespace {

BOOL CALLBACK FindSetdllWindow(HWND window, LPARAM found) {
  wchar_t name[16] = L"";
  ::GetClassNameW(window, name, ARRAYSIZE(name));
  if (std::wstring(name) != kWindowClass) {
    return TRUE;
  }
  *reinterpret_cast<HWND*>(found) = window;
  return FALSE;
}

// Runs the setdll.exe built beside this program, with its window hidden.
class WindowTest : public ProgramTest {
 protected:
  void Start(const std::filesystem::path& program) {
    std::wstring command = L"\"" + (GetSetdllDir() / L"setdll.exe").native() +
                           L"\" \"" + program.native() + L"\"";
    STARTUPINFOW startup = {.cb = sizeof(startup),
                            .dwFlags = STARTF_USESHOWWINDOW,
                            .wShowWindow = SW_HIDE};
    ASSERT_TRUE(::CreateProcessW(nullptr, command.data(), nullptr, nullptr,
                                 FALSE, 0, nullptr, nullptr, &startup,
                                 &process_));
    ::WaitForInputIdle(process_.hProcess, 10'000);
    ::EnumThreadWindows(process_.dwThreadId, FindSetdllWindow,
                        reinterpret_cast<LPARAM>(&window_));
    ASSERT_TRUE(window_);
  }

  void TearDown() override {
    ::PostMessageW(window_, WM_CLOSE, 0, 0);
    if (::WaitForSingleObject(process_.hProcess, 10'000) != WAIT_OBJECT_0) {
      ADD_FAILURE() << "The window didn't close.";
      ::TerminateProcess(process_.hProcess, 1);
    }
    ::CloseHandle(process_.hThread);
    ::CloseHandle(process_.hProcess);
    ProgramTest::TearDown();
  }

  void ClickAction() const {
    ::SendMessageW(window_, WM_COMMAND, kActionId, 0);
  }

  std::wstring GetText(int id) const {
    wchar_t text[256] = L"";
    ::SendDlgItemMessageW(window_, id, WM_GETTEXT, ARRAYSIZE(text),
                          reinterpret_cast<LPARAM>(text));
    return text;
  }

  bool HasStyle(int id, LONG style) const {
    return ::GetWindowLongW(::GetDlgItem(window_, id), GWL_STYLE) & style;
  }

  PROCESS_INFORMATION process_ = {};
  HWND window_ = nullptr;
};

TEST_F(WindowTest, AddsAndRemovesChromePlus) {
  const std::string original = ReadAll(program_);
  std::filesystem::copy_file(SystemNativeFile(kChromePlusDll),
                             program_.parent_path() / kChromePlusDll);
  ASSERT_NO_FATAL_FAILURE(Start(program_));
  const std::wstring add = GetText(kActionId);

  ClickAction();
  EXPECT_TRUE(HasChromePlus(*PeFile::Read(program_)));
  EXPECT_NE(GetText(kActionId), add);
  ClickAction();
  EXPECT_EQ(ReadAll(program_), original);
  EXPECT_EQ(GetText(kActionId), add);
  EXPECT_EQ(GetText(kMessageId), L"");
}

TEST_F(WindowTest, OffersNothingWithoutChromePlus) {
  ASSERT_NO_FATAL_FAILURE(Start(program_));

  EXPECT_NE(GetText(kMessageId), L"");
  EXPECT_FALSE(HasStyle(kActionId, WS_VISIBLE));
}

TEST_F(WindowTest, RefusesDlls) {
  ASSERT_NO_FATAL_FAILURE(Start(SystemNativeFile(kChromePlusDll)));

  EXPECT_NE(GetText(kMessageId), L"");
  EXPECT_FALSE(HasStyle(kActionId, WS_VISIBLE));
}

}  // namespace
