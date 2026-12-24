/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdbool.h>
#include <errno.h>
#include <sys/types.h>
#include "options.h"

static void optionEntry_collect_values_generic(optionEntry *opt, void (*callback)(optionValue*, void*), void *ptr){
    optionValue *src = &(opt->value);
    const size_t count = opt->count;
    
    for(size_t i = 0; i != count; i++) {   
        callback(src, ptr);        
        src = src->next;
    }
}

typedef struct{
    char const** dst;
    size_t len;
    size_t i;
} collect_strings_context;

static void collect_strings(optionValue* value, void *ptr) {
    collect_strings_context* ctx = ptr;
    
    if (ctx->i >= ctx->len) {
        return;
    }
    
    ctx->dst[ctx->i] = value->v_str;    
    ctx->i++;
}

void optionEntry_collect_strings(optionEntry *opt, char const** dst, size_t len) {   
    collect_strings_context ctx;
    ctx.dst = dst;
    ctx.len = len;
    ctx.i = 0;
    optionEntry_collect_values_generic(opt, collect_strings, &ctx);
}

typedef struct{
    char * dst;
    size_t len;
    size_t i;
} collect_strings_to_string_context;

static void collect_strings_to_string(optionValue *value, void* ptr){
    collect_strings_to_string_context * const ctx = ptr;
    if (ctx->i == ctx->len) {
        return;
    }
    
    const size_t l = strlen(value->v_str);
    
    if ((l+1) + ctx->i >= ctx->len) {
        return;
    }
    
    memcpy(ctx->dst + ctx->i, value->v_str, l);
    ctx->i += l;
    ctx->dst[ctx->i] = ' ';
    (ctx->i)++;
};

void optionEntry_collect_strings_to_string(optionEntry *opt, char * const dst, size_t len) {
    memset(dst, 0x0, len);
    collect_strings_to_string_context ctx;
    ctx.dst = dst;
    ctx.len = len;
    ctx.i = 0;
    
    optionEntry_collect_values_generic(opt, collect_strings_to_string, &ctx);
    if (ctx.i != 0) {
        ctx.dst[ctx.i - 1] = 0x0;
    }
}


