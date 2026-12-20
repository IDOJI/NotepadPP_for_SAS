#ifndef SAS_HEADING_H
#define SAS_HEADING_H

#include <stddef.h>

#define SAS_HEADING_BORDER "/* ========================================================================================== */"

static inline int horizontal_space(char c)
{
    return c == ' ' || c == '\t' || c == '\v' || c == '\f';
}

static inline void trim_horizontal(const char **text, size_t *length)
{
    while (*length && horizontal_space(**text)) {
        ++*text;
        --*length;
    }
    while (*length && horizontal_space((*text)[*length - 1]))
        --*length;
}

/* One independently closed block comment occupying the whole line. */
static inline int sas_block_comment_body(const char **body, size_t *length)
{
    trim_horizontal(body, length);
    const char *p = *body;
    size_t n = *length;
    if (n < 4 || p[0] != '/' || p[1] != '*' || p[n - 2] != '*' || p[n - 1] != '/') return 0;
    for (size_t i = 2; i + 1 < n; ++i) {
        if (p[i] == '/' && p[i + 1] == '*') return 0;
        if (p[i] == '*' && p[i + 1] == '/' && i != n - 2) return 0;
    }
    *body += 2;
    *length -= 4;
    trim_horizontal(body, length);
    return 1;
}

static inline size_t sas_hash_level(const char *body, size_t n)
{
    size_t level = 0;
    while (level < n && body[level] == '#') ++level;
    return level <= 6 && (level == n || horizontal_space(body[level])) ? level : 0;
}

#endif
