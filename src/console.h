#ifndef SETDLL_SRC_CONSOLE_H_
#define SETDLL_SRC_CONSOLE_H_

#include <string>

// Writes a line to standard output, or to the console setdll was started from:
// Windows gives a program with windows neither.
void PrintLine(std::wstring line);

#endif  // SETDLL_SRC_CONSOLE_H_
