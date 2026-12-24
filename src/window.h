#ifndef SETDLL_SRC_WINDOW_H_
#define SETDLL_SRC_WINDOW_H_

#include <windows.h>

#include <filesystem>

inline constexpr wchar_t kWindowClass[] = L"setdll";
// The controls that tests use.
inline constexpr int kMessageId = 102;
inline constexpr int kActionId = 104;

// Shows the window as `show` says, with `program` opened unless it is empty,
// until the user closes it.
void RunWindow(HINSTANCE instance,
               const std::filesystem::path& program,
               int show);

#endif  // SETDLL_SRC_WINDOW_H_
