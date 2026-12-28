#pragma once
// OldFeel client look: a custom-drawn dark UI (Direct2D + DirectWrite). The window is one surface;
// widgets are rows in a card per tab, with a fixed footer (Play / Inject / status).
#include <windows.h>
#include <string>
#include <vector>

namespace ui {

enum class Ev { Changed, Committed, Clicked };   // Committed = slider released
using Handler = void (*)(int id, Ev ev);
enum class Dot { None, Grey, Green, Amber };

constexpr unsigned ALL = 0xFFFFFFFFu;
constexpr unsigned tab(int i) { return 1u << i; }

void tabs(const std::vector<std::wstring>& names);
void setTheme(const std::wstring& name);   // "dark" (default), "bunny", "fyodor"; works before and after start
void themePicker(int id, unsigned tabs);     // preview cards of every theme; Changed when one is picked
std::wstring themeId(int index);
std::wstring themeName(int index);
bool setArt(const std::wstring& path);       // background art behind the panels; "" = none; false if it can't be read
void buttonRow(int id, unsigned tabs, const std::wstring& label, int button1, const std::wstring& text1,
               int button2, const std::wstring& text2);   // label + small text (setValueText) + two buttons
void toggle(int id, unsigned tabs, const std::wstring& label, const std::wstring& sub = L"", bool indent = false);
void segment(int id, unsigned tabs, const std::vector<std::wstring>& items, bool indent = true);
void slider(int id, unsigned tabs, const std::wstring& label, int lo, int hi, int val, bool indent = false);
void dropdown(int id, unsigned tabs, const std::wstring& label, const std::vector<std::wstring>& items, int sel,
              int buttonId = 0, const std::wstring& buttonText = L"");
void caption(unsigned tabs, const std::wstring& text);
void footer(int primaryId, const std::wstring& primary, int secondaryId, const std::wstring& secondary);

// call after the widgets are declared: sizes the window for its monitor's DPI and starts drawing
bool start(HWND wnd, Handler h, const std::wstring& version);
// returns true when the message was handled
bool handle(HWND wnd, UINT msg, WPARAM wp, LPARAM lp, LRESULT& result);

bool checked(int id);
void check(int id, bool on);
int value(int id);
void setValue(int id, int v);
int sel(int id);
void setSel(int id, int s);
void enable(int id, bool on);
void setValueText(int id, const std::wstring& s);
void setLabel(int id, const std::wstring& s);
void setStatus(const std::wstring& s, Dot d = Dot::None);
const std::wstring& status();

// Results over the card until the next click: Green = fine, Amber = worth fixing, Grey = just information.
struct ReportLine { Dot dot; std::wstring text; };
void showReport(const std::wstring& title, const std::vector<ReportLine>& lines);

} // namespace ui
