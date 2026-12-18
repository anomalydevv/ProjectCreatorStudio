#ifndef STORE_H
#define STORE_H

#include <stdbool.h>
#include "platform_win.h"

#define DIRS_MAX 128
#define DIR_PATH_MAX 1024

typedef struct ProjectDirectory {
    char path[DIR_PATH_MAX];
    char name[PLATFORM_ENTRY_NAME_MAX];
    int project_count;
} ProjectDirectory;

typedef struct DirectoryStore {
    ProjectDirectory items[DIRS_MAX];
    int count;
} DirectoryStore;

/* Return values of store_add. */
#define STORE_ADDED 1
#define STORE_ADD_DUPLICATE 0
#define STORE_ADD_FULL -1
#define STORE_ADD_INVALID -2

void store_init(DirectoryStore *store);

/* Loads saved directories; entries that no longer exist are skipped. */
bool store_load(DirectoryStore *store);

/* Saves the directory list to %APPDATA%\ProjectCreator\directories.txt
   (or to PROJECT_CREATOR_DATA_DIR when that environment variable is set). */
bool store_save(const DirectoryStore *store);

/* Adds raw_path after normalizing it. Returns STORE_ADDED, STORE_ADD_DUPLICATE,
   STORE_ADD_FULL or STORE_ADD_INVALID. */
int store_add(DirectoryStore *store, const char *raw_path);

bool store_remove_at(DirectoryStore *store, int index);

#endif /* STORE_H */
