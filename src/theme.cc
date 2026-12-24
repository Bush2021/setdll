#include "theme.h"

#include <windows.h>

#include <d2d1.h>
#include <d2d1helper.h>
#include <roapi.h>
#include <windows.ui.viewmanagement.h>
#include <wrl/client.h>
#include <wrl/wrappers/corewrappers.h>

namespace {

using ABI::Windows::UI::Color;
using ABI::Windows::UI::ViewManagement::IUISettings3;
using ABI::Windows::UI::ViewManagement::UIColorType;
using ABI::Windows::UI::ViewManagement::UIColorType_AccentDark1;
using ABI::Windows::UI::ViewManagement::UIColorType_AccentLight2;
using ABI::Windows::UI::ViewManagement::UIColorType_Background;
using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Wrappers::HStringReference;

bool IsHighContrast() {
  HIGHCONTRASTW high_contrast = {.cbSize = sizeof(high_contrast)};
  return ::SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(high_contrast),
                                 &high_contrast, 0) &&
         (high_contrast.dwFlags & HCF_HIGHCONTRASTON);
}

D2D1_COLOR_F SystemColor(int index) {
  const COLORREF color = ::GetSysColor(index);
  return D2D1::ColorF(GetRValue(color) / 255.f, GetGValue(color) / 255.f,
                      GetBValue(color) / 255.f);
}

Theme HighContrastTheme() {
  const D2D1_COLOR_F background = SystemColor(COLOR_WINDOW);
  const D2D1_COLOR_F text = SystemColor(COLOR_WINDOWTEXT);
  return {.is_dark = background.r + background.g + background.b < 1.5f,
          .background = background,
          .text = text,
          .secondary_text = text,
          .error_text = text,
          .accent = SystemColor(COLOR_HIGHLIGHT),
          .accent_text = SystemColor(COLOR_HIGHLIGHTTEXT),
          .button = background,
          .button_border = text,
          .drop_zone_border = text};
}

D2D1_COLOR_F Black(float alpha) {
  return D2D1::ColorF(D2D1::ColorF::Black, alpha);
}

D2D1_COLOR_F White(float alpha) {
  return D2D1::ColorF(D2D1::ColorF::White, alpha);
}

ComPtr<IUISettings3> CreateSettings() {
  ComPtr<IInspectable> object;
  ComPtr<IUISettings3> settings;
  if (SUCCEEDED(::RoActivateInstance(
          HStringReference(RuntimeClass_Windows_UI_ViewManagement_UISettings)
              .Get(),
          &object))) {
    object.As(&settings);
  }
  return settings;
}

D2D1_COLOR_F ReadColor(IUISettings3* settings,
                       UIColorType type,
                       const D2D1_COLOR_F& fallback) {
  Color color;
  if (!settings || FAILED(settings->GetColorValue(type, &color))) {
    return fallback;
  }
  return D2D1::ColorF(color.R / 255.f, color.G / 255.f, color.B / 255.f);
}

}  // namespace

// The values are WinUI's.
Theme ReadTheme() {
  if (IsHighContrast()) {
    return HighContrastTheme();
  }
  const ComPtr<IUISettings3> settings = CreateSettings();
  if (ReadColor(settings.Get(), UIColorType_Background, White(1)).r < .5f) {
    return {.is_dark = true,
            .background = D2D1::ColorF(0x202020),
            .text = White(1),
            .secondary_text = White(.6f),
            .error_text = D2D1::ColorF(0xFF99A4),
            .accent = ReadColor(settings.Get(), UIColorType_AccentLight2,
                                D2D1::ColorF(0x4CC2FF)),
            .accent_text = Black(1),
            .button = White(.06f),
            .button_border = White(.09f),
            .drop_zone_border = White(.28f)};
  }
  return {.is_dark = false,
          .background = D2D1::ColorF(0xF3F3F3),
          .text = Black(.9f),
          .secondary_text = Black(.6f),
          .error_text = D2D1::ColorF(0xC42B1C),
          .accent = ReadColor(settings.Get(), UIColorType_AccentDark1,
                              D2D1::ColorF(0x005FB8)),
          .accent_text = White(1),
          .button = White(.75f),
          .button_border = Black(.1f),
          .drop_zone_border = Black(.28f)};
}
