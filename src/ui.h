#ifndef UI_H
#define UI_H

#include "raylib.h"
#include <stdbool.h>
#include <stddef.h>

/* ------------------------------------------------------------------------- */
/* Typography: IBM Plex Sans for people, IBM Plex Mono for machine details.  */
/* ------------------------------------------------------------------------- */

typedef enum UiFontId {
    UI_FONT_SANS_13 = 0,
    UI_FONT_SANS_14,
    UI_FONT_SANS_16,
    UI_FONT_MED_13,
    UI_FONT_MED_14,
    UI_FONT_MED_16,
    UI_FONT_SEMI_15,
    UI_FONT_SEMI_20,
    UI_FONT_SEMI_28,
    UI_FONT_MONO_11,
    UI_FONT_MONO_12,
    UI_FONT_MONO_13,
    UI_FONT_MONO_14,
    UI_FONT_MONO_22,
    UI_FONT_MONO_SEMI_12,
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

/* ------------------------------------------------------------------------- */
/* Theme: warm drafting paper, ink, and a single signal orange.              */
/* ------------------------------------------------------------------------- */

typedef struct UiTheme {
    Color paper;        /* canvas                                  */
    Color paper_2;      /* subtle fills, hover rows, panel footers  */
    Color dot;          /* drafting-grid dots                      */
    Color surface;      /* panels                                  */
    Color white;        /* focused inputs                          */
    Color ink;          /* primary text, ink buttons, dark rows    */
    Color ink_soft;     /* body text on paper                      */
    Color muted;        /* secondary copy                          */
    Color faint;        /* metadata, placeholders                  */
    Color line;         /* hairlines                               */
    Color line_strong;  /* input borders, stronger outlines        */
    Color orange;       /* signal orange: action, focus, selection */
    Color orange_hover;
    Color orange_press;
    Color orange_text;  /* small orange text on paper              */
    Color green;        /* success on paper                        */
    Color green_bright; /* success on ink                          */
    Color red;          /* errors on paper                         */
    Color red_bright;   /* errors on ink                           */
    Color dark_muted;   /* secondary text on ink                   */
    Color dark_line;    /* separators on ink                       */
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
float ui_draw_text_ellipsis_centered(const UiFonts *fonts, UiFontId id, const char *text, float center_x,
                                     float y, float max_width, Color color);
float ui_draw_text_right(const UiFonts *fonts, UiFontId id, const char *text, float right_x, float y,
                         Color color);
float ui_draw_text_right_spaced(const UiFonts *fonts, UiFontId id, const char *text, float right_x, float y,
                                float spacing, Color color);
float ui_font_line_center_y(const UiFonts *fonts, UiFontId id, float center_y);

/* Shapes */
float ui_roundness(Rectangle rec, float radius);
void ui_rect(Rectangle rec, float radius, Color color);
void ui_rect_outline(Rectangle rec, float radius, float thickness, Color color);
void ui_divider(float x, float y, float width, Color color);
void ui_vdivider(float x, float y, float height, Color color);

/* Panel helpers: tiny, controlled shadow + hairline frame. */
void ui_panel(Rectangle rec, float radius, Color fill, Color border);
void ui_panel_footer(Rectangle panel, float footer_h, float radius, Color fill, Color border);
void ui_scrollbar(Rectangle track, float scroll, float max_scroll, float content_size);

/* Brand + editorial primitives */
void ui_logo_mark(Rectangle rec);
void ui_draw_bracket_label(const UiFonts *fonts, float x, float y, const char *index_text, const char *label,
                           Color index_color, Color label_color);
float ui_keycap(const UiFonts *fonts, float x, float center_y, const char *label);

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
    UI_BTN_PRIMARY = 0,   /* ink fill, paper text; hover turns signal orange */
    UI_BTN_ACCENT,        /* signal orange fill, ink text                    */
    UI_BTN_SECONDARY,     /* paper fill, hairline outline                    */
    UI_BTN_GHOST,         /* quiet neutral text button                       */
    UI_BTN_GHOST_DANGER   /* quiet destructive text button                   */
} UiButtonStyle;

typedef struct UiButtonState {
    bool clicked;
    bool hovered;
    bool held;
} UiButtonState;

UiButtonState ui_button(const UiFonts *fonts, Rectangle rec, const char *label, UiFontId font, UiIcon icon,
                        UiButtonStyle style, bool enabled);

#endif /* UI_H */
