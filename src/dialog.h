#ifndef SETDLL_SRC_DIALOG_H_
#define SETDLL_SRC_DIALOG_H_

#include <windows.h>

// Shows the window, with `program` opened unless it is null. Returns the exit
// code.
int ShowInjectDialog(HINSTANCE instance, const wchar_t* program);

#endif  // SETDLL_SRC_DIALOG_H_
