// Custom-drawn dark UI for the OldFeel client (style A: modern dark, emerald accent).
// Everything is laid out in DIPs and drawn with Direct2D at the window's DPI.
#include "ui.h"
#include <d2d1.h>
#include <dwrite.h>
#include <dwmapi.h>
#include <algorithm>
#include <cmath>
#include <wincodec.h>

#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "dwmapi.lib")

namespace ui {
namespace {

// ---------------- palette (DIPs, colours) ----------------
D2D1_COLOR_F rgb(unsigned c, float a = 1) { return D2D1::ColorF(c, a); }
unsigned BG, CARD, ROW_HOVER, LINE, FIELD, FIELD_LINE, TEXT, TEXT2, TEXT3, ACCENT, ACCENT_HOVER, ON_ACCENT, TRACK, BTN,
         BTN_HOVER, POPUP, AMBER, TAB_SEL, TAB_HOVER, SEG_SEL, SEG_HOVER, FIELD_LINE_HOT, POPUP_LINE, POPUP_HOT,
         KNOB_ON, KNOB_OFF, GRAD_A, GRAD_B, FRAME, OUTLINE, GLOW, TAB_SEL_TEXT, FRAME_LINE;
float R_CARD, R_BTN, R_TAB, R_SEG;
bool lightTheme, knobRing;

// ---------------- themes ----------------
enum Logo { LOGO_GRASS, LOGO_BUNNY, LOGO_APPLE, LOGO_MASK };
struct Theme {
    const wchar_t* id; const wchar_t* name; const wchar_t* subtitle;
    unsigned bg, card, rowHover, line, field, fieldLine, fieldLineHot, text, text2, text3, accent, accentHover, onAccent,
             track, btn, btnHover, popup, popupLine, popupHot, amber, tabSel, tabHover, segSel, segHover, knobOn, knobOff,
             gradA, gradB,   // primary button gradient (both 0 = plain accent)
             frame,          // window border, like a manga page margin (0 = none)
             outline,        // card outline, like panel lines (0 = none)
             glow,           // soft light behind the header (0 = none)
             tabSelText,     // text on the selected tab (0 = the normal text colour)
             frameLine;      // thin trim line inside the window border (0 = none)
    float rCard, rBtn, rTab, rSeg;
    bool light, knobRing;
    Logo logo;
};
const Theme THEMES[] = {
    { L"dark", L"Dark", L"1.16 / 1.18 feel for Bedrock",
      0x16181d, 0x1e2128, 0x252932, 0x2a2e37, 0x15171c, 0x343a45, 0x4a5160, 0xe8eaed, 0x8b929b, 0x5f6670, 0x3fbf6f, 0x52cc80, 0x0d2a17,
      0x3a3f49, 0x2a2f38, 0x343a45, 0x232731, 0x3a3f49, 0x2c313b, 0xe0a63a, 0x252932, 0x1e2128, 0x2c313b, 0x1f232b, 0xffffff, 0xdfe2e6,
      0, 0, 0, 0, 0, 0, 0, 12, 8, 8, 6, false, false, LOGO_GRASS },
    { L"bunny", L"Bunny", L"bunny edition",
      0xffe6f0, 0xfff6fa, 0xffe9f2, 0xf7d5e4, 0xffeff6, 0xf2bcd4, 0xea9dc0, 0x5b2a4c, 0xa0688c, 0xc796b3, 0xff6fa8, 0xff86b8, 0xffffff,
      0xf3c6da, 0xffd3e5, 0xffc2db, 0xfff6fa, 0xf2bcd4, 0xffe3ef, 0xf0a04b, 0xfff6fa, 0xffeff6, 0xffffff, 0xfff2f8, 0xffffff, 0xffffff,
      0, 0, 0, 0, 0, 0, 0, 18, 22, 15, 12, true, true, LOGO_BUNNY },
    // Fyodor (Bungo Stray Dogs): frozen Russian winter and blood red. Deep navy, frost white, icy steel,
    // blood-red apple and crystals, dim gold trim like his coat's emblem, a white fur rim. Motifs only.
    { L"fyodor", L"Fyodor", L"\u041f\u0440\u0435\u0441\u0442\u0443\u043f\u043b\u0435\u043d\u0438\u0435 \u0438 \u043d\u0430\u043a\u0430\u0437\u0430\u043d\u0438\u0435",
      0x0a0f17, 0x121a26, 0x1a2433, 0x223047, 0x0c121b, 0x2c3e58, 0x4a6488, 0xe9eff7, 0x93a6bf, 0x5d6f88, 0xc8102e, 0xe0213f, 0xfff5f6,
      0x2a3a52, 0x1c2738, 0x26344a, 0x121a26, 0x2c3e58, 0x1e2a3c, 0xc9a45c, 0xf2f5fa, 0x121a26, 0x24324a, 0x182231, 0xffffff, 0xc9d4e2,
      0x7a0818, 0xe0213f, 0x1b2a40, 0x8c7040, 0, 0x0a0f17, 0xc9a45c, 4, 4, 4, 3, false, false, LOGO_APPLE },
    // Ulquiorra Cifer (Bleach): black, bone white and his green (tear marks, Lanza del Relampago);
    // Hueco Mundo night with a white moon, white sand and bats for Murcielago. Motifs only.
    { L"ulquiorra", L"Ulquiorra", L"Murci\u00e9lago",
      0x070a08, 0x101511, 0x18201a, 0x1f2b23, 0x080b09, 0x2a3a2f, 0x3f5a48, 0xeef3ef, 0x8fa699, 0x56695d, 0x2fcf7f, 0x45e391, 0xf4fff8,
      0x26342b, 0x18211b, 0x223026, 0x101511, 0x2a3a2f, 0x1a241d, 0xc8d64a, 0xeef3ef, 0x101511, 0x1f2b23, 0x151c17, 0xffffff, 0xc9d4cc,
      0x0c4a2b, 0x2fe08a, 0x15201a, 0, 0, 0x070a08, 0xdfe8e2, 6, 6, 6, 4, false, false, LOGO_MASK },
};
constexpr int THEME_COUNT = (int)(sizeof(THEMES) / sizeof(THEMES[0]));
int curTheme = -1;

void applyTheme(int i) {
    const Theme& x = THEMES[i];
    curTheme = i;
    BG = x.bg; CARD = x.card; ROW_HOVER = x.rowHover; LINE = x.line; FIELD = x.field; FIELD_LINE = x.fieldLine;
    FIELD_LINE_HOT = x.fieldLineHot; TEXT = x.text; TEXT2 = x.text2; TEXT3 = x.text3; ACCENT = x.accent;
    ACCENT_HOVER = x.accentHover; ON_ACCENT = x.onAccent; TRACK = x.track; BTN = x.btn; BTN_HOVER = x.btnHover;
    POPUP = x.popup; POPUP_LINE = x.popupLine; POPUP_HOT = x.popupHot; AMBER = x.amber; TAB_SEL = x.tabSel;
    TAB_HOVER = x.tabHover; SEG_SEL = x.segSel; SEG_HOVER = x.segHover; KNOB_ON = x.knobOn; KNOB_OFF = x.knobOff;
    GRAD_A = x.gradA; GRAD_B = x.gradB; FRAME = x.frame; OUTLINE = x.outline; GLOW = x.glow; TAB_SEL_TEXT = x.tabSelText; FRAME_LINE = x.frameLine;
    R_CARD = x.rCard; R_BTN = x.rBtn; R_TAB = x.rTab; R_SEG = x.rSeg; lightTheme = x.light; knobRing = x.knobRing;
}

D2D1_COLOR_F mix(unsigned a, unsigned b, float t) {
    D2D1_COLOR_F x = rgb(a), y = rgb(b);
    return D2D1::ColorF(x.r + (y.r - x.r) * t, x.g + (y.g - x.g) * t, x.b + (y.b - x.b) * t, 1.0f);
}

enum class K { Toggle, Segment, Slider, Dropdown, Caption, Primary, Secondary, Themes, Buttons };

struct Wd {
    int id = 0;
    K kind = K::Toggle;
    unsigned mask = 0;
    bool indent = false;
    std::wstring label, sub, valueText;
    std::vector<std::wstring> items;
    int lo = 0, hi = 0, val = 0, sel = 0;
    bool on = false, enabled = true;
    int btnId = 0, btn2Id = 0;
    std::wstring btnText, btn2Text;
    D2D1_RECT_F r{}, box{}, btn{}, btn2{};   // row, control (switch / track / field / segment), row buttons
    float t = 0, hover = 0, btnHover = 0, btn2Hover = 0;
};

std::vector<Wd> W;
std::vector<std::wstring> TABS;
std::vector<D2D1_RECT_F> tabRects;
std::vector<float> tabHover;
int curTab = 0;
std::wstring version;

HWND wnd = nullptr;
Handler handler = nullptr;
ID2D1Factory* fac = nullptr;
IDWriteFactory* dw = nullptr;
ID2D1HwndRenderTarget* rt = nullptr;
ID2D1SolidColorBrush* br = nullptr;
IDWriteTextFormat *fTitle = nullptr, *fBody = nullptr, *fSub = nullptr, *fSmall = nullptr, *fBtn = nullptr, *fTab = nullptr, *fStatus = nullptr,
                  *fSerifTitle = nullptr, *fSerifSub = nullptr, *fBubble = nullptr;
UINT dpi = 96;

constexpr float WIDTH = 480, PAD = 16, CARD_TOP = 108, FOOTER_H = 132;
float height = 640;

std::wstring statusText;
std::wstring reportTitle;                    // results panel over the card; any click or Esc closes it
std::vector<ReportLine> reportLines;
Dot statusDot = Dot::None;

// interaction
int hot = -1, hotPart = 0;     // widget under the mouse; part: 0 main, 1 row button, or segment index
int hotTab = -1;
int dragging = -1;             // slider being dragged
int pressed = -1, pressedPart = 0;
int open = -1;                 // dropdown with its list open
int popHot = -1;
D2D1_RECT_F pop{};
constexpr UINT_PTR ANIM_TIMER = 0x0F0F;
bool animating = false;
DWORD lastTick = 0;

bool visible(const Wd& w) { return w.kind == K::Primary || w.kind == K::Secondary || (w.mask & tab(curTab)); }

Wd* find(int id) {
    for (auto& w : W) if (w.id == id || (w.btnId && w.btnId == id) || (w.btn2Id && w.btn2Id == id)) return &w;
    return nullptr;
}

float rowHeight(const Wd& w) {
    switch (w.kind) {
    case K::Toggle: return w.sub.empty() ? 40.0f : 50.0f;
    case K::Segment: return 40;
    case K::Slider: return 42;
    case K::Dropdown: return 46;
    case K::Buttons: return 50;
    case K::Caption: return 30;
    case K::Themes: return 186;
    default: return 0;
    }
}

float cardHeight(int t) {
    float h = 8;
    for (const auto& w : W) if (w.kind != K::Primary && w.kind != K::Secondary && (w.mask & tab(t))) h += rowHeight(w);
    return h + 8;
}

// ---------------- text ----------------

IDWriteTextFormat* format(float size, DWRITE_FONT_WEIGHT weight, bool wrap = false, const wchar_t* family = L"Segoe UI",
                          DWRITE_FONT_STYLE style = DWRITE_FONT_STYLE_NORMAL) {
    IDWriteTextFormat* f = nullptr;
    dw->CreateTextFormat(family, nullptr, weight, style, DWRITE_FONT_STRETCH_NORMAL, size, L"en-us", &f);
    if (!f) return nullptr;
    f->SetParagraphAlignment(wrap ? DWRITE_PARAGRAPH_ALIGNMENT_NEAR : DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    f->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
    DWRITE_TRIMMING tr{ DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0 };
    IDWriteInlineObject* ell = nullptr;
    dw->CreateEllipsisTrimmingSign(f, &ell);
    f->SetTrimming(&tr, ell);
    if (ell) ell->Release();
    return f;
}

float textWidth(const std::wstring& s, IDWriteTextFormat* f) {
    IDWriteTextLayout* l = nullptr;
    if (FAILED(dw->CreateTextLayout(s.c_str(), (UINT32)s.size(), f, 1000, 100, &l))) return 0;
    DWRITE_TEXT_METRICS m{};
    l->GetMetrics(&m);
    l->Release();
    return m.widthIncludingTrailingWhitespace;
}

void text(const std::wstring& s, IDWriteTextFormat* f, D2D1_RECT_F r, D2D1_COLOR_F c,
          DWRITE_TEXT_ALIGNMENT a = DWRITE_TEXT_ALIGNMENT_LEADING) {
    f->SetTextAlignment(a);
    br->SetColor(c);
    rt->DrawText(s.c_str(), (UINT32)s.size(), f, r, br, D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

void fill(D2D1_RECT_F r, float rad, D2D1_COLOR_F c) {
    br->SetColor(c);
    rt->FillRoundedRectangle(D2D1::RoundedRect(r, rad, rad), br);
}

void stroke(D2D1_RECT_F r, float rad, D2D1_COLOR_F c, float w = 1) {
    br->SetColor(c);
    rt->DrawRoundedRectangle(D2D1::RoundedRect(r, rad, rad), br, w);
}

D2D1_COLOR_F faded(D2D1_COLOR_F c, bool enabled) { if (!enabled) c.a *= 0.38f; return c; }

// ---------------- layout ----------------

void layout() {
    // tabs: pills left to right
    tabRects.clear();
    float words = 0;                                  // tabs always end inside the card, whatever the theme's font
    for (const auto& t : TABS) words += textWidth(t, fTab);
    const float tabPad = std::clamp((WIDTH - 2 * PAD - words) / std::max<size_t>(1, TABS.size()) - 4, 6.0f, 26.0f);
    float x = PAD;
    for (const auto& t : TABS) {
        float w = textWidth(t, fTab) + tabPad;
        tabRects.push_back(D2D1::RectF(x, 66, x + w, 96));
        x += w + 4;
    }
    tabHover.resize(TABS.size(), 0);
    // rows of the current tab
    const float x0 = PAD, x1 = WIDTH - PAD;
    float y = CARD_TOP + 8;
    for (auto& w : W) {
        if (w.kind == K::Primary) { w.r = D2D1::RectF(x0, height - FOOTER_H + 16, x1 - 140, height - FOOTER_H + 62); w.box = w.r; continue; }
        if (w.kind == K::Secondary) { w.r = D2D1::RectF(x1 - 132, height - FOOTER_H + 16, x1, height - FOOTER_H + 62); w.box = w.r; continue; }
        if (!(w.mask & tab(curTab))) continue;
        float h = rowHeight(w);
        w.r = D2D1::RectF(x0, y, x1, y + h);
        float cy = y + h / 2, left = x0 + (w.indent ? 36.0f : 14.0f), right = x1 - 14;
        switch (w.kind) {
        case K::Toggle: w.box = D2D1::RectF(right - 38, cy - 11, right, cy + 11); break;
        case K::Segment: w.box = D2D1::RectF(left, cy - 15, right, cy + 15); break;
        case K::Slider: w.box = D2D1::RectF(left + 126, cy - 10, right - 80, cy + 10); break;
        case K::Dropdown: {
            float boxRight = w.btnId ? right - 128 : right;
            w.box = D2D1::RectF(left + 126, cy - 16, boxRight, cy + 16);
            if (w.btnId) w.btn = D2D1::RectF(right - 120, cy - 16, right, cy + 16);
            break;
        }
        case K::Buttons:
            w.btn2 = w.btn2Id ? D2D1::RectF(right - 84, cy - 15, right, cy + 15) : D2D1::RectF(0, 0, 0, 0);
            w.btn = w.btn2Id ? D2D1::RectF(right - 84 - 8 - 124, cy - 15, right - 84 - 8, cy + 15)
                             : D2D1::RectF(right - 108, cy - 15, right, cy + 15);
            w.box = w.r;
            break;
        default: w.box = w.r;
        }
        y += h;
    }
}

// ---------------- drawing ----------------

bool fyodorStyle();
bool ulquiorraStyle();
void drawMiniApple(float cx, float cy, float r, bool enabled) {    // red apple knob
    auto ell = [&](float x, float y, float rx, float ry, unsigned col, float a = 1) {
        D2D1_COLOR_F c = rgb(col, a); if (!enabled) c.a *= 0.38f;
        br->SetColor(c); rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(x, y), rx, ry), br);
    };
    ell(cx, cy + r * 0.08f, r, r * 0.92f, 0x7e0a16);
    ell(cx, cy + r * 0.08f, r * 0.86f, r * 0.8f, 0xc4142b);
    ell(cx + r * 0.3f, cy + r * 0.25f, r * 0.45f, r * 0.45f, 0x7a0a14, 0.5f);
    ell(cx - r * 0.35f, cy - r * 0.2f, r * 0.2f, r * 0.3f, 0xffffff, 0.85f);
    D2D1_COLOR_F s = rgb(0x4a2a1a); if (!enabled) s.a *= 0.38f;
    br->SetColor(s);
    rt->DrawLine(D2D1::Point2F(cx, cy - r * 0.7f), D2D1::Point2F(cx + r * 0.2f, cy - r * 1.25f), br, 1.4f);
}

void drawSwitch(const Wd& w) {
    D2D1_RECT_F b = w.box;
    fill(b, 11, faded(mix(TRACK, ACCENT, w.t), w.enabled));
    float r = 8, cx = b.left + 11 + (b.right - b.left - 22) * w.t, cy = (b.top + b.bottom) / 2;
    if (fyodorStyle() && w.t > 0.5f) { drawMiniApple(cx, cy, r, w.enabled); return; }
    br->SetColor(faded(rgb(w.t > 0.5f ? KNOB_ON : KNOB_OFF), w.enabled));
    rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), r, r), br);
    if (ulquiorraStyle() && w.t > 0.5f) {                               // a hollow's hole
        br->SetColor(faded(rgb(0x070a08), w.enabled));
        rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), r * 0.38f, r * 0.38f), br);
    }
    if (knobRing) { br->SetColor(faded(rgb(FIELD_LINE), w.enabled)); rt->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), r, r), br, 1); }
}

void drawChevron(float cx, float cy, D2D1_COLOR_F c, bool up) {
    br->SetColor(c);
    float d = up ? -1.0f : 1.0f;
    rt->DrawLine(D2D1::Point2F(cx - 4, cy - 2 * d), D2D1::Point2F(cx, cy + 2 * d), br, 1.6f);
    rt->DrawLine(D2D1::Point2F(cx, cy + 2 * d), D2D1::Point2F(cx + 4, cy - 2 * d), br, 1.6f);
}

void drawButton(const D2D1_RECT_F& r, const std::wstring& s, bool primary, float hov, bool enabled, IDWriteTextFormat* f) {
    D2D1_COLOR_F c = primary ? mix(ACCENT, ACCENT_HOVER, hov) : mix(BTN, BTN_HOVER, hov);
    float rad = std::min(R_BTN, (r.bottom - r.top) / 2);
    ID2D1LinearGradientBrush* grad = nullptr;
    if (primary && (GRAD_A || GRAD_B)) {                                // e.g. fire orange to crimson
        D2D1_GRADIENT_STOP st[2] = { { 0, rgb(GRAD_A) }, { 1, rgb(GRAD_B) } };
        if (hov > 0) { st[0].color = mix(GRAD_A, 0xffffff, hov * 0.15f); st[1].color = mix(GRAD_B, 0xffffff, hov * 0.15f); }
        ID2D1GradientStopCollection* col = nullptr;
        if (SUCCEEDED(rt->CreateGradientStopCollection(st, 2, &col))) {
            rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(r.left, r.top), D2D1::Point2F(r.right, r.bottom)),
                                          col, &grad);
            col->Release();
        }
    }
    if (grad) {
        if (!enabled) grad->SetOpacity(0.38f);
        rt->FillRoundedRectangle(D2D1::RoundedRect(r, rad, rad), grad);
        grad->Release();
        if (OUTLINE) stroke(r, rad, rgb(OUTLINE), 2);
    } else fill(r, rad, faded(c, enabled));
    text(s, f, r, faded(rgb(primary ? ON_ACCENT : TEXT), enabled), DWRITE_TEXT_ALIGNMENT_CENTER);
}

void drawLogoKind(Logo k, float x, float y);

D2D1_RECT_F themeCardRect(const Wd& w, int i) {
    float gap = 10, cw = (w.r.right - w.r.left - 28 - gap * (THEME_COUNT - 1)) / THEME_COUNT;
    float x = w.r.left + 14 + i * (cw + gap);
    return D2D1::RectF(x, w.r.top + 8, x + cw, w.r.bottom - 8);
}

// a small picture of the client in that theme: header, card with a toggle, Play button
void drawThemeCard(const Theme& th, D2D1_RECT_F r, bool selected, bool hovered) {
    D2D1_RECT_F pv = D2D1::RectF(r.left, r.top, r.right, r.bottom - 26);
    fill(pv, 10, rgb(th.bg));
    if (th.frame) stroke(D2D1::RectF(pv.left + 1.5f, pv.top + 1.5f, pv.right - 1.5f, pv.bottom - 1.5f), 9, rgb(th.frame), 3);
    D2D1_MATRIX_3X2_F old; rt->GetTransform(&old);
    rt->SetTransform(D2D1::Matrix3x2F::Scale(0.6f, 0.6f, D2D1::Point2F(pv.left + 9, pv.top + 9)) * old);
    drawLogoKind(th.logo, pv.left + 9, pv.top + 9);
    rt->SetTransform(old);
    fill(D2D1::RectF(pv.left + 32, pv.top + 11, pv.left + 72, pv.top + 16), 2, rgb(th.text));
    fill(D2D1::RectF(pv.left + 32, pv.top + 20, pv.left + 86, pv.top + 24), 2, rgb(th.text2));
    D2D1_RECT_F c = D2D1::RectF(pv.left + 9, pv.top + 36, pv.right - 9, pv.top + 92);
    fill(c, std::min(th.rCard, 8.0f), rgb(th.card));
    if (th.outline) stroke(c, std::min(th.rCard, 8.0f), rgb(th.outline), 1.5f);
    for (int k = 0; k < 2; k++) {
        float y = c.top + 10 + k * 22;
        fill(D2D1::RectF(c.left + 8, y + 2, c.left + 52 - k * 12, y + 7), 2, rgb(th.text2));
        D2D1_RECT_F sw = D2D1::RectF(c.right - 30, y, c.right - 8, y + 12);
        fill(sw, 6, rgb(k == 0 ? th.accent : th.track));
        br->SetColor(rgb(th.knobOn));
        rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(k == 0 ? sw.right - 6 : sw.left + 6, y + 6), 4.5f, 4.5f), br);
    }
    D2D1_RECT_F play = D2D1::RectF(pv.left + 9, pv.bottom - 26, pv.right - 40, pv.bottom - 10);
    float pr = std::min(th.rBtn, 8.0f);
    if (th.gradA || th.gradB) {
        D2D1_GRADIENT_STOP st[2] = { { 0, rgb(th.gradA) }, { 1, rgb(th.gradB) } };
        ID2D1GradientStopCollection* col = nullptr; ID2D1LinearGradientBrush* g = nullptr;
        if (SUCCEEDED(rt->CreateGradientStopCollection(st, 2, &col))) {
            rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(play.left, play.top), D2D1::Point2F(play.right, play.bottom)), col, &g);
            col->Release();
        }
        if (g) { rt->FillRoundedRectangle(D2D1::RoundedRect(play, pr, pr), g); g->Release(); }
    } else fill(play, pr, rgb(th.accent));
    fill(D2D1::RectF(pv.right - 34, pv.bottom - 26, pv.right - 9, pv.bottom - 10), pr, rgb(th.btn));
    stroke(pv, 10, selected ? rgb(ACCENT) : hovered ? rgb(FIELD_LINE_HOT) : rgb(LINE), selected ? 2.5f : 1.0f);
    text(th.name, fTab, D2D1::RectF(r.left, r.bottom - 24, r.right, r.bottom), selected ? rgb(TEXT) : rgb(TEXT2), DWRITE_TEXT_ALIGNMENT_CENTER);
}

void drawRow(const Wd& w, bool lastInCard, bool nextIndented) {
    const float left = w.r.left + (w.indent ? 36.0f : 14.0f);
    if (w.kind == K::Toggle && w.hover > 0.01f && w.enabled) {
        D2D1_COLOR_F c = rgb(ROW_HOVER); c.a = w.hover;
        fill(D2D1::RectF(w.r.left + 4, w.r.top + 2, w.r.right - 4, w.r.bottom - 2), 8, c);
    }
    switch (w.kind) {
    case K::Toggle:
        if (w.sub.empty()) text(w.label, fBody, D2D1::RectF(left, w.r.top, w.box.left - 10, w.r.bottom), faded(rgb(TEXT), w.enabled));
        else {
            text(w.label, fBody, D2D1::RectF(left, w.r.top + 6, w.box.left - 10, w.r.top + 26), faded(rgb(TEXT), w.enabled));
            text(w.sub, fSub, D2D1::RectF(left, w.r.top + 25, w.box.left - 10, w.r.top + 43), faded(rgb(TEXT2), w.enabled));
        }
        drawSwitch(w);
        break;
    case K::Segment: {
        fill(w.box, 8, faded(rgb(FIELD), w.enabled));
        float n = (float)std::max<size_t>(1, w.items.size()), sw = (w.box.right - w.box.left - 4) / n;
        for (size_t i = 0; i < w.items.size(); i++) {
            D2D1_RECT_F s = D2D1::RectF(w.box.left + 2 + sw * i, w.box.top + 2, w.box.left + 2 + sw * (i + 1), w.box.bottom - 2);
            bool selNow = (int)i == w.sel;
            if (selNow) fill(s, R_SEG, faded(rgb(SEG_SEL), w.enabled));
            else if (hot >= 0 && &W[hot] == &w && hotPart == (int)i && w.enabled) fill(s, R_SEG, rgb(SEG_HOVER));
            text(w.items[i], fSmall, s, faded(rgb(selNow ? TEXT : TEXT2), w.enabled), DWRITE_TEXT_ALIGNMENT_CENTER);
        }
        break;
    }
    case K::Slider: {
        text(w.label, fBody, D2D1::RectF(left, w.r.top, w.box.left - 8, w.r.bottom), faded(rgb(TEXT), w.enabled));
        float cy = (w.box.top + w.box.bottom) / 2, a = w.box.left + 7, b = w.box.right - 7;
        float f = w.hi > w.lo ? float(w.val - w.lo) / float(w.hi - w.lo) : 0, kx = a + (b - a) * f;
        fill(D2D1::RectF(a, cy - 2, b, cy + 2), 2, faded(rgb(TRACK), w.enabled));
        fill(D2D1::RectF(a, cy - 2, kx, cy + 2), 2, faded(rgb(ACCENT), w.enabled));
        float kr = 7 + 1.5f * w.hover;
        if (fyodorStyle()) drawMiniApple(kx, cy, kr, w.enabled);
        else {
            br->SetColor(faded(rgb(0xffffff), w.enabled));
            rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(kx, cy), kr, kr), br);
        }
        if (knobRing) { br->SetColor(faded(rgb(ACCENT), w.enabled)); rt->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(kx, cy), kr, kr), br, 2); }
        text(w.valueText, fSmall, D2D1::RectF(w.box.right + 4, w.r.top, w.r.right - 14, w.r.bottom), faded(rgb(TEXT2), w.enabled),
             DWRITE_TEXT_ALIGNMENT_TRAILING);
        break;
    }
    case K::Dropdown: {
        text(w.label, fBody, D2D1::RectF(left, w.r.top, w.box.left - 8, w.r.bottom), faded(rgb(TEXT), w.enabled));
        bool isOpen = open >= 0 && &W[open] == &w;
        fill(w.box, 7, faded(rgb(FIELD), w.enabled));
        stroke(w.box, 7, faded(isOpen ? rgb(ACCENT) : mix(FIELD_LINE, FIELD_LINE_HOT, w.hover), w.enabled));
        std::wstring cur = w.sel >= 0 && w.sel < (int)w.items.size() ? w.items[w.sel] : L"";
        text(cur, fSmall, D2D1::RectF(w.box.left + 10, w.box.top, w.box.right - 26, w.box.bottom), faded(rgb(TEXT), w.enabled));
        drawChevron(w.box.right - 14, (w.box.top + w.box.bottom) / 2, faded(rgb(TEXT2), w.enabled), isOpen);
        if (w.btnId) drawButton(w.btn, w.btnText, false, w.btnHover, w.enabled, fSmall);
        break;
    }
    case K::Caption:
        text(w.label, fSub, D2D1::RectF(left, w.r.top + 4, w.r.right - 14, w.r.bottom), rgb(TEXT3));
        break;
    case K::Buttons:
        text(w.label, fBody, D2D1::RectF(left, w.r.top + 6, w.btn.left - 10, w.r.top + 26), faded(rgb(TEXT), w.enabled));
        text(w.valueText, fSub, D2D1::RectF(left, w.r.top + 25, w.btn.left - 10, w.r.top + 43), faded(rgb(TEXT2), w.enabled));
        drawButton(w.btn, w.btnText, false, w.btnHover, w.enabled, fSmall);
        if (w.btn2Id) drawButton(w.btn2, w.btn2Text, false, w.btn2Hover, w.enabled, fSmall);
        break;
    case K::Themes:
        for (int i = 0; i < THEME_COUNT; i++) drawThemeCard(THEMES[i], themeCardRect(w, i), i == w.sel, hot >= 0 && &W[hot] == &w && hotPart == i);
        break;
    default: break;
    }
    if (!lastInCard && !nextIndented && w.kind != K::Caption) {
        br->SetColor(rgb(LINE));
        rt->DrawLine(D2D1::Point2F(w.r.left + 14, w.r.bottom), D2D1::Point2F(w.r.right - 14, w.r.bottom), br, 1);
    }
}

void heart(float cx, float cy, float s, D2D1_COLOR_F c) {
    ID2D1PathGeometry* g = nullptr;
    if (FAILED(fac->CreatePathGeometry(&g))) return;
    ID2D1GeometrySink* k = nullptr;
    if (SUCCEEDED(g->Open(&k))) {
        k->BeginFigure(D2D1::Point2F(cx, cy + s * 0.9f), D2D1_FIGURE_BEGIN_FILLED);
        k->AddBezier(D2D1::BezierSegment(D2D1::Point2F(cx - s * 1.2f, cy + s * 0.1f), D2D1::Point2F(cx - s * 0.9f, cy - s * 0.9f), D2D1::Point2F(cx, cy - s * 0.35f)));
        k->AddBezier(D2D1::BezierSegment(D2D1::Point2F(cx + s * 0.9f, cy - s * 0.9f), D2D1::Point2F(cx + s * 1.2f, cy + s * 0.1f), D2D1::Point2F(cx, cy + s * 0.9f)));
        k->EndFigure(D2D1_FIGURE_END_CLOSED);
        k->Close(); k->Release();
        br->SetColor(c);
        rt->FillGeometry(g, br);
    }
    g->Release();
}

void drawBunny(float x, float y) {
    auto ell = [&](float cx, float cy, float rx, float ry, unsigned col, float a = 1) {
        br->SetColor(rgb(col, a)); rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(x + cx, y + cy), rx, ry), br);
    };
    auto ring = [&](float cx, float cy, float rx, float ry) {
        br->SetColor(rgb(0xe6a9c4)); rt->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(x + cx, y + cy), rx, ry), br, 1.1f);
    };
    ring(10, 8, 3.8f, 8.5f); ring(20, 8, 3.8f, 8.5f);              // ears
    ell(10, 8, 3.8f, 8.5f, 0xffffff); ell(20, 8, 3.8f, 8.5f, 0xffffff);
    ell(10, 8.5f, 1.8f, 5.6f, 0xffb3cf); ell(20, 8.5f, 1.8f, 5.6f, 0xffb3cf);
    ring(15, 20, 10, 9.2f); ell(15, 20, 10, 9.2f, 0xffffff);       // head
    ell(11, 19, 1.5f, 1.7f, 0x5b2a4c); ell(19, 19, 1.5f, 1.7f, 0x5b2a4c);   // eyes
    ell(11.5f, 18.4f, 0.5f, 0.5f, 0xffffff); ell(19.5f, 18.4f, 0.5f, 0.5f, 0xffffff);
    ell(15, 22.4f, 1.5f, 1.0f, 0xff6fa8);                           // nose
    ell(8.3f, 23, 2.3f, 1.3f, 0xffb3cf, 0.85f); ell(21.7f, 23, 2.3f, 1.3f, 0xffb3cf, 0.85f);  // blush
}

void drawApple(float x, float y) {                                    // glossy red apple
    auto ell = [&](float cx, float cy, float rx, float ry, unsigned col, float a = 1) {
        br->SetColor(rgb(col, a)); rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(x + cx, y + cy), rx, ry), br);
    };
    ell(15, 19, 12, 10.5f, 0x7e0a16);                                   // dark rim
    ell(10.5f, 14.5f, 7, 6.5f, 0x7e0a16); ell(19.5f, 14.5f, 7, 6.5f, 0x7e0a16);
    ell(15, 19, 11, 9.6f, 0xb3121f);                                    // body
    ell(10.5f, 14.8f, 6.1f, 5.7f, 0xc4142b); ell(19.5f, 14.8f, 6.1f, 5.7f, 0xb3121f);
    ell(19.5f, 21.5f, 6, 6.5f, 0x7a0a14, 0.5f);                         // shade on the right
    ell(15, 9.6f, 2.2f, 1.4f, 0x5a0610);                                // dip at the top
    br->SetColor(rgb(0x4a2a1a));                                        // stem
    rt->DrawLine(D2D1::Point2F(x + 15, y + 10), D2D1::Point2F(x + 16.5f, y + 3.5f), br, 2.0f);
    ell(10, 14.5f, 2, 3.2f, 0xffffff, 0.85f);                           // shine
    br->SetColor(rgb(0xffffff, 0.9f));                                  // a small sparkle
    rt->DrawLine(D2D1::Point2F(x + 27, y + 4), D2D1::Point2F(x + 27, y + 10), br, 1.0f);
    rt->DrawLine(D2D1::Point2F(x + 24, y + 7), D2D1::Point2F(x + 30, y + 7), br, 1.0f);
}

void drawGrass(float x, float y) {                                    // grass block, front view
    fill(D2D1::RectF(x, y, x + 30, y + 30), 7, rgb(0x3fbf6f));
    br->SetColor(rgb(0x8a5a35));
    rt->FillRectangle(D2D1::RectF(x + 3, y + 12, x + 27, y + 27), br);
    br->SetColor(rgb(0x6e4729));
    rt->FillRectangle(D2D1::RectF(x + 9, y + 18, x + 13, y + 22), br);
    rt->FillRectangle(D2D1::RectF(x + 18, y + 21, x + 22, y + 25), br);
    br->SetColor(rgb(0x3fbf6f));
    rt->FillRectangle(D2D1::RectF(x + 3, y + 12, x + 7, y + 16), br);
    rt->FillRectangle(D2D1::RectF(x + 15, y + 12, x + 19, y + 15), br);
}

// Ulquiorra's broken hollow mask: one horn, dark eyes, green tear lines
void drawMask(float x, float y) {
    ID2D1PathGeometry* horn = nullptr;
    if (SUCCEEDED(fac->CreatePathGeometry(&horn))) {
        ID2D1GeometrySink* k = nullptr;
        if (SUCCEEDED(horn->Open(&k))) {
            k->BeginFigure(D2D1::Point2F(x + 9, y + 9), D2D1_FIGURE_BEGIN_FILLED);
            k->AddBezier(D2D1::BezierSegment(D2D1::Point2F(x + 4, y + 7), D2D1::Point2F(x + 1, y + 3), D2D1::Point2F(x + 3, y - 1)));
            k->AddBezier(D2D1::BezierSegment(D2D1::Point2F(x + 4, y + 3), D2D1::Point2F(x + 8, y + 5), D2D1::Point2F(x + 13, y + 6)));
            k->EndFigure(D2D1_FIGURE_END_CLOSED);
            k->Close(); k->Release();
            br->SetColor(rgb(0xf2f5f2)); rt->FillGeometry(horn, br);
            br->SetColor(rgb(0x9aa89f)); rt->DrawGeometry(horn, br, 0.8f);
        }
        horn->Release();
    }
    br->SetColor(rgb(0x9aa89f));
    rt->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(x + 15, y + 16), 10.5f, 12), br, 1.0f);
    br->SetColor(rgb(0xf4f7f4));
    rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(x + 15, y + 16), 10.5f, 12), br);
    br->SetColor(rgb(0x070a08));                                        // a crack where the mask broke off
    rt->DrawLine(D2D1::Point2F(x + 24, y + 9), D2D1::Point2F(x + 21, y + 13), br, 1.0f);
    rt->DrawLine(D2D1::Point2F(x + 21, y + 13), D2D1::Point2F(x + 23, y + 17), br, 1.0f);
    rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(x + 11, y + 15), 3.2f, 1.6f), br);   // eyes
    rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(x + 19, y + 15), 3.2f, 1.6f), br);
    br->SetColor(rgb(0x2fcf7f));
    rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(x + 11, y + 15), 1.0f, 1.0f), br);
    rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(x + 19, y + 15), 1.0f, 1.0f), br);
    br->SetColor(rgb(0x1fa866));                                        // tear lines
    rt->DrawLine(D2D1::Point2F(x + 10.5f, y + 17.5f), D2D1::Point2F(x + 10, y + 21.5f), br, 1.5f);
    rt->DrawLine(D2D1::Point2F(x + 10, y + 21.5f), D2D1::Point2F(x + 10.8f, y + 26.5f), br, 1.5f);
    rt->DrawLine(D2D1::Point2F(x + 19.5f, y + 17.5f), D2D1::Point2F(x + 20, y + 21.5f), br, 1.5f);
    rt->DrawLine(D2D1::Point2F(x + 20, y + 21.5f), D2D1::Point2F(x + 19.2f, y + 26.5f), br, 1.5f);
}

void drawLogoKind(Logo k, float x, float y) {
    if (k == LOGO_BUNNY) drawBunny(x, y);
    else if (k == LOGO_APPLE) drawApple(x, y);
    else if (k == LOGO_MASK) drawMask(x, y);
    else drawGrass(x, y);
}

void drawLogo(float x, float y) { drawLogoKind(THEMES[curTheme].logo, x, y); }

// ---------------- background art (any image the player picks; none ships with OldFeel) ----------------
std::vector<uint8_t> artPx;                 // premultiplied BGRA
UINT artW = 0, artH = 0;
ID2D1Bitmap* artBmp = nullptr;

// A picture on a flat background (all four corners the same colour, no transparency): remove that
// background by flood-filling from the edges, so a character stands free instead of in a box.
void keyFlatBackground(std::vector<uint8_t>& px, UINT w, UINT h) {
    if (w < 4 || h < 4) return;
    for (size_t i = 3; i < px.size(); i += 4) if (px[i] < 250) return;     // already has transparency
    auto at = [&](UINT x, UINT y) { return &px[(size_t(y) * w + x) * 4]; };
    auto similar = [](const uint8_t* a, const uint8_t* b, int tol) {
        return std::abs(a[0] - b[0]) <= tol && std::abs(a[1] - b[1]) <= tol && std::abs(a[2] - b[2]) <= tol;
    };
    uint8_t key[4]; memcpy(key, at(0, 0), 4);
    if (!similar(key, at(w - 1, 0), 10) || !similar(key, at(0, h - 1), 10) || !similar(key, at(w - 1, h - 1), 10)) return;
    std::vector<uint8_t> gone(size_t(w) * h, 0);
    std::vector<uint32_t> q;
    auto push = [&](UINT x, UINT y) {
        size_t i = size_t(y) * w + x;
        if (!gone[i] && similar(at(x, y), key, 14)) { gone[i] = 1; q.push_back(uint32_t(i)); }
    };
    for (UINT x = 0; x < w; x++) { push(x, 0); push(x, h - 1); }
    for (UINT y = 0; y < h; y++) { push(0, y); push(w - 1, y); }
    for (size_t k = 0; k < q.size(); k++) {
        UINT x = q[k] % w, y = q[k] / w;
        if (x > 0) push(x - 1, y);
        if (x + 1 < w) push(x + 1, y);
        if (y > 0) push(x, y - 1);
        if (y + 1 < h) push(x, y + 1);
    }
    for (size_t i = 0; i < gone.size(); i++) if (gone[i]) memset(&px[i * 4], 0, 4);
    for (UINT y = 1; y + 1 < h; y++)                                    // soften the cut edge
        for (UINT x = 1; x + 1 < w; x++) {
            size_t i = size_t(y) * w + x;
            if (gone[i]) continue;
            if (gone[i - 1] || gone[i + 1] || gone[i - w] || gone[i + w]) {
                uint8_t* p = &px[i * 4];
                p[0] = uint8_t(p[0] / 2); p[1] = uint8_t(p[1] / 2); p[2] = uint8_t(p[2] / 2); p[3] = 128;
            }
        }
}

bool decodeArt(const std::wstring& path) {
    artPx.clear(); artW = artH = 0;
    if (artBmp) { artBmp->Release(); artBmp = nullptr; }
    if (path.empty()) return true;
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    IWICImagingFactory* wic = nullptr;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)))) return false;
    bool ok = false;
    IWICBitmapDecoder* dec = nullptr; IWICBitmapFrameDecode* fr = nullptr; IWICFormatConverter* conv = nullptr;
    if (SUCCEEDED(wic->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnLoad, &dec)) &&
        SUCCEEDED(dec->GetFrame(0, &fr)) && SUCCEEDED(wic->CreateFormatConverter(&conv)) &&
        SUCCEEDED(conv->Initialize(fr, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) &&
        SUCCEEDED(conv->GetSize(&artW, &artH)) && artW && artH && artW <= 8192 && artH <= 8192) {
        artPx.resize(size_t(artW) * artH * 4);
        ok = SUCCEEDED(conv->CopyPixels(nullptr, artW * 4, UINT(artPx.size()), artPx.data()));
        if (ok) keyFlatBackground(artPx, artW, artH);
    }
    if (conv) conv->Release();
    if (fr) fr->Release();
    if (dec) dec->Release();
    wic->Release();
    if (!ok) { artPx.clear(); artW = artH = 0; }
    return ok;
}

// behind everything but the header: tall, to the right, faded so the settings stay readable
void drawArt() {
    if (artPx.empty()) return;
    if (!artBmp) {
        D2D1_BITMAP_PROPERTIES bp = D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
        if (FAILED(rt->CreateBitmap(D2D1::SizeU(artW, artH), artPx.data(), artW * 4, bp, &artBmp))) return;
    }
    float h = height - 70, w = h * artW / artH, cx = WIDTH * 0.72f;
    D2D1_RECT_F d = D2D1::RectF(cx - w / 2, 66, cx + w / 2, 66 + h);
    rt->DrawBitmap(artBmp, d, 0.55f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
}

bool fyodorStyle() { return curTheme >= 0 && THEMES[curTheme].logo == LOGO_APPLE; }
bool ulquiorraStyle() { return curTheme >= 0 && THEMES[curTheme].logo == LOGO_MASK; }

void drawRat(float x, float y);
void drawMask(float x, float y);

// a blood-red crystal shard (long diamond), angle in degrees
void crystal(float cx, float cy, float len, float w, float angle, float alpha = 1) {
    ID2D1PathGeometry* g = nullptr;
    if (FAILED(fac->CreatePathGeometry(&g))) return;
    ID2D1GeometrySink* k = nullptr;
    if (SUCCEEDED(g->Open(&k))) {
        k->BeginFigure(D2D1::Point2F(0, -len), D2D1_FIGURE_BEGIN_FILLED);
        k->AddLine(D2D1::Point2F(w, -len * 0.1f));
        k->AddLine(D2D1::Point2F(0, len * 0.65f));
        k->AddLine(D2D1::Point2F(-w, -len * 0.1f));
        k->EndFigure(D2D1_FIGURE_END_CLOSED);
        k->Close(); k->Release();
        D2D1_MATRIX_3X2_F old; rt->GetTransform(&old);
        rt->SetTransform(D2D1::Matrix3x2F::Rotation(angle) * D2D1::Matrix3x2F::Translation(cx, cy) * old);
        D2D1_GRADIENT_STOP st[2] = { { 0, rgb(0xff5a74, alpha) }, { 1, rgb(0x7a0818, alpha) } };
        ID2D1GradientStopCollection* col = nullptr; ID2D1LinearGradientBrush* lg = nullptr;
        if (SUCCEEDED(rt->CreateGradientStopCollection(st, 2, &col))) {
            rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(-w, -len), D2D1::Point2F(w, len)), col, &lg);
            col->Release();
        }
        if (lg) { rt->FillGeometry(g, lg); lg->Release(); }
        br->SetColor(rgb(0xffd0d8, 0.8f * alpha));
        rt->DrawLine(D2D1::Point2F(0, -len * 0.85f), D2D1::Point2F(-w * 0.45f, -len * 0.1f), br, 0.9f);
        br->SetColor(rgb(0x4a0510, alpha));
        rt->DrawGeometry(g, br, 0.8f);
        rt->SetTransform(old);
    }
    g->Release();
}

// Fyodor header: a frozen panel with the star floor he stands on, blood-red crystals, a glowing apple,
// the white fur of his cape, and the title in Russian
void drawFyodorHeader() {
    D2D1_RECT_F r = D2D1::RectF(PAD, 8, WIDTH - PAD, 56);
    D2D1_GRADIENT_STOP st[3] = { { 0, rgb(0xeef4fa) }, { 0.5f, rgb(0xb3c8e0) }, { 1, rgb(0x3f5d85) } };
    ID2D1GradientStopCollection* col = nullptr; ID2D1LinearGradientBrush* g = nullptr;
    if (SUCCEEDED(rt->CreateGradientStopCollection(st, 3, &col))) {
        rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(r.left, r.top), D2D1::Point2F(r.right, r.bottom)), col, &g);
        col->Release();
    }
    if (g) { rt->FillRectangle(r, g); g->Release(); }

    rt->PushAxisAlignedClip(r, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    // the star floor: rings, sixteen rays and an eight-point star, in pale ice
    D2D1_POINT_2F c = D2D1::Point2F(WIDTH - 118, r.bottom + 26);
    br->SetColor(rgb(0xffffff, 0.35f));
    for (float rr : { 28.0f, 52.0f, 78.0f }) rt->DrawEllipse(D2D1::Ellipse(c, rr, rr * 0.62f), br, 1);
    for (int i = 0; i < 16; i++) {
        float a = i * 3.14159265f / 8;
        rt->DrawLine(D2D1::Point2F(c.x + std::cos(a) * 14, c.y + std::sin(a) * 9), D2D1::Point2F(c.x + std::cos(a) * 92, c.y + std::sin(a) * 57), br, 1);
    }
    ID2D1PathGeometry* star = nullptr;
    if (SUCCEEDED(fac->CreatePathGeometry(&star))) {
        ID2D1GeometrySink* k = nullptr;
        if (SUCCEEDED(star->Open(&k))) {
            for (int i = 0; i < 16; i++) {
                float a = i * 3.14159265f / 8, rr = (i % 2) ? 40.0f : 84.0f;
                D2D1_POINT_2F pt = D2D1::Point2F(c.x + std::cos(a) * rr, c.y + std::sin(a) * rr * 0.62f);
                if (i == 0) k->BeginFigure(pt, D2D1_FIGURE_BEGIN_FILLED); else k->AddLine(pt);
            }
            k->EndFigure(D2D1_FIGURE_END_CLOSED);
            k->Close(); k->Release();
            br->SetColor(rgb(0x2c4a73, 0.22f)); rt->FillGeometry(star, br);
            br->SetColor(rgb(0x1c3354, 0.55f)); rt->DrawGeometry(star, br, 1.1f);
        }
        star->Release();
    }
    // blood specks and floating crystals
    br->SetColor(rgb(0x8a0a1c, 0.75f));
    for (auto pt : { D2D1::Point2F(WIDTH - 196, r.top + 12), D2D1::Point2F(WIDTH - 72, r.top + 36), D2D1::Point2F(WIDTH - 140, r.top + 20),
                     D2D1::Point2F(WIDTH - 44, r.top + 14), D2D1::Point2F(250, r.top + 34) })
        rt->FillEllipse(D2D1::Ellipse(pt, 1.4f, 1.1f), br);
    crystal(WIDTH - 58, r.top + 20, 13, 3.6f, 18);
    crystal(WIDTH - 160, r.top + 34, 9, 2.6f, -22);
    crystal(WIDTH - 98, r.top + 12, 7, 2.1f, 38);
    crystal(268, r.top + 18, 8, 2.4f, -30, 0.85f);
    drawRat(WIDTH - 236, r.bottom - 4);                                 // a rat on the ice
    rt->PopAxisAlignedClip();

    br->SetColor(rgb(0x05080e));
    rt->DrawRectangle(r, br, 2.5f);
    br->SetColor(rgb(0xc9a45c, 0.9f));                                  // gold inner trim
    rt->DrawRectangle(D2D1::RectF(r.left + 3, r.top + 3, r.right - 3, r.bottom - 3), br, 0.8f);

    // white fur of his cape along the bottom edge
    auto ell = [&](float x, float y, float rr, unsigned cc, float a = 1) {
        br->SetColor(rgb(cc, a)); rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(x, y), rr, rr * 0.85f), br);
    };
    auto jitter = [](float x, float k) { return std::sin(x * 0.73f + k) * 0.5f + std::sin(x * 1.91f + k * 2) * 0.5f; };
    for (float x = r.left + 2; x <= r.right - 1; x += 5.0f) ell(x, r.bottom + 2.6f + jitter(x, 1) * 1.2f, 6.2f + jitter(x, 2) * 1.4f, 0x9eacc2);
    for (float x = r.left + 2; x <= r.right - 1; x += 5.0f) ell(x - 0.6f, r.bottom + 1.0f + jitter(x, 3), 5.4f + jitter(x, 4) * 1.2f, 0xe8edf5);
    for (float x = r.left + 4.5f; x <= r.right - 1; x += 7.5f) ell(x, r.bottom - 1.0f + jitter(x, 5), 3.4f + jitter(x, 6), 0xffffff);
    br->SetColor(rgb(0xb8c4d6));
    for (float x = r.left + 6; x <= r.right - 4; x += 11) {
        float j = jitter(x, 7);
        rt->DrawLine(D2D1::Point2F(x, r.bottom + 4), D2D1::Point2F(x + j * 2, r.bottom + 7.5f + j), br, 1);
    }

    // the apple, glowing red
    D2D1_POINT_2F ac = D2D1::Point2F(r.left + 23, r.top + 25);
    D2D1_GRADIENT_STOP gs[2] = { { 0, rgb(0xff2a44, 0.6f) }, { 1, rgb(0xff2a44, 0.0f) } };
    ID2D1GradientStopCollection* gc = nullptr; ID2D1RadialGradientBrush* rg = nullptr;
    if (SUCCEEDED(rt->CreateGradientStopCollection(gs, 2, &gc))) {
        rt->CreateRadialGradientBrush(D2D1::RadialGradientBrushProperties(ac, D2D1::Point2F(0, 0), 24, 24), gc, &rg);
        gc->Release();
    }
    if (rg) { rt->FillEllipse(D2D1::Ellipse(ac, 24, 24), rg); rg->Release(); }
    drawApple(r.left + 8, r.top + 7);

    const unsigned INK = 0x0d1522;
    text(L"OldFeel", fSerifTitle, D2D1::RectF(r.left + 46, r.top + 2, r.left + 200, r.top + 27), rgb(INK));
    float tw = textWidth(L"OldFeel", fSerifTitle);
    text(version, fSub, D2D1::RectF(r.left + 50 + tw, r.top + 6, r.left + 110 + tw, r.top + 24), rgb(0x3f5d85));
    text(THEMES[curTheme].subtitle, fSerifSub, D2D1::RectF(r.left + 46, r.top + 24, r.left + 250, r.top + 42), rgb(0x8a0f1f));
}

// a small black bat with spread wings, size s
void bat(float cx, float cy, float s) {
    ID2D1PathGeometry* g = nullptr;
    if (FAILED(fac->CreatePathGeometry(&g))) return;
    ID2D1GeometrySink* k = nullptr;
    if (SUCCEEDED(g->Open(&k))) {
        k->BeginFigure(D2D1::Point2F(cx, cy - s * 0.25f), D2D1_FIGURE_BEGIN_FILLED);
        k->AddBezier(D2D1::BezierSegment(D2D1::Point2F(cx - s * 0.4f, cy - s * 0.9f), D2D1::Point2F(cx - s * 0.9f, cy - s * 0.7f), D2D1::Point2F(cx - s * 1.2f, cy - s * 0.2f)));
        k->AddLine(D2D1::Point2F(cx - s * 0.85f, cy + s * 0.05f));
        k->AddLine(D2D1::Point2F(cx - s * 0.6f, cy - s * 0.15f));
        k->AddLine(D2D1::Point2F(cx - s * 0.35f, cy + s * 0.15f));
        k->AddLine(D2D1::Point2F(cx, cy + s * 0.25f));
        k->AddLine(D2D1::Point2F(cx + s * 0.35f, cy + s * 0.15f));
        k->AddLine(D2D1::Point2F(cx + s * 0.6f, cy - s * 0.15f));
        k->AddLine(D2D1::Point2F(cx + s * 0.85f, cy + s * 0.05f));
        k->AddLine(D2D1::Point2F(cx + s * 1.2f, cy - s * 0.2f));
        k->AddBezier(D2D1::BezierSegment(D2D1::Point2F(cx + s * 0.9f, cy - s * 0.7f), D2D1::Point2F(cx + s * 0.4f, cy - s * 0.9f), D2D1::Point2F(cx, cy - s * 0.25f)));
        k->EndFigure(D2D1_FIGURE_END_CLOSED);
        k->Close(); k->Release();
        br->SetColor(rgb(0x020403)); rt->FillGeometry(g, br);
    }
    g->Release();
}

// Ulquiorra header: Hueco Mundo at night, a white crescent moon, white sand dunes with dead quartz
// trees, bats crossing the moon (Murcielago), the mask logo and his sword's name in green
void drawUlquiorraHeader() {
    D2D1_RECT_F r = D2D1::RectF(PAD, 8, WIDTH - PAD, 56);
    D2D1_GRADIENT_STOP st[2] = { { 0, rgb(0x020403) }, { 1, rgb(0x0e1a13) } };
    ID2D1GradientStopCollection* col = nullptr; ID2D1LinearGradientBrush* g = nullptr;
    if (SUCCEEDED(rt->CreateGradientStopCollection(st, 2, &col))) {
        rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(r.left, r.top), D2D1::Point2F(r.left, r.bottom)), col, &g);
        col->Release();
    }
    if (g) { rt->FillRectangle(r, g); g->Release(); }
    rt->PushAxisAlignedClip(r, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    D2D1_POINT_2F mc = D2D1::Point2F(WIDTH - 74, r.top + 21);
    D2D1_GRADIENT_STOP hs[2] = { { 0, rgb(0xe9f2ec, 0.28f) }, { 1, rgb(0xe9f2ec, 0.0f) } };
    ID2D1GradientStopCollection* hc = nullptr; ID2D1RadialGradientBrush* halo = nullptr;
    if (SUCCEEDED(rt->CreateGradientStopCollection(hs, 2, &hc))) {
        rt->CreateRadialGradientBrush(D2D1::RadialGradientBrushProperties(mc, D2D1::Point2F(0, 0), 34, 34), hc, &halo);
        hc->Release();
    }
    if (halo) { rt->FillEllipse(D2D1::Ellipse(mc, 34, 34), halo); halo->Release(); }
    br->SetColor(rgb(0xf4f7f4)); rt->FillEllipse(D2D1::Ellipse(mc, 13, 13), br);
    br->SetColor(rgb(0x050806)); rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(mc.x - 6, mc.y - 3), 11.5f, 11.5f), br);
    br->SetColor(rgb(0xdfe8e2, 0.6f));
    for (auto pt : { D2D1::Point2F(WIDTH - 200, r.top + 9), D2D1::Point2F(WIDTH - 150, r.top + 16), D2D1::Point2F(WIDTH - 120, r.top + 7),
                     D2D1::Point2F(WIDTH - 36, r.top + 12), D2D1::Point2F(260, r.top + 10), D2D1::Point2F(232, r.top + 20) })
        rt->FillEllipse(D2D1::Ellipse(pt, 0.8f, 0.8f), br);
    ID2D1PathGeometry* dunes = nullptr;
    if (SUCCEEDED(fac->CreatePathGeometry(&dunes))) {
        ID2D1GeometrySink* k = nullptr;
        if (SUCCEEDED(dunes->Open(&k))) {
            // far dunes (grey), then near dunes (white)
            k->BeginFigure(D2D1::Point2F(r.left, r.bottom), D2D1_FIGURE_BEGIN_FILLED);
            k->AddLine(D2D1::Point2F(r.left, r.bottom - 3));
            k->AddBezier(D2D1::BezierSegment(D2D1::Point2F(r.left + 150, r.bottom - 3), D2D1::Point2F(r.left + 200, r.bottom - 10), D2D1::Point2F(r.left + 290, r.bottom - 20)));
            k->AddBezier(D2D1::BezierSegment(D2D1::Point2F(r.left + 350, r.bottom - 27), D2D1::Point2F(r.left + 400, r.bottom - 14), D2D1::Point2F(r.right, r.bottom - 22)));
            k->AddLine(D2D1::Point2F(r.right, r.bottom));
            k->EndFigure(D2D1_FIGURE_END_CLOSED);
            k->Close(); k->Release();
            br->SetColor(rgb(0x6f7a73)); rt->FillGeometry(dunes, br);
        }
        dunes->Release();
        dunes = nullptr;
    }
    if (SUCCEEDED(fac->CreatePathGeometry(&dunes))) {
        ID2D1GeometrySink* k = nullptr;
        if (SUCCEEDED(dunes->Open(&k))) {
            k->BeginFigure(D2D1::Point2F(r.left, r.bottom), D2D1_FIGURE_BEGIN_FILLED);
            k->AddLine(D2D1::Point2F(r.left, r.bottom - 2));
            k->AddBezier(D2D1::BezierSegment(D2D1::Point2F(r.left + 140, r.bottom - 2), D2D1::Point2F(r.left + 180, r.bottom - 5), D2D1::Point2F(r.left + 240, r.bottom - 13)));
            k->AddBezier(D2D1::BezierSegment(D2D1::Point2F(r.left + 300, r.bottom - 20), D2D1::Point2F(r.left + 360, r.bottom - 6), D2D1::Point2F(r.right, r.bottom - 15)));
            k->AddLine(D2D1::Point2F(r.right, r.bottom));
            k->EndFigure(D2D1_FIGURE_END_CLOSED);
            k->Close(); k->Release();
            br->SetColor(rgb(0xdfe5e1)); rt->FillGeometry(dunes, br);
        }
        dunes->Release();
    }
    br->SetColor(rgb(0xeef3ef));
    auto tree = [&](float x, float base, float h) {
        rt->DrawLine(D2D1::Point2F(x, base), D2D1::Point2F(x + 1, base - h), br, 1.6f);
        rt->DrawLine(D2D1::Point2F(x + 0.6f, base - h * 0.55f), D2D1::Point2F(x - h * 0.35f, base - h * 0.85f), br, 1.1f);
        rt->DrawLine(D2D1::Point2F(x + 0.8f, base - h * 0.7f), D2D1::Point2F(x + h * 0.4f, base - h * 1.0f), br, 1.1f);
        rt->DrawLine(D2D1::Point2F(x + h * 0.2f, base - h * 0.85f), D2D1::Point2F(x + h * 0.3f, base - h * 1.15f), br, 0.9f);
    };
    tree(WIDTH - 172, r.bottom - 15, 22);
    tree(WIDTH - 130, r.bottom - 17, 15);
    tree(262, r.bottom - 12, 18);
    bat(mc.x + 7, mc.y + 3, 4.6f);                                      // on the lit edge of the moon
    bat(mc.x + 3, mc.y - 8, 3.2f);
    rt->PopAxisAlignedClip();
    br->SetColor(rgb(0x000000)); rt->DrawRectangle(r, br, 2.5f);
    br->SetColor(rgb(0xdfe8e2, 0.45f));
    rt->DrawRectangle(D2D1::RectF(r.left + 3, r.top + 3, r.right - 3, r.bottom - 3), br, 0.8f);

    drawMask(r.left + 8, r.top + 9);
    text(L"OldFeel", fSerifTitle, D2D1::RectF(r.left + 46, r.top + 2, r.left + 200, r.top + 27), rgb(0xf4f7f4));
    float tw = textWidth(L"OldFeel", fSerifTitle);
    text(version, fSub, D2D1::RectF(r.left + 50 + tw, r.top + 6, r.left + 110 + tw, r.top + 24), rgb(0x8fa699));
    text(THEMES[curTheme].subtitle, fSerifSub, D2D1::RectF(r.left + 46, r.top + 24, r.left + 250, r.top + 42), rgb(0x3ddc84));
}

// a small black rat (the Rats in the House of the Dead) sitting on a line at height y
void drawRat(float x, float y) {
    auto ell = [&](float cx, float cy, float rx, float ry, unsigned c) {
        br->SetColor(rgb(c)); rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(x + cx, y + cy), rx, ry), br);
    };
    br->SetColor(rgb(0x120408));
    rt->DrawLine(D2D1::Point2F(x + 11, y - 2), D2D1::Point2F(x + 19, y - 1), br, 1.4f);   // tail
    rt->DrawLine(D2D1::Point2F(x + 19, y - 1), D2D1::Point2F(x + 25, y - 6), br, 1.2f);
    ell(6, -5, 7, 4.6f, 0x120408);                                       // body
    ell(-1, -6.5f, 3.9f, 3.1f, 0x120408);                                // head
    ell(1, -10, 2.1f, 2.1f, 0x120408); ell(1, -10, 1.0f, 1.0f, 0x5a2136); // ear
    ell(-2.4f, -7.2f, 0.8f, 0.8f, 0xff5a6a);                             // eye
    ell(-4.8f, -6.3f, 0.7f, 0.7f, 0xd98aa0);                             // nose
}

void paint() {
    if (!rt) return;
    rt->BeginDraw();
    rt->Clear(rgb(BG));
    if (GLOW) {                                                         // warm light behind the header
        D2D1_GRADIENT_STOP st[3] = { { 0, rgb(GLOW, 0.30f) }, { 0.55f, rgb(GLOW, 0.10f) }, { 1, rgb(GLOW, 0.0f) } };
        ID2D1GradientStopCollection* col = nullptr; ID2D1RadialGradientBrush* g = nullptr;
        if (SUCCEEDED(rt->CreateGradientStopCollection(st, 3, &col))) {
            rt->CreateRadialGradientBrush(D2D1::RadialGradientBrushProperties(D2D1::Point2F(WIDTH - 70, 0), D2D1::Point2F(0, 0), 320, 170), col, &g);
            col->Release();
        }
        if (g) { rt->FillRectangle(D2D1::RectF(0, 0, WIDTH, CARD_TOP + 60), g); g->Release(); }
    }
    if (fyodorStyle() || ulquiorraStyle()) {                            // snow / white sand, a few red or green specks
        bool ulq = ulquiorraStyle();
        for (int i = 0; i < 90; i++) {
            float x = std::fmod(i * 137.508f, WIDTH), y = std::fmod(i * 61.73f + i * i * 0.37f, height);
            float rr = 0.6f + std::fmod(i * 0.37f, 1.1f);
            bool red = i % 11 == 0;
            br->SetColor(red ? (ulq ? rgb(0x2fcf7f, 0.5f) : rgb(0xa00c22, 0.55f))
                             : (ulq ? rgb(0xe6ece8, 0.08f + std::fmod(i * 0.13f, 0.14f)) : rgb(0xdfe8f5, 0.10f + std::fmod(i * 0.13f, 0.18f))));
            rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(x, y), red ? rr * 1.3f : rr, red ? rr : rr), br);
        }
    }
    if (FRAME) {                                                        // page margin
        br->SetColor(rgb(FRAME));
        rt->DrawRectangle(D2D1::RectF(3, 3, WIDTH - 3, height - 3), br, 6);
        if (FRAME_LINE) { br->SetColor(rgb(FRAME_LINE, 0.6f)); rt->DrawRectangle(D2D1::RectF(6.5f, 6.5f, WIDTH - 6.5f, height - 6.5f), br, 0.8f); }
    }

    drawArt();
    if (fyodorStyle()) drawFyodorHeader();
    else if (ulquiorraStyle()) drawUlquiorraHeader();
    else {
    drawLogo(PAD, 16);
    text(L"OldFeel", fTitle, D2D1::RectF(PAD + 42, 12, 300, 34), rgb(TEXT));
    text(THEMES[curTheme].subtitle, fSub, D2D1::RectF(PAD + 42, 32, 300, 50), rgb(TEXT2));
    if (THEMES[curTheme].logo == LOGO_BUNNY) {
        float tw = textWidth(L"OldFeel", fTitle);
        heart(PAD + 42 + tw + 9, 23, 5, rgb(ACCENT));
        heart(WIDTH - 70, 44, 4, rgb(0xffb3cf)); heart(WIDTH - 52, 38, 3, rgb(0xff9cc2)); heart(WIDTH - 38, 47, 3.5f, rgb(0xffc4da));
    }
    text(version, fSub, D2D1::RectF(WIDTH - 120, 14, WIDTH - PAD, 32), rgb(TEXT3), DWRITE_TEXT_ALIGNMENT_TRAILING);
    }

    for (size_t i = 0; i < TABS.size(); i++) {
        bool sel = (int)i == curTab;
        if (sel) fill(tabRects[i], R_TAB, rgb(TAB_SEL));
        else if (tabHover[i] > 0.01f) { D2D1_COLOR_F c = rgb(TAB_HOVER); c.a = tabHover[i]; fill(tabRects[i], R_TAB, c); }
        text(TABS[i], fTab, tabRects[i], sel ? rgb(TAB_SEL_TEXT ? TAB_SEL_TEXT : TEXT) : mix(TEXT2, TEXT, tabHover[i] * 0.6f), DWRITE_TEXT_ALIGNMENT_CENTER);
        if (sel && OUTLINE) stroke(tabRects[i], R_TAB, rgb(OUTLINE), 1.5f);
    }

    fill(D2D1::RectF(PAD, CARD_TOP, WIDTH - PAD, CARD_TOP + cardHeight(curTab)), R_CARD, rgb(CARD, artPx.empty() ? 1.0f : 0.80f));
    if (OUTLINE) stroke(D2D1::RectF(PAD, CARD_TOP, WIDTH - PAD, CARD_TOP + cardHeight(curTab)), R_CARD, rgb(OUTLINE), 2.5f);
    std::vector<Wd*> rows;
    for (auto& w : W) if (w.kind != K::Primary && w.kind != K::Secondary && (w.mask & tab(curTab))) rows.push_back(&w);
    for (size_t i = 0; i < rows.size(); i++)
        drawRow(*rows[i], i + 1 == rows.size(), i + 1 < rows.size() && rows[i + 1]->indent);

    // footer
    br->SetColor(rgb(LINE));
    rt->DrawLine(D2D1::Point2F(0, height - FOOTER_H), D2D1::Point2F(WIDTH, height - FOOTER_H), br, 1);
    for (auto& w : W) {
        if (w.kind == K::Primary) drawButton(w.r, w.label, true, w.hover, w.enabled, fBtn);
        if (w.kind == K::Secondary) drawButton(w.r, w.label, false, w.hover, w.enabled, fSmall);
    }
    float sx = PAD, sy = height - FOOTER_H + 74;
    if (statusDot != Dot::None) {
        unsigned c = statusDot == Dot::Green ? ACCENT : statusDot == Dot::Amber ? AMBER : TEXT3;
        br->SetColor(rgb(c));
        rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(sx + 4, sy + 9), 4, 4), br);
        sx += 16;
    }
    text(statusText, fStatus, D2D1::RectF(sx, sy, WIDTH - PAD, height - 10), rgb(TEXT2));

    if (!reportLines.empty()) {
        D2D1_RECT_F r = D2D1::RectF(PAD, CARD_TOP, WIDTH - PAD, height - FOOTER_H - 14);
        fill(r, R_CARD, rgb(CARD));
        stroke(r, R_CARD, rgb(ACCENT), 1.5f);
        text(reportTitle, fBtn, D2D1::RectF(r.left + 18, r.top + 12, r.right - 18, r.top + 36), rgb(TEXT));
        float y = r.top + 48;
        for (const auto& l : reportLines) {
            IDWriteTextLayout* tl = nullptr;                  // each finding takes the height its text needs
            float w = r.right - r.left - 54;
            if (FAILED(dw->CreateTextLayout(l.text.c_str(), (UINT32)l.text.size(), fStatus, w, 400, &tl))) continue;
            DWRITE_TEXT_METRICS m{};
            tl->GetMetrics(&m);
            if (y + m.height > r.bottom - 34) { tl->Release(); break; }
            br->SetColor(rgb(l.dot == Dot::Green ? ACCENT : l.dot == Dot::Amber ? AMBER : TEXT3));
            if (l.dot == Dot::Amber) {                        // a different shape too, not only a colour
                ID2D1PathGeometry* g = nullptr;
                if (SUCCEEDED(fac->CreatePathGeometry(&g))) {
                    ID2D1GeometrySink* k = nullptr;
                    if (SUCCEEDED(g->Open(&k))) {
                        k->BeginFigure(D2D1::Point2F(r.left + 23, y + 3), D2D1_FIGURE_BEGIN_FILLED);
                        k->AddLine(D2D1::Point2F(r.left + 28, y + 13));
                        k->AddLine(D2D1::Point2F(r.left + 18, y + 13));
                        k->EndFigure(D2D1_FIGURE_END_CLOSED);
                        k->Close(); k->Release();
                        rt->FillGeometry(g, br);
                    }
                    g->Release();
                }
            } else rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(r.left + 23, y + 8), 4, 4), br);
            br->SetColor(rgb(l.dot == Dot::Grey ? TEXT2 : TEXT));
            fStatus->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
            rt->DrawTextLayout(D2D1::Point2F(r.left + 38, y), tl, br);
            y += m.height + 12;
            tl->Release();
        }
        text(L"Click anywhere to close", fSub, D2D1::RectF(r.left + 18, r.bottom - 28, r.right - 18, r.bottom - 8), rgb(TEXT3), DWRITE_TEXT_ALIGNMENT_CENTER);
    }

    // open dropdown list on top of everything
    if (open >= 0) {
        const Wd& w = W[open];
        fill(pop, 8, rgb(POPUP));
        stroke(pop, 8, rgb(POPUP_LINE));
        for (size_t i = 0; i < w.items.size(); i++) {
            D2D1_RECT_F it = D2D1::RectF(pop.left + 4, pop.top + 4 + 30.0f * i, pop.right - 4, pop.top + 34 + 30.0f * i);
            if ((int)i == popHot) fill(it, 6, rgb(POPUP_HOT));
            text(w.items[i], fSmall, D2D1::RectF(it.left + 8, it.top, it.right - 8, it.bottom), rgb((int)i == w.sel ? ACCENT : TEXT));
        }
    }

    if (rt->EndDraw() == D2DERR_RECREATE_TARGET) {
        if (artBmp) { artBmp->Release(); artBmp = nullptr; }
        br->Release(); br = nullptr; rt->Release(); rt = nullptr;
    }
}

void invalidate() { InvalidateRect(wnd, nullptr, FALSE); }

// ---------------- animation ----------------

void startAnim() {
    if (animating) return;
    animating = true;
    lastTick = GetTickCount();
    SetTimer(wnd, ANIM_TIMER, 15, nullptr);
}

bool step(float& v, float target, float speed) {
    if (std::fabs(v - target) < 0.001f) { v = target; return false; }
    v += (target - v) * std::min(1.0f, speed);
    if (std::fabs(v - target) < 0.01f) v = target;
    return true;
}

void animate() {
    DWORD now = GetTickCount();
    float dt = (now - lastTick) / 1000.0f; lastTick = now;
    float k = std::min(1.0f, dt * 16.0f);                       // ~120 ms ease
    bool more = false;
    for (size_t i = 0; i < W.size(); i++) {
        Wd& w = W[i];
        more |= step(w.t, w.on ? 1.0f : 0.0f, k);
        bool h = (int)i == hot && open < 0;
        more |= step(w.hover, (h && (hotPart == 0 || w.kind == K::Slider)) || dragging == (int)i ? 1.0f : 0.0f, k);
        more |= step(w.btnHover, h && hotPart == 1 ? 1.0f : 0.0f, k);
        more |= step(w.btn2Hover, h && hotPart == 2 ? 1.0f : 0.0f, k);
    }
    for (size_t i = 0; i < tabHover.size(); i++) more |= step(tabHover[i], (int)i == hotTab ? 1.0f : 0.0f, k);
    invalidate();
    if (!more) { KillTimer(wnd, ANIM_TIMER); animating = false; }
}

// ---------------- input ----------------

bool in(const D2D1_RECT_F& r, float x, float y) { return x >= r.left && x < r.right && y >= r.top && y < r.bottom; }

void hitTest(float x, float y, int& idx, int& part, int& tabIdx) {
    idx = -1; part = 0; tabIdx = -1;
    for (size_t i = 0; i < tabRects.size(); i++) if (in(tabRects[i], x, y)) { tabIdx = (int)i; return; }
    for (size_t i = 0; i < W.size(); i++) {
        const Wd& w = W[i];
        if (!visible(w) || !w.enabled) continue;
        switch (w.kind) {
        case K::Toggle: case K::Primary: case K::Secondary:
            if (in(w.r, x, y)) { idx = (int)i; return; }
            break;
        case K::Themes:
            for (int k = 0; k < THEME_COUNT; k++) if (in(themeCardRect(w, k), x, y)) { idx = (int)i; part = k; return; }
            break;
        case K::Buttons:
            if (in(w.btn, x, y)) { idx = (int)i; part = 1; return; }
            if (in(w.btn2, x, y)) { idx = (int)i; part = 2; return; }
            break;
        case K::Segment:
            if (in(w.box, x, y) && !w.items.empty()) {
                idx = (int)i;
                part = std::clamp(int((x - w.box.left) / ((w.box.right - w.box.left) / w.items.size())), 0, (int)w.items.size() - 1);
                return;
            }
            break;
        case K::Slider:
            if (in(D2D1::RectF(w.box.left - 6, w.r.top, w.box.right + 6, w.r.bottom), x, y)) { idx = (int)i; return; }
            break;
        case K::Dropdown:
            if (in(w.box, x, y)) { idx = (int)i; return; }
            if (w.btnId && in(w.btn, x, y)) { idx = (int)i; part = 1; return; }
            break;
        default: break;
        }
    }
}

void sliderTo(Wd& w, float x) {
    float a = w.box.left + 7, b = w.box.right - 7;
    float f = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    int v = w.lo + (int)std::lround(f * (w.hi - w.lo));
    if (v != w.val) { w.val = v; if (handler) handler(w.id, Ev::Changed); invalidate(); }
}

void openList(int i) {
    Wd& w = W[i];
    open = i; popHot = w.sel;
    float h = 8 + 30.0f * w.items.size();
    float top = w.box.bottom + 4;
    if (top + h > height - 8) top = std::max(8.0f, w.box.top - 4 - h);
    pop = D2D1::RectF(w.box.left, top, w.box.right, top + h);
}

void mouseMove(float x, float y) {
    if (!reportLines.empty()) { if (hot >= 0 || hotTab >= 0) { hot = hotTab = -1; startAnim(); } return; }
    if (dragging >= 0) { sliderTo(W[dragging], x); return; }
    if (open >= 0) {
        int ph = in(pop, x, y) ? std::clamp(int((y - pop.top - 4) / 30), 0, (int)W[open].items.size() - 1) : -1;
        if (ph != popHot) { popHot = ph; invalidate(); }
        return;
    }
    int i, p, t;
    hitTest(x, y, i, p, t);
    if (i != hot || p != hotPart || t != hotTab) { hot = i; hotPart = p; hotTab = t; startAnim(); }
    TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, wnd, 0 };
    TrackMouseEvent(&tme);
}

void mouseDown(float x, float y) {
    if (!reportLines.empty()) { reportLines.clear(); invalidate(); return; }
    if (open >= 0) {
        Wd& w = W[open];
        if (in(pop, x, y)) {
            int s = std::clamp(int((y - pop.top - 4) / 30), 0, (int)w.items.size() - 1);
            open = -1;
            if (s != w.sel) { w.sel = s; if (handler) handler(w.id, Ev::Changed); }
        } else open = -1;
        invalidate();
        return;
    }
    int i, p, t;
    hitTest(x, y, i, p, t);
    if (t >= 0) { if (t != curTab) { curTab = t; hot = -1; layout(); invalidate(); } return; }
    if (i < 0) return;
    Wd& w = W[i];
    switch (w.kind) {
    case K::Toggle:
        w.on = !w.on; startAnim();
        if (handler) handler(w.id, Ev::Changed);
        break;
    case K::Segment:
        if (p != w.sel) { w.sel = p; invalidate(); if (handler) handler(w.id, Ev::Changed); }
        break;
    case K::Slider:
        dragging = i; SetCapture(wnd); sliderTo(w, x); startAnim();
        break;
    case K::Dropdown:
        if (p == 1) { pressed = i; pressedPart = 1; SetCapture(wnd); }
        else { openList(i); invalidate(); }
        break;
    case K::Primary: case K::Secondary:
        pressed = i; pressedPart = 0; SetCapture(wnd);
        break;
    case K::Buttons:
        if (p) { pressed = i; pressedPart = p; SetCapture(wnd); }
        break;
    case K::Themes:
        if (p != w.sel) { w.sel = p; invalidate(); if (handler) handler(w.id, Ev::Changed); }
        break;
    default: break;
    }
}

void mouseUp(float x, float y) {
    if (dragging >= 0) {
        int d = dragging; dragging = -1; ReleaseCapture();
        if (handler) handler(W[d].id, Ev::Committed);
        startAnim();
        return;
    }
    if (pressed >= 0) {
        int pi = pressed, pp = pressedPart; pressed = -1; ReleaseCapture();
        int i, p, t;
        hitTest(x, y, i, p, t);
        if (i == pi && p == pp && handler) handler(pp == 1 ? W[pi].btnId : pp == 2 ? W[pi].btn2Id : W[pi].id, Ev::Clicked);
    }
}

void createTarget() {
    if (rt) return;
    RECT rc; GetClientRect(wnd, &rc);
    D2D1_RENDER_TARGET_PROPERTIES p = D2D1::RenderTargetProperties();
    p.dpiX = p.dpiY = (float)dpi;
    fac->CreateHwndRenderTarget(p, D2D1::HwndRenderTargetProperties(wnd, D2D1::SizeU(rc.right, rc.bottom)), &rt);
    if (rt) { rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE); rt->CreateSolidColorBrush(rgb(TEXT), &br); }
}

void sizeWindow() {
    RECT r{ 0, 0, MulDiv((int)WIDTH, dpi, 96), MulDiv((int)std::ceil(height), dpi, 96) };
    DWORD style = (DWORD)GetWindowLongPtrW(wnd, GWL_STYLE);
    AdjustWindowRectExForDpi(&r, style, FALSE, 0, dpi);
    SetWindowPos(wnd, nullptr, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}

} // namespace

// ---------------- declaring widgets ----------------

void tabs(const std::vector<std::wstring>& names) { TABS = names; }
void updateTitleBar() {
    if (!wnd) return;
    BOOL dark = lightTheme ? FALSE : TRUE;                       // title bar matching the window
    DwmSetWindowAttribute(wnd, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &dark, sizeof(dark));
    COLORREF cap = RGB((BG >> 16) & 0xff, (BG >> 8) & 0xff, BG & 0xff);
    DwmSetWindowAttribute(wnd, 35 /*DWMWA_CAPTION_COLOR*/, &cap, sizeof(cap));
}

void setTheme(const std::wstring& name) {
    int idx = 0;
    for (int i = 0; i < THEME_COUNT; i++) if (name == THEMES[i].id) idx = i;
    applyTheme(idx);
    for (auto& w : W) if (w.kind == K::Themes) w.sel = idx;
    if (wnd) { updateTitleBar(); InvalidateRect(wnd, nullptr, FALSE); }
}

std::wstring themeId(int index) { return index >= 0 && index < THEME_COUNT ? THEMES[index].id : THEMES[0].id; }
std::wstring themeName(int index) { return index >= 0 && index < THEME_COUNT ? THEMES[index].name : THEMES[0].name; }
bool setArt(const std::wstring& path) { bool ok = decodeArt(path); if (wnd) InvalidateRect(wnd, nullptr, FALSE); return ok; }
void buttonRow(int id, unsigned t, const std::wstring& label, int b1, const std::wstring& t1, int b2, const std::wstring& t2) {
    Wd w; w.id = id; w.kind = K::Buttons; w.mask = t; w.label = label; w.btnId = b1; w.btnText = t1; w.btn2Id = b2; w.btn2Text = t2; W.push_back(w);
}
void themePicker(int id, unsigned t) { Wd w; w.id = id; w.kind = K::Themes; w.mask = t; w.sel = curTheme < 0 ? 0 : curTheme; W.push_back(w); }

void toggle(int id, unsigned t, const std::wstring& label, const std::wstring& sub, bool indent) {
    Wd w; w.id = id; w.kind = K::Toggle; w.mask = t; w.label = label; w.sub = sub; w.indent = indent; W.push_back(w);
}
void segment(int id, unsigned t, const std::vector<std::wstring>& items, bool indent) {
    Wd w; w.id = id; w.kind = K::Segment; w.mask = t; w.items = items; w.indent = indent; W.push_back(w);
}
void slider(int id, unsigned t, const std::wstring& label, int lo, int hi, int val, bool indent) {
    Wd w; w.id = id; w.kind = K::Slider; w.mask = t; w.label = label; w.lo = lo; w.hi = hi; w.val = val; w.indent = indent; W.push_back(w);
}
void dropdown(int id, unsigned t, const std::wstring& label, const std::vector<std::wstring>& items, int s,
              int buttonId, const std::wstring& buttonText) {
    Wd w; w.id = id; w.kind = K::Dropdown; w.mask = t; w.label = label; w.items = items; w.sel = s;
    w.btnId = buttonId; w.btnText = buttonText; W.push_back(w);
}
void caption(unsigned t, const std::wstring& s) { Wd w; w.kind = K::Caption; w.mask = t; w.label = s; W.push_back(w); }
void footer(int primaryId, const std::wstring& primary, int secondaryId, const std::wstring& secondary) {
    Wd a; a.id = primaryId; a.kind = K::Primary; a.mask = ALL; a.label = primary; W.push_back(a);
    Wd b; b.id = secondaryId; b.kind = K::Secondary; b.mask = ALL; b.label = secondary; W.push_back(b);
}

bool start(HWND h, Handler hd, const std::wstring& ver) {
    wnd = h; handler = hd; version = ver;
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &fac))) return false;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(&dw)))) return false;
    fTitle = format(18, DWRITE_FONT_WEIGHT_SEMI_BOLD);
    fBody = format(13.5f, DWRITE_FONT_WEIGHT_NORMAL);
    fSub = format(11.5f, DWRITE_FONT_WEIGHT_NORMAL);
    fSmall = format(12.5f, DWRITE_FONT_WEIGHT_NORMAL);
    fBtn = format(15, DWRITE_FONT_WEIGHT_SEMI_BOLD);
    fTab = format(13, DWRITE_FONT_WEIGHT_SEMI_BOLD);
    fStatus = format(12, DWRITE_FONT_WEIGHT_NORMAL, true);
    fSerifTitle = format(21, DWRITE_FONT_WEIGHT_BOLD, false, L"Georgia");
    fSerifSub = format(12.5f, DWRITE_FONT_WEIGHT_NORMAL, false, L"Georgia", DWRITE_FONT_STYLE_ITALIC);
    fBubble = format(10.5f, DWRITE_FONT_WEIGHT_BOLD);
    if (!fTitle || !fBody || !fSub || !fSmall || !fBtn || !fTab || !fStatus) return false;

    float tallest = 0;
    for (size_t i = 0; i < TABS.size(); i++) tallest = std::max(tallest, cardHeight((int)i));
    height = CARD_TOP + tallest + 14 + FOOTER_H;
    for (auto& w : W) w.t = w.on ? 1.0f : 0.0f;

    if (curTheme < 0) applyTheme(0);
    updateTitleBar();
    dpi = GetDpiForWindow(wnd);
    if (!dpi) dpi = 96;
    sizeWindow();
    layout();
    return true;
}

bool handle(HWND h, UINT msg, WPARAM wp, LPARAM lp, LRESULT& result) {
    if (!fac) return false;
    auto dip = [](LPARAM l, float& x, float& y) {
        x = (short)LOWORD(l) * 96.0f / dpi; y = (short)HIWORD(l) * 96.0f / dpi;
    };
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps; BeginPaint(h, &ps);
        createTarget(); paint();
        EndPaint(h, &ps);
        result = 0; return true;
    }
    case WM_ERASEBKGND: result = 1; return true;
    case WM_SIZE:
        if (rt) rt->Resize(D2D1::SizeU(LOWORD(lp), HIWORD(lp)));
        invalidate();
        result = 0; return true;
    case WM_DPICHANGED: {
        dpi = HIWORD(wp);
        if (artBmp) { artBmp->Release(); artBmp = nullptr; }
        if (rt) { br->Release(); br = nullptr; rt->Release(); rt = nullptr; }
        const RECT* r = reinterpret_cast<const RECT*>(lp);
        SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        sizeWindow();
        invalidate();
        result = 0; return true;
    }
    case WM_MOUSEMOVE: { float x, y; dip(lp, x, y); mouseMove(x, y); result = 0; return true; }
    case WM_MOUSELEAVE:
        if (dragging < 0) { hot = -1; hotTab = -1; startAnim(); }
        result = 0; return true;
    case WM_LBUTTONDOWN: { float x, y; dip(lp, x, y); mouseDown(x, y); result = 0; return true; }
    case WM_LBUTTONUP: { float x, y; dip(lp, x, y); mouseUp(x, y); result = 0; return true; }
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE && !reportLines.empty()) { reportLines.clear(); invalidate(); result = 0; return true; }
        if (wp == VK_ESCAPE && open >= 0) { open = -1; invalidate(); result = 0; return true; }
        return false;
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) {
            SetCursor(LoadCursorW(nullptr, (hot >= 0 || hotTab >= 0 || open >= 0) ? IDC_HAND : IDC_ARROW));
            result = TRUE; return true;
        }
        return false;
    case WM_TIMER:
        if (wp == ANIM_TIMER) { animate(); result = 0; return true; }
        return false;
    case WM_KILLFOCUS: case WM_CANCELMODE:
        if (open >= 0) { open = -1; invalidate(); }
        return false;
    }
    return false;
}

// ---------------- state ----------------

bool checked(int id) { Wd* w = find(id); return w && w->on; }
void check(int id, bool on) { if (Wd* w = find(id)) { if (w->on != on) { w->on = on; if (wnd) startAnim(); } } }
int value(int id) { Wd* w = find(id); return w ? w->val : 0; }
void setValue(int id, int v) { if (Wd* w = find(id)) { w->val = std::clamp(v, w->lo, w->hi); if (wnd) invalidate(); } }
int sel(int id) { Wd* w = find(id); return w ? w->sel : 0; }
void setSel(int id, int s) {
    if (Wd* w = find(id)) { if (s >= 0 && s < (int)w->items.size()) w->sel = s; if (wnd) invalidate(); }
}
void enable(int id, bool on) { if (Wd* w = find(id)) { if (w->enabled != on) { w->enabled = on; if (wnd) invalidate(); } } }
void setValueText(int id, const std::wstring& s) { if (Wd* w = find(id)) { w->valueText = s; if (wnd) invalidate(); } }
void setLabel(int id, const std::wstring& s) {
    if (Wd* w = find(id)) { if (w->btnId == id) w->btnText = s; else w->label = s; if (wnd) invalidate(); }
}
void showReport(const std::wstring& title, const std::vector<ReportLine>& lines) {
    reportTitle = title; reportLines = lines; open = -1;
    if (wnd) invalidate();
}
void setStatus(const std::wstring& s, Dot d) {
    statusText = s; statusDot = d;
    if (wnd) { invalidate(); UpdateWindow(wnd); }
}
const std::wstring& status() { return statusText; }

} // namespace ui
