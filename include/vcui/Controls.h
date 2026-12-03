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

#pragma once
#include "vcui/Layout.h"

namespace vcui {

// 文本。Color 的 alpha 为 0 时使用主题文字色。
class VCUI_API Label : public Widget {
public:
    std::wstring Text;
    float Size = 14.f;             // 默认 Body 1
    int Weight = 400;
    float LineHeight = 0.f;        // 0 = 按 type ramp 自动取行高（14→20、32→40…）
    D2D1_COLOR_F Color{ 0, 0, 0, 0 };
    HAlign Align = HAlign::Left;
    VAlign VAlignMode = VAlign::Top;
    bool Wrap = false;
    bool Ellipsis = false;    // 单行超宽时尾部截断加「…」
    // 可选中复制：点/拖选字，Ctrl+C 复制，双击全选。仅单行（Wrap=false）生效。
    bool Selectable = false;

    Label() = default;
    explicit Label(std::wstring text, float size = 14.f, int weight = 400)
        : Text(std::move(text)), Size(size), Weight(weight) {}

    // 直接套 Fluent type ramp 的一档（自带字号/字重/行高）。
    Label& UseType(const TypeStyle& s) {
        Size = s.size; Weight = s.weight; LineHeight = s.lineHeight;
        return *this;
    }

    D2D1_SIZE_F Desired(float availW, float availH) override;
    void Paint(PaintCtx& ctx) override;
    bool Focusable() const override { return Selectable && !Wrap; }
    CursorShape CursorAt(float, float) const override {
        return Selectable ? CursorShape::IBeam : CursorShape::Arrow;
    }
    void OnPressAt(float x, float y) override;
    void OnDrag(float x, float y) override;
    void OnDoubleClickAt(float x, float y) override;
    void OnKeyDown(int vk) override;

private:
    int selA_ = -1, selB_ = -1;
    int dragAnchor_ = -1;
    float TextOriginX() const;
    int IndexAtX(float x) const;
};

// 按钮。Primary 为主色实心，其余为描边。
class VCUI_API Button : public Widget {
public:
    std::wstring Text;
    std::wstring Glyph;       // Segoe MDL2 字符，可空
    bool Primary = false;
    bool Danger = false;      // 危险操作：悬停变红底白字
    float MinWidth = 0.f;

    Button() { H = 34.f; Interactive = true; }
    explicit Button(std::wstring text, bool primary = false);

    D2D1_SIZE_F Desired(float availW, float availH) override;
    void Paint(PaintCtx& ctx) override;
    // 空格 / 回车激活（Fluent 按钮的标准键盘行为）
    void OnKeyDown(int vk) override;
    CursorShape CursorAt(float, float) const override { return CursorShape::Hand; }
    bool Focusable() const override { return true; }
};

class VCUI_API Checkbox : public Widget {
public:
    std::wstring Text;
    bool On = false;
    float aOn = -1.f;
    Checkbox() { H = 26.f; Interactive = true; }
    explicit Checkbox(std::wstring text, bool on = false);

    D2D1_SIZE_F Desired(float availW, float availH) override;
    void Paint(PaintCtx& ctx) override;
    bool Update(float dt) override;
    void OnClick() override;
    void OnKeyDown(int vk) override;
    CursorShape CursorAt(float, float) const override { return CursorShape::Hand; }
    bool Focusable() const override { return true; }
    std::function<void(bool)> Changed;
};

class VCUI_API Switch : public Widget {
public:
    bool On = false;
    float aKnob = -1.f;   // 动画位置，< 0 表示未初始化
    Switch() { W = 40.f; H = 26.f; Interactive = true; }
    explicit Switch(bool on) : On(on) { W = 40.f; H = 26.f; Interactive = true; }

    D2D1_SIZE_F Desired(float, float) override;
    void Paint(PaintCtx& ctx) override;
    bool Update(float dt) override;
    void OnClick() override;
    void OnKeyDown(int vk) override;
    CursorShape CursorAt(float, float) const override { return CursorShape::Hand; }
    bool Focusable() const override { return true; }
    std::function<void(bool)> Changed;
};

// 单行输入。支持选区、剪贴板快捷键、撤销、输入法组合串与候选窗定位。
class VCUI_API Input : public Widget {
public:
    std::wstring Text;
    std::wstring Placeholder;
    int Caret = 0;
    int SelAnchor = 0;        // 与 Caret 一起构成选区（相等即无选区）
    float MaxWidth = 1e6f;
    bool Password = false;    // 只影响显示，Text 里仍是原文
    bool ReadOnly = false;    // 可选中 / 复制 / 滚动，但不能改
    int MaxLength = 0;        // 0 = 不限
    float RightPad = 12.f;    // 文本区右侧留白（复合控件要让出按钮时调大）
    std::function<bool(int)> KeyFilter;      // 返回 true 表示键已被外层消费
    std::function<bool(wchar_t)> CharFilter; // 返回 false 表示这个字符不能输入
    std::function<void(bool)> FocusChanged;  // 焦点变化（提交编辑用）

    Input();
    explicit Input(std::wstring placeholder);

    D2D1_SIZE_F Desired(float availW, float availH) override;
    void Paint(PaintCtx& ctx) override;
    bool Update(float dt) override;
    bool Focusable() const override { return true; }
    CursorShape CursorAt(float, float) const override { return CursorShape::IBeam; }
    void OnFocus(bool on) override;
    void OnChar(wchar_t c) override;
    void OnKeyDown(int vk) override;
    void OnClickAt(float x, float y) override;
    // 双击选词（Fluent / Win32 文本框的标准行为）
    void OnDoubleClickAt(float x, float y) override;
    void OnDrag(float x, float y) override;
    bool OnImeMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) override;
    bool ImeComposing() const { return imeActive_; }

    // 光标闪烁（由 Surface 的 530ms 定时器驱动，避免为了闪烁一直跑 60fps 帧循环）
    void ToggleCaret() { blinkOn_ = !blinkOn_; AnimDirty = true; }
    std::function<void(const std::wstring&)> Changed;
    std::function<void()> Submitted;

private:
    std::wstring comp_;       // 输入法组合串
    bool imeActive_ = false;
    std::vector<std::wstring> undoStack_;   // 多级撤销（连打时 700ms 内合并成一步）
    std::vector<std::wstring> redoStack_;
    unsigned long long lastEditMs_ = 0;
    bool lastEditTyping_ = false;
    float blinkT_ = 0.f;
    bool blinkOn_ = true;
    int dragAnchor_ = -1;

    std::wstring Display() const;      // 密码模式下换成等长圆点
    void PushUndo(bool typing);
    void Undo();
    void Redo();
    static bool IsWordChar(wchar_t c);
    int WordLeft(int pos) const;
    int WordRight(int pos) const;
    void ClampCaret();
    int SelLo() const { return Caret < SelAnchor ? Caret : SelAnchor; }
    int SelHi() const { return Caret < SelAnchor ? SelAnchor : Caret; }
    void DelSelection();
    int PosFromX(float x);
    void SyncCaretToIme(bool keepAnchor);
};

// 数字微调框：输入框 + 右侧上下步进按钮。支持直接输入、上下键 / PageUp / PageDown、
// 失焦或回车时按 Min/Max 夹紧并格式化；Wrap 打开时到端点会绕回。
class VCUI_API SpinButton : public Widget {
public:
    double Value = 0.0;
    double Min = 0.0;
    double Max = 100.0;
    double Step = 1.0;
    int Precision = 0;          // 小数位数，0 表示整数
    bool Wrap = false;
    bool ShowButtons = true;
    bool ReadOnly = false;

    SpinButton();
    SpinButton(double value, double min, double max, double step = 1.0, int precision = 0);

    D2D1_SIZE_F Desired(float availW, float availH) override;
    void LayoutChildren() override;
    void Paint(PaintCtx& ctx) override;

    // 外部改值；notify 为真时回调 Changed
    void SetValue(double v, bool notify = false);
    // 按 Step 走一格，mult 可给 10 表示 PageUp/PageDown
    void StepBy(int dir, int mult = 1);
    std::function<void(double)> Changed;

private:
    std::shared_ptr<Input> edit_;
    std::shared_ptr<Widget> up_, down_;
    void Init();
    void SyncText();
    bool ParseEdit(double& out) const;
    void Commit();
    void OnEditChanged();
};

// 0..1 滑动条，支持点击与拖拽。
class VCUI_API Slider : public Widget {
public:
    float Value = .42f;
    float aHoverScale = 0.f;
    Slider() { H = 34.f; Interactive = true; }
    explicit Slider(float v) : Value(v) { H = 34.f; Interactive = true; }

    D2D1_SIZE_F Desired(float availW, float availH) override;
    void Paint(PaintCtx& ctx) override;
    bool Update(float dt) override;
    void OnPress() override;
    // 按下即跳到该位置（Fluent 滑块行为），否则只能先按住再拖
    void OnPressAt(float x, float y) override;
    void OnDrag(float x, float y);
    // 方向键步进 1%（按住 Shift 10%），Home / End 到两端，PgUp / PgDn 10%
    void OnKeyDown(int vk) override;
    CursorShape CursorAt(float, float) const override { return CursorShape::Hand; }
    bool Focusable() const override { return true; }
    std::function<void(float)> Changed;
};

class VCUI_API Progress : public Widget {
public:
    float Value = .42f;
    float aVal = -1.f;
    // 不确定进度：一段 accent 在轨道里来回循环扫过，Value 不参与绘制。
    // 打开后控件每帧都标脏，所以所在页面会一直保持 60fps（没有别的动画时也不会睡）。
    bool Indeterminate = false;
    float Phase = 0.f;                  // 循环相位 0..1，Indeterminate 时按 dt 自走
    Progress() { H = 6.f; }
    explicit Progress(float v) : Value(v) { H = 6.f; }

    D2D1_SIZE_F Desired(float availW, float availH) override;
    void Paint(PaintCtx& ctx) override;
    bool Update(float dt) override;
};

// 分段的单选条。
class VCUI_API Segmented : public Widget {
public:
    std::vector<std::wstring> Items;
    int Active = 0;
    int Hot = -1;
    float aChip = -1.f;
    Segmented() { H = 32.f; Interactive = true; }
    explicit Segmented(std::vector<std::wstring> items, int active = 0);

    D2D1_SIZE_F Desired(float availW, float availH) override;
    void Paint(PaintCtx& ctx) override;
    bool Update(float dt) override;
    void OnClickAt(float x, float y) override;
    void OnHover(bool on) override;
    // 左右方向键切换段，Home / End 跳到首尾
    void OnKeyDown(int vk) override;
    CursorShape CursorAt(float, float) const override { return CursorShape::Hand; }
    bool Focusable() const override { return true; }
    std::function<void(int)> Changed;

private:
    std::vector<D2D1_RECT_F> SegRects(D2D1_RECT_F rc) const;
};

// 页内标签页：水平下划线指示 / 垂直侧边条；可带图标，超出宽度或高度时可滚动。
// NavigationView 管整页导航，Tablist 管一页里的同级分区。
class VCUI_API Tablist : public Widget {
public:
    std::vector<std::wstring> Items;
    std::vector<std::wstring> Glyphs;   // 可空；与 Items 一一对应
    int Selected = 0;
    int Hot = -1;
    bool Vertical = false;
    bool Scrollable = true;

    Tablist() { H = 40.f; Interactive = true; }
    explicit Tablist(std::vector<std::wstring> items, int selected = 0);

    D2D1_SIZE_F Desired(float availW, float availH) override;
    void Paint(PaintCtx& ctx) override;
    bool Update(float dt) override;
    void OnClickAt(float x, float y) override;
    void OnMouseMoveAt(float x, float y) override;
    void OnHover(bool on) override;
    void OnKeyDown(int vk) override;
    void OnWheel(float dy, float x, float y) override;
    CursorShape CursorAt(float, float) const override { return CursorShape::Hand; }
    bool Focusable() const override { return true; }
    bool WantsWheel() const override { return Scrollable && MaxOffset() > 0.f; }
    std::function<void(int)> Changed;

private:
    std::vector<D2D1_RECT_F> TabRects() const;
    int IndexAt(float x, float y) const;
    float MaxOffset() const;
    void Select(int index);
    void EnsureVisible(int index);
    float scroll_ = 0.f, targetScroll_ = 0.f;
    float indL_ = -1.f, indR_ = -1.f;   // 选中指示条的动画位置（内容坐标）
};

class VCUI_API Badge : public Widget {
public:
    std::wstring Text;
    enum Tone { Neutral, Accent, Success, Warning, Danger } ToneKind = Neutral;
    Badge() { H = 20.f; }
    explicit Badge(std::wstring text, Tone tone = Neutral);

    D2D1_SIZE_F Desired(float availW, float availH) override;
    void Paint(PaintCtx& ctx) override;
};

// 侧栏导航项（图标 + 文字 + 选中指示条）。
class VCUI_API NavItem : public Widget {
public:
    std::wstring Text;
    std::wstring Glyph;
    bool Active = false;
    NavItem() { H = 38.f; PL = 12.f; PR = 12.f; }
    explicit NavItem(std::wstring text, std::wstring glyph = L"");

    D2D1_SIZE_F Desired(float availW, float availH) override;
    void Paint(PaintCtx& ctx) override;
    CursorShape CursorAt(float, float) const override { return CursorShape::Hand; }
    void OnClick() override;
    // 回车 / 空格相当于点击（侧栏导航可以用键盘走）
    void OnKeyDown(int vk) override;
    bool Focusable() const override { return true; }
};

// 列表行：标题 + 副标题 + 右侧文字。
class VCUI_API ListRow : public Widget {
public:
    std::wstring Title, Sub, Right;
    bool Selected = false;
    ListRow() { H = 56.f; PL = 14.f; PR = 14.f; Interactive = true; }
    ListRow(std::wstring title, std::wstring sub, std::wstring right);

    D2D1_SIZE_F Desired(float availW, float availH) override;
    void Paint(PaintCtx& ctx) override;
    CursorShape CursorAt(float, float) const override { return CursorShape::Hand; }
};

// 图标按钮（Segoe MDL2 字形，后续换 SVG 只需替换绘制）。
class VCUI_API IconButton : public Widget {
public:
    std::wstring Glyph;
    float GlyphSize = 16.f;
    bool Ghost = true;
    IconButton() { W = 32.f; H = 32.f; Interactive = true; }
    explicit IconButton(std::wstring glyph, bool ghost = true);

    D2D1_SIZE_F Desired(float, float) override;
    void Paint(PaintCtx& ctx) override;
    CursorShape CursorAt(float, float) const override { return CursorShape::Hand; }
    bool Focusable() const override { return true; }
    void OnKeyDown(int vk) override;   // 空格 / 回车激活
};

// 下拉框：按钮部分自绘，菜单通过 Surface 的 Overlay 层显示。
class VCUI_API Dropdown : public Widget {
public:
    std::vector<std::wstring> Items;
    int Selected = 0;
    bool Open = false;
    float aOpen = 0.f;
    float MenuWidth = -1.f;   // < 0 取自身宽度

    Dropdown() { H = 34.f; FocusRing = false; }   // 展开/聚焦已有 accent 描边
    explicit Dropdown(std::vector<std::wstring> items, int selected = 0);

    D2D1_SIZE_F Desired(float availW, float availH) override;
    void Paint(PaintCtx& ctx) override;
    bool Update(float dt) override;
    CursorShape CursorAt(float, float) const override { return CursorShape::Hand; }
    bool Focusable() const override { return true; }
    void OnClickAt(float x, float y) override;
    // 空格 / 回车 / F4 展开或收起；展开时上下键换选中项（立即生效）
    void OnKeyDown(int vk) override;
    void CloseMenu();
    std::function<void(int)> Changed;

private:
    std::shared_ptr<Widget> menu_;
    std::shared_ptr<Widget> catcher_;   // 菜单展开时的全屏点击毯：点在菜单外只收菜单，不穿到下面
    std::vector<Widget*> menuRows_;   // 菜单项（弱引用式的裸指针，随 menu_ 一起销毁）
    Widget* menuScroll_ = nullptr;    // 选项超过可用高度时的滚动容器
    float aLinear = 0.f;              // 线性进度 0..1，驱动 aOpen 的 smoothstep
    void OpenMenu();
    void SyncMenuSelection();
    void EnsureMenuRowVisible(int index);
};

// 颜色选取器：饱和度/明度方块 + 色相条 + 十六进制输入 + 可选预设色板。
// 直接在页面上内嵌使用（不弹出），高度约 200；拖动方块或色相条实时回调 Changed。
class VCUI_API ColorPicker : public Widget {
public:
    D2D1_COLOR_F Color = Hex(0x0071EA);
    float SquareH = 150.f;      // 饱和度/明度方块高度
    float HueH = 14.f;          // 色相条高度
    float Spacing = 8.f;        // 各段间距
    bool ShowHex = true;        // 底部一行：当前色块 + #RRGGBB 输入
    std::vector<unsigned> Swatches;   // 预设色板（0xRRGGBB），非空时底部多一行圆点

    ColorPicker();
    explicit ColorPicker(D2D1_COLOR_F c);

    D2D1_SIZE_F Desired(float availW, float availH) override;
    void LayoutChildren() override;
    void Paint(PaintCtx& ctx) override;
    void OnPressAt(float x, float y) override;
    void OnDrag(float x, float y) override;
    void OnRelease(bool inside) override;
    CursorShape CursorAt(float, float) const override { return CursorShape::Hand; }

    // 外部改色（不触发 Changed）；notify 为真时回调
    void SetColor(D2D1_COLOR_F c, bool notify = false);
    std::function<void(D2D1_COLOR_F)> Changed;

private:
    float hue_ = 210.f, sat_ = 1.f, val_ = .92f;
    int drag_ = 0;                        // 0 无 / 1 方块 / 2 色相条
    std::shared_ptr<Input> hex_;
    void Init();
    D2D1_RECT_F SquareRc() const;
    D2D1_RECT_F HueRc() const;
    D2D1_RECT_F HexRc() const;
    D2D1_RECT_F SwatchRc() const;
    void Apply(float h, float s, float v, bool notify);
    void PickAt(float x, float y);
    void SyncHex();
};

// 一个图标：给一段 SVG path，按 Stroke 描边（Filled=true 时改填充）。
class VCUI_API SvgIcon : public Widget {
public:
    std::wstring Path;
    float IconSize = 14.f;       // 正方形边长；W/H>0 时以 W/H 为准
    float Stroke = 1.6f;
    bool Filled = false;
    D2D1_COLOR_F Color{ 0, 0, 0, 0 };   // a>0 时覆盖主题色

    D2D1_SIZE_F Desired(float availW, float availH) override;
    void Paint(PaintCtx& ctx) override;
};
// 加载中的转圈：一圈小点，最亮的一点随时间旋转（不需要路径几何，纯圆点）
class VCUI_API Spinner : public Widget {
public:
    float Size = 16.f;          // 直径
    float Dots = 8.f;           // 点个数
    float DotScale = 1.15f;     // 点半径 = Size/Dots * DotScale
    D2D1_COLOR_F Color{ 0, 0, 0, 0 };   // a == 0 时用主题强调色
    float Speed = 1.15f;        // 每秒圈数

    Spinner() { W = 16.f; H = 16.f; }
    explicit Spinner(float size) : Size(size) { W = size; H = size; }

    D2D1_SIZE_F Desired(float availW, float availH) override;
    bool Update(float dt) override;
    void Paint(PaintCtx& ctx) override;

private:
    float phase_ = 0.f;
};

// 骨架块：一条会呼吸的圆角占位，Delay 用来给多行错峰
class VCUI_API Skeleton : public Widget {
public:
    float Radius = 6.f;
    float Period = 1.4f;        // 一次呼吸的秒数
    float Delay = 0.f;          // 相对相位，0..Period
    D2D1_COLOR_F Base{ 0, 0, 0, 0 };    // a == 0 时按主题取"浅一档的灰"

    Skeleton() { H = 14.f; }
    explicit Skeleton(float h) { H = h; }

    D2D1_SIZE_F Desired(float availW, float availH) override;
    bool Update(float dt) override;
    void Paint(PaintCtx& ctx) override;

private:
    float t_ = 0.f;
};

// ---------------- 反馈类 ----------------

enum class InfoTone { Info, Success, Warning, Danger };

// 悬停提示气泡。一般不要直接 new，给控件设 Widget::Tooltip 即可。
class VCUI_API Tooltip : public Widget {
public:
    std::wstring Text;
    Tooltip() { H = 28.f; }
    D2D1_SIZE_F Desired(float availW, float availH) override;
    void Paint(PaintCtx& ctx) override;
};

// 提示条（Toast / InfoBar）：右上角堆叠、定时自动消失。
// 由 Surface::ShowInfoBar 创建并托管，不要手动挂到控件树。
class VCUI_API InfoBar : public Widget {
public:
    std::wstring Text;
    InfoTone ToneKind = InfoTone::Info;
    float LifeMs = 3000.f;      // 停留时长（悬停时暂停计时）
    bool Exiting = false;

    InfoBar() { Interactive = true; H = 52.f; }
    explicit InfoBar(std::wstring text, InfoTone tone = InfoTone::Info, float lifeMs = 3000.f);

    D2D1_SIZE_F Desired(float availW, float availH) override;
    void Paint(PaintCtx& ctx) override;
    bool Update(float dt) override;
    void OnClickAt(float x, float y) override;
    CursorShape CursorAt(float x, float y) const override;
    void StartExit();                        // 开始淡出，动画结束自我销毁

    std::function<void()> Closed;

private:
    float aIn = 0.f, aOut = 0.f;
    float baseX = 0.f;        // 目标 X，滑入动画在它上面偏移
    unsigned long long lastMs_ = 0;
    float holdMs_ = 0.f;      // 已停留时长（悬停不计）
    void TickClock();         // 由 Surface 的定时器推进计时（静止时也要走）
    friend class Surface;
};

struct DialogAction {
    std::wstring Text;
    bool Primary = false;
    bool Danger = false;
    std::function<void()> OnClick;    // 点击后先执行它，再关闭对话框
};

// 模态对话框：全屏压暗遮罩 + 居中卡片。用 Dialog::Open 打开，
// 点遮罩 / Esc 关闭（DismissOnScrim），按钮回调里可自行决定是否保留。
class VCUI_API Dialog : public Widget {
public:
    std::wstring Title, Message;
    std::vector<DialogAction> Actions;
    bool DismissOnScrim = true;
    float CardWidth = 420.f;
    std::function<void()> Closed;

    Dialog();
    D2D1_SIZE_F Desired(float availW, float availH) override;
    void LayoutChildren() override;
    void Paint(PaintCtx& ctx) override;
    void OnClickAt(float x, float y) override;
    bool Focusable() const override { return true; }
    void Close();

    // 打开即挂到 Surface 覆盖层最上方。actions 为空时给一个「确定」。
    static std::shared_ptr<Dialog> Open(Surface* host, std::wstring title, std::wstring message,
                                        std::vector<DialogAction> actions = {},
                                        bool dismissOnScrim = true, float cardWidth = 420.f);

private:
    std::shared_ptr<Widget> card_;
    float cardH_ = 0.f;
};

// 自绘标题栏：标题文字 + 可选顶栏导航 + 最小化 / 最大化 / 关闭（配合 Surface::SetCustomFrame）。
// 非按钮区域整体作为窗口拖动区（Caption），双击可最大化。
class VCUI_API TitleBar : public Widget {
public:
    std::wstring Title;
    float BtnWidth = 46.f;
    bool ShowMinimize = true;
    bool ShowMaximize = true;
    bool ShowClose = true;
    bool Fill = false;                        // 是否填 kp 底色；默认透明，跟页面背景融合
    std::function<bool()> OnCloseRequested;   // 返回 true 表示已自行处理（不执行默认关闭）

    // 顶栏导航：整栏（跟在标题右侧）或最小居中（默认跟随内容宽度居中）
    std::vector<std::wstring> NavItems;
    int NavIndex = 0;
    bool NavCentered = false;
    float NavGap = 4.f;
    std::function<void(int)> NavChanged;

    TitleBar();

    D2D1_SIZE_F Desired(float availW, float availH) override;
    void LayoutChildren() override;
    void Paint(PaintCtx& ctx) override;

private:
    std::shared_ptr<Widget> min_, max_, close_;
    std::vector<std::shared_ptr<Widget>> nav_;   // 与 NavItems 一一对应
    void SyncNav();
};

// ---------------- TextArea ----------------
// 多行输入：自动换行、竖向滚动、双击选词、多级撤销、IME 组合串跟随光标。
class VCUI_API TextArea : public Widget {
public:
    std::wstring Text;
    std::wstring Placeholder;
    float FontSize = 14.f;
    int Weight = 400;
    float MinHeight = 96.f;
    float Padding = 10.f;          // 文本四周内边距
    bool ReadOnly = false;
    int MaxLength = 0;
    int Caret = 0;
    int SelAnchor = 0;

    TextArea();
    explicit TextArea(std::wstring placeholder);

    D2D1_SIZE_F Desired(float availW, float availH) override;
    void Paint(PaintCtx& ctx) override;
    bool Update(float dt) override;
    bool Focusable() const override { return true; }
    CursorShape CursorAt(float, float) const override { return CursorShape::IBeam; }
    bool WantsWheel() const override { return true; }
    void OnWheel(float dy, float x, float y) override;
    void OnFocus(bool on) override;
    void OnChar(wchar_t c) override;
    void OnKeyDown(int vk) override;
    void OnClickAt(float x, float y) override;
    void OnDoubleClickAt(float x, float y) override;
    void OnDrag(float x, float y) override;
    bool OnImeMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) override;
    bool ImeComposing() const { return imeActive_; }
    void ToggleCaret() { blinkOn_ = !blinkOn_; AnimDirty = true; }

    std::function<void(const std::wstring&)> Changed;

private:
    std::wstring comp_;
    bool imeActive_ = false;
    float scroll_ = 0.f, targetScroll_ = 0.f;
    float blinkT_ = 0.f;
    bool blinkOn_ = true;
    int dragAnchor_ = -1;
    std::vector<std::wstring> undoStack_, redoStack_;
    unsigned long long lastEditMs_ = 0;
    bool lastEditTyping_ = false;

    IDWriteTextLayout* Lay(float width) const;
    float ContentH() const;
    float ViewH() const;
    int SelLo() const { return Caret < SelAnchor ? Caret : SelAnchor; }
    int SelHi() const { return Caret < SelAnchor ? SelAnchor : Caret; }
    void ClampCaret();
    void DelSelection();
    void PushUndo(bool typing);
    void Undo();
    void Redo();
    static bool IsWordChar(wchar_t c);
    int WordLeft(int pos) const;
    int WordRight(int pos) const;
    int PosFromPoint(float x, float y) const;
    void MoveLine(int dir, bool extend);
    void LineEdge(bool end, bool extend);
    void EnsureCaretVisible();
};

// ---------------- 单选 / 切换 / 超链接 / 分裂按钮 ----------------

class VCUI_API RadioButton : public Widget {
public:
    std::wstring Text;
    bool Checked = false;
    std::function<void(bool)> Changed;

    RadioButton() { H = 32.f; Interactive = true; FocusRing = false; }
    explicit RadioButton(std::wstring text, bool checked = false);

    D2D1_SIZE_F Desired(float availW, float availH) override;
    void Paint(PaintCtx& ctx) override;
    bool Focusable() const override { return true; }
    CursorShape CursorAt(float, float) const override { return CursorShape::Hand; }
    void OnClick() override;
    void OnKeyDown(int vk) override;

private:
    float aCheck = 0.f;
};

class VCUI_API ToggleButton : public Widget {
public:
    std::wstring Text;
    std::wstring Glyph;
    bool Checked = false;
    bool Primary = false;
    std::function<void(bool)> Changed;

    ToggleButton() { H = 34.f; Interactive = true; }
    explicit ToggleButton(std::wstring text, bool checked = false);

    D2D1_SIZE_F Desired(float availW, float availH) override;
    void Paint(PaintCtx& ctx) override;
    void OnClick() override;
    void OnKeyDown(int vk) override;

private:
    float aCheck = 0.f;
};

class VCUI_API HyperlinkButton : public Widget {
public:
    std::wstring Text;
    float Size = 14.f;

    HyperlinkButton() { H = 22.f; Interactive = true; FocusRing = false; }
    explicit HyperlinkButton(std::wstring text);

    D2D1_SIZE_F Desired(float availW, float availH) override;
    void Paint(PaintCtx& ctx) override;
    CursorShape CursorAt(float, float) const override { return CursorShape::Hand; }
};

class VCUI_API SplitButton : public Widget {
public:
    std::wstring Text;
    std::wstring Glyph;                     // 主按钮可选图标
    std::vector<std::wstring> Items;        // 下拉菜单项
    bool Primary = false;
    std::function<void()> Clicked;          // 点主按钮
    std::function<void(int)> ItemChosen;    // 点菜单项

    SplitButton() { H = 34.f; Interactive = true; }
    SplitButton(std::wstring text, std::vector<std::wstring> items);

    D2D1_SIZE_F Desired(float availW, float availH) override;
    void Paint(PaintCtx& ctx) override;
    void OnClickAt(float x, float y) override;

private:
    float SplitW() const { return 30.f; }
};

// ---------------- 菜单 ----------------
struct MenuItem {
    std::wstring Text;
    std::wstring Glyph;
    std::wstring Shortcut;
    bool Separator = false;
    bool Enabled = true;
    bool Danger = false;
};

// 浮层菜单：卡片 + 行高亮 + 快捷键提示。用 Menu::Open 打开；
// 点菜单外 / Esc 关闭；子项用 Items 平铺（支持分隔线和禁用项）。
class VCUI_API Menu : public Widget {
public:
    std::vector<MenuItem> Items;
    float MinWidth = 190.f;
    std::function<void(int)> Chosen;

    Menu();
    explicit Menu(std::vector<MenuItem> items);

    static void Open(std::shared_ptr<Menu> menu, Widget* owner, float x, float y);
    void Close();
    bool IsOpen() const { return open_; }

    D2D1_SIZE_F Desired(float availW, float availH) override;
    void Paint(PaintCtx& ctx) override;
    bool Update(float dt) override;
    bool Focusable() const override { return true; }
    CursorShape CursorAt(float, float) const override;
    void OnClickAt(float x, float y) override;
    void OnMouseMoveAt(float x, float y) override;
    void OnHover(bool) override;
    void OnKeyDown(int vk) override;

private:
    void Measure();
    int RowAt(float x, float y) const;
    void MoveSel(int dir);
    void Activate(int index);
    void BuildCatcher();

    std::shared_ptr<Widget> catcher_;
    Widget* owner_ = nullptr;
    float rowH_ = 32.f, pad_ = 4.f;
    float menuW_ = 190.f, menuH_ = 0.f;
    int sel_ = -1;
    float aIn_ = 0.f;
    bool open_ = false;
    friend class SplitButton;
};

// ---------------- 命令栏 ----------------
struct CommandItem {
    std::wstring Text;
    std::wstring Glyph;
    bool Enabled = true;
    bool Separator = false;
    bool Toggle = false;
    bool Checked = false;
};

class VCUI_API CommandBar : public Widget {
public:
    std::vector<CommandItem> Items;
    std::function<void(int)> Command;

    CommandBar() { H = 40.f; Interactive = true; FocusRing = false; }
    explicit CommandBar(std::vector<CommandItem> items);

    D2D1_SIZE_F Desired(float availW, float availH) override;
    void Paint(PaintCtx& ctx) override;
    void OnClickAt(float x, float y) override;
    void OnMouseMoveAt(float x, float y) override;
    CursorShape CursorAt(float, float) const override;

private:
    std::vector<float> widths_;
    void Measure();
    int ItemAt(float x) const;
    int hot_ = -1;
};

// ---------------- 导航视图 ----------------
// 面包屑：路径层级导航。最后一项是当前页（不可点），点击前面的层级回调索引。
// 宽度不够时自动收成「第一项 / … / 末尾几项」，不会把最后一项挤掉。
class VCUI_API Breadcrumb : public Widget {
public:
    std::vector<std::wstring> Items;
    float Gap = 6.f;
    int Hot = -1;
    Breadcrumb() { H = 24.f; Interactive = true; }
    explicit Breadcrumb(std::vector<std::wstring> items);

    D2D1_SIZE_F Desired(float availW, float availH) override;
    void Paint(PaintCtx& ctx) override;
    void OnClickAt(float x, float y) override;
    void OnMouseMoveAt(float x, float y) override;
    void OnHover(bool on) override;
    CursorShape CursorAt(float x, float y) const override;
    std::function<void(int)> Clicked;

private:
    // index = -1 表示收起的省略号项
    std::vector<std::pair<int, D2D1_RECT_F>> Crumbs() const;
    int IndexAt(float x, float y) const;
};

class VCUI_API NavigationView : public Widget {
public:
    std::vector<std::wstring> Items;
    std::vector<std::wstring> Glyphs;       // 与 Items 对齐，可空
    int Selected = 0;
    bool PaneOpen = true;
    float PaneWidth = 216.f;
    bool ShowSearch = true;
    std::wstring SearchPlaceholder = L"搜索";
    std::function<void(int)> Changed;
    std::function<std::shared_ptr<Widget>(int)> BuildPage;

    NavigationView();
    explicit NavigationView(std::vector<std::wstring> items);

    D2D1_SIZE_F Desired(float availW, float availH) override;
    void LayoutChildren() override;
    bool Update(float dt) override;
    void SetPage(std::shared_ptr<Widget> page);
    void Select(int index);

private:
    void RebuildPane();
    bool Match(const std::wstring& s, const std::wstring& filter) const;

    std::shared_ptr<Widget> pane_;
    std::shared_ptr<Widget> listHost_;
    std::shared_ptr<Widget> content_;
    std::shared_ptr<Input> search_;
    std::shared_ptr<class NavGlyphButton> hamburger_;
    std::vector<std::shared_ptr<Widget>> rows_;
    float aPane_ = 1.f;
    std::wstring filter_;
};

// ---------------- 表格 ----------------
struct TableColumn {
    std::wstring Title;
    float Width = -1.f;          // < 0 表示弹性列，平分剩余宽度
    HAlign Align = HAlign::Left;
    bool Sortable = true;
};

class VCUI_API Table : public Widget {
public:
    std::vector<TableColumn> Columns;
    std::vector<std::vector<std::wstring>> Rows;
    int SortColumn = -1;
    bool SortAsc = true;
    int Selected = -1;
    std::function<void(int)> RowClicked;
    std::function<void(int, bool)> Sorted;

    Table();
    D2D1_SIZE_F Desired(float availW, float availH) override;
    void LayoutChildren() override;
    void Paint(PaintCtx& ctx) override;
    void OnClickAt(float x, float y) override;
    void OnMouseMoveAt(float x, float y) override;
    CursorShape CursorAt(float, float) const override;
    void SetRows(std::vector<std::vector<std::wstring>> rows);
    void Sort(int column, bool ascending);

private:
    void SyncRows();
    void RecomputeWidths(float total);
    int ColumnAt(float x) const;
    int HitRow(float y) const;

    std::shared_ptr<class VirtualList> list_;
    std::vector<float> colW_;
    float rowH_ = 36.f, headerH_ = 38.f;
    int hotCol_ = -1;
    friend class TableRow;
};

// ---------------- 折叠面板 / 设置卡片 ----------------
class VCUI_API Expander : public Widget {
public:
    std::wstring Header;
    std::shared_ptr<Widget> Body;
    bool Expanded = false;
    float HeaderH = 44.f;
    std::function<void(bool)> Changed;

    Expander();
    explicit Expander(std::wstring header, std::shared_ptr<Widget> body = nullptr);

    D2D1_SIZE_F Desired(float availW, float availH) override;
    void LayoutChildren() override;
    void Paint(PaintCtx& ctx) override;
    bool Update(float dt) override;
    bool Focusable() const override { return true; }
    CursorShape CursorAt(float, float) const override { return CursorShape::Hand; }
    void OnClickAt(float x, float y) override;
    void OnKeyDown(int vk) override;

private:
    float aExp_ = 0.f;
};

class VCUI_API SettingsCard : public Widget {
public:
    std::wstring Title;
    std::wstring Description;
    std::wstring Glyph;
    std::shared_ptr<Widget> Action;     // 右侧控件（开关 / 下拉 / 按钮）
    bool Clickable = true;
    std::function<void()> Clicked;

    SettingsCard();
    SettingsCard(std::wstring title, std::wstring description,
                 std::shared_ptr<Widget> action = nullptr);

    D2D1_SIZE_F Desired(float availW, float availH) override;
    void LayoutChildren() override;
    void Paint(PaintCtx& ctx) override;
    bool Focusable() const override { return Clickable; }
    CursorShape CursorAt(float, float) const override {
        return Clickable ? CursorShape::Hand : CursorShape::Arrow;
    }
    void OnClick();
};

// ---------------- 图片 / 头像 ----------------
class VCUI_API Image : public Widget {
public:
    enum class FitMode { Contain, Cover, Fill };

    std::wstring Source;            // 本地文件路径（png/jpg/bmp/gif 首帧）
    FitMode Fit = FitMode::Contain;
    float Radius = 0.f;             // 圆角裁剪，0 = 直角
    bool Async = true;              // 后台解码，解码完自动重绘
    bool KeepAspect = true;

    Image();
    explicit Image(std::wstring source);

    D2D1_SIZE_F Desired(float availW, float availH) override;
    void Paint(PaintCtx& ctx) override;
    bool Update(float dt) override;

private:
    struct Load;
    std::shared_ptr<Load> load_;
    Microsoft::WRL::ComPtr<ID2D1Bitmap1> bmp_;
    ID2D1DeviceContext* bmpDc_ = nullptr;
    void EnsureSource();
    void EnsureBitmap();
};

class VCUI_API Avatar : public Widget {
public:
    std::wstring Name;              // 用于取首字母
    std::wstring Source;            // 有图片就优先显示
    float Size = 32.f;
    bool Circle = true;

    Avatar();
    Avatar(std::wstring name, std::wstring source);

    D2D1_SIZE_F Desired(float availW, float availH) override;
    void LayoutChildren() override;
    void Paint(PaintCtx& ctx) override;

private:
    std::shared_ptr<Image> img_;
    std::wstring Initials() const;
};

// ---------------- 富文本 ----------------
struct RichRun {
    std::wstring Text;
    int Weight = -1;                      // -1 跟随父级
    D2D1_COLOR_F Color{ 0, 0, 0, 0 };     // alpha=0 用主题色
    bool Underline = false;
    bool Link = false;
    std::function<void()> Clicked;
};

class VCUI_API RichText : public Widget {
public:
    std::vector<RichRun> Runs;
    float Size = 14.f;
    float LineHeight = 0.f;
    bool Wrap = true;
    HAlign Align = HAlign::Left;

    RichText() = default;
    explicit RichText(std::vector<RichRun> runs);

    D2D1_SIZE_F Desired(float availW, float availH) override;
    void Paint(PaintCtx& ctx) override;
    CursorShape CursorAt(float x, float y) const override;
    void OnClickAt(float x, float y) override;
    void OnMouseMoveAt(float x, float y) override;

private:
    Microsoft::WRL::ComPtr<IDWriteTextLayout> Lay(float width, HAlign ha, std::wstring* joined) const;
    std::wstring Joined() const;
    int RunAt(float x, float y) const;
    mutable int hoverRun_ = -1;
};

} // namespace vcui
