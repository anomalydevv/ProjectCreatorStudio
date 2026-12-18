#include "platform_win.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#ifndef WINVER
#define WINVER 0x0A00
#endif

#include <windows.h>
#include <objbase.h>
#include <shobjidl.h>
#include <ctype.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#ifndef ERROR_FILENAME_EXCED_RANGE
#define ERROR_FILENAME_EXCED_RANGE 206
#endif

/* ------------------------------------------------------------------------- */
/* Small string helpers                                                      */
/* ------------------------------------------------------------------------- */

static void wfmt(wchar_t *buf, size_t cap, const wchar_t *fmt, ...) {
    if (cap == 0) return;
    va_list args;
    va_start(args, fmt);
    _vsnwprintf(buf, cap - 1, fmt, args);
    va_end(args);
    buf[cap - 1] = L'\0';
}

static wchar_t *wcs_dup_alloc(const wchar_t *s) {
    if (s == NULL) return NULL;
    size_t len = wcslen(s);
    wchar_t *out = (wchar_t *)malloc((len + 1) * sizeof(wchar_t));
    if (out != NULL) memcpy(out, s, (len + 1) * sizeof(wchar_t));
    return out;
}

static wchar_t *utf8_to_wide_alloc(const char *s) {
    if (s == NULL) return NULL;
    int needed = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s, -1, NULL, 0);
    if (needed <= 0) return NULL;
    wchar_t *out = (wchar_t *)malloc((size_t)needed * sizeof(wchar_t));
    if (out == NULL) return NULL;
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s, -1, out, needed) == 0) {
        free(out);
        return NULL;
    }
    return out;
}

static char *wide_to_utf8_alloc(const wchar_t *w) {
    if (w == NULL) return NULL;
    int needed = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
    if (needed <= 0) return NULL;
    char *out = (char *)malloc((size_t)needed);
    if (out == NULL) return NULL;
    if (WideCharToMultiByte(CP_UTF8, 0, w, -1, out, needed, NULL, NULL) == 0) {
        free(out);
        return NULL;
    }
    return out;
}

/* Adds the \\?\ prefix for long absolute paths so file APIs accept them. */
static wchar_t *wide_fs_path(const wchar_t *path) {
    if (path == NULL) return NULL;
    size_t len = wcslen(path);
    if (len < 240 || wcsncmp(path, L"\\\\?\\", 4) == 0) {
        return wcs_dup_alloc(path);
    }
    bool unc = (len >= 2 && path[0] == L'\\' && path[1] == L'\\');
    const wchar_t *prefix = unc ? L"\\\\?\\UNC\\" : L"\\\\?\\";
    const wchar_t *rest = unc ? path + 2 : path;
    size_t cap = wcslen(prefix) + wcslen(rest) + 1;
    wchar_t *out = (wchar_t *)malloc(cap * sizeof(wchar_t));
    if (out == NULL) return NULL;
    wcscpy(out, prefix);
    wcscat(out, rest);
    return out;
}

/* ------------------------------------------------------------------------- */
/* Native Windows folder picker                                              */
/* ------------------------------------------------------------------------- */

PickResult platform_pick_folder(void *owner_hwnd, char *out_utf8, size_t out_size) {
    if (out_utf8 == NULL || out_size == 0) return PICK_ERROR;

    HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    bool should_uninitialize = SUCCEEDED(hr);
    if (FAILED(hr) && hr != RPC_E_CHANGED_MODE) {
        return PICK_ERROR;
    }

    IFileOpenDialog *dialog = NULL;
    hr = CoCreateInstance(&CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER,
                          &IID_IFileOpenDialog, (void **)&dialog);
    if (FAILED(hr) || dialog == NULL) {
        if (should_uninitialize) CoUninitialize();
        return PICK_ERROR;
    }

    DWORD options = 0;
    if (SUCCEEDED(dialog->lpVtbl->GetOptions(dialog, &options))) {
        dialog->lpVtbl->SetOptions(dialog, options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM |
                                               FOS_PATHMUSTEXIST | FOS_NOCHANGEDIR);
    }
    dialog->lpVtbl->SetTitle(dialog, L"Proje Dizini Seçin");
    dialog->lpVtbl->SetOkButtonLabel(dialog, L"Bu Klasörü Seç");

    HWND owner = (HWND)owner_hwnd;
    if (owner == NULL || !IsWindow(owner)) owner = GetActiveWindow();

    hr = dialog->lpVtbl->Show(dialog, owner);
    PickResult result = PICK_CANCELLED;

    if (SUCCEEDED(hr)) {
        IShellItem *item = NULL;
        hr = dialog->lpVtbl->GetResult(dialog, &item);
        if (SUCCEEDED(hr) && item != NULL) {
            PWSTR wpath = NULL;
            hr = item->lpVtbl->GetDisplayName(item, SIGDN_FILESYSPATH, &wpath);
            if (SUCCEEDED(hr) && wpath != NULL) {
                char *utf8 = wide_to_utf8_alloc(wpath);
                if (utf8 != NULL && strlen(utf8) < out_size) {
                    strcpy(out_utf8, utf8);
                    result = PICK_SELECTED;
                } else {
                    result = PICK_ERROR;
                }
                free(utf8);
                CoTaskMemFree(wpath);
            } else {
                result = PICK_ERROR;
            }
            item->lpVtbl->Release(item);
        } else {
            result = PICK_ERROR;
        }
    } else if (hr != HRESULT_FROM_WIN32(ERROR_CANCELLED)) {
        result = PICK_ERROR;
    }

    dialog->lpVtbl->Release(dialog);
    if (should_uninitialize) CoUninitialize();
    return result;
}

/* ------------------------------------------------------------------------- */
/* Path helpers                                                              */
/* ------------------------------------------------------------------------- */

bool platform_normalize_dir(const char *input_utf8, char *out_utf8, size_t out_size,
                            char *name_out, size_t name_size) {
    if (input_utf8 == NULL || out_utf8 == NULL || out_size == 0) return false;

    wchar_t *win = utf8_to_wide_alloc(input_utf8);
    if (win == NULL) return false;

    DWORD cap = 1024;
    wchar_t *full = NULL;
    DWORD len = 0;
    for (;;) {
        full = (wchar_t *)malloc((size_t)cap * sizeof(wchar_t));
        if (full == NULL) {
            free(win);
            return false;
        }
        len = GetFullPathNameW(win, cap, full, NULL);
        if (len == 0) {
            free(full);
            free(win);
            return false;
        }
        if (len < cap) break;
        free(full);
        full = NULL;
        cap = len + 2;
        if (cap > 65536) {
            free(win);
            return false;
        }
    }
    free(win);

    /* Remove trailing separators, but keep drive roots like C:\ intact. */
    while (len > 1 && (full[len - 1] == L'\\' || full[len - 1] == L'/')) {
        if (len == 3 && full[1] == L':') break;
        full[--len] = L'\0';
    }

    const wchar_t *name_start = full;
    const wchar_t *last_sep = NULL;
    for (const wchar_t *p = full; *p != L'\0'; p++) {
        if (*p == L'\\' || *p == L'/') last_sep = p;
    }
    if (last_sep != NULL) name_start = last_sep + 1;
    if (*name_start == L'\0') name_start = full; /* drive root, e.g. C:\ */

    char *path_utf8 = wide_to_utf8_alloc(full);
    char *name_utf8 = wide_to_utf8_alloc(name_start);
    bool ok = false;
    if (path_utf8 != NULL && name_utf8 != NULL &&
        strlen(path_utf8) < out_size &&
        (name_out == NULL || strlen(name_utf8) < name_size)) {
        strcpy(out_utf8, path_utf8);
        if (name_out != NULL) strcpy(name_out, name_utf8);
        ok = true;
    }

    free(path_utf8);
    free(name_utf8);
    free(full);
    return ok;
}

bool platform_dir_exists(const char *path_utf8) {
    wchar_t *w = utf8_to_wide_alloc(path_utf8);
    if (w == NULL) return false;
    wchar_t *fs = wide_fs_path(w);
    free(w);
    if (fs == NULL) return false;

    DWORD attrs = GetFileAttributesW(fs);
    free(fs);
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

bool platform_path_equal(const char *a_utf8, const char *b_utf8) {
    wchar_t *a = utf8_to_wide_alloc(a_utf8);
    wchar_t *b = utf8_to_wide_alloc(b_utf8);
    bool equal = false;
    if (a != NULL && b != NULL) {
        equal = (_wcsicmp(a, b) == 0);
    }
    free(a);
    free(b);
    return equal;
}

bool platform_path_join(const char *dir_utf8, const char *name_utf8, char *out_utf8, size_t out_size) {
    if (dir_utf8 == NULL || name_utf8 == NULL || out_utf8 == NULL || out_size == 0) return false;
    size_t dlen = strlen(dir_utf8);
    bool has_sep = dlen > 0 && (dir_utf8[dlen - 1] == '\\' || dir_utf8[dlen - 1] == '/');
    int written = snprintf(out_utf8, out_size, has_sep ? "%s%s" : "%s\\%s", dir_utf8, name_utf8);
    return written > 0 && (size_t)written < out_size;
}

/* ------------------------------------------------------------------------- */
/* Project directory scanning                                                */
/* ------------------------------------------------------------------------- */

typedef struct WideNameList {
    wchar_t **items;
    int count;
    int cap;
} WideNameList;

static void wide_list_free(WideNameList *list) {
    if (list == NULL) return;
    for (int i = 0; i < list->count; i++) free(list->items[i]);
    free(list->items);
    list->items = NULL;
    list->count = 0;
    list->cap = 0;
}

static bool wide_list_push(WideNameList *list, const wchar_t *name) {
    if (list->count >= list->cap) {
        int new_cap = list->cap == 0 ? 32 : list->cap * 2;
        wchar_t **new_items = (wchar_t **)realloc(list->items, (size_t)new_cap * sizeof(wchar_t *));
        if (new_items == NULL) return false;
        list->items = new_items;
        list->cap = new_cap;
    }
    wchar_t *copy = wcs_dup_alloc(name);
    if (copy == NULL) return false;
    list->items[list->count++] = copy;
    return true;
}

static int cmp_wide_name(const void *a, const void *b) {
    const wchar_t *wa = *(const wchar_t *const *)a;
    const wchar_t *wb = *(const wchar_t *const *)b;
    int result = _wcsicmp(wa, wb);
    if (result == 0) result = wcscmp(wa, wb);
    return result;
}

/* Collects visible project folders. Returns 0 on success and fills list,
   or -1 when the directory itself cannot be read. */
static int collect_subdirs(const char *dir_utf8, WideNameList *list) {
    memset(list, 0, sizeof(*list));
    wchar_t *wdir = utf8_to_wide_alloc(dir_utf8);
    if (wdir == NULL) return -1;

    wchar_t *fs_dir = wide_fs_path(wdir);
    if (fs_dir == NULL) {
        free(wdir);
        return -1;
    }
    DWORD dir_attrs = GetFileAttributesW(fs_dir);
    free(fs_dir);
    if (dir_attrs == INVALID_FILE_ATTRIBUTES || (dir_attrs & FILE_ATTRIBUTE_DIRECTORY) == 0) {
        free(wdir);
        return -1;
    }

    size_t dlen = wcslen(wdir);
    bool has_sep = dlen > 0 && (wdir[dlen - 1] == L'\\' || wdir[dlen - 1] == L'/');
    size_t pat_cap = dlen + 4;
    wchar_t *pattern = (wchar_t *)malloc(pat_cap * sizeof(wchar_t));
    if (pattern == NULL) {
        free(wdir);
        return -1;
    }
    wcscpy(pattern, wdir);
    if (!has_sep) wcscat(pattern, L"\\");
    wcscat(pattern, L"*");

    wchar_t *fs_pattern = wide_fs_path(pattern);
    free(pattern);
    free(wdir);
    if (fs_pattern == NULL) return -1;

    WIN32_FIND_DATAW find_data;
    HANDLE handle = FindFirstFileW(fs_pattern, &find_data);
    free(fs_pattern);
    if (handle == INVALID_HANDLE_VALUE) {
        DWORD err = GetLastError();
        if (err == ERROR_FILE_NOT_FOUND) return 0; /* existing, but empty */
        wide_list_free(list);
        return -1;
    }

    int result = 0;
    do {
        DWORD attrs = find_data.dwFileAttributes;
        if ((attrs & FILE_ATTRIBUTE_DIRECTORY) == 0) continue;
        if ((attrs & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) != 0) continue;
        /* Dot folders such as .git, .vs or .idea are tooling metadata, not projects. */
        if (find_data.cFileName[0] == L'.') continue;
        if (find_data.cFileName[0] == L'\0') continue;
        if (!wide_list_push(list, find_data.cFileName)) {
            result = -1;
            break;
        }
    } while (FindNextFileW(handle, &find_data));
    FindClose(handle);

    if (result != 0) {
        wide_list_free(list);
        return -1;
    }
    return 0;
}

int platform_list_subdirs(const char *dir_utf8, char names[][PLATFORM_ENTRY_NAME_MAX], int max_names) {
    if (names == NULL || max_names <= 0) return 0;

    WideNameList list;
    if (collect_subdirs(dir_utf8, &list) != 0) return -1;

    if (list.count > 1) {
        qsort(list.items, (size_t)list.count, sizeof(wchar_t *), cmp_wide_name);
    }

    int written = 0;
    for (int i = 0; i < list.count && written < max_names; i++) {
        char *utf8 = wide_to_utf8_alloc(list.items[i]);
        if (utf8 == NULL) continue;
        size_t len = strlen(utf8);
        if (len < PLATFORM_ENTRY_NAME_MAX) {
            memcpy(names[written], utf8, len + 1);
            written++;
        }
        free(utf8);
    }

    wide_list_free(&list);
    return written;
}

int platform_count_subdirs(const char *dir_utf8) {
    WideNameList list;
    if (collect_subdirs(dir_utf8, &list) != 0) return -1;
    int count = list.count;
    wide_list_free(&list);
    return count;
}

/* ------------------------------------------------------------------------- */
/* Project name validation + folder creation                                 */
/* ------------------------------------------------------------------------- */

static bool is_reserved_dos_name(const char *name_utf8) {
    char base[16];
    size_t n = 0;
    for (size_t i = 0; name_utf8[i] != '\0'; i++) {
        unsigned char c = (unsigned char)name_utf8[i];
        if (c == '.') break;
        if (c >= 0x80) return false;
        if (n + 1 >= sizeof(base)) return false;
        base[n++] = (char)toupper(c);
    }
    base[n] = '\0';

    if (strcmp(base, "CON") == 0 || strcmp(base, "PRN") == 0 ||
        strcmp(base, "AUX") == 0 || strcmp(base, "NUL") == 0) {
        return true;
    }
    if (strncmp(base, "COM", 3) == 0 || strncmp(base, "LPT", 3) == 0) {
        if (base[3] >= '1' && base[3] <= '9' && base[4] == '\0') return true;
    }
    return false;
}

bool platform_validate_project_name(const char *name_utf8, char *err, size_t err_size) {
    if (err != NULL && err_size > 0) err[0] = '\0';
    if (name_utf8 == NULL || name_utf8[0] == '\0') {
        if (err != NULL && err_size > 0) snprintf(err, err_size, "Proje adı boş olamaz.");
        return false;
    }

    wchar_t *wide = utf8_to_wide_alloc(name_utf8);
    if (wide == NULL) {
        if (err != NULL && err_size > 0) snprintf(err, err_size, "Proje adı geçersiz karakterler içeriyor.");
        return false;
    }
    size_t wlen = wcslen(wide);
    free(wide);
    if (wlen > 200) {
        if (err != NULL && err_size > 0) snprintf(err, err_size, "En fazla 200 karakter kullanabilirsin.");
        return false;
    }

    size_t len = strlen(name_utf8);
    if (name_utf8[0] == '.') {
        if (err != NULL && err_size > 0) snprintf(err, err_size, "Proje adı nokta (.) ile başlayamaz.");
        return false;
    }
    if (name_utf8[len - 1] == '.') {
        if (err != NULL && err_size > 0) snprintf(err, err_size, "Proje adı nokta (.) ile bitemez.");
        return false;
    }
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)name_utf8[i];
        if (c < 32) {
            if (err != NULL && err_size > 0) snprintf(err, err_size, "Proje adı kontrol karakterleri içeremez.");
            return false;
        }
    }
    if (strpbrk(name_utf8, "<>:\"/\\|?*") != NULL) {
        if (err != NULL && err_size > 0) {
            snprintf(err, err_size, "Geçersiz karakter: < > : \" / \\ | ? *");
        }
        return false;
    }
    if (is_reserved_dos_name(name_utf8)) {
        if (err != NULL && err_size > 0) {
            snprintf(err, err_size, "Bu ad Windows tarafından ayrılmış bir isim.");
        }
        return false;
    }
    return true;
}

bool platform_create_dir(const char *path_utf8, char *err, size_t err_size) {
    if (err != NULL && err_size > 0) err[0] = '\0';
    wchar_t *w = utf8_to_wide_alloc(path_utf8);
    if (w == NULL) {
        if (err != NULL && err_size > 0) snprintf(err, err_size, "Proje yolu geçersiz karakterler içeriyor.");
        return false;
    }
    wchar_t *fs = wide_fs_path(w);
    free(w);
    if (fs == NULL) {
        if (err != NULL && err_size > 0) snprintf(err, err_size, "Bellek ayrılamadı.");
        return false;
    }

    BOOL ok = CreateDirectoryW(fs, NULL);
    DWORD e = ok ? 0 : GetLastError();
    free(fs);
    if (ok) return true;

    if (err != NULL && err_size > 0) {
        switch (e) {
            case ERROR_ALREADY_EXISTS:
                snprintf(err, err_size, "Bu isimde bir klasör zaten var.");
                break;
            case ERROR_ACCESS_DENIED:
                snprintf(err, err_size, "Bu konumda oluşturma izni yok.");
                break;
            case ERROR_PATH_NOT_FOUND:
                snprintf(err, err_size, "Hedef dizin bulunamadı.");
                break;
            case ERROR_FILENAME_EXCED_RANGE:
            case ERROR_INVALID_NAME:
                snprintf(err, err_size, "Bu ad dosya sistemi için uygun değil.");
                break;
            default:
                snprintf(err, err_size, "Klasör oluşturulamadı (hata kodu %lu).", (unsigned long)e);
                break;
        }
    }
    return false;
}

/* ------------------------------------------------------------------------- */
/* Visual Studio Code integration                                            */
/* ------------------------------------------------------------------------- */

static bool regular_file_exists(const wchar_t *path) {
    DWORD attrs = GetFileAttributesW(path);
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

/* Locates the VS Code launcher. Prefers a direct Code.exe (found on PATH, next
   to code.cmd, or in a default install location), otherwise falls back to
   code.cmd executed through cmd.exe. */
static bool find_vscode_launcher(wchar_t *out_path, size_t out_cap, bool *out_needs_cmd) {
    wchar_t buf[2048];

    DWORD n = SearchPathW(NULL, L"code.exe", NULL, 2048, buf, NULL);
    if (n > 0 && n < 2048 && regular_file_exists(buf)) {
        wfmt(out_path, out_cap, L"%ls", buf);
        *out_needs_cmd = false;
        return true;
    }

    wchar_t cmd_path[2048];
    n = SearchPathW(NULL, L"code.cmd", NULL, 2048, cmd_path, NULL);
    if (n > 0 && n < 2048) {
        wchar_t full[2048];
        DWORD m = GetFullPathNameW(cmd_path, 2048, full, NULL);
        if (m > 0 && m < 2048) {
            wchar_t bin_dir[2048];
            wfmt(bin_dir, 2048, L"%ls", full);
            wchar_t *slash = wcsrchr(bin_dir, L'\\');
            if (slash == NULL) slash = wcsrchr(bin_dir, L'/');
            if (slash != NULL) {
                *slash = L'\0';

                wchar_t candidate[2048];
                wfmt(candidate, 2048, L"%ls\\..\\Code.exe", bin_dir);
                wchar_t resolved[2048];
                DWORD r = GetFullPathNameW(candidate, 2048, resolved, NULL);
                if (r > 0 && r < 2048 && regular_file_exists(resolved)) {
                    wfmt(out_path, out_cap, L"%ls", resolved);
                    *out_needs_cmd = false;
                    return true;
                }

                wfmt(candidate, 2048, L"%ls\\code.cmd", bin_dir);
                if (regular_file_exists(candidate)) {
                    wfmt(out_path, out_cap, L"%ls", candidate);
                    *out_needs_cmd = true;
                    return true;
                }
            }
        }
    }

    wchar_t base[1024];
    DWORD bn = GetEnvironmentVariableW(L"LOCALAPPDATA", base, 1024);
    if (bn > 0 && bn < 1024) {
        wchar_t candidate[2048];
        wfmt(candidate, 2048, L"%ls\\Programs\\Microsoft VS Code\\Code.exe", base);
        if (regular_file_exists(candidate)) {
            wfmt(out_path, out_cap, L"%ls", candidate);
            *out_needs_cmd = false;
            return true;
        }
    }

    const wchar_t *env_names[] = {L"ProgramFiles", L"ProgramFiles(x86)"};
    for (int i = 0; i < 2; i++) {
        bn = GetEnvironmentVariableW(env_names[i], base, 1024);
        if (bn > 0 && bn < 1024) {
            wchar_t candidate[2048];
            wfmt(candidate, 2048, L"%ls\\Microsoft VS Code\\Code.exe", base);
            if (regular_file_exists(candidate)) {
                wfmt(out_path, out_cap, L"%ls", candidate);
                *out_needs_cmd = false;
                return true;
            }
        }
    }

    return false;
}

/* Quotes one argument according to the Windows CommandLineToArgvW rules. */
static wchar_t *quote_windows_arg(const wchar_t *arg) {
    size_t len = wcslen(arg);
    wchar_t *out = (wchar_t *)malloc((len * 2 + 8) * sizeof(wchar_t));
    if (out == NULL) return NULL;

    wchar_t *p = out;
    *p++ = L'"';
    size_t backslashes = 0;
    for (const wchar_t *s = arg; *s != L'\0'; s++) {
        if (*s == L'\\') {
            backslashes++;
            *p++ = *s;
        } else if (*s == L'"') {
            for (size_t i = 0; i < backslashes * 2 + 1; i++) *p++ = L'\\';
            *p++ = L'"';
            backslashes = 0;
        } else {
            backslashes = 0;
            *p++ = *s;
        }
    }
    for (size_t i = 0; i < backslashes * 2; i++) *p++ = L'\\';
    *p++ = L'"';
    *p = L'\0';
    return out;
}

bool platform_open_in_vscode(const char *path_utf8, char *err, size_t err_size) {
    if (err != NULL && err_size > 0) err[0] = '\0';

    wchar_t launcher[2048];
    bool needs_cmd = false;
    if (!find_vscode_launcher(launcher, 2048, &needs_cmd)) {
        if (err != NULL && err_size > 0) {
            snprintf(err, err_size, "VS Code bulunamadı. 'code' komutunun PATH'te olduğundan emin olun.");
        }
        return false;
    }

    wchar_t *wpath = utf8_to_wide_alloc(path_utf8);
    if (wpath == NULL) {
        if (err != NULL && err_size > 0) snprintf(err, err_size, "Proje yolu geçersiz karakterler içeriyor.");
        return false;
    }
    wchar_t *arg = quote_windows_arg(wpath);
    free(wpath);
    if (arg == NULL) {
        if (err != NULL && err_size > 0) snprintf(err, err_size, "Bellek ayrılamadı.");
        return false;
    }

    wchar_t comspec[1024];
    wcscpy(comspec, L"cmd.exe");
    if (needs_cmd) {
        DWORD cn = GetEnvironmentVariableW(L"ComSpec", comspec, 1024);
        if (cn == 0 || cn >= 1024) wcscpy(comspec, L"cmd.exe");
    }

    size_t cap = wcslen(launcher) + wcslen(arg) + wcslen(comspec) + 48;
    wchar_t *cmdline = (wchar_t *)malloc(cap * sizeof(wchar_t));
    if (cmdline == NULL) {
        free(arg);
        if (err != NULL && err_size > 0) snprintf(err, err_size, "Bellek ayrılamadı.");
        return false;
    }
    if (needs_cmd) {
        /* cmd.exe /d /s /c ""C:\...\code.cmd" "C:\project path"" */
        wfmt(cmdline, cap, L"\"%ls\" /d /s /c \"\"%ls\" %ls\"", comspec, launcher, arg);
    } else {
        wfmt(cmdline, cap, L"\"%ls\" %ls", launcher, arg);
    }
    free(arg);

    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    memset(&si, 0, sizeof(si));
    memset(&pi, 0, sizeof(pi));
    si.cb = sizeof(si);

    BOOL ok = CreateProcessW(needs_cmd ? comspec : launcher, cmdline, NULL, NULL, FALSE,
                             needs_cmd ? CREATE_NO_WINDOW : 0, NULL, NULL, &si, &pi);
    DWORD last_error = ok ? 0 : GetLastError();
    free(cmdline);

    if (!ok) {
        if (err != NULL && err_size > 0) {
            snprintf(err, err_size, "VS Code başlatılamadı (hata kodu %lu).", (unsigned long)last_error);
        }
        return false;
    }

    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

/* ------------------------------------------------------------------------- */
/* Embedded font resources                                                   */
/* ------------------------------------------------------------------------- */

const unsigned char *platform_font_resource(int resource_id, size_t *out_size) {
    const wchar_t *name = NULL;
    switch (resource_id) {
        case PLATFORM_FONT_SANS_REGULAR: name = L"FONT_SANS_REGULAR"; break;
        case PLATFORM_FONT_SANS_MEDIUM: name = L"FONT_SANS_MEDIUM"; break;
        case PLATFORM_FONT_SANS_SEMIBOLD: name = L"FONT_SANS_SEMIBOLD"; break;
        case PLATFORM_FONT_MONO_REGULAR: name = L"FONT_MONO_REGULAR"; break;
        case PLATFORM_FONT_MONO_MEDIUM: name = L"FONT_MONO_MEDIUM"; break;
        case PLATFORM_FONT_MONO_SEMIBOLD: name = L"FONT_MONO_SEMIBOLD"; break;
        default: return NULL;
    }

    HRSRC resource = FindResourceW(NULL, name, (LPCWSTR)RT_RCDATA);
    if (resource == NULL) return NULL;
    DWORD size = SizeofResource(NULL, resource);
    if (size == 0) return NULL;
    HGLOBAL handle = LoadResource(NULL, resource);
    if (handle == NULL) return NULL;
    const void *data = LockResource(handle);
    if (data == NULL) return NULL;
    if (out_size != NULL) *out_size = (size_t)size;
    return (const unsigned char *)data;
}
