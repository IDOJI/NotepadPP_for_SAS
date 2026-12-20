#ifndef SAS_OUTLINE_PARSER_H
#define SAS_OUTLINE_PARSER_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    SAS_OUTLINE_SECTION = 1,
    SAS_OUTLINE_SUBSECTION = 2
};

typedef struct SASOutlineEntry {
    int kind;
    int level;         /* 1..6; legacy section/subsection map to 1/2. */
    int hash_heading;  /* Explicit Markdown-like level in a SAS comment. */
    char *title;
    int line;          /* Zero-based line containing the title. */
    int start_line;    /* First line of the heading, including a banner border. */
    int parent_index;  /* Index of the nearest preceding shallower heading, or -1. */
    size_t hash_offset; /* Byte position of the first # for explicit hash headings. */
    size_t banner_start, banner_bottom; /* Border offsets for framed hash headings. */
} SASOutlineEntry;

typedef struct SASOutline {
    SASOutlineEntry *entries;
    size_t count;
} SASOutline;

typedef struct SASOutlineOptions {
    int section_min_equals;
    int subsection_min_stars;
} SASOutlineOptions;

/* Returns 1 on success. On failure, returns 0 and leaves out empty.
 * Input need not be NUL-terminated. Titles preserve the input encoding.
 * Free an earlier result before reusing the same output structure.
 */
int sas_outline_parse(const char *text, size_t length, SASOutline *out);
/* Section borders may use star/semicolon comments, one three-line *===*
 * statement comment ending in *===*;, or three separate block comments.
 * A *===* border or a stars-only statement comment followed by a terminated
 * single-star title forms a two-line level-2 heading, including its border.
 * Marker counts are minimums, and the two borders may differ in
 * length. Options are clamped to 3..30 equals and 2..30 stars respectively.
 * NULL options, including the legacy entry point above, use 3 and 2.
 */
int sas_outline_parse_with_options(const char *text, size_t length,
                                  const SASOutlineOptions *options,
                                  SASOutline *out);
void sas_outline_free(SASOutline *outline);
/* Shift all explicit hash headings wholly inside a selection by one level.
   1 = replacement owned by caller, 0 = no heading, -1 = invalid/allocation,
   -2 = one heading reaches a 1..6 boundary (the entire change is refused). */
int sas_outline_shift_levels(const char *text, size_t length, size_t start, size_t end,
                            int delta, char **replacement, size_t *replacement_length);

enum {
    SAS_OUTLINE_BEFORE = 0,
    SAS_OUTLINE_AFTER = 1,
    SAS_OUTLINE_INTO = 2,
    SAS_OUTLINE_UNDER = 3
};

/* Before/after retain heading levels and the existing append behavior for
   shallower targets. Into appends an explicit hash heading as a direct child
   and shifts its levels. Under moves a heading directly under a shallower
   target while retaining all heading levels.
   Returns 1 with an owned replacement for [start,end),
   or 0 for an invalid/no-op move. caret is the moved block's new byte start. */
int sas_outline_move(const char *text, size_t length, const SASOutlineOptions *options,
                     size_t from, size_t to, int placement, char **replacement,
                     size_t *start, size_t *end, size_t *caret);
/* Reuse a model parsed from exactly this unchanged text. Caller validates
   document identity and snapshot before using this synchronous fast path. */
int sas_outline_move_parsed(const char *text, size_t length, const SASOutline *parsed,
                     size_t from, size_t to, int placement, char **replacement,
                     size_t *start, size_t *end, size_t *caret);
int sas_outline_move_parsed_ex(const char *text, size_t length, const SASOutline *parsed,
                     size_t from, size_t to, int placement, int children, char **replacement,
                     size_t *start, size_t *end, size_t *caret);
/* Resolve an insertion index in the original outline, given valid indices and placement. */
size_t sas_outline_move_destination(const SASOutline *parsed, size_t from, size_t to, int placement);
/* Validate the hierarchy for an into move using only the parsed outline. */
int sas_outline_can_nest(const SASOutline *parsed, size_t from, size_t to, int children);
/* Shift one hash heading and optionally its descendants, preserving their relative levels.
   Moving between levels 1 and 2 adds or removes the selected title's banner.
   All affected headings must use hash syntax and remain within levels 1..6. */
int sas_outline_shift_section(const char *text, size_t length, const SASOutline *parsed,
                     size_t index, int delta, int children, char **replacement,
                     size_t *start, size_t *end);
/* Byte ranges from an unchanged parsed snapshot. title_only excludes syntax. */
int sas_outline_range(const char *text, size_t length, const SASOutline *parsed,
                     size_t index, int title_only, size_t *start, size_t *end);
/* Select from the current heading to the line before the next same-or-higher-level
   heading, or EOF. No source edits. Returns 0 before the first heading. */
int sas_outline_select_section(const char *text, size_t length, const SASOutlineOptions *options,
                              size_t caret, size_t *start, size_t *end);

enum { SAS_COMMENT_ERROR = 0, SAS_COMMENT_ADDED = 1, SAS_COMMENT_REMOVED = 2, SAS_COMMENT_FLATTENED = 3,
       SAS_COMMENT_CONTEXT = -1, SAS_COMMENT_NESTED = -2 };
/* Build replacement bytes for one selection. Caller owns *replacement.
   Complete inner block comments lose their delimiters before wrapping (FLATTENED).
   One complete outer comment is unwrapped. Literal/invalid delimiter pairs or
   selections cutting existing comments/data/quotes are refused. */
int sas_comment_toggle(const char *text, size_t length, size_t start, size_t end,
                       char **replacement, size_t *replacement_length);

#ifdef __cplusplus
}
#endif

#endif
