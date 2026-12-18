#ifndef UI_H
#define UI_H

#include "raylib.h"
#include <stdbool.h>
#include <stddef.h>

typedef enum UiFontId {
    UI_FONT_REG_12 = 0,
    UI_FONT_REG_14,
    UI_FONT_REG_16,
    UI_FONT_REG_18,
    UI_FONT_SEMI_12,
    UI_FONT_SEMI_14,
    UI_FONT_SEMI_16,
    UI_FONT_SEMI_18,
    UI_FONT_BOLD_22,
    UI_FONT_BOLD_28,
    UI_FONT_BOLD_40,
    UI_FONT_COUNT
} UiFontId;

typedef struct UiFont {
    Font font;
    float size;
    bool owned;
} UiFont;

typedef struct UiFonts {
    UiFont items[UI_FONT_COUNT];
} UiFonts;

typedef struct UiTheme {
    Color bg_top;
    Color bg_bottom;
    Color panel;
    Color panel_alt;
    Color panel_hover;
    Color panel_selected;
    Color input_bg;
    Color border;
    Color border_soft;
    Color border_strong;
    Color text;
    Color text_muted;
    Color text_faint;
    Color accent;
    Color accent_hover;
    Color accent_pressed;
    Color accent_light;
    Color success;
    Color danger;
    Color warning;
    Color white;
} UiTheme;

extern const UiTheme THEME;

/* Fonts */
bool ui_fonts_load(UiFonts *fonts);
void ui_fonts_unload(UiFonts *fonts);

/* Text helpers */
float ui_text_w(const UiFonts *fonts, UiFontId id, const char *text);
float ui_text_w_spaced(const UiFonts *fonts, UiFontId id, const char *text, float spacing);
float ui_draw_text(const UiFonts *fonts, UiFontId id, const char *text, float x, float y, Color color);
float ui_draw_text_spaced(const UiFonts *fonts, UiFontId id, const char *text, float x, float y,
                          float spacing, Color color);
float ui_draw_text_centered(const UiFonts *fonts, UiFontId id, const char *text, float center_x, float y,
                            Color color);
float ui_draw_text_centered_spaced(const UiFonts *fonts, UiFontId id, const char *text, float center_x,
                                   float y, float spacing, Color color);
void ui_draw_text_ellipsis(const UiFonts *fonts, UiFontId id, const char *text, float x, float y,
                           float max_width, Color color);
float ui_font_line_center_y(const UiFonts *fonts, UiFontId id, float center_y);

/* Shapes */
float ui_roundness(Rectangle rec, float radius);
void ui_rect(Rectangle rec, float radius, Color color);
void ui_rect_outline(Rectangle rec, float radius, float thickness, Color color);
void ui_divider(float x, float y, float width, Color color);
void ui_scrollbar(Rectangle track, float scroll, float max_scroll, float view_size, float content_size);

/* Icons */
typedef enum UiIcon {
    UI_ICON_NONE = 0,
    UI_ICON_PLUS,
    UI_ICON_FOLDER,
    UI_ICON_CODE,
    UI_ICON_BACK,
    UI_ICON_CHEVRON_RIGHT,
    UI_ICON_CLOSE,
    UI_ICON_REFRESH,
    UI_ICON_CHECK
} UiIcon;

void ui_icon(UiIcon icon, Vector2 center, float size, Color color);

/* Immediate-mode buttons */
typedef enum UiButtonStyle {
    UI_BTN_PRIMARY = 0,
    UI_BTN_SECONDARY,
    UI_BTN_GHOST_DANGER
} UiButtonStyle;

typedef struct UiButtonState {
    bool clicked;
    bool hovered;
    bool held;
} UiButtonState;

UiButtonState ui_button(const UiFonts *fonts, Rectangle rec, const char *label, UiFontId font, UiIcon icon,
                        UiButtonStyle style, bool enabled);

/* Draws the standard rounded app icon tile used across the UI. */
void ui_icon_tile(Rectangle rec, float radius, Color fill, Color border, float border_thickness, UiIcon icon,
                  float icon_size, Color icon_color);

#endif /* UI_H */
