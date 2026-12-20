#include "../src/sas_outline_parser.h"
#include "../src/sas_heading.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "block_banner_fixture.h"
#include "statement_banner_fixture.h"
#include "two_line_banner_fixture.h"

static int failures = 0;
static int checks = 0;

#define CHECK(expression) do { \
    ++checks; \
    if (!(expression)) { \
        fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #expression); \
        ++failures; \
    } \
} while (0)

static SASOutline parse(const char *text)
{
    SASOutline outline;
    CHECK(sas_outline_parse(text, strlen(text), &outline));
    return outline;
}

static SASOutline parse_options(const char *text,
                                const SASOutlineOptions *options)
{
    SASOutline outline;
    CHECK(sas_outline_parse_with_options(text, strlen(text), options, &outline));
    return outline;
}

static void entry(const SASOutline *outline, size_t index, int kind,
                  const char *title, int line, int parent)
{
    CHECK(index < outline->count);
    if (index >= outline->count)
        return;
    CHECK(outline->entries[index].kind == kind);
    CHECK(strcmp(outline->entries[index].title, title) == 0);
    CHECK(outline->entries[index].line == line);
    CHECK(outline->entries[index].parent_index == parent);
}

static void ordinary_headings(void)
{
    const char *text =
        "*** Before any section;\r\n"
        "  *================;\r\n"
        "\t* Example Analysis  \r\n"
        "  *================;\r\n"
        "*----------------;\r\n"
        "%LET SUBJID=SUBJECT_ID;\r\n"
        "\r\n"
        "********** Table Example summary (TOTAL);\r\n"
        "*===;\r\n"
        "* Example Analysis;\r\n"
        "*===;\r\n"
        "** Last table;";
    SASOutline outline = parse(text);
    CHECK(outline.count == 5);
    entry(&outline, 0, SAS_OUTLINE_SUBSECTION, "Before any section", 0, -1);
    entry(&outline, 1, SAS_OUTLINE_SECTION, "Example Analysis", 2, -1);
    entry(&outline, 2, SAS_OUTLINE_SUBSECTION,
          "Table Example summary (TOTAL)", 7, 1);
    entry(&outline, 3, SAS_OUTLINE_SECTION, "Example Analysis", 9, -1);
    entry(&outline, 4, SAS_OUTLINE_SUBSECTION, "Last table", 11, 3);
    sas_outline_free(&outline);
    CHECK(outline.count == 0 && outline.entries == NULL);
    sas_outline_free(&outline);
}

static void line_endings_and_bom(void)
{
    SASOutline outline = parse("\357\273\277*===;\r* A;\r*===;\r** B;");
    CHECK(outline.count == 2);
    entry(&outline, 0, SAS_OUTLINE_SECTION, "A", 1, -1);
    entry(&outline, 1, SAS_OUTLINE_SUBSECTION, "B", 3, 0);
    sas_outline_free(&outline);
    outline = parse("*===;\n* Empty section\n*===;");
    CHECK(outline.count == 1);
    entry(&outline, 0, SAS_OUTLINE_SECTION, "Empty section", 1, -1);
    sas_outline_free(&outline);
}

static void reject_separators_and_malformed_banners(void)
{
    SASOutline outline = parse(
        "*******;\n"
        "** --- == **;\n"
        "*===;\n"
        "* ;\n"
        "*===;\n"
        "*===;\n"
        "* Incomplete;\n"
        "*--;\n"
        "*===;\n"
        "* Separated;\n"
        "\n"
        "*===;\n"
        "*** title; x=1;\n"
        "x=2**3;\n"
        "* Ordinary comment;\n");
    CHECK(outline.count == 0);
    sas_outline_free(&outline);
}

static void comments_and_strings(void)
{
    SASOutline outline = parse(
        "/* block comment\n"
        "*===;\n* Fake block;\n*===;\n"
        "*** fake block table;\n"
        "*/\n"
        "title 'first line with '' escaped quote\n"
        "*===;\n* Fake string;\n*===;\n"
        "*** fake quoted table;\n"
        "last line';\n"
        "title \"first \"\" escaped quote\n"
        "*** fake double-quoted table;\n"
        "last\";\n"
        "* ordinary multiline comment\n"
        "*** fake comment table;\n"
        "%* macro multiline comment\n"
        "*** fake macro table;\n"
        "*** Real table;\n");
    CHECK(outline.count == 1);
    entry(&outline, 0, SAS_OUTLINE_SUBSECTION, "Real table", 19, -1);
    sas_outline_free(&outline);
}

static void lexical_recovery(void)
{
    SASOutline outline = parse(
        "x = 1\n"
        "**2;\n"
        "/* comment */\n"
        "*===;\n"
        "* A title with apostrophe's and \"quotes\"\n"
        "*===;\n"
        "** Table's \"quoted\" title;\n"
        "x='/* and ; and * are string text'; /* trailing */\n"
        "** Works after code;\n");
    CHECK(outline.count == 3);
    entry(&outline, 0, SAS_OUTLINE_SECTION,
          "A title with apostrophe's and \"quotes\"", 4, -1);
    entry(&outline, 1, SAS_OUTLINE_SUBSECTION,
          "Table's \"quoted\" title", 6, 0);
    entry(&outline, 2, SAS_OUTLINE_SUBSECTION, "Works after code", 8, 0);
    sas_outline_free(&outline);
}

static void inline_data(void)
{
    SASOutline outline = parse(
        "data sample;\n"
        "input value $;\n"
        "datalines;\n"
        "*===;\n* Fake raw data;\n*===;\n"
        "*** fake raw data;\n"
        ";\n"
        "** After data;\n"
        "cards4 ;\n"
        ";\n"
        "*** still raw data;\n"
        ";;;;\n"
        "** After data4;");
    CHECK(outline.count == 2);
    entry(&outline, 0, SAS_OUTLINE_SUBSECTION, "After data", 8, -1);
    entry(&outline, 1, SAS_OUTLINE_SUBSECTION, "After data4", 13, -1);
    sas_outline_free(&outline);
}

static void boundaries_and_growth(void)
{
    SASOutline outline;
    char text[4096];
    char title[40];
    size_t offset = 0;
    int i;
    CHECK(sas_outline_parse(NULL, 0, &outline));
    CHECK(outline.count == 0 && outline.entries == NULL);
    CHECK(!sas_outline_parse(NULL, 1, &outline));
    CHECK(outline.count == 0 && outline.entries == NULL);
    CHECK(!sas_outline_parse("", 0, NULL));
    CHECK(sas_outline_parse("** A;ignored suffix", 5, &outline));
    entry(&outline, 0, SAS_OUTLINE_SUBSECTION, "A", 0, -1);
    sas_outline_free(&outline);
    sas_outline_free(NULL);
    for (i = 0; i < 100; ++i)
        offset += (size_t)sprintf(text + offset, "** Table %d;\n", i);
    CHECK(sas_outline_parse(text, offset, &outline));
    CHECK(outline.count == 100);
    for (i = 0; i < 100; ++i) {
        sprintf(title, "Table %d", i);
        entry(&outline, (size_t)i, SAS_OUTLINE_SUBSECTION, title, i, -1);
    }
    sas_outline_free(&outline);
}

static size_t marker(char *text, char value, int count)
{
    memset(text, value, (size_t)count);
    text[count] = '\0';
    return (size_t)count;
}

static void configured_threshold_boundaries(void)
{
    const int thresholds[] = {3, 4, 10, 30};
    char text[512];
    size_t i;
    int upper_delta;
    int lower_delta;
    for (i = 0; i < sizeof(thresholds) / sizeof(thresholds[0]); ++i) {
        SASOutlineOptions options;
        options.section_min_equals = thresholds[i];
        options.subsection_min_stars = thresholds[i];
        for (upper_delta = -1; upper_delta <= 1; ++upper_delta) {
            for (lower_delta = -1; lower_delta <= 1; ++lower_delta) {
                SASOutline outline;
                size_t n = 0;
                int accepted = upper_delta >= 0 && lower_delta >= 0;
                text[n++] = '*';
                n += marker(text + n, '=', thresholds[i] + upper_delta);
                n += (size_t)sprintf(text + n, ";\n* Boundary;\n*");
                n += marker(text + n, '=', thresholds[i] + lower_delta);
                sprintf(text + n, ";\n");
                outline = parse_options(text, &options);
                CHECK(outline.count == (size_t)accepted);
                if (accepted)
                    entry(&outline, 0, SAS_OUTLINE_SECTION, "Boundary", 1, -1);
                sas_outline_free(&outline);
            }
        }
        for (upper_delta = -1; upper_delta <= 1; ++upper_delta) {
            SASOutline outline;
            size_t n = marker(text, '*', thresholds[i] + upper_delta);
            sprintf(text + n, " Boundary;\n");
            outline = parse_options(text, &options);
            CHECK(outline.count == (size_t)(upper_delta >= 0));
            if (upper_delta >= 0)
                entry(&outline, 0, SAS_OUTLINE_SUBSECTION, "Boundary", 0, -1);
            sas_outline_free(&outline);
        }
    }
}

static void marker_lengths_and_legacy_example(void)
{
    SASOutlineOptions options = {4, 4};
    SASOutline outline;
    char text[512];
    size_t n = 0;
    text[n++] = '*';
    n += marker(text + n, '=', 100);
    n += (size_t)sprintf(text + n, ";\n* Example Analysis\n*");
    n += marker(text + n, '=', 104);
    n += (size_t)sprintf(text + n,
        ";\n*-----------------------------------;\n"
        "%%LET SUBJID=SUBJECT_ID;\n\n");
    n += marker(text + n, '*', 10);
    sprintf(text + n, " Table Example summary (TOTAL);\n");
    outline = parse_options(text, &options);
    CHECK(outline.count == 2);
    entry(&outline, 0, SAS_OUTLINE_SECTION, "Example Analysis", 1, -1);
    entry(&outline, 1, SAS_OUTLINE_SUBSECTION,
          "Table Example summary (TOTAL)", 6, 0);
    sas_outline_free(&outline);

    outline = parse_options(
        "*==== Single-line title;\n"
        "* Ordinary comment;\n"
        "** Two stars;\n"
        "*** Three stars;\n"
        "**** Four stars;\n"
        "****************************** Thirty stars;\n", &options);
    CHECK(outline.count == 2);
    entry(&outline, 0, SAS_OUTLINE_SUBSECTION, "Four stars", 4, -1);
    entry(&outline, 1, SAS_OUTLINE_SUBSECTION, "Thirty stars", 5, -1);
    sas_outline_free(&outline);

    options.section_min_equals = 30;
    options.subsection_min_stars = 30;
    n = marker(text, '*', 100);
    sprintf(text + n, " More than configured maximum;\n");
    outline = parse_options(text, &options);
    CHECK(outline.count == 1);
    entry(&outline, 0, SAS_OUTLINE_SUBSECTION,
          "More than configured maximum", 0, -1);
    sas_outline_free(&outline);
}

static void option_validation_and_defaults(void)
{
    SASOutlineOptions options = {INT_MIN, 0};
    SASOutline outline = parse_options(
        "*===;\n* Minimum;\n*====;\n** Minimum table;", &options);
    char text[512];
    size_t n;
    CHECK(outline.count == 2);
    entry(&outline, 0, SAS_OUTLINE_SECTION, "Minimum", 1, -1);
    entry(&outline, 1, SAS_OUTLINE_SUBSECTION, "Minimum table", 3, 0);
    sas_outline_free(&outline);

    options.section_min_equals = INT_MAX;
    options.subsection_min_stars = INT_MAX;
    n = (size_t)sprintf(text, "*=============================;\n"
                            "* Too short;\n*=============================;\n*");
    n += marker(text + n, '=', 30);
    n += (size_t)sprintf(text + n, ";\n* Maximum;\n*");
    n += marker(text + n, '=', 31);
    n += (size_t)sprintf(text + n, ";\n");
    n += marker(text + n, '*', 29);
    n += (size_t)sprintf(text + n, " Too short;\n");
    n += marker(text + n, '*', 30);
    sprintf(text + n, " Maximum table;\n");
    outline = parse_options(text, &options);
    CHECK(outline.count == 2);
    entry(&outline, 0, SAS_OUTLINE_SECTION, "Maximum", 4, -1);
    entry(&outline, 1, SAS_OUTLINE_SUBSECTION, "Maximum table", 7, 0);
    sas_outline_free(&outline);

    options.section_min_equals = 0;
    options.subsection_min_stars = 6;
    outline = parse_options("*===;\n* Independent;\n*===;\n"
                            "***** Too short;\n****** Six;", &options);
    CHECK(outline.count == 2);
    entry(&outline, 1, SAS_OUTLINE_SUBSECTION, "Six", 4, 0);
    sas_outline_free(&outline);

    options.section_min_equals = 8;
    options.subsection_min_stars = -1;
    outline = parse_options("*=======;\n* Too short;\n*=======;\n"
                            "*========;\n* Eight;\n*=========;\n** Two;",
                            &options);
    CHECK(outline.count == 2);
    entry(&outline, 0, SAS_OUTLINE_SECTION, "Eight", 4, -1);
    entry(&outline, 1, SAS_OUTLINE_SUBSECTION, "Two", 6, 0);
    sas_outline_free(&outline);

    outline = parse_options("*===;\n* Legacy;\n*===;\n** Legacy table;", NULL);
    CHECK(outline.count == 2);
    sas_outline_free(&outline);
    CHECK(sas_outline_parse_with_options(NULL, 0, &options, &outline));
    CHECK(outline.count == 0 && outline.entries == NULL);
    CHECK(!sas_outline_parse_with_options(NULL, 1, &options, &outline));
    CHECK(outline.count == 0 && outline.entries == NULL);
    CHECK(!sas_outline_parse_with_options("", 0, &options, NULL));
}

static void block_comment_sections(void)
{
    SASOutline outline = parse(block_banner_fixture);
    size_t i;
    static const char *invalid[] = {
        "/*==*/\n/* Too short */\n/*======*/",
        "/*======*/\n/* Too short */\n/*==*/",
        "/*======*/\n/**/\n/*======*/",
        "/*======*/\n/* --- === ** */\n/*======*/",
        "/*======*/\n/* Missing bottom */",
        "/*======*/\n/* Separated */\n\n/*======*/",
        "/*======*/\n/* Incomplete title\n/*======*/",
        "/*======*/\n/* Has code */ x=1;\n/*======*/",
        "/*======*/ x=1;\n/* Has code */\n/*======*/",
        "/*======*/\n/* Has code */\n/*======*/ x=1;",
        "/*======*/\n/* Nested /* text */\n/*======*/",
        "/*======*/\n/* Nested /*/\n/*======*/",
        "/*======*/\n/* Two */ /* comments */\n/*======*/",
        "/*======*/\n* Mixed style;\n/*======*/",
        "*======;\n/* Mixed style */\n*======;",
        "/*==== text ==== */\n/* Not a border */\n/*======*/",
        "/*======*/\n/* Different bottom */\n/*------*/",
        "title 'start\n/*======*/\n/* In string */\n/*======*/\nend';",
        "title \"start\n/*======*/\n/* In string */\n/*======*/\nend\";",
        "/* outer\n/*======*/\n/* In existing comment */\n/*======*/",
        "* continued statement comment\n/*======*/\n/* In statement comment */\n/*======*/\n;",
        "%* continued macro comment\n/*======*/\n/* In macro comment */\n/*======*/\n;",
        "%let value=%nrstr(\n/*======*/\n/* Macro quoted */\n/*======*/\n);",
        "datalines;\n/*======*/\n/* Inline data */\n/*======*/\n;",
        "cards4;\n/*======*/\n/* Inline data */\n/*======*/\n;;;;"
    };
    CHECK(outline.count == 1);
    entry(&outline, 0, SAS_OUTLINE_SECTION, "Mock-up macro", 1, -1);
    sas_outline_free(&outline);
    outline = parse("\357\273\277\t/* ==== */  \r\t/* Example result; \"title\" */\t\r /* ====== */\r"
                    "**** Table;\r*====;\r* Legacy;\r*====;\r**** Legacy child;");
    CHECK(outline.count == 4);
    entry(&outline, 0, SAS_OUTLINE_SECTION, "Example result; \"title\"", 1, -1);
    entry(&outline, 1, SAS_OUTLINE_SUBSECTION, "Table", 3, 0);
    entry(&outline, 2, SAS_OUTLINE_SECTION, "Legacy", 5, -1);
    entry(&outline, 3, SAS_OUTLINE_SUBSECTION, "Legacy child", 7, 2);
    sas_outline_free(&outline);
    outline = parse("/*====*/\n/* Same */\n/*=====*/\n"
                    "/*======*/\n/* Same */\n/*====*/");
    CHECK(outline.count == 2);
    entry(&outline, 0, SAS_OUTLINE_SECTION, "Same", 1, -1);
    entry(&outline, 1, SAS_OUTLINE_SECTION, "Same", 4, -1);
    sas_outline_free(&outline);
    /* Block comments are legal between tokens of an unfinished statement;
       recognizing them must not turn following exponentiation into a heading. */
    outline = parse("x=1\n/*====*/\n/* Inside expression */\n/*====*/\n**2;\n**** Real child;");
    CHECK(outline.count == 2);
    entry(&outline, 0, SAS_OUTLINE_SECTION, "Inside expression", 2, -1);
    entry(&outline, 1, SAS_OUTLINE_SUBSECTION, "Real child", 5, 0);
    sas_outline_free(&outline);
    for (i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {
        outline = parse(invalid[i]); CHECK(outline.count == 0); sas_outline_free(&outline);
    }
    {
        const int minima[] = {3, 4, 10, 30}; char text[512]; int top, bottom;
        for (i = 0; i < sizeof(minima) / sizeof(minima[0]); ++i) {
            SASOutlineOptions options = {minima[i], 4};
            for (top = -1; top <= 1; ++top) for (bottom = -1; bottom <= 1; ++bottom) {
                size_t n = (size_t)sprintf(text, "/*");
                n += marker(text + n, '=', minima[i] + top);
                n += (size_t)sprintf(text + n, "*/\n/* Boundary */\n/*");
                n += marker(text + n, '=', minima[i] + bottom);
                sprintf(text + n, "*/");
                outline = parse_options(text, &options);
                CHECK(outline.count == (size_t)(top >= 0 && bottom >= 0));
                if (outline.count) entry(&outline, 0, SAS_OUTLINE_SECTION, "Boundary", 1, -1);
                sas_outline_free(&outline);
            }
        }
    }
}

static void repeated_final_table_headings(void)
{
    const char *context = "**************************** Weight\n"
        "%CONT_P(\nNAME=\"체중(KG)\",\nDAT_TOTAL=SRCDAT.TOTAL,\n"
        "OX=WHERE ELIGIBLE=1,\nDAT=SRCDAT.MAIN,\n"
        "DAT_OUTPUT=WORK.EXAMPLE_WEIGHT,\nGRP=ARM,\n"
        "GRP_CONDITION=WHERE ARM IN(1,2),\nVAR=WEIGHT,\nPARAM_CONDITION=1\n);*/\n"
        "\n\n\n******************************* @ Final Table;\n"
        "******************************* @ Final Table;\n"
        "DATA OUTDAT.&TABLE_ID.;\nSET WORK.&TABLE_ID._WEIGHT;\nRUN;";
    SASOutline contextual = parse(context);
    CHECK(contextual.count == 3);
    entry(&contextual, 0, SAS_OUTLINE_SUBSECTION, "Weight", 0, -1);
    entry(&contextual, 1, SAS_OUTLINE_SUBSECTION, "@ Final Table", 15, -1);
    entry(&contextual, 2, SAS_OUTLINE_SUBSECTION, "@ Final Table", 16, -1);
    sas_outline_free(&contextual);
    {
        char wrapped[2048];
        sprintf(wrapped, "/*%s", context);
        contextual = parse(wrapped);
        CHECK(contextual.count == 2);
        entry(&contextual, 0, SAS_OUTLINE_SUBSECTION, "@ Final Table", 15, -1);
        entry(&contextual, 1, SAS_OUTLINE_SUBSECTION, "@ Final Table", 16, -1);
        sas_outline_free(&contextual);
        contextual = parse("*/\n**** A;\n**** A;");
        CHECK(contextual.count == 2);
        sas_outline_free(&contextual);
        /* Recovery must not turn expression continuations or literal text
           into headings, nor terminate real star comments on a block close. */
        contextual = parse("x=1 */\n**** Hidden;\n**** Visible;");
        CHECK(contextual.count == 1);
        entry(&contextual, 0, SAS_OUTLINE_SUBSECTION, "Visible", 2, -1);
        sas_outline_free(&contextual);
        contextual = parse("* normal comment */\n**** Hidden;\n**** Visible;");
        CHECK(contextual.count == 1);
        entry(&contextual, 0, SAS_OUTLINE_SUBSECTION, "Visible", 2, -1);
        sas_outline_free(&contextual);
    }
    const char *endings[] = {"\n", "\r\n", "\r"};
    const int minima[] = {2, 4, 10, 30};
    size_t e, m;
    for (e = 0; e < sizeof(endings) / sizeof(endings[0]); ++e) {
        for (m = 0; m < sizeof(minima) / sizeof(minima[0]); ++m) {
            char text[512];
            SASOutlineOptions options = {4, minima[m]};
            SASOutline result;
            sprintf(text, "******************************** @ Final Table;%s"
                          "******************************* @ Final Table;%s", endings[e], endings[e]);
            result = parse_options(text, &options);
            CHECK(result.count == 2);
            entry(&result, 0, SAS_OUTLINE_SUBSECTION, "@ Final Table", 0, -1);
            entry(&result, 1, SAS_OUTLINE_SUBSECTION, "@ Final Table", 1, -1);
            sas_outline_free(&result);
        }
    }
}

static void described_block_sections(void)
{
    const char *banner = "/*================================================================================*/\n"
        "/* Load macro source                                                              */\n"
        "/*                                                                                */\n"
        "/* The original macro source is MS-949.                                           */\n"
        "/* A UTF-8 temporary copy is created in WORK.                                     */\n"
        "/* The problematic T_COUNT UPDATE statement is patched automatically.             */\n"
        "/* The original macro source file is not modified.                                */\n"
        "/*================================================================================*/\n"
        "**** Child;\n/*====*/\n/* Next */\n/*====*/";
    SASOutline result = parse(banner);
    CHECK(result.count == 3);
    entry(&result, 0, SAS_OUTLINE_SECTION, "Load macro source", 1, -1);
    entry(&result, 1, SAS_OUTLINE_SUBSECTION, "Child", 8, 0);
    entry(&result, 2, SAS_OUTLINE_SECTION, "Next", 10, -1);
    sas_outline_free(&result);
    result = parse("/*====*/\r\n/* 한글 title */\r\n/**/\r\n/* 설명; 'text' */\r\n/*=====*/");
    CHECK(result.count == 1);
    entry(&result, 0, SAS_OUTLINE_SECTION, "한글 title", 1, -1);
    sas_outline_free(&result);
    result = parse("/*====*/\n/* Title */\n/* Note */\nx=1;\n/*====*/");
    CHECK(result.count == 0);
    sas_outline_free(&result);
    result = parse("/*====*/\n/* Title */\n/* Note */\n");
    CHECK(result.count == 0);
    sas_outline_free(&result);
    result = parse("title 'start\n/*====*/\n/* Title */\n/* Note */\n/*====*/\nend';");
    CHECK(result.count == 0);
    sas_outline_free(&result);
}

static void move_blocks(void)
{
    const char *preamble = "/* preamble */\r\n";
    const char *a = "/*====*/\r\n/* Same */\r\n/* Notes */\r\n/*====*/\r\n**** Child A;\r\nx=1;\r\n";
    const char *b = "*====;\r\n* Same;\r\n*====;\r\n**** Child B;\r\nx=2;\r\n";
    char text[2048], expected[2048], actual[2048], *replacement = NULL;
    size_t start, end, caret;
    int direction;
    for (direction = 0; direction < 2; ++direction) {
        sprintf(text, "%s%s%s", preamble, a, b);
        sprintf(expected, "%s%s%s", preamble, b, a);
        CHECK(sas_outline_move(text, strlen(text), NULL, direction ? 2 : 0, direction ? 0 : 2,
                               !direction, &replacement, &start, &end, &caret));
        if (replacement) {
            memcpy(actual, text, start); strcpy(actual + start, replacement);
            strcat(actual, text + end);
            CHECK(!strcmp(actual, expected));
            CHECK(caret == strlen(preamble) + (direction ? 0 : strlen(b)));
            free(replacement);
        }
    }
    CHECK(sas_outline_move(text, strlen(text), NULL, 1, 3, 1, &replacement, &start, &end, &caret));
    free(replacement);
    CHECK(!sas_outline_move(text, strlen(text), NULL, 0, 1, 1, &replacement, &start, &end, &caret));
    CHECK(!sas_outline_move(text, strlen(text), NULL, 0, 0, 1, &replacement, &start, &end, &caret));
    CHECK(!sas_outline_move(text, strlen(text), NULL, 0, 2, 0, &replacement, &start, &end, &caret));
    CHECK(!sas_outline_move(text, strlen(text), NULL, 99, 0, 0, &replacement, &start, &end, &caret));
    strcpy(text, "\357\273\277**** One;\r\nx=1;\r\n**** Two;\r\nx=2;");
    CHECK(sas_outline_move(text, strlen(text), NULL, 1, 0, 0, &replacement, &start, &end, &caret));
    if (replacement) {
        CHECK(start == 3 && caret == 3 && end == strlen(text));
        CHECK(!strcmp(replacement, "**** Two;\r\nx=2;\r\n**** One;\r\nx=1;\r\n"));
        free(replacement);
    }
    strcpy(text, "*====;\n* Parent;\n*====;\n**** One;\nx=1;\n**** Two;\nx=2;\n**** Three;\nx=3;\n");
    CHECK(sas_outline_move(text, strlen(text), NULL, 1, 3, 1, &replacement, &start, &end, &caret));
    if (replacement) {
        CHECK(!strcmp(replacement, "**** Two;\nx=2;\n**** Three;\nx=3;\n**** One;\nx=1;\n"));
        free(replacement);
    }
}

static void move_between_parents(void)
{
    const char *text = "*====;\n* A;\n*====;\n**** One;\nx=1;\n"
        "*====;\n* B;\n*====;\n**** Two;\nx=2;\n"
        "*====;\n* Empty;\n*====;\n";
    struct MoveCase { size_t from, to; int after, parent; const char *title; } cases[] = {
        {1,2,0,1,"One"}, {1,2,1,1,"One"}, {1,3,0,1,"One"}, {1,3,1,1,"One"},
        {3,0,0,0,"Two"}, {3,1,0,0,"Two"}, {3,1,1,0,"Two"},
        {1,4,0,3,"One"}, {1,4,1,3,"One"}
    };
    size_t i;
    for (i=0; i<sizeof(cases)/sizeof(cases[0]); ++i) {
        char *replacement = NULL, actual[1024]; size_t start, end, caret, j; int found=0;
        CHECK(sas_outline_move(text, strlen(text), NULL, cases[i].from, cases[i].to, cases[i].after,
                               &replacement, &start, &end, &caret));
        if (replacement) {
            SASOutline moved;
            memcpy(actual,text,start); strcpy(actual+start,replacement); strcat(actual,text+end);
            CHECK(strlen(actual)==strlen(text));
            moved=parse(actual); CHECK(moved.count==5);
            for(j=0;j<moved.count;++j) if(!strcmp(moved.entries[j].title,cases[i].title)) {
                CHECK(moved.entries[j].parent_index==cases[i].parent); ++found;
            }
            CHECK(found==1); sas_outline_free(&moved); free(replacement);
        }
    }
}

static void move_under_without_changing_levels(void)
{
    const char *text = "/* # Left */\r\n/* ## Move */\r\n/* ### Detail */\r\nx=1;\r\n"
        "/* # Right */\r\nintro;\r\n/* ### Existing */\r\n/* #### Leaf */\r\n"
        "/* ## Shallower child */\r\n/* ### Other */\r\n/* # End */";
    const struct {
        size_t from, parent, moved;
        const char *expected;
    } cases[] = {
        {1, 1, 6, "/* # Left */\r\n/* # Right */\r\nintro;\r\n"
            "/* ### Existing */\r\n/* #### Leaf */\r\n/* ## Shallower child */\r\n/* ### Other */\r\n"
            "/* ## Move */\r\n/* ### Detail */\r\nx=1;\r\n/* # End */"},
        {2, 2, 5, "/* # Left */\r\n/* ## Move */\r\n/* # Right */\r\nintro;\r\n"
            "/* ### Existing */\r\n/* #### Leaf */\r\n/* ### Detail */\r\nx=1;\r\n"
            "/* ## Shallower child */\r\n/* ### Other */\r\n/* # End */"}
    };
    SASOutline model = parse(text);
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        char *replacement = NULL, actual[512];
        size_t start, end, caret;
        CHECK(sas_outline_move_parsed(text, strlen(text), &model, cases[i].from, 3,
                                      SAS_OUTLINE_UNDER, &replacement, &start, &end, &caret));
        if (replacement) {
            snprintf(actual, sizeof(actual), "%.*s%s%s", (int)start, text, replacement, text + end);
            CHECK(!strcmp(actual, cases[i].expected));
            SASOutline result = parse(actual);
            CHECK(result.count == model.count);
            if (result.count == model.count) {
                const SASOutlineEntry *moved = &result.entries[cases[i].moved];
                CHECK(moved->level == model.entries[cases[i].from].level);
                CHECK(moved->parent_index == (int)cases[i].parent);
                CHECK(!strcmp(result.entries[cases[i].parent].title, "Right"));
                CHECK(moved->hash_offset == caret + 3);
            }
            sas_outline_free(&result);
            free(replacement);
        }
    }
    for (size_t target = 2; target <= 6; target += 4) {
        char *replacement = NULL;
        size_t start, end, caret;
        CHECK(!sas_outline_move_parsed(text, strlen(text), &model, 1, target,
                                       SAS_OUTLINE_UNDER, &replacement, &start, &end, &caret));
        CHECK(replacement == NULL);
    }
    sas_outline_free(&model);
}

static void macro_framed_sections(void)
{
    const char *text = "%MACRO CAT(NAME, DAT_TOTAL, OX, DAT);\n"
        "/************************************************************************************/\n"
        "/********************\t1. Preparation\t********************/\n"
        "/********************\t2. VST가 입력 된 경우\t********************/\n"
        "/********************\t3. VST가 입력 되지 않은 경우\t********************/\n"
        "/********************\t4. Dataset 정리\t********************/\n"
        "/********************\t5. AE 건수 추가 (V2.0 에 추가됨)\t********************/\n"
        "/********************\t6. Group selection\t********************/\n"
        "/************************************************************************************/\n"
        "/********************\t1. Preparation\t********************/\n"
        "**** Child;\nx=1;\n%MEND;";
    SASOutline result = parse(text);
    size_t i;
    CHECK(result.count == 8);
    entry(&result,0,SAS_OUTLINE_SECTION,"1. Preparation",2,-1);
    entry(&result,1,SAS_OUTLINE_SECTION,"2. VST가 입력 된 경우",3,-1);
    entry(&result,6,SAS_OUTLINE_SECTION,"1. Preparation",9,-1);
    entry(&result,7,SAS_OUTLINE_SUBSECTION,"Child",10,6);
    for(i=0;i<result.count;++i) CHECK(result.entries[i].start_line==result.entries[i].line);
    sas_outline_free(&result);
    {
        const char *bad[] = {"/*******************/", "/* normal title */", "/**** === --- ****/",
            "title 'start\n/**** Hidden ****/\nend';", "/* outer\n/**** Hidden ****/",
            "%let x=%nrstr(\n/**** Hidden ****/\n);", "datalines;\n/**** Hidden ****/\n;",
            "/**** Title ****/ x=1;", "/**** Title /* nested */"};
        for(i=0;i<sizeof(bad)/sizeof(bad[0]);++i) {
            result=parse(bad[i]); CHECK(result.count==0); sas_outline_free(&result);
        }
    }
    {
        SASOutlineOptions options={4,4};
        result=parse_options("/*** Too short ***/\r/**** At minimum ****/\r/***** Above *****/",&options);
        CHECK(result.count==2); sas_outline_free(&result);
    }
    {
        char *replacement = NULL; size_t start,end,caret;
        const char *moving="%macro cat();\n/**** A ****/\nx=1;\n/**** B ****/\nx=2;\n";
        CHECK(sas_outline_move(moving,strlen(moving),NULL,0,1,1,&replacement,&start,&end,&caret));
        if(replacement) {
            CHECK(start==strlen("%macro cat();\n"));
            CHECK(!strcmp(replacement,"/**** B ****/\nx=2;\n/**** A ****/\nx=1;\n"));
            free(replacement);
        }
    }
}

static void hash_headings(void)
{
    const char *text="/* # Main */\n/* ## Child */\n/* ### Grandchild */\n/* #### Four */\n"
        "/* ##### Five */\n/* ###### Six */\n/* ## Sibling */\n**** Legacy child;\n"
        "/* # Other */\n/* ### Skipped */\n";
    SASOutline result=parse(text); size_t i;
    const int parents[]={-1,0,1,2,3,4,0,0,-1,8};
    CHECK(result.count==10);
    for(i=0;i<result.count;++i) { CHECK(result.entries[i].parent_index==parents[i]); CHECK(!strchr(result.entries[i].title,'#')); }
    CHECK(result.entries[5].level==6); CHECK(result.entries[9].level==3);
    sas_outline_free(&result);
    result=parse("/* #NoSpace */\n/* ####### Too deep */\n/* ### */\n/* # */\n"
        "title 'x\n/* # Hidden */\n';\n/* outer\n/* ## Hidden */\n"
        "datalines;\n/* # Hidden */\n;");
    CHECK(result.count==0); sas_outline_free(&result);
    {
        const char *moving="/* # A */\n/* ### Move */\nx=1;\n/* #### Kid */\ny=2;\n/* # B */\n";
        char *replacement=NULL; size_t start,end,caret;
        CHECK(sas_outline_move(moving,strlen(moving),NULL,1,3,1,&replacement,&start,&end,&caret));
        if(replacement) {
            CHECK(!strcmp(replacement,"/* # B */\n/* ### Move */\nx=1;\n/* #### Kid */\ny=2;\n"));
            free(replacement);
        }
        CHECK(!sas_outline_move(moving,strlen(moving),NULL,1,2,1,&replacement,&start,&end,&caret));
        moving="/* # A */\n/* ## Move */\n/* ### Kid */\n/* # B */\n/* ### Target */\n";
        CHECK(sas_outline_move(moving,strlen(moving),NULL,1,4,1,&replacement,&start,&end,&caret));
        if(replacement) {
            CHECK(!strcmp(replacement,"/* # B */\n/* ### Target */\n/* ## Move */\n/* ### Kid */\n"));
            free(replacement);
        }
        /* A deep destination must neither rewrite nor reject a level-6 child. */
        moving="/* # A */\r\n/* ## Move */\r\n/* ###### Kid */\r\nx=1;\r\n/* # B */\r\n/* ##### Target */\r\n";
        CHECK(sas_outline_move(moving,strlen(moving),NULL,1,4,1,&replacement,&start,&end,&caret));
        if(replacement) {
            CHECK(!strcmp(replacement,"/* # B */\r\n/* ##### Target */\r\n/* ## Move */\r\n/* ###### Kid */\r\nx=1;\r\n"));
            free(replacement);
        }
        /* Moving upward also preserves the exact original heading bytes. */
        moving="/* # A */\n/* ##### Target */\n/* # B */\n/* ## Move */\n/* ###### Kid */\n";
        CHECK(sas_outline_move(moving,strlen(moving),NULL,3,1,0,&replacement,&start,&end,&caret));
        if(replacement) {
            CHECK(!strcmp(replacement,"/* ## Move */\n/* ###### Kid */\n/* ##### Target */\n/* # B */\n"));
            free(replacement);
        }
    }
}

static void framed_hash_headings(void)
{
    const char *text = "\t/* ==== */\r\n\t/* # Parent */\r\n\t/* ==== */\r\n"
                       "/* ==== */\r\n/* ## Child */\r\n/* ==== */\r\nx=1;\r\n/* # Next */";
    SASOutline model = parse(text);
    size_t start, end, caret;
    char *moved = NULL;
    CHECK(model.count == 3);
    if (model.count == 3) {
        const SASOutlineEntry *child = &model.entries[1];
        CHECK(model.entries[0].hash_heading && !strcmp(model.entries[0].title, "Parent"));
        CHECK(child->hash_heading && child->level == 2 && child->parent_index == 0 && !strcmp(child->title, "Child"));
        CHECK(child->line == 4 && child->start_line == 3 && text + child->hash_offset == strstr(text, "##"));
        CHECK(sas_outline_range(text, strlen(text), &model, 1, 1, &start, &end) &&
              end - start == 5 && !strncmp(text + start, "Child", 5));
        CHECK(sas_outline_range(text, strlen(text), &model, 1, 0, &start, &end) &&
              text + start == strstr(text, "/* ==== */\r\n/* ##") && text + end == strstr(text, "/* # Next"));
        CHECK(sas_outline_move_parsed(text, strlen(text), &model, 0, 2, SAS_OUTLINE_INTO, &moved, &start, &end, &caret));
        if (moved) {
            CHECK(!strcmp(moved, "/* # Next */\r\n\t/* ==== */\r\n\t/* ## Parent */\r\n\t/* ==== */\r\n"
                                 "/* ==== */\r\n/* ### Child */\r\n/* ==== */\r\nx=1;\r\n"));
            free(moved);
        }
    }
    sas_outline_free(&model);
    model = parse("/* ==== */\n/* #  */\n/* ==== */\n*####;\n/* # Real */");
    CHECK(model.count == 1 && !strcmp(model.entries[0].title, "Real"));
    sas_outline_free(&model);
}

static void nest_hash_subtrees(void)
{
    struct NestCase {
        const char *source, *expected, *moved;
        size_t from, to, target_index;
    } cases[] = {
        {"\357\273\277/* # Mock-up-related */\r\n\t/* # Mock-up macro @ */\r\n"
         "title '/* ## literal */';\r\n/* ## Placeholders */\r\n/* # Next */",
         "\357\273\277/* # Mock-up-related */\r\n\t/* ## Mock-up macro @ */\r\n"
         "title '/* ## literal */';\r\n/* ### Placeholders */\r\n/* # Next */",
         "\t/* ## Mock-up macro", 1, 0, 0},
        {"/* # Source */\r\n/* ## Child */\r\n/* # Target */\r\n/* ## Existing */",
         "/* # Target */\r\n/* ## Existing */\r\n/* ## Source */\r\n/* ### Child */\r\n",
         "/* ## Source", 0, 2, 0},
        {"/* # Target */\n/* ## Existing */\n/* # Other */\n/* #### Source */\n/* ###### Child */",
         "/* # Target */\n/* ## Existing */\n/* ## Source */\n/* #### Child */\n/* # Other */\n",
         "/* ## Source", 3, 0, 0},
        {"/* # A */\n/* ### Source */\n/* #### Child */\n/* # Next */",
         "/* # A */\n/* ## Source */\n/* ### Child */\n/* # Next */",
         "/* ## Source", 1, 0, 0},
        {"/* # A */\n/* # Target */\n/* ### Destination */\n",
         "/* # Target */\n/* ### Destination */\n/* #### A */\n",
         "/* #### A", 0, 2, 1}
    };
    size_t i, start, end, caret;
    char *out = NULL;
    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        struct NestCase *test = &cases[i];
        CHECK(sas_outline_move(test->source, strlen(test->source), NULL, test->from, test->to,
                               SAS_OUTLINE_INTO, &out, &start, &end, &caret));
        if (out) {
            char actual[512];
            SASOutline moved;
            size_t j;
            sprintf(actual, "%.*s%s%s", (int)start, test->source, out, test->source + end);
            CHECK(!strcmp(actual, test->expected));
            CHECK(caret == (size_t)(strstr(test->expected, test->moved) - test->expected));
            moved = parse(actual);
            for (j = 0; j < moved.count; ++j)
                if (moved.entries[j].hash_offset >= caret) break;
            CHECK(j < moved.count && moved.entries[j].parent_index == (int)test->target_index);
            sas_outline_free(&moved);
            free(out);
        }
    }
    {
        const char *source = "/* # Source */\n/* ###### Child */\n/* # Target */\n";
        SASOutline model = parse(source);
        CHECK(!sas_outline_can_nest(&model, 0, 1, 0));
        CHECK(!sas_outline_can_nest(&model, 0, 2, 1));
        CHECK(!sas_outline_move_parsed(source, strlen(source), &model, 0, 2, SAS_OUTLINE_INTO,
                                       &out, &start, &end, &caret) && !out);
        CHECK(sas_outline_move_parsed_ex(source, strlen(source), &model, 0, 2, SAS_OUTLINE_INTO,
                                         0, &out, &start, &end, &caret));
        CHECK(out && !strcmp(out, "/* ###### Child */\n/* # Target */\n/* ## Source */\n"));
        free(out);
        sas_outline_free(&model);
    }
    {
        const char *source = "/* # Source */\n**** Legacy child;\n/* # Target */\n/* ###### Leaf */\n";
        SASOutline model = parse(source);
        CHECK(!sas_outline_can_nest(&model, 0, 2, 1));
        CHECK(!sas_outline_can_nest(&model, 0, 3, 1));
        CHECK(!sas_outline_can_nest(&model, 1, 2, 1));
        sas_outline_free(&model);
    }
}

static void shift_whole_section(void)
{
    const char *source = "/* ## Parent */\r\n/*   ### Child @ */\r\nx=1;\r\n"
        "/* #### Grandchild */\r\n/* ## Sibling */";
    const char *expected[] = {
        SAS_HEADING_BORDER "\r\n/* # @@@@ Parent */\r\n" SAS_HEADING_BORDER "\r\n"
        "/*   ## Child @ */\r\nx=1;\r\n/* ### Grandchild */\r\n/* ## Sibling */",
        "/* ### Parent */\r\n/*   #### Child @ */\r\nx=1;\r\n/* ##### Grandchild */\r\n/* ## Sibling */"
    };
    SASOutline model = parse(source);
    char *out = NULL, actual[512];
    size_t start, end;
    int delta;
    for (delta = -1; delta <= 1; delta += 2) {
        CHECK(sas_outline_shift_section(source, strlen(source), &model, 0, delta, 1, &out, &start, &end));
        if (out) {
            sprintf(actual, "%.*s%s%s", (int)start, source, out, source + end);
            CHECK(!strcmp(actual, expected[delta > 0]));
            free(out);
        }
    }
    CHECK(sas_outline_shift_section(source, strlen(source), &model, 0, -1, 0, &out, &start, &end));
    CHECK(out && !strcmp(out, SAS_HEADING_BORDER "\r\n/* # @@@@ Parent */\r\n" SAS_HEADING_BORDER "\r\n") &&
          start == 0 && end == strlen("/* ## Parent */\r\n"));
    free(out);
    sas_outline_free(&model);
    source = "/* # Parent */\n/* ###### Child */";
    model = parse(source);
    CHECK(!sas_outline_shift_section(source, strlen(source), &model, 0, -1, 1, &out, &start, &end) && !out);
    CHECK(!sas_outline_shift_section(source, strlen(source), &model, 0, 1, 1, &out, &start, &end) && !out);
    sas_outline_free(&model);
}

static void shift_heading_banner(void)
{
    const char *framed = "\357\273\277\t/* ===== */\r\n\t/* # @@@@ 기술 통계 */\r\n"
        "\t/* Keep this note */\r\n\t/* ======= */\r\n"
        "x=1;\r\n\t/* ## Child @ */\r\n/* # Next */";
    const char *demoted = "\357\273\277\t/* ## 기술 통계 */\r\n"
        "\t/* Keep this note */\r\nx=1;\r\n\t/* ### Child @ */\r\n/* # Next */";
    const char *promoted = "\357\273\277\t" SAS_HEADING_BORDER "\r\n\t/* # @@@@ 기술 통계 */\r\n\t"
        SAS_HEADING_BORDER "\r\n\t/* Keep this note */\r\nx=1;\r\n\t/* ## Child @ */\r\n/* # Next */";
    const char *source[] = {framed, demoted, "x=1;\r\n\t/* ## Last @ */", "/* # @@@@ Last */"};
    const char *expected[] = {demoted, promoted,
        "x=1;\r\n\t" SAS_HEADING_BORDER "\r\n\t/* # @@@@ Last */\r\n\t" SAS_HEADING_BORDER,
        "/* ## Last */"};
    for (size_t i = 0; i < sizeof(source) / sizeof(source[0]); ++i) {
        SASOutline before = parse(source[i]);
        SASOutline after;
        const int delta = i == 0 || i == 3 ? 1 : -1;
        char *out = NULL, actual[512];
        size_t start, end;
        CHECK(sas_outline_shift_section(source[i], strlen(source[i]), &before, 0, delta, 1, &out, &start, &end));
        if (out) {
            snprintf(actual, sizeof(actual), "%.*s%s%s", (int)start, source[i], out, source[i] + end);
            CHECK(!strcmp(actual, expected[i]));
            after = parse(actual);
            CHECK(after.count == before.count && after.entries[0].level == before.entries[0].level + delta);
            if (after.count == 3) {
                CHECK(after.entries[1].level == before.entries[1].level + delta);
                CHECK(after.entries[2].level == before.entries[2].level);
            }
            sas_outline_free(&after);
            free(out);
        }
        sas_outline_free(&before);
    }
}

static void shift_selected_hierarchy(void)
{
    const char *original="/* ### SF 36 재투여 */\r\n/* #### PP Set */\r\n/* #### FA Set */";
    const char *up="/* #### SF 36 재투여 */\r\n/* ##### PP Set */\r\n/* ##### FA Set */";
    const char *down="/* ## SF 36 재투여 */\r\n/* ### PP Set */\r\n/* ### FA Set */";
    const char *minimum="/* # SF 36 재투여 */\r\n/* ## PP Set */\r\n/* ## FA Set */";
    char *out=NULL; size_t n; int d;
    CHECK(sas_outline_shift_levels(original,strlen(original),0,strlen(original),1,&out,&n)==1);
    CHECK(out && !strcmp(out,up) && n==strlen(up)); free(out);
    CHECK(sas_outline_shift_levels(original,strlen(original),0,strlen(original),-1,&out,&n)==1);
    CHECK(out && !strcmp(out,down)); free(out);
    CHECK(sas_outline_shift_levels(down,strlen(down),0,strlen(down),-1,&out,&n)==1);
    CHECK(out && !strcmp(out,minimum)); free(out);
    CHECK(sas_outline_shift_levels(minimum,strlen(minimum),0,strlen(minimum),-1,&out,&n)==-2 && !out);
    {
        const char *boundary="/* ##### A */\n/* ###### B */\n";
        CHECK(sas_outline_shift_levels(boundary,strlen(boundary),0,strlen(boundary),1,&out,&n)==-2 && !out);
    }
    for(d=-1;d<=1;d+=2) {
        const char *mixed="title '/* ### Literal */';\n/* outer\n/* ### Hidden */\n"
            "**** Legacy;\n/* ### Real */\nx=1;\n/* #### Child @ */";
        CHECK(sas_outline_shift_levels(mixed,strlen(mixed),0,strlen(mixed),d,&out,&n)==1);
        CHECK(out && strstr(out,"title '/* ### Literal */';") && strstr(out,"/* ### Hidden */") && strstr(out,"**** Legacy;"));
        CHECK(out && strstr(out,d>0 ? "/* #### Real */" : "/* ## Real */")); free(out);
    }
    CHECK(sas_outline_shift_levels("x=1;",4,0,4,1,&out,&n)==0 && !out);
}

static void short_star_banners(void)
{
    SASOutlineOptions options={4,4};
    SASOutline result=parse_options("/*******/\r\n/**ㅇ**/\r\n/****/\r\n/* ## Child */\r\n",&options);
    CHECK(result.count==2);
    entry(&result,0,SAS_OUTLINE_SECTION,"ㅇ",1,-1);
    CHECK(result.entries[0].level==1 && result.entries[0].start_line==0);
    entry(&result,1,SAS_OUTLINE_SUBSECTION,"Child",3,0);
    sas_outline_free(&result);
    result=parse("%macro m();\n/****/\n/* Title */\n/********/\n%mend;");
    CHECK(result.count==1); entry(&result,0,SAS_OUTLINE_SECTION,"Title",2,-1);
    sas_outline_free(&result);
    result=parse("title 'open\n/****/\n/**Hidden**/\n/****/\n';\ndatalines;\n/****/\n/**Hidden**/\n/****/\n;");
    CHECK(result.count==0); sas_outline_free(&result);
    result=parse_options("/****/\n/**No bottom**/\nx=1;\n/****/\n",&options);
    CHECK(result.count==0); sas_outline_free(&result);
    {
        const char *source="/*******/\n/**ㅇ**/\n/****/\nx=1;\n/* # Other */\ny=2;\n";
        char *replacement=NULL; size_t start,end,caret;
        CHECK(sas_outline_move(source,strlen(source),&options,0,1,1,&replacement,&start,&end,&caret));
        CHECK(replacement && !strcmp(replacement,"/* # Other */\ny=2;\n/*******/\n/**ㅇ**/\n/****/\nx=1;\n"));
        free(replacement);
    }
}

static void statement_comment_banners(void)
{
    SASOutlineOptions options = {4, 4};
    SASOutline model = parse_options(statement_banner_fixture, &options);
    size_t start, end, caret, i;
    char source[1024], *replacement = NULL;
    CHECK(model.count == 1);
    entry(&model, 0, SAS_OUTLINE_SECTION, "2. DATA IMPORTING", 1, -1);
    CHECK(model.entries[0].level == 1 && model.entries[0].start_line == 0 && !model.entries[0].hash_heading);
    CHECK(sas_outline_range(statement_banner_fixture, strlen(statement_banner_fixture), &model, 0, 1, &start, &end));
    CHECK(end - start == strlen("2. DATA IMPORTING") && !memcmp(statement_banner_fixture + start, "2. DATA IMPORTING", end - start));
    sas_outline_free(&model);
    sprintf(source, "%s\r\n/* ## Child */\r\nx=1;\r\n/* # Next */\r\nx=2;\r\n", statement_banner_fixture);
    model = parse_options(source, &options);
    CHECK(model.count == 3);
    entry(&model, 1, SAS_OUTLINE_SUBSECTION, "Child", 3, 0);
    entry(&model, 2, SAS_OUTLINE_SECTION, "Next", 5, -1);
    CHECK(sas_outline_range(source, strlen(source), &model, 0, 0, &start, &end));
    CHECK(start == 0 && end == (size_t)(strstr(source, "/* # Next */") - source));
    CHECK(sas_outline_select_section(source, strlen(source), &options, strlen(statement_banner_fixture), &start, &end));
    CHECK(start == 0 && end == (size_t)(strstr(source, "\r\n/* # Next */") - source));
    CHECK(sas_outline_move_parsed(source, strlen(source), &model, 0, 2, 1, &replacement, &start, &end, &caret));
    if (replacement) {
        CHECK(!strncmp(replacement, "/* # Next */\r\nx=2;\r\n", strlen("/* # Next */\r\nx=2;\r\n")));
        CHECK(caret == strlen("/* # Next */\r\nx=2;\r\n"));
        CHECK(!memcmp(replacement + caret, statement_banner_fixture, strlen(statement_banner_fixture)));
        CHECK(strstr(replacement + caret, "/* ## Child */\r\nx=1;\r\n") != NULL);
        free(replacement);
    }
    sas_outline_free(&model);
    {
        const char *valid[] = {
            "\xef\xbb\xbf  *====*\n\t* 한글 제목  \n  *=====*;\n**** Child;",
            "%macro m();\r*=====*\r* Title\r*====*;\r%mend;\r/* # After */",
            "*====*\n* First\n*====*;\n*=====*\n* Second\n*====*;\n/* # After */"};
        const size_t counts[] = {2, 2, 3};
        for (i = 0; i < sizeof(valid) / sizeof(valid[0]); ++i) {
            model = parse_options(valid[i], &options);
            CHECK(model.count == counts[i]);
            CHECK(model.entries[0].level == 1);
            sas_outline_free(&model);
        }
    }
    {
        const char *invalid[] = {
            "*===*\n* Short top\n*====*;", "*====*\n* Short bottom\n*===*;",
            "*====*\n* Missing terminator\n*====*", "*====*\n* Missing bottom",
            "*====*\n* ----\n*====*;", "*====*\n* Blank gap\n\n*====*;",
            "*====*\n* Title; x=1\n*====*;",
            "*====*\nTitle without star\n*====*;", "*====*\n* Code after\n*====*; x=1;",
            "title 'open\n*====*\n* Hidden\n*====*;\n';",
            "/* outer\n*====*\n* Hidden\n*====*;\n*/",
            "%let x=%nrstr(\n*====*\n* Hidden\n*====*;\n);",
            "datalines;\n*====*\n* Hidden\n*====*;\n;",
            "datalines4;\n*====*\n* Hidden\n*====*;\n;;;;",
            "x=1 +\n*====*\n* Multiplication\n*====*;",
            "* Existing comment\n*====*\n* Hidden\n*====*;"};
        for (i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {
            model = parse_options(invalid[i], &options);
            CHECK(model.count == 0);
            sas_outline_free(&model);
        }
    }
    options.section_min_equals = 30;
    model = parse_options(statement_banner_fixture, &options);
    CHECK(model.count == 1);
    sas_outline_free(&model);
}

static void two_line_comment_banners(void)
{
    const char *fixtures[] = {two_line_equals_fixture, two_line_stars_fixture};
    const char *titles[] = {"기초정보: 분석대상자군 정보, 임상시험 현황 정보, 선정제외기준, 기초정보 등",
                            "부모의 키 SDS 계산 위한 IMPORT"};
    SASOutlineOptions options = {4, 4};
    SASOutline model;
    size_t i, start, end, caret;
    char source[2048], expected[2048], *replacement = NULL;
    for (i = 0; i < 2; ++i) {
        model = parse_options(fixtures[i], &options);
        CHECK(model.count == 1);
        entry(&model, 0, SAS_OUTLINE_SUBSECTION, titles[i], 1, -1);
        if (model.count == 1) {
            CHECK(model.entries[0].level == 2 && model.entries[0].start_line == 0 && !model.entries[0].hash_heading);
            CHECK(sas_outline_range(fixtures[i], strlen(fixtures[i]), &model, 0, 1, &start, &end));
            CHECK(end - start == strlen(titles[i]) && !memcmp(fixtures[i] + start, titles[i], end - start));
            CHECK(sas_outline_range(fixtures[i], strlen(fixtures[i]), &model, 0, 0, &start, &end));
            CHECK(start == 0 && end == strlen(fixtures[i]));
        }
        sas_outline_free(&model);
    }
    sprintf(source, "%s\r\n%s\r\n/* ### Child */\r\nx=1;\r\n%s\r\ny=2;\r\n/* # Next */\r\n",
            statement_banner_fixture, fixtures[0], fixtures[1]);
    model = parse_options(source, &options);
    CHECK(model.count == 5);
    entry(&model, 0, SAS_OUTLINE_SECTION, "2. DATA IMPORTING", 1, -1);
    entry(&model, 1, SAS_OUTLINE_SUBSECTION, titles[0], 4, 0);
    entry(&model, 2, SAS_OUTLINE_SUBSECTION, "Child", 5, 1);
    entry(&model, 3, SAS_OUTLINE_SUBSECTION, titles[1], 8, 0);
    entry(&model, 4, SAS_OUTLINE_SECTION, "Next", 10, -1);
    CHECK(sas_outline_range(source, strlen(source), &model, 1, 0, &start, &end));
    CHECK(start == strlen(statement_banner_fixture) + 2 && end == (size_t)(strstr(source, fixtures[1]) - source));
    CHECK(sas_outline_select_section(source, strlen(source), &options,
          (size_t)(strstr(source, titles[0]) - source), &start, &end));
    CHECK(start == strlen(statement_banner_fixture) + 2 && end == (size_t)(strstr(source, fixtures[1]) - source) - 2);
    CHECK(sas_outline_move_parsed(source, strlen(source), &model, 1, 3, 1, &replacement, &start, &end, &caret));
    sprintf(expected, "%s\r\ny=2;\r\n%s\r\n/* ### Child */\r\nx=1;\r\n", fixtures[1], fixtures[0]);
    CHECK(replacement && !strcmp(replacement, expected));
    CHECK(start == strlen(statement_banner_fixture) + 2 && end == (size_t)(strstr(source, "/* # Next */") - source));
    free(replacement);
    sas_outline_free(&model);
    {
        const char *valid[] = {
            "\xef\xbb\xbf  *====*\n\t*No leading space;  ",
            "\t****;\r* Title;\r/* ### Child */",
            "%macro m();\n*====*\n* First;\n****;\n* Second;\n%mend;\n/* # After */",
            "*====*\n* Title;\n*====*;"};
        const size_t counts[] = {1, 2, 3, 1};
        for (i = 0; i < sizeof(valid) / sizeof(valid[0]); ++i) {
            model = parse_options(valid[i], &options);
            CHECK(model.count == counts[i]);
            if (model.count) CHECK(model.entries[0].level == 2);
            sas_outline_free(&model);
        }
    }
    {
        const char *invalid[] = {
            "*===*\n* Below equals minimum;", "***;\n* Below stars minimum;",
            "*====*\n* No terminator", "****;\n* No terminator",
            "****\n* No border terminator;", "*====*\n* ----;", "****;\n* ;",
            "*====*\n* Title; x=1;", "****;\n* Title; x=1;",
            "*====*\n\n* Gap;", "****;\n\n* Gap;", "****; x=1;\n* Title;",
            "*====*\nTitle without star;", "****;\nTitle without star;",
            "title 'open\n*====*\n* Hidden;\n';", "title 'open\n****;\n* Hidden;\n';",
            "/* outer\n*====*\n* Hidden;\n*/", "/* outer\n****;\n* Hidden;\n*/",
            "%let x=%nrstr(\n*====*\n* Hidden;\n);", "%let x=%nrstr(\n****;\n* Hidden;\n);",
            "datalines;\n*====*\n* Hidden;\n;", "datalines4;\n****;\n* Hidden;\n;;;;",
            "x=1 +\n*====*\n* Multiplication;", "x=1 +\n****;\n* Not a border;",
            "* Existing comment\n*====*\n* Hidden;", "* Existing comment\n****;\n* No border;",
            "* Ordinary single-star title;"};
        for (i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {
            model = parse_options(invalid[i], &options);
            CHECK(model.count == 0);
            sas_outline_free(&model);
        }
    }
    options.section_min_equals = options.subsection_min_stars = 30;
    for (i = 0; i < 2; ++i) {
        model = parse_options(fixtures[i], &options);
        CHECK(model.count == 1);
        sas_outline_free(&model);
    }
}

static void section_edit_ranges(void)
{
    const char *source="\xef\xbb\xbf/* # A */\r\nx=1;\r\n/* ### Child */\r\ny=2;\r\n/* # B */";
    SASOutline model=parse(source); char *out=NULL; size_t start,end,caret;
    CHECK(sas_outline_move_parsed_ex(source,strlen(source),&model,0,2,1,0,&out,&start,&end,&caret));
    CHECK(out && !strcmp(out,"/* ### Child */\r\ny=2;\r\n/* # B */\r\n/* # A */\r\nx=1;\r\n")); free(out);
    CHECK(sas_outline_range(source,strlen(source),&model,0,0,&start,&end) && start==3 && !strcmp(source+end,"/* # B */"));
    CHECK(sas_outline_range(source,strlen(source),&model,0,1,&start,&end) && end-start==1 && source[start]=='A');
    CHECK(sas_outline_range(source,strlen(source),&model,2,0,&start,&end) && end==strlen(source));
    sas_outline_free(&model);
    {
        const char *formats[]={"/* ## ## */","/****/\n/**Title**/\n/****/","*====;\n* Title;\n*====;","**** Title;","/*====*/\n/* Title */\n/*====*/"};
        size_t i;
        for(i=0;i<sizeof(formats)/sizeof(formats[0]);++i) {
            model=parse(formats[i]);
            CHECK(model.count==1);
            CHECK(sas_outline_range(formats[i],strlen(formats[i]),&model,0,1,&start,&end));
            CHECK(end-start==strlen(model.entries[0].title) && !memcmp(formats[i]+start,model.entries[0].title,end-start));
            sas_outline_free(&model);
        }
    }
}

static void select_section_ranges(void)
{
    const char *cases[]={
        "/* # Test1 */\n\n\n/* # Test2 */\n",
        "/* ## Test1 */\r\n\r\n\r\n/* ## Test2 */\r\n",
        "/* # Test1 */\n/* ## Child */\nx=1;\n/* # Test2 */",
        "/* # Test1 */\n/* # Test2 */",
        "/* # Test1 */\rx=1;\r/* # Test2 */",
        "/* # Test1 */\nx=1;"};
    size_t i,start,end;
    for(i=0;i<sizeof(cases)/sizeof(cases[0]);++i) {
        const char *next=strstr(cases[i],i==1 ? "/* ## Test2" : "/* # Test2");
        size_t expected=next ? (size_t)(next-cases[i]) : strlen(cases[i]);
        if(next) {if(expected && cases[i][expected-1]=='\n') --expected; if(expected && cases[i][expected-1]=='\r') --expected;}
        CHECK(sas_outline_select_section(cases[i],strlen(cases[i]),NULL,8,&start,&end));
        CHECK(start==0 && end==expected);
    }
    {
        const char *s="\xef\xbb\xbf/* # A */\nbody;\n/* # B */\nlast;";
        CHECK(sas_outline_select_section(s,strlen(s),NULL,15,&start,&end) && start==3 && end==(size_t)(strstr(s,"\n/* # B */")-s));
        CHECK(sas_outline_select_section(s,strlen(s),NULL,strlen(s),&start,&end) && start==(size_t)(strstr(s,"/* # B */")-s) && end==strlen(s));
    }
    CHECK(!sas_outline_select_section("data x;",7,NULL,0,&start,&end));
    {
        const char *s="/* ## Test1 */\r\n/* ### Child */\r\nx=1;\r\n/* # Parent */\r\n/* ## Test2 */";
        CHECK(sas_outline_select_section(s,strlen(s),NULL,8,&start,&end));
        CHECK(start==0 && end==(size_t)(strstr(s,"\r\n/* # Parent */")-s));
        s="/* #### Test1 */\n/* ##### Child */\n/* ## Parent */";
        CHECK(sas_outline_select_section(s,strlen(s),NULL,10,&start,&end));
        CHECK(start==0 && end==(size_t)(strstr(s,"\n/* ## Parent */")-s));
    }
    CHECK(!sas_outline_select_section("x;\n/* # A */",12,NULL,0,&start,&end));
}

int main(void)
{
    ordinary_headings();
    line_endings_and_bom();
    reject_separators_and_malformed_banners();
    comments_and_strings();
    lexical_recovery();
    inline_data();
    boundaries_and_growth();
    configured_threshold_boundaries();
    marker_lengths_and_legacy_example();
    option_validation_and_defaults();
    block_comment_sections();
    repeated_final_table_headings();
    described_block_sections();
    move_blocks();
    move_between_parents();
    move_under_without_changing_levels();
    macro_framed_sections();
    hash_headings();
    framed_hash_headings();
    nest_hash_subtrees();
    shift_whole_section();
    shift_heading_banner();
    shift_selected_hierarchy();
    short_star_banners();
    statement_comment_banners();
    two_line_comment_banners();
    section_edit_ranges();
    select_section_ranges();
    printf("SAS parser: %d checks, %d failures\n", checks, failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
