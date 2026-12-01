// First person's settings menu and messages as a bitmap on top of the frame
// (the present overlay achievement_overlay.mm installs): the game's own
// text commands draw nothing when called from the main loop.
#import <CoreGraphics/CoreGraphics.h>
#import <CoreText/CoreText.h>

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

#include "first_person_overlay.h"
#include "runtime/achievements.h"

namespace {

using recomp::gen::FirstPersonOverlay;

CTFontRef Font(bool bold, CGFloat size) {
  return CTFontCreateUIFontForLanguage(bold ? kCTFontUIFontEmphasizedSystem : kCTFontUIFontSystem, size, nullptr);
}

// Text with its baseline at y (the context's own coordinates, y up).
void Text(CGContextRef ctx, const std::string& s, bool bold, CGFloat size, CGFloat x, CGFloat y, const CGFloat rgba[4],
          bool right = false) {
  if (s.empty()) return;
  CTFontRef font = Font(bold, size);
  CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
  CGColorRef color = CGColorCreate(space, rgba);
  CFStringRef text = CFStringCreateWithBytes(kCFAllocatorDefault, reinterpret_cast<const UInt8*>(s.data()), CFIndex(s.size()),
                                             kCFStringEncodingUTF8, false);
  const void* keys[] = {kCTFontAttributeName, kCTForegroundColorAttributeName};
  const void* vals[] = {font, color};
  CFDictionaryRef attrs = CFDictionaryCreate(kCFAllocatorDefault, keys, vals, 2, &kCFTypeDictionaryKeyCallBacks,
                                             &kCFTypeDictionaryValueCallBacks);
  if (text && attrs) {
    CFAttributedStringRef str = CFAttributedStringCreate(kCFAllocatorDefault, text, attrs);
    CTLineRef line = CTLineCreateWithAttributedString(str);
    const CGFloat w = right ? CGFloat(CTLineGetTypographicBounds(line, nullptr, nullptr, nullptr)) : 0;
    CGContextSetTextPosition(ctx, x - w, y);
    CTLineDraw(line, ctx);
    CFRelease(line);
    CFRelease(str);
  }
  if (attrs) CFRelease(attrs);
  if (text) CFRelease(text);
  CGColorRelease(color);
  CGColorSpaceRelease(space);
  if (font) CFRelease(font);
}

void Fill(CGContextRef ctx, CGRect r, CGFloat radius, const CGFloat rgba[4]) {
  CGContextSetRGBFillColor(ctx, rgba[0], rgba[1], rgba[2], rgba[3]);
  CGPathRef path = CGPathCreateWithRoundedRect(r, radius, radius, nullptr);
  CGContextAddPath(ctx, path);
  CGContextFillPath(ctx);
  CGPathRelease(path);
}

std::string KeyOf(const FirstPersonOverlay& o, int w, int h) {
  std::string k = std::to_string(w) + "x" + std::to_string(h) + "|" + std::to_string(o.menu) + "|" + std::to_string(o.selected) +
                  "|" + o.title + "|" + o.message;
  for (const auto& [a, b] : o.rows) k += "|" + a + "=" + b;
  for (const auto& f : o.footer) k += "|" + f;
  return k;
}

struct Cache {
  std::vector<uint8_t> pixels;
  int w = 0, h = 0, x = 0, y = 0;
  uint64_t serial = 1;
  std::string key;
};

// Premultiplied RGBA, top row first (a bitmap context's memory is top-down
// while its drawing coordinates go up from the bottom).
std::vector<uint8_t> Raster(int w, int h, void (*draw)(CGContextRef, const FirstPersonOverlay&, int, int, CGFloat),
                            const FirstPersonOverlay& o, CGFloat s) {
  std::vector<uint8_t> px(size_t(w) * size_t(h) * 4, 0);
  CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
  CGContextRef ctx = CGBitmapContextCreate(px.data(), size_t(w), size_t(h), 8, size_t(w) * 4, space,
                                           kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
  CGColorSpaceRelease(space);
  if (!ctx) return {};
  draw(ctx, o, w, h, s);
  CGContextRelease(ctx);
  return px;
}

constexpr CGFloat kPanelW = 620, kRow = 34, kPad = 18;

void DrawMenu(CGContextRef ctx, const FirstPersonOverlay& o, int w, int h, CGFloat s) {
  const CGFloat bg[4] = {0.03f, 0.04f, 0.055f, 0.82f}, gold[4] = {1, 0.77f, 0.25f, 1}, sel_bg[4] = {1, 0.77f, 0.25f, 0.22f};
  const CGFloat white[4] = {0.92f, 0.92f, 0.92f, 1}, pale[4] = {1, 0.93f, 0.68f, 1}, grey[4] = {0.62f, 0.62f, 0.62f, 1};
  Fill(ctx, CGRectMake(0, 0, w, h), 14 * s, bg);
  CGFloat y = h - kPad * s - 24 * s;
  Text(ctx, o.title, true, 22 * s, kPad * s, y, gold);
  y -= 16 * s;
  for (size_t i = 0; i < o.rows.size(); i++) {
    y -= kRow * s;
    const bool on = int(i) == o.selected;
    if (on) Fill(ctx, CGRectMake(8 * s, y - 10 * s, w - 16 * s, kRow * s), 8 * s, sel_bg);
    Text(ctx, o.rows[i].first, on, 17 * s, kPad * s, y, on ? pale : white);
    const std::string v = on && !o.rows[i].second.empty() ? "‹  " + o.rows[i].second + "  ›" : o.rows[i].second;
    Text(ctx, v, on, 17 * s, w - kPad * s, y, on ? pale : white, true);
  }
  y -= 14 * s;
  for (const auto& f : o.footer) y -= 22 * s, Text(ctx, f, false, 13.5f * s, kPad * s, y, grey);
}

void DrawMessage(CGContextRef ctx, const FirstPersonOverlay& o, int w, int h, CGFloat s) {
  const CGFloat bg[4] = {0.03f, 0.04f, 0.055f, 0.80f}, white[4] = {0.95f, 0.95f, 0.95f, 1};
  Fill(ctx, CGRectMake(0, 0, w, h), h / 2.0f, bg);
  Text(ctx, o.message, false, 17 * s, 22 * s, h / 2.0f - 6 * s, white);
}

CGFloat MessageWidth(const std::string& s, CGFloat size) {
  CTFontRef font = Font(false, size);
  CFStringRef text = CFStringCreateWithBytes(kCFAllocatorDefault, reinterpret_cast<const UInt8*>(s.data()), CFIndex(s.size()),
                                             kCFStringEncodingUTF8, false);
  const void* keys[] = {kCTFontAttributeName};
  const void* vals[] = {font};
  CFDictionaryRef attrs = CFDictionaryCreate(kCFAllocatorDefault, keys, vals, 1, &kCFTypeDictionaryKeyCallBacks,
                                             &kCFTypeDictionaryValueCallBacks);
  CGFloat w = 0;
  if (text && attrs) {
    CFAttributedStringRef str = CFAttributedStringCreate(kCFAllocatorDefault, text, attrs);
    CTLineRef line = CTLineCreateWithAttributedString(str);
    w = CGFloat(CTLineGetTypographicBounds(line, nullptr, nullptr, nullptr));
    CFRelease(line);
    CFRelease(str);
  }
  if (attrs) CFRelease(attrs);
  if (text) CFRelease(text);
  if (font) CFRelease(font);
  return w;
}

}  // namespace

// The menu (left, a third of the way down) or the message (bottom middle),
// sized for the view (a 1080-row view at 1).
bool GtaivFirstPersonPresent(int view_w, int view_h, recomp::PresentOverlayBitmap* out) {
  recomp::gen::FirstPersonOverlay o;
  if (!out || view_w < 64 || view_h < 64 || !recomp::gen::GtaivFirstPersonOverlay(&o)) return false;
  static Cache cache;
  const CGFloat s = std::max(0.5, view_h / 1080.0);
  int w, h, x, y;
  if (o.menu) {
    w = int(kPanelW * s);
    h = int((kPad * 2 + 40 + 16 + kRow * o.rows.size() + 14 + 22 * o.footer.size() + 8) * s);
    x = int(view_w * 0.05f), y = std::max(0, int(view_h * 0.14f));
  } else {
    w = int(MessageWidth(o.message, 17 * s) + 44 * s), h = int(44 * s);
    x = (view_w - w) / 2, y = int(view_h * 0.80f);
  }
  w = std::min(w, view_w), h = std::min(h, view_h);
  const std::string key = KeyOf(o, w, h);
  if (key != cache.key) {
    cache.pixels = Raster(w, h, o.menu ? DrawMenu : DrawMessage, o, s);
    cache.w = w, cache.h = h, cache.key = key, cache.serial++;
  }
  if (cache.pixels.empty()) return false;
  out->rgba = cache.pixels.data(), out->width = cache.w, out->height = cache.h;
  out->x = x, out->y = y, out->serial = cache.serial;
  return true;
}
