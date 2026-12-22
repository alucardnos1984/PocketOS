#pragma once
#include <stddef.h>
#include "aos_dynapp.h"

typedef struct {
    const char          *name;
    const unsigned char *data;
    size_t               len;
    aos_compat_t         want;
} compat_case_t;

extern const compat_case_t compat_cases[];
extern const unsigned      compat_case_count;
