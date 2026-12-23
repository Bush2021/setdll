#ifndef SETDLL_SRC_CONSOLE_H_
#define SETDLL_SRC_CONSOLE_H_

#include <string>

// Writes a line to the console setdll was started from. Windows doesn't give a
// program with windows one.
void PrintLine(std::wstring line);

#endif  // SETDLL_SRC_CONSOLE_H_
