#include "window.h"

#include <windows.h>

#include <commctrl.h>
#include <dwmapi.h>
#include <roapi.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <wrl/client.h>

#include <expected>
#include <filesystem>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "inject.h"
#include "painter.h"
#include "pe_file.h"
#include "strings.h"
#include "theme.h"

namespace {

using Microsoft::WRL::ComPtr;

constexpr int kTitleId = 100;
constexpr int kFolderId = 101;
constexpr int kBrowseId = 103;

// In units of 1/96 inch.
constexpr float kWidth = 360;
constexpr float kHeight = 252;
constexpr float kPadding = 20;
constexpr float kInnerWidth = kWidth - 2 * kPadding;
constexpr float kButtonTop = 200;
constexpr float kButtonHeight = 32;
constexpr float kButtonGap = 8;
constexpr float kBrowseWidth = 96;
constexpr float kButtonRadius = 4;
constexpr float kProgramIconSize = 64;
constexpr float kShieldSize = 16;
constexpr D2D1_RECT_F kDropZone = {kPadding, kPadding, kWidth - kPadding,
                                   kButtonTop - 16};

constexpr DWORD kStyle =
    WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN;

struct Message {
  std::wstring text;
  bool is_error = false;
};

// Returns what a shortcut to a program, such as the one on the desktop, is for.
std::filesystem::path ResolveShortcut(const std::filesystem::path& path) {
  ComPtr<IShellLinkW> link;
  ComPtr<IPersistFile> file;
  wchar_t target[MAX_PATH] = L"";
  if (::_wcsicmp(path.extension().c_str(), L".lnk") != 0 ||
      FAILED(::CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&link))) ||
      FAILED(link.As(&file)) || FAILED(file->Load(path.c_str(), STGM_READ)) ||
      link->GetPath(target, MAX_PATH, nullptr, 0) != S_OK) {
    return path;
  }
  return target;
}

// Returns the name the user knows `program` by.
std::wstring GetProgramName(const std::filesystem::path& program) {
  std::vector<BYTE> info(::GetFileVersionInfoSizeW(program.c_str(), nullptr));
  struct {
    WORD language;
    WORD code_page;
  }* translation = nullptr;
  UINT size = 0;
  if (!info.empty() &&
      ::GetFileVersionInfoW(program.c_str(), 0, static_cast<DWORD>(info.size()),
                            info.data()) &&
      ::VerQueryValueW(info.data(), L"\\VarFileInfo\\Translation",
                       reinterpret_cast<void**>(&translation), &size) &&
      size >= sizeof(*translation)) {
    wchar_t key[64];
    ::swprintf_s(key, L"\\StringFileInfo\\%04x%04x\\FileDescription",
                 translation->language, translation->code_page);
    const wchar_t* name = nullptr;
    if (::VerQueryValueW(info.data(), key,
                         reinterpret_cast<void**>(const_cast<wchar_t**>(&name)),
                         &size) &&
        size > 1) {
      return name;
    }
  }
  return program.filename();
}

HICON LoadIconFrom(const wchar_t* file, int index, int size) {
  HICON icon = nullptr;
  ::PrivateExtractIconsW(file, index, size, size, &icon, nullptr, 1, 0);
  return icon;
}

HICON LoadShield(int size) {
  SHSTOCKICONINFO info = {.cbSize = sizeof(info)};
  return SUCCEEDED(::SHGetStockIconInfo(SIID_SHIELD, SHGSI_ICONLOCATION, &info))
             ? LoadIconFrom(info.szPath, info.iIcon, size)
             : nullptr;
}

// Lets another setdll, which Windows asks the user about, change `program`.
DWORD ChangeAsAdministrator(const std::filesystem::path& program, bool adds) {
  wchar_t setdll[MAX_PATH];
  ::GetModuleFileNameW(nullptr, setdll, MAX_PATH);
  const std::wstring arguments =
      (adds ? L"/a \"" : L"/r \"") + program.native() + L"\"";
  SHELLEXECUTEINFOW info = {.cbSize = sizeof(info),
                            .fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC,
                            .lpVerb = L"runas",
                            .lpFile = setdll,
                            .lpParameters = arguments.c_str()};
  if (!::ShellExecuteExW(&info)) {
    return ::GetLastError();
  }
  DWORD exit_code = 0;
  ::WaitForSingleObject(info.hProcess, INFINITE);
  ::GetExitCodeProcess(info.hProcess, &exit_code);
  ::CloseHandle(info.hProcess);
  // An administrator only fails when the file is in use.
  return exit_code == 0 ? ERROR_SUCCESS : ERROR_SHARING_VIOLATION;
}

Message DescribeResult(const std::filesystem::path& program, DWORD error) {
  switch (error) {
    case ERROR_SUCCESS:
      return {RunsPreviousFile(program) ? GetStrings().restart : L""};
    case ERROR_ACCESS_DENIED:
    case ERROR_SHARING_VIOLATION:
    case ERROR_USER_MAPPED_FILE:
      return {GetStrings().in_use, true};
    default:
      return {DescribeError(error), true};
  }
}

class Window {
 public:
  explicit Window(HINSTANCE instance) : painter_(GetStrings().locale) {
    const WNDCLASSW window_class = {
        .lpfnWndProc = WindowProc,
        .hInstance = instance,
        .hIcon = ::LoadIconW(instance, MAKEINTRESOURCEW(1)),
        .hCursor = ::LoadCursorW(nullptr, IDC_ARROW),
        .lpszClassName = kWindowClass};
    ::RegisterClassW(&window_class);
    window_ =
        ::CreateWindowExW(WS_EX_ACCEPTFILES | WS_EX_CONTROLPARENT, kWindowClass,
                          L"setdll", kStyle, CW_USEDEFAULT, CW_USEDEFAULT, 0, 0,
                          nullptr, nullptr, instance, this);
    title_ = CreateControl(L"STATIC", SS_OWNERDRAW, kTitleId);
    folder_ = CreateControl(L"STATIC", SS_OWNERDRAW, kFolderId);
    message_text_ = CreateControl(L"STATIC", SS_OWNERDRAW, kMessageId);
    browse_ = CreateControl(L"BUTTON", BS_OWNERDRAW | WS_TABSTOP, kBrowseId);
    action_ = CreateControl(L"BUTTON", BS_OWNERDRAW | WS_TABSTOP, kActionId);
    for (const HWND button : {browse_, action_}) {
      ::SetWindowSubclass(button, ButtonProc, 0,
                          reinterpret_cast<DWORD_PTR>(this));
    }
    Center();
    ApplyTheme();
  }
  Window(const Window&) = delete;
  Window& operator=(const Window&) = delete;
  ~Window() { ::DestroyIcon(icon_); }

  void Run(const std::filesystem::path& program, int show) {
    Open(program);
    ::ShowWindow(window_, show);
    ::SetFocus(can_act_ ? action_ : browse_);
    MSG message;
    while (::GetMessageW(&message, nullptr, 0, 0) > 0) {
      if (!::IsDialogMessageW(window_, &message)) {
        ::TranslateMessage(&message);
        ::DispatchMessageW(&message);
      }
    }
  }

 private:
  static LRESULT CALLBACK WindowProc(HWND window,
                                     UINT message,
                                     WPARAM wparam,
                                     LPARAM lparam) {
    if (message == WM_NCCREATE) {
      const auto* create = reinterpret_cast<CREATESTRUCTW*>(lparam);
      ::SetWindowLongPtrW(window, GWLP_USERDATA,
                          reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    }
    auto* self =
        reinterpret_cast<Window*>(::GetWindowLongPtrW(window, GWLP_USERDATA));
    return self && self->HandleMessage(message, wparam, lparam)
               ? 0
               : ::DefWindowProcW(window, message, wparam, lparam);
  }

  static LRESULT CALLBACK ButtonProc(HWND button,
                                     UINT message,
                                     WPARAM wparam,
                                     LPARAM lparam,
                                     UINT_PTR,
                                     DWORD_PTR window) {
    auto* self = reinterpret_cast<Window*>(window);
    if (message == WM_MOUSEMOVE && self->hot_button_ != button) {
      TRACKMOUSEEVENT track = {
          .cbSize = sizeof(track), .dwFlags = TME_LEAVE, .hwndTrack = button};
      ::TrackMouseEvent(&track);
      self->hot_button_ = button;
      ::InvalidateRect(button, nullptr, FALSE);
    } else if (message == WM_MOUSELEAVE) {
      self->hot_button_ = nullptr;
      ::InvalidateRect(button, nullptr, FALSE);
    }
    return ::DefSubclassProc(button, message, wparam, lparam);
  }

  bool HandleMessage(UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
      case WM_PAINT:
        Paint();
        return true;
      case WM_DRAWITEM:
        PaintControl(*reinterpret_cast<const DRAWITEMSTRUCT*>(lparam));
        return true;
      case WM_COMMAND:
        HandleCommand(LOWORD(wparam));
        return true;
      case WM_DROPFILES:
        OpenDropped(reinterpret_cast<HDROP>(wparam));
        return true;
      case WM_SETTINGCHANGE:
        ApplyTheme();
        return false;
      case WM_DPICHANGED: {
        const auto& bounds = *reinterpret_cast<const RECT*>(lparam);
        ::SetWindowPos(window_, nullptr, bounds.left, bounds.top,
                       bounds.right - bounds.left, bounds.bottom - bounds.top,
                       SWP_NOZORDER | SWP_NOACTIVATE);
        LoadProgramIcon();
        Layout();
        return true;
      }
      case WM_DESTROY:
        ::PostQuitMessage(0);
        return true;
      default:
        return false;
    }
  }

  void HandleCommand(int id) {
    switch (id) {
      case kBrowseId:
        Browse();
        break;
      case kActionId:
        Act();
        break;
      // Enter, which an owner-drawn button leaves to the window.
      case IDOK:
        ::SendMessageW(::GetFocus(), BM_CLICK, 0, 0);
        break;
      case IDCANCEL:
        ::DestroyWindow(window_);
        break;
    }
  }

  void Browse() {
    ComPtr<IFileOpenDialog> dialog;
    ComPtr<IShellItem> item;
    wchar_t* path = nullptr;
    constexpr COMDLG_FILTERSPEC kPrograms = {L"*.exe", L"*.exe"};
    if (SUCCEEDED(::CoCreateInstance(CLSID_FileOpenDialog, nullptr,
                                     CLSCTX_INPROC_SERVER,
                                     IID_PPV_ARGS(&dialog))) &&
        SUCCEEDED(dialog->SetFileTypes(1, &kPrograms)) &&
        SUCCEEDED(dialog->Show(window_)) &&
        SUCCEEDED(dialog->GetResult(&item)) &&
        SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
      Open(path);
      ::CoTaskMemFree(path);
    }
  }

  void OpenDropped(HDROP drop) {
    wchar_t path[MAX_PATH] = L"";
    ::DragQueryFileW(drop, 0, path, MAX_PATH);
    ::DragFinish(drop);
    Open(path);
  }

  void Open(const std::filesystem::path& program) {
    program_ = ResolveShortcut(program);
    message_ = {};
    Refresh();
  }

  void Act() {
    const DWORD error = needs_administrator_
                            ? ChangeAsAdministrator(program_, !is_added_)
                        : is_added_ ? RemoveAddedDll(program_)
                                    : AddChromePlus(GetSetdllDir(), program_);
    if (error == ERROR_CANCELLED) {
      return;
    }
    message_ = DescribeResult(program_, error);
    Refresh();
  }

  // Shows `program_` as it is now, or asks for another if it isn't a program.
  void Refresh() {
    can_act_ = false;
    is_added_ = false;
    needs_administrator_ = false;
    if (!program_.empty()) {
      if (std::expected<PeFile, DWORD> file = PeFile::Read(program_);
          file && !file->IsDll()) {
        CheckProgram(std::move(*file));
      } else {
        program_.clear();
        const DWORD error = file ? ERROR_BAD_EXE_FORMAT : file.error();
        message_ = {error == ERROR_BAD_EXE_FORMAT ? GetStrings().not_a_program
                                                  : DescribeError(error),
                    true};
      }
    }
    LoadProgramIcon();
    const Strings& strings = GetStrings();
    ::SetWindowTextW(title_, program_.empty()
                                 ? strings.drop
                                 : GetProgramName(program_).c_str());
    ::SetWindowTextW(folder_, program_.parent_path().c_str());
    ::SetWindowTextW(message_text_, message_.text.c_str());
    ::SetWindowTextW(browse_, can_act_ ? strings.change : strings.choose);
    ::SetWindowTextW(action_, is_added_ ? strings.remove : strings.add);
    Layout();
  }

  void CheckProgram(PeFile file) {
    is_added_ = HasChromePlus(file);
    needs_administrator_ = NeedsAdministrator(program_);
    if (!is_added_ && !FindChromePlus(GetSetdllDir(), program_, file.arch())) {
      message_ = {GetStrings().missing_files, true};
    } else if (!is_added_ && !file.AddDll("")) {
      message_ = {GetStrings().cannot_change, true};
    } else {
      can_act_ = true;
    }
  }

  HWND CreateControl(const wchar_t* window_class, DWORD style, int id) const {
    return ::CreateWindowExW(
        0, window_class, L"", WS_CHILD | style, 0, 0, 0, 0, window_,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
  }

  UINT GetDpi() const { return ::GetDpiForWindow(window_); }
  int ToPixels(float length) const {
    return static_cast<int>(length * GetDpi() / USER_DEFAULT_SCREEN_DPI + .5f);
  }

  // Sizes the window and puts it in the middle of the screen it is on.
  void Center() {
    MONITORINFO monitor = {.cbSize = sizeof(monitor)};
    ::GetMonitorInfoW(::MonitorFromWindow(window_, MONITOR_DEFAULTTONEAREST),
                      &monitor);
    RECT bounds = {0, 0, ToPixels(kWidth), ToPixels(kHeight)};
    ::AdjustWindowRectExForDpi(&bounds, kStyle, FALSE, 0, GetDpi());
    const int width = bounds.right - bounds.left;
    const int height = bounds.bottom - bounds.top;
    const RECT& area = monitor.rcWork;
    ::SetWindowPos(window_, nullptr, (area.left + area.right - width) / 2,
                   (area.top + area.bottom - height) / 2, width, height,
                   SWP_NOZORDER | SWP_NOACTIVATE);
  }

  void ApplyTheme() {
    theme_ = ReadTheme();
    const BOOL is_dark = theme_.is_dark;
    ::DwmSetWindowAttribute(window_, DWMWA_USE_IMMERSIVE_DARK_MODE, &is_dark,
                            sizeof(is_dark));
    const COLORREF caption =
        RGB(theme_.background.r * 255 + .5f, theme_.background.g * 255 + .5f,
            theme_.background.b * 255 + .5f);
    ::DwmSetWindowAttribute(window_, DWMWA_CAPTION_COLOR, &caption,
                            sizeof(caption));
    Redraw();
  }

  void Redraw() const {
    ::RedrawWindow(window_, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
  }

  void LoadProgramIcon() {
    ::DestroyIcon(std::exchange(
        icon_, LoadIconFrom(program_.c_str(), 0, ToPixels(kProgramIconSize))));
  }

  // The program stands in the middle of the space the message leaves.
  float GetProgramTop() const { return message_.text.empty() ? 34.f : 20.f; }

  void Layout() const {
    const bool has_program = !program_.empty();
    const float title_top =
        has_program ? GetProgramTop() + kProgramIconSize + 12 : 88;
    // Clear of the drop zone's border.
    Place(title_, kPadding + 8, title_top, kInnerWidth - 16, 28, true);
    Place(folder_, kPadding, title_top + 30, kInnerWidth, 18, has_program);
    Place(message_text_, kPadding + 8, title_top + (has_program ? 58 : 36),
          kInnerWidth - 16, 34, !message_.text.empty());
    const float browse_width = can_act_ ? kBrowseWidth : kInnerWidth;
    Place(browse_, kPadding, kButtonTop, browse_width, kButtonHeight, true);
    const float action_left = kPadding + browse_width + kButtonGap;
    Place(action_, action_left, kButtonTop, kWidth - kPadding - action_left,
          kButtonHeight, can_act_);
    if (!can_act_ && ::GetFocus() == action_) {
      ::SetFocus(browse_);
    }
    Redraw();
  }

  void Place(HWND control,
             float left,
             float top,
             float width,
             float height,
             bool is_shown) const {
    ::SetWindowPos(control, nullptr, ToPixels(left), ToPixels(top),
                   ToPixels(left + width) - ToPixels(left), ToPixels(height),
                   SWP_NOZORDER | SWP_NOACTIVATE |
                       (is_shown ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
  }

  void Paint() {
    PAINTSTRUCT paint;
    const HDC dc = ::BeginPaint(window_, &paint);
    RECT bounds;
    ::GetClientRect(window_, &bounds);
    painter_.Paint(dc, bounds, GetDpi(), theme_.background, [this] {
      if (program_.empty()) {
        painter_.OutlineBox(kDropZone, 8, theme_.drop_zone_border, 1, true);
        return;
      }
      const float left = (kWidth - kProgramIconSize) / 2;
      const float top = GetProgramTop();
      if (icon_) {
        painter_.DrawIcon(icon_, {left, top, left + kProgramIconSize,
                                  top + kProgramIconSize});
      }
      if (is_added_) {
        DrawBadge({left + 41, top + 45});
      }
    });
    ::EndPaint(window_, &paint);
  }

  // Draws "++" on the corner of the icon, set off from it.
  void DrawBadge(D2D1_POINT_2F corner) {
    constexpr float kBadgeWidth = 34;
    constexpr float kBadgeHeight = 20;
    constexpr float kEdge = 3;
    constexpr float kArm = 4;
    const D2D1_RECT_F badge = {corner.x, corner.y, corner.x + kBadgeWidth,
                               corner.y + kBadgeHeight};
    painter_.FillBox({badge.left - kEdge, badge.top - kEdge,
                      badge.right + kEdge, badge.bottom + kEdge},
                     kBadgeHeight / 2 + kEdge, theme_.background);
    painter_.FillBox(badge, kBadgeHeight / 2, theme_.accent);
    const float y = corner.y + kBadgeHeight / 2;
    for (const float x : {badge.left + 11, badge.right - 11}) {
      painter_.DrawLine({x - kArm, y}, {x + kArm, y}, theme_.accent_text,
                        1.75f);
      painter_.DrawLine({x, y - kArm}, {x, y + kArm}, theme_.accent_text,
                        1.75f);
    }
  }

  void PaintControl(const DRAWITEMSTRUCT& item) {
    std::wstring text(::GetWindowTextLengthW(item.hwndItem), L'\0');
    ::GetWindowTextW(item.hwndItem, text.data(),
                     static_cast<int>(text.size() + 1));
    const float scale = static_cast<float>(USER_DEFAULT_SCREEN_DPI) / GetDpi();
    const D2D1_RECT_F box = {0, 0, item.rcItem.right * scale,
                             item.rcItem.bottom * scale};
    painter_.Paint(item.hDC, item.rcItem, GetDpi(), theme_.background, [&] {
      if (item.CtlType == ODT_BUTTON) {
        DrawButton(item, text, box);
      } else {
        DrawLabel(item.CtlID, text, box);
      }
    });
  }

  void DrawLabel(UINT id, const std::wstring& text, const D2D1_RECT_F& box) {
    switch (id) {
      case kTitleId:
        painter_.DrawString(
            text,
            program_.empty()
                ? TextStyle{.size = 16}
                : TextStyle{.size = 20, .weight = DWRITE_FONT_WEIGHT_SEMI_BOLD},
            box, theme_.text);
        break;
      case kFolderId:
        painter_.DrawString(text, {.size = 12, .is_path = true}, box,
                            theme_.secondary_text);
        break;
      case kMessageId:
        painter_.DrawString(
            text, {.size = 12, .wraps = true}, box,
            message_.is_error ? theme_.error_text : theme_.secondary_text);
        break;
    }
  }

  void DrawButton(const DRAWITEMSTRUCT& item,
                  const std::wstring& text,
                  D2D1_RECT_F box) {
    const bool is_accented =
        item.hwndItem == action_ ? !is_added_ : program_.empty();
    const bool is_pressed = item.itemState & ODS_SELECTED;
    const bool is_hot = item.hwndItem == hot_button_;
    D2D1_COLOR_F fill = is_accented ? theme_.accent : theme_.button;
    if (is_accented) {
      fill.a = is_pressed ? .8f : is_hot ? .9f : 1;
    } else if (is_pressed) {
      fill.a *= .5f;
    } else if (is_hot) {
      fill.a *= theme_.is_dark ? 1.5f : .67f;
    }
    painter_.FillBox(box, kButtonRadius, fill);
    if ((item.itemState & (ODS_FOCUS | ODS_NOFOCUSRECT)) == ODS_FOCUS) {
      painter_.OutlineBox(box, kButtonRadius, theme_.text, 2);
    } else if (!is_accented) {
      painter_.OutlineBox(box, kButtonRadius, theme_.button_border);
    }
    if (item.hwndItem == action_ && needs_administrator_) {
      DrawShield(box);
      box.left += kShieldSize + 8;
    }
    painter_.DrawString(text, {}, box,
                        is_accented ? theme_.accent_text : theme_.text);
  }

  void DrawShield(const D2D1_RECT_F& button) {
    if (const HICON shield = LoadShield(ToPixels(kShieldSize))) {
      const float left = (button.left + button.right) / 2 - 64;
      const float top = (button.top + button.bottom - kShieldSize) / 2;
      painter_.DrawIcon(shield,
                        {left, top, left + kShieldSize, top + kShieldSize});
      ::DestroyIcon(shield);
    }
  }

  Painter painter_;
  Theme theme_ = {};
  HWND window_ = nullptr;
  HWND title_ = nullptr;
  HWND folder_ = nullptr;
  HWND message_text_ = nullptr;
  HWND browse_ = nullptr;
  HWND action_ = nullptr;
  HWND hot_button_ = nullptr;
  HICON icon_ = nullptr;

  // Empty until the user opens one.
  std::filesystem::path program_;
  Message message_;
  bool is_added_ = false;
  bool can_act_ = false;
  bool needs_administrator_ = false;
};

}  // namespace

void RunWindow(HINSTANCE instance,
               const std::filesystem::path& program,
               int show) {
  ::RoInitialize(RO_INIT_SINGLETHREADED);
  Window(instance).Run(program, show);
}
