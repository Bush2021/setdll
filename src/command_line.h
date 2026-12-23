#ifndef SETDLL_SRC_COMMAND_LINE_H_
#define SETDLL_SRC_COMMAND_LINE_H_

#include <span>

// Whether `arg` is an option and not a file.
bool IsOption(const wchar_t* arg);

// Does what `args`, the arguments after setdll.exe, ask for and returns the
// exit code.
int RunCommandLine(std::span<const wchar_t* const> args);

#endif  // SETDLL_SRC_COMMAND_LINE_H_
