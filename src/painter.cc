#include "painter.h"

#include <windows.h>

#include <d2d1.h>
#include <d2d1helper.h>
#include <dwrite.h>
#include <uxtheme.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <functional>
#include <string>

namespace {

using Microsoft::WRL::ComPtr;

constexpr wchar_t kFont[] = L"Segoe UI Variable Text";
constexpr wchar_t kLargeFont[] = L"Segoe UI Variable Display";
constexpr wchar_t kWindows10Font[] = L"Segoe UI";

bool HasFont(IDWriteFactory* factory, const wchar_t* font) {
  ComPtr<IDWriteFontCollection> fonts;
  UINT32 index = 0;
  BOOL exists = FALSE;
  return SUCCEEDED(factory->GetSystemFontCollection(&fonts)) &&
         SUCCEEDED(fonts->FindFamilyName(font, &index, &exists)) && exists;
}

}  // namespace

Painter::Painter(const wchar_t* locale) : locale_(locale) {
  ::D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,
                      d2d_factory_.GetAddressOf());
  const D2D1_RENDER_TARGET_PROPERTIES properties = D2D1::RenderTargetProperties(
      D2D1_RENDER_TARGET_TYPE_DEFAULT,
      D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,
                        D2D1_ALPHA_MODE_PREMULTIPLIED));
  d2d_factory_->CreateDCRenderTarget(&properties, &target_);
  constexpr float kDashes[] = {4, 4};
  d2d_factory_->CreateStrokeStyle(
      D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND,
                                  D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND,
                                  10, D2D1_DASH_STYLE_CUSTOM),
      kDashes, ARRAYSIZE(kDashes), &dashes_);
  ::DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                        &text_factory_);
  has_variable_font_ = HasFont(text_factory_.Get(), kFont);
  ::CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                     IID_PPV_ARGS(&image_factory_));
  ::BufferedPaintInit();
}

void Painter::Paint(HDC dc,
                    const RECT& bounds,
                    UINT dpi,
                    const D2D1_COLOR_F& background,
                    const std::function<void()>& draw) {
  HDC buffer_dc = nullptr;
  const HPAINTBUFFER buffer =
      ::BeginBufferedPaint(dc, &bounds, BPBF_TOPDOWNDIB, nullptr, &buffer_dc);
  if (!buffer) {
    return;
  }
  target_->BindDC(buffer_dc, &bounds);
  target_->SetDpi(static_cast<float>(dpi), static_cast<float>(dpi));
  target_->BeginDraw();
  target_->Clear(background);
  draw();
  target_->EndDraw();
  ::EndBufferedPaint(buffer, TRUE);
}

void Painter::DrawString(const std::wstring& text,
                         const TextStyle& style,
                         const D2D1_RECT_F& box,
                         const D2D1_COLOR_F& color) {
  const wchar_t* font = !has_variable_font_ ? kWindows10Font
                        : style.size >= 20  ? kLargeFont
                                            : kFont;
  ComPtr<IDWriteTextFormat> format;
  text_factory_->CreateTextFormat(
      font, nullptr, style.weight, DWRITE_FONT_STYLE_NORMAL,
      DWRITE_FONT_STRETCH_NORMAL, style.size, locale_, &format);
  format->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
  format->SetParagraphAlignment(style.wraps
                                    ? DWRITE_PARAGRAPH_ALIGNMENT_NEAR
                                    : DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
  format->SetWordWrapping(style.wraps ? DWRITE_WORD_WRAPPING_WRAP
                                      : DWRITE_WORD_WRAPPING_NO_WRAP);
  ComPtr<IDWriteInlineObject> ellipsis;
  text_factory_->CreateEllipsisTrimmingSign(format.Get(), &ellipsis);
  const DWRITE_TRIMMING trimming = {
      .granularity = DWRITE_TRIMMING_GRANULARITY_CHARACTER,
      .delimiter = style.is_path ? L'\\' : 0u,
      .delimiterCount = style.is_path ? 2u : 0u};
  format->SetTrimming(&trimming, ellipsis.Get());
  target_->DrawText(text.c_str(), static_cast<UINT32>(text.size()),
                    format.Get(), box, CreateBrush(color).Get(),
                    D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

void Painter::DrawIcon(HICON icon, const D2D1_RECT_F& box) {
  ComPtr<IWICBitmap> source;
  ComPtr<IWICFormatConverter> converted;
  ComPtr<ID2D1Bitmap> bitmap;
  if (SUCCEEDED(image_factory_->CreateBitmapFromHICON(icon, &source)) &&
      SUCCEEDED(image_factory_->CreateFormatConverter(&converted)) &&
      SUCCEEDED(converted->Initialize(
          source.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone,
          nullptr, 0, WICBitmapPaletteTypeCustom)) &&
      SUCCEEDED(target_->CreateBitmapFromWicBitmap(converted.Get(), &bitmap))) {
    target_->DrawBitmap(bitmap.Get(), box);
  }
}

void Painter::DrawLine(D2D1_POINT_2F from,
                       D2D1_POINT_2F to,
                       const D2D1_COLOR_F& color,
                       float width) {
  target_->DrawLine(from, to, CreateBrush(color).Get(), width);
}

void Painter::FillBox(const D2D1_RECT_F& box,
                      float radius,
                      const D2D1_COLOR_F& color) {
  target_->FillRoundedRectangle(D2D1::RoundedRect(box, radius, radius),
                                CreateBrush(color).Get());
}

void Painter::OutlineBox(const D2D1_RECT_F& box,
                         float radius,
                         const D2D1_COLOR_F& color,
                         float width,
                         bool is_dashed) {
  const float inset = width / 2;
  target_->DrawRoundedRectangle(
      D2D1::RoundedRect(D2D1::RectF(box.left + inset, box.top + inset,
                                    box.right - inset, box.bottom - inset),
                        radius, radius),
      CreateBrush(color).Get(), width, is_dashed ? dashes_.Get() : nullptr);
}

ComPtr<ID2D1SolidColorBrush> Painter::CreateBrush(const D2D1_COLOR_F& color) {
  ComPtr<ID2D1SolidColorBrush> brush;
  target_->CreateSolidColorBrush(color, &brush);
  return brush;
}
