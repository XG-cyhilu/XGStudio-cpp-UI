// Copyright 2026 XGstudio
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.
//
// SPDX-License-Identifier: Apache-2.0

// Fluent 2 补充控件：TextArea / Menu / CommandBar / NavigationView / Table /
// Expander / SettingsCard / Image / Avatar / RichText，以及单选、切换、超链接、分裂按钮。
#include "vcui/Controls.h"
#include "vcui/Surface.h"
#include "vcui/VirtualList.h"

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <imm.h>
#include <map>
#include <mutex>
#include <thread>
#include <wincodec.h>

#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "imm32.lib")

namespace vcui {

namespace {

constexpr float kEase = 14.f;

float Ease(float& a, float target, float dt, float speed = kEase) {
    float k = 1.f - std::exp(-dt * speed);
    if (std::fabs(target - a) < .002f && std::fabs(target - a) < .002f + 1e-6f) {
        a = target;
        return 0.f;
    }
    float old = a;
    a += (target - a) * k;
    return std::fabs(a - old);
}

bool Down(int vk) { return (GetKeyState(vk) & 0x8000) != 0; }

void SetClipText(HWND hwnd, const std::wstring& s) {
    if (!OpenClipboard(hwnd)) return;
    EmptyClipboard();
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, (s.size() + 1) * sizeof(wchar_t));
    if (h) {
        wchar_t* p = (wchar_t*)GlobalLock(h);
        if (p) {
            memcpy(p, s.c_str(), (s.size() + 1) * sizeof(wchar_t));
            GlobalUnlock(h);
            SetClipboardData(CF_UNICODETEXT, h);
        } else {
            GlobalFree(h);
        }
    }
    CloseClipboard();
}

std::wstring GetClipText(HWND hwnd) {
    std::wstring out;
    if (!OpenClipboard(hwnd)) return out;
    if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) {
        if (const wchar_t* p = (const wchar_t*)GlobalLock(h)) {
            out.assign(p);
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
    return out;
}

bool IsWord(wchar_t c) {
    return (c >= L'0' && c <= L'9') || (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') ||
           c == L'_' || c >= 0x80;
}

std::wstring Lower(std::wstring s) {
    for (auto& c : s) c = (wchar_t)towlower(c);
    return s;
}

} // namespace

// ============================================================ TextArea

TextArea::TextArea() {
    H = 120.f;
    Interactive = true;
    FocusRing = false;
    Clip = true;
}

TextArea::TextArea(std::wstring placeholder) : TextArea() {
    Placeholder = std::move(placeholder);
}

D2D1_SIZE_F TextArea::Desired(float availW, float /*availH*/) {
    return D2D1::SizeF(W > 0 ? W : std::max(40.f, availW), H > 0 ? H : MinHeight);
}

float TextArea::ViewH() const {
    return (fr_.bottom - fr_.top) - Padding * 2.f;
}

float TextArea::ContentH() const {
    if (!GFX) return 0.f;
    IDWriteTextLayout* lay = Lay(std::max(20.f, (fr_.right - fr_.left) - Padding * 2.f));
    if (!lay) return 0.f;
    DWRITE_TEXT_METRICS m{};
    lay->GetMetrics(&m);
    return m.height;
}

IDWriteTextLayout* TextArea::Lay(float width) const {
    if (!GFX) return nullptr;
    std::wstring s = Text.empty() ? L" " : Text;
    // 末尾补一个空格，DWrite 才会把结尾换行也算进高度
    if (!Text.empty() && (Text.back() == L'\n' || Text.back() == L'\r')) s.push_back(L' ');
    return GFX->Layout(s, FontSize, Weight, GFX->family.c_str(), HAlign::Left, VAlign::Top,
                       std::max(20.f, width), 8192.f, true);
}

void TextArea::ClampCaret() {
    int n = (int)Text.size();
    Caret = Caret < 0 ? 0 : (Caret > n ? n : Caret);
    SelAnchor = SelAnchor < 0 ? 0 : (SelAnchor > n ? n : SelAnchor);
}

void TextArea::DelSelection() {
    int lo = SelLo(), hi = SelHi();
    if (lo == hi) return;
    Text.erase((size_t)lo, (size_t)(hi - lo));
    Caret = SelAnchor = lo;
    if (Changed) Changed(Text);
}

void TextArea::PushUndo(bool typing) {
    unsigned long long now = GetTickCount64();
    bool merge = typing && lastEditTyping_ && (now - lastEditMs_ < 700) && !undoStack_.empty();
    if (!merge) {
        undoStack_.push_back(Text);
        if (undoStack_.size() > 64) undoStack_.erase(undoStack_.begin());
    }
    redoStack_.clear();
    lastEditMs_ = now;
    lastEditTyping_ = typing;
}

void TextArea::Undo() {
    if (undoStack_.empty()) return;
    redoStack_.push_back(Text);
    Text = undoStack_.back();
    undoStack_.pop_back();
    Caret = SelAnchor = (int)Text.size();
    lastEditTyping_ = false;
    if (Changed) Changed(Text);
}

void TextArea::Redo() {
    if (redoStack_.empty()) return;
    undoStack_.push_back(Text);
    Text = redoStack_.back();
    redoStack_.pop_back();
    Caret = SelAnchor = (int)Text.size();
    lastEditTyping_ = false;
    if (Changed) Changed(Text);
}

bool TextArea::IsWordChar(wchar_t c) { return IsWord(c); }

int TextArea::WordLeft(int pos) const {
    int i = std::min(pos, (int)Text.size());
    while (i > 0 && !IsWord(Text[(size_t)i - 1])) --i;
    while (i > 0 && IsWord(Text[(size_t)i - 1])) --i;
    return i;
}

int TextArea::WordRight(int pos) const {
    int i = std::max(0, pos), n = (int)Text.size();
    while (i < n && !IsWord(Text[(size_t)i])) ++i;
    while (i < n && IsWord(Text[(size_t)i])) ++i;
    return i;
}

int TextArea::PosFromPoint(float x, float y) const {
    if (!GFX) return 0;
    float w = std::max(20.f, (fr_.right - fr_.left) - Padding * 2.f);
    IDWriteTextLayout* lay = Lay(w);
    if (!lay) return 0;
    float lx = x - (fr_.left + Padding);
    float ly = y - (fr_.top + Padding) + scroll_;
    BOOL trailing = FALSE, inside = FALSE;
    DWRITE_HIT_TEST_METRICS m{};
    lay->HitTestPoint(lx, ly, &trailing, &inside, &m);
    int pos = (int)m.textPosition + (trailing ? 1 : 0);
    if (pos < 0) pos = 0;
    if (pos > (int)Text.size()) pos = (int)Text.size();
    return pos;
}

void TextArea::MoveLine(int dir, bool extend) {
    if (!GFX) return;
    float w = std::max(20.f, (fr_.right - fr_.left) - Padding * 2.f);
    IDWriteTextLayout* lay = Lay(w);
    if (!lay) return;
    DWRITE_HIT_TEST_METRICS hm{};
    float cx0 = 0.f, cy0 = 0.f;
    lay->HitTestTextPosition((UINT)Caret, FALSE, &cx0, &cy0, &hm);
    float x = cx0, y = cy0, ch = hm.height;
    if (ch <= 0.f) ch = LineH(FontSize);
    BOOL trailing = FALSE, inside = FALSE;
    DWRITE_HIT_TEST_METRICS m{};
    lay->HitTestPoint(x, y + (dir > 0 ? ch + 1.f : -1.f), &trailing, &inside, &m);
    int pos = (int)m.textPosition + (trailing ? 1 : 0);
    pos = std::max(0, std::min(pos, (int)Text.size()));
    Caret = pos;
    if (!extend) SelAnchor = Caret;
    EnsureCaretVisible();
}

void TextArea::LineEdge(bool end, bool extend) {
    if (!GFX) return;
    float w = std::max(20.f, (fr_.right - fr_.left) - Padding * 2.f);
    IDWriteTextLayout* lay = Lay(w);
    if (!lay) return;
    UINT n = 0;
    lay->GetLineMetrics(nullptr, 0, &n);
    std::vector<DWRITE_LINE_METRICS> lines(n);
    lay->GetLineMetrics(lines.data(), n, &n);
    int start = 0, total = (int)Text.size();
    for (UINT i = 0; i < n; ++i) {
        int len = (int)lines[i].length;
        if (Caret <= start + len || i + 1 == n) {
            Caret = end ? std::min(start + len, total) : start;
            if (end && Caret > start && Text[(size_t)Caret - 1] == L'\n') --Caret;
            break;
        }
        start += len;
    }
    if (!extend) SelAnchor = Caret;
    EnsureCaretVisible();
}

void TextArea::EnsureCaretVisible() {
    if (!GFX) return;
    float w = std::max(20.f, (fr_.right - fr_.left) - Padding * 2.f);
    IDWriteTextLayout* lay = Lay(w);
    if (!lay) return;
    DWRITE_HIT_TEST_METRICS hm{};
    float cx0 = 0.f, cy0 = 0.f;
    lay->HitTestTextPosition((UINT)Caret, FALSE, &cx0, &cy0, &hm);
    float x = cx0, y = cy0, ch = hm.height;
    if (ch <= 0.f) ch = LineH(FontSize);
    float view = ViewH();
    if (y + ch > scroll_ + view) scroll_ = y + ch - view;
    if (y < scroll_) scroll_ = y;
    float maxS = std::max(0.f, ContentH() + Padding * 2.f - (fr_.bottom - fr_.top));
    if (scroll_ < 0) scroll_ = 0;
    if (scroll_ > maxS) scroll_ = maxS;
    targetScroll_ = scroll_;
}

void TextArea::Paint(PaintCtx& ctx) {
    if (!Visible) return;
    const Tokens& t = ctx.t;
    const Metrics& m = ctx.m;
    float r = m.radiusInput;

    ctx.g.FillRect(fr_, t.kp);
    ctx.g.RoundRect(fr_, r, t.kp);
    ctx.g.StrokeRect(fr_, r, Focus ? t.accent : t.border, Focus ? 2.f : 1.f);

    float innerW = std::max(20.f, (fr_.right - fr_.left) - Padding * 2.f);
    float viewH = ViewH();
    float contentH = ContentH();
    float maxS = std::max(0.f, contentH - viewH);
    if (targetScroll_ < 0) targetScroll_ = 0;
    if (targetScroll_ > maxS) targetScroll_ = maxS;
    if (std::fabs(scroll_ - targetScroll_) > .3f && targetScroll_ <= scroll_) scroll_ = targetScroll_;
    scroll_ = std::min(scroll_, maxS);

    D2D1_RECT_F inner{ fr_.left + Padding, fr_.top + Padding, fr_.right - Padding, fr_.bottom - Padding };
    ctx.g.PushClip(inner);

    IDWriteTextLayout* lay = Lay(innerW);
    if (lay && !Text.empty()) {
        int lo = SelLo(), hi = SelHi();
        if (hi > lo) {
            DWRITE_HIT_TEST_METRICS hm[128];
            UINT got = 0;
            lay->HitTestTextRange((UINT)lo, (UINT)(hi - lo), inner.left, inner.top - scroll_,
                                  hm, 128, &got);
            for (UINT i = 0; i < got; ++i)
                ctx.g.FillRect(D2D1_RECT_F{ hm[i].left, hm[i].top, hm[i].left + hm[i].width,
                                            hm[i].top + hm[i].height },
                               A(t.accent, .28f));
        }
        ctx.g.rt->DrawTextLayout(D2D1::Point2F(inner.left, inner.top - scroll_), lay,
                                 ctx.g.Solid(ReadOnly ? t.text2 : t.wz),
                                 D2D1_DRAW_TEXT_OPTIONS_NONE);
    }

    if (Text.empty() && !Placeholder.empty()) {
        D2D1_RECT_F pr{ inner.left, inner.top - scroll_, inner.right, inner.bottom };
        ctx.g.Text(pr, Placeholder, FontSize, 400, t.text3, HAlign::Left, VAlign::Top, true);
    }

    // 光标 / 组合串
    if (Focus && lay) {
        DWRITE_HIT_TEST_METRICS hm{};
        float cx0 = 0.f, cy0 = 0.f;
    lay->HitTestTextPosition((UINT)Caret, FALSE, &cx0, &cy0, &hm);
        float cx = cx0, cy = cy0, ch = hm.height;
        if (ch <= 0.f) ch = LineH(FontSize);
        float px = inner.left + cx;
        float py = inner.top - scroll_ + cy;
        if (!comp_.empty()) {
            IDWriteTextLayout* cl = GFX->Layout(comp_, FontSize, 600, GFX->family.c_str(),
                                                HAlign::Left, VAlign::Top, innerW, 400.f, false);
            if (cl) {
                ctx.g.rt->DrawTextLayout(D2D1::Point2F(px, py), cl, ctx.g.Solid(t.wz),
                                         D2D1_DRAW_TEXT_OPTIONS_NONE);
                float wc = 0, hc = 0;
                DWRITE_TEXT_METRICS cm{};
                cl->GetMetrics(&cm);
                wc = cm.width; hc = cm.height;
                ctx.g.Line(px, py + hc, px + wc, py + hc, t.accent, 1.f);
            }
        } else if (blinkOn_) {
            ctx.g.Line(px + .5f, py, px + .5f, py + ch, t.wz, 1.f);
        }
    }
    ctx.g.PopClip();
    if (contentH > viewH + .5f) {
        float track = fr_.bottom - fr_.top - 2.f;
        float thumbH = std::max(24.f, track * viewH / (contentH + Padding * 2.f));
        float y = fr_.top + 1.f + (track - thumbH) * (maxS > 0 ? scroll_ / maxS : 0.f);
        ctx.g.RoundRect(D2D1_RECT_F{ fr_.right - 5.f, y, fr_.right - 1.f, y + thumbH }, 2.f,
                        A(t.text3, .55f));
    }
}

bool TextArea::Update(float dt) {
    bool dirty = Widget::Update(dt);
    if (Focus) {
        blinkT_ += dt;
        if (blinkT_ >= .5f) {
            blinkT_ = 0.f;
            blinkOn_ = !blinkOn_;
            dirty = true;
        }
    } else {
        blinkOn_ = true;
    }
    if (std::fabs(scroll_ - targetScroll_) > .2f) {
        float k = 1.f - std::exp(-dt * 18.f);
        scroll_ += (targetScroll_ - scroll_) * k;
        dirty = true;
    } else if (scroll_ != targetScroll_) {
        scroll_ = targetScroll_;
        dirty = true;
    }
    return dirty;
}

void TextArea::OnFocus(bool on) {
    blinkT_ = 0.f;
    blinkOn_ = true;
    if (on) {
        Caret = (int)Text.size();
        SelAnchor = Caret;
        scroll_ = targetScroll_ = 0.f;
    }
    AnimDirty = true;
}

void TextArea::OnChar(wchar_t c) {
    if (c < 32 || ReadOnly || imeActive_) return;
    PushUndo(true);
    DelSelection();
    if (MaxLength > 0 && (int)Text.size() >= MaxLength) return;
    Text.insert(Text.begin() + Caret, c);
    ++Caret;
    SelAnchor = Caret;
    blinkT_ = 0.f;
    blinkOn_ = true;
    EnsureCaretVisible();
    if (Changed) Changed(Text);
}

void TextArea::OnKeyDown(int vk) {
    bool ctrl = Down(VK_CONTROL);
    bool shift = Down(VK_SHIFT);
    ClampCaret();

    if (vk == VK_RETURN) {
        if (ReadOnly) return;
        PushUndo(true);
        DelSelection();
        Text.insert(Text.begin() + Caret, L'\n');
        ++Caret;
        SelAnchor = Caret;
        blinkT_ = 0.f;
        blinkOn_ = true;
        EnsureCaretVisible();
        if (Changed) Changed(Text);
        return;
    }

    if (ctrl) {
        switch (vk) {
        case 'A':
            SelAnchor = 0;
            Caret = (int)Text.size();
            EnsureCaretVisible();
            return;
        case 'C': {
            int lo = SelLo(), hi = SelHi();
            if (lo != hi) SetClipText(Host ? Host->Hwnd() : nullptr, Text.substr(lo, hi - lo));
            return;
        }
        case 'X': {
            int lo = SelLo(), hi = SelHi();
            if (lo == hi || ReadOnly) return;
            SetClipText(Host ? Host->Hwnd() : nullptr, Text.substr(lo, hi - lo));
            PushUndo(false);
            DelSelection();
            EnsureCaretVisible();
            return;
        }
        case 'V': {
            if (ReadOnly) return;
            std::wstring add = GetClipText(Host ? Host->Hwnd() : nullptr);
            if (add.empty()) return;
            PushUndo(false);
            DelSelection();
            if (MaxLength > 0) {
                int room = MaxLength - (int)Text.size();
                if (room <= 0) return;
                if ((int)add.size() > room) add.resize((size_t)room);
            }
            Text.insert(Caret, add);
            Caret += (int)add.size();
            SelAnchor = Caret;
            EnsureCaretVisible();
            if (Changed) Changed(Text);
            return;
        }
        case 'Z':
            if (!ReadOnly) Undo();
            EnsureCaretVisible();
            return;
        case 'Y':
            if (!ReadOnly) Redo();
            EnsureCaretVisible();
            return;
        case VK_HOME:
            Caret = 0;
            if (!shift) SelAnchor = Caret;
            EnsureCaretVisible();
            return;
        case VK_END:
            Caret = (int)Text.size();
            if (!shift) SelAnchor = Caret;
            EnsureCaretVisible();
            return;
        case VK_BACK:
            if (ReadOnly) return;
            PushUndo(false);
            if (SelLo() != SelHi()) DelSelection();
            else {
                int p = WordLeft(Caret);
                Text.erase((size_t)p, (size_t)(Caret - p));
                Caret = p;
                SelAnchor = p;
                if (Changed) Changed(Text);
            }
            EnsureCaretVisible();
            return;
        case VK_DELETE:
            if (ReadOnly) return;
            PushUndo(false);
            if (SelLo() != SelHi()) DelSelection();
            else {
                int p = WordRight(Caret);
                Text.erase((size_t)Caret, (size_t)(p - Caret));
                if (Changed) Changed(Text);
            }
            EnsureCaretVisible();
            return;
        }
    }

    switch (vk) {
    case VK_LEFT:
        if (SelLo() != SelHi() && !shift) Caret = SelLo();
        else Caret = ctrl ? WordLeft(Caret) : std::max(0, Caret - 1);
        if (!shift) SelAnchor = Caret;
        EnsureCaretVisible();
        break;
    case VK_RIGHT:
        if (SelLo() != SelHi() && !shift) Caret = SelHi();
        else Caret = ctrl ? WordRight(Caret) : std::min((int)Text.size(), Caret + 1);
        if (!shift) SelAnchor = Caret;
        EnsureCaretVisible();
        break;
    case VK_UP:
        MoveLine(-1, shift);
        break;
    case VK_DOWN:
        MoveLine(1, shift);
        break;
    case VK_HOME:
        LineEdge(false, shift);
        break;
    case VK_END:
        LineEdge(true, shift);
        break;
    case VK_BACK:
        if (ReadOnly) return;
        PushUndo(true);
        if (SelLo() != SelHi()) DelSelection();
        else if (Caret > 0) {
            Text.erase((size_t)Caret - 1, 1);
            --Caret;
            SelAnchor = Caret;
            if (Changed) Changed(Text);
        }
        EnsureCaretVisible();
        break;
    case VK_DELETE:
        if (ReadOnly) return;
        PushUndo(true);
        if (SelLo() != SelHi()) DelSelection();
        else if (Caret < (int)Text.size()) {
            Text.erase((size_t)Caret, 1);
            if (Changed) Changed(Text);
        }
        EnsureCaretVisible();
        break;
    default:
        break;
    }
}

void TextArea::OnClickAt(float x, float y) {
    int pos = PosFromPoint(x, y);
    if (Down(VK_SHIFT)) Caret = pos;
    else {
        Caret = SelAnchor = pos;
        dragAnchor_ = pos;
    }
    blinkT_ = 0.f;
    blinkOn_ = true;
    EnsureCaretVisible();
}

void TextArea::OnDoubleClickAt(float x, float y) {
    int pos = PosFromPoint(x, y);
    int n = (int)Text.size();
    int a = std::min(pos, n), b = std::min(pos, n);
    while (a > 0 && IsWord(Text[(size_t)a - 1])) --a;
    while (b < n && IsWord(Text[(size_t)b])) ++b;
    SelAnchor = a;
    Caret = b;
    dragAnchor_ = -1;
    EnsureCaretVisible();
}

void TextArea::OnDrag(float x, float y) {
    if (dragAnchor_ < 0) return;
    SelAnchor = dragAnchor_;
    Caret = PosFromPoint(x, y);
    EnsureCaretVisible();
}

void TextArea::OnWheel(float dy, float, float) {
    float maxS = std::max(0.f, ContentH() - ViewH());
    targetScroll_ += dy * 48.f;
    if (targetScroll_ < 0) targetScroll_ = 0;
    if (targetScroll_ > maxS) targetScroll_ = maxS;
    scroll_ += dy * 12.f;      // 立即给一点位移，避免第一帧没反应
    if (scroll_ < 0) scroll_ = 0;
    if (scroll_ > maxS) scroll_ = maxS;
    if (Host) Host->InvalidateRectD(fr_);
}

bool TextArea::OnImeMessage(HWND hwnd, UINT msg, WPARAM, LPARAM lp) {
    HIMC imc = ImmGetContext(hwnd);
    switch (msg) {
    case WM_IME_STARTCOMPOSITION: {
        comp_.clear();
        imeActive_ = true;
        if (imc) {
            float px = fr_.left + Padding, py = fr_.top + Padding;
            if (GFX) {
                float w = std::max(20.f, (fr_.right - fr_.left) - Padding * 2.f);
                if (IDWriteTextLayout* lay = Lay(w)) {
                    DWRITE_HIT_TEST_METRICS hm{};
                    float cx0 = 0.f, cy0 = 0.f;
    lay->HitTestTextPosition((UINT)Caret, FALSE, &cx0, &cy0, &hm);
                    px += cx0;
                    py += cy0 - scroll_;
                }
            }
            COMPOSITIONFORM cf{};
            cf.dwStyle = CFS_POINT;
            cf.ptCurrentPos.x = (LONG)px;
            cf.ptCurrentPos.y = (LONG)py;
            ImmSetCompositionWindow(imc, &cf);
        }
        if (imc) ImmReleaseContext(hwnd, imc);
        return true;
    }
    case WM_IME_COMPOSITION: {
        if (!imc) return true;
        if (lp & GCS_RESULTSTR) {
            LONG n = ImmGetCompositionStringW(imc, GCS_RESULTSTR, nullptr, 0);
            if (n > 0 && !ReadOnly) {
                std::wstring res((size_t)n / sizeof(wchar_t), L'\0');
                ImmGetCompositionStringW(imc, GCS_RESULTSTR, res.data(), n);
                PushUndo(true);
                DelSelection();
                if (MaxLength > 0) {
                    int room = MaxLength - (int)Text.size();
                    if (room <= 0) { comp_.clear(); ImmReleaseContext(hwnd, imc); return true; }
                    if ((int)res.size() > room) res.resize((size_t)room);
                }
                Text.insert(Caret, res);
                Caret += (int)res.size();
                SelAnchor = Caret;
                EnsureCaretVisible();
                if (Changed) Changed(Text);
            }
            comp_.clear();
        }
        if (lp & GCS_COMPSTR) {
            LONG n = ImmGetCompositionStringW(imc, GCS_COMPSTR, nullptr, 0);
            if (n > 0) {
                comp_.assign((size_t)n / sizeof(wchar_t), L'\0');
                ImmGetCompositionStringW(imc, GCS_COMPSTR, comp_.data(), n);
            } else comp_.clear();
        }
        ImmReleaseContext(hwnd, imc);
        return true;
    }
    case WM_IME_ENDCOMPOSITION:
        comp_.clear();
        imeActive_ = false;
        if (imc) ImmReleaseContext(hwnd, imc);
        return true;
    default:
        if (imc) ImmReleaseContext(hwnd, imc);
        return false;
    }
}

// ============================================================ RadioButton

RadioButton::RadioButton(std::wstring text, bool checked) : RadioButton() {
    Text = std::move(text);
    Checked = checked;
}

D2D1_SIZE_F RadioButton::Desired(float availW, float /*availH*/) {
    if (!GFX) return D2D1::SizeF(120.f, H);
    return D2D1::SizeF(std::min(availW > 0 ? availW : 1e9f, 30.f + GFX->TextW(Text, 14.f, 400)),
                       H);
}

void RadioButton::Paint(PaintCtx& ctx) {
    if (!Visible) return;
    const Tokens& t = ctx.t;
    Ease(aCheck, Checked ? 1.f : 0.f, .016f);
    float cy = (fr_.top + fr_.bottom) * .5f;
    float cx = fr_.left + 10.f;
    D2D1_COLOR_F ring = Hover ? t.text2 : t.text3;
    ctx.g.StrokeCircle(cx, cy, 9.f, ring, 1.f);
    if (aCheck > .02f) {
        ctx.g.Circle(cx, cy, 9.f * aCheck, A(t.accent, .16f * aCheck));
        ctx.g.Circle(cx, cy, 5.5f * aCheck, t.accent);
    }
    float tx = fr_.left + 30.f;
    ctx.g.Text(D2D1_RECT_F{ tx, fr_.top, fr_.right, fr_.bottom }, Text, 14.f, 400, t.wz,
               HAlign::Left, VAlign::Middle, false);
}

void RadioButton::OnClick() {
    if (Checked) return;
    Checked = true;
    if (Parent) {
        for (auto& k : Parent->Children()) {
            if (k.get() == this) continue;
            if (auto* r = dynamic_cast<RadioButton*>(k.get())) r->Checked = false;
        }
    }
    if (Changed) Changed(true);
    if (Host) Host->Invalidate();
}

void RadioButton::OnKeyDown(int vk) {
    if (vk == VK_SPACE || vk == VK_RETURN) OnClick();
}

// ============================================================ ToggleButton

ToggleButton::ToggleButton(std::wstring text, bool checked) : ToggleButton() {
    Text = std::move(text);
    Checked = checked;
}

D2D1_SIZE_F ToggleButton::Desired(float availW, float /*availH*/) {
    float w = 68.f;
    if (GFX) {
        w = GFX->TextW(Text, 14.f, 400) + 28.f;
        if (!Glyph.empty()) w += 22.f;
    }
    if (availW > 0 && w > availW) w = availW;
    return D2D1::SizeF(w, H);
}

void ToggleButton::Paint(PaintCtx& ctx) {
    if (!Visible) return;
    const Tokens& t = ctx.t;
    Ease(aCheck, Checked ? 1.f : 0.f, .016f);
    float r = ctx.m.radiusBtn + 2.f;
    D2D1_COLOR_F base = Checked ? t.accent : Ctrl(t);
    if (HoverA() > .01f) base = Mix(base, Checked ? t.accentHover : CtrlHover(t), HoverA());
    if (PressA() > .01f) base = Mix(base, t.accentPress, PressA());
    ctx.g.RoundRect(fr_, r, base);
    if (!Checked) ctx.g.StrokeRect(fr_, r, t.border, 1.f);
    D2D1_COLOR_F fg = Checked ? t.onAccent : t.wz;

    float tx = fr_.left + 12.f;
    if (!Glyph.empty()) {
        ctx.g.Glyph(D2D1_RECT_F{ tx, fr_.top, tx + 18.f, fr_.bottom }, Glyph, 14.f, fg,
                    HAlign::Center, VAlign::Middle);
        tx += 22.f;
    }
    ctx.g.Text(D2D1_RECT_F{ tx, fr_.top, fr_.right - 10.f, fr_.bottom }, Text, 14.f,
               Checked ? 600 : 400, fg, HAlign::Left, VAlign::Middle, false);
}

void ToggleButton::OnClick() {
    Checked = !Checked;
    if (Changed) Changed(Checked);
    if (Host) Host->Invalidate();
}

void ToggleButton::OnKeyDown(int vk) {
    if (vk == VK_SPACE || vk == VK_RETURN) OnClick();
}

// ============================================================ HyperlinkButton

HyperlinkButton::HyperlinkButton(std::wstring text) : HyperlinkButton() {
    Text = std::move(text);
}

D2D1_SIZE_F HyperlinkButton::Desired(float availW, float /*availH*/) {
    float w = GFX ? GFX->TextW(Text, Size, 400) : 80.f;
    if (availW > 0 && w > availW) w = availW;
    return D2D1::SizeF(w, H);
}

void HyperlinkButton::Paint(PaintCtx& ctx) {
    if (!Visible) return;
    const Tokens& t = ctx.t;
    D2D1_COLOR_F c = HoverA() > .01f ? t.accentHover : t.accent;
    ctx.g.Text(fr_, Text, Size, 400, c, HAlign::Left, VAlign::Middle, false);
    if (HoverA() > .05f || Focus) {
        float w = GFX ? GFX->TextW(Text, Size, 400) : (fr_.right - fr_.left);
        float y = fr_.bottom - 3.f;
        ctx.g.Line(fr_.left, y, fr_.left + std::min(w, fr_.right - fr_.left), y,
                   A(c, .9f), 1.f);
    }
    if (PressA() > .01f) {
        ctx.g.FillRect(fr_, A(t.accent, .08f * PressA()));
    }
}

// ============================================================ SplitButton

SplitButton::SplitButton(std::wstring text, std::vector<std::wstring> items) : SplitButton() {
    Text = std::move(text);
    Items = std::move(items);
}

D2D1_SIZE_F SplitButton::Desired(float availW, float /*availH*/) {
    float w = 100.f;
    if (GFX) {
        w = GFX->TextW(Text, 14.f, 400) + 46.f + SplitW();
        if (!Glyph.empty()) w += 22.f;
    }
    if (availW > 0 && w > availW) w = availW;
    return D2D1::SizeF(w, H);
}

void SplitButton::Paint(PaintCtx& ctx) {
    if (!Visible) return;
    const Tokens& t = ctx.t;
    float r = ctx.m.radiusBtn + 2.f;
    D2D1_COLOR_F base = Primary ? t.accent : Ctrl(t);
    if (HoverA() > .01f) base = Mix(base, Primary ? t.accentHover : CtrlHover(t), HoverA());
    if (PressA() > .01f) base = Mix(base, Primary ? t.accentPress : t.pressed, PressA());
    ctx.g.RoundRect(fr_, r, base);
    if (!Primary) ctx.g.StrokeRect(fr_, r, t.border, 1.f);
    D2D1_COLOR_F fg = Primary ? t.onAccent : t.wz;

    float splitX = fr_.right - SplitW();
    float tx = fr_.left + 12.f;
    if (!Glyph.empty()) {
        ctx.g.Glyph(D2D1_RECT_F{ tx, fr_.top, tx + 18.f, fr_.bottom }, Glyph, 14.f, fg,
                    HAlign::Center, VAlign::Middle);
        tx += 22.f;
    }
    ctx.g.Text(D2D1_RECT_F{ tx, fr_.top, splitX - 6.f, fr_.bottom }, Text, 14.f, 600, fg,
               HAlign::Left, VAlign::Middle, false);
    ctx.g.Line(splitX, fr_.top + 6.f, splitX, fr_.bottom - 6.f, A(fg, .35f), 1.f);
    ctx.g.Glyph(D2D1_RECT_F{ splitX, fr_.top, fr_.right, fr_.bottom }, L"\uE70D", 10.f, fg,
                HAlign::Center, VAlign::Middle);
}

void SplitButton::OnClickAt(float x, float /*y*/) {
    if (x >= fr_.right - SplitW()) {
        std::vector<MenuItem> items;
        for (auto& s : Items) {
            MenuItem it;
            it.Text = s;
            items.push_back(std::move(it));
        }
        auto menu = std::make_shared<Menu>(std::move(items));
        menu->Chosen = [this](int i) { if (ItemChosen) ItemChosen(i); };
        float mx = fr_.right - menu->MinWidth;
        Menu::Open(menu, this, mx, fr_.bottom + 4.f);
        return;
    }
    if (Clicked) Clicked();
}

// ============================================================ Menu

Menu::Menu() {
    Interactive = true;
    FocusRing = false;
    Clip = false;
    Visible = true;
}

Menu::Menu(std::vector<MenuItem> items) : Menu() {
    Items = std::move(items);
    Measure();
}

void Menu::Measure() {
    float textW = 0.f, cutW = 0.f;
    for (auto& it : Items) {
        if (it.Separator) continue;
        textW = std::max(textW, GFX ? GFX->TextW(it.Text, 14.f, 400) : (float)it.Text.size() * 7.f);
        if (!it.Shortcut.empty())
            cutW = std::max(cutW, GFX ? GFX->TextW(it.Shortcut, 12.f, 400) : 30.f);
    }
    float glyphW = 0.f;
    for (auto& it : Items)
        if (!it.Glyph.empty()) { glyphW = 26.f; break; }
    menuW_ = std::max(MinWidth, textW + cutW + glyphW + 44.f);
    menuH_ = pad_ * 2.f;
    for (auto& it : Items) menuH_ += it.Separator ? 9.f : rowH_;
}

void Menu::BuildCatcher() {
    auto menu = this;
    auto cat = std::make_shared<Widget>();
    cat->FillHost = true;
    cat->Interactive = true;
    cat->Bg = C(0, 0, 0, 0);
    cat->Clicked = [menu]() { menu->Close(); };
    catcher_ = cat;
}

void Menu::Open(std::shared_ptr<Menu> menu, Widget* owner, float x, float y) {
    if (!menu || !owner || !owner->Host) return;
    Surface* host = owner->Host;
    menu->owner_ = owner;
    menu->GFX = owner->GFX;
    // 同一个 Menu 实例可以反复 Open：上次 Close 会打 Dead 标并等帧尾回收，
    // 复用前必须把标记和入场动画复位，否则新挂上去的菜单会被当成已删而立刻摘掉。
    menu->Dead = false;
    menu->Visible = true;
    menu->aIn_ = 0.f;
    menu->Opacity = 0.f;
    menu->Measure();
    menu->W = menu->menuW_;
    menu->H = menu->menuH_;

    D2D1_SIZE_F cs = host->ClientSize();
    if (x + menu->W > cs.width - 4.f) x = cs.width - menu->W - 4.f;
    if (x < 4.f) x = 4.f;
    if (y + menu->H > cs.height - 4.f) {
        // 下方放不下就翻到锚点上方（owner 的顶边）
        D2D1_RECT_F of = owner->Frame();
        y = of.top - menu->H - 4.f;
    }
    if (y < 4.f) y = 4.f;
    menu->X = x;
    menu->Y = y;
    menu->open_ = true;
    menu->sel_ = -1;

    menu->BuildCatcher();
    host->AddOverlay(menu->catcher_);
    host->AddOverlay(menu);
    host->SetDismiss([menu]() { menu->Close(); }, owner);
    host->SetFocus(menu.get());
    host->Invalidate();
}

void Menu::Close() {
    if (!open_ && !catcher_) return;
    open_ = false;
    sel_ = -1;
    if (Host) {
        if (Host->Focused() == this) Host->SetFocus(owner_);
        if (catcher_) Host->RemoveOverlayDeferred(catcher_.get());
        Host->RemoveOverlayDeferred(this);
        Host->ClearDismiss();
    }
    catcher_.reset();
}

D2D1_SIZE_F Menu::Desired(float /*availW*/, float /*availH*/) {
    Measure();
    return D2D1::SizeF(menuW_, menuH_);
}

bool Menu::Update(float dt) {
    bool dirty = false;
    if (aIn_ < 1.f) {
        aIn_ += dt * 18.f;
        if (aIn_ > 1.f) aIn_ = 1.f;
        dirty = true;
        // 菜单是覆盖层、不是页面控件：不标 AnimDirty 的话 Tick 只看到“有动画”
        // 却算不出重绘区域，最后只走 40ms 后台泵，新挂的菜单会一直透明。
        AnimDirty = true;
    }
    Opacity = aIn_;
    return dirty;
}

void Menu::Paint(PaintCtx& ctx) {
    if (!Visible) return;
    const Tokens& t = ctx.t;
    float r = ctx.m.radiusPanel;
    ctx.g.RoundRect(D2D1_RECT_F{ fr_.left + 3.f, fr_.top + 3.f, fr_.right + 3.f, fr_.bottom + 6.f }, r, C(0,0,0,.10f));
    ctx.g.RoundRect(fr_, r, t.kp);
    ctx.g.StrokeRect(fr_, r, t.border, 1.f);
    ctx.g.PushClipRound(fr_, r);

    float y = fr_.top + pad_;
    for (size_t i = 0; i < Items.size(); ++i) {
        const MenuItem& it = Items[i];
        if (it.Separator) {
            ctx.g.Line(fr_.left + 12.f, y + 4.f, fr_.right - 12.f, y + 4.f, t.border, 1.f);
            y += 9.f;
            continue;
        }        D2D1_RECT_F row{ fr_.left + 4.f, y, fr_.right - 4.f, y + rowH_ };
        if (it.Enabled && (int)i == sel_) {
            ctx.g.RoundRect(row, 4.f, CtrlHover(t));
        }
        D2D1_COLOR_F fg = !it.Enabled ? t.text3 : (it.Danger ? Hex(0xC42B1C) : t.wz);
        float tx = row.left + 10.f;
        if (!it.Glyph.empty()) {
            ctx.g.Glyph(D2D1_RECT_F{ tx, row.top, tx + 18.f, row.bottom }, it.Glyph, 14.f, fg,
                        HAlign::Center, VAlign::Middle);
            tx += 24.f;
        }
        float cutW = it.Shortcut.empty() || !GFX ? 0.f : GFX->TextW(it.Shortcut, 12.f, 400);
        ctx.g.Text(D2D1_RECT_F{ tx, row.top, row.right - cutW - 24.f, row.bottom }, it.Text, 14.f,
                   400, fg, HAlign::Left, VAlign::Middle, false);
        if (!it.Shortcut.empty()) {
            ctx.g.Text(D2D1_RECT_F{ row.right - cutW - 12.f, row.top, row.right - 10.f, row.bottom },
                       it.Shortcut, 12.f, 400, t.text3, HAlign::Right, VAlign::Middle, false);
        }
        y += rowH_;
    }
    ctx.g.PopClip();
}

int Menu::RowAt(float x, float y) const {
    if (x < fr_.left || x >= fr_.right || y < fr_.top || y >= fr_.bottom) return -1;
    float cy = fr_.top + pad_;
    for (size_t i = 0; i < Items.size(); ++i) {
        float h = Items[i].Separator ? 9.f : rowH_;
        if (y >= cy && y < cy + h) return Items[i].Separator ? -1 : (int)i;
        cy += h;
    }
    return -1;
}

void Menu::OnMouseMoveAt(float x, float y) {
    int idx = RowAt(x, y);
    if (idx >= 0 && !Items[(size_t)idx].Enabled) idx = -1;
    if (idx != sel_) {
        sel_ = idx;
        if (Host) Host->InvalidateRectD(fr_);
    }
}

void Menu::OnHover(bool on) {
    if (!on) sel_ = -1;
}

CursorShape Menu::CursorAt(float x, float y) const {
    int idx = RowAt(x, y);
    if (idx >= 0 && idx < (int)Items.size() && Items[(size_t)idx].Enabled)
        return CursorShape::Hand;
    return CursorShape::Arrow;
}

void Menu::OnClickAt(float x, float y) {
    int idx = RowAt(x, y);
    if (idx >= 0 && Items[(size_t)idx].Enabled) Activate(idx);
}

void Menu::Activate(int index) {
    auto fn = Chosen;
    Close();
    if (fn) fn(index);
}

void Menu::MoveSel(int dir) {
    if (Items.empty()) return;
    int n = (int)Items.size();
    int i = sel_;
    for (int step = 0; step < n; ++step) {
        i = (i + dir + n) % n;
        if (!Items[(size_t)i].Separator && Items[(size_t)i].Enabled) {
            sel_ = i;
            if (Host) Host->InvalidateRectD(fr_);
            return;
        }
    }
}

void Menu::OnKeyDown(int vk) {
    switch (vk) {
    case VK_UP: MoveSel(-1); break;
    case VK_DOWN: MoveSel(1); break;
    case VK_RETURN:
        if (sel_ >= 0 && Items[(size_t)sel_].Enabled) Activate(sel_);
        break;
    case VK_ESCAPE: Close(); break;
    default: break;
    }
}

// ============================================================ CommandBar

CommandBar::CommandBar(std::vector<CommandItem> items) : CommandBar() {
    Items = std::move(items);
}

void CommandBar::Measure() {
    widths_.clear();
    for (auto& it : Items) {
        if (it.Separator) { widths_.push_back(13.f); continue; }
        float w = 12.f;
        if (!it.Glyph.empty()) w += 18.f + (it.Text.empty() ? 0.f : 8.f);
        if (!it.Text.empty()) w += (GFX ? GFX->TextW(it.Text, 13.f, 400) : (float)it.Text.size() * 7.f);
        w = std::max(w + 12.f, 36.f);
        widths_.push_back(w);
    }
}

D2D1_SIZE_F CommandBar::Desired(float availW, float /*availH*/) {
    Measure();
    float w = 0.f;
    for (float x : widths_) w += x;
    if (availW > 0 && w > availW) w = availW;
    return D2D1::SizeF(w, H);
}

int CommandBar::ItemAt(float x) const {
    float lx = x - fr_.left;
    float cx = 0.f;
    for (size_t i = 0; i < widths_.size(); ++i) {
        if (lx >= cx && lx < cx + widths_[i]) return (int)i;
        cx += widths_[i];
    }
    return -1;
}

void CommandBar::Paint(PaintCtx& ctx) {
    if (!Visible) return;
    const Tokens& t = ctx.t;
    Measure();
    D2D1_RECT_F bar{ fr_.left, (fr_.top + fr_.bottom) * .5f - 17.f, fr_.right,
                     (fr_.top + fr_.bottom) * .5f + 17.f };
    float x = bar.left;
    for (size_t i = 0; i < Items.size(); ++i) {
        const CommandItem& it = Items[i];
        float w = widths_[i];
        if (it.Separator) {
            ctx.g.Line(x + 6.f, bar.top + 6.f, x + 6.f, bar.bottom - 6.f, t.divider, 1.f);
            x += w;
            continue;
        }
        D2D1_RECT_F rc{ x, bar.top, x + w, bar.bottom };
        bool hot = ((int)i == hot_);
        D2D1_COLOR_F bg = it.Checked ? t.accentSoft : (hot ? CtrlHover(t) : C(0, 0, 0, 0));
        if (bg.a > 0.f) ctx.g.RoundRect(rc, 5.f, bg);
        D2D1_COLOR_F fg = !it.Enabled ? t.text3 : (it.Checked ? t.accent : t.wz);
        float tx = rc.left + 10.f;
        if (!it.Glyph.empty()) {
            ctx.g.Glyph(D2D1_RECT_F{ tx, rc.top, tx + 18.f, rc.bottom }, it.Glyph, 14.f, fg,
                        HAlign::Center, VAlign::Middle);
            tx += 20.f;
        }
        if (!it.Text.empty())
            ctx.g.Text(D2D1_RECT_F{ tx, rc.top, rc.right - 6.f, rc.bottom }, it.Text, 13.f, 400, fg,
                       HAlign::Left, VAlign::Middle, false);
        x += w;
    }
}

void CommandBar::OnClickAt(float x, float) {
    int i = ItemAt(x);
    if (i < 0 || i >= (int)Items.size() || Items[(size_t)i].Separator || !Items[(size_t)i].Enabled)
        return;
    if (Items[(size_t)i].Toggle) Items[(size_t)i].Checked = !Items[(size_t)i].Checked;
    if (Command) Command(i);
    if (Host) Host->Invalidate();
}

void CommandBar::OnMouseMoveAt(float x, float y) {
    int i = ItemAt(x);
    if (i != hot_) {
        hot_ = i;
        if (Host) Host->InvalidateRectD(fr_);
    }
    (void)y;
}

CursorShape CommandBar::CursorAt(float x, float) const {
    int i = ItemAt(x);
    if (i >= 0 && i < (int)Items.size() && !Items[(size_t)i].Separator &&
        Items[(size_t)i].Enabled)
        return CursorShape::Hand;
    return CursorShape::Arrow;
}

// ============================================================ NavigationView

class NavPaneBg : public Widget {
public:
    void Paint(PaintCtx& ctx) override {
        ctx.g.FillRect(fr_, ctx.t.kp);
        ctx.g.Line(fr_.right - .5f, fr_.top, fr_.right - .5f, fr_.bottom, ctx.t.divider, 1.f);
    }
};

class NavGlyphButton : public Widget {
public:
    std::wstring Glyph;
    std::function<void()> Clicked;
    NavGlyphButton();
    void Paint(PaintCtx& ctx) override;
    void OnClick() override;
};

NavGlyphButton::NavGlyphButton() {
    W = 36.f;
    H = 36.f;
    Interactive = true;
    FocusRing = false;
}

void NavGlyphButton::Paint(PaintCtx& ctx) {
    if (HoverA() > .01f)
        ctx.g.RoundRect(fr_, 5.f, A(ctx.t.pressed, HoverA()));
    ctx.g.Glyph(fr_, Glyph, 16.f, ctx.t.wz, HAlign::Center, VAlign::Middle);
}

void NavGlyphButton::OnClick() {
    if (Clicked) Clicked();
}

class NavRow : public Widget {
public:
    std::wstring Text, Glyph;
    bool Selected = false;
    int Index = 0;
    std::function<void(int)> Picked;

    NavRow() {
        H = 38.f;
        Interactive = true;
        FocusRing = false;
    }

    D2D1_SIZE_F Desired(float availW, float /*availH*/) override {
        return D2D1::SizeF(availW > 0 ? availW : 160.f, H);
    }

    void Paint(PaintCtx& ctx) override {
        if (!Visible) return;
        const Tokens& t = ctx.t;
        D2D1_RECT_F row = fr_;
        if (Selected) {
            ctx.g.RoundRect(row, 5.f, t.accentSoft);
            ctx.g.RoundRect(D2D1_RECT_F{ row.left + 1.f, row.top + 11.f, row.left + 4.f,
                                         row.bottom - 11.f },
                            2.f, t.accent);
        } else if (HoverA() > .01f) {
            ctx.g.RoundRect(row, 5.f, A(t.pressed, HoverA()));
        }
        float tx = row.left + 14.f;
        if (!Glyph.empty()) {
            ctx.g.Glyph(D2D1_RECT_F{ tx, row.top, tx + 20.f, row.bottom }, Glyph, 15.f,
                        Selected ? t.accent : t.text2, HAlign::Center, VAlign::Middle);
            tx += 26.f;
        }
        ctx.g.Text(D2D1_RECT_F{ tx, row.top, row.right - 8.f, row.bottom }, Text, 13.f,
                   Selected ? 600 : 400, Selected ? t.wz : t.text2, HAlign::Left,
                   VAlign::Middle, true);
    }

    void OnClick() override {
        if (Picked) Picked(Index);
    }
};

NavigationView::NavigationView() : NavigationView(std::vector<std::wstring>{}) {}

NavigationView::NavigationView(std::vector<std::wstring> items) {
    Items = std::move(items);
    H = 400.f;
    FillHost = false;

    pane_ = std::make_shared<NavPaneBg>();
    pane_->Clip = true;
    content_ = VBox(0.f);
    content_->Clip = true;
    listHost_ = VBox(2.f);
    search_ = std::make_shared<Input>();
    search_->Placeholder = SearchPlaceholder;
    search_->Changed = [this](const std::wstring& s) {
        filter_ = s;
        RebuildPane();
        if (Host) Host->Invalidate();
    };
    hamburger_ = std::make_shared<NavGlyphButton>();
    hamburger_->Glyph = L"\uE700";
    hamburger_->Clicked = [this]() {
        PaneOpen = !PaneOpen;
        if (Host) Host->Invalidate();
    };

    Add(pane_);
    Add(content_);
    pane_->Add(hamburger_);
    pane_->Add(search_);
    pane_->Add(listHost_);
    RebuildPane();
}

void NavigationView::RebuildPane() {
    if (!listHost_) return;
    listHost_->Clear();
    rows_.clear();
    auto* box = dynamic_cast<Stack*>(listHost_.get());
    (void)box;
    for (size_t i = 0; i < Items.size(); ++i) {
        if (!filter_.empty() && !Match(Items[i], filter_)) continue;
        auto row = std::make_shared<NavRow>();
        row->Text = Items[i];
        row->Glyph = i < Glyphs.size() ? Glyphs[i] : std::wstring();
        row->Selected = ((int)i == Selected);
        row->Index = (int)i;
        row->Picked = [this](int idx) { Select(idx); };
        rows_.push_back(row);
        listHost_->Add(row);
    }
}

bool NavigationView::Match(const std::wstring& s, const std::wstring& filter) const {
    return Lower(s).find(Lower(filter)) != std::wstring::npos;
}

void NavigationView::Select(int index) {
    if (index < 0 || index >= (int)Items.size()) return;
    Selected = index;
    for (auto& r : rows_) {
        if (auto* row = dynamic_cast<NavRow*>(r.get())) row->Selected = (row->Index == index);
    }
    if (BuildPage) SetPage(BuildPage(index));
    if (Changed) Changed(index);
    if (Host) Host->Invalidate();
}

void NavigationView::SetPage(std::shared_ptr<Widget> page) {
    if (!content_) return;
    content_->Clear();
    if (page) content_->Add(std::move(page));
    if (Host) Host->Invalidate();
}

D2D1_SIZE_F NavigationView::Desired(float availW, float availH) {
    return D2D1::SizeF(W > 0 ? W : std::max(320.f, availW),
                       H > 0 ? H : std::max(200.f, availH));
}

bool NavigationView::Update(float dt) {
    bool dirty = Ease(aPane_, PaneOpen ? 1.f : 0.f, dt, 16.f) > .001f;
    return dirty;
}

void NavigationView::LayoutChildren() {
    if (!pane_) return;
    if (BuildPage && Selected >= 0 && Selected < (int)Items.size()) {
        // 首次布局或选择变化时构建页面。用内容是否为空判断，避免重复构建。
        if (content_->Children().empty()) {
            auto p = BuildPage(Selected);
            if (p) content_->Add(std::move(p));
        }
    }

    float paneW = 48.f + (PaneWidth - 48.f) * aPane_;
    pane_->Arrange(D2D1_RECT_F{ fr_.left, fr_.top, fr_.left + paneW, fr_.bottom });
    content_->Arrange(D2D1_RECT_F{ fr_.left + paneW + 8.f, fr_.top, fr_.right, fr_.bottom });

    float x = pane_->Frame().left + 8.f;
    hamburger_->Arrange(D2D1_RECT_F{ x, fr_.top + 8.f, x + 36.f, fr_.top + 44.f });
    search_->Visible = PaneOpen && aPane_ > .55f;
    if (search_->Visible) {
        search_->Arrange(D2D1_RECT_F{ x + 44.f, fr_.top + 10.f, pane_->Frame().right - 12.f,
                                      fr_.top + 44.f });
    }
    listHost_->Visible = PaneOpen && aPane_ > .55f;
    if (listHost_->Visible) {
        float listTop = fr_.top + 58.f;
        listHost_->Arrange(D2D1_RECT_F{ pane_->Frame().left + 8.f, listTop,
                                        pane_->Frame().right - 8.f, fr_.bottom - 8.f });
    }
}

// ============================================================ Table

class TableRow : public Widget {
public:
    explicit TableRow(Table* owner) : table(owner) {
        Interactive = true;
        FocusRing = false;
    }

    Table* table = nullptr;
    int index = -1;
    std::vector<std::wstring> vals;
    std::vector<float> widths;
    std::vector<TableColumn> cols;

    D2D1_SIZE_F Desired(float availW, float /*availH*/) override {
        return D2D1::SizeF(availW > 0 ? availW : 0.f, H);
    }

    void Paint(PaintCtx& ctx) override {
        if (!Visible) return;
        const Tokens& t = ctx.t;
        bool sel = table && table->Selected == index;
        if (sel) ctx.g.FillRect(fr_, t.accentSoft);
        else if (HoverA() > .01f) ctx.g.FillRect(fr_, A(t.pressed, .35f * HoverA()));
        float x = fr_.left + 12.f;
        for (size_t c = 0; c < cols.size() && c < widths.size(); ++c) {
            D2D1_RECT_F cell{ x, fr_.top, x + widths[c], fr_.bottom };
            HAlign ha = cols[c].Align;
            D2D1_COLOR_F fg = c == (size_t)(table ? table->SortColumn : -1) ? t.wz : t.text2;
            ctx.g.TextTrim(cell, c < vals.size() ? vals[c] : L"", 13.f, 400, fg, ha,
                           VAlign::Middle);
            ctx.g.Line(x + widths[c] - .5f, fr_.top, x + widths[c] - .5f, fr_.bottom,
                       A(t.divider, .5f), 1.f);
            x += widths[c];
        }
        ctx.g.Line(fr_.left, fr_.bottom - .5f, fr_.right, fr_.bottom - .5f, t.divider, 1.f);
    }

    void OnClick() override {
        if (table && index >= 0) {
            table->Selected = index;
            if (table->RowClicked) table->RowClicked(index);
            if (Host) Host->Invalidate();
        }
    }
};

Table::Table() {
    Interactive = true;
    FocusRing = false;

    list_ = std::make_shared<VirtualList>();
    list_->RowHeight = rowH_;
    list_->Gap = 0.f;
    list_->ShowBar = true;
    list_->Build = [this](int) {
        auto row = std::make_shared<TableRow>(this);
        row->H = rowH_;
        return row;
    };
    list_->Bind = [this](Widget& w, int idx) {
        auto* row = dynamic_cast<TableRow*>(&w);
        if (!row || idx < 0 || idx >= (int)Rows.size()) return false;
        row->index = idx;
        row->cols = Columns;
        row->widths = colW_;
        row->vals = Rows[(size_t)idx];
        return true;
    };
    Add(list_);
}

D2D1_SIZE_F Table::Desired(float availW, float availH) {
    return D2D1::SizeF(W > 0 ? W : (availW > 0 ? availW : 320.f),
                       H > 0 ? H : (availH > 0 ? availH : 240.f));
}

void Table::RecomputeWidths(float total) {
    colW_.assign(Columns.size(), 0.f);
    float fixed = 0.f;
    int flex = 0;
    for (size_t i = 0; i < Columns.size(); ++i) {
        if (Columns[i].Width > 0) {
            colW_[i] = Columns[i].Width;
            fixed += Columns[i].Width;
        } else {
            ++flex;
        }
    }
    float rest = total - fixed - 24.f;
    if (rest < 20.f) rest = 20.f;
    if (flex > 0) {
        for (size_t i = 0; i < Columns.size(); ++i)
            if (Columns[i].Width <= 0) colW_[i] = rest / float(flex);
    }
}

void Table::SyncRows() {
    if (!list_) return;
    list_->ItemCount = (int)Rows.size();
    list_->Reset();
}

void Table::LayoutChildren() {
    float total = (fr_.right - fr_.left) - 2.f;
    RecomputeWidths(total);
    list_->Arrange(D2D1_RECT_F{ fr_.left + 1.f, fr_.top + headerH_, fr_.right - 1.f,
                                fr_.bottom - 1.f });
    list_->RowHeight = rowH_;
}

void Table::Paint(PaintCtx& ctx) {
    if (!Visible) return;
    const Tokens& t = ctx.t;
    float r = ctx.m.radiusPanel;
    ctx.g.RoundRect(fr_, r, t.kp);
    D2D1_RECT_F head{ fr_.left, fr_.top, fr_.right, fr_.top + headerH_ };
    ctx.g.RoundRect(D2D1_RECT_F{ fr_.left, fr_.top, fr_.right, fr_.top + headerH_ + r }, r,
                    Mix(t.kp, t.text2, .07f));
    ctx.g.StrokeRect(fr_, r, t.border, 1.f);

    float x = fr_.left + 12.f;
    for (size_t i = 0; i < Columns.size() && i < colW_.size(); ++i) {
        D2D1_RECT_F cell{ x, head.top, x + colW_[i], head.bottom };
        D2D1_COLOR_F fg = ((int)i == hotCol_) ? t.wz : t.text2;
        std::wstring title = Columns[i].Title;
        float tw = GFX ? GFX->TextW(title, 12.f, 600) : 40.f;
        float arrowW = (SortColumn == (int)i) ? 18.f : (Columns[i].Sortable ? 14.f : 0.f);
        float left = cell.left;
        if (Columns[i].Align == HAlign::Center) left = cell.left + (colW_[i] - tw - arrowW) * .5f;
        else if (Columns[i].Align == HAlign::Right) left = cell.right - tw - arrowW - 6.f;
        ctx.g.Text(D2D1_RECT_F{ left, cell.top, cell.right, cell.bottom }, title, 12.f, 600, fg,
                   HAlign::Left, VAlign::Middle, false);
        if (Columns[i].Sortable && (SortColumn == (int)i || (int)i == hotCol_)) {
            ctx.g.Glyph(D2D1_RECT_F{ left + tw + 2.f, cell.top, left + tw + arrowW, cell.bottom },
                        SortColumn == (int)i ? (SortAsc ? L"\uE70E" : L"\uE70D") : L"\uE70D",
                        9.f, A(fg, .7f), HAlign::Left, VAlign::Middle);
        }
        ctx.g.Line(cell.right - .5f, head.top + 8.f, cell.right - .5f, head.bottom - 8.f,
                   A(t.divider, .6f), 1.f);
        x += colW_[i];
    }
    ctx.g.Line(fr_.left + 1.f, head.bottom - .5f, fr_.right - 1.f, head.bottom - .5f, t.border,
               1.f);
}

int Table::ColumnAt(float x) const {
    float cx = fr_.left + 12.f;
    for (size_t i = 0; i < colW_.size(); ++i) {
        if (x >= cx && x < cx + colW_[i]) return (int)i;
        cx += colW_[i];
    }
    return -1;
}

int Table::HitRow(float y) const {
    if (y < fr_.top + headerH_) return -1;
    int idx = (int)((y - (fr_.top + headerH_) + list_->ScrollY) / rowH_);
    return idx < (int)Rows.size() ? idx : -1;
}

void Table::OnClickAt(float x, float y) {
    if (y >= fr_.top + headerH_) return;
    int col = ColumnAt(x);
    if (col < 0 || col >= (int)Columns.size() || !Columns[(size_t)col].Sortable) return;
    bool asc = (SortColumn == col) ? !SortAsc : true;
    Sort(col, asc);
}

void Table::OnMouseMoveAt(float x, float y) {
    int col = (y < fr_.top + headerH_) ? ColumnAt(x) : -1;
    if (col != hotCol_) {
        hotCol_ = col;
        if (Host) Host->InvalidateRectD(D2D1_RECT_F{ fr_.left, fr_.top, fr_.right,
                                                     fr_.top + headerH_ });
    }
}

CursorShape Table::CursorAt(float x, float y) const {
    int col = (y < fr_.top + headerH_) ? ColumnAt(x) : -1;
    if (col >= 0 && col < (int)Columns.size() && Columns[(size_t)col].Sortable)
        return CursorShape::Hand;
    return CursorShape::Arrow;
}

void Table::Sort(int column, bool ascending) {
    if (column < 0 || column >= (int)Columns.size()) return;
    SortColumn = column;
    SortAsc = ascending;
    std::stable_sort(Rows.begin(), Rows.end(),
                     [column, ascending](const std::vector<std::wstring>& a,
                                         const std::vector<std::wstring>& b) {
                         std::wstring sa = column < (int)a.size() ? a[(size_t)column] : L"";
                         std::wstring sb = column < (int)b.size() ? b[(size_t)column] : L"";
                         bool oka = false, okb = false;
                         double na = wcstod(sa.c_str(), nullptr);
                         double nb = wcstod(sb.c_str(), nullptr);
                         oka = !sa.empty() && sa.find_first_not_of(L"0123456789.-") == std::wstring::npos;
                         okb = !sb.empty() && sb.find_first_not_of(L"0123456789.-") == std::wstring::npos;
                         bool less;
                         if (oka && okb) less = na < nb;
                         else less = Lower(sa) < Lower(sb);
                         return ascending ? less : !less;
                     });
    SyncRows();
    if (Sorted) Sorted(column, ascending);
    if (Host) Host->Invalidate();
}

void Table::SetRows(std::vector<std::vector<std::wstring>> rows) {
    Rows = std::move(rows);
    Selected = -1;
    SyncRows();
    if (Host) Host->Invalidate();
}

// ============================================================ Expander

Expander::Expander() : Expander(L"", nullptr) {}

Expander::Expander(std::wstring header, std::shared_ptr<Widget> body) {
    Header = std::move(header);
    Body = std::move(body);
    H = HeaderH;
    Interactive = true;
    FocusRing = false;
    Clip = true;
    if (Body) Add(Body);
}

D2D1_SIZE_F Expander::Desired(float availW, float /*availH*/) {
    float w = W > 0 ? W : (availW > 0 ? availW : 240.f);
    float bodyH = 0.f;
    if (Body) {
        D2D1_SIZE_F d = Body->Desired(w - 40.f, 1e9f);
        bodyH = d.height > 0 ? d.height : 0.f;
    }
    return D2D1::SizeF(w, HeaderH + bodyH * aExp_ + 8.f * aExp_);
}

void Expander::LayoutChildren() {
    if (Body) {
        float bodyH = 0.f;
        D2D1_SIZE_F d = Body->Desired((fr_.right - fr_.left) - 40.f, 1e9f);
        bodyH = d.height > 0 ? d.height : 0.f;
        Body->Arrange(D2D1_RECT_F{ fr_.left + 20.f, fr_.top + HeaderH,
                                   fr_.right - 20.f, fr_.top + HeaderH + bodyH * aExp_ });
    }
}

void Expander::Paint(PaintCtx& ctx) {
    if (!Visible) return;
    const Tokens& t = ctx.t;
    float r = ctx.m.radiusCard;
    ctx.g.RoundRect(fr_, r, t.kp);
    ctx.g.StrokeRect(fr_, r, t.border, 1.f);
    D2D1_RECT_F hd{ fr_.left, fr_.top, fr_.right, fr_.top + HeaderH };
    if (HoverA() > .01f) {
        ctx.g.PushClipRound(fr_, r);
        ctx.g.FillRect(D2D1_RECT_F{ fr_.left, fr_.top, fr_.right, fr_.top + HeaderH },
                       A(t.pressed, .35f * HoverA()));
        ctx.g.PopClip();
    }
    ctx.g.Text(D2D1_RECT_F{ fr_.left + 16.f, hd.top, fr_.right - 36.f, hd.bottom }, Header, 14.f,
               600, t.wz, HAlign::Left, VAlign::Middle, true);
    ctx.g.Glyph(D2D1_RECT_F{ fr_.right - 34.f, hd.top, fr_.right - 12.f, hd.bottom },
                Expanded ? L"\uE70E" : L"\uE70D", 10.f, t.text2, HAlign::Center, VAlign::Middle);
}

bool Expander::Update(float dt) {
    bool dirty = false;
    if (aExp_ != (Expanded ? 1.f : 0.f)) {
        aExp_ += ((Expanded ? 1.f : 0.f) - aExp_) * (1.f - std::exp(-dt * 14.f));
        if (std::fabs(aExp_ - (Expanded ? 1.f : 0.f)) < .005f) aExp_ = Expanded ? 1.f : 0.f;
        dirty = true;
    }
    return dirty;
}

void Expander::OnClickAt(float, float y) {
    if (y > fr_.top + HeaderH) return;
    Expanded = !Expanded;
    if (Changed) Changed(Expanded);
    if (Host) Host->Invalidate();
}

void Expander::OnKeyDown(int vk) {
    if (vk == VK_SPACE || vk == VK_RETURN) {
        Expanded = !Expanded;
        if (Changed) Changed(Expanded);
        if (Host) Host->Invalidate();
    }
}

// ============================================================ SettingsCard

SettingsCard::SettingsCard() : SettingsCard(L"", L"", nullptr) {}

SettingsCard::SettingsCard(std::wstring title, std::wstring description,
                           std::shared_ptr<Widget> action) {
    Title = std::move(title);
    Description = std::move(description);
    Action = std::move(action);
    Interactive = true;
    FocusRing = false;
    H = 68.f;
    if (Action) Add(Action);
}

D2D1_SIZE_F SettingsCard::Desired(float availW, float /*availH*/) {
    return D2D1::SizeF(W > 0 ? W : (availW > 0 ? availW : 320.f), H);
}

void SettingsCard::LayoutChildren() {
    if (!Action) return;
    D2D1_SIZE_F d = Action->Desired(200.f, 60.f);
    float w = Action->W > 0 ? Action->W : d.width;
    float h = Action->H > 0 ? Action->H : d.height;
    float right = fr_.right - 16.f;
    float cy = (fr_.top + fr_.bottom) * .5f;
    Action->Arrange(D2D1_RECT_F{ right - w, cy - h * .5f, right, cy + h * .5f });
}

void SettingsCard::Paint(PaintCtx& ctx) {
    if (!Visible) return;
    const Tokens& t = ctx.t;
    float r = ctx.m.radiusCard;
    D2D1_COLOR_F fill = t.kp;
    if (HoverA() > .01f && Clickable) fill = Mix(fill, CtrlHover(t), .5f * HoverA());
    ctx.g.RoundRect(fr_, r, fill);
    ctx.g.StrokeRect(fr_, r, t.border, 1.f);

    float icon = 40.f;
    D2D1_RECT_F ir{ fr_.left + 16.f, (fr_.top + fr_.bottom - icon) * .5f,
                    fr_.left + 16.f + icon, (fr_.top + fr_.bottom + icon) * .5f };
    ctx.g.RoundRect(ir, 6.f, t.accentSoft);
    if (!Glyph.empty())
        ctx.g.Glyph(ir, Glyph, 18.f, t.accent, HAlign::Center, VAlign::Middle);

    float left = ir.right + 14.f;
    float right = Action ? Action->Frame().left - 12.f : fr_.right - 16.f;
    bool hasDesc = !Description.empty();
    float ty = hasDesc ? (fr_.top + fr_.bottom) * .5f - 11.f : (fr_.top + fr_.bottom) * .5f - 10.f;
    ctx.g.Text(D2D1_RECT_F{ left, ty, right, ty + 20.f }, Title, 14.f, 600, t.wz,
               HAlign::Left, VAlign::Middle, true);
    if (hasDesc)
        ctx.g.Text(D2D1_RECT_F{ left, ty + 20.f, right, ty + 40.f }, Description, 12.f, 400,
                   t.text2, HAlign::Left, VAlign::Middle, true);
}

void SettingsCard::OnClick() {
    if (Clickable && Clicked) Clicked();
}

// ============================================================ Image

struct Image::Load {
    std::mutex mu;
    std::wstring path;
    std::vector<uint8_t> pixels;
    int w = 0, h = 0;
    bool done = false;
    bool failed = false;
    HWND hwnd = nullptr;
};

namespace {

bool DecodeToPixels(const std::wstring& path, std::vector<uint8_t>& px, int& outW, int& outH) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    Microsoft::WRL::ComPtr<IWICImagingFactory> fac;
    HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory2, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(&fac));
    if (FAILED(hr)) return false;

    Microsoft::WRL::ComPtr<IWICBitmapDecoder> dec;
    hr = fac->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ,
                                        WICDecodeMetadataCacheOnDemand, &dec);
    if (FAILED(hr)) return false;
    Microsoft::WRL::ComPtr<IWICBitmapFrameDecode> frame;
    hr = dec->GetFrame(0, &frame);
    if (FAILED(hr)) return false;
    Microsoft::WRL::ComPtr<IWICFormatConverter> conv;
    hr = fac->CreateFormatConverter(&conv);
    if (FAILED(hr)) return false;
    hr = conv->Initialize(frame.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone,
                          nullptr, 0.f, WICBitmapPaletteTypeCustom);
    if (FAILED(hr)) return false;
    UINT w = 0, h = 0;
    conv->GetSize(&w, &h);
    if (!w || !h) return false;
    std::vector<uint8_t> tmp((size_t)w * h * 4);
    hr = conv->CopyPixels(nullptr, w * 4, (UINT)tmp.size(), tmp.data());
    if (FAILED(hr)) return false;
    px.swap(tmp);
    outW = (int)w;
    outH = (int)h;
    return true;
}

std::mutex g_imgMu;

} // namespace

Image::Image() {
    H = 96.f;
}

Image::Image(std::wstring source) : Image() {
    Source = std::move(source);
}

D2D1_SIZE_F Image::Desired(float /*availW*/, float /*availH*/) {
    return D2D1::SizeF(W > 0 ? W : 160.f, H > 0 ? H : 120.f);
}

void Image::EnsureSource() {
    if (Source.empty()) return;
    if (load_ && load_->path == Source) return;

    // 解码结果缓存：同一路径（含文件大小戳）只解一次，多个头像共享
    static std::map<std::wstring, std::shared_ptr<Load>> cache;

    std::wstring key = Source;
    WIN32_FILE_ATTRIBUTE_DATA fad{};
    if (GetFileAttributesExW(Source.c_str(), GetFileExInfoStandard, &fad))
        key += L"#" + std::to_wstring(fad.nFileSizeLow) + L"." + std::to_wstring(fad.nFileSizeHigh);

    {
        std::lock_guard<std::mutex> lk(g_imgMu);
        auto it = cache.find(key);
        if (it != cache.end() && it->second && it->second->done) {
            load_ = it->second;
            bmp_.Reset();
            return;
        }
    }

    auto st = std::make_shared<Load>();
    st->path = Source;
    st->hwnd = Host ? Host->Hwnd() : nullptr;
    load_ = st;
    bmp_.Reset();

    if (!Async) {
        if (DecodeToPixels(Source, st->pixels, st->w, st->h)) st->done = true;
        else st->failed = true;
        std::lock_guard<std::mutex> lk(g_imgMu);
        cache[key] = st;
        return;
    }

    auto hwnd = st->hwnd;
    std::thread([st, key, hwnd]() {
        std::vector<uint8_t> px;
        int w = 0, h = 0;
        bool ok = DecodeToPixels(st->path, px, w, h);
        {
            std::lock_guard<std::mutex> lk(st->mu);
            st->pixels.swap(px);
            st->w = w;
            st->h = h;
            st->done = true;
            st->failed = !ok;
        }
        if (ok) {
            std::lock_guard<std::mutex> lk(g_imgMu);
            cache[key] = st;
        }
        if (hwnd) PostMessageW(hwnd, WM_APP + 1, 0, 0);
    }).detach();
}

void Image::EnsureBitmap() {
    if (!GFX || !GFX->dc || !load_) return;
    bool done = false;
    {
        std::lock_guard<std::mutex> lk(load_->mu);
        done = load_->done;
    }
    if (!done || load_->failed) return;
    if (bmp_ && bmpDc_ == GFX->dc.Get()) return;
    D2D1_BITMAP_PROPERTIES1 props = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_NONE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96.f, 96.f);
    Microsoft::WRL::ComPtr<ID2D1Bitmap1> bmp;
    HRESULT hr = GFX->dc->CreateBitmap(D2D1::SizeU((UINT)load_->w, (UINT)load_->h),
                                       load_->pixels.data(), (UINT)load_->w * 4, props, &bmp);
    if (SUCCEEDED(hr)) {
        bmp_ = bmp;
        bmpDc_ = GFX->dc.Get();
    }
}

void Image::Paint(PaintCtx& ctx) {
    if (!Visible) return;
    EnsureSource();
    EnsureBitmap();
    D2D1_RECT_F rc = Content();
    if (bmp_ && bmp_->GetSize().width > 0) {
        float bw = bmp_->GetSize().width, bh = bmp_->GetSize().height;
        float rw = rc.right - rc.left, rh = rc.bottom - rc.top;
        D2D1_RECT_F dst = rc;
        if (Fit == FitMode::Contain) {
            float k = std::min(rw / bw, rh / bh);
            float w = bw * k, h = bh * k;
            dst = D2D1_RECT_F{ rc.left + (rw - w) * .5f, rc.top + (rh - h) * .5f,
                               rc.left + (rw + w) * .5f, rc.top + (rh + h) * .5f };
        } else if (Fit == FitMode::Cover) {
            float k = std::max(rw / bw, rh / bh);
            float w = bw * k, h = bh * k;
            dst = D2D1_RECT_F{ rc.left + (rw - w) * .5f, rc.top + (rh - h) * .5f,
                               rc.left + (rw + w) * .5f, rc.top + (rh + h) * .5f };
        }
        float rad = Radius > 0 ? Radius : 0.f;
        ctx.g.PushClipRound(rc, rad);
        ctx.g.rt->DrawBitmap(bmp_.Get(), dst, 1.f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
        ctx.g.PopClip();
        return;
    }
    // 占位：加载中 / 失败
    ctx.g.RoundRect(rc, Radius, Ctrl(ctx.t));
    ctx.g.Glyph(rc, L"\uEB9F", 20.f, ctx.t.text3, HAlign::Center, VAlign::Middle);
}

bool Image::Update(float /*dt*/) {
    // 异步解码完成但还没建 D2D 位图：催一帧重绘
    return load_ && load_->done && !load_->failed && !bmp_;
}

// ============================================================ Avatar

Avatar::Avatar() {
    H = 32.f;
    W = 32.f;
}

Avatar::Avatar(std::wstring name, std::wstring source) : Avatar() {
    Name = std::move(name);
    Source = std::move(source);
    if (!Source.empty()) {
        img_ = std::make_shared<Image>(Source);
        img_->Fit = Image::FitMode::Cover;
        img_->Radius = 999.f;
        img_->W = Size;
        img_->H = Size;
        Add(img_);
    }
}

std::wstring Avatar::Initials() const {
    if (Name.empty()) return L"?";
    std::wstring out;
    bool start = true;
    for (wchar_t c : Name) {
        if (c == L' ' || c == L'-' || c == L'_') { start = true; continue; }
        if (start && out.size() < 2) {
            out.push_back((wchar_t)towupper(c));
            start = false;
        }
    }
    if (out.empty()) out = Name.substr(0, 1);
    return out;
}

D2D1_SIZE_F Avatar::Desired(float /*availW*/, float /*availH*/) {
    return D2D1::SizeF(Size, Size);
}

void Avatar::LayoutChildren() {
    if (img_) {
        img_->Radius = Size * .5f;
        img_->Arrange(fr_);
    }
}

void Avatar::Paint(PaintCtx& ctx) {
    if (!Visible) return;
    const Tokens& t = ctx.t;
    float r = Circle ? (fr_.right - fr_.left) * .5f : 4.f;
    if (!img_ || img_->Source.empty()) {
        ctx.g.RoundRect(fr_, r, t.accentSoft);
        ctx.g.Text(fr_, Initials(), std::max(10.f, Size * .4f), 600, t.accent, HAlign::Center,
                   VAlign::Middle, false);
    }
}

// ============================================================ RichText

std::wstring RichText::Joined() const {
    std::wstring s;
    for (auto& r : Runs) s += r.Text;
    return s;
}

Microsoft::WRL::ComPtr<IDWriteTextLayout> RichText::Lay(float width, HAlign ha,
                                                        std::wstring* joined) const {
    if (!GFX) return nullptr;
    std::wstring s = Joined();
    if (joined) *joined = s;
    if (s.empty()) s = L" ";
    auto fmt = GFX->Fmt(Size, 400, GFX->family.c_str(), ha, VAlign::Top, Wrap);
    Microsoft::WRL::ComPtr<IDWriteTextLayout> lay;
    float maxW = width > 0 ? width : 1e6f;
    GFX->dwrite->CreateTextLayout(s.c_str(), (UINT32)s.size(), fmt, maxW, 4096.f, &lay);
    return lay;
}

D2D1_SIZE_F RichText::Desired(float availW, float availH) {
    float width = W > 0 ? W : (Wrap && availW > 0 ? availW : 1e6f);
    auto lay = Lay(width, Align, nullptr);
    if (!lay) return D2D1::SizeF(W > 0 ? W : 60.f, LineH(Size));
    DWRITE_TEXT_METRICS m{};
    lay->GetMetrics(&m);
    float w = W > 0 ? W : (Wrap ? (availW > 0 ? availW : m.width) : m.width);
    (void)availH;
    return D2D1::SizeF(w, m.height > 0 ? m.height : LineH(Size));
}

void RichText::Paint(PaintCtx& ctx) {
    if (!Visible) return;
    std::wstring s;
    auto lay = Lay((fr_.right - fr_.left), Align, &s);
    if (!lay) return;
    const Tokens& t = ctx.t;
    UINT32 pos = 0;
    for (auto& run : Runs) {
        UINT32 len = (UINT32)run.Text.size();
        if (len == 0) continue;
        DWRITE_TEXT_RANGE range{ pos, len };
        if (run.Weight >= 0)
            lay->SetFontWeight((DWRITE_FONT_WEIGHT)run.Weight, range);
        if (run.Underline || run.Link) lay->SetUnderline(TRUE, range);
        D2D1_COLOR_F c = run.Color.a > 0.f ? run.Color
                                          : (run.Link ? t.accent : t.wz);
        lay->SetDrawingEffect(ctx.g.Solid(c), range);
        pos += len;
    }
    ctx.g.rt->DrawTextLayout(D2D1::Point2F(fr_.left, fr_.top), lay.Get(),
                             ctx.g.Solid(t.wz), D2D1_DRAW_TEXT_OPTIONS_NONE);
}

int RichText::RunAt(float x, float y) const {
    std::wstring s;
    auto lay = Lay((fr_.right - fr_.left), Align, &s);
    if (!lay) return -1;
    BOOL trailing = FALSE, inside = FALSE;
    DWRITE_HIT_TEST_METRICS m{};
    lay->HitTestPoint(x - fr_.left, y - fr_.top, &trailing, &inside, &m);
    UINT32 pos = m.textPosition + (trailing ? 1 : 0);
    UINT32 acc = 0;
    for (size_t i = 0; i < Runs.size(); ++i) {
        UINT32 len = (UINT32)Runs[i].Text.size();
        if (pos >= acc && pos <= acc + len) return (int)i;
        acc += len;
    }
    return -1;
}

CursorShape RichText::CursorAt(float x, float y) const {
    int idx = RunAt(x, y);
    if (idx >= 0 && idx < (int)Runs.size() && Runs[(size_t)idx].Link) return CursorShape::Hand;
    return CursorShape::Arrow;
}

void RichText::OnClickAt(float x, float y) {
    int idx = RunAt(x, y);
    if (idx >= 0 && idx < (int)Runs.size() && Runs[(size_t)idx].Link &&
        Runs[(size_t)idx].Clicked)
        Runs[(size_t)idx].Clicked();
}

void RichText::OnMouseMoveAt(float x, float y) {
    int idx = RunAt(x, y);
    bool link = idx >= 0 && idx < (int)Runs.size() && Runs[(size_t)idx].Link;
    int want = link ? idx : -1;
    if (want != hoverRun_) {
        hoverRun_ = want;
        if (Host) Host->InvalidateRectD(fr_);
    }
}

} // namespace vcui












