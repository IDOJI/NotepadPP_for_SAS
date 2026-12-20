#include "sas_outline_parser.h"
#include "sas_heading.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>

typedef struct Line {
    const char *text;
    size_t length;
    size_t next;
} Line;

typedef struct LexState {
    char quote;
    int block_comment;
    int statement_comment;
    int resume_statement_start;
    int statement_start;
    int data_terminator;
    int macro_quote_depth;
} LexState;

static Line read_line(const char *text, size_t length, size_t offset)
{
    Line line;
    size_t end = offset;
    while (end < length && text[end] != '\r' && text[end] != '\n')
        ++end;
    line.text = text + offset;
    line.length = end - offset;
    if (end < length && text[end] == '\r') {
        ++end;
        if (end < length && text[end] == '\n')
            ++end;
    } else if (end < length) {
        ++end;
    }
    line.next = end;
    return line;
}

static int block_body(Line line, const char **body, size_t *length)
{
    if (!sas_block_comment_body(&line.text, &line.length)) return 0;
    *body = line.text;
    *length = line.length;
    return 1;
}

static int block_separator(Line line, int minimum_equals)
{
    const char *p; size_t n, i;
    if (!block_body(line, &p, &n) || n < (size_t)minimum_equals) return 0;
    for (i = 0; i < n; ++i) if (p[i] != '=') return 0;
    return 1;
}

/* Four or more visible stars between slashes form a banner border. */
static int star_block_separator(Line line)
{
    const char *p; size_t n, i;
    if (!block_body(line, &p, &n) || n < 2) return 0;
    for (i = 0; i < n; ++i) if (p[i] != '*') return 0;
    return 1;
}

static int block_title(Line line, const char **title, size_t *length)
{
    const char *p; size_t n, i;
    if (!block_body(line, &p, &n)) return 0;
    for (i = 0; i < n; ++i) {
        if (!horizontal_space(p[i]) && p[i] != '*' && p[i] != '=' && p[i] != '-') {
            *title = p; *length = n; return 1;
        }
    }
    return 0;
}

/* A single block comment with star runs framing a nonempty title.
   Count delimiter stars too, matching what is visible in the source. */
static int framed_block_title(Line line, int minimum_stars, const char **title, size_t *length)
{
    const char *p; size_t n, left = 0, right = 0, i;
    int meaningful = 0;
    if (!block_body(line, &p, &n)) return 0;
    while (left < n && p[left] == '*') ++left;
    while (right < n - left && p[n - right - 1] == '*') ++right;
    if (left + 1 < (size_t)minimum_stars || right + 1 < (size_t)minimum_stars) return 0;
    p += left; n -= left + right; trim_horizontal(&p, &n);
    for (i = 0; i < n; ++i)
        if (!horizontal_space(p[i]) && p[i] != '*' && p[i] != '=' && p[i] != '-') meaningful = 1;
    if (!meaningful) return 0;
    *title = p; *length = n; return 1;
}

static int separator(Line line, int minimum_equals)
{
    const char *p = line.text;
    size_t n = line.length;
    size_t equals = 0;
    trim_horizontal(&p, &n);
    if (n < 5 || p[0] != '*')
        return 0;
    ++p;
    --n;
    while (n && horizontal_space(*p)) {
        ++p;
        --n;
    }
    while (equals < n && p[equals] == '=')
        ++equals;
    if (equals < (size_t)minimum_equals)
        return 0;
    p += equals;
    n -= equals;
    trim_horizontal(&p, &n);
    return n == 1 && *p == ';';
}

/* One statement comment spans *===*, a title line, and *===*;. */
static int statement_banner_border(Line line, int minimum_equals, int terminated)
{
    const char *p = line.text;
    size_t n = line.length, i;
    trim_horizontal(&p, &n);
    if (terminated) {
        if (!n || p[n - 1] != ';') return 0;
        --n;
        trim_horizontal(&p, &n);
    }
    if (n < 2 || p[0] != '*' || p[n - 1] != '*') return 0;
    ++p; n -= 2;
    trim_horizontal(&p, &n);
    if (n < (size_t)minimum_equals) return 0;
    for (i = 0; i < n; ++i) if (p[i] != '=') return 0;
    return 1;
}

static int star_statement_border(Line line, int minimum_stars)
{
    const char *p = line.text;
    size_t n = line.length, stars = 0;
    trim_horizontal(&p, &n);
    while (stars < n && p[stars] == '*') ++stars;
    if (stars < (size_t)minimum_stars) return 0;
    p += stars; n -= stars;
    trim_horizontal(&p, &n);
    return n == 1 && *p == ';';
}

static int extract_title(Line line, int subsection, int minimum_stars,
                         const char **title, size_t *length)
{
    const char *p = line.text;
    size_t n = line.length;
    size_t stars = 0;
    size_t i;
    int meaningful = 0;
    trim_horizontal(&p, &n);
    while (stars < n && p[stars] == '*')
        ++stars;
    if ((subsection && stars < (size_t)minimum_stars) ||
        (!subsection && stars != 1))
        return 0;
    p += stars;
    n -= stars;
    trim_horizontal(&p, &n);
    if (n && p[n - 1] == ';') {
        --n;
        trim_horizontal(&p, &n);
    }
    for (i = 0; i < n; ++i) {
        /* An interior semicolon ends the SAS comment before the line ends. */
        if (p[i] == ';')
            return 0;
        if (!horizontal_space(p[i]) && p[i] != '*' &&
            p[i] != '=' && p[i] != '-')
            meaningful = 1;
    }
    if (!meaningful)
        return 0;
    *title = p;
    *length = n;
    return 1;
}

/* A two-line heading ends on the single-star title, not a lower border. */
static int terminated_statement_title(Line line, const char **title, size_t *length)
{
    const char *p = line.text;
    size_t n = line.length;
    trim_horizontal(&p, &n);
    return n && p[n - 1] == ';' && extract_title(line, 0, 1, title, length);
}

static int append_entry(SASOutline *out, size_t *capacity,
                         int kind, const char *title, size_t title_length,
                         int line, int parent)
{
    SASOutlineEntry *resized;
    SASOutlineEntry *entry;
    char *copy;
    size_t next_capacity;
    if (out->count >= (size_t)INT_MAX || title_length == (size_t)-1)
        return 0;
    if (out->count == *capacity) {
        next_capacity = *capacity ? *capacity * 2 : 32;
        if (next_capacity < *capacity ||
            next_capacity > (size_t)-1 / sizeof(SASOutlineEntry))
            return 0;
        resized = (SASOutlineEntry *)realloc(out->entries,
                         next_capacity * sizeof(SASOutlineEntry));
        if (!resized)
            return 0;
        out->entries = resized;
        *capacity = next_capacity;
    }
    copy = (char *)malloc(title_length + 1);
    if (!copy)
        return 0;
    memcpy(copy, title, title_length);
    copy[title_length] = '\0';
    entry = &out->entries[out->count++];
    entry->kind = kind;
    entry->level = kind;
    entry->hash_heading = 0;
    entry->title = copy;
    entry->line = line;
    entry->start_line = line;
    entry->parent_index = parent;
    entry->hash_offset = 0;
    entry->banner_start = entry->banner_bottom = 0;
    return 1;
}

static int append_heading_title(SASOutline *out, size_t *capacity, const char *text,
                                const char *title, size_t n, size_t level, int line, int start_line)
{
    SASOutlineEntry *entry;
    const char *markers = title;
    if (level) {
        title += level; n -= level; trim_horizontal(&title, &n);
        if (!n) return 1; /* The user is still typing the title. */
    }
    if (!append_entry(out, capacity, level > 1 ? SAS_OUTLINE_SUBSECTION : SAS_OUTLINE_SECTION,
                      title, n, line, -1)) return 0;
    entry = &out->entries[out->count - 1];
    entry->start_line = start_line;
    if (level) {
        entry->hash_heading = 1;
        entry->level = (int)level;
        entry->hash_offset = (size_t)(markers - text);
    }
    return 1;
}

static int ascii_word_equal(const char *p, size_t n, const char *word)
{
    size_t i;
    if (strlen(word) != n)
        return 0;
    for (i = 0; i < n; ++i) {
        char c = p[i];
        if (c >= 'a' && c <= 'z')
            c = (char)(c - 'a' + 'A');
        if (c != word[i])
            return 0;
    }
    return 1;
}

/* Common standalone inline-data declarations. Complex macro-generated or
 * multiline DATALINES/CARDS declarations are intentionally not evaluated. */
static int data_declaration(Line line)
{
    const char *p = line.text;
    size_t n = line.length;
    trim_horizontal(&p, &n);
    if (!n || p[n - 1] != ';')
        return 0;
    --n;
    trim_horizontal(&p, &n);
    if (ascii_word_equal(p, n, "DATALINES") ||
        ascii_word_equal(p, n, "CARDS") ||
        ascii_word_equal(p, n, "PARMCARDS"))
        return 1;
    if (ascii_word_equal(p, n, "DATALINES4") ||
        ascii_word_equal(p, n, "CARDS4") ||
        ascii_word_equal(p, n, "PARMCARDS4"))
        return 4;
    return 0;
}

static int data_end(Line line, int terminator)
{
    const char *p = line.text;
    size_t n = line.length;
    size_t i;
    trim_horizontal(&p, &n);
    if (n != (size_t)terminator)
        return 0;
    for (i = 0; i < n; ++i) {
        if (p[i] != ';')
            return 0;
    }
    return 1;
}

/* Treat macro-quoted arguments as literal text, including percent-escaped
 * parentheses. This is lexical protection, not macro expansion. */
static size_t macro_quote_open(Line line, size_t i)
{
    size_t word = i + 1, end = word, open;
    while (end < line.length && ((line.text[end] >= 'a' && line.text[end] <= 'z') ||
           (line.text[end] >= 'A' && line.text[end] <= 'Z'))) ++end;
    if (!ascii_word_equal(line.text + word, end - word, "STR") &&
        !ascii_word_equal(line.text + word, end - word, "NRSTR") &&
        !ascii_word_equal(line.text + word, end - word, "QUOTE") &&
        !ascii_word_equal(line.text + word, end - word, "NRQUOTE") &&
        !ascii_word_equal(line.text + word, end - word, "BQUOTE") &&
        !ascii_word_equal(line.text + word, end - word, "NRBQUOTE") &&
        !ascii_word_equal(line.text + word, end - word, "SUPERQ")) return 0;
    open = end;
    while (open < line.length && horizontal_space(line.text[open])) ++open;
    return open < line.length && line.text[open] == '(' ? open - i + 1 : 0;
}

static size_t scan_step(Line line, size_t i, LexState *state)
{
    char c = line.text[i];
    char next = i + 1 < line.length ? line.text[i + 1] : '\0';
    size_t consumed;
    if (state->statement_comment) {
        if (c == ';') {
            state->statement_comment = 0;
            state->statement_start = state->resume_statement_start;
        }
    } else if (state->block_comment) {
        if (c == '*' && next == '/') { state->block_comment = 0; return 2; }
    } else if (state->macro_quote_depth) {
        if (c == '%' && (next == '(' || next == ')' || next == '\'' || next == '"')) return 2;
        if (c == '(') ++state->macro_quote_depth;
        else if (c == ')') --state->macro_quote_depth;
    } else if (state->quote) {
        if (c == state->quote) {
            if (next == state->quote) return 2;
            state->quote = '\0';
        }
    } else if (c == '/' && next == '*') {
        state->block_comment = 1; return 2;
    } else if (c == '*' && next == '/') {
        /* Recover from an unmatched block terminator without treating its
         * star as a statement comment that swallows the next heading.
         * Preserve statement state; this does not repair the SAS source. */
        return 2;
    } else if (c == '%' && next == '*') {
        state->statement_comment = 1;
        state->resume_statement_start = state->statement_start; return 2;
    } else if (c == '%' && (consumed = macro_quote_open(line, i)) != 0) {
        state->macro_quote_depth = 1; state->statement_start = 0; return consumed;
    } else if (c == '*' && state->statement_start) {
        state->statement_comment = 1; state->resume_statement_start = 1;
    } else if (c == '\'' || c == '"') {
        state->quote = c; state->statement_start = 0;
    } else if (c == ';') {
        state->statement_start = 1;
    } else if (!horizontal_space(c)) {
        state->statement_start = 0;
    }
    return 1;
}

static void scan_line(Line line, LexState *state)
{
    size_t i = 0;
    while (i < line.length) i += scan_step(line, i, state);
}

static void lex_state_at(const char *text, size_t position, LexState *state)
{
    size_t offset = 0;
    memset(state, 0, sizeof(*state));
    state->statement_start = 1;
    if (position >= 3 && (unsigned char)text[0] == 0xef &&
        (unsigned char)text[1] == 0xbb && (unsigned char)text[2] == 0xbf) offset = 3;
    while (offset < position) {
        Line line = read_line(text, position, offset);
        if (state->data_terminator) {
            if (data_end(line, state->data_terminator)) {
                state->data_terminator = 0; state->statement_start = 1;
            }
        } else if (!state->quote && !state->macro_quote_depth && !state->block_comment && !state->statement_comment &&
                   state->statement_start && data_declaration(line)) {
            state->data_terminator = data_declaration(line);
        } else scan_line(line, state);
        offset = line.next;
    }
}

static int comment_space(char c)
{
    return horizontal_space(c) || c == '\r' || c == '\n';
}

int sas_comment_toggle(const char *text, size_t length, size_t start, size_t end,
                       char **replacement, size_t *replacement_length)
{
    size_t left = start, right = end, i, offset, out_length;
    int remove = 0, flattened = 0;
    LexState state;
    char *out;
    if (!replacement || !replacement_length) return SAS_COMMENT_ERROR;
    *replacement = NULL; *replacement_length = 0;
    if (!text || start >= end || end > length || end - start > (size_t)-1 - 5 ||
        memchr(text + start, 0, end - start)) return SAS_COMMENT_ERROR;
    lex_state_at(text, start, &state);
    if (state.quote || state.macro_quote_depth || state.block_comment || state.statement_comment || state.data_terminator)
        return SAS_COMMENT_CONTEXT;
    /* Do not split an existing two-byte comment delimiter at either edge. */
    if ((start && ((text[start - 1] == '/' && text[start] == '*') ||
                   (text[start - 1] == '*' && text[start] == '/'))) ||
        (end < length && ((text[end - 1] == '/' && text[end] == '*') ||
                          (text[end - 1] == '*' && text[end] == '/')))) return SAS_COMMENT_CONTEXT;
    while (left < right && comment_space(text[left])) ++left;
    while (right > left && comment_space(text[right - 1])) --right;
    /* Unwrap only one complete outer comment, not several separate comments. */
    if (right - left >= 4 && text[left] == '/' && text[left + 1] == '*') {
        for (i = left + 2; i + 1 < right; ++i) {
            if (text[i] == '/' && text[i + 1] == '*') return SAS_COMMENT_NESTED;
            if (text[i] == '*' && text[i + 1] == '/') { remove = i == right - 2; break; }
        }
    }
    out_length = remove ? end - start - 4 : end - start + 4;
    out = (char *)malloc(out_length + 1);
    if (!out) return SAS_COMMENT_ERROR;
    if (remove) {
        memcpy(out, text + start, left - start);
        memcpy(out + left - start, text + left + 2, right - left - 4);
        memcpy(out + right - start - 4, text + right, end - right);
    } else {
        memcpy(out, "/*", 2);
        out_length = 2;
        offset = start;
        while (offset < end) {
            Line line = read_line(text, end, offset);
            int inline_data = state.data_terminator;
            int declaration = !inline_data && !state.quote && !state.macro_quote_depth && !state.block_comment &&
                !state.statement_comment && state.statement_start ? data_declaration(line) : 0;
            i = 0;
            while (i < line.length) {
                char c = line.text[i], next = i + 1 < line.length ? line.text[i + 1] : '\0';
                int open = c == '/' && next == '*', close = c == '*' && next == '/';
                size_t step;
                if (open || close) {
                    /* Literal delimiter text must never be mistaken for a
                     * comment or copied into the new outer comment. */
                    if (inline_data || state.quote || state.macro_quote_depth || state.statement_comment ||
                        (open && state.block_comment) || (close && !state.block_comment)) {
                        free(out); return SAS_COMMENT_NESTED;
                    }
                    state.block_comment = open;
                    if (close) flattened = 1;
                    i += 2;
                } else {
                    step = inline_data ? 1 : scan_step(line, i, &state);
                    memcpy(out + out_length, line.text + i, step);
                    out_length += step; i += step;
                }
            }
            memcpy(out + out_length, text + offset + line.length, line.next - offset - line.length);
            out_length += line.next - offset - line.length;
            if (inline_data && data_end(line, inline_data)) {
                state.data_terminator = 0; state.statement_start = 1;
            } else if (declaration) state.data_terminator = declaration;
            offset = line.next;
        }
        if (state.block_comment) { free(out); return SAS_COMMENT_CONTEXT; }
        /* Removing adjacent markers can join two surviving bytes into a new
         * delimiter; do not emit a broken block comment in that case. */
        for (i = 2; i + 1 < out_length; ++i) {
            if ((out[i] == '/' && out[i + 1] == '*') || (out[i] == '*' && out[i + 1] == '/')) {
                free(out); return SAS_COMMENT_NESTED;
            }
        }
        memcpy(out + out_length, "*/", 2); out_length += 2;
    }
    out[out_length] = 0;
    *replacement = out; *replacement_length = out_length;
    return remove ? SAS_COMMENT_REMOVED : flattened ? SAS_COMMENT_FLATTENED : SAS_COMMENT_ADDED;
}

void sas_outline_free(SASOutline *outline)
{
    size_t i;
    if (!outline)
        return;
    for (i = 0; i < outline->count; ++i)
        free(outline->entries[i].title);
    free(outline->entries);
    outline->entries = NULL;
    outline->count = 0;
}

static int clamp_minimum(int value, int lower_bound)
{
    if (value < lower_bound)
        return lower_bound;
    return value > 30 ? 30 : value;
}

int sas_outline_parse(const char *text, size_t length, SASOutline *out)
{
    return sas_outline_parse_with_options(text, length, NULL, out);
}

int sas_outline_parse_with_options(const char *text, size_t length,
                                  const SASOutlineOptions *options,
                                  SASOutline *out)
{
    size_t offset = 0;
    size_t capacity = 0;
    int line_number = 0;
    int section_index = -1;
    int minimum_equals = options ?
        clamp_minimum(options->section_min_equals, 3) : 3;
    int minimum_stars = options ?
        clamp_minimum(options->subsection_min_stars, 2) : 2;
    LexState state;
    if (!out)
        return 0;
    out->entries = NULL;
    out->count = 0;
    if (!text)
        return length == 0;
    memset(&state, 0, sizeof(state));
    state.statement_start = 1;
    /* A BOM belongs to the encoding, rather than the first SAS statement. */
    if (length >= 3 && (unsigned char)text[0] == 0xef &&
        (unsigned char)text[1] == 0xbb && (unsigned char)text[2] == 0xbf)
        offset = 3;
    while (offset < length) {
        Line current = read_line(text, length, offset);
        const char *title;
        size_t title_length;
        if (state.data_terminator) {
            if (data_end(current, state.data_terminator)) {
                state.data_terminator = 0;
                state.statement_start = 1;
            }
        } else if (!state.quote && !state.macro_quote_depth && !state.block_comment &&
                   !state.statement_comment) {
            int block_style = block_separator(current, minimum_equals);
            if (state.statement_start && statement_banner_border(current, minimum_equals, 0) && current.next < length) {
                Line middle = read_line(text, length, current.next);
                if (middle.next < length && !memchr(middle.text, ';', middle.length) &&
                    extract_title(middle, 0, minimum_stars, &title, &title_length)) {
                    Line bottom = read_line(text, length, middle.next);
                    if (statement_banner_border(bottom, minimum_equals, 1)) {
                        if (line_number > INT_MAX - 3 ||
                            !append_entry(out, &capacity, SAS_OUTLINE_SECTION,
                                          title, title_length, line_number + 1, -1)) goto failure;
                        section_index = (int)out->count - 1;
                        out->entries[section_index].start_line = line_number;
                        offset = bottom.next; line_number += 3;
                        continue;
                    }
                }
            }
            if (state.statement_start && current.next < length &&
                (statement_banner_border(current, minimum_equals, 0) || star_statement_border(current, minimum_stars))) {
                Line middle = read_line(text, length, current.next);
                if (terminated_statement_title(middle, &title, &title_length)) {
                    if (line_number > INT_MAX - 2 ||
                        !append_entry(out, &capacity, SAS_OUTLINE_SUBSECTION,
                                      title, title_length, line_number + 1, section_index)) goto failure;
                    out->entries[out->count - 1].start_line = line_number;
                    offset = middle.next; line_number += 2;
                    continue;
                }
            }
            if (star_block_separator(current) && current.next < length) {
                Line middle = read_line(text, length, current.next);
                if (middle.next < length && framed_block_title(middle, 1, &title, &title_length)) {
                    Line bottom = read_line(text, length, middle.next);
                    if (star_block_separator(bottom)) {
                        if (line_number > INT_MAX - 3 ||
                            !append_entry(out, &capacity, SAS_OUTLINE_SECTION,
                                          title, title_length, line_number + 1, -1)) goto failure;
                        section_index = (int)out->count - 1;
                        out->entries[section_index].start_line = line_number;
                        offset = bottom.next; line_number += 3;
                        continue;
                    }
                }
            }
            if ((block_style || (state.statement_start && separator(current, minimum_equals))) && current.next < length) {
                Line middle = read_line(text, length, current.next);
                if (middle.next < length &&
                    (block_style ? block_title(middle, &title, &title_length) :
                        extract_title(middle, 0, minimum_stars, &title, &title_length))) {
                    Line bottom = read_line(text, length, middle.next);
                    int banner_lines = 3;
                    /* Additional independently closed comment lines describe
                     * the first title. Stop at code, malformed comments, or
                     * a real blank line; never scan across executable text. */
                    if (block_style) {
                        const char *body; size_t body_length;
                        while (!block_separator(bottom, minimum_equals) &&
                               block_body(bottom, &body, &body_length) && bottom.next < length) {
                            if (banner_lines == INT_MAX) goto failure;
                            ++banner_lines;
                            bottom = read_line(text, length, bottom.next);
                        }
                    }
                    if (block_style ? block_separator(bottom, minimum_equals) : separator(bottom, minimum_equals)) {
                        size_t level = block_style ? sas_hash_level(title, title_length) : 0;
                        size_t first_entry = out->count;
                        if (line_number > INT_MAX - banner_lines ||
                            !append_heading_title(out, &capacity, text, title, title_length,
                                                  level, line_number + 1, line_number))
                            goto failure;
                        if (level && out->count > first_entry) {
                            SASOutlineEntry *entry = &out->entries[first_entry];
                            entry->banner_start = offset;
                            entry->banner_bottom = (size_t)(bottom.text - text);
                        }
                        if (!level) section_index = (int)out->count - 1;
                        offset = bottom.next;
                        line_number += banner_lines;
                        /* A block banner is comment whitespace. Preserve the
                           preceding statement state when skipping its lines. */
                        continue;
                    }
                }
            }
            {
                const char *body; size_t n, level;
                if (block_body(current, &body, &n) && (level = sas_hash_level(body, n)) != 0) {
                    if (!append_heading_title(out, &capacity, text, body, n, level,
                                              line_number, line_number)) goto failure;
                    scan_line(current, &state);
                    goto next_line;
                }
            }
            if (framed_block_title(current, minimum_stars, &title, &title_length)) {
                if (!append_entry(out, &capacity, SAS_OUTLINE_SECTION, title, title_length,
                                  line_number, -1)) goto failure;
                section_index = (int)out->count - 1;
            } else if (state.statement_start && extract_title(current, 1, minimum_stars,
                              &title, &title_length) &&
                !append_entry(out, &capacity, SAS_OUTLINE_SUBSECTION,
                              title, title_length, line_number, section_index))
                goto failure;
            state.data_terminator = state.statement_start ? data_declaration(current) : 0;
            if (!state.data_terminator)
                scan_line(current, &state);
        } else {
            scan_line(current, &state);
        }
next_line:
        offset = current.next;
        if (line_number == INT_MAX)
            goto failure;
        ++line_number;
    }
    {
        int parents[7] = {-1,-1,-1,-1,-1,-1,-1}; size_t i;
        for (i = 0; i < out->count; ++i) {
            int level = out->entries[i].level, parent = level - 1, j;
            while (parent > 0 && parents[parent] < 0) --parent;
            out->entries[i].parent_index = parent ? parents[parent] : -1;
            parents[level] = (int)i;
            for (j = level + 1; j <= 6; ++j) parents[j] = -1;
        }
    }
    return 1;

failure:
    sas_outline_free(out);
    return 0;
}

static size_t move_span_end(const SASOutline *model, size_t index)
{
    size_t next = index + 1;
    while (next < model->count && model->entries[next].level > model->entries[index].level) ++next;
    return next;
}

size_t sas_outline_move_destination(const SASOutline *model, size_t from, size_t to, int placement)
{
    const SASOutlineEntry *entries = model->entries;
    if (placement == SAS_OUTLINE_UNDER) {
        size_t child = to + 1;
        /* Stop before a shallower child. Moving after it would make that
           child the moved heading's parent, even with unchanged hashes. */
        while (child < model->count && entries[child].parent_index == (int)to &&
               entries[child].level >= entries[from].level)
            child = move_span_end(model, child);
        return child;
    }
    return placement == SAS_OUTLINE_BEFORE && entries[from].level <= entries[to].level ?
        to : move_span_end(model, to);
}

static int can_shift_entries(const SASOutlineEntry *first, const SASOutlineEntry *last, int delta)
{
    for (; first != last; ++first)
        if (!first->hash_heading || first->level + delta < 1 || first->level + delta > 6)
            return 0;
    return 1;
}

int sas_outline_can_nest(const SASOutline *parsed, size_t from, size_t to, int children)
{
    const SASOutlineEntry *entries;
    int ancestor, delta;
    if (!parsed || from >= parsed->count || to >= parsed->count || from == to)
        return 0;
    entries = parsed->entries;
    if (!entries[from].hash_heading || entries[to].level >= 6) return 0;
    for (ancestor = entries[to].parent_index; ancestor >= 0; ancestor = entries[ancestor].parent_index)
        if ((size_t)ancestor == from) return 0;
    delta = entries[to].level + 1 - entries[from].level;
    return !delta || can_shift_entries(entries + from,
        entries + (children ? move_span_end(parsed, from) : from + 1), delta);
}

/* Copy the range, replacing only the complete hash runs inside it. */
static void copy_shifted_hashes(char *out, const char *text, size_t start, size_t end,
                                const SASOutlineEntry *first, const SASOutlineEntry *last, int delta)
{
    for (; first != last; ++first) {
        size_t position = first->hash_offset, old_level = (size_t)first->level;
        size_t new_level = (size_t)(first->level + delta);
        if (!first->hash_heading || position < start || position > end || old_level > end - position)
            continue;
        memcpy(out, text + start, position - start);
        out += position - start;
        memset(out, '#', new_level);
        out += new_level;
        start = position + old_level;
    }
    memcpy(out, text + start, end - start);
}

int sas_outline_move(const char *text, size_t length, const SASOutlineOptions *options,
                     size_t from, size_t to, int placement, char **replacement,
                     size_t *start, size_t *end, size_t *caret)
{
    SASOutline model = {0};
    int result;
    if (!replacement) return 0;
    *replacement = NULL;
    if (!sas_outline_parse_with_options(text, length, options, &model)) return 0;
    result = sas_outline_move_parsed(text,length,&model,from,to,placement,replacement,start,end,caret);
    sas_outline_free(&model); return result;
}

int sas_outline_move_parsed(const char *text, size_t length, const SASOutline *parsed,
                     size_t from, size_t to, int placement, char **replacement,
                     size_t *start, size_t *end, size_t *caret)
{
    return sas_outline_move_parsed_ex(text,length,parsed,from,to,placement,1,replacement,start,end,caret);
}

int sas_outline_move_parsed_ex(const char *text, size_t length, const SASOutline *parsed,
                     size_t from, size_t to, int placement, int children, char **replacement,
                     size_t *start, size_t *end, size_t *caret)
{
    SASOutline model;
    size_t *positions = NULL, offset = 0, i = 0, s, e, dest, extra = 0;
    size_t moved_length, other_start, other_length, moved_offset, other_offset, first_end;
    int line = 0, found_eol = 0, delta = 0, moved_first;
    char *out = NULL;
    size_t span_end;
    const char *eol = "\n";
    size_t eol_length = 1;
    if (!replacement || !start || !end || !caret) return 0;
    *replacement = NULL;
    if (!text || !parsed || length > (size_t)-1 - 3 || memchr(text, 0, length)) return 0;
    model = *parsed;
    if (placement < SAS_OUTLINE_BEFORE || placement > SAS_OUTLINE_UNDER ||
        from >= model.count || to >= model.count || from == to ||
        (!model.entries[from].hash_heading && model.entries[from].kind == SAS_OUTLINE_SECTION &&
         model.entries[to].kind != SAS_OUTLINE_SECTION)) goto done;
    if (placement == SAS_OUTLINE_INTO) {
        if (!sas_outline_can_nest(parsed, from, to, children)) goto done;
        delta = model.entries[to].level + 1 - model.entries[from].level;
    } else if (placement == SAS_OUTLINE_UNDER && model.entries[to].level >= model.entries[from].level) {
        goto done;
    }
    span_end = children ? move_span_end(&model, from) : from + 1;
    if (to > from && to < span_end) goto done;
    positions = (size_t *)malloc((model.count + 1) * sizeof(size_t));
    if (!positions) goto done;
    if (length >= 3 && (unsigned char)text[0] == 0xef &&
        (unsigned char)text[1] == 0xbb && (unsigned char)text[2] == 0xbf) offset = 3;
    while (offset < length) {
        Line current = read_line(text, length, offset);
        while (i < model.count && model.entries[i].start_line == line) positions[i++] = offset;
        if (current.next > offset + current.length && !found_eol) {
            eol = text + offset + current.length;
            eol_length = current.next - offset - current.length;
            found_eol = 1;
        }
        offset = current.next; ++line;
    }
    if (i != model.count) goto done;
    positions[model.count] = length;
    s = positions[from]; e = positions[span_end];
    dest = positions[sas_outline_move_destination(&model, from, to, placement)];
    if ((dest > s && dest < e) || (!delta && (dest == s || dest == e))) goto done;
    moved_length = e - s;
    if (delta > 0) {
        if (span_end - from > ((size_t)-1 - length - 3) / (size_t)delta) goto done;
        moved_length += (span_end - from) * (size_t)delta;
    } else if (delta < 0) {
        moved_length -= (span_end - from) * (size_t)-delta;
    }
    moved_first = dest <= s;
    other_start = moved_first ? dest : e;
    other_length = moved_first ? s - dest : dest - e;
    first_end = moved_first ? e : dest;
    /* A final block without EOL needs a separator when moved before text. */
    if (other_length && text[first_end - 1] != '\n' && text[first_end - 1] != '\r') extra = eol_length;
    moved_offset = moved_first ? 0 : other_length + extra;
    other_offset = moved_first ? moved_length + extra : 0;
    out = (char *)malloc(moved_length + other_length + extra + 1);
    if (!out) goto done;
    if (delta)
        copy_shifted_hashes(out + moved_offset, text, s, e, model.entries + from, model.entries + span_end, delta);
    else
        memcpy(out + moved_offset, text + s, moved_length);
    memcpy(out + other_offset, text + other_start, other_length);
    if (extra) memcpy(out + (moved_first ? moved_length : other_length), eol, extra);
    out[moved_length + other_length + extra] = 0;
    *start = moved_first ? dest : s;
    *end = moved_first ? e : dest;
    *caret = *start + moved_offset;
    *replacement = out;
done:
    free(positions);
    return out != NULL;
}

int sas_outline_range(const char *text, size_t length, const SASOutline *parsed,
                     size_t index, int title_only, size_t *start, size_t *end)
{
    size_t offset=0, next; int line=0, first, last;
    if (!text || !parsed || index>=parsed->count || !start || !end) return 0;
    first=title_only ? parsed->entries[index].line : parsed->entries[index].start_line;
    next=move_span_end(parsed,index);
    last=next<parsed->count ? parsed->entries[next].start_line : INT_MAX;
    if(length>=3 && (unsigned char)text[0]==0xef && (unsigned char)text[1]==0xbb && (unsigned char)text[2]==0xbf) offset=3;
    *start=*end=length;
    while(offset<length) {
        Line current=read_line(text,length,offset);
        if(line==first) {
            *start=offset;
            if(title_only) {
                const char *p=NULL; size_t n=0;
                if(parsed->entries[index].hash_heading) {
                    if(!block_body(current,&p,&n) || n<(size_t)parsed->entries[index].level) return 0;
                    p+=parsed->entries[index].level; n-=parsed->entries[index].level; trim_horizontal(&p,&n);
                } else {
                    if(!framed_block_title(current,1,&p,&n) || n!=strlen(parsed->entries[index].title) || memcmp(p,parsed->entries[index].title,n)) {
                        if(!block_title(current,&p,&n) && !extract_title(current,parsed->entries[index].kind==SAS_OUTLINE_SUBSECTION,1,&p,&n)) return 0;
                    }
                }
                if(n!=strlen(parsed->entries[index].title) || memcmp(p,parsed->entries[index].title,n)) return 0;
                *start=(size_t)(p-text); *end=*start+n; return 1;
            }
        }
        if(!title_only && line==last) { *end=offset; break; }
        offset=current.next; ++line;
    }
    return *start<*end;
}

int sas_outline_select_section(const char *text, size_t length, const SASOutlineOptions *options,
                              size_t caret, size_t *start, size_t *end)
{
    SASOutline model={0}; size_t offset=0, index=0, next; int line=0, caret_line=0, found=0;
    if(!text || caret>length || !start || !end || !sas_outline_parse_with_options(text,length,options,&model)) return 0;
    while(offset<caret) {
        Line row=read_line(text,length,offset);
        if(row.next>caret || row.next==offset) break;
        if(row.next>offset+row.length) ++caret_line;
        offset=row.next;
    }
    for(next=0;next<model.count && model.entries[next].start_line<=caret_line;++next) {index=next;found=1;}
    if(!found) {sas_outline_free(&model);return 0;}
    for(next=index+1;next<model.count && model.entries[next].level>model.entries[index].level;++next) {}
    *start=*end=length; offset=0;
    if(length>=3 && (unsigned char)text[0]==0xef && (unsigned char)text[1]==0xbb && (unsigned char)text[2]==0xbf) offset=3;
    while(offset<length) {
        Line row=read_line(text,length,offset);
        if(line==model.entries[index].start_line) *start=offset;
        if(next<model.count && line==model.entries[next].start_line) {
            *end=offset;
            /* Leave the caret on the previous line, not on the next title. */
            if(*end>*start && text[*end-1]=='\n') --*end;
            if(*end>*start && text[*end-1]=='\r') --*end;
            break;
        }
        offset=row.next; ++line;
    }
    sas_outline_free(&model); return *start<*end;
}

static int shift_hash_range(const char *text, size_t start, size_t end,
                            const SASOutlineEntry *first, const SASOutlineEntry *last,
                            int delta, char **replacement, size_t *replacement_length)
{
    const SASOutlineEntry *entry;
    size_t count = 0, used = end - start;
    char *out;
    for (entry = first; entry != last; ++entry) {
        if (!entry->hash_heading || entry->hash_offset < start || entry->hash_offset >= end ||
            (size_t)entry->level > end - entry->hash_offset)
            continue;
        if (entry->level + delta < 1 || entry->level + delta > 6) return -2;
        ++count;
    }
    if (!count) return 0;
    if (used > (size_t)-1 - count - 1) return -1;
    used = delta > 0 ? used + count : used - count;
    out = (char *)malloc(used + 1);
    if (!out) return -1;
    copy_shifted_hashes(out, text, start, end, first, last, delta);
    out[used] = 0;
    *replacement = out;
    *replacement_length = used;
    return 1;
}

static char *write_bytes(char *out, const char *text, size_t length)
{
    memcpy(out, text, length);
    return out + length;
}

/* Color markers are separate words at either edge of a title. */
static void trim_title_markers(const char **title, size_t *length)
{
    while (*length) {
        size_t marker = 0;
        while (marker < *length && (*title)[marker] == '@') ++marker;
        if (!marker || (marker < *length && !horizontal_space((*title)[marker]))) break;
        *title += marker;
        *length -= marker;
        trim_horizontal(title, length);
    }
    while (*length) {
        size_t marker = *length;
        while (marker && (*title)[marker - 1] == '@') --marker;
        if (marker == *length || (marker && !horizontal_space((*title)[marker - 1]))) break;
        *length = marker;
        trim_horizontal(title, length);
    }
}

static int shift_top_level(const char *text, size_t length, const SASOutlineEntry *first,
                           const SASOutlineEntry *last, int delta, char **replacement,
                           size_t *start, size_t *end)
{
    static const char border[] = SAS_HEADING_BORDER;
    static const char top_prefix[] = "/* # @@@@ ";
    static const char child_prefix[] = "/* ## ";
    static const char close[] = " */";
    const size_t padding = 2 * sizeof(border) + sizeof(top_prefix) + sizeof(close) + 6;
    const int promote = delta < 0;
    size_t row_start = first->hash_offset, indent = 0;
    const char *title = first->title;
    size_t title_length = strlen(title);
    size_t count = (size_t)(last - first - 1);
    char *out, *result;
    if (row_start >= length || length > ((size_t)-1 - padding) / 4) return 0;
    while (row_start && text[row_start - 1] != '\r' && text[row_start - 1] != '\n') --row_start;
    if (!row_start && length >= 3 && !memcmp(text, "\xef\xbb\xbf", 3)) row_start = 3;
    Line heading = read_line(text, length, row_start);
    Line tail = first->banner_bottom ? read_line(text, length, first->banner_bottom) : heading;
    size_t notes_length = first->banner_bottom ? first->banner_bottom - heading.next : 0;
    size_t tail_eol = tail.next - (size_t)(tail.text - text) - tail.length;
    const char *newline = heading.text + heading.length;
    size_t newline_length = heading.next - row_start - heading.length;
    if (!newline_length) {
        newline = "\n";
        newline_length = 1;
        if (row_start && (text[row_start - 1] == '\r' || text[row_start - 1] == '\n')) {
            newline = text + row_start - 1;
            if (row_start >= 2 && newline[0] == '\n' && newline[-1] == '\r') {
                --newline;
                ++newline_length;
            }
        }
    }
    while (indent < heading.length && horizontal_space(heading.text[indent])) ++indent;
    trim_title_markers(&title, &title_length);
    if (!title_length) return 0;
    *start = first->banner_bottom ? first->banner_start : row_start;
    *end = count ? (last - 1)->hash_offset + (size_t)(last - 1)->level : tail.next;
    if (*end < tail.next || *end > length) return 0;
    result = malloc(*end - *start + 2 * indent + count + padding);
    if (!result) return 0;
    out = result;
    if (promote) {
        out = write_bytes(out, heading.text, indent);
        out = write_bytes(out, border, sizeof(border) - 1);
        out = write_bytes(out, newline, newline_length);
    }
    out = write_bytes(out, heading.text, indent);
    out = write_bytes(out, promote ? top_prefix : child_prefix,
                      promote ? sizeof(top_prefix) - 1 : sizeof(child_prefix) - 1);
    out = write_bytes(out, title, title_length);
    out = write_bytes(out, close, sizeof(close) - 1);
    if (promote) {
        out = write_bytes(out, newline, newline_length);
        out = write_bytes(out, heading.text, indent);
        out = write_bytes(out, border, sizeof(border) - 1);
    }
    if (notes_length) {
        /* Keep the comments that were between the title and the lower border. */
        out = write_bytes(out, newline, newline_length);
        out = write_bytes(out, text + heading.next, notes_length);
        if (!tail_eol) {
            if (out[-1] == '\n') --out;
            if (out[-1] == '\r') --out;
        }
    } else {
        out = write_bytes(out, tail.text + tail.length, tail_eol);
    }
    copy_shifted_hashes(out, text, tail.next, *end, first + 1, last, delta);
    out += *end - tail.next;
    out = promote ? out - count : out + count;
    *out = 0;
    *replacement = result;
    return 1;
}

int sas_outline_shift_section(const char *text, size_t length, const SASOutline *parsed,
                     size_t index, int delta, int children, char **replacement,
                     size_t *start, size_t *end)
{
    const SASOutlineEntry *first, *last;
    size_t replacement_length;
    if (!replacement || !start || !end) return 0;
    *replacement = NULL;
    if (!text || !parsed || index >= parsed->count || (delta != 1 && delta != -1) ||
        memchr(text, 0, length))
        return 0;
    first = parsed->entries + index;
    last = parsed->entries + (children ? move_span_end(parsed, index) : index + 1);
    if (!can_shift_entries(first, last, delta)) return 0;
    if (first->level == 1 || first->level + delta == 1)
        return shift_top_level(text, length, first, last, delta, replacement, start, end);
    *start = first->hash_offset;
    *end = (last - 1)->hash_offset + (size_t)(last - 1)->level;
    return shift_hash_range(text, *start, *end, first, last, delta, replacement, &replacement_length) == 1;
}

int sas_outline_shift_levels(const char *text, size_t length, size_t start, size_t end,
                            int delta, char **replacement, size_t *replacement_length)
{
    SASOutline model = {0};
    int result = 0;
    if (!replacement || !replacement_length) return -1;
    *replacement = NULL; *replacement_length = 0;
    if (!text || start >= end || end > length || (delta != 1 && delta != -1) ||
        memchr(text, 0, length) || !sas_outline_parse(text, length, &model)) return -1;
    if (model.count)
        result = shift_hash_range(text, start, end, model.entries, model.entries + model.count,
                                  delta, replacement, replacement_length);
    sas_outline_free(&model);
    return result;
}
