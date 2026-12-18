#include "store.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif

#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

static void wfmt(wchar_t *buf, size_t cap, const wchar_t *fmt, ...) {
    if (cap == 0) return;
    va_list args;
    va_start(args, fmt);
    _vsnwprintf(buf, cap - 1, fmt, args);
    va_end(args);
    buf[cap - 1] = L'\0';
}

/* Builds the data directory and the config file path. PROJECT_CREATOR_DATA_DIR
   overrides the default %APPDATA%\ProjectCreator location (useful for tests). */
static void build_store_paths(wchar_t *dir_out, size_t dir_cap,
                              wchar_t *file_out, size_t file_cap) {
    const char *override_dir = getenv("PROJECT_CREATOR_DATA_DIR");
    if (override_dir != NULL && override_dir[0] != '\0') {
        int needed = MultiByteToWideChar(CP_UTF8, 0, override_dir, -1, NULL, 0);
        if (needed > 0 && (size_t)needed < dir_cap) {
            MultiByteToWideChar(CP_UTF8, 0, override_dir, -1, dir_out, needed);
        } else {
            wfmt(dir_out, dir_cap, L".");
        }
    } else {
        wchar_t appdata[1024];
        DWORD n = GetEnvironmentVariableW(L"APPDATA", appdata, 1024);
        if (n == 0 || n >= 1024) {
            wcscpy(appdata, L".");
        }
        wfmt(dir_out, dir_cap, L"%ls\\ProjectCreator", appdata);
    }
    wfmt(file_out, file_cap, L"%ls\\directories.txt", dir_out);
}

static bool ensure_directory(const wchar_t *dir) {
    if (CreateDirectoryW(dir, NULL)) return true;
    return GetLastError() == ERROR_ALREADY_EXISTS;
}

void store_init(DirectoryStore *store) {
    if (store == NULL) return;
    store->count = 0;
}

int store_add(DirectoryStore *store, const char *raw_path) {
    if (store == NULL || raw_path == NULL) return STORE_ADD_INVALID;
    if (store->count >= DIRS_MAX) return STORE_ADD_FULL;

    char path[DIR_PATH_MAX];
    char name[PLATFORM_ENTRY_NAME_MAX];
    if (!platform_normalize_dir(raw_path, path, sizeof(path), name, sizeof(name))) {
        return STORE_ADD_INVALID;
    }

    for (int i = 0; i < store->count; i++) {
        if (platform_path_equal(store->items[i].path, path)) {
            return STORE_ADD_DUPLICATE;
        }
    }

    ProjectDirectory *item = &store->items[store->count];
    memset(item, 0, sizeof(*item));
    snprintf(item->path, sizeof(item->path), "%s", path);
    snprintf(item->name, sizeof(item->name), "%s", name);
    item->project_count = 0;
    store->count++;
    return STORE_ADDED;
}

bool store_remove_at(DirectoryStore *store, int index) {
    if (store == NULL || index < 0 || index >= store->count) return false;
    for (int i = index; i < store->count - 1; i++) {
        store->items[i] = store->items[i + 1];
    }
    store->count--;
    return true;
}

bool store_load(DirectoryStore *store) {
    if (store == NULL) return false;
    store_init(store);

    wchar_t dir[1024];
    wchar_t file[1200];
    build_store_paths(dir, 1024, file, 1200);

    FILE *fp = _wfopen(file, L"rb");
    if (fp == NULL) return false;

    char line[DIR_PATH_MAX * 2];
    while (fgets(line, (int)sizeof(line), fp) != NULL) {
        size_t len = strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) {
            line[--len] = '\0';
        }
        if (len == 0) continue;
        if (store->count >= DIRS_MAX) break;

        char path[DIR_PATH_MAX];
        char name[PLATFORM_ENTRY_NAME_MAX];
        if (!platform_normalize_dir(line, path, sizeof(path), name, sizeof(name))) continue;
        if (!platform_dir_exists(path)) continue;

        bool duplicate = false;
        for (int i = 0; i < store->count; i++) {
            if (platform_path_equal(store->items[i].path, path)) {
                duplicate = true;
                break;
            }
        }
        if (duplicate) continue;

        ProjectDirectory *item = &store->items[store->count];
        memset(item, 0, sizeof(*item));
        snprintf(item->path, sizeof(item->path), "%s", path);
        snprintf(item->name, sizeof(item->name), "%s", name);
        store->count++;
    }

    fclose(fp);
    return true;
}

bool store_save(const DirectoryStore *store) {
    if (store == NULL) return false;

    wchar_t dir[1024];
    wchar_t file[1200];
    wchar_t tmp[1200];
    build_store_paths(dir, 1024, file, 1200);
    wfmt(tmp, 1200, L"%ls\\directories.tmp", dir);

    if (!ensure_directory(dir)) return false;

    FILE *fp = _wfopen(tmp, L"wb");
    if (fp == NULL) return false;

    bool ok = true;
    for (int i = 0; i < store->count; i++) {
        if (fputs(store->items[i].path, fp) == EOF || fputc('\n', fp) == EOF) {
            ok = false;
            break;
        }
    }
    if (fclose(fp) != 0) ok = false;
    if (!ok) {
        DeleteFileW(tmp);
        return false;
    }

    if (!MoveFileExW(tmp, file, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tmp);
        return false;
    }
    return true;
}
