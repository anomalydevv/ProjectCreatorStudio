#include "app.h"

#include "platform_win.h"
#include "raylib.h"
#include "store.h"
#include "ui.h"

#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_PROJECTS 2048
#define INPUT_MAX 768
#define TOAST_TEXT_MAX 768

/* Layout grid: drafting-paper rails, hairline rules and flat table lists. */
#define OUTER_MARGIN 32.0f
#define BODY_Y 88.0f
#define BOTTOM_MARGIN 28.0f
#define LIST_HEADER_H 72.0f
#define FOOTER_H 38.0f
#define TOP_INSET 12.0f
#define MAIN_LEFT_W 320.0f
#define DETAIL_LEFT_W 332.0f
#define COLUMN_GAP 24.0f
#define MAIN_ROW_H 76.0f
#define PROJECT_ROW_H 64.0f
#define SELECTED_CARD_H 196.0f
#define CARD_GAP 18.0f
#define PANEL_RADIUS 10.0f

/* ------------------------------------------------------------------------- */
/* State                                                                     */
/* ------------------------------------------------------------------------- */

typedef enum AppView {
    VIEW_MAIN = 0,
    VIEW_DETAIL
} AppView;

typedef enum ToastKind {
    TOAST_INFO = 0,
    TOAST_SUCCESS,
    TOAST_ERROR
} ToastKind;

typedef struct ProjectList {
    char names[MAX_PROJECTS][PLATFORM_ENTRY_NAME_MAX];
    int count;
} ProjectList;

typedef struct Toast {
    char message[TOAST_TEXT_MAX];
    ToastKind kind;
    float timer;
    float duration;
} Toast;

typedef struct App {
    UiFonts fonts;
    DirectoryStore store;
    AppView view;

    int active_dir;
    bool detail_missing;
    ProjectList projects;
    int selected_project;

    float main_scroll;
    float main_scroll_target;
    bool scroll_to_end_main;

    float project_scroll;
    float project_scroll_target;

    char input[INPUT_MAX];
    bool input_focused;
    char input_error[TOAST_TEXT_MAX];

    int last_click_index;
    double last_click_time;

    Toast toast;
} App;

typedef struct BaseMetrics {
    float x0;
    float cw;
    float body_y;
    float body_h;
} BaseMetrics;

typedef struct MainLayout {
    BaseMetrics base;
    Rectangle left;
    Rectangle right_panel;
    Rectangle list;
} MainLayout;

typedef struct DetailLayout {
    BaseMetrics base;
    Rectangle selected_card;
    Rectangle create_card;
    Rectangle right_panel;
    Rectangle project_list;
    Rectangle input_rect;
    Rectangle create_btn;
    Rectangle open_btn;
} DetailLayout;

static void frame_main(App *app, float dt);
static void frame_detail(App *app, float dt);

/* ------------------------------------------------------------------------- */
/* Small helpers                                                             */
/* ------------------------------------------------------------------------- */

static void toast_showf(App *app, ToastKind kind, const char *fmt, ...) {
    char buffer[TOAST_TEXT_MAX];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buffer, sizeof(buffer), fmt, args);
    va_end(args);

    /* Never leave a partially cut UTF-8 sequence at the end of a message. */
    size_t len = strlen(buffer);
    size_t i = len;
    while (i > 0 && (((unsigned char)buffer[i - 1] & 0xC0) == 0x80)) i--;
    if (i > 0) {
        unsigned char lead = (unsigned char)buffer[i - 1];
        int needed = 1;
        if ((lead & 0xE0) == 0xC0) needed = 2;
        else if ((lead & 0xF0) == 0xE0) needed = 3;
        else if ((lead & 0xF8) == 0xF0) needed = 4;
        if (i - 1 + (size_t)needed > len) buffer[i - 1] = '\0';
    }

    snprintf(app->toast.message, sizeof(app->toast.message), "%s", buffer);
    app->toast.kind = kind;
    app->toast.duration = (kind == TOAST_ERROR) ? 4.6f : (kind == TOAST_INFO ? 3.0f : 3.4f);
    app->toast.timer = app->toast.duration;
}

static const char *toast_label(ToastKind kind) {
    switch (kind) {
        case TOAST_SUCCESS: return "TAMAM";
        case TOAST_ERROR: return "HATA";
        case TOAST_INFO:
        default: return "BİLGİ";
    }
}

static Color toast_accent(ToastKind kind) {
    switch (kind) {
        case TOAST_SUCCESS: return THEME.green_bright;
        case TOAST_ERROR: return THEME.red_bright;
        case TOAST_INFO:
        default: return THEME.orange_hover;
    }
}

static void update_scroll(float *scroll, float *target, float dt, float max_scroll) {
    if (max_scroll < 0.0f) max_scroll = 0.0f;
    if (*target > max_scroll) *target = max_scroll;
    if (*target < 0.0f) *target = 0.0f;
    float diff = *target - *scroll;
    if (fabsf(diff) < 0.08f) {
        *scroll = *target;
    } else {
        *scroll += diff * fminf(1.0f, dt * 16.0f);
    }
    if (*scroll < 0.0f) *scroll = 0.0f;
    if (*scroll > max_scroll) *scroll = max_scroll;
}

static void trim_copy(const char *src, char *dst, size_t cap) {
    const char *start = src;
    while (*start != '\0' && isspace((unsigned char)*start)) start++;
    const char *end = start + strlen(start);
    while (end > start && isspace((unsigned char)end[-1])) end--;
    size_t n = (size_t)(end - start);
    if (n >= cap) n = cap - 1;
    if (n > 0) memcpy(dst, start, n);
    dst[n] = '\0';
}

static void refresh_counts(App *app) {
    for (int i = 0; i < app->store.count; i++) {
        app->store.items[i].project_count = platform_count_subdirs(app->store.items[i].path);
    }
}

static int find_project_index(const App *app, const char *name) {
    for (int i = 0; i < app->projects.count; i++) {
        if (strcmp(app->projects.names[i], name) == 0) return i;
    }
    return -1;
}

static bool active_project_path(const App *app, int index, char *out, size_t out_size) {
    if (app->active_dir < 0 || app->active_dir >= app->store.count) return false;
    if (index < 0 || index >= app->projects.count) return false;
    return platform_path_join(app->store.items[app->active_dir].path, app->projects.names[index],
                              out, out_size);
}

/* ------------------------------------------------------------------------- */
/* Layout                                                                    */
/* ------------------------------------------------------------------------- */

static BaseMetrics compute_base_metrics(void) {
    BaseMetrics b;
    float w = (float)GetScreenWidth();
    float h = (float)GetScreenHeight();
    float content = w - OUTER_MARGIN * 2.0f;
    if (content > 1360.0f) {
        content = 1360.0f;
        b.x0 = (w - content) * 0.5f;
    } else {
        b.x0 = OUTER_MARGIN;
    }
    b.cw = content;
    b.body_y = BODY_Y;
    b.body_h = h - BODY_Y - BOTTOM_MARGIN;
    return b;
}

static MainLayout compute_main_layout(void) {
    MainLayout l;
    memset(&l, 0, sizeof(l));
    l.base = compute_base_metrics();
    float right_x = l.base.x0 + MAIN_LEFT_W + COLUMN_GAP;
    float right_w = l.base.cw - MAIN_LEFT_W - COLUMN_GAP;
    l.left = (Rectangle){l.base.x0, l.base.body_y, MAIN_LEFT_W, l.base.body_h};
    l.right_panel = (Rectangle){right_x, l.base.body_y + LIST_HEADER_H, right_w,
                                l.base.body_h - LIST_HEADER_H};
    l.list = (Rectangle){l.right_panel.x + 2.0f, l.right_panel.y + TOP_INSET,
                         l.right_panel.width - 4.0f, l.right_panel.height - TOP_INSET - FOOTER_H};
    return l;
}

static DetailLayout compute_detail_layout(void) {
    DetailLayout l;
    memset(&l, 0, sizeof(l));
    l.base = compute_base_metrics();

    float x0 = l.base.x0;
    float body_y = l.base.body_y;
    float body_h = l.base.body_h;

    l.selected_card = (Rectangle){x0, body_y, DETAIL_LEFT_W, SELECTED_CARD_H};
    l.create_card = (Rectangle){x0, body_y + SELECTED_CARD_H + CARD_GAP, DETAIL_LEFT_W,
                                body_h - SELECTED_CARD_H - CARD_GAP};

    float right_x = x0 + DETAIL_LEFT_W + COLUMN_GAP;
    float right_w = l.base.cw - DETAIL_LEFT_W - COLUMN_GAP;
    l.right_panel = (Rectangle){right_x, body_y + LIST_HEADER_H, right_w, body_h - LIST_HEADER_H};
    l.project_list = (Rectangle){l.right_panel.x + 2.0f, l.right_panel.y + TOP_INSET,
                                 l.right_panel.width - 4.0f, l.right_panel.height - TOP_INSET - FOOTER_H};

    l.input_rect = (Rectangle){l.create_card.x + 22.0f, l.create_card.y + 148.0f, 288.0f, 46.0f};
    l.create_btn = (Rectangle){l.create_card.x + 22.0f,
                                l.create_card.y + l.create_card.height - 20.0f - 48.0f, 288.0f, 48.0f};
    l.open_btn = (Rectangle){l.selected_card.x + 22.0f,
                              l.selected_card.y + l.selected_card.height - 20.0f - 48.0f, 288.0f, 48.0f};
    return l;
}

static void ensure_project_visible(App *app, int index) {
    if (index < 0 || index >= app->projects.count) return;
    DetailLayout l = compute_detail_layout();

    float top = (float)index * PROJECT_ROW_H;
    float bottom = top + PROJECT_ROW_H;
    if (top < app->project_scroll_target) app->project_scroll_target = top;
    if (bottom > app->project_scroll_target + l.project_list.height) {
        app->project_scroll_target = bottom - l.project_list.height;
    }

    float content_h = (float)app->projects.count * PROJECT_ROW_H;
    float max_scroll = fmaxf(0.0f, content_h - l.project_list.height);
    if (app->project_scroll_target > max_scroll) app->project_scroll_target = max_scroll;
    if (app->project_scroll_target < 0.0f) app->project_scroll_target = 0.0f;
}

/* ------------------------------------------------------------------------- */
/* Directory + project actions                                               */
/* ------------------------------------------------------------------------- */

static void add_directory_interactive(App *app) {
    if (app->store.count >= DIRS_MAX) {
        toast_showf(app, TOAST_ERROR, "En fazla %d dizin ekleyebilirsin.", DIRS_MAX);
        return;
    }

    char raw_path[DIR_PATH_MAX];
    PickResult pick = platform_pick_folder(NULL, raw_path, sizeof(raw_path));
    if (pick == PICK_CANCELLED) return;
    if (pick != PICK_SELECTED) {
        toast_showf(app, TOAST_ERROR, "Klasör seçici açılamadı.");
        return;
    }

    int result = store_add(&app->store, raw_path);
    if (result == STORE_ADDED) {
        refresh_counts(app);
        app->scroll_to_end_main = true;
        const char *name = app->store.items[app->store.count - 1].name;
        if (store_save(&app->store)) {
            toast_showf(app, TOAST_SUCCESS, "Dizin eklendi: %s", name);
        } else {
            toast_showf(app, TOAST_ERROR, "Dizin eklendi ancak liste kaydedilemedi.");
        }
    } else if (result == STORE_ADD_DUPLICATE) {
        toast_showf(app, TOAST_INFO, "Bu dizin zaten listede.");
    } else if (result == STORE_ADD_FULL) {
        toast_showf(app, TOAST_ERROR, "En fazla %d dizin ekleyebilirsin.", DIRS_MAX);
    } else {
        toast_showf(app, TOAST_ERROR, "Seçilen dizin eklenemedi.");
    }
}

static void remove_directory_at(App *app, int index) {
    if (index < 0 || index >= app->store.count) return;
    if (!store_remove_at(&app->store, index)) return;
    if (store_save(&app->store)) {
        toast_showf(app, TOAST_INFO, "Dizin listeden kaldırıldı.");
    } else {
        toast_showf(app, TOAST_ERROR, "Dizin kaldırıldı ancak değişiklik kaydedilemedi.");
    }
}

static bool scan_active_directory(App *app) {
    if (app->active_dir < 0 || app->active_dir >= app->store.count) return false;
    ProjectDirectory *dir = &app->store.items[app->active_dir];
    int n = platform_list_subdirs(dir->path, app->projects.names, MAX_PROJECTS);
    if (n < 0) {
        app->projects.count = 0;
        app->detail_missing = true;
        app->selected_project = -1;
        dir->project_count = platform_count_subdirs(dir->path);
        return false;
    }
    app->projects.count = n;
    app->detail_missing = false;
    dir->project_count = n;
    if (app->selected_project >= n) app->selected_project = n - 1;
    return true;
}

static bool open_directory(App *app, int index) {
    if (index < 0 || index >= app->store.count) return false;
    const char *path = app->store.items[index].path;
    if (!platform_dir_exists(path)) {
        refresh_counts(app);
        toast_showf(app, TOAST_ERROR, "Dizin bulunamadı. Listeden kaldırabilirsin.");
        return false;
    }

    app->view = VIEW_DETAIL;
    app->active_dir = index;
    app->selected_project = -1;
    app->project_scroll = 0.0f;
    app->project_scroll_target = 0.0f;
    app->last_click_index = -1;
    app->last_click_time = 0.0;
    app->input[0] = '\0';
    app->input_error[0] = '\0';
    app->input_focused = false;

    if (!scan_active_directory(app)) {
        toast_showf(app, TOAST_ERROR, "Dizin okunamadı.");
    }
    return true;
}

static void leave_detail(App *app) {
    app->view = VIEW_MAIN;
    app->active_dir = -1;
    app->detail_missing = false;
    app->projects.count = 0;
    app->selected_project = -1;
    app->project_scroll = 0.0f;
    app->project_scroll_target = 0.0f;
    app->input_focused = false;
    app->input[0] = '\0';
    app->input_error[0] = '\0';
    app->last_click_index = -1;
    app->last_click_time = 0.0;
    refresh_counts(app);
}

static void refresh_projects_action(App *app) {
    char selected_name[PLATFORM_ENTRY_NAME_MAX];
    selected_name[0] = '\0';
    if (app->selected_project >= 0 && app->selected_project < app->projects.count && !app->detail_missing) {
        snprintf(selected_name, sizeof(selected_name), "%s", app->projects.names[app->selected_project]);
    }

    if (scan_active_directory(app)) {
        app->selected_project = selected_name[0] != '\0' ? find_project_index(app, selected_name) : -1;
        if (app->projects.count == 0) {
            app->project_scroll = 0.0f;
            app->project_scroll_target = 0.0f;
        }
        toast_showf(app, TOAST_INFO, "Proje listesi yenilendi.");
    } else {
        toast_showf(app, TOAST_ERROR, "Dizin bulunamadı veya okunamadı.");
    }
}

static void open_project_action(App *app, int index) {
    if (app->detail_missing) {
        toast_showf(app, TOAST_ERROR, "Dizin bulunamadı.");
        return;
    }
    if (index < 0 || index >= app->projects.count) {
        toast_showf(app, TOAST_INFO, "Önce bir proje seç.");
        return;
    }

    char path[DIR_PATH_MAX];
    if (!active_project_path(app, index, path, sizeof(path))) {
        toast_showf(app, TOAST_ERROR, "Proje yolu oluşturulamadı.");
        return;
    }

    char err[512];
    if (platform_open_in_vscode(path, err, sizeof(err))) {
        toast_showf(app, TOAST_SUCCESS, "VS Code ile açılıyor: %s", app->projects.names[index]);
    } else {
        toast_showf(app, TOAST_ERROR, "VS Code açılamadı: %s", err);
    }
}

static void set_input_error(App *app, const char *message) {
    snprintf(app->input_error, sizeof(app->input_error), "%s", message);
    app->input_focused = true;
}

static void create_project_action(App *app) {
    if (app->active_dir < 0 || app->active_dir >= app->store.count) return;
    if (app->detail_missing) {
        set_input_error(app, "Dizin bulunamadığı için proje oluşturulamıyor.");
        return;
    }

    char name[INPUT_MAX];
    trim_copy(app->input, name, sizeof(name));
    if (name[0] == '\0') {
        set_input_error(app, "Proje adı boş olamaz.");
        return;
    }

    char err[512];
    if (!platform_validate_project_name(name, err, sizeof(err))) {
        set_input_error(app, err);
        return;
    }

    ProjectDirectory *dir = &app->store.items[app->active_dir];
    char project_path[DIR_PATH_MAX];
    if (!platform_path_join(dir->path, name, project_path, sizeof(project_path))) {
        set_input_error(app, "Proje yolu çok uzun.");
        return;
    }

    if (!platform_create_dir(project_path, err, sizeof(err))) {
        set_input_error(app, err);
        return;
    }

    app->input[0] = '\0';
    app->input_error[0] = '\0';
    app->input_focused = false;

    if (scan_active_directory(app)) {
        int index = find_project_index(app, name);
        app->selected_project = index;
        if (index >= 0) ensure_project_visible(app, index);
    }

    if (platform_open_in_vscode(project_path, err, sizeof(err))) {
        toast_showf(app, TOAST_SUCCESS, "Proje oluşturuldu: %s", name);
    } else {
        toast_showf(app, TOAST_ERROR, "Proje oluşturuldu ancak VS Code açılamadı: %s", err);
    }
}

/* ------------------------------------------------------------------------- */
/* Text input                                                                */
/* ------------------------------------------------------------------------- */

static bool input_append_utf8(App *app, const char *bytes, size_t n) {
    size_t len = strlen(app->input);
    if (len + n >= INPUT_MAX) return false;
    memcpy(app->input + len, bytes, n);
    app->input[len + n] = '\0';
    return true;
}

static void clear_input_error_if_any(App *app) {
    if (app->input_error[0] != '\0') app->input_error[0] = '\0';
}

static void handle_text_input(App *app) {
    if (!app->input_focused) return;

    bool changed = false;
    bool ctrl = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
    if (ctrl && IsKeyPressed(KEY_V)) {
        const char *clip = GetClipboardText();
        if (clip != NULL) {
            const unsigned char *p = (const unsigned char *)clip;
            while (*p != 0) {
                unsigned char c = *p;
                int seq = 0;
                if (c < 0x80) seq = 1;
                else if ((c & 0xE0) == 0xC0) seq = 2;
                else if ((c & 0xF0) == 0xE0) seq = 3;
                else if ((c & 0xF8) == 0xF0) seq = 4;

                if (seq == 0) {
                    p++;
                    continue;
                }
                bool valid = true;
                for (int j = 1; j < seq; j++) {
                    if (p[j] == 0 || (p[j] & 0xC0) != 0x80) {
                        valid = false;
                        break;
                    }
                }
                if (!valid) {
                    p++;
                    continue;
                }
                if (seq == 1 && (c < 32 || c == 127)) {
                    p++;
                    continue;
                }
                if (input_append_utf8(app, (const char *)p, (size_t)seq)) changed = true;
                p += seq;
            }
        }
    }

    int cp;
    while ((cp = GetCharPressed()) > 0) {
        if (cp < 32 || cp == 127) continue;
        int size = 0;
        const char *utf8 = CodepointToUTF8(cp, &size);
        if (utf8 != NULL && size > 0) {
            if (input_append_utf8(app, utf8, (size_t)size)) changed = true;
        }
    }

    if (IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) {
        size_t len = strlen(app->input);
        if (len > 0) {
            size_t cut = len - 1;
            while (cut > 0 && (((unsigned char)app->input[cut] & 0xC0) == 0x80)) cut--;
            app->input[cut] = '\0';
            changed = true;
        }
    }

    if (changed) clear_input_error_if_any(app);
}

/* ------------------------------------------------------------------------- */
/* Shared drawing                                                            */
/* ------------------------------------------------------------------------- */

static void draw_background(void) {
    int w = GetScreenWidth();
    int h = GetScreenHeight();
    DrawRectangle(0, 0, w, h, THEME.paper);
    /* Drafting-paper dots: subtle character in the gutters and masthead. */
    for (int y = 14; y < h; y += 24) {
        for (int x = 14; x < w; x += 24) {
            DrawRectangle(x, y, 2, 2, THEME.dot);
        }
    }
}

static void draw_masthead_hairline(const BaseMetrics *b) {
    ui_divider(b->x0, 64.0f, b->cw, THEME.line);
    DrawRectangle((int)b->x0, 63, 28, 3, THEME.orange);
}

static void draw_brand_block(const App *app, const BaseMetrics *b, float *brand_end_x) {
    Rectangle logo = {b->x0, 18.0f, 30.0f, 30.0f};
    ui_logo_mark(logo);

    float brand_x = b->x0 + 42.0f;
    float brand_y = ui_font_line_center_y(&app->fonts, UI_FONT_SEMI_20, 33.0f);
    float brand_w = ui_draw_text(&app->fonts, UI_FONT_SEMI_20, "Proje Oluşturucu", brand_x, brand_y, THEME.ink);
    if (brand_end_x != NULL) *brand_end_x = brand_x + brand_w;
}

static void draw_version_tag(const App *app, float right_x) {
    const char *tag = "v1.1";
    float w = ui_text_w(&app->fonts, UI_FONT_MONO_11, tag) + 14.0f;
    Rectangle rec = {right_x - w, 22.0f, w, 22.0f};
    ui_rect(rec, 4.0f, ColorAlpha(THEME.ink, 0.045f));
    ui_rect_outline(rec, 4.0f, 1.0f, THEME.line_strong);
    ui_draw_text_centered(&app->fonts, UI_FONT_MONO_11, tag, rec.x + rec.width * 0.5f,
                          ui_font_line_center_y(&app->fonts, UI_FONT_MONO_11, 33.0f), THEME.muted);

    /* Small orange square + "YEREL" marker left of the version tag. */
    float label_w = ui_text_w_spaced(&app->fonts, UI_FONT_MONO_SEMI_12, "YEREL", 0.6f);
    float cx = rec.x - 18.0f;
    ui_draw_text_right_spaced(&app->fonts, UI_FONT_MONO_SEMI_12, "YEREL", cx, ui_font_line_center_y(&app->fonts, UI_FONT_MONO_SEMI_12, 33.0f),
                              0.6f, THEME.muted);
    DrawRectangle((int)(cx - label_w - 13.0f), 30, 6, 6, THEME.orange);
}

static void draw_masthead_main(const App *app, const BaseMetrics *b) {
    draw_brand_block(app, b, NULL);
    draw_version_tag(app, b->x0 + b->cw);
    draw_masthead_hairline(b);
}

static void draw_right_marker_label(const App *app, float right_x, float center_y, const char *text,
                                    Color marker, Color text_color) {
    float tw = ui_text_w_spaced(&app->fonts, UI_FONT_MONO_SEMI_12, text, 0.6f);
    float x = right_x - tw;
    DrawRectangle((int)roundf(x - 15.0f), (int)roundf(center_y - 3.0f), 6, 6, marker);
    ui_draw_text_spaced(&app->fonts, UI_FONT_MONO_SEMI_12, text, x,
                        ui_font_line_center_y(&app->fonts, UI_FONT_MONO_SEMI_12, center_y), 0.6f, text_color);
}

static void draw_toast(const App *app) {
    const Toast *t = &app->toast;
    if (t->timer <= 0.0f || t->message[0] == '\0') return;

    float alpha = t->timer / 0.28f;
    if (alpha > 1.0f) alpha = 1.0f;
    if (alpha <= 0.0f) return;

    float w = (float)GetScreenWidth();
    float h = (float)GetScreenHeight();

    const char *label = toast_label(t->kind);
    float label_w = ui_text_w_spaced(&app->fonts, UI_FONT_MONO_SEMI_12, label, 0.5f);
    float msg_w = ui_text_w(&app->fonts, UI_FONT_SANS_14, t->message);
    float box_w = 24.0f + label_w + 16.0f + msg_w + 24.0f;
    if (box_w < 300.0f) box_w = 300.0f;
    if (box_w > 840.0f) box_w = 840.0f;
    float box_h = 46.0f;
    float x = (w - box_w) * 0.5f;
    float y = h - 72.0f + (1.0f - alpha) * 10.0f;
    Rectangle box = {x, y, box_w, box_h};

    Color accent = toast_accent(t->kind);
    ui_rect((Rectangle){box.x, box.y + 4.0f, box.width, box.height}, 8.0f, ColorAlpha(THEME.ink, 0.22f * alpha));
    ui_rect(box, 8.0f, (Color){THEME.ink.r, THEME.ink.g, THEME.ink.b, (unsigned char)(250.0f * alpha)});
    ui_rect_outline(box, 8.0f, 1.0f, ColorAlpha(THEME.white, 0.08f * alpha));

    /* Accent tick + kind label + message, like a tiny status line. */
    ui_rect((Rectangle){box.x + 12.0f, box.y + 14.0f, 3.0f, box.height - 28.0f}, 1.5f, ColorAlpha(accent, alpha));
    float cy = box.y + box.height * 0.5f;
    ui_draw_text_spaced(&app->fonts, UI_FONT_MONO_SEMI_12, label, box.x + 24.0f,
                        ui_font_line_center_y(&app->fonts, UI_FONT_MONO_SEMI_12, cy), 0.5f, ColorAlpha(accent, alpha));
    float msg_x = box.x + 24.0f + label_w + 16.0f;
    float msg_max = box.x + box.width - 24.0f - msg_x;
    ui_draw_text_ellipsis(&app->fonts, UI_FONT_SANS_14, t->message, msg_x,
                          ui_font_line_center_y(&app->fonts, UI_FONT_SANS_14, cy), msg_max,
                          ColorAlpha(THEME.paper, alpha));
}

/* ------------------------------------------------------------------------- */
/* Main screen                                                               */
/* ------------------------------------------------------------------------- */

static void draw_ledger_row(const App *app, float px, float right_x, float top, float h, const char *label,
                            int value) {
    const UiFonts *fonts = &app->fonts;
    float cy = top + h * 0.5f;
    ui_draw_text_spaced(fonts, UI_FONT_MONO_SEMI_12, label, px,
                        ui_font_line_center_y(fonts, UI_FONT_MONO_SEMI_12, cy), 0.7f, THEME.muted);
    char number[24];
    snprintf(number, sizeof(number), "%02d", value);
    ui_draw_text_right(fonts, UI_FONT_MONO_22, number, right_x,
                       ui_font_line_center_y(fonts, UI_FONT_MONO_22, cy), THEME.ink);
}

static void draw_flow_step(const App *app, float px, float cy, const char *number, const char *text) {
    const UiFonts *fonts = &app->fonts;
    ui_draw_text(fonts, UI_FONT_MONO_11, number, px, ui_font_line_center_y(fonts, UI_FONT_MONO_11, cy),
                 THEME.orange_text);
    ui_draw_text(fonts, UI_FONT_SANS_14, text, px + 34.0f, ui_font_line_center_y(fonts, UI_FONT_SANS_14, cy),
                 THEME.ink_soft);
}

static void draw_main_left(App *app, const MainLayout *l) {
    const UiFonts *fonts = &app->fonts;
    Rectangle card = l->left;
    float px = card.x + 24.0f;
    float inner_w = card.width - 48.0f;
    float right_x = px + inner_w;
    float y = card.y;

    ui_panel(card, PANEL_RADIUS, THEME.surface, THEME.line);

    ui_draw_bracket_label(fonts, px, y + 24.0f, "01", "DİZİN EKLE", THEME.orange, THEME.muted);
    ui_draw_text(fonts, UI_FONT_SEMI_28, "Yeni dizin ekle", px, y + 46.0f, THEME.ink);
    ui_draw_text(fonts, UI_FONT_SANS_14, "Bir proje klasörü seç,", px, y + 90.0f, THEME.muted);
    ui_draw_text(fonts, UI_FONT_SANS_14, "içindeki projeleri tek listede topla.", px, y + 111.0f, THEME.muted);

    UiButtonState add = ui_button(fonts, (Rectangle){px, y + 148.0f, inner_w, 48.0f}, "Proje Dizini Ekle",
                                  UI_FONT_SEMI_15, UI_ICON_PLUS, UI_BTN_ACCENT, true);

    ui_divider(px, y + 222.0f, inner_w, THEME.line);

    int total_projects = 0;
    for (int i = 0; i < app->store.count; i++) {
        if (app->store.items[i].project_count > 0) total_projects += app->store.items[i].project_count;
    }
    draw_ledger_row(app, px, right_x, y + 232.0f, 40.0f, "KAYITLI DİZİN", app->store.count);
    ui_divider(px, y + 273.0f, inner_w, THEME.line);
    draw_ledger_row(app, px, right_x, y + 274.0f, 40.0f, "TOPLAM PROJE", total_projects);
    ui_divider(px, y + 315.0f, inner_w, THEME.line);

    ui_draw_text_spaced(fonts, UI_FONT_MONO_SEMI_12, "AKIŞ", px, y + 334.0f, 0.7f, THEME.faint);
    draw_flow_step(app, px, y + 368.0f, "01", "Dizin ekle");
    draw_flow_step(app, px, y + 396.0f, "02", "Projeyi seç");
    draw_flow_step(app, px, y + 424.0f, "03", "Code ile aç");

    /* Pinned note: reads like a manual footnote, not a marketing card. */
    Rectangle note = {px, card.y + card.height - 24.0f - 68.0f, inner_w, 68.0f};
    ui_rect(note, 4.0f, THEME.paper_2);
    ui_rect((Rectangle){note.x, note.y + 12.0f, 3.0f, note.height - 24.0f}, 1.5f, THEME.orange);
    ui_draw_text_spaced(fonts, UI_FONT_MONO_SEMI_12, "NOT", note.x + 14.0f, note.y + 9.0f, 0.6f, THEME.orange_text);
    ui_draw_text(fonts, UI_FONT_SANS_13, "Kaldır yalnızca listeden çıkarır;", note.x + 14.0f, note.y + 28.0f,
                 THEME.ink_soft);
    ui_draw_text(fonts, UI_FONT_SANS_13, "klasör diskte kalır.", note.x + 14.0f, note.y + 45.0f, THEME.ink_soft);

    if (add.clicked) add_directory_interactive(app);
}

static void draw_list_header(const App *app, float x, float y, float width, const char *title,
                             const char *subtitle, const char *count_text) {
    const UiFonts *fonts = &app->fonts;
    ui_draw_text(fonts, UI_FONT_SEMI_28, title, x, y + 2.0f, THEME.ink);
    ui_draw_text(fonts, UI_FONT_SANS_14, subtitle, x, y + 41.0f, THEME.muted);
    draw_right_marker_label(app, x + width, y + 17.0f, count_text, THEME.orange, THEME.muted);
}

static void draw_main_empty_state(App *app, const MainLayout *l) {
    const UiFonts *fonts = &app->fonts;
    Rectangle panel = l->right_panel;
    float cx = panel.x + panel.width * 0.5f;
    float content_cy = panel.y + (panel.height - FOOTER_H) * 0.5f;
    float top = content_cy - 103.0f;

    Rectangle tile = {cx - 36.0f, top, 72.0f, 72.0f};
    ui_rect(tile, 9.0f, THEME.paper_2);
    ui_rect_outline(tile, 9.0f, 1.0f, THEME.line_strong);
    ui_icon(UI_ICON_FOLDER, (Vector2){tile.x + 36.0f, tile.y + 34.0f}, 30.0f, THEME.ink);

    Rectangle badge = {tile.x + 52.0f, tile.y + 52.0f, 22.0f, 22.0f};
    ui_rect((Rectangle){badge.x - 2.0f, badge.y - 2.0f, badge.width + 4.0f, badge.height + 4.0f}, 7.0f, THEME.surface);
    ui_rect(badge, 5.0f, THEME.orange);
    ui_icon(UI_ICON_PLUS, (Vector2){badge.x + 11.0f, badge.y + 11.0f}, 12.0f, THEME.ink);

    ui_draw_text_centered(fonts, UI_FONT_SEMI_20, "Henüz dizin eklenmedi", cx, top + 96.0f, THEME.ink);
    ui_draw_text_centered(fonts, UI_FONT_SANS_14, "Başlamak için bir proje klasörü ekle.", cx, top + 127.0f,
                          THEME.muted);

    UiButtonState add = ui_button(fonts, (Rectangle){cx - 84.0f, top + 164.0f, 168.0f, 42.0f}, "Dizin Ekle",
                                  UI_FONT_SEMI_15, UI_ICON_PLUS, UI_BTN_SECONDARY, true);
    if (add.clicked) add_directory_interactive(app);
}

static void draw_main_panel(App *app, const MainLayout *l) {
    const UiFonts *fonts = &app->fonts;
    Rectangle panel = l->right_panel;
    Rectangle list = l->list;
    Vector2 mouse = GetMousePosition();
    bool mouse_in_list = CheckCollisionPointRec(mouse, list);
    int n = app->store.count;

    ui_panel(panel, PANEL_RADIUS, THEME.surface, THEME.line);

    if (n == 0) {
        draw_main_empty_state(app, l);
    } else {
        float content_h = (float)n * MAIN_ROW_H;
        float max_scroll = fmaxf(0.0f, content_h - list.height);

        float wheel = GetMouseWheelMove();
        if (mouse_in_list && wheel != 0.0f) {
            app->main_scroll_target -= wheel * 76.0f;
        }
        update_scroll(&app->main_scroll, &app->main_scroll_target, GetFrameTime(), max_scroll);

        BeginScissorMode((int)list.x, (int)list.y, (int)list.width, (int)list.height);

        for (int i = 0; i < n; i++) {
            float row_y = list.y + (float)i * MAIN_ROW_H - app->main_scroll;
            Rectangle row = {list.x, row_y, list.width, MAIN_ROW_H};
            if (row.y + row.height <= list.y || row.y >= list.y + list.height) continue;

            const ProjectDirectory *dir = &app->store.items[i];
            Rectangle remove_rect = {row.x + row.width - 150.0f, row.y + (MAIN_ROW_H - 30.0f) * 0.5f, 76.0f, 30.0f};
            bool over_remove = mouse_in_list && CheckCollisionPointRec(mouse, remove_rect);
            bool row_hover = mouse_in_list && !over_remove && CheckCollisionPointRec(mouse, row);

            if (row_hover) {
                DrawRectangleRec(row, THEME.paper_2);
                DrawRectangle((int)row.x, (int)(row.y + 18.0f), 3, (int)(MAIN_ROW_H - 36.0f), THEME.orange);
            }

            /* Flat index rail, dark tile, name + mono path. */
            char index_text[16];
            snprintf(index_text, sizeof(index_text), "%02d", i + 1);
            float cy = row.y + MAIN_ROW_H * 0.5f;
            ui_draw_text(fonts, UI_FONT_MONO_11, index_text, row.x + 20.0f,
                         ui_font_line_center_y(fonts, UI_FONT_MONO_11, cy),
                         row_hover ? THEME.ink_soft : THEME.faint);

            Rectangle tile = {row.x + 54.0f, cy - 19.0f, 38.0f, 38.0f};
            ui_rect(tile, 7.0f, row_hover ? THEME.orange : THEME.ink);
            ui_icon(UI_ICON_FOLDER, (Vector2){tile.x + 19.0f, tile.y + 19.0f}, 19.0f,
                    row_hover ? THEME.ink : THEME.paper);

            float name_x = row.x + 108.0f;
            char count_text[48];
            bool missing = (dir->project_count < 0);
            if (missing) snprintf(count_text, sizeof(count_text), "Bulunamadı");
            else snprintf(count_text, sizeof(count_text), "%d proje", dir->project_count);
            float count_w = ui_text_w(fonts, UI_FONT_MONO_12, count_text);
            float count_right = remove_rect.x - 18.0f;
            float name_max_w = (count_right - count_w) - 16.0f - name_x;

            ui_draw_text_ellipsis(fonts, UI_FONT_MED_16, dir->name, name_x, row.y + 20.0f, name_max_w, THEME.ink);
            ui_draw_text_ellipsis(fonts, UI_FONT_MONO_12, dir->path, name_x, row.y + 44.0f, name_max_w,
                                  THEME.muted);
            ui_draw_text_right(fonts, UI_FONT_MONO_12, count_text, count_right,
                               ui_font_line_center_y(fonts, UI_FONT_MONO_12, cy),
                               missing ? THEME.red : THEME.muted);

            /* Chevron on the far right: orange when the row is live. */
            ui_icon(UI_ICON_CHEVRON_RIGHT, (Vector2){row.x + row.width - 24.0f, cy}, 16.0f,
                    row_hover ? THEME.orange : THEME.faint);

            ui_divider(row.x + 20.0f, row.y + MAIN_ROW_H - 1.0f, row.width - 40.0f, THEME.line);

            if (row_hover) SetMouseCursor(MOUSE_CURSOR_POINTING_HAND);

            UiButtonState rm = ui_button(fonts, remove_rect, "Kaldır", UI_FONT_MED_13, UI_ICON_CLOSE,
                                         UI_BTN_GHOST_DANGER, true);
            if (rm.clicked) {
                remove_directory_at(app, i);
                break;
            }
            if (row_hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                if (open_directory(app, i)) break;
            }
        }

        EndScissorMode();

        ui_scrollbar((Rectangle){list.x + list.width - 9.0f, list.y + 4.0f, 4.0f, list.height - 8.0f},
                     app->main_scroll, max_scroll, content_h);
    }

    /* Footer strip: quiet keyboard hint on the left, autosave on the right. */
    ui_panel_footer(panel, FOOTER_H, PANEL_RADIUS, THEME.paper_2, THEME.line);
    float fy = panel.y + panel.height - FOOTER_H;
    float fcy = fy + FOOTER_H * 0.5f;
    float hx = panel.x + 18.0f;
    hx += ui_keycap(fonts, hx, fcy, "Tıkla") + 7.0f;
    ui_draw_text(fonts, UI_FONT_SANS_13, "Dizini aç", hx, ui_font_line_center_y(fonts, UI_FONT_SANS_13, fcy),
                 THEME.muted);

    const char *auto_text = "Kayıtlar otomatik yapılır";
    float auto_w = ui_text_w(fonts, UI_FONT_SANS_13, auto_text);
    float auto_right = panel.x + panel.width - 18.0f;
    DrawCircleV((Vector2){auto_right - auto_w - 11.0f, fcy}, 3.0f, THEME.green);
    ui_draw_text_right(fonts, UI_FONT_SANS_13, auto_text, auto_right,
                       ui_font_line_center_y(fonts, UI_FONT_SANS_13, fcy), THEME.muted);

    ui_rect_outline(panel, PANEL_RADIUS, 1.0f, THEME.line);
}

static void frame_main(App *app, float dt) {
    (void)dt;
    MainLayout l = compute_main_layout();

    draw_masthead_main(app, &l.base);
    draw_main_left(app, &l);

    int n = app->store.count;
    char count_text[48];
    snprintf(count_text, sizeof(count_text), "%02d KAYITLI DİZİN", n);
    float rx = l.right_panel.x;
    float rw = l.right_panel.width;
    draw_list_header(app, rx, l.base.body_y, rw, "Dizinler", "Kayıtlı proje klasörlerin.", count_text);
    draw_main_panel(app, &l);
}

/* ------------------------------------------------------------------------- */
/* Detail screen                                                             */
/* ------------------------------------------------------------------------- */

static void draw_input_field(App *app, Rectangle r, bool disabled) {
    const UiFonts *fonts = &app->fonts;
    bool focused = app->input_focused && !disabled;
    Vector2 mouse = GetMousePosition();
    bool hovered = !disabled && CheckCollisionPointRec(mouse, r);
    if (hovered) SetMouseCursor(MOUSE_CURSOR_IBEAM);

    ui_rect(r, 6.0f, focused ? THEME.white : (Color){246, 244, 238, 255});
    if (focused) {
        ui_rect_outline((Rectangle){r.x - 3.0f, r.y - 3.0f, r.width + 6.0f, r.height + 6.0f}, 9.0f, 2.0f,
                        ColorAlpha(THEME.orange, 0.24f));
    }
    Color border = focused ? THEME.orange : (hovered ? (Color){168, 162, 150, 255} : THEME.line_strong);
    ui_rect_outline(r, 6.0f, focused ? 1.5f : 1.0f, border);

    float clip_x = r.x + 13.0f;
    float clip_w = r.width - 26.0f;
    float ty = ui_font_line_center_y(fonts, UI_FONT_MONO_14, r.y + r.height * 0.5f);
    bool caret_on = focused && fmodf((float)GetTime(), 1.0f) < 0.55f;
    Color caret_color = ColorAlpha(THEME.orange, 0.20f);

    if (app->input[0] == '\0') {
        ui_draw_text_ellipsis(fonts, UI_FONT_MONO_14, "ornek-proje", clip_x, ty, clip_w, THEME.faint);
        if (caret_on) {
            ui_rect((Rectangle){clip_x - 1.0f, r.y + 13.0f, 2.0f, r.height - 26.0f}, 1.0f, caret_color);
        }
        return;
    }

    float tw = ui_text_w(fonts, UI_FONT_MONO_14, app->input);
    float offset = fmaxf(0.0f, tw - clip_w);
    BeginScissorMode((int)(r.x + 8.0f), (int)(r.y + 3.0f), (int)(r.width - 16.0f), (int)(r.height - 6.0f));
    ui_draw_text(fonts, UI_FONT_MONO_14, app->input, clip_x - offset, ty, disabled ? THEME.faint : THEME.ink);
    if (caret_on) {
        ui_rect((Rectangle){clip_x + tw - offset + 2.0f, r.y + 13.0f, 2.0f, r.height - 26.0f}, 1.0f, caret_color);
    }
    EndScissorMode();
}

static void draw_selected_card(App *app, const DetailLayout *l) {
    const UiFonts *fonts = &app->fonts;
    Rectangle card = l->selected_card;
    float px = card.x + 22.0f;
    float pw = card.width - 44.0f;

    ui_panel(card, PANEL_RADIUS, THEME.surface, THEME.line);
    ui_draw_bracket_label(fonts, px, card.y + 20.0f, "01", "SEÇİLİ PROJE", THEME.orange, THEME.muted);

    bool has_selection = !app->detail_missing && app->selected_project >= 0 &&
                         app->selected_project < app->projects.count;

    if (has_selection) {
        const char *name = app->projects.names[app->selected_project];
        ui_draw_text_ellipsis(fonts, UI_FONT_SEMI_20, name, px, card.y + 46.0f, pw, THEME.ink);
        char path[DIR_PATH_MAX];
        const char *path_text = "Proje klasörü";
        if (active_project_path(app, app->selected_project, path, sizeof(path))) path_text = path;
        ui_draw_text_ellipsis(fonts, UI_FONT_MONO_12, path_text, px, card.y + 80.0f, pw, THEME.muted);
    } else {
        ui_draw_text(fonts, UI_FONT_MED_16, "Henüz proje seçilmedi", px, card.y + 50.0f, THEME.ink_soft);
        ui_draw_text(fonts, UI_FONT_SANS_13, "Sağdaki listeden bir proje seç", px, card.y + 78.0f, THEME.muted);
        ui_draw_text(fonts, UI_FONT_SANS_13, "veya yeni bir proje oluştur.", px, card.y + 96.0f, THEME.muted);
    }

    UiButtonState open = ui_button(fonts, l->open_btn, "Code ile Aç", UI_FONT_SEMI_15, UI_ICON_CODE,
                                   UI_BTN_PRIMARY, has_selection);
    if (open.clicked) open_project_action(app, app->selected_project);
}

static void draw_create_card(App *app, const DetailLayout *l) {
    const UiFonts *fonts = &app->fonts;
    Rectangle card = l->create_card;
    Rectangle btn = l->create_btn;
    float px = card.x + 22.0f;
    float inner_w = card.width - 44.0f;
    float y = card.y;
    bool enabled = !app->detail_missing;

    ui_panel(card, PANEL_RADIUS, THEME.surface, THEME.line);

    ui_draw_bracket_label(fonts, px, y + 20.0f, "02", "YENİ PROJE", THEME.orange, THEME.muted);
    ui_draw_text(fonts, UI_FONT_SEMI_20, "Proje oluştur", px, y + 42.0f, THEME.ink);
    ui_draw_text(fonts, UI_FONT_SANS_14, "Dizin içinde yeni bir klasör açar", px, y + 76.0f, THEME.muted);
    ui_draw_text(fonts, UI_FONT_SANS_14, "ve VS Code'u başlatır.", px, y + 97.0f, THEME.muted);

    ui_draw_text_spaced(fonts, UI_FONT_MONO_SEMI_12, "PROJE ADI", px, y + 128.0f, 0.7f, THEME.muted);
    draw_input_field(app, l->input_rect, !enabled);

    float msg_y = y + 202.0f;
    if (app->input_error[0] != '\0') {
        DrawRectangle((int)px, (int)(msg_y + 5.0f), 5, 5, THEME.red);
        ui_draw_text_ellipsis(fonts, UI_FONT_SANS_13, app->input_error, px + 12.0f, msg_y, inner_w - 12.0f,
                              THEME.red);
    } else if (enabled) {
        ui_draw_text(fonts, UI_FONT_SANS_13, "Klasör adı bu isimle oluşturulur.", px, msg_y, THEME.faint);
    }

    if (enabled) {
        /* Live preview of the folder that will be created. */
        char typed[INPUT_MAX];
        trim_copy(app->input, typed, sizeof(typed));
        const char *leaf = typed[0] != '\0' ? typed : "yeni-proje";
        char preview[DIR_PATH_MAX];
        const char *dir_name = "";
        if (app->active_dir >= 0 && app->active_dir < app->store.count) {
            dir_name = app->store.items[app->active_dir].name;
        }
        snprintf(preview, sizeof(preview), "%s\\%s", dir_name, leaf);

        float preview_label_y = btn.y - 80.0f;
        ui_draw_text_spaced(fonts, UI_FONT_MONO_SEMI_12, "OLUŞTURULACAK KLASÖR", px, preview_label_y, 0.7f,
                            THEME.faint);
        ui_draw_text_ellipsis(fonts, UI_FONT_MONO_12, preview, px, preview_label_y + 18.0f, inner_w,
                              typed[0] != '\0' ? THEME.ink_soft : THEME.faint);

        float hint_cy = btn.y - 21.0f;
        float hx = px;
        hx += ui_keycap(fonts, hx, hint_cy, "Enter") + 7.0f;
        ui_draw_text(fonts, UI_FONT_SANS_13, "ile oluştur", hx,
                     ui_font_line_center_y(fonts, UI_FONT_SANS_13, hint_cy), THEME.faint);
    }

    UiButtonState create = ui_button(fonts, btn, "Proje Oluştur", UI_FONT_SEMI_15, UI_ICON_PLUS, UI_BTN_ACCENT,
                                     enabled);
    if (create.clicked) create_project_action(app);
}

static void draw_project_empty_state(App *app, const DetailLayout *l) {
    const UiFonts *fonts = &app->fonts;
    Rectangle panel = l->right_panel;
    float cx = panel.x + panel.width * 0.5f;
    float content_cy = panel.y + (panel.height - FOOTER_H) * 0.5f;

    if (app->detail_missing) {
        float top = content_cy - 102.0f;
        Rectangle tile = {cx - 32.0f, top, 64.0f, 64.0f};
        ui_rect(tile, 8.0f, THEME.paper_2);
        ui_rect_outline(tile, 8.0f, 1.0f, THEME.line_strong);
        ui_icon(UI_ICON_CLOSE, (Vector2){cx, top + 32.0f}, 24.0f, THEME.red);
        ui_draw_text_centered(fonts, UI_FONT_SEMI_20, "Dizin bulunamadı", cx, top + 88.0f, THEME.ink);
        ui_draw_text_centered(fonts, UI_FONT_SANS_14, "Bu klasör taşınmış veya silinmiş olabilir.", cx,
                              top + 121.0f, THEME.muted);
        ui_draw_text_centered(fonts, UI_FONT_SANS_13, "Geri dönmek için üstteki Dizinler butonunu kullan.", cx,
                              top + 144.0f, THEME.faint);
        return;
    }

    float top = content_cy - 100.0f;
    Rectangle tile = {cx - 32.0f, top, 64.0f, 64.0f};
    ui_rect(tile, 8.0f, THEME.paper_2);
    ui_rect_outline(tile, 8.0f, 1.0f, THEME.line_strong);
    ui_icon(UI_ICON_FOLDER, (Vector2){cx, top + 31.0f}, 28.0f, THEME.ink);

    Rectangle badge = {tile.x + 46.0f, tile.y + 46.0f, 20.0f, 20.0f};
    ui_rect((Rectangle){badge.x - 2.0f, badge.y - 2.0f, badge.width + 4.0f, badge.height + 4.0f}, 6.0f, THEME.surface);
    ui_rect(badge, 4.0f, THEME.orange);
    ui_icon(UI_ICON_PLUS, (Vector2){badge.x + 10.0f, badge.y + 10.0f}, 11.0f, THEME.ink);

    ui_draw_text_centered(fonts, UI_FONT_SEMI_20, "Bu dizinde henüz proje yok", cx, top + 88.0f, THEME.ink);
    ui_draw_text_centered(fonts, UI_FONT_SANS_14, "Soldaki formla yeni bir proje oluştur.", cx, top + 121.0f,
                          THEME.muted);
}

static void draw_project_panel(App *app, const DetailLayout *l) {
    const UiFonts *fonts = &app->fonts;
    Rectangle panel = l->right_panel;
    Rectangle list = l->project_list;
    Vector2 mouse = GetMousePosition();
    bool mouse_in_list = CheckCollisionPointRec(mouse, list);

    ui_panel(panel, PANEL_RADIUS, THEME.surface, THEME.line);

    int n = app->projects.count;
    bool show_list = !app->detail_missing && n > 0;

    if (!show_list) {
        draw_project_empty_state(app, l);
    } else {
        float content_h = (float)n * PROJECT_ROW_H;
        float max_scroll = fmaxf(0.0f, content_h - list.height);

        float wheel = GetMouseWheelMove();
        if (mouse_in_list && wheel != 0.0f) {
            app->project_scroll_target -= wheel * 68.0f;
        }
        update_scroll(&app->project_scroll, &app->project_scroll_target, GetFrameTime(), max_scroll);

        BeginScissorMode((int)list.x, (int)list.y, (int)list.width, (int)list.height);

        for (int i = 0; i < n; i++) {
            float row_y = list.y + (float)i * PROJECT_ROW_H - app->project_scroll;
            Rectangle row = {list.x, row_y, list.width, PROJECT_ROW_H};
            if (row.y + row.height <= list.y || row.y >= list.y + list.height) continue;

            bool selected = (i == app->selected_project);
            bool row_hover = mouse_in_list && CheckCollisionPointRec(mouse, row);

            Color name_color = selected ? THEME.paper : THEME.ink;
            Color meta_color = selected ? THEME.dark_muted : THEME.faint;
            Color index_color = selected ? THEME.orange : (row_hover ? THEME.ink_soft : THEME.faint);
            Color tile_fill = selected ? THEME.orange : (row_hover ? THEME.ink : THEME.paper_2);
            Color tile_border = selected ? THEME.orange_press : (row_hover ? THEME.ink : THEME.line_strong);
            Color tile_icon = selected || row_hover ? THEME.ink : THEME.ink;
            Color arrow_color = selected || row_hover ? THEME.orange : THEME.faint;

            if (selected) {
                DrawRectangleRec(row, THEME.ink);
            } else if (row_hover) {
                DrawRectangleRec(row, THEME.paper_2);
                DrawRectangle((int)row.x, (int)(row.y + 16.0f), 3, (int)(PROJECT_ROW_H - 32.0f), THEME.orange);
            }

            float cy = row.y + PROJECT_ROW_H * 0.5f;

            char index_text[16];
            snprintf(index_text, sizeof(index_text), "%02d", i + 1);
            ui_draw_text(fonts, UI_FONT_MONO_11, index_text, row.x + 20.0f,
                         ui_font_line_center_y(fonts, UI_FONT_MONO_11, cy), index_color);

            Rectangle tile = {row.x + 52.0f, cy - 17.0f, 34.0f, 34.0f};
            ui_rect(tile, 6.0f, tile_fill);
            ui_rect_outline(tile, 6.0f, 1.0f, tile_border);
            ui_icon(UI_ICON_CODE, (Vector2){tile.x + 17.0f, tile.y + 17.0f}, 16.0f, tile_icon);

            float text_x = row.x + 102.0f;
            float chevron_x = row.x + row.width - 26.0f;
            float max_text_w = chevron_x - 28.0f - text_x;
            ui_draw_text_ellipsis(fonts, UI_FONT_MED_16, app->projects.names[i], text_x, row.y + 14.0f, max_text_w,
                                  name_color);
            ui_draw_text_ellipsis(fonts, UI_FONT_SANS_13, selected ? "Seçili proje" : "Proje klasörü", text_x,
                                  row.y + 35.0f, max_text_w, selected ? (Color){255, 147, 104, 255} : meta_color);
            ui_icon(UI_ICON_CHEVRON_RIGHT, (Vector2){chevron_x, cy}, 16.0f, arrow_color);

            if (!selected) {
                ui_divider(row.x + 20.0f, row.y + PROJECT_ROW_H - 1.0f, row.width - 40.0f, THEME.line);
            }

            if (row_hover) SetMouseCursor(MOUSE_CURSOR_POINTING_HAND);

            if (row_hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                double now = GetTime();
                bool double_click = (app->last_click_index == i && (now - app->last_click_time) < 0.35);
                app->selected_project = i;
                app->input_focused = false;
                app->last_click_index = i;
                app->last_click_time = now;
                if (double_click) {
                    app->last_click_index = -1;
                    open_project_action(app, i);
                }
            }
        }

        EndScissorMode();

        ui_scrollbar((Rectangle){list.x + list.width - 9.0f, list.y + 4.0f, 4.0f, list.height - 8.0f},
                     app->project_scroll, max_scroll, content_h);
    }

    /* Footer strip: keyboard hints on the left, refresh action on the right. */
    ui_panel_footer(panel, FOOTER_H, PANEL_RADIUS, THEME.paper_2, THEME.line);
    float fy = panel.y + panel.height - FOOTER_H;
    float fcy = fy + FOOTER_H * 0.5f;
    float hx = panel.x + 18.0f;
    float text_y = ui_font_line_center_y(fonts, UI_FONT_SANS_13, fcy);

    hx += ui_keycap(fonts, hx, fcy, "\xE2\x86\x91") + 3.0f;
    hx += ui_keycap(fonts, hx, fcy, "\xE2\x86\x93") + 8.0f;
    hx += ui_draw_text(fonts, UI_FONT_SANS_13, "Seç", hx, text_y, THEME.muted) + 16.0f;

    hx += ui_keycap(fonts, hx, fcy, "Enter") + 7.0f;
    hx += ui_draw_text(fonts, UI_FONT_SANS_13, "Code ile aç", hx, text_y, THEME.muted) + 16.0f;

    hx += ui_keycap(fonts, hx, fcy, "Esc") + 7.0f;
    ui_draw_text(fonts, UI_FONT_SANS_13, "Geri", hx, text_y, THEME.muted);

    Rectangle refresh_rect = {panel.x + panel.width - 16.0f - 86.0f, fy + (FOOTER_H - 28.0f) * 0.5f, 86.0f, 28.0f};
    UiButtonState refresh = ui_button(fonts, refresh_rect, "Yenile", UI_FONT_MED_13, UI_ICON_REFRESH, UI_BTN_GHOST,
                                      true);
    if (refresh.clicked) refresh_projects_action(app);

    ui_rect_outline(panel, PANEL_RADIUS, 1.0f, THEME.line);
}

static void frame_detail(App *app, float dt) {
    const UiFonts *fonts = &app->fonts;

    if (IsKeyPressed(KEY_ESCAPE)) {
        if (app->input_focused) {
            app->input_focused = false;
        } else {
            leave_detail(app);
            frame_main(app, dt);
            return;
        }
    }

    DetailLayout l = compute_detail_layout();
    Vector2 mouse = GetMousePosition();
    bool left_click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);

    /* Click focuses the project-name field; clicking anywhere else blurs it. */
    if (left_click) {
        if (!app->detail_missing && CheckCollisionPointRec(mouse, l.input_rect)) {
            app->input_focused = true;
        } else {
            app->input_focused = false;
        }
    }

    handle_text_input(app);

    bool ctrl = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
    bool enter = !ctrl && (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER));
    if (enter) {
        if (app->input_focused) {
            create_project_action(app);
        } else if (app->selected_project >= 0 && app->selected_project < app->projects.count) {
            open_project_action(app, app->selected_project);
        }
    }

    bool up = !app->input_focused && (IsKeyPressed(KEY_UP) || IsKeyPressedRepeat(KEY_UP));
    bool down = !app->input_focused && (IsKeyPressed(KEY_DOWN) || IsKeyPressedRepeat(KEY_DOWN));
    if ((up || down) && app->projects.count > 0 && !app->detail_missing) {
        int count = app->projects.count;
        if (app->selected_project < 0 || app->selected_project >= count) {
            app->selected_project = up ? count - 1 : 0;
        } else {
            app->selected_project = (app->selected_project + (down ? 1 : -1) + count) % count;
        }
        app->last_click_index = -1;
        ensure_project_visible(app, app->selected_project);
    }

    /* Masthead: brand / directory breadcrumb / back action. */
    float brand_end_x = 0.0f;
    draw_brand_block(app, &l.base, &brand_end_x);
    float sep_x = brand_end_x + 14.0f;
    ui_vdivider(sep_x, 22.0f, 22.0f, THEME.line_strong);
    float crumb_x = sep_x + 14.0f;
    Rectangle back_rect = {l.base.x0 + l.base.cw - 108.0f, 16.0f, 108.0f, 34.0f};
    draw_masthead_hairline(&l.base);

    float crumb_max = back_rect.x - 18.0f - crumb_x;
    float cy33 = 33.0f;
    if (app->active_dir >= 0 && app->active_dir < app->store.count) {
        const ProjectDirectory *dir = &app->store.items[app->active_dir];
        float label_w = ui_draw_text_spaced(fonts, UI_FONT_MONO_SEMI_12, "DİZİN", crumb_x,
                                            ui_font_line_center_y(fonts, UI_FONT_MONO_SEMI_12, cy33), 0.6f,
                                            THEME.muted);
        float slash_x = crumb_x + label_w + 9.0f;
        ui_draw_text(fonts, UI_FONT_MONO_13, "/", slash_x,
                     ui_font_line_center_y(fonts, UI_FONT_MONO_13, cy33), THEME.faint);
        float name_x = slash_x + 14.0f;
        ui_draw_text_ellipsis(fonts, UI_FONT_MED_14, dir->name, name_x,
                              ui_font_line_center_y(fonts, UI_FONT_MED_14, cy33), crumb_max - (name_x - crumb_x),
                              THEME.ink);
    }

    UiButtonState back = ui_button(fonts, back_rect, "Dizinler", UI_FONT_MED_14, UI_ICON_BACK,
                                   UI_BTN_SECONDARY, true);
    if (back.clicked) {
        leave_detail(app);
        frame_main(app, dt);
        return;
    }

    int n = app->projects.count;
    char count_text[48];
    snprintf(count_text, sizeof(count_text), "%02d PROJE", n);
    draw_list_header(app, l.right_panel.x, l.base.body_y, l.right_panel.width, "Projeler",
                     "Bu dizindeki klasörler proje olarak listelenir.", count_text);

    draw_selected_card(app, &l);
    draw_create_card(app, &l);
    draw_project_panel(app, &l);
}

/* ------------------------------------------------------------------------- */
/* Application loop                                                          */
/* ------------------------------------------------------------------------- */

void app_run(void) {
    App *app = (App *)calloc(1, sizeof(App));
    if (app == NULL) return;

    ui_fonts_load(&app->fonts);
    store_init(&app->store);
    store_load(&app->store);
    refresh_counts(app);

    app->view = VIEW_MAIN;
    app->active_dir = -1;
    app->selected_project = -1;
    app->last_click_index = -1;

    while (!WindowShouldClose()) {
        float dt = GetFrameTime();
        if (dt > 0.1f) dt = 0.1f;
        if (app->toast.timer > 0.0f) {
            app->toast.timer -= dt;
            if (app->toast.timer < 0.0f) app->toast.timer = 0.0f;
        }

        BeginDrawing();
        draw_background();
        SetMouseCursor(MOUSE_CURSOR_DEFAULT);

        if (app->view == VIEW_MAIN) {
            frame_main(app, dt);
        } else {
            frame_detail(app, dt);
        }
        draw_toast(app);
        EndDrawing();
    }

    ui_fonts_unload(&app->fonts);
    free(app);
}
