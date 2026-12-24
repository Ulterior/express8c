/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
#ifndef __EXPRESS8C_SERIALIZE_INTS
#define __EXPRESS8C_SERIALIZE_INTS

#include <complex.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <unistd.h>
#include <math.h>

static inline int read_le_uint32(FILE * const f, uint32_t * const dst) {
    uint8_t data[sizeof(*dst)];
    if (1 != fread(data, sizeof(data), 1, f)){
        return 0;
    }
    /* from: https://gcc.gnu.org/onlinedocs/cpp/Common-Predefined-Macros.html */
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    swab(data, dst, sizeof(data));
#else 
    memcpy(dst, data, sizeof(data));
#endif
    return 1;
}

static inline int read_le_uint16(FILE * const f, uint16_t * const dst) {
    uint8_t data[sizeof(*dst)];
    if (1 != fread(data, sizeof(data), 1, f)){
        return 0;
    }
    /* from: https://gcc.gnu.org/onlinedocs/cpp/Common-Predefined-Macros.html */
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    swab(data, dst, sizeof(data));
#else 
    memcpy(dst, data, sizeof(data));
#endif
    return 1;
}

static inline int write_le_uint32(FILE * const f, uint32_t v) {
    uint8_t data[sizeof(v)];
    memcpy(data, &v, sizeof(v));
    /* from: https://gcc.gnu.org/onlinedocs/cpp/Common-Predefined-Macros.html */
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    swab(&v, data, sizeof(data))
#endif
    return fwrite(data, sizeof(data), 1, f);
}

static inline int write_le_int64(FILE * const f, int64_t v) {
    uint8_t data[sizeof(v)];
    memcpy(data, &v, sizeof(v));
    /* from: https://gcc.gnu.org/onlinedocs/cpp/Common-Predefined-Macros.html */
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    swab(&v, data, sizeof(data))
#endif
    return fwrite(data, sizeof(data), 1, f);
}

static inline int write_le_float_frexp(FILE * const f, float v) {
    int exp = 0;
    const float mantissa = frexp(v, &exp);
    
    if (1 != write_le_int64(f, (int64_t) exp)) {
        return 0;
    }
    
    int64_t mantissa_int = mantissa * INT64_MAX;
    if (1 != write_le_int64(f, (int64_t) mantissa_int)){
        return 0;
    }
    return 1;        
}

static inline int write_le_float_complex(FILE * const f, float _Complex v) {
    if (1 != write_le_float_frexp(f, crealf(v))) {
        return 0;
    }
    if (1 != write_le_float_frexp(f, cimagf(v))) {
        return 0;
    }
    return 1;
}

static inline int write_le_uint16(FILE * const f, uint16_t v) {
    uint8_t data[sizeof(v)];
    memcpy(data, &v, sizeof(v));
    /* from: https://gcc.gnu.org/onlinedocs/cpp/Common-Predefined-Macros.html */
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    swab(&v, data, sizeof(data))
#endif
    return fwrite(data, sizeof(data), 1, f);
}

static inline int write_le_int16(FILE * const f, int16_t v) {
    uint8_t data[sizeof(v)];
    memcpy(data, &v, sizeof(v));
    /* from: https://gcc.gnu.org/onlinedocs/cpp/Common-Predefined-Macros.html */
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    swab(&v, data, sizeof(data))
#endif
    return fwrite(data, sizeof(data), 1, f);
}

#endif
