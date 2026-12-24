#ifndef SETDLL_SRC_THEME_H_
#define SETDLL_SRC_THEME_H_

#include <d2d1.h>

// The colors of the window, from the ones the user chose in Windows.
struct Theme {
  bool is_dark;
  D2D1_COLOR_F background;
  D2D1_COLOR_F text;
  D2D1_COLOR_F secondary_text;
  D2D1_COLOR_F error_text;
  D2D1_COLOR_F accent;
  D2D1_COLOR_F accent_text;
  D2D1_COLOR_F button;
  D2D1_COLOR_F button_border;
  D2D1_COLOR_F drop_zone_border;
};

Theme ReadTheme();

#endif  // SETDLL_SRC_THEME_H_
