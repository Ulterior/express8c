/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* json_line.h -- a decoded message as members of a JSON object. */
#ifndef EXPRESS8C_JSON_LINE_H
#define EXPRESS8C_JSON_LINE_H
#include <stdio.h>
#include "cty.h"
#include "decode_ft8.h"

/* a string with its quotation marks */
void json_string(FILE *f, const char *text);
/* the members of one message, without braces; with a table also those of the station that sends it */
void json_message(FILE *f, const decodeResult *r, const cty *table);
#endif
