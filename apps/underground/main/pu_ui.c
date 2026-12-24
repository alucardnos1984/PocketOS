/*
 * Pocket Underground - the interface's look (see pu_ui.h)
 */
#include "pu_ui.h"

#include "pu_util.h"

/* the panel's rows: dark glass, each row shortened where a corner is cut */
void pu_ui_panel(pu_surface_t *s, int x, int y, int w, int h, int u, uint16_t accent)
{
    if (w <= 0 || h <= 0) return;
    int cut = PU_MIN(PU_MAX(2, 3 * u), h / 3);
    for (int r = 0; r < h; r++) {
        int l = 0, rr = 0;
        if (r < cut) rr = cut - r;                 /* the top-right corner */
        if (r >= h - cut) l = r - (h - cut) + 1;   /* the bottom-left corner */
        int x0 = x + l, x1 = x + w - rr;
        if (x1 <= x0) continue;
        pu_shade(s, x0, y + r, x1 - x0, 1, PU_UI_C_PANEL);
        pu_shade(s, x0, y + r, x1 - x0, 1, PU_UI_C_PANEL);     /* 75 %: readable over the road */
    }
    if (!accent) return;
    int t = PU_MAX(1, u / 2);
    /* the neon edge along the top, running down the cut */
    pu_rect(s, x, y, w - cut, t, accent);
    for (int i = 0; i < cut; i++) pu_rect(s, x + w - cut + i, y + i, 1, t, accent);
    /* a dimmer line under it, the glass's highlight */
    pu_rect(s, x, y + t, w - cut, 1, pu_mix565(accent, PU_UI_C_PANEL, 170));
    /* the tick on the bottom-left cut */
    for (int i = 0; i < cut; i++) pu_rect(s, x + i, y + h - cut + i, 1, t, pu_mix565(accent, PU_UI_C_PANEL, 90));
}

void pu_ui_meter(pu_surface_t *s, int x, int y, int w, int h, float frac, int segs, uint16_t on, float warn,
                 uint16_t warn_c)
{
    if (segs < 1 || w < segs) return;
    int lit = (int)(PU_CLAMP(frac, 0.0f, 1.0f) * (float)segs + 0.5f);
    int bw = w / segs;
    int gap = bw >= 4 ? 1 : 0;
    for (int i = 0; i < segs; i++) {
        float at = (float)(i + 1) / (float)segs;
        uint16_t c = at > warn ? warn_c : on;
        uint16_t off = pu_mix565(c, PU_UI_C_PANEL, 205);
        int bx = x + i * bw;
        if (i < lit) {
            pu_rect(s, bx, y, bw - gap, h, c);
            pu_rect(s, bx, y, bw - gap, PU_MAX(1, h / 4), pu_mix565(c, 0xFFFF, 110));    /* the lit top */
        } else {
            pu_rect(s, bx, y, bw - gap, h, off);
        }
    }
}

static const uint32_t TIER_C[5] = { 0x8A8094, 0x4CB0FF, 0x4CFF7A, 0xFFB43C, 0xFF3C9A };
static const char *const TIER_N[5] = { "STREET", "LOCAL", "KNOWN", "FEARED", "LEGEND" };
static const char *const TIER_R[5] = { "I", "II", "III", "IV", "V" };

const char *pu_ui_tier_name(int tier)
{
    return TIER_N[PU_CLAMP(tier, 0, 4)];
}

void pu_ui_badge(pu_surface_t *s, int cx, int cy, int size, int tier)
{
    tier = PU_CLAMP(tier, 0, 4);
    uint16_t c = PU_HEX(TIER_C[tier]);
    uint16_t dark = pu_mix565(c, 0x0000, 170), lite = pu_mix565(c, 0xFFFF, 120);
    int w = size, h = size * 6 / 5;
    int x0 = cx - w / 2, y0 = cy - h / 2;
    /* a shield: straight down two thirds, then a point */
    for (int r = 0; r < h; r++) {
        int inset = r < h * 2 / 3 ? 0 : (r - h * 2 / 3) * w / 2 / PU_MAX(1, h - h * 2 / 3);
        int a = x0 + inset, b = x0 + w - inset;
        if (b <= a) continue;
        pu_rect(s, a, y0 + r, b - a, 1, dark);
        if (b - a > 4) pu_rect(s, a + 2, y0 + r, b - a - 4, 1, r < h / 2 ? lite : c);
    }
    /* a band and the numeral */
    pu_rect(s, x0 + 2, y0 + h / 5, w - 4, PU_MAX(1, size / 12), dark);
    int ts = size >= 40 ? 4 : 2;
    pu_ui_text(s, cx, cy - PU_UI_H * pu_ui_scale(ts) / 2, TIER_R[tier], ts, PU_UI_C_TEXT, PU_UI_C_SHADOW,
               PU_ALIGN_CENTER);
}

void pu_ui_row(pu_surface_t *s, int x, int y, int w, int h, int u, const char *label, const char *value,
               bool enabled, bool pressed)
{
    uint16_t accent = !enabled ? PU_UI_C_DIM : pressed ? PU_UI_C_CYAN : PU_UI_C_PINK;
    pu_ui_panel(s, x, y, w, h, u, 0);
    if (pressed) pu_shade(s, x, y, w, h, PU_HEX(0x5A2A9A));
    /* the selector bar on the left */
    pu_rect(s, x, y, PU_MAX(2, u + 1), h, accent);
    int ty = y + (h - PU_UI_H) / 2;
    pu_ui_text(s, x + 6 * u, ty, label, 2, enabled ? PU_UI_C_TEXT : PU_UI_C_DIM, PU_UI_C_SHADOW, PU_ALIGN_LEFT);
    if (value && value[0])
        pu_ui_text(s, x + w - 5 * u, ty, value, 2, PU_UI_C_CYAN, PU_UI_C_SHADOW, PU_ALIGN_RIGHT);
}
