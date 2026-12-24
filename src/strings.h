#ifndef SETDLL_SRC_STRINGS_H_
#define SETDLL_SRC_STRINGS_H_

#include <windows.h>

#include <string>

// What the window says, in the language of Windows.
struct Strings {
  const wchar_t* locale;
  const wchar_t* drop;
  const wchar_t* choose;
  const wchar_t* change;
  const wchar_t* add;
  const wchar_t* remove;
  const wchar_t* not_a_program;
  const wchar_t* cannot_change;
  const wchar_t* missing_files;
  const wchar_t* in_use;
  const wchar_t* restart;
};

const Strings& GetStrings();

// Returns Windows' own message for `error`.
std::wstring DescribeError(DWORD error);

#endif  // SETDLL_SRC_STRINGS_H_
