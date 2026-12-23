#include "dialog.h"

#include <windows.h>

#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>

#include <filesystem>
#include <optional>
#include <string>
#include <system_error>

#include "arch.h"
#include "imports.h"
#include "inject.h"
#include "setdll_resources.h"

namespace {

constexpr int kProgramControls[] = {
    IDC_TARGET_GROUP, IDC_LABEL_FILE,  IDC_TEXT_FILE, IDC_LABEL_ARCH,
    IDC_TEXT_ARCH,    IDC_LABEL_DLL,   IDC_TEXT_DLL,  IDC_BROWSE_DLL,
    IDC_LABEL_STATUS, IDC_TEXT_STATUS, IDC_PRIMARY,
};

std::filesystem::path GetOwnDir() {
  wchar_t path[MAX_PATH];
  ::GetModuleFileNameW(nullptr, path, MAX_PATH);
  return std::filesystem::path(path).parent_path();
}

std::wstring DescribeError(DWORD error, const std::wstring& file) {
  switch (error) {
    case ERROR_SHARING_VIOLATION:
    case ERROR_USER_MAPPED_FILE:
      return file + L" is in use. Close all instances and try again.";
    case ERROR_ACCESS_DENIED:
      return L"Access denied. Try running as administrator.";
    default:
      return L"Patching failed (Win32 error " + std::to_wstring(error) + L").";
  }
}

class InjectDialog {
 public:
  explicit InjectDialog(const wchar_t* program) {
    if (program) {
      program_ = program;
    }
  }

  static INT_PTR CALLBACK Proc(HWND window,
                               UINT message,
                               WPARAM wparam,
                               LPARAM lparam) {
    if (message == WM_INITDIALOG) {
      ::SetWindowLongPtrW(window, DWLP_USER, lparam);
      auto* self = reinterpret_cast<InjectDialog*>(lparam);
      self->window_ = window;
      self->Open(self->program_);
      return TRUE;
    }
    auto* self =
        reinterpret_cast<InjectDialog*>(::GetWindowLongPtrW(window, DWLP_USER));
    return self && self->HandleMessage(message, wparam);
  }

 private:
  bool HandleMessage(UINT message, WPARAM wparam) {
    switch (message) {
      case WM_DROPFILES:
        OpenDropped(reinterpret_cast<HDROP>(wparam));
        return true;
      case WM_COMMAND:
        return HandleCommand(LOWORD(wparam));
      case WM_CLOSE:
        ::EndDialog(window_, 1);
        return true;
      default:
        return false;
    }
  }

  bool HandleCommand(int id) {
    switch (id) {
      case IDC_BROWSE:
        if (const auto path =
                Browse(L"Executables (*.exe)\0*.exe\0All files (*.*)\0*.*\0")) {
          Open(*path);
        }
        return true;
      case IDC_BROWSE_DLL:
        if (const auto path =
                Browse(L"DLL files (*.dll)\0*.dll\0All files (*.*)\0*.*\0")) {
          dll_ = *path;
          ShowProgram();
        }
        return true;
      case IDC_PRIMARY:
        if (done_) {
          ::EndDialog(window_, 0);
        } else {
          Change();
        }
        return true;
      case IDCANCEL:
        ::EndDialog(window_, 1);
        return true;
      default:
        return false;
    }
  }

  std::optional<std::filesystem::path> Browse(const wchar_t* filter) const {
    wchar_t path[MAX_PATH] = L"";
    const std::wstring initial_dir = program_.parent_path().native();
    OPENFILENAMEW dialog = {
        .lStructSize = sizeof(dialog),
        .hwndOwner = window_,
        .lpstrFilter = filter,
        .lpstrFile = path,
        .nMaxFile = MAX_PATH,
        .lpstrInitialDir = initial_dir.c_str(),
        .Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY};
    if (!::GetOpenFileNameW(&dialog)) {
      return std::nullopt;
    }
    return path;
  }

  void OpenDropped(HDROP drop) {
    wchar_t path[MAX_PATH] = L"";
    ::DragQueryFileW(drop, 0, path, MAX_PATH);
    ::DragFinish(drop);
    if (!done_) {
      Open(path);
    }
  }

  void Open(const std::filesystem::path& program) {
    std::error_code error;
    const bool exists = std::filesystem::exists(program, error);
    for (const int id : kProgramControls) {
      ::ShowWindow(::GetDlgItem(window_, id), exists ? SW_SHOW : SW_HIDE);
    }
    if (!exists) {
      return;
    }
    program_ = program;
    arch_ = ReadArch(program_);
    dll_.clear();
    if (arch_) {
      dll_ = FindChromePlus(GetOwnDir(), program_, *arch_)
                 .value_or(std::filesystem::path());
    }
    ShowProgram();
  }

  void ShowProgram() {
    SetText(IDC_PROMPT, L"Drop a different file to swap targets, or:");
    SetText(IDC_TEXT_FILE, program_.native());
    SetText(IDC_TEXT_ARCH, arch_ ? ArchName(*arch_) : L"unknown");
    SetText(IDC_TEXT_DLL, dll_.empty() ? L"(none)" : dll_.native());

    injected_ = !dll_.empty() && IsInjected(program_, dll_);
    const bool can_change = arch_ == kOwnArch && !dll_.empty();
    ::EnableWindow(::GetDlgItem(window_, IDC_PRIMARY), can_change);
    SetText(IDC_PRIMARY, injected_ ? L"Restore" : L"Inject");
    SetText(IDC_TEXT_STATUS, DescribeState());
  }

  std::wstring DescribeState() const {
    if (!arch_) {
      return L"Not a valid Windows executable.";
    }
    const std::wstring arch = ArchName(*arch_);
    if (arch_ != kOwnArch) {
      return L"Use setdll-" + arch + L".exe for this file.";
    }
    if (dll_.empty()) {
      return arch + L"\\" + kChromePlusDll +
             L" is missing. Extract all files of setdll.7z, or click "
             L"Change...";
    }
    return injected_ ? L"Already injected. Click Restore to remove."
                     : L"Not yet injected.";
  }

  void Change() {
    SetText(IDC_TEXT_STATUS, InjectOrRestore());
    SetText(IDC_PRIMARY, L"OK");
    ::EnableWindow(::GetDlgItem(window_, IDC_BROWSE), FALSE);
    ::EnableWindow(::GetDlgItem(window_, IDC_BROWSE_DLL), FALSE);
    done_ = true;
  }

  std::wstring InjectOrRestore() const {
    if (!injected_ && !ExportsOrdinal1(dll_)) {
      return L"Selected DLL is missing ordinal #1 export.";
    }
    const std::wstring program = program_.filename().native();
    const DWORD error =
        injected_ ? RemoveAddedDlls(program_) : Inject(program_, dll_);
    if (error != ERROR_SUCCESS) {
      return DescribeError(error, program);
    }
    return L"Done. " + program +
           (injected_ ? L" no longer loads " : L" now loads ") +
           dll_.filename().native() + L" on launch.";
  }

  void SetText(int id, const std::wstring& text) const {
    ::SetDlgItemTextW(window_, id, text.c_str());
  }

  HWND window_ = nullptr;
  std::filesystem::path program_;
  std::optional<Arch> arch_;
  std::filesystem::path dll_;
  bool injected_ = false;
  bool done_ = false;
};

}  // namespace

int ShowInjectDialog(HINSTANCE instance, const wchar_t* program) {
  const INITCOMMONCONTROLSEX controls = {sizeof(controls),
                                         ICC_STANDARD_CLASSES};
  ::InitCommonControlsEx(&controls);
  InjectDialog dialog(program);
  const INT_PTR result =
      ::DialogBoxParamW(instance, MAKEINTRESOURCEW(IDD_INJECT_DIALOG), nullptr,
                        InjectDialog::Proc, reinterpret_cast<LPARAM>(&dialog));
  return result < 0 ? 1 : 0;
}
