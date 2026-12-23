#ifndef SAS_ENGINE_H
#define SAS_ENGINE_H
#include <stddef.h>
#define SA_MAX_BYTES (4 * 1024 * 1024)
#define SA_MAX_PARAMS 64
enum { SA_WORD, SA_MACWORD, SA_VAR, SA_PUNCT, SA_STRING, SA_COMMENT, SA_DATA };
enum { SA_STYLE_DEFAULT, SA_STYLE_STATEMENT, SA_STYLE_FUNCTION, SA_STYLE_IDENTIFIER, SA_STYLE_DATASET, SA_STYLE_COLUMN };
enum { SA_PAREN, SA_DO, SA_MDO, SA_MACRO, SA_SELECT, SA_STEP, SA_PROC };
enum { SA_SYM_MACRO, SA_SYM_VAR, SA_SYM_DATA, SA_SYM_PROC, SA_SYM_WORD };
typedef struct {
    size_t start, end;
    int line, kind;
    unsigned char closed, statement_entry, ends_macro_statement, let_text, text_argument;
    int reference_style;
    int parameter_list; /* Opening token + 1 for an argument, -1 for a formal parameter, 0 otherwise. */
} SaToken;
typedef struct { int kind, open, close, parent; char name[128]; } SaBlock;
typedef struct { char name[128], value[512]; int keyword; } SaParam;
typedef struct { char name[128]; int token, block, count, valid; SaParam params[SA_MAX_PARAMS]; } SaMacro;
typedef struct { char name[128]; int token, kind, definition; } SaSymbol;
typedef struct { int token, severity; char message[160]; } SaDiagnostic;
typedef struct {
    char *text; size_t length;
    SaToken *tokens; int nt, ct;
    SaBlock *blocks; int nb, cb;
    SaMacro *macros; int nm, cm;
    SaSymbol *symbols; int ns, cs;
    SaDiagnostic *diagnostics; int nd, cd;
    int incomplete, lines;
} SaDoc;
typedef struct {
    char *text;
    size_t starts[SA_MAX_PARAMS], ends[SA_MAX_PARAMS];
    int count;
    size_t caret, replace_before; /* Bytes before the insertion position that the edit replaces. */
} SaEdit;
int sa_parse(const char *text, size_t length, SaDoc *doc);
/* Lex a statement-aligned slice without building outlines, symbols or diagnostics for blocks. */
int sa_lex_references(const char *text, size_t length, int proc_sql, SaDoc *doc);
size_t sa_reference_restart(const SaDoc *doc, size_t unchanged_prefix, int *proc_sql);
void sa_free(SaDoc *doc);
int sa_equal(const char *a, const char *b);
int sa_token_is(const SaDoc *d, int t, const char *value);
int sa_contextual_style(const SaDoc *d, int token_index);
void sa_token_text(const SaDoc *d, int t, char *out, size_t capacity);
int sa_section_position(const char *text, size_t length, int require_statement);
int sa_context(const SaDoc *d, size_t position);
int sa_token_at(const SaDoc *d, size_t position);
int sa_block_at(const SaDoc *d, size_t position);
int sa_definition(const SaDoc *d, const char *name, int kind, size_t position);
int sa_macro_signature_equal(const SaMacro *a, const SaMacro *b);
int sa_skeleton(const SaMacro *macro, const char *eol, const char *indent, int terminate, SaEdit *out);
typedef struct { int width, tab_width, use_tabs; } SaIndent;
typedef struct { const char *name, *pattern; } SaProcedure;
extern const SaProcedure sa_procedures[];
const char *sa_function_template(const char *name);
int sa_snippet(const char *name, const char *eol, const char *indent, SaIndent settings, SaEdit *out);
int sa_enter(const SaDoc *d, size_t position, const char *eol, SaIndent settings, int structure, int semicolon, SaEdit *out);
char *sa_format(const SaDoc *d, size_t start, size_t end, SaIndent settings);
/* Align selected %LET assignments or put named macro arguments on aligned lines. */
char *sa_align_assignments(const SaDoc *d, size_t start, size_t end, const char *eol, SaIndent settings);
void sa_edit_free(SaEdit *edit);
#endif
