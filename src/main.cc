#include <windows.h>

#include <shellapi.h>

#include <algorithm>
#include <filesystem>
#include <span>
#include <system_error>

#include "command_line.h"
#include "inject.h"
#include "window.h"

namespace {

// Users put setdll beside Edge, the browser it is for.
std::filesystem::path FindEdge() {
  std::filesystem::path edge = GetSetdllDir() / L"msedge.exe";
  std::error_code error;
  return std::filesystem::exists(edge, error) ? edge : std::filesystem::path();
}

}  // namespace

int APIENTRY wWinMain(HINSTANCE instance, HINSTANCE, LPWSTR, int show) {
  int count = 0;
  wchar_t** arguments = ::CommandLineToArgvW(::GetCommandLineW(), &count);
  if (!arguments) {
    return 1;
  }
  const std::span<const wchar_t* const> args(arguments + 1, count - 1);
  if (std::ranges::any_of(args, IsOption)) {
    return RunCommandLine(args);
  }
  RunWindow(instance, args.empty() ? FindEdge() : args.front(), show);
  return 0;
}
