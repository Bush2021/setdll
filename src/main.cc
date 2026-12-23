#include <windows.h>

#include <shellapi.h>

#include <algorithm>
#include <span>

#include "command_line.h"
#include "dialog.h"

int APIENTRY wWinMain(HINSTANCE instance, HINSTANCE, LPWSTR, int) {
  int count = 0;
  wchar_t** arguments = ::CommandLineToArgvW(::GetCommandLineW(), &count);
  if (!arguments) {
    return 1;
  }
  const std::span<const wchar_t* const> args(arguments + 1, count - 1);
  if (std::ranges::any_of(args, IsOption)) {
    return RunCommandLine(args);
  }
  return ShowInjectDialog(instance, args.empty() ? nullptr : args.front());
}
