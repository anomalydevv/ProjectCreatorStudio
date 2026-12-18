#ifndef PLATFORM_WIN_H
#define PLATFORM_WIN_H

#include <stdbool.h>
#include <stddef.h>

/* Maximum UTF-8 byte length reserved for a single folder name. */
#define PLATFORM_ENTRY_NAME_MAX 768

typedef enum PickResult {
    PICK_ERROR = -1,
    PICK_CANCELLED = 0,
    PICK_SELECTED = 1
} PickResult;

/* Opens the native Windows folder picker owned by owner_hwnd (may be NULL). */
PickResult platform_pick_folder(void *owner_hwnd, char *out_utf8, size_t out_size);

/* Resolves a path to an absolute, normalized directory path and extracts its
   final component as the display name. */
bool platform_normalize_dir(const char *input_utf8, char *out_utf8, size_t out_size,
                            char *name_out, size_t name_size);

bool platform_dir_exists(const char *path_utf8);
bool platform_path_equal(const char *a_utf8, const char *b_utf8);
bool platform_path_join(const char *dir_utf8, const char *name_utf8, char *out_utf8, size_t out_size);

/* Lists project folders (non-hidden subdirectories, sorted) inside dir_utf8.
   Returns the number of names written, or -1 if the directory cannot be read. */
int platform_list_subdirs(const char *dir_utf8,
                          char names[][PLATFORM_ENTRY_NAME_MAX], int max_names);

/* Counts visible subdirectories, or returns -1 if the directory cannot be read. */
int platform_count_subdirs(const char *dir_utf8);

/* Validates a single project folder name (the name is expected to be trimmed). */
bool platform_validate_project_name(const char *name_utf8, char *err, size_t err_size);

/* Creates a directory, failing if it already exists. */
bool platform_create_dir(const char *path_utf8, char *err, size_t err_size);

/* Launches Visual Studio Code with the given folder. */
bool platform_open_in_vscode(const char *path_utf8, char *err, size_t err_size);

/* Embedded font resources compiled into the executable (see src/app.rc). */
typedef enum PlatformFontResource {
    PLATFORM_FONT_SANS_REGULAR = 101,
    PLATFORM_FONT_SANS_MEDIUM = 102,
    PLATFORM_FONT_SANS_SEMIBOLD = 103,
    PLATFORM_FONT_MONO_REGULAR = 104,
    PLATFORM_FONT_MONO_MEDIUM = 105,
    PLATFORM_FONT_MONO_SEMIBOLD = 106
} PlatformFontResource;

/* Returns a pointer to the read-only font bytes embedded in the executable,
   or NULL when the resource is unavailable (e.g. a build without app.rc). */
const unsigned char *platform_font_resource(int resource_id, size_t *out_size);

#endif /* PLATFORM_WIN_H */
