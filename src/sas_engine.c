#include "sas_engine.h"
#include "sas_heading.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <ctype.h>

static int grow(void **p, int *cap, int count, size_t size) {
    void *next; int n;
    if (count < *cap) return 1;
    n = *cap ? *cap * 2 : 32;
    if (n > 262144 || size > (size_t)-1 / (size_t)n) return 0;
    next = realloc(*p, size * (size_t)n); if (!next) return 0;
    *p = next; *cap = n; return 1;
}
int sa_equal(const char *a, const char *b) {
    while (*a && *b && toupper((unsigned char)*a) == toupper((unsigned char)*b)) { ++a; ++b; }
    return !*a && !*b;
}
static int word(unsigned char c) { return isalnum(c) || c == '_' || c >= 128; }
static int white(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }
static void span(const char *s, size_t a, size_t b, char *out, size_t n) {
    size_t k = b - a; if (!n) return; if (k >= n) k = n - 1;
    memcpy(out, s + a, k); out[k] = 0;
}
void sa_token_text(const SaDoc *d, int t, char *out, size_t n) {
    if (t < 0 || t >= d->nt) { if (n) *out = 0; return; }
    span(d->text, d->tokens[t].start, d->tokens[t].end, out, n);
}
int sa_token_is(const SaDoc *d, int t, const char *value) {
    char s[160]; if (t < 0 || t >= d->nt || d->tokens[t].kind >= SA_STRING) return 0;
    sa_token_text(d, t, s, sizeof(s)); return sa_equal(s, value);
}
static int token(SaDoc *d, size_t a, size_t b, int line, int kind, int closed) {
    SaToken *t;
    if (!grow((void **)&d->tokens, &d->ct, d->nt, sizeof(SaToken))) return 0;
    t = &d->tokens[d->nt++];
    t->start = a; t->end = b; t->line = line; t->kind = kind; t->closed = closed;
    t->reference_style = SA_STYLE_DEFAULT; t->statement_entry = 0; t->parameter_list = 0;
    t->ends_macro_statement = 0; t->let_text = 0; t->text_argument = 0;
    return 1;
}
static void diagnostic(SaDoc *d, int t, int severity, const char *message) {
    SaDiagnostic *v;
    if (d->nd >= 2000 || !grow((void **)&d->diagnostics, &d->cd, d->nd, sizeof(*v))) return;
    v = &d->diagnostics[d->nd++]; v->token = t; v->severity = severity;
    span(message, 0, strlen(message), v->message, sizeof(v->message));
}
static void symbol(SaDoc *d, int t, int kind, int def) {
    SaSymbol *s;
    if (t < 0 || t >= d->nt || !grow((void **)&d->symbols, &d->cs, d->ns, sizeof(*s))) return;
    s = &d->symbols[d->ns++]; s->token = t; s->kind = kind; s->definition = def;
    sa_token_text(d, t, s->name, sizeof(s->name));
    if (s->name[0] == '%' || s->name[0] == '&') memmove(s->name, s->name + 1, strlen(s->name));
}
static int next_code(const SaDoc *d, int t) { while (++t < d->nt && d->tokens[t].kind == SA_COMMENT) {} return t; }
static int previous_code(const SaDoc *d, int t) { while (--t >= 0 && d->tokens[t].kind == SA_COMMENT) {} return t; }

static int name_word(const SaDoc *d, int t) {
    return t >= 0 && t < d->nt && d->tokens[t].kind == SA_WORD &&
        !isdigit((unsigned char)d->text[d->tokens[t].start]);
}

/* Require an attached dot so a SAS missing value in "if x = . then" stays punctuation. */
static int qualified_name(const SaDoc *d, int first) {
    if (first < 0 || first + 2 >= d->nt) return 0;
    const SaToken *a = &d->tokens[first], *dot = a + 1, *b = a + 2;
    return a->end == dot->start && dot->end == b->start && d->text[dot->start] == '.' &&
        name_word(d, first) && (name_word(d, first + 2) || sa_token_is(d, first + 2, "*"));
}

enum { STATEMENT_SAS = 1, STATEMENT_SQL };

static int macro_parameter_list(const SaDoc *d, int caller) {
    /* A parenthesized expression after a macro language statement or a
       positional built-in function can contain an equality comparison. */
    static const char *const reserved[] = {
        "%ABORT", "%BY", "%COPY", "%DISPLAY", "%DO", "%ELSE", "%END", "%GLOBAL",
        "%GOTO", "%IF", "%INC", "%INCLUDE", "%INPUT", "%LET", "%LOCAL", "%MACRO", "%MEND",
        "%PUT", "%RETURN", "%SYMDEL", "%SYSCALL", "%SYSEXEC", "%SYSLPUT", "%SYSMACDELETE",
        "%SYSMSTORECLEAR", "%SYSRPUT", "%THEN", "%TO", "%UNTIL", "%WHILE", "%WINDOW",
        "%BQUOTE", "%KCMPRES", "%KINDEX", "%KLEFT", "%KLENGTH", "%KSCAN", "%KSUBSTR",
        "%KUPCASE", "%NRBQUOTE", "%NRQUOTE", "%NRSTR", "%QKLEFT", "%QKSCAN", "%QKSUBSTR",
        "%QKUPCASE", "%QUOTE", "%STR", "%SUPERQ", "%SYMEXIST", "%SYMGLOBL", "%SYMLOCAL",
        "%SYSGET", "%SYSMACEXEC", "%SYSMACEXIST", "%SYSMEXECDEPTH", "%SYSMEXECNAME",
        "%SYSPROD", "%UNQUOTE"
    };
    if (name_word(d, caller)) return sa_token_is(d, previous_code(d, caller), "%MACRO");
    if (caller < 0 || d->tokens[caller].kind != SA_MACWORD) return 0;
    char name[128];
    sa_token_text(d, caller, name, sizeof(name));
    if (sa_function_template(name)) return 0;
    for (size_t i = 0; i < sizeof(reserved) / sizeof(reserved[0]); ++i)
        if (sa_equal(name, reserved[i])) return 0;
    return 1;
}

/* Infer the dataset role for a whole macro argument, optionally followed by
   dataset options. A qualified name embedded in an expression is ambiguous. */
static int macro_dataset_argument(const SaDoc *d, int first, int last, int prev, int parameters) {
    if (parameters <= 0 || last != first + 2 || !name_word(d, last) ||
        d->tokens[first].end - d->tokens[first].start > 8 ||
        d->tokens[last].end - d->tokens[last].start > 32) return 0;
    if (!sa_token_is(d, prev, "(") && !sa_token_is(d, prev, ",")) {
        int name = previous_code(d, prev);
        if (!sa_token_is(d, prev, "=") || name < 0 || d->tokens[name].parameter_list != parameters) return 0;
    }

    int next = next_code(d, last);
    if (sa_token_is(d, next, "(")) {
        int option = next_code(d, next), depth = 1;
        if (!name_word(d, option) || !sa_token_is(d, next_code(d, option), "=")) return 0;
        while ((next = next_code(d, next)) < d->nt) {
            if (sa_token_is(d, next, ";")) return 0;
            if (sa_token_is(d, next, "(")) ++depth;
            else if (sa_token_is(d, next, ")") && --depth == 0) {
                next = next_code(d, next);
                break;
            }
        }
    }
    return next == d->nt || sa_token_is(d, next, ",") || sa_token_is(d, next, ")");
}

/* Classify two-part names by where they occur, so the same prefix can be a
   library in FROM and a table alias in SELECT. Parenthesized queries have
   their own FROM list; commas in function arguments do not introduce tables. */
static void classify_references(SaDoc *d, int proc_sql) {
    enum { NO_TEXT, TEXT_VALUE, TEXT_GROUP };
    struct { unsigned char from_list, text_value; int parameter_list; } levels[1025] = {{0}};
    const int level_count = (int)(sizeof(levels) / sizeof(levels[0]));
    int statement_start = 1, prev = -1, depth = 0, sql = 0, data_list = 0;
    int standalone_macro = 0, let_statement = 0, let_value = 0, let_depth = 0;
    int i;
    for (i = 0; i < d->nt; ++i) {
        const SaToken *token = &d->tokens[i];
        if (token->kind == SA_COMMENT) continue;
        if ((sa_token_is(d, i, ";") && !let_depth) || token->kind == SA_DATA) {
            statement_start = 1;
            prev = -1;
            depth = 0;
            let_statement = let_value = let_depth = 0;
            levels[0].from_list = 0;
            continue;
        }
        if (statement_start) {
            d->tokens[i].statement_entry = proc_sql ? STATEMENT_SQL : STATEMENT_SAS;
            statement_start = 0;
            if (sa_token_is(d, i, "PROC")) proc_sql = sa_token_is(d, next_code(d, i), "SQL");
            else if (sa_token_is(d, i, "DATA") || sa_token_is(d, i, "QUIT")) proc_sql = 0;
            sql = (sa_token_is(d, i, "SELECT") && (proc_sql || !sa_token_is(d, next_code(d, i), "("))) ||
                sa_token_is(d, i, "CREATE") || sa_token_is(d, i, "ALTER") || sa_token_is(d, i, "INSERT") ||
                (proc_sql && (sa_token_is(d, i, "UPDATE") || sa_token_is(d, i, "DELETE") || sa_token_is(d, i, "DROP")));
            data_list = !sql && (sa_token_is(d, i, "DATA") || sa_token_is(d, i, "SET") ||
                sa_token_is(d, i, "MERGE") || sa_token_is(d, i, "UPDATE") || sa_token_is(d, i, "MODIFY"));
        }
        if (!let_value && sa_token_is(d, i, "%LET")) let_statement = 1;
        if (let_statement && !let_value && sa_token_is(d, i, "=")) {
            let_value = 1;
            prev = i;
            continue;
        }
        if (let_value) {
            if (sa_token_is(d, i, "(") && (let_depth ||
                (prev >= 0 && d->tokens[prev].kind == SA_MACWORD))) ++let_depth;
            if (!let_depth) {
                // Native lexer owns the literal value, including dotted names,
                // keyword-like text and punctuation. Do not paint SQL roles.
                d->tokens[i].let_text = 1;
                prev = i;
                continue;
            }
            if (sa_token_is(d, i, ")")) --let_depth;
        }
        if (depth < level_count && levels[depth].parameter_list && name_word(d, i) &&
            (sa_token_is(d, prev, "(") || sa_token_is(d, prev, ",")) &&
            (levels[depth].parameter_list < 0 || sa_token_is(d, next_code(d, i), "=")))
            d->tokens[i].parameter_list = levels[depth].parameter_list;
        if (depth < level_count) {
            /* NAME, TITLE and LABEL commonly carry unquoted captions in macro calls.
               A balanced parenthesis in the caption can contain more plain text. */
            if (levels[depth].text_value == TEXT_VALUE && sa_token_is(d, i, ","))
                levels[depth].text_value = NO_TEXT;
            if (levels[depth].parameter_list > 0 && prev >= 0 &&
                d->tokens[prev].parameter_list == levels[depth].parameter_list && sa_token_is(d, i, "=") &&
                (sa_token_is(d, prev, "NAME") || sa_token_is(d, prev, "TITLE") || sa_token_is(d, prev, "LABEL")))
                levels[depth].text_value = TEXT_VALUE;
            if (levels[depth].text_value && name_word(d, i)) {
                d->tokens[i].text_argument = 1;
                prev = i;
                continue;
            }
        }
        if (token->kind == SA_WORD && qualified_name(d, i) && !(token->start && d->text[token->start - 1] == '.')) {
            int role = SA_STYLE_DEFAULT;
            int last = i + 2;
            while (qualified_name(d, last)) last += 2;
            int option = sa_token_is(d, prev, "=") ? previous_code(d, prev) : -1;
            int dataset_option = option >= 0 && (sa_token_is(d, option, "DATA") ||
                sa_token_is(d, option, "OUT") || sa_token_is(d, option, "BASE"));
            if ((dataset_option && (!sql || d->tokens[option].parameter_list)) ||
                (depth < level_count && macro_dataset_argument(d, i, last, prev, levels[depth].parameter_list))) {
                role = SA_STYLE_DATASET;
            } else if (sql) {
                int before = previous_code(d, prev);
                int table_target = (sa_token_is(d, prev, "TABLE") || sa_token_is(d, prev, "VIEW")) &&
                    (sa_token_is(d, before, "CREATE") || sa_token_is(d, before, "ALTER") || sa_token_is(d, before, "DROP"));
                int source = sa_token_is(d, prev, "FROM") || sa_token_is(d, prev, "JOIN") ||
                    (sa_token_is(d, prev, ",") && depth < level_count && levels[depth].from_list);
                role = source || table_target || sa_token_is(d, prev, "UPDATE") ||
                    (sa_token_is(d, prev, "INTO") && sa_token_is(d, before, "INSERT")) ? SA_STYLE_DATASET : SA_STYLE_COLUMN;
            } else if (data_list && !depth) {
                role = SA_STYLE_DATASET;
            }
            if (role == SA_STYLE_COLUMN && sa_token_is(d, next_code(d, last), "(")) role = SA_STYLE_DEFAULT;
            for (int part = i; part <= last; ++part) d->tokens[part].reference_style = role;
            i = last;
        } else if (sa_token_is(d, i, "(")) {
            if (++depth < level_count) {
                levels[depth].from_list = 0;
                /* A nested macro call handles its own arguments. */
                levels[depth].text_value = levels[depth - 1].text_value &&
                    (prev < 0 || d->tokens[prev].kind != SA_MACWORD) ? TEXT_GROUP : NO_TEXT;
                levels[depth].parameter_list = 0;
                if (macro_parameter_list(d, prev))
                    levels[depth].parameter_list = d->tokens[prev].kind == SA_MACWORD ? i + 1 : -1;
                if (depth == 1)
                    standalone_macro = levels[depth].parameter_list > 0 && d->tokens[prev].statement_entry;
            }
        } else if (sa_token_is(d, i, ")")) {
            /* A standalone macro invocation can end without a semicolon.
               Keep calls within SAS expressions inside their own statement. */
            if (depth == 1 && standalone_macro) {
                int next = next_code(d, i);
                if (next < d->nt && d->tokens[next].line > token->line) {
                    d->tokens[i].ends_macro_statement = 1;
                    statement_start = 1;
                }
            }
            if (depth) --depth;
        } else if (sql && depth < level_count && token->kind == SA_WORD) {
            if (sa_token_is(d, i, "FROM")) levels[depth].from_list = 1;
            else if (levels[depth].from_list && (sa_token_is(d, i, "WHERE") || sa_token_is(d, i, "GROUP") ||
                sa_token_is(d, i, "HAVING") || sa_token_is(d, i, "ORDER") || sa_token_is(d, i, "SELECT") ||
                sa_token_is(d, i, "UNION") || sa_token_is(d, i, "EXCEPT") || sa_token_is(d, i, "INTERSECT")))
                levels[depth].from_list = 0;
        } else if (!depth && sa_token_is(d, i, "/")) {
            data_list = 0;
        }
        prev = i;
    }
}

int sa_contextual_style(const SaDoc *d, int t) {
    int previous, next;
    size_t start, length;
    if (t < 0 || t >= d->nt || d->tokens[t].let_text) return SA_STYLE_DEFAULT;
    if (d->tokens[t].reference_style) return d->tokens[t].reference_style;
    if (d->tokens[t].parameter_list || d->tokens[t].text_argument) return SA_STYLE_IDENTIFIER;
    if (d->tokens[t].kind != SA_WORD) return SA_STYLE_DEFAULT;
    start = d->tokens[t].start;
    length = d->tokens[t].end - start;
    if (qualified_name(d, t) || qualified_name(d, t - 2)) return SA_STYLE_IDENTIFIER;
    previous = previous_code(d, t);
    if (length == 9 && sa_token_is(d, t, "OTHERWISE") &&
        d->tokens[t].statement_entry == STATEMENT_SAS) {
        next = next_code(d, t);
        if (next < d->nt && (d->tokens[next].kind == SA_WORD ||
            d->tokens[next].kind == SA_MACWORD || sa_token_is(d, next, ";")))
            return SA_STYLE_STATEMENT;
    }
    if (length == 6 && sa_token_is(d, t, "CANCEL") && sa_token_is(d, previous, "ABORT")) {
        int before = previous_code(d, previous);
        if (d->tokens[previous].statement_entry == STATEMENT_SAS || sa_token_is(d, before, "THEN") ||
            sa_token_is(d, before, "ELSE") || sa_token_is(d, before, "OTHERWISE") || sa_token_is(d, before, ")"))
            return SA_STYLE_STATEMENT;
    }
    if (sa_token_is(d, previous, "LIBNAME") && name_word(d, t) && !sa_token_is(d, t, "_ALL_")) {
        int before = previous_code(d, previous);
        if (before < 0 || sa_token_is(d, before, ";") || d->tokens[before].kind == SA_DATA ||
            sa_token_is(d, before, "%then") || sa_token_is(d, before, "%else")) return SA_STYLE_IDENTIFIER;
    }
    if (length >= 4 && length <= 5 && (sa_token_is(d, t, "LEFT") || sa_token_is(d, t, "RIGHT"))) {
        if (start && d->text[start - 1] == '.') return SA_STYLE_DEFAULT;
        return sa_token_is(d, next_code(d, t), "(") ? SA_STYLE_FUNCTION : SA_STYLE_DEFAULT;
    }
    if (length != 2 || !sa_token_is(d, t, "DM")) return SA_STYLE_DEFAULT;
    if (previous >= 0 && !sa_token_is(d, previous, ";")) return SA_STYLE_DEFAULT;
    next = next_code(d, t);
    if (next < d->nt && d->tokens[next].kind == SA_WORD) next = next_code(d, next);
    if (next < d->nt && d->tokens[next].kind == SA_STRING) return SA_STYLE_STATEMENT;
    return SA_STYLE_DEFAULT;
}
static int add_block(SaDoc *d, int kind, int t, int parent) {
    SaBlock *b;
    if (!grow((void **)&d->blocks, &d->cb, d->nb, sizeof(*b))) return -1;
    b = &d->blocks[d->nb]; memset(b, 0, sizeof(*b)); b->kind = kind; b->open = t; b->close = -1; b->parent = parent;
    return d->nb++;
}
static void signature(SaDoc *d, int t, int b) {
    int name = next_code(d, t), i, depth, begin, j;
    SaMacro *m;
    if (name >= d->nt || d->tokens[name].kind != SA_WORD || d->nm >= 1024 ||
        !grow((void **)&d->macros, &d->cm, d->nm, sizeof(*m))) return;
    m = &d->macros[d->nm++]; memset(m, 0, sizeof(*m));
    sa_token_text(d, name, m->name, sizeof(m->name)); m->token = t; m->block = b; m->valid = 1;
    strcpy(d->blocks[b].name, m->name); symbol(d, name, SA_SYM_MACRO, 1);
    i = next_code(d, name);
    if (!sa_token_is(d, i, "(")) { if (!sa_token_is(d, i, ";") && !sa_token_is(d, i, "/")) m->valid = 0; return; }
    depth = 0; begin = next_code(d, i);
    for (++i; i < d->nt; ++i) {
        if (sa_token_is(d, i, "(") ) ++depth;
        else if (sa_token_is(d, i, ")") && depth) --depth;
        else if (!depth && (sa_token_is(d, i, ",") || sa_token_is(d, i, ")"))) {
            if (begin < i) {
                SaParam *p;
                if (m->count == SA_MAX_PARAMS || d->tokens[begin].kind != SA_WORD) { m->valid = 0; return; }
                p = &m->params[m->count++]; sa_token_text(d, begin, p->name, sizeof(p->name));
                j = next_code(d, begin);
                if (j < i) {
                    if (!sa_token_is(d, j, "=")) { m->valid = 0; return; }
                    p->keyword = 1;
                    if (d->tokens[i].start - d->tokens[j].end >= sizeof(p->value)) { m->valid = 0; return; }
                    span(d->text, d->tokens[j].end, d->tokens[i].start, p->value, sizeof(p->value));
                }
            }
            if (sa_token_is(d, i, ")")) return;
            begin = next_code(d, i);
        } else if (sa_token_is(d, i, ";") && !depth) break;
    }
    m->valid = 0;
}
static int literal_token(SaDoc *d, size_t start, size_t end, int line, int kind, int closed, const char *message) {
    if (!d) return closed;
    if (!token(d, start, end, line, kind, closed)) return 0;
    if (!closed) diagnostic(d, d->nt - 1, 1, message);
    return 1;
}

/* A marker needs only the lexical state immediately before its line. In that
   mode scan the live prefix without allocating tokens or indexing the file. */
static int scan_sas(const char *text, size_t length, SaDoc *d, int require_statement) {
    size_t i = 0, a; int line = 0, startline, statement = 1, data_pending = 0;
    if (length >= 3 && (unsigned char)text[0] == 239 && (unsigned char)text[1] == 187 && (unsigned char)text[2] == 191) i = 3;
    while (i < length) {
        char c = text[i]; a = i; startline = line;
        if (c == '\r' || c == '\n') {
            if (c == '\r' && i + 1 < length && text[i + 1] == '\n') ++i;
            ++i; ++line;
            if (data_pending) {
                int data_closed = 0;
                a = i; startline = line;
                while (i < length) {
                    size_t s = i, e; int match, k;
                    while (i < length && text[i] != '\r' && text[i] != '\n') ++i;
                    e = i; while (s < e && white(text[s])) ++s; while (e > s && white(text[e - 1])) --e;
                    match = e - s == (size_t)data_pending;
                    for (k = 0; match && k < data_pending; ++k) if (text[s + k] != ';') match = 0;
                    if (i < length) { if (text[i++] == '\r' && i < length && text[i] == '\n') ++i; ++line; }
                    if (match) { data_closed = 1; break; }
                }
                if (!literal_token(d, a, i, startline, SA_DATA, data_closed, "Inline data has no closing semicolon line")) return 0;
                data_pending = 0; statement = 1;
            }
            continue;
        }
        if (white(c)) { ++i; continue; }
        if ((c == '/' && i + 1 < length && text[i + 1] == '*') ||
            (c == '*' && statement) || (c == '%' && i + 1 < length && text[i + 1] == '*')) {
            int block = c == '/', closed = 0;
            i += block || c == '%' ? 2 : 1;
            while (i < length) {
                if (block && text[i] == '*' && i + 1 < length && text[i + 1] == '/') { i += 2; closed = 1; break; }
                if (!block && text[i] == ';') { ++i; closed = 1; break; }
                if (text[i] == '\n' || (text[i] == '\r' && (i + 1 == length || text[i + 1] != '\n'))) ++line;
                ++i;
            }
            if (!literal_token(d, a, i, startline, SA_COMMENT, closed, "Unclosed comment (static check)")) return 0;
            continue;
        }
        if (c == '\'' || c == '"') {
            int closed = 0; ++i;
            while (i < length) {
                if (text[i] == c) { ++i; if (i < length && text[i] == c) { ++i; continue; } closed = 1; break; }
                if (text[i] == '\n' || (text[i] == '\r' && (i + 1 == length || text[i + 1] != '\n'))) ++line;
                ++i;
            }
            if (!literal_token(d, a, i, startline, SA_STRING, closed, "Unmatched quote; macro quoting may require manual review")) return 0;
            statement = 0; continue;
        }
        if (word((unsigned char)c) || ((c == '%' || c == '&') && i + 1 < length && word((unsigned char)text[i + 1]))) {
            int kind = c == '%' ? SA_MACWORD : c == '&' ? SA_VAR : SA_WORD;
            ++i; while (i < length && word((unsigned char)text[i])) ++i;
            if (kind == SA_MACWORD && i < length && text[i] == '(') {
                char macro_quote[40]; span(text, a, i, macro_quote, sizeof(macro_quote));
                if (sa_equal(macro_quote, "%str") || sa_equal(macro_quote, "%nrstr") || sa_equal(macro_quote, "%bquote") || sa_equal(macro_quote, "%nrbquote") || sa_equal(macro_quote, "%superq")) {
                    int depth = 1; ++i;
                    while (i < length && depth) {
                        if (text[i] == '%' && i + 1 < length && (text[i + 1] == '(' || text[i + 1] == ')' || text[i + 1] == '\'' || text[i + 1] == '"')) { i += 2; continue; }
                        if (text[i] == '(') ++depth; else if (text[i] == ')') --depth;
                        if (text[i] == '\n' || (text[i] == '\r' && (i + 1 == length || text[i + 1] != '\n'))) ++line;
                        ++i;
                    }
                    if (!literal_token(d, a, i, startline, SA_STRING, !depth, "Unclosed macro quoting expression")) return 0;
                    statement = 0; continue;
                }
            }
            if (d && !token(d, a, i, startline, kind, 1)) return 0;
            if (statement && kind == SA_WORD && i - a <= 10) {
                char name[11]; span(text, a, i, name, sizeof(name));
                if (sa_equal(name, "datalines") || sa_equal(name, "cards") || sa_equal(name, "parmcards")) data_pending = 1;
                if (sa_equal(name, "datalines4") || sa_equal(name, "cards4") || sa_equal(name, "parmcards4")) data_pending = 4;
            }
            if (data_pending) { size_t next = i; while (next < length && (text[next] == ' ' || text[next] == '\t')) ++next; if (next == length || text[next] != ';') data_pending = 0; }
            statement = 0; continue;
        }
        ++i; if (d && !token(d, a, i, startline, SA_PUNCT, 1)) return 0;
        statement = c == ';';
    }
    if (d) d->lines = line + 1;
    return !require_statement || statement;
}

int sa_section_position(const char *text, size_t length, int require_statement) {
    return scan_sas(text, length, NULL, require_statement);
}

int sa_lex_references(const char *text, size_t length, int proc_sql, SaDoc *d) {
    memset(d, 0, sizeof(*d));
    if (!text || length > SA_MAX_BYTES || memchr(text, 0, length)) return 0;
    d->text = malloc(length + 1); if (!d->text) return 0;
    memcpy(d->text, text, length); d->text[length] = 0; d->length = length;
    if (!scan_sas(text, length, d, 0)) { sa_free(d); return 0; }
    classify_references(d, proc_sql);
    return 1;
}

int sa_parse(const char *text, size_t length, SaDoc *d) {
    int stack[1024], top = 0, t, prev = -1, current_statement = 1;
    if (!sa_lex_references(text, length, 0, d)) return 0;
    for (t = 0; t < d->nt; ++t) {
        int kind = -1, closing = -1, b, j, n;
        SaToken *tok = &d->tokens[t];
        if (tok->kind >= SA_STRING) {
            /* Macro references resolve inside double quoted SAS strings. */
            if (tok->kind == SA_STRING && d->text[tok->start] == '"') {
                size_t p = tok->start + 1;
                while (p < tok->end) {
                    if ((d->text[p] == '&' || d->text[p] == '%') && p + 1 < tok->end && word((unsigned char)d->text[p + 1])) {
                        size_t a = p++; int symbol_kind = d->text[a] == '&' ? SA_SYM_VAR : SA_SYM_MACRO;
                        while (p < tok->end && word((unsigned char)d->text[p])) ++p;
                        if (grow((void **)&d->symbols, &d->cs, d->ns, sizeof(SaSymbol))) {
                            SaSymbol *s = &d->symbols[d->ns++]; s->token = t; s->kind = symbol_kind; s->definition = 0; span(d->text, a + 1, p, s->name, sizeof(s->name));
                        }
                    } else ++p;
                }
            }
            continue;
        }
        if (tok->kind == SA_VAR) symbol(d, t, SA_SYM_VAR, 0);
        if (tok->kind == SA_MACWORD) symbol(d, t, SA_SYM_MACRO, 0);
        if (sa_token_is(d, t, "%let")) symbol(d, next_code(d, t), SA_SYM_VAR, 1);
        if (tok->kind == SA_WORD && sa_token_is(d, next_code(d, t), "=")) symbol(d, t, SA_SYM_WORD, 1);
        if (sa_token_is(d, t, "(")) kind = SA_PAREN;
        else if (sa_token_is(d, t, "%macro")) kind = SA_MACRO;
        else if (sa_token_is(d, t, "%do")) kind = SA_MDO;
        else if (sa_token_is(d, t, "do") && (current_statement || sa_token_is(d, prev, "then") || sa_token_is(d, prev, "else"))) kind = SA_DO;
        else if (sa_token_is(d, t, "select") && current_statement) {
            int sql = 0;
            for (j = 0; j < top; ++j) if (d->blocks[stack[j]].kind == SA_PROC && sa_equal(d->blocks[stack[j]].name, "SQL")) sql = 1;
            if (!sql) kind = SA_SELECT;
        } else if (sa_token_is(d, t, "data") && current_statement) kind = SA_STEP;
        else if (sa_token_is(d, t, "proc") && current_statement) kind = SA_PROC;
        if (kind == SA_STEP || kind == SA_PROC) {
            for (j = top - 1; j >= 0; --j) if (d->blocks[stack[j]].kind == SA_STEP || d->blocks[stack[j]].kind == SA_PROC) {
                d->blocks[stack[j]].close = t - 1;
                diagnostic(d, d->blocks[stack[j]].open, 2, "Step ends implicitly at next DATA/PROC; explicit RUN/QUIT is clearer");
                top = j; break;
            }
        }
        if (kind >= 0) {
            if (top == 1024 || (b = add_block(d, kind, t, top ? stack[top - 1] : -1)) < 0) { d->incomplete = 1; break; }
            stack[top++] = b;
            if (kind == SA_MACRO) signature(d, t, b);
            if (kind == SA_STEP || kind == SA_PROC) {
                n = next_code(d, t); sa_token_text(d, n, d->blocks[b].name, sizeof(d->blocks[b].name));
                symbol(d, n, kind == SA_STEP ? SA_SYM_DATA : SA_SYM_PROC, 1);
            }
        }
        if (sa_token_is(d, t, ")")) closing = SA_PAREN;
        else if (sa_token_is(d, t, "%mend")) closing = SA_MACRO;
        else if (sa_token_is(d, t, "%end")) closing = SA_MDO;
        else if (sa_token_is(d, t, "end") && current_statement) closing = SA_DO;
        else if ((sa_token_is(d, t, "run") || sa_token_is(d, t, "quit")) && current_statement) closing = SA_STEP;
        if (closing >= 0) {
            for (j = top - 1; j >= 0; --j) {
                b = stack[j]; kind = d->blocks[b].kind;
                if (kind == closing || (closing == SA_DO && kind == SA_SELECT) || (closing == SA_STEP && kind == SA_PROC)) break;
                if (kind == SA_MACRO && closing != SA_MACRO) { j = -1; break; }
            }
            if (j >= 0) {
                b = stack[j];
                if (closing == SA_STEP && d->blocks[b].kind == SA_PROC && sa_equal(d->blocks[b].name, "SQL") && sa_token_is(d, t, "run")) {
                    diagnostic(d, t, 1, "PROC SQL normally requires QUIT");
                } else {
                    d->blocks[b].close = t;
                    for (n = j + 1; n < top; ++n) diagnostic(d, d->blocks[stack[n]].open, 1, "Block has no matching close before enclosing block ends");
                    top = j;
                    if (closing == SA_MACRO) {
                        char close_name[128]; n = next_code(d, t);
                        if (n < d->nt && d->tokens[n].kind == SA_WORD) {
                            sa_token_text(d, n, close_name, sizeof(close_name));
                            if (!sa_equal(close_name, d->blocks[b].name)) diagnostic(d, t, 1, "%MACRO and %MEND names differ");
                        }
                    }
                }
            } else if (closing != SA_STEP) diagnostic(d, t, 1, "Closing token has no matching opening token");
        }
        current_statement = sa_token_is(d, t, ";") || tok->ends_macro_statement;
        prev = t;
    }
    for (t = 0; t < top; ++t) diagnostic(d, d->blocks[stack[t]].open, 1, "Unclosed block; check its matching END, MEND, RUN, QUIT or parenthesis");
    return 1;
}
void sa_free(SaDoc *d) { free(d->text); free(d->tokens); free(d->blocks); free(d->macros); free(d->symbols); free(d->diagnostics); memset(d, 0, sizeof(*d)); }
static int token_starting_at_or_before(const SaDoc *d, size_t p) {
    int lo = 0, hi = d->nt;
    while (lo < hi) { int m = lo + (hi - lo) / 2; if (d->tokens[m].start <= p) lo = m + 1; else hi = m; }
    return lo - 1;
}
size_t sa_reference_restart(const SaDoc *d, size_t unchanged_prefix, int *proc_sql) {
    for (int i = token_starting_at_or_before(d, unchanged_prefix); i >= 0; --i) {
        if (d->tokens[i].statement_entry) {
            *proc_sql = d->tokens[i].statement_entry == STATEMENT_SQL;
            return d->tokens[i].start;
        }
    }
    *proc_sql = 0;
    return 0;
}
int sa_token_at(const SaDoc *d, size_t p) {
    int t = token_starting_at_or_before(d, p);
    return t >= 0 && p <= d->tokens[t].end ? t : -1;
}
int sa_context(const SaDoc *d, size_t p) {
    int t = sa_token_at(d, p); if (t < 0) return 0;
    if (d->tokens[t].kind >= SA_STRING && (p > d->tokens[t].start || d->tokens[t].kind == SA_DATA) &&
        (p < d->tokens[t].end || !d->tokens[t].closed)) return d->tokens[t].kind;
    return 0;
}
int sa_block_at(const SaDoc *d, size_t p) {
    int i, found = -1;
    for (i = 0; i < d->nb; ++i) {
        const SaBlock *b = &d->blocks[i];
        if (d->tokens[b->open].start <= p && (b->close < 0 || p <= d->tokens[b->close].end)) found = i;
    }
    return found;
}
int sa_definition(const SaDoc *d, const char *name, int kind, size_t pos) {
    int i, best = -1; size_t score = (size_t)-1;
    for (i = 0; i < d->ns; ++i) {
        const SaSymbol *s = &d->symbols[i]; size_t p, delta;
        if (!s->definition || s->kind != kind || !sa_equal(name, s->name)) continue;
        p = d->tokens[s->token].start; delta = p <= pos ? pos - p : pos + p + d->length;
        if (delta < score) { score = delta; best = s->token; }
    }
    return best;
}
void sa_edit_free(SaEdit *e) { free(e->text); memset(e, 0, sizeof(*e)); }
int sa_macro_signature_equal(const SaMacro *a, const SaMacro *b) {
    int i;
    if (!a || !b || !a->valid || !b->valid || !sa_equal(a->name, b->name) ||
        a->count != b->count || a->count < 0 || a->count > SA_MAX_PARAMS) return 0;
    for (i = 0; i < a->count; ++i) {
        const SaParam *x = &a->params[i], *y = &b->params[i];
        size_t xa = 0, xb = strlen(x->value), ya = 0, yb = strlen(y->value);
        if (!sa_equal(x->name, y->name) || x->keyword != y->keyword) return 0;
        while (xa < xb && white(x->value[xa])) ++xa;
        while (xb > xa && white(x->value[xb - 1])) --xb;
        while (ya < yb && white(y->value[ya])) ++ya;
        while (yb > ya && white(y->value[yb - 1])) --yb;
        if (xb - xa != yb - ya || memcmp(x->value + xa, y->value + ya, xb - xa)) return 0;
    }
    return 1;
}
int sa_skeleton(const SaMacro *m, const char *eol, const char *indent, int terminate, SaEdit *out) {
    size_t used, align, capacity; int i; char *s;
    memset(out, 0, sizeof(*out)); if (!m || !m->valid || m->count < 0 || m->count > SA_MAX_PARAMS) return 0;
    align = strlen(m->name) + 2;
    capacity = align + 4;
    for (i = 0; i < m->count; ++i) capacity += strlen(eol) + strlen(indent) + align + strlen(m->params[i].name) + strlen(m->params[i].value) + 12;
    s = calloc(1, capacity); if (!s) return 0;
    used = (size_t)sprintf(s, "%%%s", m->name);
    if (!m->count) { if (terminate) s[used++] = ';'; s[used] = 0; out->text = s; out->caret = used; return 1; }
    s[used++] = '(';
    for (i = 0; i < m->count; ++i) {
        const SaParam *p = &m->params[i];
        if (i) used += sprintf(s + used, ",%s%s%*s", eol, indent, (int)align, "");
        if (p->keyword) used += sprintf(s + used, "%s=", p->name);
        else used += sprintf(s + used, "/* %s */ ", p->name);
        out->starts[i] = used;
        if (p->keyword) { size_t a = 0, b = strlen(p->value); while (a < b && white(p->value[a])) ++a; while (b > a && white(p->value[b - 1])) --b; memcpy(s + used, p->value + a, b - a); used += b - a; }
        out->ends[i] = used;
    }
    s[used++] = ')'; if (terminate) s[used++] = ';'; s[used] = 0;
    out->text = s; out->count = m->count; out->caret = out->starts[0]; return 1;
}
/* Columns and stored bytes differ when tabs and spaces share a line. */
static int advance_column(int column, char c, int tab_width) {
    return column + (c == '\t' ? tab_width - column % tab_width : 1);
}
static size_t write_indent(char *out, int column, int target, SaIndent settings) {
    size_t n = 0;
    if (settings.use_tabs) {
        int next;
        while ((next = advance_column(column, '\t', settings.tab_width)) <= target) {
            out[n++] = '\t';
            column = next;
        }
    }
    memset(out + n, ' ', target - column);
    return n + (size_t)(target - column);
}
static int valid_indent(SaIndent settings) {
    return settings.width > 0 && settings.width <= 240 && settings.tab_width > 0 && settings.tab_width <= 240;
}
static size_t write_indent_step(char *out, const char *prefix, SaIndent settings) {
    int column = 0;
    while (*prefix) column = advance_column(column, *prefix++, settings.tab_width);
    return write_indent(out, column, column + settings.width - column % settings.width, settings);
}
const char *sa_function_template(const char *name) {
    static const struct { const char *name, *pattern; } functions[] = {
        {"%SYSFUNC", "%SYSFUNC(|)"}, {"%QSYSFUNC", "%QSYSFUNC(|)"},
        {"%UPCASE", "%UPCASE(|)"}, {"%QUPCASE", "%QUPCASE(|)"}, {"%LENGTH", "%LENGTH(|)"},
        {"%EVAL", "%EVAL(|)"}, {"%SYSEVALF", "%SYSEVALF(|)"},
        {"%SCAN", "%SCAN(|, |)"}, {"%QSCAN", "%QSCAN(|, |)"},
        {"%SUBSTR", "%SUBSTR(|, |)"}, {"%QSUBSTR", "%QSUBSTR(|, |)"}, {"%INDEX", "%INDEX(|, |)"}
    };
    size_t i;
    for (i = 0; i < sizeof(functions) / sizeof(functions[0]); ++i)
        if (sa_equal(name, functions[i].name)) return functions[i].pattern;
    return NULL;
}
/* The completion menu and Enter share these names. Each pattern starts
   immediately after the typed procedure name. A | marks an editable field. */
#define SQL_BODY ";\n\tSELECT |\n\tFROM |\n\tWHERE |;\nQUIT;"
const SaProcedure sa_procedures[] = {
    {"APPEND",     "\n\tBASE=|\n\tDATA=|;\nRUN;"},
    {"CONTENTS",   "\n\tDATA=|\n\tOUT=|;\nRUN;"},
    {"DATASETS",   "\n\tLIBRARY=|;\n\tCONTENTS DATA=|;\nQUIT;"},
    {"EXPORT",     "\n\tDATA=|\n\tOUTFILE=|\n\tDBMS=|\n\tREPLACE;\n\tSHEET=|;\nRUN;"},
    {"FORMAT",     ";\n\tVALUE | | = |;\nRUN;"},
    {"FREQ",       "\n\tDATA=|;\n\tTABLES |;\nRUN;"},
    {"GLM",        "\n\tDATA=|;\n\tCLASS |;\n\tMODEL | = |;\nRUN;\nQUIT;"},
    {"IMPORT",     "\n\tDATAFILE=|\n\tOUT=|\n\tDBMS=|\n\tREPLACE;\n\tSHEET=|;\n\tGETNAMES=|;\nRUN;"},
    {"LIFETEST",   "\n\tDATA=|;\n\tTIME |*|(|);\n\tSTRATA |;\nRUN;"},
    {"LOESS",      "\n\tDATA=|;\n\tMODEL | = |;\nRUN;"},
    {"LOGISTIC",   "\n\tDATA=|;\n\tCLASS |;\n\tMODEL | = |;\nRUN;"},
    {"MEANS",      "\n\tDATA=|;\n\tCLASS |;\n\tVAR |;\nRUN;"},
    {"MIXED",      "\n\tDATA=|;\n\tCLASS |;\n\tMODEL | = |;\n\tRANDOM |;\nRUN;"},
    {"NPAR1WAY",   "\n\tDATA=|;\n\tCLASS |;\n\tVAR |;\nRUN;"},
    {"PHREG",      "\n\tDATA=|;\n\tMODEL |*|(|) = |;\nRUN;"},
    {"PRINT",      "\n\tDATA=|;\n\tVAR |;\nRUN;"},
    {"REPORT",     "\n\tDATA=| NOWD;\n\tCOLUMN |;\nRUN;"},
    {"SORT",       "\n\tDATA=|\n\tOUT=|;\n\tBY |;\nRUN;"},
    {"SQL",        SQL_BODY},
    {"SUMMARY",    "\n\tDATA=|;\n\tCLASS |;\n\tVAR |;\n\tOUTPUT OUT=|;\nRUN;"},
    {"TABULATE",   "\n\tDATA=|;\n\tCLASS |;\n\tVAR |;\n\tTABLE |;\nRUN;"},
    {"TRANSPOSE",  "\n\tDATA=|\n\tOUT=|;\n\tBY |;\n\tID |;\n\tVAR |;\nRUN;"},
    {"UNIVARIATE", "\n\tDATA=|;\n\tVAR |;\nRUN;"},
    {NULL, NULL}
};
static int render_snippet(const char *pattern, const char *eol, const char *indent, SaIndent settings, SaEdit *out) {
    size_t u = 0, i; char *s;
    if (!valid_indent(settings)) return 0;
    s = calloc(1, 8192); if (!s) return 0;
    for (i = 0; pattern[i]; ++i) {
        if (pattern[i] == '|') { out->starts[out->count] = out->ends[out->count] = u; ++out->count; }
        else if (pattern[i] == '\n') u += sprintf(s + u, "%s%s", eol, indent);
        else if (pattern[i] == '\t') u += write_indent_step(s + u, indent, settings);
        else s[u++] = pattern[i];
    }
    out->text = s; out->caret = out->starts[0]; return 1;
}
int sa_snippet(const char *name, const char *eol, const char *indent, SaIndent settings, SaEdit *out) {
    const char *pattern;
    memset(out, 0, sizeof(*out));
    if (sa_equal(name, "pfreq")) pattern = "PROC FREQ DATA=|;\n\tTABLES |;\nRUN;";
    else if (sa_equal(name, "psql")) pattern = "PROC SQL" SQL_BODY;
    else if (sa_equal(name, "pdata")) pattern = "DATA |;\n\tSET |;\nRUN;";
    else if (sa_equal(name, "pmacro") || sa_equal(name, "%MACRO")) pattern = "%MACRO |(|);\n\t|\n%MEND;";
    else if (sa_equal(name, "%DO")) pattern = "%DO;\n\t|\n%END;";
    else if (sa_equal(name, "%IF")) pattern = "%IF | %THEN %DO;\n\t|\n%END;";
    else if (sa_equal(name, "%LET")) pattern = "%LET |=|;";
    else if (!(pattern = sa_function_template(name))) return 0;
    return render_snippet(pattern, eol, indent, settings, out);
}
static int at_line_end(const SaDoc *d, size_t pos) {
    while (pos < d->length && (d->text[pos] == ' ' || d->text[pos] == '\t')) ++pos;
    return pos == d->length || d->text[pos] == '\r' || d->text[pos] == '\n';
}
static int comment_needs_semicolon(const SaDoc *d, size_t first, size_t pos) {
    size_t marker = first, stars; int t, decorated;
    if (first >= pos) return 0;
    t = sa_token_at(d, first);
    /* Only a statement comment which STARTS on this line qualifies. Asterisks
       in expressions, strings, block comments, or continuation lines do not. */
    if (t < 0 || d->tokens[t].kind != SA_COMMENT || d->tokens[t].start != first) return 0;
    if (d->text[marker] == '%') ++marker;
    if (marker >= pos || d->text[marker] != '*') return 0;
    if (d->tokens[t].closed && d->tokens[t].end <= pos) return 0;
    if (!at_line_end(d, pos)) return 0;
    if (first == marker && sas_statement_banner_border(d->text + first, pos - first, SAS_MIN_BANNER_EQUALS, 0)) return 0;
    stars = marker; while (stars < pos && d->text[stars] == '*') ++stars;
    decorated = stars - marker >= 2 || (stars < pos && (d->text[stars] == '=' || d->text[stars] == '-'));
    /* A decorated section heading must close before any SAS code below it.
       An ordinary pre-existing multiline comment retains its later ';'. */
    if (d->tokens[t].closed && !decorated) return 0;
    return 1;
}
static int statement_needs_semicolon(const SaDoc *d, size_t start, size_t end, size_t pos, int aggressive) {
    int first, last, arg, depth = 0;
    if (start == end || !at_line_end(d, pos)) return 0;
    first = sa_token_at(d, start);
    if (first < 0 || d->tokens[first].start != start || !d->tokens[first].statement_entry) return 0;
    last = token_starting_at_or_before(d, end - 1);
    if (last <= first || d->tokens[last].end != end || d->tokens[last].kind >= SA_COMMENT ||
        sa_token_is(d, next_code(d, last), ";")) return 0;
    arg = next_code(d, first);
    if (sa_token_is(d, first, "%let")) {
        int equals = next_code(d, arg);
        if (!name_word(d, arg) || !sa_token_is(d, equals, "=") || next_code(d, equals) > last) return 0;
    } else if (sa_token_is(d, first, "libname") || sa_token_is(d, first, "filename")) {
        int path = next_code(d, arg);
        if (sa_token_is(d, first, "filename") && sa_token_is(d, path, "disk"))
            path = next_code(d, path);
        if (!aggressive && (!name_word(d, arg) || path != last ||
            d->tokens[last].kind != SA_STRING ||
            (d->text[d->tokens[last].start] != '"' && d->text[d->tokens[last].start] != '\''))) return 0;
    } else if (sa_token_is(d, first, "ods")) {
        return sa_token_is(d, arg, "rtf") && sa_token_is(d, last, "close") && next_code(d, arg) == last;
    } else if (!sa_token_is(d, first, "%put")) {
        return 0;
    }
    for (int t = arg; t <= last; ++t) {
        if (sa_token_is(d, t, ";")) return 0;
        if (sa_token_is(d, t, "(")) ++depth;
        if (sa_token_is(d, t, ")") && --depth < 0) return 0;
    }
    return depth == 0;
}
static int empty_step(const SaDoc *d, int next, size_t caret) {
    /* In an existing program the parser also records an implicit end at the
       next DATA/PROC. Insert only into an empty step, before a new statement
       boundary or at EOF. Never put a closer ahead of an existing body. */
    if (!at_line_end(d, caret)) return 0;
    if (sa_token_is(d, next, "data")) return !sa_token_is(d, next_code(d, next), "=");
    return next == d->nt || sa_token_is(d, next, "proc") ||
        sa_token_is(d, next, "%end") || sa_token_is(d, next, "%mend");
}
static const char *step_closer(const SaDoc *d, const SaBlock *block, int header_end, size_t caret) {
    static const char *const run_procs[] = {
        "CONTENTS", "FREQ", "MEANS", "PRINT", "REPORT", "SORT", "SUMMARY", "TRANSPOSE"
    };
    size_t i;
    int next = next_code(d, header_end);
    while (sa_token_is(d, next, ";")) next = next_code(d, next);
    if (!empty_step(d, next, caret)) return "";
    if (block->kind == SA_STEP) return "RUN;";
    if (sa_equal(block->name, "SQL") || sa_equal(block->name, "DATASETS")) return "QUIT;";
    for (i = 0; i < sizeof(run_procs) / sizeof(run_procs[0]); ++i)
        if (sa_equal(block->name, run_procs[i])) return "RUN;";
    return "";
}
static size_t copy_line_indent(const SaDoc *d, size_t pos, char *indent, size_t capacity) {
    size_t line = pos, first;
    while (line && d->text[line - 1] != '\n' && d->text[line - 1] != '\r') --line;
    if (!line && pos >= 3 && !memcmp(d->text, "\xEF\xBB\xBF", 3)) line = 3;
    first = line;
    while (first < pos && (d->text[first] == ' ' || d->text[first] == '\t')) ++first;
    if (first - line >= capacity) return (size_t)-1;
    span(d->text, line, first, indent, capacity);
    return first;
}
static int standalone_statement_start(const SaDoc *d, int first) {
    char indent[201];
    if (first < 0 || !d->tokens[first].statement_entry ||
        copy_line_indent(d, d->tokens[first].start, indent, sizeof(indent)) != d->tokens[first].start) return 0;
    /* A semicolon inside an unfinished expression must not make a nested
       statement look like a new standalone statement. */
    for (int b = 0; b < d->nb; ++b)
        if (d->blocks[b].kind == SA_PAREN && d->blocks[b].open < first &&
            (d->blocks[b].close < 0 || d->blocks[b].close >= first)) return 0;
    return 1;
}

static int attached_token(const SaDoc *d, int t) {
    return t > 0 && t < d->nt && d->tokens[t - 1].end == d->tokens[t].start;
}

/* A name part may concatenate literal text and macro references. Consume one
   delimiter dot after each variable, leaving a second dot as a qualifier. */
static int data_name_part_end(const SaDoc *d, int first) {
    int t = first;
    if (first >= d->nt) return -1;
    do {
        if (d->tokens[t].kind == SA_WORD && (t != first || name_word(d, t))) {
            ++t;
        } else {
            int variable = t;
            while (sa_token_is(d, variable, "&") && attached_token(d, variable + 1)) ++variable;
            if (d->tokens[variable].kind != SA_VAR ||
                isdigit((unsigned char)d->text[d->tokens[variable].start + 1])) break;
            t = variable + 1;
            if (attached_token(d, t) && sa_token_is(d, t, ".")) ++t;
        }
    } while (attached_token(d, t));
    return t > first ? t - 1 : -1;
}

static int data_name_has_qualifier(const SaDoc *d, int part_end) {
    return attached_token(d, part_end + 1) && sa_token_is(d, part_end + 1, ".");
}

static int data_body_starts(const SaDoc *d, int first) {
    static const char *const body_statements[] = {
        "SET", "MERGE", "UPDATE", "MODIFY", "INPUT", "INFILE", "LENGTH", "ATTRIB",
        "FORMAT", "INFORMAT", "LABEL", "RETAIN", "ARRAY", "IF", "SELECT", "DO",
        "WHERE", "KEEP", "DROP", "RENAME", "BY", "OUTPUT", "DATALINES", "DATALINES4",
        "CARDS", "CARDS4", "RUN", "QUIT"
    };
    int arg = next_code(d, first);
    if ((name_word(d, first) && sa_token_is(d, arg, "=")) ||
        (sa_token_is(d, first, "call") && name_word(d, arg) && sa_token_is(d, next_code(d, arg), "("))) return 1;
    for (size_t i = 0; i < sizeof(body_statements) / sizeof(body_statements[0]); ++i)
        if (sa_token_is(d, first, body_statements[i])) return 1;
    return 0;
}

static int data_header_block(const SaDoc *d, size_t start, size_t end, size_t pos, int last) {
    int first = sa_token_at(d, start), name_end, next, block;
    if (!sa_token_is(d, first, "data") || d->incomplete || last <= first ||
        d->tokens[last].end != end || !at_line_end(d, pos) || !standalone_statement_start(d, first)) return -1;
    name_end = data_name_part_end(d, next_code(d, first));
    if (data_name_has_qualifier(d, name_end)) {
        if (!attached_token(d, name_end + 2)) return -1;
        name_end = data_name_part_end(d, name_end + 2);
    }
    if (name_end != last) return -1;

    next = next_code(d, last);
    if (sa_token_is(d, next, ";")) return -1;
    /* These macro statements do not emit a dataset name. Look past them for
       the next SAS statement before deciding whether the header continues. */
    while (sa_token_is(d, next, "%let") || sa_token_is(d, next, "%put") ||
        sa_token_is(d, next, "%local") || sa_token_is(d, next, "%global")) {
        do { next = next_code(d, next); } while (next < d->nt && !sa_token_is(d, next, ";"));
        if (next == d->nt) return -1;
        next = next_code(d, next);
    }
    if (sa_token_is(d, next, ";") || data_name_has_qualifier(d, data_name_part_end(d, next))) return -1;
    /* A subsequent dataset name or option list may still belong to the header.
       When there is existing code, require a recognisable body or step boundary. */
    if (!empty_step(d, next, pos) && !data_body_starts(d, next)) return -1;
    block = sa_block_at(d, end);
    return block >= 0 && d->blocks[block].kind == SA_STEP && d->blocks[block].open == first ? block : -1;
}

static int drop_needs_semicolon(const SaDoc *d, int first, int last, size_t end, size_t pos, int *open_paren) {
    if (!sa_token_is(d, first, "drop") || d->incomplete || last <= first || d->tokens[last].end != end ||
        !at_line_end(d, pos) || !standalone_statement_start(d, first) || sa_token_is(d, next_code(d, last), ";")) return 0;
    int block = sa_block_at(d, d->tokens[first].start);
    while (block >= 0 && d->blocks[block].kind != SA_STEP) {
        if (d->blocks[block].kind == SA_PROC || d->blocks[block].kind == SA_MACRO) return 0;
        block = d->blocks[block].parent;
    }
    if (block < 0) return 0;

    int arg = next_code(d, first);
    int wrapped = arg == first + 1 && sa_token_is(d, arg, "(") && sa_token_is(d, last, ")");
    int limit = wrapped ? last : last + 1;
    int t = wrapped ? next_code(d, arg) : arg;
    if (t >= limit) return 0;
    while (t < limit) {
        int name = data_name_part_end(d, t);
        if (name < t || name >= limit) return 0;
        t = next_code(d, name);
        if (t >= limit) break;
        if (sa_token_is(d, t, ":")) {
            t = next_code(d, t);
        } else if (sa_token_is(d, t, "-")) {
            t = next_code(d, t);
            if (sa_token_is(d, t, "-")) t = next_code(d, t);
            else if ((sa_token_is(d, t, "numeric") || sa_token_is(d, t, "character")) &&
                sa_token_is(d, next_code(d, t), "-")) t = next_code(d, next_code(d, t));
            name = data_name_part_end(d, t);
            if (name < t || name >= limit) return 0;
            t = next_code(d, name);
        }
    }
    if (wrapped) *open_paren = arg;
    else if (!empty_step(d, t, pos) && !data_body_starts(d, t)) return 0;
    return 1;
}

static int include_quoted_value(const SaDoc *d, int t) {
    return t >= 0 && t < d->nt && d->tokens[t].kind == SA_STRING && d->tokens[t].closed &&
        d->tokens[t].end - d->tokens[t].start > 2 &&
        (d->text[d->tokens[t].start] == '"' || d->text[d->tokens[t].start] == '\'');
}
static int include_file_atom(const SaDoc *d, int t) {
    return name_word(d, t) || include_quoted_value(d, t);
}
enum { INC_FLAG = 1, INC_ENCODING, INC_LENGTH, INC_FORMAT };
static int include_option_kind(const SaDoc *d, int t) {
    static const char *const flags[] = {"SOURCE2", "BLOCK", "NOBLOCK", "BYTE", "MESSAGE", "EOFCONNECT", "IGNOREDOSEOF", "NOTAB"};
    for (size_t i = 0; i < sizeof(flags) / sizeof(flags[0]); ++i)
        if (sa_token_is(d, t, flags[i])) return INC_FLAG;
    if (sa_token_is(d, t, "ENCODING")) return INC_ENCODING;
    if (sa_token_is(d, t, "S2") || sa_token_is(d, t, "LRECL") ||
        sa_token_is(d, t, "BLKSIZE") || sa_token_is(d, t, "BLK")) return INC_LENGTH;
    if (sa_token_is(d, t, "RECFM")) return INC_FORMAT;
    return 0;
}
/* %INCLUDE / %INC take external file sources, not a macro argument list.
   Complete recognizable file and option forms, including a continued line. */
static int include_needs_semicolon(const SaDoc *d, size_t end, size_t pos) {
    int last, first, t, next, sources = 0, options = 0;
    if (!end || d->incomplete || !at_line_end(d, pos)) return 0;
    last = token_starting_at_or_before(d, end - 1);
    if (last < 0 || d->tokens[last].end != end || d->tokens[last].kind >= SA_COMMENT ||
        sa_token_is(d, last, ";")) return 0;
    next = next_code(d, last);
    if (sa_token_is(d, next, ";") || sa_token_is(d, next, "/") || sa_token_is(d, next, "(") ||
        sa_token_is(d, next, ",") || include_quoted_value(d, next)) return 0;
    for (first = last; first >= 0 && !d->tokens[first].statement_entry; --first)
        if (sa_token_is(d, first, ";")) return 0;
    if ((!sa_token_is(d, first, "%include") && !sa_token_is(d, first, "%inc")) ||
        !standalone_statement_start(d, first)) return 0;
    t = next_code(d, first);
    while (t <= last && !sa_token_is(d, t, "/")) {
        int fileref = name_word(d, t);
        if (!include_file_atom(d, t)) return 0;
        ++sources;
        t = next_code(d, t);
        if (fileref && sa_token_is(d, t, "(")) {
            t = next_code(d, t);
            if (!include_file_atom(d, t)) return 0;
            while (t <= last && include_file_atom(d, t)) {
                t = next_code(d, t);
                if (sa_token_is(d, t, ",")) {
                    t = next_code(d, t);
                    if (!include_file_atom(d, t)) return 0;
                }
            }
            if (t > last || !sa_token_is(d, t, ")")) return 0;
            t = next_code(d, t);
        }
    }
    if (!sources) return 0;
    if (t <= last) {
        t = next_code(d, t); /* Skip '/'. */
        while (t <= last) {
            int option = include_option_kind(d, t);
            if (!option) return 0;
            ++options;
            t = next_code(d, t);
            if (option == INC_FLAG) continue;
            if (!sa_token_is(d, t, "=")) return 0;
            t = next_code(d, t);
            if (t > last) return 0;
            if (option == INC_ENCODING && !include_quoted_value(d, t)) return 0;
            if (option == INC_LENGTH && (d->tokens[t].kind != SA_WORD ||
                !isdigit((unsigned char)d->text[d->tokens[t].start]))) return 0;
            if (option == INC_FORMAT && !name_word(d, t)) return 0;
            t = next_code(d, t);
        }
        if (!options || include_option_kind(d, next)) return 0;
    }
    return 1;
}
/* Match the final ')' to its own macro call, even across argument lines.
   Reuse the lexer's distinction between invocation and macro expressions. */
static int macro_call_needs_semicolon(const SaDoc *d, size_t end, size_t pos) {
    int last, caller, depth = 0;
    if (!end || d->incomplete || !at_line_end(d, pos)) return 0;
    last = token_starting_at_or_before(d, end - 1);
    if (!sa_token_is(d, last, ")") || d->tokens[last].end != end ||
        sa_token_is(d, next_code(d, last), ";")) return 0;
    for (int t = last; t >= 0; --t) {
        if (!d->tokens[t].closed || d->tokens[t].kind == SA_DATA || sa_token_is(d, t, ";")) return 0;
        if (sa_token_is(d, t, ")")) ++depth;
        else if (sa_token_is(d, t, "(") && --depth == 0) {
            caller = previous_code(d, t);
            if (caller < 0 || d->tokens[caller].kind != SA_MACWORD ||
                !macro_parameter_list(d, caller) || !standalone_statement_start(d, caller)) return 0;
            return 1;
        }
    }
    return 0;
}
int sa_enter(const SaDoc *d, size_t pos, const char *eol, SaIndent settings, int structure, int semicolon, SaEdit *out) {
    size_t end = pos, i; char indent[201], close[180] = "", *s; int t = -1, b = -1, semi = 0, extra = 0, j, drop_open = -1;
    memset(out, 0, sizeof(*out)); if (pos > d->length) return 0;
    i = copy_line_indent(d, pos, indent, sizeof(indent));
    if (i == (size_t)-1) return 0;
    semi = semicolon && comment_needs_semicolon(d, i, pos);
    if (sa_context(d, pos) && !semi) return 0;
    while (end > i && white(d->text[end - 1])) --end;
    if (semicolon && !semi) semi = statement_needs_semicolon(d, i, end, pos, semicolon == 2);
    if (semicolon && !semi && end > i) semi = include_needs_semicolon(d, end, pos);
    if (semicolon && !semi && end > i) semi = macro_call_needs_semicolon(d, end, pos);
    for (j = 0; j < d->nt; ++j) if (d->tokens[j].end <= end && d->tokens[j].start >= i && d->tokens[j].kind < SA_STRING) t = j;
    if (semicolon && !semi) {
        b = data_header_block(d, i, end, pos, t);
        semi = b >= 0 || drop_needs_semicolon(d, sa_token_at(d, i), t, end, pos, &drop_open);
    }
    if (structure && t > 0 && d->tokens[t].end == end && d->tokens[t].kind == SA_WORD &&
        d->tokens[t - 1].start == i && d->tokens[t - 1].statement_entry && sa_token_is(d, t - 1, "PROC") &&
        empty_step(d, next_code(d, t), pos)) {
        for (j = 0; sa_procedures[j].name; ++j) {
            if (sa_token_is(d, t, sa_procedures[j].name))
                return render_snippet(sa_procedures[j].pattern, eol, indent, settings, out);
        }
    }
    if (semicolon && t >= 0 && d->tokens[t].end == end && !sa_token_is(d, t, ";")) {
        int first = sa_token_at(d, i);
        if (first == t && (sa_token_is(d, t, "run") || sa_token_is(d, t, "quit") || sa_token_is(d, t, "end") || sa_token_is(d, t, "%end"))) semi = 1;
        if (semicolon == 2 && first >= 0 && (sa_token_is(d, first, "set") || sa_token_is(d, first, "merge") || sa_token_is(d, first, "by"))) {
            int depth = 0;
            for (j = first; j <= t; ++j) { if (sa_token_is(d, j, "(")) ++depth; if (sa_token_is(d, j, ")")) --depth; }
            if (!depth) semi = 1;
        }
    }
    if (b < 0 && sa_token_is(d, t, ";")) {
        for (j = 0; j < d->nb; ++j) {
            int k = d->blocks[j].kind;
            int first_semi = d->blocks[j].open;
            if (k == SA_PAREN || d->tokens[d->blocks[j].open].start >= pos) continue;
            while (first_semi < d->nt && !sa_token_is(d, first_semi, ";")) ++first_semi;
            if (first_semi != t) continue;
            if (d->blocks[j].close >= 0 && d->blocks[j].close < t) continue;
            b = j;
        }
    }
    if (b >= 0) {
        const SaBlock *v = &d->blocks[b]; extra = 1;
        if (v->kind == SA_STEP || v->kind == SA_PROC) {
            if (copy_line_indent(d, d->tokens[v->open].start, indent, sizeof(indent)) == (size_t)-1) return 0;
            if (structure) strcpy(close, step_closer(d, v, t, pos));
        } else if (structure && v->close < 0) {
            if (v->kind == SA_MACRO) sprintf(close, "%%MEND %s;", v->name);
            else if (v->kind == SA_MDO) strcpy(close, "%END;");
            else if (v->kind == SA_DO || v->kind == SA_SELECT) strcpy(close, "END;");
        }
    }
    if (!valid_indent(settings)) return 0;
    size_t args_start = 0, args_length = 0;
    if (drop_open >= 0) {
        args_start = d->tokens[drop_open].end;
        size_t args_end = d->tokens[t].start;
        while (args_start < args_end && white(d->text[args_start])) ++args_start;
        while (args_end > args_start && white(d->text[args_end - 1])) --args_end;
        args_length = args_end - args_start;
    }
    s = calloc(1, 2048 + args_length); if (!s) return 0;
    i = 0;
    if (drop_open >= 0) {
        s[i++] = ' ';
        memcpy(s + i, d->text + args_start, args_length);
        i += args_length;
        out->replace_before = pos - d->tokens[drop_open - 1].end;
    }
    i += sprintf(s + i, "%s%s%s", semi ? ";" : "", eol, indent);
    if (extra) i += write_indent_step(s + i, indent, settings);
    out->caret = i;
    if (*close) i += sprintf(s + i, "%s%s%s", eol, indent, close);
    s[i] = 0; out->text = s; return 1;
}
/* Return the physical line start only when this token follows just indentation. */
static size_t leading_start(const SaDoc *d, size_t pos) {
    while (pos && (d->text[pos - 1] == ' ' || d->text[pos - 1] == '\t')) --pos;
    if (pos == 3 && !memcmp(d->text, "\xef\xbb\xbf", 3)) return pos;
    return !pos || d->text[pos - 1] == '\r' || d->text[pos - 1] == '\n' ? pos : (size_t)-1;
}

typedef struct {
    size_t name_start, name_end, after_value_space;
    size_t split_start, indent_start, indent_length;
    int line, separator_line, parameter_list, indent_column, indent_step;
    int column, padding, space_after, indent_from;
} SaAssignmentAlignment;

static int inline_call_is_value(const SaDoc *d, int opening, size_t selection_start) {
    int caller = previous_code(d, opening);
    if (d->tokens[caller].start <= selection_start) return 0;
    if (sa_token_is(d, previous_code(d, caller), "=")) return 1;
    int low = 0, high = d->nb;
    while (low < high) {
        int middle = low + (high - low) / 2;
        if (d->blocks[middle].open < opening) low = middle + 1;
        else high = middle;
    }
    if (low >= d->nb || d->blocks[low].open != opening) return 0;
    for (int parent = d->blocks[low].parent; parent >= 0; parent = d->blocks[parent].parent)
        if (d->blocks[parent].kind == SA_PAREN) return 1;
    return 0;
}

char *sa_align_assignments(const SaDoc *d, size_t start, size_t end, const char *eol, SaIndent settings) {
    SaAssignmentAlignment *items = NULL;
    char *out = NULL;
    int count = 0, capacity = 0, line = -1, indent_column = 0;
    size_t length, cursor, written = 0, indent_start = 0, indent_end = 0;
    size_t eol_length = strlen(eol);

    if (start >= end || end > d->length || !valid_indent(settings)) return NULL;
    int t = token_starting_at_or_before(d, start);
    if (t < 0 || d->tokens[t].start < start) ++t;
    for (; t + 1 < d->nt && d->tokens[t].start < end; ++t) {
        const SaToken *first = &d->tokens[t];
        int name_index = t;
        if (first->parameter_list <= 0) {
            if (first->kind != SA_MACWORD || first->let_text || !sa_token_is(d, t, "%let")) continue;
            if (!first->statement_entry) {
                int previous = previous_code(d, t);
                if (!sa_token_is(d, previous, "%then") && !sa_token_is(d, previous, "%else")) continue;
            }
            ++name_index;
        }
        if (!name_word(d, name_index) || !sa_token_is(d, name_index + 1, "=")) continue;
        const SaToken *name = &d->tokens[name_index], *equals = name + 1;
        if (equals->line != first->line || equals->end > end) continue;

        if (first->line != line) {
            line = first->line;
            indent_start = first->start;
            while (indent_start && d->text[indent_start - 1] != '\r' && d->text[indent_start - 1] != '\n')
                --indent_start;
            if (!indent_start && d->length >= 3 && !memcmp(d->text, "\xef\xbb\xbf", 3)) indent_start = 3;
            indent_column = 0;
            for (indent_end = indent_start; d->text[indent_end] == ' ' || d->text[indent_end] == '\t'; ++indent_end)
                indent_column = advance_column(indent_column, d->text[indent_end], settings.tab_width);
        }
        size_t split_start = (size_t)-1;
        int separator_line = -1, indent_step = 0;
        if (first->parameter_list > 0) {
            int opening = first->parameter_list - 1;
            separator_line = d->tokens[previous_code(d, t)].line;
            if (first->start != indent_end) {
                if (d->tokens[opening].line == line) {
                    /* Keep inline calls that form part of a selected value together. */
                    if (inline_call_is_value(d, opening, start)) continue;
                    indent_step = settings.width;
                }
                split_start = first->start;
                while (split_start > start && (d->text[split_start - 1] == ' ' || d->text[split_start - 1] == '\t'))
                    --split_start;
            }
        } else if (first->start != indent_end) continue;

        size_t p = name->start;
        while (p < name->end && (unsigned char)d->text[p] < 128) ++p;
        if (p != name->end) continue;
        size_t value_start = equals->end;
        while (value_start < d->length && (d->text[value_start] == ' ' || d->text[value_start] == '\t')) ++value_start;
        int space_after = value_start < d->length && !white(d->text[value_start]);
        if (space_after && value_start > end) continue;
        int column = indent_column;
        for (p = split_start == (size_t)-1 ? indent_end : name->start; p < name->end; ++p)
            column = advance_column(column, d->text[p], settings.tab_width);
        if (!grow((void **)&items, &capacity, count, sizeof(*items))) goto done;
        items[count++] = (SaAssignmentAlignment){
            .name_start = name->start, .name_end = name->end,
            .after_value_space = space_after ? value_start : equals->end,
            .split_start = split_start, .indent_start = indent_start, .indent_length = indent_end - indent_start,
            .line = line, .separator_line = separator_line, .parameter_list = first->parameter_list,
            .indent_column = indent_column, .indent_step = indent_step, .column = column, .space_after = space_after
        };
        t = name_index + 1;
    }

    length = end - start;
    for (int first = 0; first < count;) {
        const SaAssignmentAlignment *base = &items[first];
        int next = first + 1;
        while (next < count && items[next].parameter_list == base->parameter_list &&
            (items[next].line <= items[next - 1].line + 1 || items[next].line <= items[next].separator_line + 1)) ++next;
        if (next - first < 2) { first = next; continue; }

        int continuation = base->indent_column + base->indent_step;
        char step[240];
        size_t step_length = write_indent(step, base->indent_column, continuation, settings);
        int target = 0;
        for (int i = first; i < next; ++i) {
            SaAssignmentAlignment *item = &items[i];
            if (item->split_start != (size_t)-1) item->column += continuation - item->indent_column;
            if (item->column > target) target = item->column;
        }
        for (int i = first; i < next; ++i) {
            SaAssignmentAlignment *item = &items[i];
            item->padding = target - item->column + 1;
            length -= item->after_value_space - item->name_end;
            size_t inserted = (size_t)item->padding + 1 + item->space_after;
            if (item->split_start != (size_t)-1) {
                item->indent_from = first;
                length -= item->name_start - item->split_start;
                inserted += eol_length + base->indent_length + step_length;
            }
            if (inserted > SA_MAX_BYTES || length > SA_MAX_BYTES - inserted) goto done;
            length += inserted;
        }
        first = next;
    }
    if (count < 2 || length > SA_MAX_BYTES - (d->length - (end - start))) goto done;
    out = malloc(length + 1);
    if (!out) goto done;
    cursor = start;
    for (int i = 0; i < count; ++i) {
        const SaAssignmentAlignment *item = &items[i];
        if (!item->padding) continue;
        if (item->split_start != (size_t)-1) {
            const SaAssignmentAlignment *base = &items[item->indent_from];
            memcpy(out + written, d->text + cursor, item->split_start - cursor);
            written += item->split_start - cursor;
            memcpy(out + written, eol, eol_length);
            written += eol_length;
            memcpy(out + written, d->text + base->indent_start, base->indent_length);
            written += base->indent_length;
            written += write_indent(out + written, base->indent_column, base->indent_column + base->indent_step, settings);
            cursor = item->name_start;
        }
        memcpy(out + written, d->text + cursor, item->name_end - cursor);
        written += item->name_end - cursor;
        memset(out + written, ' ', item->padding);
        written += item->padding;
        out[written++] = '=';
        if (item->space_after) out[written++] = ' ';
        cursor = item->after_value_space;
    }
    memcpy(out + written, d->text + cursor, end - cursor);
    out[length] = 0;
    if (length == end - start && !memcmp(out, d->text + start, length)) {
        free(out);
        out = NULL;
    }
done:
    free(items);
    return out;
}

static int select_item_column(const SaDoc *d, int select, int item, int base, size_t range_start, SaIndent settings) {
    size_t p, start = d->tokens[select].start, line_start = leading_start(d, start);
    if (line_start == (size_t)-1) return base + settings.width;
    if (line_start < range_start) {
        /* A selection may start below SELECT. Its indentation stays as typed. */
        base = 0;
        for (p = line_start; p < start; ++p) base = advance_column(base, d->text[p], settings.tab_width);
    }
    if (item >= d->nt || d->tokens[item].kind == SA_COMMENT || d->tokens[item].line != d->tokens[select].line)
        return base + settings.width;
    for (p = start; p < d->tokens[item].start; ++p) base = advance_column(base, d->text[p], settings.tab_width);
    return base;
}

static int ends_select_list(const SaDoc *d, int t) {
    return sa_token_is(d, t, ";") || sa_token_is(d, t, "FROM") || sa_token_is(d, t, "INTO") ||
        sa_token_is(d, t, "WHERE") || sa_token_is(d, t, "HAVING") || sa_token_is(d, t, "UNION") ||
        sa_token_is(d, t, "EXCEPT") || sa_token_is(d, t, "INTERSECT") ||
        ((sa_token_is(d, t, "ORDER") || sa_token_is(d, t, "GROUP")) && sa_token_is(d, next_code(d, t), "BY"));
}

/* Each open parenthesis has its own SELECT list. A comma inside SUM(a,b)
   or a subquery must not start an item in the enclosing list. */
static void align_select_items(const SaDoc *d, int *columns, size_t start, size_t end, SaIndent settings) {
    int anchors[1025], level = 0, sql = 0, expect_item = 0, modifier = -1, t;
    anchors[0] = -1;
    for (t = 0; t < d->nt && d->tokens[t].start < end; ++t) {
        const SaToken *tok = &d->tokens[t];
        int qualified;
        if (tok->kind == SA_COMMENT || t == modifier) continue;
        if (tok->statement_entry) {
            sql = tok->statement_entry == STATEMENT_SQL;
            level = expect_item = 0;
            anchors[0] = -1;
        }
        if (!sql) continue;
        if (sa_token_is(d, t, ")")) {
            if (level > 0) --level;
            expect_item = 0;
            continue;
        }
        if (level < 1025) {
            qualified = qualified_name(d, t) || (t && sa_token_is(d, t - 1, "."));
            if (!qualified && sa_token_is(d, t, "SELECT")) {
                int item = t + 1, anchor;
                if (sa_token_is(d, item, "DISTINCT") || sa_token_is(d, item, "ALL")) modifier = item++;
                anchor = select_item_column(d, t, item, columns[tok->line], start, settings);
                anchors[level] = anchor > 240 ? 240 : anchor;
                expect_item = 1;
                continue;
            }
            if (anchors[level] >= 0) {
                if (!qualified && ends_select_list(d, t)) anchors[level] = -1;
                else if (expect_item && leading_start(d, tok->start) != (size_t)-1) columns[tok->line] = anchors[level];
            }
        }
        if (sa_token_is(d, t, "(") && ++level < 1025) anchors[level] = -1;
        expect_item = sa_token_is(d, t, ",");
    }
}

char *sa_format(const SaDoc *d, size_t start, size_t end, SaIndent settings) {
    size_t a = start, u = 0, capacity; char *out; int j, line = 0, *depths;
    if (start > end || end > d->length) return NULL;
    if (!valid_indent(settings)) return NULL;
    capacity = end - start + (size_t)d->lines * 256 + 1;
    if (capacity > 32 * 1024 * 1024) return NULL;
    out = malloc(capacity); if (!out) return NULL;
    depths = calloc((size_t)d->lines + 1, sizeof(int)); if (!depths) { free(out); return NULL; }
    for (j = 0; j < d->nb; ++j) {
        SaBlock *v = &d->blocks[j]; int first, last;
        if (v->kind == SA_PAREN) continue;
        first = d->tokens[v->open].line + 1; last = v->close < 0 ? d->lines : d->tokens[v->close].line;
        if (last >= first) { ++depths[first]; --depths[last]; }
    }
    for (j = 1; j < d->lines; ++j) depths[j] += depths[j - 1];
    for (j = 0; j < d->lines; ++j) {
        int indent = depths[j] * settings.width;
        depths[j] = indent > 240 ? 240 : indent;
    }
    align_select_items(d, depths, start, end, settings);
    { size_t k; for (k = 0; k < start; ++k) if (d->text[k] == '\n' || (d->text[k] == '\r' && (k + 1 == start || d->text[k + 1] != '\n'))) ++line; }
    while (a < end) {
        size_t b = a, p; int protected_line;
        while (b < end && d->text[b] != '\r' && d->text[b] != '\n') ++b;
        p = a; while (p < b && (d->text[p] == ' ' || d->text[p] == '\t')) ++p;
        protected_line = sa_context(d, a) || (a && d->text[a - 1] != '\n' && d->text[a - 1] != '\r');
        if (!protected_line) {
            if (p < b) u += write_indent(out + u, 0, depths[line], settings);
            memcpy(out + u, d->text + p, b - p); u += b - p;
        } else { memcpy(out + u, d->text + a, b - a); u += b - a; }
        if (b < end) { out[u++] = d->text[b++]; if (out[u - 1] == '\r' && b < end && d->text[b] == '\n') out[u++] = d->text[b++]; }
        a = b;
        ++line;
    }
    free(depths); out[u] = 0; return out;
}
