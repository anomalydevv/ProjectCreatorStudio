#include "raylib.h"

#include "app.h"

#include <stdbool.h>
#include <stdio.h>

static void load_window_icon(void) {
    char path[1024];
    const char *app_dir = GetApplicationDirectory();
    bool found = false;

    if (app_dir != NULL) {
        snprintf(path, sizeof(path), "%sassets/icon.png", app_dir);
        found = FileExists(path);
    }
    if (!found) {
        snprintf(path, sizeof(path), "assets/icon.png");
        found = FileExists(path);
    }
    if (!found) return;

    Image icon = LoadImage(path);
    if (icon.data != NULL) {
        ImageFormat(&icon, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
        SetWindowIcon(icon);
        UnloadImage(icon);
    }
}

int main(void) {
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT | FLAG_VSYNC_HINT);
    InitWindow(1220, 800, "Proje Oluşturucu");
    if (!IsWindowReady()) return 1;

    SetWindowMinSize(1080, 700);
    SetExitKey(KEY_NULL); /* ESC navigates back instead of closing the app. */
    SetTargetFPS(60);
    load_window_icon();

    app_run();
    CloseWindow();
    return 0;
}
