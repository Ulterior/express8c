/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* stpncpy is POSIX and absent on Windows. Same contract: copy at most n bytes,
 * NUL-pad the remainder, and return a pointer to the terminating NUL -- or to
 * dst+n when src did not fit, which is what the "remaining = msg_end - msg"
 * arithmetic below relies on. */
#ifdef _WIN32
#include <string.h>
static char *stpncpy(char *dst, const char *src, size_t n) {
    size_t i = 0;
    for (; i < n && src[i]; i++) dst[i] = src[i];
    char *end = dst + i;
    for (; i < n; i++) dst[i] = '\0';
    return end;
}
#endif

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdbool.h>
#include <errno.h>
#include <sys/types.h>

#include "options.h"
#include "ft8_constants.h"

// these files are included directly
#include "options_collect.c"

optionEntry* optionEntry_create(char identifier,
    char const * name,
    bool positional,
    enum optionValueKind kind,
    char const * description){

    if (strlen(name) == 0) {
        char const * const err_msg = "invalid option configuration, name must have a length of at least 1 character\n";
        fwrite(err_msg, strlen(err_msg), 1, stderr);
        return NULL;
    }
    if(NULL == description) {
        description = "";
    }

    optionEntry* result = malloc(sizeof(optionEntry));
    if (result == NULL) {
        return NULL;
    }
    memset(result, 0x0, sizeof(optionEntry));
    result->validator = OPTION_NO_VALIDATION;
    
    result->identifier = identifier;
    result->name = name;
    result->kind = kind;
    result->positional = positional;
    
    result->parsed = false;
    result->next = NULL;
    
    // set default values;
    result->value.v_ulong = 0;
    result->value.v_str = NULL;
    result->value.v_bool = false;
    result->value.next = NULL;
    // one occurence by default
    result->repeated = 1;
    result->count = 0;
    
    result->description = description;
    return result;
}

static bool optionEntry_is_parsing_complete(optionEntry *opt){
    if (opt->repeated < 0){
        return false;
    }
    return opt->count >= opt->repeated;
}

int optionEntry_parse(optionEntry *opt, char const * v) {
    if (v == NULL) {
        return VALUE_MISSING;
    }
    // TODO - reject 0 length strings
    
    optionValue *dst = &(opt->value);
    // go to the end of the linked list
    while(dst->next != NULL) {
        dst = dst->next;
    }

    int err = 0;
    char * end = NULL;    
    switch(opt->kind){
        case OPTION_STR:            
            dst->v_str = v;
            break;
        case OPTION_UNSIGNED_LONG:
            errno = 0;
            dst->v_ulong = strtoul(v, &end, DECIMAL);
            err = errno;
            if (err != 0 || *end != 0x0) {
                return VALUE_BAD_INTEGER;
            }
            break;
        case OPTION_DOUBLE:
            errno = 0;
            dst->v_double = strtod(v, &end);
            err = errno;
            if (err != 0 || *end != 0x0) {
                return VALUE_BAD_NUMBER;
            }
            break;            
        default:
            return VALUE_BAD_KIND;
    }
    
    if (opt->repeated != 1){
        // allocate space for the next entry    
        dst->next = malloc(sizeof(optionEntry));
        memset(dst->next, 0x0, sizeof(optionEntry));
    }
    
    return 0;
}

void optionList_init(optionList *list){
    memset(list, 0x0, sizeof(optionList));
}

void optionList_show_usage(optionList const * const list, int argc, char * argv[], int cmd_length, FILE * const out) {
    if (list->head == NULL || list->tail == NULL) {
        return;
    }

    fwrite(USAGE_PREFIX, STR_LEN(USAGE_PREFIX), 1, out);
    for (int i = 0; i != cmd_length; i++) {
        char * v = argv[i];
        fprintf(out, "%s ", v);
    }        

    const bool has_options = !list->head->positional;
    if (has_options){
        char const * const msg = "[OPTION]... ";
        fwrite(msg, strlen(msg), 1, out);        
    }
    
    optionEntry * iter = list->head;
    size_t positional_count = 0;
    while(iter!=NULL){
        if (iter->positional) {
            positional_count++;
            fprintf(out, "<%s> ", iter->name);
        }
        iter = iter->next;
    }
    if (NULL != list->description) {
        fprintf(out, "\n%s", list->description);
    }
    fwrite("\n\n", 2, 1, out);
    if (0 != positional_count) {
        char const * positional_msg = "with parameters\n";
        size_t l = strlen(positional_msg);
        fwrite(positional_msg, l, 1, out);
        iter = list->head;
        while(iter!=NULL){
            if (iter->positional) {
                fprintf(out, " <%s> %s\n", iter->name, iter->description);
            }    
            iter = iter->next;
        }
    }

    if (has_options){
        char const * options_msg = "where OPTION is zero or more of\n";
        size_t l = strlen(options_msg);
        fwrite(options_msg, l, 1, out);
        
        iter = list->head;
        while(iter!=NULL){
            if (iter->positional) {
                break;
            }

            char shortform[OPTION_SHORT_LEN+1];
            memset(shortform, 0x0, sizeof(shortform));
            if (0x0 != iter->identifier) {
                shortform[0] = '-';
                shortform[1] = iter->identifier;
                shortform[2] = ',';
                shortform[3] = ' ';
            }


            char const * example = "";
            char buf[OPTION_TEXT_LEN];
            memset(buf, 0x0, sizeof(buf));
            switch(iter->kind) {
                case OPTION_BOOL:
                    strcpy(buf, VALUE_OFF);
                break;
                case OPTION_UNSIGNED_LONG:
                    example = VALUE_NUMBER;
                    snprintf(buf, sizeof(buf)-1, "%lu", iter->default_value.v_ulong);
                   break;
                case OPTION_DOUBLE:
                    example = VALUE_REAL;
                    snprintf(buf, sizeof(buf)-1, "%f", iter->default_value.v_double);
                    break;
                case OPTION_STR:
                    example = VALUE_TEXT;
                    if (NULL != iter->default_value.v_str) {
                        strncpy(buf, iter->default_value.v_str, sizeof(buf) - 1);
                    }
                    break;
                default:
            }
            fprintf(out, " %s--%s%s %s [default: %s] \n", shortform, iter->name, example, iter->description, buf);

            iter = iter->next;
        }        
    }
    
   
}

void optionList_free(optionList *list) {
    list->argv = NULL; // clear pointer
    list->description = NULL;
    list->help_opt = NULL; // clear pointer, this is in the linked list anyways so it is freed below
    // the argument pointed at is expected to be on the stack, so never free it
    if (NULL != list->error_msg) {
        free(list->error_msg);
        list->error_msg = NULL;
    }
    
    optionEntry * iter = list->head;
    while(iter != NULL) {
        optionEntry * const next = iter->next;
        optionValue * value_iter = &(iter->value);
        for(int i = 0; value_iter != NULL; i++) {
            optionValue * const value_next = value_iter->next;
            // the first part of the linked list is in the parent struct directly
            // so never free it
            if (i != 0) {
                free(value_iter);
            } 
            value_iter = value_next;
        }
        free(iter);
        iter = next;
    }        
    list->tail = NULL;
}

optionEntry* optionList_append(optionList* const list, optionEntry *item){
// TODO - prohibit optional after positional
// TODO - prohibit more positional options if the previous one is repeated indefinitely (-1)
    if (list->head == NULL){
        list->head = item;
        list->tail = list->head;
        return item;
    }
    
    list->tail->next = item;
    list->tail = item;        
    return item;
}

void optionList_add_help(optionList * const list) {
    optionEntry * const help_opt = optionList_append(list, optionEntry_create(
    0x0,
    OPT_HELP,
    false,
    OPTION_BOOL,
    "show help and exit immediately"));
    list->help_opt = help_opt;
}

int optionList_is_help(optionList * const list) {
    if (list->help_opt == NULL) {
        return 0;
    }
    if (list->help_opt->value.v_bool) {
        optionList_show_usage(list, list->argc, list->argv, list->cmd_length, stderr);
        return 1;
    }
    return 0;
}

static void optionList_set_error(optionList *list, 
    int argc, 
    char * argv[], 
    optionEntry* error_on,
    int error_at, 
    char const * reason) {
    // allocate a big buffer for the error message
    const int error_message_len = OPTION_ERROR_LEN;
    list->error_msg = malloc(sizeof(char) * error_message_len);
    memset(list->error_msg, 0x0, sizeof(char) * error_message_len);
    char * msg = list->error_msg;
    char * const msg_end = msg + (sizeof(char) * error_message_len);
    ssize_t remaining = msg_end - msg;

    // print the input arguments into the buffer
    msg = stpncpy(msg, "input: ", (size_t)remaining);
    remaining = msg_end - msg;
    for (int i = 0; i != argc; i++) {
        if (remaining > 0) {        
            msg = stpncpy(msg, argv[i], (size_t)remaining);
            remaining = msg_end - msg;
        }
        if (remaining > 0) {
            if (i == argc - 1){
                msg[0] = '\n'; 
            } else {
                msg[0] = ' '; 
            }        
            msg++;
            msg[0] = 0x0;        
            remaining = msg_end - msg;
        }
    }
    
    // check if the error happened on a specific input
    if (error_at >= 0) { 
        if (error_on == NULL) {
            snprintf(msg, (size_t)remaining, "failed on argument %d: %s - %s\n", error_at, argv[error_at], reason);
        } else {
            snprintf(msg, (size_t)remaining, "failed on option %s; argument %d: %s - %s\n", error_on->name, error_at, argv[error_at], reason);
        }
    } else {
        // print just the reason
        snprintf(msg, (size_t)remaining, "%s\n", reason);
    }
    
    // always null terminate the error message
    *(msg_end - sizeof(char)) = 0x0;

}

void optionList_showError(optionList* list, FILE * out) {
    if (list->error_msg == NULL) {
        return;
    }
    size_t l = strlen(list->error_msg);
    fwrite(list->error_msg, l, 1, out);
}

int optionList_parse(optionList* list, int start, int argc, char * argv[]) {
    if (list->head == NULL || list->tail == NULL) {
        return PARSE_NO_OPTIONS;
    }
    
    optionEntry *iter = list->head;
    while(iter->next != NULL) {
        iter = iter->next;
        iter->default_value = iter->value;
        // this should always be NULL anyways but set it here
        iter->default_value.next = NULL;
    }
    
    list->argc = argc;
    list->argv = argv;
    list->cmd_length = start;
    
    for(int i = start; i < argc; i++){
        char * v = argv[i];
        size_t l = strlen(v);
        if (l == 0) { // reject 0 zero length arguments
            optionList_set_error(list, argc, argv, NULL, i, "zero length arguments are not allowed");
            return PARSE_EMPTY;
        }
        // check for a positional argument, not starting with dash
        bool is_optional = l >= 2 && v[0] == '-';
        // check for an argument that is the long form
        bool long_form = l >= 3 && v[0] == '-' && v[1] == '-';
        
        optionEntry *match = NULL;
        if (is_optional) {

            if (long_form) {
                char * search = v + 2;
                
                optionEntry *iter = list->head;
                while(iter != NULL) {
                    if (iter->positional) {
                        break;
                    }
                    if (iter->name != NULL && 0 == strcmp(search, iter->name)) {
                        // match of the long form
                        match = iter;
                        break;
                    }
                    iter = iter->next;
                }
            } else if (l == 2) {
                char search = v[1];
                optionEntry *iter = list->head;
                while(iter != NULL) {
                    if (iter->positional) {
                        break;
                    }
                    if (iter->identifier == search) {
                        // match of the short form
                        match = iter;
                        break;
                    }
                    iter = iter->next;
                }
            }
        } else {
            // find the first non parsed positional argument
            optionEntry *iter = list->head;
            while(iter != NULL) {
                if (!iter->positional || optionEntry_is_parsing_complete(iter)) {
                    iter = iter->next;
                    continue;
                }
                // match on positional argument
                match = iter;
                break;
            }
        }
        
        if (match == NULL) {
            optionList_set_error(list, argc, argv, NULL, i, "could not match option");
            // nothing matched the option, this is an error
            return PARSE_UNKNOWN;
        }
        if (optionEntry_is_parsing_complete(match)) { // check if option complete
            optionList_set_error(list, argc, argv, match, i, "option already parsed");
            return PARSE_REPEATED;
        }        
        
         // for positional the value is always this item,
        char * value_to_parse = v;
        if (is_optional) {
            // special handling for boolean options
            if (match->kind == OPTION_BOOL) {
                value_to_parse = NULL;
            } else {
                // for optional the actual value is always the next string in the arguments
                i++;
                if (i >= argc) {
                    optionList_set_error(list, argc, argv, match, i-1, "switch specified but no value given");
                    return PARSE_NO_VALUE; // not enough input
                }
                value_to_parse = argv[i];
            }
        }
        
        if (value_to_parse == NULL) {
            // the option is a boolean, just set it to true
            match->value.v_bool = true;
            
            // special case - check if help was parsed to true
            if(match == list->help_opt) {
                return 0; // consider this success, the caller checks optionList_is_help()
            }
        } else {
            // parse the option
            if (0 != optionEntry_parse(match, value_to_parse)) {
                optionList_set_error(list, argc, argv, match, i, "could not parse option");
                return PARSE_BAD_VALUE;
            }
        }
        match->count++; // increment counter for the number of times this has been parsed        
    }
    // check that all the positional arguments were parsed
    iter = list->head;
    while(iter != NULL) {
        if (iter->positional && iter->count == 0) {
            optionList_set_error(list, argc, argv, NULL, -1, "not all options specified");
            return PARSE_MISSING;
        }   
        iter = iter->next;
    }
    return 0;
}

    
void optionList_description(optionList *list, char const * desc) {
    list->description = desc;
}
