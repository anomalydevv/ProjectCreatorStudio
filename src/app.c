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

#define MAIN_LEFT_W 348.0f
#define DETAIL_LEFT_W 340.0f
#define COLUMN_GAP 24.0f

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
    float caret_blink;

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
    Rectangle right;
    Rectangle list;
} MainLayout;

typedef struct DetailLayout {
    BaseMetrics base;
    Rectangle selected_card;
    Rectangle create_card;
    Rectangle right_card;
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

static Color toast_color(ToastKind kind) {
    switch (kind) {
        case TOAST_SUCCESS: return THEME.success;
        case TOAST_ERROR: return THEME.danger;
        case TOAST_INFO:
        default: return THEME.accent_light;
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
    float margin = 36.0f;
    float content = w - margin * 2.0f;
    if (content > 1360.0f) {
        content = 1360.0f;
        b.x0 = (w - content) * 0.5f;
    } else {
        b.x0 = margin;
    }
    b.cw = content;
    b.body_y = 120.0f;
    b.body_h = h - b.body_y - 32.0f;
    return b;
}

static MainLayout compute_main_layout(void) {
    MainLayout l;
    memset(&l, 0, sizeof(l));
    l.base = compute_base_metrics();
    l.left = (Rectangle){l.base.x0, l.base.body_y, MAIN_LEFT_W, l.base.body_h};
    l.right = (Rectangle){l.base.x0 + MAIN_LEFT_W + COLUMN_GAP, l.base.body_y,
                          l.base.cw - MAIN_LEFT_W - COLUMN_GAP, l.base.body_h};
    l.list = (Rectangle){l.right.x + 26.0f, l.right.y + 98.0f, l.right.width - 52.0f - 8.0f,
                         l.right.height - 98.0f - 22.0f};
    return l;
}

static DetailLayout compute_detail_layout(void) {
    DetailLayout l;
    memset(&l, 0, sizeof(l));
    l.base = compute_base_metrics();

    float x0 = l.base.x0;
    float body_y = l.base.body_y;
    float body_h = l.base.body_h;

    l.selected_card = (Rectangle){x0, body_y, DETAIL_LEFT_W, 196.0f};
    l.create_card = (Rectangle){x0, body_y + 196.0f + 18.0f, DETAIL_LEFT_W, body_h - 196.0f - 18.0f};
    l.right_card = (Rectangle){x0 + DETAIL_LEFT_W + COLUMN_GAP, body_y,
                               l.base.cw - DETAIL_LEFT_W - COLUMN_GAP, body_h};

    l.project_list = (Rectangle){l.right_card.x + 26.0f, l.right_card.y + 96.0f,
                                 l.right_card.width - 52.0f - 8.0f, l.right_card.height - 96.0f - 22.0f};

    l.input_rect = (Rectangle){l.create_card.x + 24.0f, l.create_card.y + 152.0f, 292.0f, 48.0f};
    l.create_btn = (Rectangle){l.create_card.x + 24.0f,
                                l.create_card.y + l.create_card.height - 22.0f - 50.0f, 292.0f, 50.0f};
    l.open_btn = (Rectangle){l.selected_card.x + 22.0f,
                              l.selected_card.y + l.selected_card.height - 22.0f - 50.0f, 296.0f, 50.0f};
    return l;
}

static void ensure_project_visible(App *app, int index) {
    if (index < 0 || index >= app->projects.count) return;
    DetailLayout l = compute_detail_layout();
    const float row_h = 68.0f;
    const float gap = 10.0f;

    float top = (float)index * (row_h + gap);
    float bottom = top + row_h;
    if (top < app->project_scroll_target) app->project_scroll_target = top;
    if (bottom > app->project_scroll_target + l.project_list.height) {
        app->project_scroll_target = bottom - l.project_list.height;
    }

    float content_h = (float)app->projects.count * (row_h + gap) - gap;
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

/* Rescans the active directory. Returns false when it cannot be read. */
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
    app->caret_blink = 0.0f;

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

    /* The folder now exists: clear the form, select the new project and rescan. */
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
    float w = (float)GetScreenWidth();
    float h = (float)GetScreenHeight();
    DrawRectangleGradientV(0, 0, (int)w, (int)h, THEME.bg_top, THEME.bg_bottom);
    DrawCircleGradient((int)(w * 0.84f), (int)(-60.0f), 470.0f, (Color){99, 102, 241, 40},
                       (Color){99, 102, 241, 0});
    DrawCircleGradient((int)(w * 0.03f), (int)(h + 80.0f), 430.0f, (Color){45, 212, 191, 22},
                       (Color){45, 212, 191, 0});
}

static void draw_app_logo(const UiFonts *fonts, Rectangle logo) {
    ui_rect((Rectangle){logo.x, logo.y + 6.0f, logo.width, logo.height}, 15.0f, ColorAlpha(BLACK, 0.28f));
    ui_icon_tile(logo, 15.0f, THEME.accent, ColorAlpha(THEME.white, 0.14f), 1.0f, UI_ICON_CODE, 25.0f,
                 THEME.white);
    /* Small finishing highlight on the top-left edge. */
    (void)fonts;
}

static void draw_top_bar_brand(const App *app, const BaseMetrics *b) {
    Rectangle logo = {b->x0, 28.0f, 48.0f, 48.0f};
    draw_app_logo(&app->fonts, logo);
    ui_draw_text(&app->fonts, UI_FONT_BOLD_28, "Proje Oluşturucu", b->x0 + 64.0f, 24.0f, THEME.text);
    ui_draw_text(&app->fonts, UI_FONT_REG_14, "Dizinlerini yönet, projelerini VS Code ile aç.",
                 b->x0 + 65.0f, 59.0f, THEME.text_muted);
    ui_divider(b->x0, 102.0f, b->cw, ColorAlpha(THEME.border, 0.55f));
}

static void draw_toast(const App *app) {
    const Toast *t = &app->toast;
    if (t->timer <= 0.0f || t->message[0] == '\0') return;

    float alpha = t->timer / 0.30f;
    if (alpha > 1.0f) alpha = 1.0f;
    if (alpha <= 0.0f) return;

    float w = (float)GetScreenWidth();
    float h = (float)GetScreenHeight();

    float text_w = ui_text_w(&app->fonts, UI_FONT_SEMI_14, t->message);
    float box_w = text_w + 72.0f;
    if (box_w < 300.0f) box_w = 300.0f;
    if (box_w > 800.0f) box_w = 800.0f;
    float box_h = 50.0f;
    float x = (w - box_w) * 0.5f;
    float y = h - 76.0f + (1.0f - alpha) * 10.0f;

    Color accent = toast_color(t->kind);
    ui_rect((Rectangle){x, y + 6.0f, box_w, box_h}, 16.0f, ColorAlpha(BLACK, 0.32f * alpha));
    ui_rect((Rectangle){x, y, box_w, box_h}, 16.0f, (Color){14, 22, 41, (unsigned char)(247.0f * alpha)});
    ui_rect_outline((Rectangle){x, y, box_w, box_h}, 16.0f, 1.2f, ColorAlpha(accent, 0.60f * alpha));

    DrawCircleV((Vector2){x + 26.0f, y + box_h * 0.5f}, 5.0f, ColorAlpha(accent, alpha));
    float text_y = ui_font_line_center_y(&app->fonts, UI_FONT_SEMI_14, y + box_h * 0.5f);
    ui_draw_text_ellipsis(&app->fonts, UI_FONT_SEMI_14, t->message, x + 42.0f, text_y, box_w - 64.0f,
                          ColorAlpha(THEME.text, alpha));
}

/* ------------------------------------------------------------------------- */
/* Main screen                                                               */
/* ------------------------------------------------------------------------- */

static void draw_stat_card(const UiFonts *fonts, Rectangle rec, int value, const char *label) {
    ui_rect(rec, 14.0f, THEME.panel_alt);
    ui_rect_outline(rec, 14.0f, 1.0f, THEME.border_soft);
    char number[24];
    snprintf(number, sizeof(number), "%d", value);
    ui_draw_text(fonts, UI_FONT_BOLD_28, number, rec.x + 16.0f, rec.y + 8.0f, THEME.text);
    ui_draw_text(fonts, UI_FONT_REG_12, label, rec.x + 16.0f, rec.y + 52.0f, THEME.text_muted);
}

static void draw_help_step(const UiFonts *fonts, float x, float y, const char *number, const char *text) {
    float cy = y + 9.0f;
    DrawCircleV((Vector2){x + 11.0f, cy}, 11.0f, ColorAlpha(THEME.accent, 0.22f));
    char num[4];
    snprintf(num, sizeof(num), "%s", number);
    float nw = ui_text_w(fonts, UI_FONT_SEMI_12, num);
    ui_draw_text(fonts, UI_FONT_SEMI_12, num, x + 11.0f - nw * 0.5f,
                 ui_font_line_center_y(fonts, UI_FONT_SEMI_12, cy), THEME.accent_light);
    ui_draw_text(fonts, UI_FONT_REG_14, text, x + 32.0f,
                 ui_font_line_center_y(fonts, UI_FONT_REG_14, cy), THEME.text_muted);
}

static void draw_main_left(App *app, const MainLayout *l) {
    const UiFonts *fonts = &app->fonts;
    Rectangle card = l->left;
    float px = card.x + 26.0f;
    float pw = card.width - 52.0f;
    float y = card.y;

    ui_rect(card, 22.0f, THEME.panel);
    ui_rect_outline(card, 22.0f, 1.0f, THEME.border_soft);

    ui_draw_text_spaced(fonts, UI_FONT_SEMI_12, "PROJE DİZİNİ", px, y + 26.0f, 1.2f, THEME.accent_light);
    ui_draw_text(fonts, UI_FONT_BOLD_22, "Yeni bir dizin ekle", px, y + 46.0f, THEME.text);
    ui_draw_text(fonts, UI_FONT_REG_14, "Bilgisayarındaki proje klasörünü", px, y + 83.0f, THEME.text_muted);
    ui_draw_text(fonts, UI_FONT_REG_14, "seç ve çalışma alanlarına ekle.", px, y + 104.0f, THEME.text_muted);

    UiButtonState add = ui_button(fonts, (Rectangle){px, y + 138.0f, pw, 56.0f}, "Proje Dizini Ekle",
                                  UI_FONT_SEMI_16, UI_ICON_PLUS, UI_BTN_PRIMARY, true);

    ui_divider(px, y + 218.0f, pw, THEME.border_soft);

    int total_projects = 0;
    for (int i = 0; i < app->store.count; i++) {
        if (app->store.items[i].project_count > 0) total_projects += app->store.items[i].project_count;
    }
    float stat_w = (pw - 12.0f) * 0.5f;
    draw_stat_card(fonts, (Rectangle){px, y + 234.0f, stat_w, 82.0f}, app->store.count, "Kayıtlı Dizin");
    draw_stat_card(fonts, (Rectangle){px + stat_w + 12.0f, y + 234.0f, stat_w, 82.0f}, total_projects,
                   "Toplam Proje");

    ui_divider(px, y + 336.0f, pw, THEME.border_soft);
    ui_draw_text(fonts, UI_FONT_SEMI_16, "Nasıl çalışır?", px, y + 354.0f, THEME.text);
    draw_help_step(fonts, px, y + 388.0f, "1", "Proje dizinini ekle.");
    draw_help_step(fonts, px, y + 416.0f, "2", "Dizin içindeki projeleri gör.");
    draw_help_step(fonts, px, y + 444.0f, "3", "Proje oluştur ya da Code ile aç.");

    float footer_cy = card.y + card.height - 32.0f;
    ui_icon(UI_ICON_CHECK, (Vector2){px + 7.0f, footer_cy}, 13.0f, THEME.accent_light);
    ui_draw_text(fonts, UI_FONT_REG_12, "Dizinler otomatik olarak kaydedilir.", px + 22.0f,
                 ui_font_line_center_y(fonts, UI_FONT_REG_12, footer_cy), THEME.text_faint);

    if (add.clicked) add_directory_interactive(app);
}

static void draw_count_badge(const UiFonts *fonts, Rectangle rec, const char *text, bool accent_style) {
    if (accent_style) {
        ui_rect(rec, rec.height * 0.5f, ColorAlpha(THEME.accent, 0.15f));
        ui_rect_outline(rec, rec.height * 0.5f, 1.0f, ColorAlpha(THEME.accent, 0.38f));
        ui_draw_text_centered(fonts, UI_FONT_SEMI_12, text, rec.x + rec.width * 0.5f,
                              ui_font_line_center_y(fonts, UI_FONT_SEMI_12, rec.y + rec.height * 0.5f),
                              THEME.accent_light);
    } else {
        ui_rect(rec, rec.height * 0.5f, ColorAlpha(THEME.panel, 0.85f));
        ui_rect_outline(rec, rec.height * 0.5f, 1.0f, THEME.border_soft);
        ui_draw_text_centered(fonts, UI_FONT_SEMI_12, text, rec.x + rec.width * 0.5f,
                              ui_font_line_center_y(fonts, UI_FONT_SEMI_12, rec.y + rec.height * 0.5f),
                              THEME.text_muted);
    }
}

static void draw_main_empty_state(App *app, const MainLayout *l) {
    const UiFonts *fonts = &app->fonts;
    Rectangle list = l->list;
    float cx = list.x + list.width * 0.5f;
    float top = list.y + list.height * 0.5f - 150.0f;

    Rectangle tile = {cx - 44.0f, top, 88.0f, 88.0f};
    ui_icon_tile(tile, 26.0f, ColorAlpha(THEME.accent, 0.14f), ColorAlpha(THEME.accent, 0.36f), 1.2f,
                 UI_ICON_FOLDER, 40.0f, THEME.accent_light);
    Vector2 badge = {cx + 33.0f, top + 66.0f};
    DrawCircleV(badge, 15.0f, THEME.accent);
    ui_icon(UI_ICON_PLUS, badge, 13.0f, THEME.white);

    ui_draw_text_centered(fonts, UI_FONT_SEMI_18, "Henüz dizin eklenmedi", cx, top + 110.0f, THEME.text);
    ui_draw_text_centered(fonts, UI_FONT_REG_14, "Başlamak için bir proje klasörü ekle.", cx, top + 143.0f,
                          THEME.text_muted);

    UiButtonState add = ui_button(fonts, (Rectangle){cx - 104.0f, top + 190.0f, 208.0f, 48.0f}, "Dizin Ekle",
                                  UI_FONT_SEMI_14, UI_ICON_PLUS, UI_BTN_PRIMARY, true);
    if (add.clicked) add_directory_interactive(app);
}

static void draw_main_right(App *app, const MainLayout *l, float dt) {
    (void)dt;
    const UiFonts *fonts = &app->fonts;
    Rectangle card = l->right;
    Rectangle list = l->list;
    Vector2 mouse = GetMousePosition();
    bool mouse_in_list = CheckCollisionPointRec(mouse, list);
    int n = app->store.count;

    ui_rect(card, 22.0f, THEME.panel);
    ui_rect_outline(card, 22.0f, 1.0f, THEME.border_soft);

    float hx = card.x + 26.0f;
    ui_draw_text(fonts, UI_FONT_BOLD_22, "Dizinlerim", hx, card.y + 24.0f, THEME.text);
    ui_draw_text(fonts, UI_FONT_REG_14, "Proje klasörlerin burada listelenir.", hx, card.y + 58.0f,
                 THEME.text_muted);

    char badge_text[48];
    snprintf(badge_text, sizeof(badge_text), "%d dizin", n);
    float bw = ui_text_w(fonts, UI_FONT_SEMI_12, badge_text) + 28.0f;
    draw_count_badge(fonts, (Rectangle){card.x + card.width - 26.0f - bw, card.y + 27.0f, bw, 28.0f},
                     badge_text, true);

    if (n == 0) {
        draw_main_empty_state(app, l);
        return;
    }

    const float row_h = 88.0f;
    const float row_gap = 12.0f;
    float content_h = (float)n * row_h + (float)(n - 1) * row_gap;
    float max_scroll = fmaxf(0.0f, content_h - list.height);

    float wheel = GetMouseWheelMove();
    if (mouse_in_list && wheel != 0.0f) {
        app->main_scroll_target -= wheel * 76.0f;
    }
    update_scroll(&app->main_scroll, &app->main_scroll_target, GetFrameTime(), max_scroll);

    BeginScissorMode((int)list.x, (int)list.y, (int)list.width, (int)list.height);

    for (int i = 0; i < n; i++) {
        float row_y = list.y + (float)i * (row_h + row_gap) - app->main_scroll;
        Rectangle row = {list.x, row_y, list.width, row_h};
        if (row.y + row.height <= list.y || row.y >= list.y + list.height) continue;

        const ProjectDirectory *dir = &app->store.items[i];
        Rectangle remove_rect = {row.x + row.width - 14.0f - 78.0f, row.y + (row_h - 32.0f) * 0.5f, 78.0f, 32.0f};
        bool over_remove = mouse_in_list && CheckCollisionPointRec(mouse, remove_rect);
        bool row_hover = mouse_in_list && !over_remove && CheckCollisionPointRec(mouse, row);

        Color fill = row_hover ? THEME.panel_hover : THEME.panel_alt;
        Color border = row_hover ? ColorAlpha(THEME.accent, 0.62f) : THEME.border_soft;
        ui_rect(row, 16.0f, fill);
        ui_rect_outline(row, 16.0f, row_hover ? 1.4f : 1.0f, border);

        Rectangle tile = {row.x + 16.0f, row.y + 18.0f, 52.0f, 52.0f};
        ui_icon_tile(tile, 14.0f, ColorAlpha(THEME.accent, row_hover ? 0.24f : 0.15f),
                     ColorAlpha(THEME.accent, 0.34f), 1.0f, UI_ICON_FOLDER, 25.0f, THEME.accent_light);

        char count_text[48];
        bool missing = (dir->project_count < 0);
        if (missing) snprintf(count_text, sizeof(count_text), "Bulunamadı");
        else snprintf(count_text, sizeof(count_text), "%d proje", dir->project_count);
        float pill_w = ui_text_w(fonts, UI_FONT_SEMI_12, count_text) + 24.0f;
        Rectangle pill = {remove_rect.x - 10.0f - pill_w, row.y + (row_h - 26.0f) * 0.5f, pill_w, 26.0f};
        if (missing) {
            ui_rect(pill, 13.0f, ColorAlpha(THEME.danger, 0.13f));
            ui_rect_outline(pill, 13.0f, 1.0f, ColorAlpha(THEME.danger, 0.38f));
            ui_draw_text_centered(fonts, UI_FONT_SEMI_12, count_text, pill.x + pill.width * 0.5f,
                                  ui_font_line_center_y(fonts, UI_FONT_SEMI_12, pill.y + pill.height * 0.5f),
                                  THEME.danger);
        } else {
            draw_count_badge(fonts, pill, count_text, false);
        }

        float name_x = row.x + 84.0f;
        float name_max_w = pill.x - 14.0f - name_x;
        ui_draw_text_ellipsis(fonts, UI_FONT_SEMI_18, dir->name, name_x, row.y + 18.5f, name_max_w,
                              row_hover ? THEME.white : THEME.text);
        ui_draw_text_ellipsis(fonts, UI_FONT_REG_12, dir->path, name_x, row.y + 49.0f, name_max_w,
                              THEME.text_faint);

        if (row_hover) SetMouseCursor(MOUSE_CURSOR_POINTING_HAND);

        UiButtonState rm = ui_button(fonts, remove_rect, "Kaldır", UI_FONT_SEMI_12, UI_ICON_CLOSE,
                                     UI_BTN_GHOST_DANGER, true);
        if (rm.clicked) {
            remove_directory_at(app, i);
            app->main_scroll_target = fminf(app->main_scroll_target, fmaxf(0.0f, (float)(n - 1) * (row_h + row_gap) - row_gap - list.height));
            break;
        }
        if (row_hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            if (open_directory(app, i)) break;
        }
    }

    EndScissorMode();

    ui_scrollbar((Rectangle){list.x + list.width + 2.0f, list.y, 6.0f, list.height}, app->main_scroll, max_scroll,
                 list.height, content_h);
}

static void frame_main(App *app, float dt) {
    MainLayout l = compute_main_layout();
    const MainLayout *lp = &l;

    /* The list scrolls inside draw_main_right, which needs the layout pointer. */
    draw_top_bar_brand(app, &l.base);
    draw_main_left(app, lp);

    /* draw_main_right uses l by value via pointer to local. */
    draw_main_right(app, lp, dt);
}

/* ------------------------------------------------------------------------- */
/* Detail screen                                                             */
/* ------------------------------------------------------------------------- */

static void draw_input_field(App *app, Rectangle r, bool disabled) {
    const UiFonts *fonts = &app->fonts;
    bool focused = app->input_focused && !disabled;
    bool hovered = CheckCollisionPointRec(GetMousePosition(), r);

    ui_rect(r, 12.0f, THEME.input_bg);
    if (focused) {
        ui_rect_outline((Rectangle){r.x - 3.0f, r.y - 3.0f, r.width + 6.0f, r.height + 6.0f}, 15.0f, 2.0f,
                        ColorAlpha(THEME.accent, 0.24f));
    }
    Color border = focused ? THEME.accent : (hovered ? THEME.border_strong : THEME.border);
    ui_rect_outline(r, 12.0f, focused ? 1.6f : 1.0f, border);

    float clip_x = r.x + 14.0f;
    float clip_w = r.width - 28.0f;
    float ty = ui_font_line_center_y(fonts, UI_FONT_REG_16, r.y + r.height * 0.5f);
    bool caret_on = focused && fmodf((float)GetTime(), 1.0f) < 0.55f;

    if (app->input[0] == '\0') {
        ui_draw_text_ellipsis(fonts, UI_FONT_REG_16, "örn. yeni-projem", clip_x, ty, clip_w, THEME.text_faint);
        if (caret_on) {
            ui_rect((Rectangle){clip_x - 1.0f, r.y + 14.0f, 2.0f, r.height - 28.0f}, 1.0f,
                    ColorAlpha(THEME.accent_light, 0.9f));
        }
        return;
    }

    float tw = ui_text_w(fonts, UI_FONT_REG_16, app->input);
    float offset = fmaxf(0.0f, tw - clip_w);
    BeginScissorMode((int)(r.x + 10.0f), (int)(r.y + 2.0f), (int)(r.width - 20.0f), (int)(r.height - 4.0f));
    ui_draw_text(fonts, UI_FONT_REG_16, app->input, clip_x - offset, ty, disabled ? THEME.text_muted : THEME.text);
    if (caret_on) {
        ui_rect((Rectangle){clip_x + tw - offset + 2.0f, r.y + 14.0f, 2.0f, r.height - 28.0f}, 1.0f,
                ColorAlpha(THEME.accent_light, 0.9f));
    }
    EndScissorMode();
}

static void draw_selected_card(App *app, const DetailLayout *l) {
    const UiFonts *fonts = &app->fonts;
    Rectangle card = l->selected_card;
    float px = card.x + 22.0f;
    float pw = card.width - 44.0f;

    ui_rect(card, 22.0f, THEME.panel);
    ui_rect_outline(card, 22.0f, 1.0f, THEME.border_soft);

    ui_draw_text_spaced(fonts, UI_FONT_SEMI_12, "SEÇİLİ PROJE", px, card.y + 20.0f, 1.2f, THEME.accent_light);

    bool has_selection = !app->detail_missing && app->selected_project >= 0 &&
                         app->selected_project < app->projects.count;

    if (has_selection) {
        const char *name = app->projects.names[app->selected_project];
        ui_draw_text_ellipsis(fonts, UI_FONT_SEMI_18, name, px, card.y + 42.0f, pw, THEME.text);
        char path[DIR_PATH_MAX];
        const char *path_text = "Proje klasörü";
        if (active_project_path(app, app->selected_project, path, sizeof(path))) path_text = path;
        ui_draw_text_ellipsis(fonts, UI_FONT_REG_12, path_text, px, card.y + 73.0f, pw, THEME.text_faint);
    } else {
        ui_draw_text(fonts, UI_FONT_SEMI_18, "Henüz proje seçilmedi", px, card.y + 42.0f, THEME.text_muted);
        ui_draw_text(fonts, UI_FONT_REG_14, "Sağdaki listeden bir proje seç veya", px, card.y + 74.0f,
                     THEME.text_muted);
        ui_draw_text(fonts, UI_FONT_REG_14, "yeni bir proje oluştur.", px, card.y + 95.0f, THEME.text_muted);
    }

    UiButtonState open = ui_button(fonts, l->open_btn, "Code ile Aç", UI_FONT_SEMI_16, UI_ICON_CODE,
                                   UI_BTN_PRIMARY, has_selection);
    if (open.clicked) open_project_action(app, app->selected_project);
}

static void draw_create_card(App *app, const DetailLayout *l) {
    const UiFonts *fonts = &app->fonts;
    Rectangle card = l->create_card;
    float px = card.x + 24.0f;
    float y = card.y;
    bool enabled = !app->detail_missing;

    ui_rect(card, 22.0f, THEME.panel);
    ui_rect_outline(card, 22.0f, 1.0f, THEME.border_soft);

    ui_draw_text_spaced(fonts, UI_FONT_SEMI_12, "YENİ PROJE", px, y + 18.0f, 1.2f, THEME.accent_light);
    ui_draw_text(fonts, UI_FONT_BOLD_22, "Proje Oluştur", px, y + 38.0f, THEME.text);
    ui_draw_text(fonts, UI_FONT_REG_14, "Dizin içinde yeni bir klasör oluştur,", px, y + 78.0f, THEME.text_muted);
    ui_draw_text(fonts, UI_FONT_REG_14, "hemen VS Code ile aç.", px, y + 99.0f, THEME.text_muted);

    ui_draw_text(fonts, UI_FONT_SEMI_12, "Proje Adı", px, y + 132.0f, THEME.text_muted);
    draw_input_field(app, l->input_rect, !enabled);

    float msg_y = y + 209.0f;
    if (app->input_error[0] != '\0') {
        ui_draw_text_ellipsis(fonts, UI_FONT_REG_12, app->input_error, px, msg_y, 292.0f, THEME.danger);
    } else if (enabled) {
        ui_draw_text(fonts, UI_FONT_REG_12, "Klasör adı bu isimle oluşturulur.", px, msg_y, THEME.text_faint);
    }

    if (enabled) {
        const char *tip = "İpucu: Enter ile de oluşturabilirsin.";
        float tw = ui_text_w(fonts, UI_FONT_REG_12, tip);
        ui_draw_text(fonts, UI_FONT_REG_12, tip, px + 292.0f - tw, l->create_btn.y - 23.0f, THEME.text_faint);
    }

    UiButtonState create = ui_button(fonts, l->create_btn, "Proje Oluştur", UI_FONT_SEMI_16, UI_ICON_PLUS,
                                     UI_BTN_PRIMARY, enabled);
    if (create.clicked) create_project_action(app);
}

static void draw_project_empty_state(App *app, const DetailLayout *l) {
    const UiFonts *fonts = &app->fonts;
    Rectangle list = l->project_list;
    float cx = list.x + list.width * 0.5f;
    float top = list.y + list.height * 0.5f - 112.0f;

    if (app->detail_missing) {
        Rectangle tile = {cx - 40.0f, top, 80.0f, 80.0f};
        ui_icon_tile(tile, 24.0f, ColorAlpha(THEME.danger, 0.11f), ColorAlpha(THEME.danger, 0.32f), 1.2f,
                     UI_ICON_CLOSE, 30.0f, THEME.danger);
        ui_draw_text_centered(fonts, UI_FONT_SEMI_18, "Dizin bulunamadı", cx, top + 102.0f, THEME.text);
        ui_draw_text_centered(fonts, UI_FONT_REG_14, "Bu klasör taşınmış veya silinmiş olabilir.", cx,
                              top + 136.0f, THEME.text_muted);
        ui_draw_text_centered(fonts, UI_FONT_REG_14, "Geri dönmek için sol üstteki Dizinler butonunu kullan.", cx,
                              top + 158.0f, THEME.text_faint);
        return;
    }

    Rectangle tile = {cx - 40.0f, top, 80.0f, 80.0f};
    ui_icon_tile(tile, 24.0f, ColorAlpha(THEME.accent, 0.13f), ColorAlpha(THEME.accent, 0.32f), 1.2f,
                 UI_ICON_FOLDER, 36.0f, THEME.accent_light);
    ui_draw_text_centered(fonts, UI_FONT_SEMI_18, "Bu dizinde henüz proje yok", cx, top + 102.0f, THEME.text);
    ui_draw_text_centered(fonts, UI_FONT_REG_14, "Soldaki formu kullanarak yeni bir proje oluştur.", cx,
                          top + 136.0f, THEME.text_muted);
}

static void draw_project_card(App *app, const DetailLayout *l) {
    const UiFonts *fonts = &app->fonts;
    Rectangle card = l->right_card;
    Rectangle list = l->project_list;
    Vector2 mouse = GetMousePosition();
    bool mouse_in_list = CheckCollisionPointRec(mouse, list);

    ui_rect(card, 22.0f, THEME.panel);
    ui_rect_outline(card, 22.0f, 1.0f, THEME.border_soft);

    float hx = card.x + 26.0f;
    ui_draw_text(fonts, UI_FONT_BOLD_22, "Projeler", hx, card.y + 22.0f, THEME.text);

    int n = app->projects.count;
    char badge_text[48];
    snprintf(badge_text, sizeof(badge_text), "%d proje", n);
    float bw = ui_text_w(fonts, UI_FONT_SEMI_12, badge_text) + 28.0f;
    float title_w = ui_text_w(fonts, UI_FONT_BOLD_22, "Projeler");
    draw_count_badge(fonts, (Rectangle){hx + title_w + 14.0f, card.y + 25.0f, bw, 26.0f}, badge_text, true);

    Rectangle refresh_rect = {card.x + card.width - 26.0f - 108.0f, card.y + 22.0f, 108.0f, 38.0f};
    const char *subtitle = "Bu dizindeki klasörler proje olarak listelenir.";
    ui_draw_text_ellipsis(fonts, UI_FONT_REG_14, subtitle, hx, card.y + 56.0f,
                          refresh_rect.x - 16.0f - hx, THEME.text_muted);

    UiButtonState refresh = ui_button(fonts, refresh_rect, "Yenile", UI_FONT_SEMI_14, UI_ICON_REFRESH,
                                      UI_BTN_SECONDARY, true);
    if (refresh.clicked) refresh_projects_action(app);

    if (app->detail_missing || app->projects.count == 0) {
        draw_project_empty_state(app, l);
        return;
    }

    const float row_height = 68.0f;
    const float row_gap = 10.0f;

    n = app->projects.count;
    float content_h = (float)n * row_height + (float)(n - 1) * row_gap;
    float max_scroll = fmaxf(0.0f, content_h - list.height);

    float wheel = GetMouseWheelMove();
    if (mouse_in_list && wheel != 0.0f) {
        app->project_scroll_target -= wheel * 68.0f;
    }
    update_scroll(&app->project_scroll, &app->project_scroll_target, GetFrameTime(), max_scroll);

    BeginScissorMode((int)list.x, (int)list.y, (int)list.width, (int)list.height);

    for (int i = 0; i < n; i++) {
        float row_y = list.y + (float)i * (row_height + row_gap) - app->project_scroll;
        Rectangle row = {list.x, row_y, list.width, row_height};
        if (row.y + row.height <= list.y || row.y >= list.y + list.height) continue;

        bool selected = (i == app->selected_project);
        bool row_hover = mouse_in_list && CheckCollisionPointRec(mouse, row);

        Color fill = selected ? THEME.panel_selected : (row_hover ? THEME.panel_hover : THEME.panel_alt);
        Color border = selected ? THEME.accent : (row_hover ? ColorAlpha(THEME.accent, 0.55f) : THEME.border_soft);
        ui_rect(row, 14.0f, fill);
        ui_rect_outline(row, 14.0f, selected ? 1.5f : 1.0f, border);
        if (selected) {
            ui_rect((Rectangle){row.x + 1.5f, row.y + 20.0f, 4.0f, 28.0f}, 2.0f, THEME.accent);
        }

        Rectangle tile = {row.x + 18.0f, row.y + 14.0f, 40.0f, 40.0f};
        if (selected) {
            ui_icon_tile(tile, 11.0f, THEME.accent, ColorAlpha(THEME.white, 0.16f), 1.0f, UI_ICON_CODE, 19.0f,
                         THEME.white);
        } else {
            ui_icon_tile(tile, 11.0f, ColorAlpha(THEME.accent, row_hover ? 0.22f : 0.14f),
                         ColorAlpha(THEME.accent, 0.30f), 1.0f, UI_ICON_CODE, 19.0f, THEME.accent_light);
        }

        float text_x = row.x + 72.0f;
        float chevron_x = row.x + row.width - 26.0f;
        float max_text_w = chevron_x - 26.0f - text_x;
        ui_draw_text_ellipsis(fonts, UI_FONT_SEMI_16, app->projects.names[i], text_x, row.y + 12.5f, max_text_w,
                              selected ? THEME.white : THEME.text);
        ui_draw_text_ellipsis(fonts, UI_FONT_REG_12, selected ? "Seçili proje" : "Proje klasörü", text_x,
                              row.y + 38.0f, max_text_w, selected ? THEME.accent_light : THEME.text_faint);
        ui_icon(UI_ICON_CHEVRON_RIGHT, (Vector2){chevron_x, row.y + row.height * 0.5f}, 17.0f,
                selected ? THEME.accent_light : (row_hover ? THEME.text_muted : THEME.text_faint));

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

    ui_scrollbar((Rectangle){list.x + list.width + 2.0f, list.y, 6.0f, list.height}, app->project_scroll,
                 max_scroll, list.height, content_h);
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

    /* Header */
    Rectangle back_rect = {l.base.x0, 32.0f, 112.0f, 42.0f};
    UiButtonState back = ui_button(fonts, back_rect, "Dizinler", UI_FONT_SEMI_14, UI_ICON_BACK,
                                   UI_BTN_SECONDARY, true);
    ui_divider(l.base.x0, 102.0f, l.base.cw, ColorAlpha(THEME.border, 0.55f));

    float header_x = l.base.x0 + 112.0f + 20.0f;
    Rectangle dir_tile = {header_x, 32.0f, 42.0f, 42.0f};
    ui_icon_tile(dir_tile, 12.0f, ColorAlpha(THEME.accent, 0.15f), ColorAlpha(THEME.accent, 0.34f), 1.0f,
                 UI_ICON_FOLDER, 21.0f, THEME.accent_light);

    if (app->active_dir >= 0 && app->active_dir < app->store.count) {
        const ProjectDirectory *dir = &app->store.items[app->active_dir];
        float text_x = header_x + 42.0f + 14.0f;
        float max_w = l.base.x0 + l.base.cw - 16.0f - text_x;
        ui_draw_text_ellipsis(fonts, UI_FONT_BOLD_22, dir->name, text_x, 27.0f, max_w, THEME.text);
        ui_draw_text_ellipsis(fonts, UI_FONT_REG_14, dir->path, text_x, 57.0f, max_w, THEME.text_muted);
    }

    if (back.clicked) {
        leave_detail(app);
        frame_main(app, dt);
        return;
    }

    draw_selected_card(app, &l);
    draw_create_card(app, &l);
    draw_project_card(app, &l);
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
