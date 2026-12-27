/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* program_path.c -- files that come with the program. */
#ifdef _WIN32               /* first, because it uses some names of ft8_constants.h itself */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#undef RGB
#else
#include <unistd.h>
#endif
#include <stdio.h>
#include <string.h>
#include "program_path.h"

bool path_beside_program(const char *name, char path[PATH_LEN]) {
#ifdef _WIN32
    DWORD len = GetModuleFileNameA(NULL, path, PATH_LEN);
    path[len < PATH_LEN ? len : 0] = '\0';
    for (char *p = path; *p; p++) if (*p == '\\') *p = '/';
#else
    ssize_t len = readlink("/proc/self/exe", path, PATH_LEN - 1);
    path[len > 0 ? len : 0] = '\0';
#endif
    char *end = strrchr(path, '/');
    end = end ? end + 1 : path;
    size_t room = PATH_LEN - (size_t)(end - path);
    return (size_t)snprintf(end, room, "%s", name) < room;
}
