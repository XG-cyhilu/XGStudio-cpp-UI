// 离屏渲染自检：D3D11 → D2D DeviceContext → 纹理 → PNG。
// 不开窗口，不占桌面；用于新控件的视觉回归。
#include "vcui/vcui.h"

#include <d2d1_1.h>
#include <d3d11.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <cstdio>
#include <cmath>
#include <string>

using namespace vcui;
using Microsoft::WRL::ComPtr;

static ComPtr<IWICImagingFactory> g_wic;

static bool SavePng(ID3D11Device* dev, ID3D11DeviceContext* ctx, ID3D11Texture2D* tex,
                    const wchar_t* path, int w, int h) {
    D3D11_TEXTURE2D_DESC td{};
    tex->GetDesc(&td);
    td.Usage = D3D11_USAGE_STAGING;
    td.BindFlags = 0;
    td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    td.MiscFlags = 0;
    ComPtr<ID3D11Texture2D> stage;
    if (FAILED(dev->CreateTexture2D(&td, nullptr, &stage))) return false;
    ctx->CopyResource(stage.Get(), tex);

    D3D11_MAPPED_SUBRESOURCE map{};
    if (FAILED(ctx->Map(stage.Get(), 0, D3D11_MAP_READ, 0, &map))) return false;

    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapEncoder> enc;
    ComPtr<IWICBitmapFrameEncode> frame;
    HRESULT hr = g_wic->CreateStream(&stream);
    hr = stream->InitializeFromFilename(path, GENERIC_WRITE);
    if (FAILED(hr)) { ctx->Unmap(stage.Get(), 0); return false; }
    if (FAILED(g_wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &enc))) {
        ctx->Unmap(stage.Get(), 0);
        return false;
    }
    enc->Initialize(stream.Get(), WICBitmapEncoderNoCache);
    enc->CreateNewFrame(&frame, nullptr);
    frame->Initialize(nullptr);
    frame->SetSize((UINT)w, (UINT)h);
    WICPixelFormatGUID fmt = GUID_WICPixelFormat32bppBGRA;
    frame->SetPixelFormat(&fmt);
    frame->WritePixels((UINT)h, map.RowPitch, map.RowPitch * (UINT)h, (BYTE*)map.pData);
    frame->Commit();
    enc->Commit();
    ctx->Unmap(stage.Get(), 0);
    return true;
}

int wmain() {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    CoCreateInstance(CLSID_WICImagingFactory2, nullptr, CLSCTX_INPROC_SERVER,
                     IID_PPV_ARGS(&g_wic));

    int W = 1180, H = 760;
    // 物理像素倍率：VCUI_RENDER_SCALE=1.25 时按 120 DPI 渲染，验证像素对齐。
    float scale = 1.f;
    wchar_t sbuf[32]{};
    if (GetEnvironmentVariableW(L"VCUI_RENDER_SCALE", sbuf, 32) > 0) {
        float s = (float)_wtof(sbuf);
        if (s >= .5f && s <= 4.f) scale = s;
    }
    int PW = (int)std::lround(W * scale), PH = (int)std::lround(H * scale);
    float rdpi = 96.f * scale;
    D3D_FEATURE_LEVEL fl = D3D_FEATURE_LEVEL_11_0;
    ComPtr<ID3D11Device> dev;
    ComPtr<ID3D11DeviceContext> ctx;
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0,
                                   D3D11_SDK_VERSION, &dev, &fl, &ctx);
    if (FAILED(hr))
        hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0,
                               D3D11_SDK_VERSION, &dev, &fl, &ctx);
    if (FAILED(hr)) { wprintf(L"D3D11CreateDevice failed 0x%08X\n", (unsigned)hr); return 1; }

    D3D11_TEXTURE2D_DESC td{};
    td.Width = (UINT)PW; td.Height = (UINT)PH; td.MipLevels = 1; td.ArraySize = 1;
    td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_DEFAULT;
    td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11Texture2D> tex;
    if (FAILED(dev->CreateTexture2D(&td, nullptr, &tex))) return 1;

    ComPtr<IDXGISurface> surf;
    tex.As(&surf);
    ComPtr<ID2D1Factory1> d2fac;
    D2D1_FACTORY_OPTIONS fo{};
    D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), &fo, (void**)&d2fac);
    ComPtr<ID2D1Device> d2dev;
    {
        ComPtr<IDXGIDevice> dxgiDev;
        dev.As(&dxgiDev);
        HRESULT hrd = d2fac->CreateDevice(dxgiDev.Get(), &d2dev);
        if (FAILED(hrd)) {
            wprintf(L"CreateDevice failed 0x%08X fl=%d\n", (unsigned)hrd, (int)fl);
            return 1;
        }
    }
    ComPtr<ID2D1DeviceContext> dc;
    d2dev->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &dc);
    D2D1_BITMAP_PROPERTIES1 bp = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_TARGET,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), rdpi, rdpi);
    ComPtr<ID2D1Bitmap1> target;
    if (FAILED(dc->CreateBitmapFromDxgiSurface(surf.Get(), bp, &target))) {
        wprintf(L"CreateBitmapFromDxgiSurface failed\n");
        return 1;
    }
    dc->SetTarget(target.Get());
    dc->SetDpi(rdpi, rdpi);

    ComPtr<IDWriteFactory> dw;
    DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown**)&dw);

    Gfx g;
    g.factory = d2fac;
    g.dwrite = dw;
    g.d3d = dev;
    g.d3dCtx = ctx;
    g.d2dDevice = d2dev;
    g.dc = dc;
    g.rt = dc;
    g.layer = target;
    g.dpi_ = rdpi;
    g.family = L"Microsoft YaHei";

    Tokens t = GetTokens(Palette::Microsoft, false);
    Metrics m = GetMetrics();
    PaintCtx pctx{ g, t, m, 1.f, 0.f };

    auto root = std::make_shared<Absolute>();
    root->W = (float)W;
    root->H = (float)H;
    root->Bg = t.bj;

    auto abs = [&](std::shared_ptr<Widget> w, float x, float y, float ww, float hh) {
        w->X = x; w->Y = y; w->W = ww; w->H = hh;
        root->Add(w);
        return w;
    };

    // 标题
    auto title = std::make_shared<Label>(L"Fluent 2 · 第三批控件（离屏渲染）");
    title->W = 600; title->H = 30;
    auto tv = std::make_shared<Label>(L"TextArea / Menu / CommandBar / NavigationView / Table / Expander / SettingsCard / Image / Avatar / RichText");
    tv->Size = 12; tv->Color = t.text2; tv->W = 760; tv->H = 22;
    abs(title, 24, 14, 620, 30);
    abs(tv, 24, 44, 780, 22);

    // 左列
    auto ta = std::make_shared<TextArea>(L"输入多行文本，Enter 换行，Ctrl+Z 撤销…");
    ta->Text = L"第一行：多行输入支持自动换行、\n鼠标拖选、双击选词。\n第三行用于检查滚动和光标位置。";
    ta->W = 350; ta->H = 128;
    abs(ta, 24, 84, 350, 128);

    auto radio1 = std::make_shared<RadioButton>(L"按频率", true);
    auto radio2 = std::make_shared<RadioButton>(L"按时间");
    auto radio3 = std::make_shared<RadioButton>(L"手动");
    radio1->W = radio2->W = radio3->W = 100; radio1->H = radio2->H = radio3->H = 30;
    {
        auto row = HBox(6.f);
        row->W = 340; row->H = 30;
        row->Add(radio1); row->Add(radio2); row->Add(radio3);
        abs(row, 24, 224, 340, 30);
    }

    auto tg = std::make_shared<ToggleButton>(L"自动同步");
    tg->Checked = true; tg->Glyph = L"\uE895";
    auto hl = std::make_shared<HyperlinkButton>(L"查看更新日志");
    abs(tg, 24, 262, 120, 34);
    abs(hl, 156, 268, 120, 22);

    auto split = std::make_shared<SplitButton>(L"导出", std::vector<std::wstring>{ L"导出为 PNG", L"导出为 SVG" });
    abs(split, 24, 308, 130, 34);

    auto cmd = std::make_shared<CommandBar>(std::vector<CommandItem>{
        CommandItem{ L"运行", L"\uE768" },
        CommandItem{ L"停止", L"\uE71A", true, false, false, false },
        CommandItem{ L"", L"", true, true },
        CommandItem{ L"同步", L"\uE895", true, false, true, true },
    });
    abs(cmd, 170, 306, 210, 40);

    auto exp = std::make_shared<Expander>(L"高级选项", nullptr);
    exp->Expanded = true;
    {
        auto body = VBox(6.f);
        auto l1 = std::make_shared<Label>(L"• 启用硬件加速（D3D11 / 不是 WARP）");
        auto l2 = std::make_shared<Label>(L"• 关闭窗口时保留缓存目录");
        l1->Size = 12; l2->Size = 12;
        body->Add(l1); body->Add(l2);
        body->W = 310; body->H = 44;
        exp->Body = body;
        exp->Add(body);
        body->Parent = exp.get();
    }
    exp->Update(1.f);
    abs(exp, 24, 356, 350, 100);

    auto card = std::make_shared<SettingsCard>(L"深色模式", L"跟随系统或手动切换主题", nullptr);
    card->Glyph = L"\uE706";
    auto sw = std::make_shared<Switch>();
    card->Action = sw;
    card->Add(sw);
    abs(card, 24, 470, 350, 68);

    // 中列：表格
    auto table = std::make_shared<Table>();
    table->Columns = {
        { L"文件名", -1.f, HAlign::Left, true },
        { L"大小", 72.f, HAlign::Right, true },
        { L"状态", 80.f, HAlign::Center, true },
        { L"修改时间", 110.f, HAlign::Left, true },
    };
    table->Rows = {
        { L"vcui.lib", L"1.2 MB", L"完成", L"12-03 09:12" },
        { L"VCUIFrameDemo.exe", L"842 KB", L"完成", L"12-03 09:14" },
        { L"rasterize.cpp", L"18 KB", L"编译中", L"12-03 09:20" },
        { L"tokencheck.exe", L"96 KB", L"完成", L"12-02 22:41" },
        { L"Controls.Extra.cpp", L"31 KB", L"新增", L"12-03 09:31" },
        { L"screenshot.png", L"2.0 MB", L"完成", L"12-01 18:03" },
    };
    table->Selected = 2;
    table->Sort(0, true);
    abs(table, 396, 84, 372, 300);

    auto rich = std::make_shared<RichText>();
    rich->Size = 14;
    rich->Runs = {
        RichRun{ L"富文本：", 600 },
        RichRun{ L"这是正文，", -1 },
        RichRun{ L"加粗", 700 },
        RichRun{ L"，", -1 },
        RichRun{ L"强调色", -1, Hex(0x8764B8) },
        RichRun{ L"，还有 ", -1 },
        RichRun{ L"链接", -1, D2D1_COLOR_F{ 0, 0, 0, 0 }, false, true, []() {} },
        RichRun{ L"。", -1 },
    };
    abs(rich, 396, 396, 372, 70);

    auto img = std::make_shared<Image>(L"D:\\XGstudio\\VCUI\\docs\\controls-showcase.png");
    img->Async = false;
    img->Fit = Image::FitMode::Cover;
    img->Radius = 8.f;
    abs(img, 396, 470, 240, 130);

    auto av = std::make_shared<Avatar>(L"XG Studio", L"");
    abs(av, 652, 470, 32, 32);

    auto av2 = std::make_shared<Avatar>(L"大肥鱼", L"");
    av2->Size = 40.f;
    abs(av2, 700, 470, 40, 40);

    // 右列：导航 + 菜单
    auto nav = std::make_shared<NavigationView>(
        std::vector<std::wstring>{ L"主页", L"控件库", L"布局", L"主题", L"关于" });
    nav->Glyphs = { L"\uE80F", L"\uE8B8", L"\uE8A9", L"\uE790", L"\uE946" };
    nav->Selected = 1;
    nav->BuildPage = [&t](int idx) {
        auto l = std::make_shared<Label>(idx == 1 ? L"控件库页面内容" : L"页面内容");
        l->Size = 16;
        return l;
    };
    nav->Select(1);
    abs(nav, 796, 84, 360, 380);

    auto menu = std::make_shared<Menu>(std::vector<MenuItem>{
        MenuItem{ L"新建窗口", L"\uE710", L"Ctrl+N" },
        MenuItem{ L"打开项目", L"\uE8E5", L"Ctrl+O" },
        MenuItem{ L"", L"", L"", true },
        MenuItem{ L"关闭全部", L"\uE711" },
        MenuItem{ L"删除", L"\uE74D", L"Del", false, true, true },
    });
    menu->W = 220;
    menu->H = menu->Desired(220, 100).height;
    menu->Update(1.f);
    abs(menu, 796, 490, 220, menu->H);

    std::function<void(Widget*)> inject = [&](Widget* w) {
        w->GFX = &g;
        for (auto& k : w->Children()) inject(k.get());
    };
    inject(root.get());
    root->Arrange(D2D1_RECT_F{ 0, 0, (float)W, (float)H });

    dc->BeginDraw();
    dc->Clear(D2D1::ColorF(0, 1.f));
    if (!GetEnvironmentVariableW(L"VCUI_NOPAINT", nullptr, 0)) root->PaintTree(pctx);

    dc->EndDraw();

    wchar_t out[512] = L"D:\\XGstudio\\VCUI\\.build\\rendercheck.png";
    if (GetEnvironmentVariableW(L"VCUI_RENDER_OUT", out, 512) == 0)
        wcscpy_s(out, L"D:\\XGstudio\\VCUI\\.build\\rendercheck.png");
    bool ok = SavePng(dev.Get(), ctx.Get(), tex.Get(), out, PW, PH);
    wprintf(L"%s  %s  (%dx%d, dpi=%.0f)\n", ok ? L"saved" : L"FAILED", out, PW, PH, rdpi);

    // 顺带打印几个控件的几何，便于无图核对
    auto pr = [](const wchar_t* n, Widget* w) {
        D2D1_RECT_F f = w->Frame();
        wprintf(L"%-14s x=%.0f y=%.0f w=%.0f h=%.0f\n", n, f.left, f.top,
                f.right - f.left, f.bottom - f.top);
    };
    pr(L"TextArea", ta.get());
    pr(L"Table", table.get());
    pr(L"NavigationView", nav.get());
    pr(L"Menu", menu.get());
    pr(L"RichText", rich.get());
    pr(L"Expander", exp.get());
    pr(L"SettingsCard", card.get());
    return ok ? 0 : 1;
}


















