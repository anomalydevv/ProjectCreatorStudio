#include "ui.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const UiTheme THEME = {
    .bg_top = {12, 18, 36, 255},
    .bg_bottom = {7, 11, 24, 255},
    .panel = {17, 25, 45, 255},
    .panel_alt = {22, 32, 56, 255},
    .panel_hover = {27, 40, 68, 255},
    .panel_selected = {27, 35, 68, 255},
    .input_bg = {10, 17, 33, 255},
    .border = {43, 57, 89, 255},
    .border_soft = {34, 47, 76, 255},
    .border_strong = {61, 79, 117, 255},
    .text = {236, 241, 251, 255},
    .text_muted = {156, 170, 197, 255},
    .text_faint = {101, 117, 148, 255},
    .accent = {99, 102, 241, 255},
    .accent_hover = {122, 125, 255, 255},
    .accent_pressed = {79, 70, 229, 255},
    .accent_light = {165, 180, 252, 255},
    .success = {52, 211, 153, 255},
    .danger = {248, 113, 113, 255},
    .warning = {251, 191, 36, 255},
    .white = {255, 255, 255, 255},
};

/* ------------------------------------------------------------------------- */
/* Fonts                                                                     */
/* ------------------------------------------------------------------------- */

typedef struct FontSpec {
    UiFontId id;
    int weight; /* 0 = regular, 1 = semibold, 2 = bold */
    int size;
} FontSpec;

static const FontSpec FONT_SPECS[] = {
    {UI_FONT_REG_12, 0, 12},
    {UI_FONT_REG_14, 0, 14},
    {UI_FONT_REG_16, 0, 16},
    {UI_FONT_REG_18, 0, 18},
    {UI_FONT_SEMI_12, 1, 12},
    {UI_FONT_SEMI_14, 1, 14},
    {UI_FONT_SEMI_16, 1, 16},
    {UI_FONT_SEMI_18, 1, 18},
    {UI_FONT_BOLD_22, 2, 22},
    {UI_FONT_BOLD_28, 2, 28},
    {UI_FONT_BOLD_40, 2, 40},
};

static const char *WEIGHT_FILES[] = {
    "Poppins-Regular.ttf",
    "Poppins-SemiBold.ttf",
    "Poppins-Bold.ttf",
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
    for (int c = 32; c <= 126 && n < max_count; c++) cps[n++] = c;            /* Basic Latin */
    for (int c = 160; c <= 383 && n < max_count; c++) cps[n++] = c;           /* Latin-1 + Latin Extended-A */
    for (int c = 0x2010; c <= 0x2027 && n < max_count; c++) cps[n++] = c;     /* Dashes, quotes, bullet, ellipsis */
    return n;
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

        char path[1024];
        if (!resolve_font_path(WEIGHT_FILES[spec->weight], path, sizeof(path))) {
            target->font = default_font;
            target->size = (float)spec->size;
            target->owned = false;
            continue;
        }

        Font loaded = LoadFontEx(path, spec->size, codepoints, codepoint_count);
        if (loaded.texture.id != 0 && loaded.glyphs != NULL &&
            loaded.texture.id != default_font.texture.id) {
            target->font = loaded;
            target->size = (float)spec->size;
            target->owned = true;
            any_loaded = true;
        } else {
            target->font = default_font;
            target->size = (float)spec->size;
            target->owned = false;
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

float ui_font_line_center_y(const UiFonts *fonts, UiFontId id, float center_y) {
    return center_y - fonts->items[id].size * 0.5f + 0.5f;
}

/* Draws text clipped with an ellipsis so it fits inside max_width pixels. */
void ui_draw_text_ellipsis(const UiFonts *fonts, UiFontId id, const char *text, float x, float y,
                           float max_width, Color color) {
    if (text == NULL || max_width <= 0.0f) return;

    const UiFont *f = &fonts->items[id];
    float full_w = MeasureTextEx(f->font, text, f->size, 0.0f).x;
    if (full_w <= max_width) {
        ui_draw_text(fonts, id, text, x, y, color);
        return;
    }

    const char *ellipsis = "\xE2\x80\xA6"; /* U+2026 */
    float ell_w = MeasureTextEx(f->font, ellipsis, f->size, 0.0f).x;
    if (max_width < ell_w) return;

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
        memcpy(buffer + cut, ellipsis, 4); /* includes terminating NUL */
        float w = MeasureTextEx(f->font, buffer, f->size, 0.0f).x;
        if (w <= max_width) {
            best = mid;
            lo = mid + 1;
        } else {
            hi = mid - 1;
        }
    }

    size_t cut = starts[best];
    if (cut >= sizeof(buffer) - 4) cut = sizeof(buffer) - 4;
    memcpy(buffer, text, cut);
    memcpy(buffer + cut, ellipsis, 4);
    ui_draw_text(fonts, id, buffer, x, y, color);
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
    DrawRectangleRounded(rec, ui_roundness(rec, radius), 16, color);
}

void ui_rect_outline(Rectangle rec, float radius, float thickness, Color color) {
    if (rec.width <= 0.0f || rec.height <= 0.0f) return;
    DrawRectangleRoundedLinesEx(rec, ui_roundness(rec, radius), 16, thickness, color);
}

void ui_divider(float x, float y, float width, Color color) {
    DrawRectangle((int)roundf(x), (int)roundf(y), (int)roundf(width), 1, color);
}

void ui_scrollbar(Rectangle track, float scroll, float max_scroll, float view_size, float content_size) {
    if (content_size <= view_size || max_scroll <= 0.0f) return;
    ui_rect(track, track.width * 0.5f, ColorAlpha(THEME.border, 0.45f));

    float thumb_h = view_size * (view_size / content_size);
    if (thumb_h < 38.0f) thumb_h = 38.0f;
    if (thumb_h > view_size) thumb_h = view_size;
    float t = scroll / max_scroll;
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    float thumb_y = track.y + t * (view_size - thumb_h); /* fixed track param is view size */
    ui_rect((Rectangle){track.x, thumb_y, track.width, thumb_h}, track.width * 0.5f,
            ColorAlpha(THEME.accent_light, 0.55f));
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
    float th = fmaxf(1.7f, s * 0.105f);

    switch (icon) {
        case UI_ICON_PLUS: {
            icon_line(cx, cy, s, -0.34f, 0.0f, 0.34f, 0.0f, th, color);
            icon_line(cx, cy, s, 0.0f, -0.34f, 0.0f, 0.34f, th, color);
            break;
        }
        case UI_ICON_CLOSE: {
            icon_line(cx, cy, s, -0.30f, -0.30f, 0.30f, 0.30f, fmaxf(1.6f, th * 0.9f), color);
            icon_line(cx, cy, s, 0.30f, -0.30f, -0.30f, 0.30f, fmaxf(1.6f, th * 0.9f), color);
            break;
        }
        case UI_ICON_FOLDER: {
            Rectangle tab = {cx - 0.46f * s, cy - 0.42f * s, 0.42f * s, 0.30f * s};
            ui_rect(tab, 0.07f * s, color);
            Rectangle body = {cx - 0.46f * s, cy - 0.21f * s, 0.92f * s, 0.59f * s};
            ui_rect(body, 0.11f * s, color);
            break;
        }
        case UI_ICON_CODE: {
            icon_line(cx, cy, s, -0.20f, -0.29f, -0.46f, 0.0f, th, color);
            icon_line(cx, cy, s, -0.46f, 0.0f, -0.20f, 0.29f, th, color);
            icon_line(cx, cy, s, 0.46f, -0.29f, 0.20f, 0.0f, th, color);
            icon_line(cx, cy, s, 0.20f, 0.0f, 0.46f, 0.29f, th, color);
            icon_line(cx, cy, s, 0.10f, -0.33f, -0.10f, 0.33f, th, color);
            break;
        }
        case UI_ICON_BACK: {
            icon_line(cx, cy, s, 0.28f, 0.0f, -0.30f, 0.0f, th, color);
            icon_line(cx, cy, s, -0.30f, 0.0f, -0.08f, -0.24f, th, color);
            icon_line(cx, cy, s, -0.30f, 0.0f, -0.08f, 0.24f, th, color);
            break;
        }
        case UI_ICON_CHEVRON_RIGHT: {
            icon_line(cx, cy, s, -0.16f, -0.28f, 0.14f, 0.0f, th, color);
            icon_line(cx, cy, s, 0.14f, 0.0f, -0.16f, 0.28f, th, color);
            break;
        }
        case UI_ICON_CHECK: {
            icon_line(cx, cy, s, -0.30f, 0.02f, -0.08f, 0.24f, th, color);
            icon_line(cx, cy, s, -0.08f, 0.24f, 0.32f, -0.22f, th, color);
            break;
        }
        case UI_ICON_REFRESH: {
            float r = s * 0.27f;
            float ring_th = fmaxf(1.6f, s * 0.105f);
            DrawRing(center, r, r + ring_th, 30.0f, 250.0f, 28, color);

            /* Arrow head at the end of the clockwise sweep. */
            float end_angle = 250.0f * DEG2RAD;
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

void ui_icon_tile(Rectangle rec, float radius, Color fill, Color border, float border_thickness, UiIcon icon,
                  float icon_size, Color icon_color) {
    ui_rect(rec, radius, fill);
    if (border_thickness > 0.0f) ui_rect_outline(rec, radius, border_thickness, border);
    ui_icon(icon, (Vector2){rec.x + rec.width * 0.5f, rec.y + rec.height * 0.5f}, icon_size, icon_color);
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

    float radius = fminf(14.0f, rec.height * 0.30f);
    Rectangle draw = rec;
    if (state.held) draw.y += 1.0f;

    Color fill = BLANK;
    Color border = BLANK;
    Color content = THEME.text;
    bool outline = false;

    switch (style) {
        case UI_BTN_PRIMARY:
            if (!enabled) {
                fill = (Color){32, 42, 66, 255};
                content = (Color){105, 119, 148, 255};
                outline = true;
                border = ColorAlpha(THEME.border, 0.55f);
            } else {
                if (!state.held) {
                    ui_rect((Rectangle){rec.x, rec.y + 5.0f, rec.width, rec.height}, radius,
                            ColorAlpha(THEME.accent, state.hovered ? 0.30f : 0.22f));
                }
                fill = state.held ? THEME.accent_pressed : (state.hovered ? THEME.accent_hover : THEME.accent);
                outline = true;
                border = ColorAlpha(THEME.white, 0.10f);
                content = THEME.white;
            }
            break;
        case UI_BTN_SECONDARY:
            if (!enabled) {
                fill = (Color){24, 33, 55, 255};
                border = ColorAlpha(THEME.border, 0.6f);
                content = (Color){105, 119, 148, 255};
            } else {
                fill = state.held ? (Color){21, 31, 55, 255}
                                  : (state.hovered ? (Color){32, 45, 76, 255} : (Color){25, 36, 62, 255});
                border = state.hovered ? ColorAlpha(THEME.accent, 0.65f) : THEME.border;
                content = THEME.text;
            }
            outline = true;
            break;
        case UI_BTN_GHOST_DANGER:
            if (!enabled) {
                fill = BLANK;
                content = ColorAlpha(THEME.text_faint, 0.55f);
            } else {
                fill = state.held ? ColorAlpha(THEME.danger, 0.22f)
                                  : (state.hovered ? ColorAlpha(THEME.danger, 0.13f) : BLANK);
                content = state.hovered ? THEME.danger : THEME.text_muted;
            }
            break;
    }

    if (fill.a > 0) ui_rect(draw, radius, fill);
    if (outline) ui_rect_outline(draw, radius, 1.0f, border);

    float icon_size = fminf(18.0f, rec.height * 0.36f);
    bool has_icon = (icon != UI_ICON_NONE);
    bool has_label = (label != NULL && label[0] != '\0');
    float gap = has_icon && has_label ? fmaxf(6.0f, icon_size * 0.40f) : 0.0f;
    float text_w = has_label ? ui_text_w(fonts, font, label) : 0.0f;
    float total_w = (has_icon ? icon_size : 0.0f) + gap + text_w;
    float start_x = draw.x + (draw.width - total_w) * 0.5f;

    if (has_icon) {
        ui_icon(icon, (Vector2){start_x + icon_size * 0.5f, draw.y + draw.height * 0.5f}, icon_size, content);
    }
    if (has_label) {
        float text_y = ui_font_line_center_y(fonts, font, draw.y + draw.height * 0.5f);
        ui_draw_text(fonts, font, label, start_x + (has_icon ? icon_size + gap : 0.0f), text_y, content);
    }

    return state;
}
