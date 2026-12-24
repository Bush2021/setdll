#ifndef SETDLL_SRC_PAINTER_H_
#define SETDLL_SRC_PAINTER_H_

#include <windows.h>

#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <functional>
#include <string>

struct TextStyle {
  float size = 14;
  DWRITE_FONT_WEIGHT weight = DWRITE_FONT_WEIGHT_NORMAL;
  bool wraps = false;
  // A path loses folders in the middle when it is too long, not its end.
  bool is_path = false;
};

// Draws with Direct2D in units of 1/96 inch.
class Painter {
 public:
  // Text is laid out for `locale`.
  explicit Painter(const wchar_t* locale);

  // Fills `bounds` with `background` and calls `draw`, which uses the functions
  // below.
  void Paint(HDC dc,
             const RECT& bounds,
             UINT dpi,
             const D2D1_COLOR_F& background,
             const std::function<void()>& draw);

  // Draws centered text.
  void DrawString(const std::wstring& text,
                  const TextStyle& style,
                  const D2D1_RECT_F& box,
                  const D2D1_COLOR_F& color);
  void DrawIcon(HICON icon, const D2D1_RECT_F& box);
  void DrawLine(D2D1_POINT_2F from,
                D2D1_POINT_2F to,
                const D2D1_COLOR_F& color,
                float width);
  void FillBox(const D2D1_RECT_F& box, float radius, const D2D1_COLOR_F& color);
  // Draws inside the edges of `box`.
  void OutlineBox(const D2D1_RECT_F& box,
                  float radius,
                  const D2D1_COLOR_F& color,
                  float width = 1,
                  bool is_dashed = false);

 private:
  template <typename T>
  using ComPtr = Microsoft::WRL::ComPtr<T>;

  ComPtr<ID2D1SolidColorBrush> CreateBrush(const D2D1_COLOR_F& color);

  const wchar_t* locale_;
  bool has_variable_font_;
  ComPtr<ID2D1Factory> d2d_factory_;
  ComPtr<ID2D1DCRenderTarget> target_;
  ComPtr<ID2D1StrokeStyle> dashes_;
  ComPtr<IDWriteFactory> text_factory_;
  ComPtr<IWICImagingFactory> image_factory_;
};

#endif  // SETDLL_SRC_PAINTER_H_
