/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* program_path.h -- files that come with the program. */
#ifndef EXPRESS8C_PROGRAM_PATH_H
#define EXPRESS8C_PROGRAM_PATH_H
#include <stdbool.h>
#include "ft8_constants.h"

/* The path of a file next to this program; name may begin with ../. false if it is too long */
bool path_beside_program(const char *name, char path[PATH_LEN]);
#endif
