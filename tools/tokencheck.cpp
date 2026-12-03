// Copyright 2026 XGstudio
// SPDX-License-Identifier: Apache-2.0

// Token 对比度自检：把两套色板 × 浅/深下的关键组合算一遍 WCAG 对比度。
// 退出码 2 = 有正文级 token 不达标。

#include <vcui/Color.h>
#include <cmath>
#include <cstdio>

using namespace vcui;

static float Lin(float c) {
    return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
}

static float Luminance(D2D1_COLOR_F c) {
    return 0.2126f * Lin(c.r) + 0.7152f * Lin(c.g) + 0.0722f * Lin(c.b);
}

static float Contrast(D2D1_COLOR_F a, D2D1_COLOR_F b) {
    float la = Luminance(a), lb = Luminance(b);
    if (la < lb) std::swap(la, lb);
    return (la + 0.05f) / (lb + 0.05f);
}

static int fails = 0;

static void Check(const char* pal, const char* mode, const char* what,
                  D2D1_COLOR_F fg, D2D1_COLOR_F bg, float need) {
    float c = Contrast(fg, bg);
    bool ok = c >= need;
    if (!ok) ++fails;
    printf("%-8s %-6s %-22s %5.2f:1  (>= %.1f)  %s\n", pal, mode, what, c, need,
           ok ? "ok" : "FAIL");
}

int main() {
    struct Case { Palette p; const char* name; };
    Case cases[] = { { Palette::Microsoft, "Microsoft" }, { Palette::GitHub, "GitHub" } };

    for (const auto& c : cases) {
        for (int dark = 0; dark <= 1; ++dark) {
            Tokens t = GetTokens(c.p, dark != 0);
            const char* mode = dark ? "dark" : "light";
            Check(c.name, mode, "text primary / kp", t.wz, t.kp, 7.0f);
            Check(c.name, mode, "text primary / bj", t.wz, t.bj, 7.0f);
            Check(c.name, mode, "text secondary / kp", t.text2, t.kp, 4.5f);
            Check(c.name, mode, "text secondary / bj", t.text2, t.bj, 4.5f);
            Check(c.name, mode, "onAccent / accent", t.onAccent, t.accent, 4.5f);
        }
    }

    printf("\n%s（%d 项不达标）\n", fails ? "FAILED" : "PASSED", fails);
    return fails ? 2 : 0;
}
