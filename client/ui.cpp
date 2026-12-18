// Custom-drawn dark UI for the OldFeel client (style A: modern dark, emerald accent).
// Everything is laid out in DIPs and drawn with Direct2D at the window's DPI.
#include "ui.h"
#include <d2d1.h>
#include <dwrite.h>
#include <dwmapi.h>
#include <algorithm>
#include <cmath>

#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "dwmapi.lib")

namespace ui {
namespace {

// ---------------- palette (DIPs, colours) ----------------
D2D1_COLOR_F rgb(unsigned c, float a = 1) { return D2D1::ColorF(c, a); }
const unsigned BG = 0x16181d, CARD = 0x1e2128, ROW_HOVER = 0x252932, LINE = 0x2a2e37, FIELD = 0x15171c,
               FIELD_LINE = 0x343a45, TEXT = 0xe8eaed, TEXT2 = 0x8b929b, TEXT3 = 0x5f6670, ACCENT = 0x3fbf6f,
               ACCENT_HOVER = 0x52cc80, ON_ACCENT = 0x0d2a17, TRACK = 0x3a3f49, BTN = 0x2a2f38, BTN_HOVER = 0x343a45,
               POPUP = 0x232731, AMBER = 0xe0a63a;

D2D1_COLOR_F mix(unsigned a, unsigned b, float t) {
    D2D1_COLOR_F x = rgb(a), y = rgb(b);
    return D2D1::ColorF(x.r + (y.r - x.r) * t, x.g + (y.g - x.g) * t, x.b + (y.b - x.b) * t, 1.0f);
}

enum class K { Toggle, Segment, Slider, Dropdown, Caption, Primary, Secondary };

struct Wd {
    int id = 0;
    K kind = K::Toggle;
    unsigned mask = 0;
    bool indent = false;
    std::wstring label, sub, valueText;
    std::vector<std::wstring> items;
    int lo = 0, hi = 0, val = 0, sel = 0;
    bool on = false, enabled = true;
    int btnId = 0;
    std::wstring btnText;
    D2D1_RECT_F r{}, box{}, btn{};      // row, control (switch / track / field / segment), row button
    float t = 0, hover = 0, btnHover = 0;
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
IDWriteTextFormat *fTitle = nullptr, *fBody = nullptr, *fSub = nullptr, *fSmall = nullptr, *fBtn = nullptr, *fTab = nullptr, *fStatus = nullptr;
UINT dpi = 96;

constexpr float WIDTH = 480, PAD = 16, CARD_TOP = 108, FOOTER_H = 132;
float height = 640;

std::wstring statusText;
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
    for (auto& w : W) if (w.id == id || (w.btnId && w.btnId == id)) return &w;
    return nullptr;
}

float rowHeight(const Wd& w) {
    switch (w.kind) {
    case K::Toggle: return w.sub.empty() ? 40.0f : 50.0f;
    case K::Segment: return 40;
    case K::Slider: return 42;
    case K::Dropdown: return 46;
    case K::Caption: return 30;
    default: return 0;
    }
}

float cardHeight(int t) {
    float h = 8;
    for (const auto& w : W) if (w.kind != K::Primary && w.kind != K::Secondary && (w.mask & tab(t))) h += rowHeight(w);
    return h + 8;
}

// ---------------- text ----------------

IDWriteTextFormat* format(float size, DWRITE_FONT_WEIGHT weight, bool wrap = false) {
    IDWriteTextFormat* f = nullptr;
    dw->CreateTextFormat(L"Segoe UI", nullptr, weight, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"en-us", &f);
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
    float x = PAD;
    for (const auto& t : TABS) {
        float w = textWidth(t, fTab) + 26;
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
        case K::Slider: w.box = D2D1::RectF(left + 126, cy - 10, right - 64, cy + 10); break;
        case K::Dropdown: {
            float boxRight = w.btnId ? right - 128 : right;
            w.box = D2D1::RectF(left + 126, cy - 16, boxRight, cy + 16);
            if (w.btnId) w.btn = D2D1::RectF(right - 120, cy - 16, right, cy + 16);
            break;
        }
        default: w.box = w.r;
        }
        y += h;
    }
}

// ---------------- drawing ----------------

void drawSwitch(const Wd& w) {
    D2D1_RECT_F b = w.box;
    fill(b, 11, faded(mix(TRACK, ACCENT, w.t), w.enabled));
    float r = 8, cx = b.left + 11 + (b.right - b.left - 22) * w.t, cy = (b.top + b.bottom) / 2;
    br->SetColor(faded(rgb(w.t > 0.5f ? 0xffffff : 0xdfe2e6), w.enabled));
    rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), r, r), br);
}

void drawChevron(float cx, float cy, D2D1_COLOR_F c, bool up) {
    br->SetColor(c);
    float d = up ? -1.0f : 1.0f;
    rt->DrawLine(D2D1::Point2F(cx - 4, cy - 2 * d), D2D1::Point2F(cx, cy + 2 * d), br, 1.6f);
    rt->DrawLine(D2D1::Point2F(cx, cy + 2 * d), D2D1::Point2F(cx + 4, cy - 2 * d), br, 1.6f);
}

void drawButton(const D2D1_RECT_F& r, const std::wstring& s, bool primary, float hov, bool enabled, IDWriteTextFormat* f) {
    D2D1_COLOR_F c = primary ? mix(ACCENT, ACCENT_HOVER, hov) : mix(BTN, BTN_HOVER, hov);
    fill(r, 8, faded(c, enabled));
    text(s, f, r, faded(rgb(primary ? ON_ACCENT : TEXT), enabled), DWRITE_TEXT_ALIGNMENT_CENTER);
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
            if (selNow) fill(s, 6, faded(rgb(0x2c313b), w.enabled));
            else if (hot >= 0 && &W[hot] == &w && hotPart == (int)i && w.enabled) fill(s, 6, rgb(0x1f232b));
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
        br->SetColor(faded(rgb(0xffffff), w.enabled));
        float kr = 7 + 1.5f * w.hover;
        rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(kx, cy), kr, kr), br);
        text(w.valueText, fSmall, D2D1::RectF(w.box.right + 4, w.r.top, w.r.right - 14, w.r.bottom), faded(rgb(TEXT2), w.enabled),
             DWRITE_TEXT_ALIGNMENT_TRAILING);
        break;
    }
    case K::Dropdown: {
        text(w.label, fBody, D2D1::RectF(left, w.r.top, w.box.left - 8, w.r.bottom), faded(rgb(TEXT), w.enabled));
        bool isOpen = open >= 0 && &W[open] == &w;
        fill(w.box, 7, faded(rgb(FIELD), w.enabled));
        stroke(w.box, 7, faded(isOpen ? rgb(ACCENT) : mix(FIELD_LINE, 0x4a5160, w.hover), w.enabled));
        std::wstring cur = w.sel >= 0 && w.sel < (int)w.items.size() ? w.items[w.sel] : L"";
        text(cur, fSmall, D2D1::RectF(w.box.left + 10, w.box.top, w.box.right - 26, w.box.bottom), faded(rgb(TEXT), w.enabled));
        drawChevron(w.box.right - 14, (w.box.top + w.box.bottom) / 2, faded(rgb(TEXT2), w.enabled), isOpen);
        if (w.btnId) drawButton(w.btn, w.btnText, false, w.btnHover, w.enabled, fSmall);
        break;
    }
    case K::Caption:
        text(w.label, fSub, D2D1::RectF(left, w.r.top + 4, w.r.right - 14, w.r.bottom), rgb(TEXT3));
        break;
    default: break;
    }
    if (!lastInCard && !nextIndented && w.kind != K::Caption) {
        br->SetColor(rgb(LINE));
        rt->DrawLine(D2D1::Point2F(w.r.left + 14, w.r.bottom), D2D1::Point2F(w.r.right - 14, w.r.bottom), br, 1);
    }
}

void drawLogo(float x, float y) {
    fill(D2D1::RectF(x, y, x + 30, y + 30), 7, rgb(ACCENT));                   // grass block, front view
    br->SetColor(rgb(0x8a5a35));
    rt->FillRectangle(D2D1::RectF(x + 3, y + 12, x + 27, y + 27), br);
    br->SetColor(rgb(0x6e4729));
    rt->FillRectangle(D2D1::RectF(x + 9, y + 18, x + 13, y + 22), br);
    rt->FillRectangle(D2D1::RectF(x + 18, y + 21, x + 22, y + 25), br);
    br->SetColor(rgb(ACCENT));
    rt->FillRectangle(D2D1::RectF(x + 3, y + 12, x + 7, y + 16), br);
    rt->FillRectangle(D2D1::RectF(x + 15, y + 12, x + 19, y + 15), br);
}

void paint() {
    if (!rt) return;
    rt->BeginDraw();
    rt->Clear(rgb(BG));

    drawLogo(PAD, 16);
    text(L"OldFeel", fTitle, D2D1::RectF(PAD + 42, 12, 300, 34), rgb(TEXT));
    text(L"1.16 / 1.18 feel for Bedrock", fSub, D2D1::RectF(PAD + 42, 32, 300, 50), rgb(TEXT2));
    text(version, fSub, D2D1::RectF(WIDTH - 120, 14, WIDTH - PAD, 32), rgb(TEXT3), DWRITE_TEXT_ALIGNMENT_TRAILING);

    for (size_t i = 0; i < TABS.size(); i++) {
        bool sel = (int)i == curTab;
        if (sel) fill(tabRects[i], 8, rgb(0x252932));
        else if (tabHover[i] > 0.01f) { D2D1_COLOR_F c = rgb(0x1e2128); c.a = tabHover[i]; fill(tabRects[i], 8, c); }
        text(TABS[i], fTab, tabRects[i], sel ? rgb(TEXT) : mix(TEXT2, TEXT, tabHover[i] * 0.6f), DWRITE_TEXT_ALIGNMENT_CENTER);
    }

    fill(D2D1::RectF(PAD, CARD_TOP, WIDTH - PAD, CARD_TOP + cardHeight(curTab)), 12, rgb(CARD));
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

    // open dropdown list on top of everything
    if (open >= 0) {
        const Wd& w = W[open];
        fill(pop, 8, rgb(POPUP));
        stroke(pop, 8, rgb(0x3a3f49));
        for (size_t i = 0; i < w.items.size(); i++) {
            D2D1_RECT_F it = D2D1::RectF(pop.left + 4, pop.top + 4 + 30.0f * i, pop.right - 4, pop.top + 34 + 30.0f * i);
            if ((int)i == popHot) fill(it, 6, rgb(0x2c313b));
            text(w.items[i], fSmall, D2D1::RectF(it.left + 8, it.top, it.right - 8, it.bottom), rgb((int)i == w.sel ? ACCENT : TEXT));
        }
    }

    if (rt->EndDraw() == D2DERR_RECREATE_TARGET) { br->Release(); br = nullptr; rt->Release(); rt = nullptr; }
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
        if (i == pi && p == pp && handler) handler(pp == 1 ? W[pi].btnId : W[pi].id, Ev::Clicked);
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
    if (!fTitle || !fBody || !fSub || !fSmall || !fBtn || !fTab || !fStatus) return false;

    float tallest = 0;
    for (size_t i = 0; i < TABS.size(); i++) tallest = std::max(tallest, cardHeight((int)i));
    height = CARD_TOP + tallest + 14 + FOOTER_H;
    for (auto& w : W) w.t = w.on ? 1.0f : 0.0f;

    BOOL dark = TRUE;                                            // dark title bar matching the window
    DwmSetWindowAttribute(wnd, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &dark, sizeof(dark));
    COLORREF cap = RGB(0x16, 0x18, 0x1d);
    DwmSetWindowAttribute(wnd, 35 /*DWMWA_CAPTION_COLOR*/, &cap, sizeof(cap));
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
void setStatus(const std::wstring& s, Dot d) {
    statusText = s; statusDot = d;
    if (wnd) { invalidate(); UpdateWindow(wnd); }
}
const std::wstring& status() { return statusText; }

} // namespace ui
