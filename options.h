/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
#ifndef __EXPRESS8C_OPTIONS_H
#define __EXPRESS8C_OPTIONS_H

#include <stdbool.h>
#include <stdio.h>

enum optionValueKind {
    OPTION_UNSIGNED_LONG,
    OPTION_STR,
    OPTION_DOUBLE,
    OPTION_BOOL,
};

enum optionValueValidation {
    OPTION_NO_VALIDATION,
    OPTION_ONE_OF,
};

typedef struct optionValue{
    struct optionValue * next;
    unsigned long v_ulong;
    char const * v_str;
    double v_double;
    bool v_bool;
} optionValue;

typedef struct optionEntry {
    struct optionEntry * next;
    char identifier;
    char const * name;
    char const * description;
    optionValue value;
    optionValue default_value;
    bool parsed;
    bool positional;
    enum optionValueKind kind;
    enum optionValueValidation validator;
    int repeated;
    int count;
} optionEntry;

typedef struct {
    // linked list 
    optionEntry* head;
    optionEntry* tail;
    // specific entries, may be NULL
    optionEntry * help_opt;
    // stores the parameters used during invocation
    int argc;
    char ** argv;
    int cmd_length;
    
    // buffer used for error messages
    char *error_msg;
    // stores the text description if any, may be NULL
    char const *description;
}optionList;
    

void optionList_show_usage(optionList const * const list, int argc, char * argv[], int cmd_length, FILE * const out);
void optionList_init(optionList *list);
void optionList_description(optionList *list, char const * desc);
void optionList_free(optionList *list);

optionEntry* optionEntry_create(char identifier,
    char const * name,
    bool positional,
    enum optionValueKind kind,
    char const * description);

optionEntry* optionList_append(optionList* const list, optionEntry *item);

int optionList_parse(optionList* list, int start, int argc, char * argv[]);

void optionList_showError(optionList* list, FILE * out);

void optionEntry_collect_strings(optionEntry *opt, char const** dst, size_t len);
void optionEntry_collect_strings_to_string(optionEntry *opt, char * const dst, size_t len);

void optionList_add_help(optionList * const list);

int optionList_is_help(optionList * const list);



#endif
