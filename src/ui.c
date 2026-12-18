#include "ui.h"

#include "platform_win.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const UiTheme THEME = {
    .paper = {243, 241, 235, 255},
    .paper_2 = {235, 232, 224, 255},
    .dot = {228, 225, 217, 255},
    .surface = {251, 250, 247, 255},
    .white = {255, 255, 255, 255},
    .ink = {27, 26, 23, 255},
    .ink_soft = {58, 56, 51, 255},
    .muted = {111, 107, 98, 255},
    .faint = {154, 149, 138, 255},
    .line = {227, 223, 213, 255},
    .line_strong = {205, 200, 188, 255},
    .orange = {242, 90, 34, 255},
    .orange_hover = {255, 108, 56, 255},
    .orange_press = {214, 70, 20, 255},
    .orange_text = {180, 64, 22, 255},
    .green = {31, 138, 101, 255},
    .green_bright = {99, 204, 164, 255},
    .red = {188, 58, 38, 255},
    .red_bright = {255, 122, 101, 255},
    .dark_muted = {188, 182, 170, 255},
    .dark_line = {55, 52, 46, 255},
};

/* ------------------------------------------------------------------------- */
/* Fonts                                                                     */
/* ------------------------------------------------------------------------- */

typedef struct FontSpec {
    UiFontId id;
    int family; /* 0 = sans, 1 = mono */
    int weight; /* 0 = regular, 1 = medium, 2 = semibold */
    int size;
} FontSpec;

static const FontSpec FONT_SPECS[] = {
    {UI_FONT_SANS_13, 0, 0, 13},
    {UI_FONT_SANS_14, 0, 0, 14},
    {UI_FONT_SANS_16, 0, 0, 16},
    {UI_FONT_MED_13, 0, 1, 13},
    {UI_FONT_MED_14, 0, 1, 14},
    {UI_FONT_MED_16, 0, 1, 16},
    {UI_FONT_SEMI_15, 0, 2, 15},
    {UI_FONT_SEMI_20, 0, 2, 20},
    {UI_FONT_SEMI_28, 0, 2, 28},
    {UI_FONT_MONO_11, 1, 0, 11},
    {UI_FONT_MONO_12, 1, 0, 12},
    {UI_FONT_MONO_13, 1, 1, 13},
    {UI_FONT_MONO_14, 1, 0, 14},
    {UI_FONT_MONO_22, 1, 1, 22},
    {UI_FONT_MONO_SEMI_12, 1, 2, 12},
};

static const char *SANS_FILES[] = {
    "IBMPlexSans-Regular.ttf",
    "IBMPlexSans-Medium.ttf",
    "IBMPlexSans-SemiBold.ttf",
};

static const char *MONO_FILES[] = {
    "IBMPlexMono-Regular.ttf",
    "IBMPlexMono-Medium.ttf",
    "IBMPlexMono-SemiBold.ttf",
};

static bool file_exists(const char *path) {
    FILE *fp = fopen(path, "rb");
    if (fp == NULL) return false;
    fclose(fp);
    return true;
}

static bool resolve_font_path(const char *file_name, char *out, size_t out_size) {
    const char *app_dir = GetApplicationDirectory();
    if (app_dir != NULL) {
        snprintf(out, out_size, "%sassets/fonts/%s", app_dir, file_name);
        if (file_exists(out)) return true;
    }
    snprintf(out, out_size, "assets/fonts/%s", file_name);
    if (file_exists(out)) return true;
    out[0] = '\0';
    return false;
}

static int build_codepoints(int *cps, int max_count) {
    int n = 0;
    for (int c = 32; c <= 126 && n < max_count; c++) cps[n++] = c;        /* Basic Latin */
    for (int c = 160; c <= 383 && n < max_count; c++) cps[n++] = c;       /* Turkish + Latin Extended-A */
    for (int c = 0x2010; c <= 0x2027 && n < max_count; c++) cps[n++] = c; /* Dashes, quotes, ellipsis */
    for (int c = 0x2190; c <= 0x2193 && n < max_count; c++) cps[n++] = c; /* Arrow glyphs */
    return n;
}

static bool font_is_custom(Font font, Font default_font) {
    return font.texture.id != 0 && font.glyphs != NULL && font.texture.id != default_font.texture.id;
}

bool ui_fonts_load(UiFonts *fonts) {
    memset(fonts, 0, sizeof(*fonts));
    Font default_font = GetFontDefault();

    int codepoints[512];
    int codepoint_count = build_codepoints(codepoints, 512);
    bool any_loaded = false;

    for (size_t i = 0; i < sizeof(FONT_SPECS) / sizeof(FONT_SPECS[0]); i++) {
        const FontSpec *spec = &FONT_SPECS[i];
        UiFont *target = &fonts->items[spec->id];
        target->font = default_font;
        target->size = (float)spec->size;
        target->owned = false;

        /* Preferred path: fonts embedded in the executable as RCDATA, so a
           standalone ProjectCreator.exe needs no assets folder next to it. */
        int resource_id = (spec->family == 0) ? PLATFORM_FONT_SANS_REGULAR : PLATFORM_FONT_MONO_REGULAR;
        resource_id += spec->weight;
        size_t resource_size = 0;
        const unsigned char *resource_data = platform_font_resource(resource_id, &resource_size);
        if (resource_data != NULL && resource_size > 0 && resource_size <= 0x7FFFFFFF) {
            Font loaded = LoadFontFromMemory(".ttf", resource_data, (int)resource_size, spec->size,
                                             codepoints, codepoint_count);
            if (font_is_custom(loaded, default_font)) {
                target->font = loaded;
                target->owned = true;
                any_loaded = true;
                continue;
            }
        }

        /* Fallback for builds without embedded resources: load from assets/. */
        const char *file_name = (spec->family == 0) ? SANS_FILES[spec->weight] : MONO_FILES[spec->weight];
        char path[1024];
        if (!resolve_font_path(file_name, path, sizeof(path))) continue;

        Font loaded = LoadFontEx(path, spec->size, codepoints, codepoint_count);
        if (font_is_custom(loaded, default_font)) {
            target->font = loaded;
            target->owned = true;
            any_loaded = true;
        }
    }

    return any_loaded;
}

void ui_fonts_unload(UiFonts *fonts) {
    if (fonts == NULL) return;
    for (int i = 0; i < UI_FONT_COUNT; i++) {
        if (fonts->items[i].owned) {
            UnloadFont(fonts->items[i].font);
            fonts->items[i].owned = false;
        }
    }
}

/* ------------------------------------------------------------------------- */
/* Text                                                                      */
/* ------------------------------------------------------------------------- */

float ui_text_w_spaced(const UiFonts *fonts, UiFontId id, const char *text, float spacing) {
    const UiFont *f = &fonts->items[id];
    return MeasureTextEx(f->font, text, f->size, spacing).x;
}

float ui_text_w(const UiFonts *fonts, UiFontId id, const char *text) {
    return ui_text_w_spaced(fonts, id, text, 0.0f);
}

float ui_draw_text_spaced(const UiFonts *fonts, UiFontId id, const char *text, float x, float y,
                          float spacing, Color color) {
    const UiFont *f = &fonts->items[id];
    DrawTextEx(f->font, text, (Vector2){roundf(x), roundf(y)}, f->size, spacing, color);
    return MeasureTextEx(f->font, text, f->size, spacing).x;
}

float ui_draw_text(const UiFonts *fonts, UiFontId id, const char *text, float x, float y, Color color) {
    return ui_draw_text_spaced(fonts, id, text, x, y, 0.0f, color);
}

float ui_draw_text_centered_spaced(const UiFonts *fonts, UiFontId id, const char *text, float center_x,
                                   float y, float spacing, Color color) {
    float w = ui_text_w_spaced(fonts, id, text, spacing);
    ui_draw_text_spaced(fonts, id, text, center_x - w * 0.5f, y, spacing, color);
    return w;
}

float ui_draw_text_centered(const UiFonts *fonts, UiFontId id, const char *text, float center_x, float y,
                            Color color) {
    return ui_draw_text_centered_spaced(fonts, id, text, center_x, y, 0.0f, color);
}

float ui_draw_text_right_spaced(const UiFonts *fonts, UiFontId id, const char *text, float right_x, float y,
                                float spacing, Color color) {
    float w = ui_text_w_spaced(fonts, id, text, spacing);
    ui_draw_text_spaced(fonts, id, text, right_x - w, y, spacing, color);
    return w;
}

float ui_draw_text_right(const UiFonts *fonts, UiFontId id, const char *text, float right_x, float y,
                         Color color) {
    return ui_draw_text_right_spaced(fonts, id, text, right_x, y, 0.0f, color);
}

float ui_font_line_center_y(const UiFonts *fonts, UiFontId id, float center_y) {
    return center_y - fonts->items[id].size * 0.5f + 0.5f;
}

/* Builds a UTF-8 safe prefix + ellipsis that fits into max_width. Returns the
   byte length of the prefix that should be drawn (0 if nothing fits). */
static size_t ellipsis_prefix_cut(const UiFonts *fonts, UiFontId id, const char *text, float max_width,
                                  bool *fits_whole) {
    const UiFont *f = &fonts->items[id];
    *fits_whole = false;
    float full_w = MeasureTextEx(f->font, text, f->size, 0.0f).x;
    if (full_w <= max_width) {
        *fits_whole = true;
        return strlen(text);
    }

    const char *ellipsis = "\xE2\x80\xA6";
    float ell_w = MeasureTextEx(f->font, ellipsis, f->size, 0.0f).x;
    if (max_width < ell_w) return 0;

    size_t len = strlen(text);
    size_t starts[512];
    int count = 0;
    for (size_t i = 0; i < len && count < 511; ) {
        starts[count++] = i;
        i++;
        while (i < len && (((unsigned char)text[i] & 0xC0) == 0x80)) i++;
    }
    starts[count] = len;

    int lo = 0;
    int hi = count;
    int best = 0;
    char buffer[1536];
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        size_t cut = starts[mid];
        if (cut >= sizeof(buffer) - 4) cut = sizeof(buffer) - 4;
        memcpy(buffer, text, cut);
        memcpy(buffer + cut, ellipsis, 4);
        float w = MeasureTextEx(f->font, buffer, f->size, 0.0f).x;
        if (w <= max_width) {
            best = mid;
            lo = mid + 1;
        } else {
            hi = mid - 1;
        }
    }
    return starts[best];
}

static void draw_ellipsized(const UiFonts *fonts, UiFontId id, const char *text, float x, float y,
                            float max_width, Color color) {
    if (text == NULL || max_width <= 0.0f) return;
    const char *ellipsis = "\xE2\x80\xA6";
    bool fits = false;
    size_t cut = ellipsis_prefix_cut(fonts, id, text, max_width, &fits);
    if (fits) {
        ui_draw_text(fonts, id, text, x, y, color);
        return;
    }

    char buffer[1536];
    if (cut > sizeof(buffer) - 4) cut = sizeof(buffer) - 4;
    memcpy(buffer, text, cut);
    memcpy(buffer + cut, ellipsis, 4);
    ui_draw_text(fonts, id, buffer, x, y, color);
}

void ui_draw_text_ellipsis(const UiFonts *fonts, UiFontId id, const char *text, float x, float y,
                           float max_width, Color color) {
    draw_ellipsized(fonts, id, text, x, y, max_width, color);
}

float ui_draw_text_ellipsis_centered(const UiFonts *fonts, UiFontId id, const char *text, float center_x,
                                     float y, float max_width, Color color) {
    if (text == NULL || max_width <= 0.0f) return 0.0f;
    bool fits = false;
    (void)ellipsis_prefix_cut(fonts, id, text, max_width, &fits);
    float w = ui_text_w(fonts, id, text);
    if (w > max_width) w = max_width;
    draw_ellipsized(fonts, id, text, center_x - w * 0.5f, y, max_width, color);
    return w;
}

/* ------------------------------------------------------------------------- */
/* Shapes                                                                    */
/* ------------------------------------------------------------------------- */

float ui_roundness(Rectangle rec, float radius) {
    float min_side = rec.width < rec.height ? rec.width : rec.height;
    if (min_side <= 0.0f) return 0.0f;
    float r = (radius * 2.0f) / min_side;
    if (r < 0.0f) r = 0.0f;
    if (r > 1.0f) r = 1.0f;
    return r;
}

void ui_rect(Rectangle rec, float radius, Color color) {
    if (rec.width <= 0.0f || rec.height <= 0.0f) return;
    DrawRectangleRounded(rec, ui_roundness(rec, radius), 12, color);
}

void ui_rect_outline(Rectangle rec, float radius, float thickness, Color color) {
    if (rec.width <= 0.0f || rec.height <= 0.0f) return;
    DrawRectangleRoundedLinesEx(rec, ui_roundness(rec, radius), 12, thickness, color);
}

void ui_divider(float x, float y, float width, Color color) {
    DrawRectangle((int)roundf(x), (int)roundf(y), (int)roundf(width), 1, color);
}

void ui_vdivider(float x, float y, float height, Color color) {
    DrawRectangle((int)roundf(x), (int)roundf(y), 1, (int)roundf(height), color);
}

void ui_panel(Rectangle rec, float radius, Color fill, Color border) {
    if (rec.width <= 0.0f || rec.height <= 0.0f) return;
    /* Two low-alpha layers read as a soft paper lift without a blur pass. */
    ui_rect((Rectangle){rec.x, rec.y + 3.0f, rec.width, rec.height}, radius, ColorAlpha(THEME.ink, 0.035f));
    ui_rect((Rectangle){rec.x, rec.y + 1.0f, rec.width, rec.height}, radius, ColorAlpha(THEME.ink, 0.045f));
    ui_rect(rec, radius, fill);
    ui_rect_outline(rec, radius, 1.0f, border);
}

void ui_panel_footer(Rectangle panel, float footer_h, float radius, Color fill, Color border) {
    float fy = panel.y + panel.height - footer_h;
    ui_rect((Rectangle){panel.x, fy - radius, panel.width, footer_h + radius}, radius, fill);
    /* Square off the top of the footer so only the bottom corners stay round. */
    DrawRectangle((int)panel.x, (int)fy, (int)panel.width, (int)radius + 1, fill);
    ui_divider(panel.x + 1.0f, fy, panel.width - 2.0f, border);
}

void ui_scrollbar(Rectangle track, float scroll, float max_scroll, float content_size) {
    if (content_size <= track.height || max_scroll <= 0.0f) return;
    ui_rect(track, track.width * 0.5f, ColorAlpha(THEME.ink, 0.06f));

    float thumb_h = track.height * (track.height / content_size);
    if (thumb_h < 34.0f) thumb_h = 34.0f;
    if (thumb_h > track.height) thumb_h = track.height;
    float t = scroll / max_scroll;
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    float thumb_y = track.y + t * (track.height - thumb_h);
    ui_rect((Rectangle){track.x, thumb_y, track.width, thumb_h}, track.width * 0.5f,
            ColorAlpha(THEME.ink, 0.38f));
}

/* ------------------------------------------------------------------------- */
/* Brand + editorial primitives                                              */
/* ------------------------------------------------------------------------- */

/* The brand mark is a terminal prompt: paper chevron + orange block cursor. */
void ui_logo_mark(Rectangle rec) {
    ui_rect((Rectangle){rec.x, rec.y + 3.0f, rec.width, rec.height}, 8.0f, ColorAlpha(THEME.ink, 0.16f));
    ui_rect(rec, 8.0f, THEME.ink);
    ui_rect_outline(rec, 8.0f, 1.0f, ColorAlpha(THEME.white, 0.08f));

    float s = rec.width;
    float cx = rec.x + s * 0.43f;
    float cy = rec.y + s * 0.48f;
    float th = fmaxf(1.7f, s * 0.075f);
    /* '>' prompt */
    DrawLineEx((Vector2){cx - s * 0.17f, cy - s * 0.19f}, (Vector2){cx + s * 0.07f, cy}, th, THEME.paper);
    DrawLineEx((Vector2){cx + s * 0.07f, cy}, (Vector2){cx - s * 0.17f, cy + s * 0.19f}, th, THEME.paper);
    /* orange block cursor */
    ui_rect((Rectangle){rec.x + s * 0.60f, cy + s * 0.06f, s * 0.21f, s * 0.13f}, s * 0.035f, THEME.orange);
}

void ui_draw_bracket_label(const UiFonts *fonts, float x, float y, const char *index_text, const char *label,
                           Color index_color, Color label_color) {
    const float spacing = 0.3f;
    float cx = x;
    cx += ui_draw_text_spaced(fonts, UI_FONT_MONO_SEMI_12, "[", cx, y, spacing, index_color);
    cx += ui_draw_text_spaced(fonts, UI_FONT_MONO_SEMI_12, index_text, cx, y, spacing, index_color);
    cx += ui_draw_text_spaced(fonts, UI_FONT_MONO_SEMI_12, "]", cx, y, spacing, index_color);
    cx += 10.0f;
    ui_draw_text_spaced(fonts, UI_FONT_MONO_SEMI_12, label, cx, y, 0.7f, label_color);
}

static bool keycap_is_arrow(const char *label, int *arrow_dir) {
    if (label == NULL) return false;
    if (strcmp(label, "\xE2\x86\x91") == 0) { *arrow_dir = 0; return true; } /* up */
    if (strcmp(label, "\xE2\x86\x93") == 0) { *arrow_dir = 1; return true; } /* down */
    if (strcmp(label, "\xE2\x86\x90") == 0) { *arrow_dir = 2; return true; } /* left */
    if (strcmp(label, "\xE2\x86\x92") == 0) { *arrow_dir = 3; return true; } /* right */
    return false;
}

/* A compact keyboard key: paper fill, hairline outline, mono label. Returns
   the total width so callers can chain hints on one line. */
float ui_keycap(const UiFonts *fonts, float x, float center_y, const char *label) {
    int arrow_dir = -1;
    bool arrow = keycap_is_arrow(label, &arrow_dir);
    float w = arrow ? 24.0f : fmaxf(24.0f, ui_text_w(fonts, UI_FONT_MONO_SEMI_12, label) + 14.0f);
    float h = 22.0f;
    Rectangle rec = {x, center_y - h * 0.5f, w, h};

    ui_rect((Rectangle){rec.x, rec.y + 1.5f, rec.width, rec.height}, 4.5f, ColorAlpha(THEME.ink, 0.10f));
    ui_rect(rec, 4.5f, THEME.surface);
    ui_rect_outline(rec, 4.5f, 1.0f, THEME.line_strong);

    if (arrow) {
        float cx = rec.x + w * 0.5f;
        float cy = rec.y + h * 0.5f - 0.5f;
        float a = 3.6f;
        float th = 1.5f;
        Color c = THEME.ink_soft;
        if (arrow_dir == 0) {
            DrawLineEx((Vector2){cx, cy - a}, (Vector2){cx - a, cy + a * 0.55f}, th, c);
            DrawLineEx((Vector2){cx, cy - a}, (Vector2){cx + a, cy + a * 0.55f}, th, c);
            DrawLineEx((Vector2){cx, cy - a}, (Vector2){cx, cy + a}, th, c);
        } else if (arrow_dir == 1) {
            DrawLineEx((Vector2){cx, cy + a}, (Vector2){cx - a, cy - a * 0.55f}, th, c);
            DrawLineEx((Vector2){cx, cy + a}, (Vector2){cx + a, cy - a * 0.55f}, th, c);
            DrawLineEx((Vector2){cx, cy + a}, (Vector2){cx, cy - a}, th, c);
        } else if (arrow_dir == 2) {
            DrawLineEx((Vector2){cx - a, cy}, (Vector2){cx + a * 0.55f, cy - a}, th, c);
            DrawLineEx((Vector2){cx - a, cy}, (Vector2){cx + a * 0.55f, cy + a}, th, c);
            DrawLineEx((Vector2){cx - a, cy}, (Vector2){cx + a, cy}, th, c);
        } else {
            DrawLineEx((Vector2){cx + a, cy}, (Vector2){cx - a * 0.55f, cy - a}, th, c);
            DrawLineEx((Vector2){cx + a, cy}, (Vector2){cx - a * 0.55f, cy + a}, th, c);
            DrawLineEx((Vector2){cx + a, cy}, (Vector2){cx - a, cy}, th, c);
        }
    } else {
        float tw = ui_text_w(fonts, UI_FONT_MONO_SEMI_12, label);
        ui_draw_text(fonts, UI_FONT_MONO_SEMI_12, label, rec.x + (w - tw) * 0.5f,
                     ui_font_line_center_y(fonts, UI_FONT_MONO_SEMI_12, rec.y + h * 0.5f - 0.5f),
                     THEME.ink_soft);
    }
    return w;
}

/* ------------------------------------------------------------------------- */
/* Icons                                                                     */
/* ------------------------------------------------------------------------- */

static void icon_line(float cx, float cy, float size, float x1, float y1, float x2, float y2,
                      float thickness, Color color) {
    Vector2 a = {cx + x1 * size, cy + y1 * size};
    Vector2 b = {cx + x2 * size, cy + y2 * size};
    DrawLineEx(a, b, thickness, color);
}

void ui_icon(UiIcon icon, Vector2 center, float size, Color color) {
    float cx = center.x;
    float cy = center.y;
    float s = size;
    float th = fmaxf(1.6f, s * 0.105f);

    switch (icon) {
        case UI_ICON_PLUS: {
            icon_line(cx, cy, s, -0.34f, 0.0f, 0.34f, 0.0f, th, color);
            icon_line(cx, cy, s, 0.0f, -0.34f, 0.0f, 0.34f, th, color);
            break;
        }
        case UI_ICON_CLOSE: {
            icon_line(cx, cy, s, -0.28f, -0.28f, 0.28f, 0.28f, th, color);
            icon_line(cx, cy, s, 0.28f, -0.28f, -0.28f, 0.28f, th, color);
            break;
        }
        case UI_ICON_FOLDER: {
            Rectangle tab = {cx - 0.46f * s, cy - 0.42f * s, 0.42f * s, 0.28f * s};
            ui_rect(tab, 0.07f * s, color);
            Rectangle body = {cx - 0.46f * s, cy - 0.22f * s, 0.92f * s, 0.58f * s};
            ui_rect(body, 0.10f * s, color);
            break;
        }
        case UI_ICON_CODE: {
            /* Two crisp angle brackets: stays legible down to 14-16 px tiles. */
            icon_line(cx, cy, s, -0.13f, -0.30f, -0.45f, 0.0f, th, color);
            icon_line(cx, cy, s, -0.45f, 0.0f, -0.13f, 0.30f, th, color);
            icon_line(cx, cy, s, 0.13f, -0.30f, 0.45f, 0.0f, th, color);
            icon_line(cx, cy, s, 0.45f, 0.0f, 0.13f, 0.30f, th, color);
            break;
        }
        case UI_ICON_BACK: {
            icon_line(cx, cy, s, 0.28f, 0.0f, -0.28f, 0.0f, th, color);
            icon_line(cx, cy, s, -0.28f, 0.0f, -0.06f, -0.22f, th, color);
            icon_line(cx, cy, s, -0.28f, 0.0f, -0.06f, 0.22f, th, color);
            break;
        }
        case UI_ICON_CHEVRON_RIGHT: {
            icon_line(cx, cy, s, -0.14f, -0.26f, 0.12f, 0.0f, th, color);
            icon_line(cx, cy, s, 0.12f, 0.0f, -0.14f, 0.26f, th, color);
            break;
        }
        case UI_ICON_CHECK: {
            icon_line(cx, cy, s, -0.30f, 0.02f, -0.08f, 0.23f, th, color);
            icon_line(cx, cy, s, -0.08f, 0.23f, 0.31f, -0.21f, th, color);
            break;
        }
        case UI_ICON_REFRESH: {
            float r = s * 0.28f;
            float ring_th = fmaxf(1.5f, s * 0.10f);
            DrawRing(center, r, r + ring_th, 35.0f, 255.0f, 24, color);

            float end_angle = 255.0f * DEG2RAD;
            Vector2 p = {cx + cosf(end_angle) * (r + ring_th * 0.5f),
                         cy + sinf(end_angle) * (r + ring_th * 0.5f)};
            Vector2 dir = {-sinf(end_angle), cosf(end_angle)};
            Vector2 radial = {cosf(end_angle), sinf(end_angle)};
            Vector2 tip = {p.x + dir.x * 0.26f * s, p.y + dir.y * 0.26f * s};
            Vector2 wing1 = {p.x + radial.x * 0.24f * s, p.y + radial.y * 0.24f * s};
            Vector2 wing2 = {p.x - radial.x * 0.24f * s, p.y - radial.y * 0.24f * s};
            DrawLineEx(tip, wing1, ring_th, color);
            DrawLineEx(tip, wing2, ring_th, color);
            break;
        }
        case UI_ICON_NONE:
        default:
            break;
    }
}

/* ------------------------------------------------------------------------- */
/* Buttons                                                                   */
/* ------------------------------------------------------------------------- */

UiButtonState ui_button(const UiFonts *fonts, Rectangle rec, const char *label, UiFontId font, UiIcon icon,
                        UiButtonStyle style, bool enabled) {
    UiButtonState state = {0};
    Vector2 mouse = GetMousePosition();
    state.hovered = enabled && CheckCollisionPointRec(mouse, rec);
    state.held = state.hovered && IsMouseButtonDown(MOUSE_BUTTON_LEFT);
    state.clicked = state.hovered && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    if (state.hovered) SetMouseCursor(MOUSE_CURSOR_POINTING_HAND);

    float radius = 6.0f;
    Rectangle draw = rec;
    if (state.held && style != UI_BTN_GHOST && style != UI_BTN_GHOST_DANGER) draw.y += 1.0f;

    Color fill = BLANK;
    Color border = BLANK;
    Color content = THEME.ink;
    Color icon_color = content;
    bool outline = false;
    bool draw_shadow = false;

    switch (style) {
        case UI_BTN_PRIMARY:
            if (!enabled) {
                fill = (Color){236, 233, 226, 255};
                border = THEME.line;
                content = (Color){128, 123, 113, 255};
                icon_color = content;
                outline = true;
            } else if (state.held) {
                fill = THEME.orange_press;
                content = THEME.ink;
                icon_color = THEME.ink;
                draw_shadow = true;
            } else if (state.hovered) {
                fill = THEME.orange_hover;
                content = THEME.ink;
                icon_color = THEME.ink;
                draw_shadow = true;
            } else {
                fill = THEME.ink;
                content = THEME.paper;
                icon_color = THEME.orange;
                draw_shadow = true;
            }
            break;

        case UI_BTN_ACCENT:
            if (!enabled) {
                fill = (Color){236, 233, 226, 255};
                border = THEME.line;
                content = (Color){128, 123, 113, 255};
                icon_color = content;
                outline = true;
            } else {
                fill = state.held ? THEME.orange_press : (state.hovered ? THEME.orange_hover : THEME.orange);
                border = ColorAlpha(THEME.ink, 0.16f);
                content = THEME.ink;
                icon_color = THEME.ink;
                outline = true;
                draw_shadow = !state.held;
            }
            break;

        case UI_BTN_SECONDARY:
            if (!enabled) {
                fill = (Color){240, 238, 232, 255};
                border = THEME.line;
                content = (Color){166, 161, 150, 255};
                icon_color = content;
            } else {
                fill = state.held ? THEME.paper_2 : (state.hovered ? (Color){246, 243, 237, 255} : THEME.surface);
                border = state.hovered ? THEME.ink : THEME.line_strong;
                content = THEME.ink;
                icon_color = state.hovered ? THEME.orange_text : THEME.ink_soft;
            }
            outline = true;
            break;

        case UI_BTN_GHOST:
            if (!enabled) {
                content = (Color){180, 175, 165, 255};
                icon_color = content;
            } else {
                fill = state.held ? ColorAlpha(THEME.ink, 0.11f)
                                  : (state.hovered ? ColorAlpha(THEME.ink, 0.07f) : BLANK);
                content = state.hovered ? THEME.ink : THEME.muted;
                icon_color = content;
            }
            break;

        case UI_BTN_GHOST_DANGER:
            if (!enabled) {
                content = (Color){180, 175, 165, 255};
                icon_color = content;
            } else {
                fill = state.held ? ColorAlpha(THEME.red, 0.16f)
                                  : (state.hovered ? ColorAlpha(THEME.red, 0.09f) : BLANK);
                content = state.hovered ? THEME.red : THEME.muted;
                icon_color = content;
            }
            break;
    }

    if (draw_shadow) {
        Color shadow = (style == UI_BTN_ACCENT) ? ColorAlpha(THEME.orange_press, state.held ? 0.14f : 0.28f)
                                                : ColorAlpha(THEME.ink, state.held ? 0.12f : 0.20f);
        ui_rect((Rectangle){rec.x, rec.y + 3.0f, rec.width, rec.height}, radius, shadow);
    }
    if (fill.a > 0) ui_rect(draw, radius, fill);
    if (outline) ui_rect_outline(draw, radius, 1.0f, border);

    float icon_size = fminf(16.0f, rec.height * 0.36f);
    bool has_icon = (icon != UI_ICON_NONE);
    bool has_label = (label != NULL && label[0] != '\0');
    float gap = has_icon && has_label ? fmaxf(7.0f, icon_size * 0.42f) : 0.0f;
    float text_w = has_label ? ui_text_w(fonts, font, label) : 0.0f;
    float total_w = (has_icon ? icon_size : 0.0f) + gap + text_w;
    float start_x = draw.x + (draw.width - total_w) * 0.5f;

    if (has_icon) {
        ui_icon(icon, (Vector2){start_x + icon_size * 0.5f, draw.y + draw.height * 0.5f}, icon_size, icon_color);
    }
    if (has_label) {
        float text_y = ui_font_line_center_y(fonts, font, draw.y + draw.height * 0.5f);
        ui_draw_text(fonts, font, label, start_x + (has_icon ? icon_size + gap : 0.0f), text_y, content);
    }

    return state;
}
