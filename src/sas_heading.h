#ifndef SAS_HEADING_H
#define SAS_HEADING_H

#include <stddef.h>

#define SAS_HEADING_BORDER "/* ========================================================================================== */"
#define SAS_MIN_BANNER_EQUALS 3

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

/* The upper *===* border leaves the statement comment open for the title. */
static inline int sas_statement_banner_border(const char *p, size_t n, size_t minimum_equals, int terminated)
{
    trim_horizontal(&p, &n);
    if (terminated) {
        if (!n || p[n - 1] != ';') return 0;
        --n;
        trim_horizontal(&p, &n);
    }
    if (n < 2 || p[0] != '*' || p[n - 1] != '*') return 0;
    ++p;
    n -= 2;
    trim_horizontal(&p, &n);
    if (n < minimum_equals) return 0;
    for (size_t i = 0; i < n; ++i) if (p[i] != '=') return 0;
    return 1;
}

static inline int sas_statement_comment_title(const char **title, size_t *length, int single_star,
                                               size_t minimum_stars, int allow_terminator)
{
    const char *p = *title;
    size_t n = *length, stars = 0;
    int meaningful = 0;
    trim_horizontal(&p, &n);
    while (stars < n && p[stars] == '*') ++stars;
    if (single_star ? stars != 1 : stars < minimum_stars) return 0;
    p += stars;
    n -= stars;
    trim_horizontal(&p, &n);
    if (allow_terminator && n && p[n - 1] == ';') {
        --n;
        trim_horizontal(&p, &n);
    }
    for (size_t i = 0; i < n; ++i) {
        if (p[i] == ';') return 0;
        if (!horizontal_space(p[i]) && p[i] != '*' && p[i] != '=' && p[i] != '-') meaningful = 1;
    }
    if (!meaningful) return 0;
    *title = p;
    *length = n;
    return 1;
}

#endif
