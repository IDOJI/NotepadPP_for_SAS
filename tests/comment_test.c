#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/sas_outline_parser.h"
#include "comment_fixture.h"
static int checks, failures;
static void check(int value, const char *name) {
    ++checks; if (!value) { ++failures; printf("FAIL: %s\n", name); }
}
static void example(const char *document, const char *selection, const char *expected, int result) {
    const char *found = strstr(document, selection);
    char *out = NULL;
    size_t length = 0;
    int actual;
    if (!found) { check(0, "selection fixture exists"); return; }
    actual = sas_comment_toggle(document, strlen(document), (size_t)(found - document),
        (size_t)(found - document) + strlen(selection), &out, &length);
    check(actual == result, selection);
    if (result > 0) check(out && length == strlen(expected) && !strcmp(out, expected), "exact replacement bytes");
    else check(!out && !length, "rejected selection has no replacement");
    free(out);
}
int main(void) {
    static const char *samples[] = {
        "data sample; x=1; run;", "%let v=1;\n%put &v;", "  x=1;\r\n\ty=2;\r\n", "x=1;\ry=2;",
        "put '\xED\x95\x9C\xEA\xB8\x80';", "put '\xC7\xD1';", "* existing statement comment;\nproc print; run;"
    };
    size_t i;
    for (i = 0; i < sizeof(samples)/sizeof(samples[0]); ++i) {
        char *commented = NULL, *restored = NULL; size_t n = 0, m = 0;
        check(sas_comment_toggle(samples[i], strlen(samples[i]), 0, strlen(samples[i]), &commented, &n) == SAS_COMMENT_ADDED,
            "comment code including line endings and Korean bytes");
        check(n == strlen(samples[i]) + 4 && !memcmp(commented + 2, samples[i], strlen(samples[i])), "all original bytes preserved");
        check(sas_comment_toggle(commented, n, 0, n, &restored, &m) == SAS_COMMENT_REMOVED &&
            m == strlen(samples[i]) && !memcmp(restored, samples[i], m), "toggle round trip restores exact bytes");
        free(commented); free(restored);
    }
    example("prefix; x=1; suffix;", "x=1;", "/*x=1;*/", SAS_COMMENT_ADDED);
    example("x=1;\n /* code */ \r\ny=2;", " /* code */ \r\n", "  code  \r\n", SAS_COMMENT_REMOVED);
    example("/**/", "/**/", "", SAS_COMMENT_REMOVED);
    example("/*a*/ x=1; /*b*/", "/*a*/ x=1; /*b*/", "/*a x=1; b*/", SAS_COMMENT_FLATTENED);
    example("x=1; /* existing */ y=2;", "x=1; /* existing */ y=2;", "/*x=1;  existing  y=2;*/", SAS_COMMENT_FLATTENED);
    example("x=1; /* don't change\n this body */ y=2;", "x=1; /* don't change\n this body */ y=2;", "/*x=1;  don't change\n this body  y=2;*/", SAS_COMMENT_FLATTENED);
    example("x=1; /**/ y=2;", "x=1; /**/ y=2;", "/*x=1;  y=2;*/", SAS_COMMENT_FLATTENED);
    example("x=1; /* first *//* second */", "x=1; /* first *//* second */", "/*x=1;  first  second */", SAS_COMMENT_FLATTENED);
    example("before; x=1; /* hidden */ y=2; after;", "x=1; /* hidden */ y=2;", "/*x=1;  hidden  y=2;*/", SAS_COMMENT_FLATTENED);
    example("x=1; /* partly selected */ y=2;", "x=1; /* partly", NULL, SAS_COMMENT_CONTEXT);
    example("x=1; /* unterminated", "x=1; /* unterminated", NULL, SAS_COMMENT_CONTEXT);
    example("x=1; */ y=2;", "x=1; */ y=2;", NULL, SAS_COMMENT_NESTED);
    example("x=1; /* nested /* inner */ outer */", "x=1; /* nested /* inner */ outer */", NULL, SAS_COMMENT_NESTED);
    example("put '/* literal */'; /* real */", "put '/* literal */'; /* real */", NULL, SAS_COMMENT_NESTED);
    example("* literal /* text */; x=1;", "* literal /* text */; x=1;", NULL, SAS_COMMENT_NESTED);
    example("datalines;\n/* raw */\n;\nrun;", "datalines;\n/* raw */\n;\nrun;", NULL, SAS_COMMENT_NESTED);
    example("put '*/';", "put '*/';", NULL, SAS_COMMENT_NESTED);
    example("%let x=%str(/* literal */); /* real */", "%let x=%str(/* literal */); /* real */", NULL, SAS_COMMENT_NESTED);
    example("%let x=%nrstr(%(/* literal */%));", "%let x=%nrstr(%(/* literal */%));", NULL, SAS_COMMENT_NESTED);
    example("%let x=%bquote(\n/* literal */);", "%let x=%bquote(\n/* literal */);", NULL, SAS_COMMENT_NESTED);
    example("%let x=%superq(/* literal */);", "/* literal */", NULL, SAS_COMMENT_CONTEXT);
    example("%foo(/* real */ x);", "%foo(/* real */ x);", "/*%foo( real  x);*/", SAS_COMMENT_FLATTENED);
    example("x= / /**/ * 2;", "x= / /**/ * 2;", "/*x= /  * 2;*/", SAS_COMMENT_FLATTENED);
    example("x=//**/*2;", "x=//**/*2;", NULL, SAS_COMMENT_NESTED);
    example("/* existing body */", "existing body", NULL, SAS_COMMENT_CONTEXT);
    example("put 'a''bc';", "bc", NULL, SAS_COMMENT_CONTEXT);
    example("* someone's description;\nx=1;", "x=1;", "/*x=1;*/", SAS_COMMENT_ADDED);
    example("* statement comment;", "statement comment", NULL, SAS_COMMENT_CONTEXT);
    example("%* macro comment;", "macro comment", NULL, SAS_COMMENT_CONTEXT);
    example("datalines;\nabc\n;\nrun;", "abc", NULL, SAS_COMMENT_CONTEXT);
    example("datalines4;\nabc\n;;;;\nrun;", "run;", "/*run;*/", SAS_COMMENT_ADDED);
    example("/* comment */ x=1;", "x=1;", "/*x=1;*/", SAS_COMMENT_ADDED);
    example("/* comment */", "* comment */", NULL, SAS_COMMENT_CONTEXT);
    {
        char *out = NULL, *unwrapped = NULL, expected[1024]; size_t n = 0, m = 0;
        sprintf(expected, "/*%s*/", nested_comment_flat);
        check(sas_comment_toggle(nested_comment_original, strlen(nested_comment_original), 0, strlen(nested_comment_original), &out, &n) == SAS_COMMENT_FLATTENED,
            "user's OUTDAT selection flattens two complete inner comments");
        check(out && !strcmp(out, expected) && n == strlen(nested_comment_original) - 4,
            "only inner delimiter bytes change; Korean identifiers semicolons and CRLF are preserved");
        if (out) {
            check(sas_comment_toggle(out, n, 0, n, &unwrapped, &m) == SAS_COMMENT_REMOVED && !strcmp(unwrapped, nested_comment_flat),
                "a second toggle removes the outer comment while preserving the flattened content");
        }
        free(out); free(unwrapped);
    }
    {
        char *out = NULL; size_t n = 0;
        check(sas_comment_toggle("x", 1, 0, 0, &out, &n) == 0 && !out, "empty selection rejected");
        check(sas_comment_toggle("x", 1, 0, 2, &out, &n) == 0 && !out, "invalid range rejected");
        check(sas_comment_toggle("a\0b", 3, 0, 3, &out, &n) == 0 && !out, "embedded NUL cannot truncate replacement");
    }
    printf("SAS comment: %d checks, %d failures\n", checks, failures);
    return failures != 0;
}
