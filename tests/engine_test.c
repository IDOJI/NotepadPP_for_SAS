#include "../src/sas_engine.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int checks, failures;
static const SaIndent spaces4 = {4, 4, 0}, spaces2 = {2, 4, 0};
static void check(int ok, const char *name) { ++checks; if (!ok) { ++failures; printf("FAIL engine: %s\n", name); } }
static SaDoc parse(const char *s) { SaDoc d; check(sa_parse(s, strlen(s), &d), "parse succeeds"); return d; }
static int kinds(SaDoc *d, int kind) { int i, n = 0; for (i = 0; i < d->nb; ++i) if (d->blocks[i].kind == kind) ++n; return n; }
static void macro_argument_styles(void) {
    SaDoc d = parse("%CHECK_SUBJID(BASE=TEMP.ADSL_CT, DATA=RAW.PM, VISIT=1);\n"
        "%ANALYSIS_SET(\n"
        "    DATA=STATDAT.ADSL,\n"
        "    NAME /* caption */ = PP Set (FA Set 기준),\n"
        "    BASE=FASFN=1, OX=WHERE FASFN=1, OUT=WORK.OUTSET\n"
        ");\n"
        "%PAGE_HEADER(TiTlE=&prefix. Report Set, LABEL=First (SET, RUN) End,\n"
        "    NAME=Result %inner(DATA=RAW.NESTED) Output Set);\n"
        "data work.sorted; set work.source_set; run;\n"
        "%MACRO PP_CONT(VAR, TITLE); %CONT_P(NAME=&TITLE.); %MEND PP_CONT;\n"
        "%macro check(WHERE=, label='a,b'); %mend;\n"
        "%check(first, nested=%inner(keep=2), expr=(drop=3), masked=%str(a,b),\n"
        " /* data=ignored */ DaTa /* name */ = work.followup);\n"
        "%if (select=1) %then %put %eval(run=4); proc print data=work.print; run;\n"
        "proc sql; select %lookup(data=raw.sql_data) from work.source; quit;\n"
        "%unfinished(positional, out=");
    const struct { const char *text; int style; } cases[] = {
        {"BASE=TEMP", SA_STYLE_IDENTIFIER}, {"DATA=RAW", SA_STYLE_IDENTIFIER}, {"VISIT=1", SA_STYLE_IDENTIFIER},
        {"TEMP.ADSL_CT", SA_STYLE_DATASET}, {"RAW.PM", SA_STYLE_DATASET}, {"WHERE=,", SA_STYLE_IDENTIFIER},
        {"STATDAT.ADSL", SA_STYLE_DATASET}, {"Set (FA", SA_STYLE_IDENTIFIER},
        {"Set 기준", SA_STYLE_IDENTIFIER}, {"WHERE FASFN", SA_STYLE_DEFAULT},
        {"WORK.OUTSET", SA_STYLE_DATASET}, {"&prefix.", SA_STYLE_DEFAULT},
        {"Set, LABEL", SA_STYLE_IDENTIFIER}, {"SET, RUN", SA_STYLE_IDENTIFIER},
        {"RUN) End", SA_STYLE_IDENTIFIER}, {"End,", SA_STYLE_IDENTIFIER}, {"RAW.NESTED", SA_STYLE_DATASET},
        {"Set);", SA_STYLE_IDENTIFIER}, {"set work.source_set", SA_STYLE_DEFAULT},
        {"work.source_set", SA_STYLE_DATASET},
        {"VAR, TITLE", SA_STYLE_IDENTIFIER}, {"TITLE)", SA_STYLE_IDENTIFIER}, {"&TITLE.", SA_STYLE_DEFAULT},
        {"keep=2", SA_STYLE_IDENTIFIER}, {"drop=3", SA_STYLE_DEFAULT}, {"data=ignored", SA_STYLE_DEFAULT},
        {"DaTa /*", SA_STYLE_IDENTIFIER}, {"work.followup", SA_STYLE_DATASET}, {"select=1", SA_STYLE_DEFAULT},
        {"run=4", SA_STYLE_DEFAULT}, {"data=work.print", SA_STYLE_DEFAULT}, {"data=raw.sql", SA_STYLE_IDENTIFIER},
        {"raw.sql_data", SA_STYLE_DATASET}, {"out=", SA_STYLE_IDENTIFIER}
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        const char *match = strstr(d.text, cases[i].text);
        check(match && sa_contextual_style(&d, sa_token_at(&d, (size_t)(match - d.text))) == cases[i].style,
            cases[i].text);
    }
    sa_free(&d);
}
static void macro_dataset_argument_styles(void) {
    SaDoc d = parse("%LEFT_JOIN(\n"
        "    X = TEMPDAT.DATASET_DM_EN,\n"
        "    Y = TEMPDAT.DATASET_CT(DROP=VISIT),\n"
        "    BY = SUBJID,\n"
        "    OUT = TEMPDAT.DATASET_DM_EN_CT\n"
        ");\n"
        "%custom(other.input, arbitrary=foo.bar /* options */ (where=(a in (1,2)) keep=id),\n"
        "    title=Plain.caption, note='Quoted.caption', raw=%NRSTR(Literal.caption),\n"
        "    predicate=cond.column>0, calc=math.func(1), ver=V1.0, file=folder/file.sas,\n"
        "    chain=one.two.three, extra=pre.fragment(drop=nom) suffix);\n"
        "%macro custom(arg=demo.text); %mend;\n"
        "proc sql; select %custom(source=raw.lookup), x.id from work.sql_table x; quit;\n"
        "%unfinished(input=work.live");
    const struct { const char *text; int role; } cases[] = {
        {"TEMPDAT.DATASET_DM_EN", SA_STYLE_DATASET}, {"TEMPDAT.DATASET_CT", SA_STYLE_DATASET},
        {"TEMPDAT.DATASET_DM_EN_CT", SA_STYLE_DATASET}, {"DROP=VISIT", SA_STYLE_DEFAULT},
        {"SUBJID", SA_STYLE_DEFAULT}, {"other.input", SA_STYLE_DATASET}, {"foo.bar", SA_STYLE_DATASET},
        {"Plain.caption", SA_STYLE_DEFAULT}, {"Quoted.caption", SA_STYLE_DEFAULT}, {"Literal.caption", SA_STYLE_DEFAULT},
        {"cond.column", SA_STYLE_DEFAULT}, {"math.func", SA_STYLE_DEFAULT}, {"V1.0", SA_STYLE_DEFAULT},
        {"file.sas", SA_STYLE_DEFAULT}, {"one.two.three", SA_STYLE_DEFAULT}, {"pre.fragment", SA_STYLE_DEFAULT},
        {"demo.text", SA_STYLE_DEFAULT}, {"raw.lookup", SA_STYLE_DATASET}, {"x.id", SA_STYLE_COLUMN},
        {"work.sql_table", SA_STYLE_DATASET}, {"work.live", SA_STYLE_DATASET}
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        const char *match = strstr(d.text, cases[i].text);
        int covered = match != NULL;
        for (size_t j = 0; covered && j < strlen(cases[i].text); ++j) {
            int t = sa_token_at(&d, (size_t)(match - d.text) + j);
            covered = t >= 0 && d.tokens[t].reference_style == cases[i].role;
        }
        check(covered, cases[i].text);
    }
    sa_free(&d);
}
static void macro_templates(void) {
    SaDoc d; SaEdit e; int i;
    const char *names[] = {"NAME", "DAT_TOTAL", "OX", "DAT", "DAT_AE", "DAT_OUTPUT", "GRP", "GRP_CONDITION", "VAR", "VAR_FORMAT", "VST", "VST_FORMAT", "VST_CONDITION", "PCT_CONDITION"};
    d = parse("%macro CAT(NAME=,DAT_TOTAL=,OX=,DAT=,DAT_AE=,DAT_OUTPUT=,GRP=,GRP_CONDITION=,VAR=,VAR_FORMAT=,VST=,VST_FORMAT=,VST_CONDITION=,PCT_CONDITION=); %mend;");
    check(d.nm == 1 && d.macros[0].count == 14 && sa_skeleton(&d.macros[0], "\r\n", "  ", 1, &e), "14 keyword arguments form a terminated call");
    check(!strcmp(e.text, "%CAT(NAME=,\r\n       DAT_TOTAL=,\r\n       OX=,\r\n       DAT=,\r\n       DAT_AE=,\r\n       DAT_OUTPUT=,\r\n       GRP=,\r\n       GRP_CONDITION=,\r\n       VAR=,\r\n       VAR_FORMAT=,\r\n       VST=,\r\n       VST_FORMAT=,\r\n       VST_CONDITION=,\r\n       PCT_CONDITION=);"), "first parameter shares call line; remaining parameters align and retain CRLF");
    check(e.count == 14 && e.caret == 10 && !strstr(e.text, "%MACRO"), "call has 14 input stops and never inserts a definition");
    sa_edit_free(&e);
    for (i = 0; i < 14; ++i) d.macros[0].params[i].keyword = 0;
    check(sa_skeleton(&d.macros[0], "\n", "", 1, &e), "14 positional arguments form a terminated call");
    check(e.count == 14 && !strncmp(e.text, "%CAT(/* NAME */ ,\n     /* DAT_TOTAL */ ", 38) && strstr(e.text, "/* PCT_CONDITION */ );") && !strchr(e.text, '='), "real positional CAT keeps name comments without inventing keyword assignments");
    for (i = 0; i < 14; ++i) {
        const char *p = strstr(e.text, names[i]);
        check(p && e.starts[i] == e.ends[i] && e.starts[i] < strlen(e.text) && (i == 0 || e.starts[i] > e.starts[i-1]), "positional input stops are ordered empty value slots");
    }
    sa_edit_free(&e); sa_free(&d);
    d = parse("%macro CAT(a,b='Value'); %mend; %macro cat(A,B= 'Value' ); %mend; %macro CAT(a,b='value'); %mend; %macro CAT(b,a='Value'); %mend; %macro CAT(a=,b='Value'); %mend; %macro CAT(a); %mend;");
    check(d.nm == 6 && sa_macro_signature_equal(&d.macros[0], &d.macros[1]), "identical duplicate signatures ignore identifier case and outside whitespace");
    for (i = 2; i < d.nm; ++i) check(!sa_macro_signature_equal(&d.macros[0], &d.macros[i]), "different default case order kind or count remains ambiguous");
    d.macros[1].valid = 0; check(!sa_macro_signature_equal(&d.macros[0], &d.macros[1]), "invalid duplicate signature is never accepted as equal");
    sa_free(&d);
    d = parse("%macro EMPTY; %mend;"); check(sa_skeleton(&d.macros[0], "\n", "", 1, &e) && !strcmp(e.text, "%EMPTY;"), "no-argument call terminates without inventing parameters"); sa_edit_free(&e); sa_free(&d);
}
static void comment_enter(void) {
    static const struct { const char *text, *eol, *expected; int semicolon; } cases[] = {
        {"**********************  Demographics", "\n", ";\n", 1},
        {"** Demographics", "\r\n", ";\r\n", 1},
        {"    ******** \xEC\x9D\xB8\xEA\xB5\xAC\xED\x86\xB5\xEA\xB3\x84", "\r\n", ";\r\n    ", 1},
        {"\t*=================================", "\r", ";\r\t", 1},
        {"\t*=================================*", "\r", NULL, 1},
        {"*---------------------", "\n", ";\n", 1},
        {"\xEF\xBB\xBF  **** Demographics", "\n", ";\n  ", 1},
        {"* ordinary one-line comment", "\n", ";\n", 1},
        {"%* macro comment", "\n", ";\n", 1},
        {"******** Demographics   ", "\n", ";\n", 2},
        {"******** Demographics;", "\n", "\n", 1},
        {"******** Demographics;  ", "\n", "\n", 1},
        {"/* ******** Demographics", "\n", NULL, 1},
        {"x='******** Demographics", "\n", NULL, 1},
        {"/* first line\n******** Demographics", "\n", NULL, 1},
        {"* first line\n******** Demographics", "\n", NULL, 1},
        {"datalines;\n******** Demographics", "\n", NULL, 1},
        {"datalines4;\n******** Demographics", "\n", NULL, 1},
        {"******** Demographics", "\n", NULL, 0},
        {"x=2 ** 3", "\n", "\n", 1},
        {"x=2\n * 3", "\n", "\n ", 1}
    };
    size_t i; SaDoc d; SaEdit e; int result;
    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        d = parse(cases[i].text); result = sa_enter(&d, d.length, cases[i].eol, spaces4, 1, cases[i].semicolon, &e);
        check(cases[i].expected ? result && !strcmp(e.text, cases[i].expected) && e.caret == strlen(e.text) : !result,
            "comment semicolon handles titles separators encodings context existing terminators and Off");
        sa_edit_free(&e); sa_free(&d);
    }
    d = parse("******** Demographics\nproc print; run;");
    check(sa_enter(&d, 21, "\n", spaces4, 1, 1, &e) && !strcmp(e.text, ";\n"), "heading in an existing document closes before following code is swallowed"); sa_edit_free(&e); sa_free(&d);
    d = parse("*---------------------\nproc print; run;");
    check(sa_enter(&d, 22, "\n", spaces4, 1, 1, &e) && !strcmp(e.text, ";\n"), "dash separator closes before the following SAS statement"); sa_edit_free(&e); sa_free(&d);
    d = parse("* ordinary comment\ncontinued deliberately;");
    check(!sa_enter(&d, 18, "\n", spaces4, 1, 1, &e), "ordinary existing multiline comment retains its later terminator"); sa_edit_free(&e); sa_free(&d);
    d = parse("******** Demo remaining text");
    check(!sa_enter(&d, 13, "\n", spaces4, 1, 1, &e), "Enter in the middle of a heading does not insert a terminator"); sa_edit_free(&e); sa_free(&d);
    d = parse("******** Demo ;");
    check(!sa_enter(&d, 13, "\n", spaces4, 1, 1, &e), "an existing semicolon to the right of the caret is not duplicated"); sa_edit_free(&e); sa_free(&d);
}
static void statement_enter(void) {
    static const struct { const char *source, *suffix, *edit; int mode; } cases[] = {
        {"%PUT NOTE: [RTF RAW] &FILE_RTF_RAW.", "", ";\r\n", 1},
        {"%LET FILE_RTF_RAW = &PATH_PROJECT.&FILE_STEM.&RTF_OUTPUT_SUFFIX.\\_RAW\\.rtf", "", ";\r\n", 1},
        {"LIBNAME STATDAT  \"&PATH_PROJECT.\\STATDAT\"", "", ";\r\n", 1},
        {"FILENAME RTFOUT \"&FILE_RTF_RAW.\"", "", ";\r\n", 1},
        {"\tfilename rtfout DISK 'C:\\Reports;Draft\\report.rtf'", "", ";\r\n\t", 1},
        {"FILENAME RTFOUT \"&FILE_RTF_RAW.\"", " ;", "\r\n", 1},
        {"FILENAME RTFOUT", " \"&FILE_RTF_RAW.\"", "\r\n", 2},
        {"filename rtfout \"&FILE_RTF_RAW.", "", NULL, 1},
        {"filename rtfout clear", "", "\r\n", 1},
        {"filename rtfout clear", "", ";\r\n", 2},
        {"ODS RTF CLOSE", "", ";\r\n", 1},
        {"  ods rtf close\t", "", ";\r\n  ", 1},
        {"ods rtf close;", "", "\r\n", 1},
        {"ods rtf close", " ;", "\r\n", 1},
        {"ods rtf", " close", "\r\n", 1},
        {"ods rtf", "\r\n  close;", "\r\n", 1},
        {"ods rtf file='report.rtf'", "", "\r\n", 1},
        {"ods html close", "", "\r\n", 2},
        {"ods rtf close", "", "\r\n", 0},
        {"\t%let score = %eval(1 + 2) \t", "\r\n%put &score.;", ";\r\n\t", 1},
        {"%put %str(a;b)", "", ";\r\n", 1},
        {"libname statdat 'C:\\Data'", "", ";\r\n", 2},
        {"%put NOTE: ready;", "", "\r\n", 1},
        {"%put NOTE: ready", " ;", "\r\n", 1},
        {"%put NOTE: ready", "\r\n;", "\r\n", 1},
        {"%put NOTE:", " ready", "\r\n", 1},
        {"%put NOTE: ready", "", "\r\n", 0},
        {"%let score =", "", "\r\n", 1},
        {"%let score = %eval(1 +", "", "\r\n", 1},
        {"libname statdat \"C:\\Data", "", NULL, 1},
        {"x = a +\n    libname statdat 'C:\\Data'", "", "\r\n    ", 1},
        {"/*\n%put OK", "", NULL, 1},
        {"data x; datalines;\n%put OK", "", NULL, 1},
        {"set work.source", "", "\r\n", 1},
        {"set work.source", "", ";\r\n", 2},
        {"DATA TEMPDAT.DATASET_ADSL_DM", "", "\r\n", 0},
        {"DATA TEMPDAT.", "", "\r\n", 1},
        {"DATA TEMPDAT.DATASET_ADSL_DM", "\r\n;", "\r\n", 1},
        {"DATA TEMPDAT.DATASET_ADSL_DM", "\r\n    (keep=subject);", "\r\n", 1},
        {"DATA TEMPDAT.DATASET_ADSL_DM", "\r\n    WORK.SECOND;", "\r\n", 1},
        {"DATA TEMPDAT.DATASET_ADSL_DM", "\r\n    SET.SECOND;", "\r\n", 1},
        {"DATA TEMPDAT.DATASET_ADSL_DM", "\r\n    / view=WORK.RESULT;", "\r\n", 1},
        {"DATA TEMPDAT.DATASET_ADSL_DM (keep=", "", "\r\n", 1},
        {"DATA TEMPDAT.&TEMP_NAME.", "", "\r\n", 0},
        {"DATA TEMPDAT.&TEMP_NAME.", "\r\n;", "\r\n", 1},
        {"DATA TEMPDAT.&TEMP_NAME.", "\r\n    (keep=subject);", "\r\n", 1},
        {"DATA TEMPDAT.&TEMP_NAME.", "\r\n    SET.&SECOND.;", "\r\n", 1},
        {"DATA TEMPDAT.&TEMP_NAME.", "\r\n    &SECOND.;", "\r\n", 1},
        {"DATA TEMPDAT.&", "", "\r\n", 1},
        {"DATA TEMPDAT.&1.", "", "\r\n", 1},
        {"DATA &TARGET_LIB..", "", "\r\n", 1},
        {"DATA &TARGET_LIB.. &TEMP_NAME.", "", "\r\n", 1},
        {"DATA TEMPDAT.DATASET_ADSL_ENZ", "\r\n%LET GROUP=1;\r\n    SET work.source;\r\nRUN;", ";\r\n    ", 1},
        {"DATA TEMPDAT.DATASET_ADSL_ENZ", "\r\n%LET OTHER=next;\r\n    WORK.SECOND;", "\r\n", 1},
        {"DATA TEMPDAT.DATASET_ADSL_ENZ", "\r\n    CALL;", "\r\n", 1},
        {"PROC SORT\r\n    DATA=WORK.SOURCE", "", "\r\n    ", 1},
        {"x=(1;\r\n    DATA TEMPDAT.DATASET_ADSL_DM", "", "\r\n    ", 1},
        {"%INCLUDE FMTREF / ENCODING=\"&FORMAT_ENCODING.\"", "", ";\r\n", 1},
        {"%INCLUDE FMTREF", "", ";\r\n", 1},
        {"\t%inc 'C:\\Reports;Draft\\formats.sas' / SOURCE2", "", ";\r\n\t", 1},
        {"%include \"&PATH.\\setup.sas\"", "", ";\r\n", 1},
        {"%include mylib(first, \"second.sas\") other", "", ";\r\n", 1},
        {"%include mylib(first second) / source2 encoding='utf-8' lrecl=32767", "", ";\r\n", 1},
        {"%include fmtref /\r\n    encoding='utf-8'", "", ";\r\n    ", 1},
        {"%include mylib(\r\n    first,\r\n    second\r\n)", "", ";\r\n", 1},
        {"%include fmtref / s2=256", "", ";\r\n", 2},
        {"%include fmtref / encoding='utf-8'", "", "\r\n", 0},
        {"%include fmtref;", "", "\r\n", 1},
        {"%include fmtref", "\r\n;", "\r\n", 1},
        {"%include fmtref", "\r\n / encoding='utf-8';", "\r\n", 1},
        {"%include fmtref / source2", "\r\n encoding='utf-8'", "\r\n", 1},
        {"%include fmtref", "\r\nproc print; run;", ";\r\n", 1},
        {"%include fmtref", " / source2", "\r\n", 1},
        {"%include", "", "\r\n", 1},
        {"%include / source2", "", "\r\n", 1},
        {"%include fmtref /", "", "\r\n", 1},
        {"%include fmtref / encoding", "", "\r\n", 1},
        {"%include fmtref / encoding=", "", "\r\n", 1},
        {"%include fmtref / encoding=\"utf-8", "", NULL, 1},
        {"%include fmtref / unsupported=1", "", "\r\n", 1},
        {"%include mylib(first,", "", "\r\n", 1},
        {"%include mylib(first,)", "", "\r\n", 1},
        {"%inc(first)", "", "\r\n", 1},
        {"x=\r\n    %include fmtref", "", "\r\n    ", 1},
        {"/* %include fmtref", "", NULL, 1},
        {"x='%include fmtref", "", NULL, 1},
        {"data x; datalines;\r\n%include fmtref", "", NULL, 1},
        {"DATA work.result;\r\n    DROP VISIT", "\r\nRUN;", ";\r\n    ", 1},
        {"DATA work.result;\r\n    DROP visit1-visit3 old: &unused.", "", ";\r\n    ", 1},
        {"DATA work.result;\r\n    DROP visit", "\r\n        extra;\r\nRUN;", "\r\n    ", 1},
        {"DATA work.result;\r\n    DROP visit", "\r\n;\r\nRUN;", "\r\n    ", 1},
        {"DATA work.result;\r\n    DROP visit", "", "\r\n    ", 0},
        {"%TFL_SECTION(TYPE=TABLE, LEVEL=1, START=1)", "", ";\r\n", 1},
        {"\t%tfl_section(TYPE=TABLE, LEVEL=1, START=1)", "", ";\r\n\t", 1},
        {"%DO_MOCK_UP()", "", ";\r\n", 1},
        {"%CAT(x)", "", ";\r\n", 2},
        {"%CAT(x)", "", "\r\n", 0},
        {"%CAT(x);", "", "\r\n", 1},
        {"%CAT(x)", " ;", "\r\n", 1},
        {"%CAT(x)", "\r\n;", "\r\n", 1},
        {"%CAT(x)  ", "", ";\r\n", 1},
        {"%CAT(x)", " more", "\r\n", 1},
        {"%CAT(x)", "\r\nproc print; run;", ";\r\n", 1},
        {"%CAT(x)\r\n%CAT(y)", "", ";\r\n", 1},
        {"  %CAT(\r\n    x=1,\r\n    y=2\r\n  )", "", ";\r\n  ", 1},
        {"%CAT(nested=%inner(1), label='a)b', masked=%str(a;b))", "", ";\r\n", 1},
        {"%CAT(x /* ) */)", "", ";\r\n", 1},
        {"%CAT(x", "", "\r\n", 1},
        {"%CAT(\r\n    %inner(x)", "", "\r\n    ", 1},
        {"%CAT(x)", ")", "\r\n", 1},
        {"%CAT(x))", "", "\r\n", 1},
        {"%CAT(x); %CAT(y)", "", "\r\n", 1},
        {"x=%CAT(x)", "", "\r\n", 1},
        {"x=\r\n    %CAT(x)", "", "\r\n    ", 1},
        {"x=(1;\r\n    %CAT(x)", "", "\r\n    ", 1},
        {"%let result=\r\n    %CAT(x)", "", "\r\n    ", 1},
        {"%if &x. %then %CAT(x)", "", "\r\n", 1},
        {"%macro cat(x)", "", "\r\n", 1},
        {"%sysfunc(today())", "", "\r\n", 1},
        {"%qscan(a b, 1)", "", "\r\n", 1},
        {"%str(%CAT(x))", "", "\r\n", 1},
        {"/* %CAT(x)", "", NULL, 1},
        {"x='%CAT(x)", "", NULL, 1},
        {"data x; datalines;\r\n%CAT(x)", "", NULL, 1}
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        char source[256];
        SaEdit edit;
        strcpy(source, cases[i].source);
        strcat(source, cases[i].suffix);
        SaDoc d = parse(source);
        int result = sa_enter(&d, strlen(cases[i].source), "\r\n", spaces4, 1, cases[i].mode, &edit);
        check(cases[i].edit ? result && !strcmp(edit.text, cases[i].edit) && edit.caret == strlen(edit.text) : !result,
            cases[i].source);
        sa_edit_free(&edit);
        sa_free(&d);
    }
}
static void parenthesized_drop_enter(void) {
    static const struct { const char *prefix, *suffix, *replacement; int mode; } cases[] = {
        {"DATA TEMPDAT.DATASET_DM;\n    SET RAWDAT.DM;\n    %RENAME_SUFFIX(DATA=RAWDAT.DM);\n    DROP(VISIT)",
            "\nRUN;", " VISIT;\n    ", 1},
        {"data work.result;\n    do;\n        dRoP ( /* notes */ a b ) \t", "\n    end;\nrun;",
            " /* notes */ a b;\n        ", 1},
        {"data work.result;\n    drop(a1-a4 a--c &more.)", "", " a1-a4 a--c &more.;\n    ", 2},
        {"data work.result;\n    drop(a)", "", NULL, 0},
        {"data work.result;\n    drop(a)", "\n;", NULL, 1},
        {"data work.result;\n    drop(a);", "", NULL, 1},
        {"data work.result;\n    drop(a", ")", NULL, 1},
        {"data work.result;\n    drop()", "", NULL, 1},
        {"data work.result;\n    drop(a,b)", "", NULL, 1},
        {"data work.result;\n    drop(a=1)", "", NULL, 1},
        {"data work.result;\n    set raw.dm(drop=visit)", "", NULL, 1},
        {"data work.result;\n    x=\n        drop(a)", "", NULL, 1},
        {"data work.result;\n    %call(\n        drop(a)", "\n    );", NULL, 1},
        {"proc sql;\n    drop(a)", "", NULL, 1},
        {"proc datasets lib=work;\n    drop(a)", "", NULL, 1},
        {"data work.result; run;\n    drop(a)", "", NULL, 1}
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        char source[256];
        SaEdit edit;
        snprintf(source, sizeof(source), "%s%s", cases[i].prefix, cases[i].suffix);
        SaDoc d = parse(source);
        size_t pos = strlen(cases[i].prefix);
        int result = sa_enter(&d, pos, "\n", spaces4, 1, cases[i].mode, &edit);
        if (cases[i].replacement) {
            const char *args = strrchr(cases[i].prefix, '(');
            while (args > cases[i].prefix && args[-1] == ' ') --args;
            check(result && !strcmp(edit.text, cases[i].replacement) && edit.caret == strlen(edit.text) &&
                edit.replace_before == pos - (size_t)(args - cases[i].prefix), cases[i].prefix);
        } else {
            check(!edit.replace_before && (!result || edit.text[0] != ';'), cases[i].prefix);
        }
        sa_edit_free(&edit);
        sa_free(&d);
    }
}
static void reference_slices(void) {
    const char *program = "data source; datalines;\nselect fake.id;\n;\nrun; proc sql; "
        "select 'x;y', a.id from /* ; */\nlib.rows a; update lib.rows set x=b.y; quit; "
        "data lib.output; set lib.input; run;";
    SaDoc full = parse(program);
    for (int i = 0; i < full.nt; ++i) {
        int sql;
        size_t start = sa_reference_restart(&full, full.tokens[i].start, &sql);
        SaDoc slice;
        int matches = sa_lex_references(program + start, full.length - start, sql, &slice);
        int t = sa_token_at(&slice, full.tokens[i].start - start);
        check(matches && t >= 0 && slice.tokens[t].kind == full.tokens[i].kind &&
            slice.tokens[t].reference_style == full.tokens[i].reference_style,
            "reference window preserves SQL state, comments, strings and inline data across statement boundaries");
        sa_free(&slice);
    }
    sa_free(&full);
}
static void let_alignment(void) {
    const char *input = "%LET A=1;\r\n\t%let LONG\t=   %NRSTR(\"한글=a\");\r\n"
        "%lEt Z =%LOOKUP(KEY=2); /* Keep = */\r\n\r\n"
        "%LET B=3;\r\n%LET ZZ =  ;\r\n";
    const char *expected = "%LET A        = 1;\r\n\t%let LONG = %NRSTR(\"한글=a\");\r\n"
        "%lEt Z        = %LOOKUP(KEY=2); /* Keep = */\r\n\r\n"
        "%LET B  = 3;\r\n%LET ZZ = ;\r\n";
    SaDoc d = parse(input);
    char *formatted = sa_align_assignments(&d, 0, d.length, "\r\n", spaces4);
    check(formatted && !strcmp(formatted, expected),
          "LET alignment uses visual tab columns, groups across adjacent lines, and preserves values, CRLF and indentation");
    free(formatted);
    size_t after_group = (size_t)(strstr(input, "%lEt Z") - input);
    const char *expected_prefix = strstr(expected, "%lEt Z");
    formatted = sa_align_assignments(&d, 0, after_group, "\r\n", spaces4);
    check(formatted && strlen(formatted) == (size_t)(expected_prefix - expected) &&
          !memcmp(formatted, expected, strlen(formatted)), "LET alignment stays inside the selection");
    free(formatted); sa_free(&d);
    d = parse(expected);
    formatted = sa_align_assignments(&d, 0, d.length, "\r\n", spaces4);
    check(!formatted, "already aligned LET statements require no edit");
    free(formatted); sa_free(&d);

    d = parse("/*\n%let X=1;\n%let YYY=2;\n*/\n"
              "title 'text\n%let X=1;\n%let YYY=2;\n';\n"
              "datalines;\n%let X=1;\n%let YYY=2;\n;\n"
              "%let A=1;\n/* split */\n%let LONG=2;\n\n"
              "%let MASK=%nrstr(\n%let X=1;\n%let YYY=2;\n);\n");
    formatted = sa_align_assignments(&d, 0, d.length, "\n", spaces4);
    check(!formatted, "comments, strings, inline data, quoted macro text and isolated assignments are skipped");
    free(formatted); sa_free(&d);
}

static void macro_argument_alignment(void) {
    const char *input = "%PAGE_HEADER(\r\n    REPORT_TITLE=%SUPERQ(REPORT_TITLE),\r\n"
        "\tREPORT_DATE=&REPORT_DATE.,\r\n    PROTOCOL_NO=&PROTOCOL_NO.\r\n);\r\n";
    const char *expected = "REPORT_TITLE = %SUPERQ(REPORT_TITLE),\r\n"
        "\tREPORT_DATE  = &REPORT_DATE.,\r\n    PROTOCOL_NO  = &PROTOCOL_NO.";
    SaDoc d = parse(input);
    const size_t start = (size_t)(strstr(input, "REPORT_TITLE") - input);
    const size_t end = (size_t)(strstr(input, "\r\n);") - input);
    char *formatted = sa_align_assignments(&d, start, end, "\r\n", spaces4);
    check(formatted && !strcmp(formatted, expected),
        "selected macro arguments align using physical indentation, even if the call and the first indentation are outside the selection");
    free(formatted); sa_free(&d);

    input = "%OUTER(\n    P=%INNER(\n        FIRST=x=y,\n        SECOND_LONG='a=b'\n    ),\n"
        "    A=1,\n    VALUE=%LOOKUP(NAME=2),\n\n    GAP=3\n);\n";
    expected = "%OUTER(\n    P=%INNER(\n        FIRST       = x=y,\n        SECOND_LONG = 'a=b'\n    ),\n"
        "    A     = 1,\n    VALUE = %LOOKUP(NAME=2),\n\n    GAP=3\n);\n";
    d = parse(input);
    formatted = sa_align_assignments(&d, 0, d.length, "\n", spaces4);
    check(formatted && !strcmp(formatted, expected),
        "nested calls align their own consecutive arguments and keep embedded equals and isolated arguments intact");
    free(formatted); sa_free(&d);

    d = parse("%macro example(\n A=1,\n OTHER=2\n);\n%mend;\n"
        "x=1;\nlonger=2;\n"
        "%PUT %EVAL(\n    X=1,\n    LONGER=2\n);\n"
        "%DOIT(%NRSTR(\n    X=1,\n    LONGER=2\n));\n");
    formatted = sa_align_assignments(&d, 0, d.length, "\n", spaces4);
    check(!formatted, "ordinary assignments, macro definitions, built-in expressions and macro-quoted text are skipped");
    free(formatted); sa_free(&d);
}

static void inline_macro_argument_alignment(void) {
    const char *input = "%CAT(\r\n\t\tNAME=(\"&TITLE., n(%)\"), DAT_TOTAL=TEMPDAT.&TABLE_ID._INPUT,\r\n"
        "\t\tOX=WHERE PPROTFN=1, DAT=TEMPDAT.&TABLE_ID._INPUT,\r\n"
        "\t\tDAT_OUTPUT=TEMPDAT.&TABLE_ID._&VAR.,\r\n"
        "\t\tGRP=GRPNUM, GRP_CONDITION=WHERE GRPNUM IN(1,2),\r\n"
        "\t\tVAR=&VAR., VAR_FORMAT=&FMT., PCT_CONDITION=TOP\r\n);\r\n";
    const char *expected = "NAME          = (\"&TITLE., n(%)\"),\r\n"
        "\t\tDAT_TOTAL     = TEMPDAT.&TABLE_ID._INPUT,\r\n"
        "\t\tOX            = WHERE PPROTFN=1,\r\n"
        "\t\tDAT           = TEMPDAT.&TABLE_ID._INPUT,\r\n"
        "\t\tDAT_OUTPUT    = TEMPDAT.&TABLE_ID._&VAR.,\r\n"
        "\t\tGRP           = GRPNUM,\r\n"
        "\t\tGRP_CONDITION = WHERE GRPNUM IN(1,2),\r\n"
        "\t\tVAR           = &VAR.,\r\n"
        "\t\tVAR_FORMAT    = &FMT.,\r\n"
        "\t\tPCT_CONDITION = TOP";
    SaDoc d = parse(input);
    size_t start = (size_t)(strstr(input, "NAME") - input);
    size_t end = (size_t)(strstr(input, "\r\n);") - input);
    char *formatted = sa_align_assignments(&d, start, end, "\r\n", spaces4);
    check(formatted && !strcmp(formatted, expected),
        "packed named arguments are split and aligned with their original tabs, quoted commas, and value comparisons");
    free(formatted); sa_free(&d);

    input = "%CONT_P(ONE=%LOOKUP(X=1, Y=2), MORE=%STR(A, B), LAST='x,y');\n";
    expected = "\r\n\tONE  = %LOOKUP(X=1, Y=2),\r\n\tMORE = %STR(A, B),\r\n\tLAST = 'x,y'";
    d = parse(input);
    start = (size_t)(strstr(input, "ONE=") - input);
    end = (size_t)(strrchr(input, ')') - input);
    formatted = sa_align_assignments(&d, start, end, "\r\n", (SaIndent){4, 4, 1});
    check(formatted && !strcmp(formatted, expected),
        "a one-line call adopts the editor indentation and EOL without wrapping a nested or quoted value");
    free(formatted); sa_free(&d);

    input = "%CONT_P(\n    A=1, B=2, LONGER=3, KEEP=4\n);\n";
    d = parse(input);
    start = (size_t)(strstr(input, "B=2") - input);
    end = (size_t)(strstr(input, ", KEEP") - input);
    formatted = sa_align_assignments(&d, start, end, "\n", spaces4);
    check(formatted && !strcmp(formatted, "\n    B      = 2,\n    LONGER = 3"),
        "wrapping a partial argument selection keeps both boundaries and the adjacent arguments intact");
    free(formatted); sa_free(&d);

    input = "%LET A=%LOOKUP(X=1, Y=2);\n%LET LONG=3;\n";
    d = parse(input);
    formatted = sa_align_assignments(&d, 0, d.length, "\n", spaces4);
    check(formatted && !strcmp(formatted, "%LET A    = %LOOKUP(X=1, Y=2);\n%LET LONG = 3;\n"),
        "LET alignment preserves a call used as the assigned value");
    free(formatted); sa_free(&d);
}

static void tab_alignment(void) {
    SaIndent tabs = {8, 4, 1}, wide = {12, 12, 0};
    SaEdit e;
    const char *input = "proc sql;\r\n\t\tcreate table stat.adsl as\r\n\t\tselect BASE.*,\r\n"
        "     SUBJID as SUBJNO,\r\n\t\t  SMOKE\r\n       from temp.adsl as BASE\r\n       order by SUBJID;\r\nquit;";
    const char *expected = "proc sql;\r\n\t\tcreate table stat.adsl as\r\n\t\tselect BASE.*,\r\n"
        "\t\t\t   SUBJID as SUBJNO,\r\n\t\t\t   SMOKE\r\n\t\tfrom temp.adsl as BASE\r\n\t\torder by SUBJID;\r\nquit;";
    SaDoc d = parse(input), formatted;
    char *f = sa_format(&d, 0, d.length, tabs), *again;
    check(f && !strcmp(f, expected), "mixed SQL clause indentation and off-grid SELECT list align at visual columns 8 and 15");
    formatted = parse(expected);
    again = sa_format(&formatted, 0, formatted.length, tabs);
    check(again && !strcmp(again, expected), "SQL formatting is idempotent");
    free(again); sa_free(&formatted); free(f); sa_free(&d);

    d = parse("proc sql;\n\t\tselect\tA.x,\n  A.y\n from ds;\nquit;");
    f = sa_format(&d, strstr(d.text, "  A.y") - d.text, strstr(d.text, " from ds") - d.text, spaces4);
    check(f && !strcmp(f, "                A.y\n"), "a partial selection uses the original SELECT indentation and tab after keyword");
    free(f); sa_free(&d);
    d = parse("proc sql;\nselect distinct\n x,\n 'from,', /*,*/\n coalesce(a,\n b) as c,\n t.from\nfrom t\norder by x,\n y;\nquit;");
    f = sa_format(&d, 0, d.length, spaces4);
    check(f && !strcmp(f, "proc sql;\n    select distinct\n        x,\n        'from,', /*,*/\n        coalesce(a,\n    b) as c,\n        t.from\n    from t\n    order by x,\n    y;\nquit;"),
        "a standalone SELECT uses one indent step and ignores commas in comments, functions, strings and later clauses");
    free(f); sa_free(&d);
    d = parse("data x;\nselect (a);\nwhen (1) y=0;\nend;\nrun;");
    f = sa_format(&d, 0, d.length, wide);
    check(f && strstr(f, "\n            select (a);\n                        when"), "DATA step SELECT keeps structural formatting and supports a twelve-column tab width");
    free(f); sa_free(&d);
    d = parse("\t  proc sql;");
    check(sa_enter(&d, d.length, "\n", tabs, 1, 0, &e) && !strcmp(e.text, "\n\t  \t\n\t  QUIT;"), "Enter adds indentation to the next stop from a mixed prefix");
    sa_edit_free(&e); sa_free(&d);
    check(sa_snippet("psql", "\n", "\t  ", tabs, &e) && !strcmp(e.text, "PROC SQL;\n\t  \tSELECT \n\t  \tFROM \n\t  \tWHERE ;\n\t  QUIT;"), "SQL snippet uses the same tab stops as Enter");
    sa_edit_free(&e);
}
static void procedure_fields(void) {
    /* Expected text immediately before each Tab stop, in navigation order. */
    static const struct { const char *source, *fields[6], *ending; } cases[] = {
        {"PROC APPEND", {"BASE=", "DATA="}, "RUN;"},
        {"PROC CONTENTS", {"DATA=", "OUT="}, "RUN;"},
        {"PROC DATASETS", {"LIBRARY=", "CONTENTS DATA="}, "QUIT;"},
        {"PROC EXPORT", {"DATA=", "OUTFILE=", "DBMS=", "SHEET="}, "RUN;"},
        {"PROC FORMAT", {"VALUE ", " ", " = "}, "RUN;"},
        {"PROC FREQ", {"DATA=", "TABLES "}, "RUN;"},
        {"PROC GLM", {"DATA=", "CLASS ", "MODEL ", " = "}, "RUN;\nQUIT;"},
        {"PROC IMPORT", {"DATAFILE=", "OUT=", "DBMS=", "SHEET=", "GETNAMES="}, "RUN;"},
        {"PROC LIFETEST", {"DATA=", "TIME ", "*", "(", "STRATA "}, "RUN;"},
        {"PROC LOESS", {"DATA=", "MODEL ", " = "}, "RUN;"},
        {"PROC LOGISTIC", {"DATA=", "CLASS ", "MODEL ", " = "}, "RUN;"},
        {"PROC MEANS", {"DATA=", "CLASS ", "VAR "}, "RUN;"},
        {"PROC MIXED", {"DATA=", "CLASS ", "MODEL ", " = ", "RANDOM "}, "RUN;"},
        {"PROC NPAR1WAY", {"DATA=", "CLASS ", "VAR "}, "RUN;"},
        {"PROC PHREG", {"DATA=", "MODEL ", "*", "(", " = "}, "RUN;"},
        {"PROC PRINT", {"DATA=", "VAR "}, "RUN;"},
        {"PROC REPORT", {"DATA=", "COLUMN "}, "RUN;"},
        {"PROC SORT", {"DATA=", "OUT=", "BY "}, "RUN;"},
        {"PROC SQL", {"SELECT ", "FROM ", "WHERE "}, "QUIT;"},
        {"PROC SUMMARY", {"DATA=", "CLASS ", "VAR ", "OUTPUT OUT="}, "RUN;"},
        {"PROC TABULATE", {"DATA=", "CLASS ", "VAR ", "TABLE "}, "RUN;"},
        {"PROC TRANSPOSE", {"DATA=", "OUT=", "BY ", "ID ", "VAR "}, "RUN;"},
        {"PROC UNIVARIATE", {"DATA=", "VAR "}, "RUN;"}
    };
    size_t i;
    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        SaDoc d = parse(cases[i].source); SaEdit e;
        int j = 0, ok = sa_enter(&d, d.length, "\n", spaces4, 1, 0, &e);
        size_t n = ok ? strlen(e.text) : 0, end = strlen(cases[i].ending);
        while (cases[i].fields[j]) {
            size_t len = strlen(cases[i].fields[j]);
            ok = ok && j < e.count && e.starts[j] == e.ends[j] && e.starts[j] <= n &&
                (j ? e.starts[j] > e.starts[j-1] : e.starts[j] == e.caret) &&
                e.starts[j] >= len && !memcmp(e.text + e.starts[j] - len, cases[i].fields[j], len);
            ++j;
        }
        check(ok && e.count == j && n > end && !strcmp(e.text + n - end, cases[i].ending) &&
              !strchr(e.text, '|'), cases[i].source);
        sa_edit_free(&e); sa_free(&d);
    }
}
static void enter_templates(void) {
    const struct { const char *source, *edit; int enabled; } cases[] = {
        {"PROC IMPORT|", "\r\n    DATAFILE=\r\n    OUT=\r\n    DBMS=\r\n    REPLACE;\r\n    SHEET=;\r\n    GETNAMES=;\r\nRUN;", 1},
        {"proc import|", "\r\n", 0},
        {"proc import| datafile='a.csv'", "\r\n", 1},
        {"proc import datafile='a.csv'|", "\r\n", 1},
        {"proc import|\r\n    out=work.a;", "\r\n", 1},
        {"proc import|\r\nrun;", "\r\n", 1},
        {"proc import|;", "\r\n", 1},
        {"%let value=\r\nproc import|", "\r\n", 1},
        {"PROC SQL;|", "\r\n    \r\nQUIT;", 1},
        {"%CHECK_SUBJID(BASE=TEMP.ADSL_CT, DATA=RAW.PM, VISIT=1)\r\nPROC SQL;|", "\r\n    \r\nQUIT;", 1},
        {"%first(data=work.a(where=(visit=1)))\r\n%second()\r\nPROC SQL;|", "\r\n    \r\nQUIT;", 1},
        {"%let expression=\r\n%value()\r\nPROC SQL;|", "\r\n", 1},
        {"proc sql;|\r\n;\r\n/* spacer */\r\n;\r\n", "\r\n    \r\nQUIT;", 1},
        {"proc sql;|\r\n;\r\nquit;", "\r\n    ", 1},
        {"proc sql;|\r\n;\r\nselect * from sample;", "\r\n    ", 1},
        {"  pRoC sQl\r\n      noprint;|", "\r\n    \r\n  QUIT;", 1},
        {"proc sql;|\r\n/* existing */\r\nqUiT;", "\r\n    ", 1},
        {"proc sql;|\r\nselect * from sample;", "\r\n    ", 1},
        {"proc sql;| /* same line */", "\r\n    ", 1},
        {"proc sql;|\r\ndata next; run;", "\r\n    \r\nQUIT;", 1},
        {"%macro task;\r\nproc sql;|\r\n%mend;", "\r\n    \r\nQUIT;", 1},
        {"proc sql;|", "\r\n    ", 0},
        {"proc sql|", ";\r\n    SELECT \r\n    FROM \r\n    WHERE ;\r\nQUIT;", 1},
        {"proc sql|", "\r\n", 0},
        {"PROC SQL|\r\nselect * from sample;", "\r\n", 1},
        {"PROC SORT|\r\n    data=work.source;", "\r\n", 1},
        {"PROC MEANS|\r\n    DATA /* existing option */ = sample;", "\r\n", 1},
        {"proc freq|\r\n    tables a*b;\r\nrun;", "\r\n", 1},
        {"PROC SORT|;", "\r\n", 1},
        {"PROC SORT|ED", "\r\n", 1},
        {"PROC SORTED|", "\r\n", 1},
        {"PROC SO|", "\r\n", 1},
        {"PROC CUSTOM|", "\r\n", 1},
        {"PROC SORT|\r\ndata next; run;", "\r\n    DATA=\r\n    OUT=;\r\n    BY ;\r\nRUN;", 1},
        {"  Proc Freq|", "\r\n    DATA=;\r\n    TABLES ;\r\n  RUN;", 1},
        {"PROC EXPORT|", "\r\n    DATA=\r\n    OUTFILE=\r\n    DBMS=\r\n    REPLACE;\r\n    SHEET=;\r\nRUN;", 1},
        {"data work.sample;|", "\r\n    \r\nRUN;", 1},
        {"DATA TEMPDAT.DATASET_ADSL_DM|", ";\r\n    \r\nRUN;", 1},
        {"DATA TEMPDAT.DATASET_ADSL_DM|", ";\r\n    ", 0},
        {"  dAtA _NULL_|", ";\r\n    \r\n  RUN;", 1},
        {"DATA TEMPDAT.DATASET_ADSL_DM|\r\n    SET work.source;\r\nRUN;", ";\r\n    ", 1},
        {"DATA TEMPDAT.DATASET_ADSL_ENZ|", ";\r\n    \r\nRUN;", 1},
        {"DATA TEMPDAT.DATASET_ADSL_ENZ|\r\n    CALL MISSING(flag);\r\nRUN;", ";\r\n    ", 1},
        {"DATA TEMPDAT.DATASET_ADSL_ENZ|\r\n%LET OTHER=next;\r\nPROC PRINT;", ";\r\n    ", 1},
        {"DATA TEMPDAT.&TEMP_NAME.|", ";\r\n    \r\nRUN;", 1},
        {"DATA TEMPDAT.&TEMP_NAME|", ";\r\n    ", 0},
        {"DATA &TARGET_LIB..&TEMP_NAME.|\r\n    SET work.source;\r\nRUN;", ";\r\n    ", 1},
        {"DATA WORK.ADSL_&POP._SUMMARY|", ";\r\n    ", 0},
        {"DATA WORK.&&OUTPUT&i.|", ";\r\n    ", 0},
        {"DATA &TEMP_NAME.|", ";\r\n    ", 0},
        {"DATA WORK.SAMPLE|\r\n    x=1;\r\nRUN;", ";\r\n    ", 1},
        {"proc means data=sample;|", "\r\n    \r\nRUN;", 1},
        {"proc datasets lib=work;|", "\r\n    \r\nQUIT;", 1},
        {"proc custom;|", "\r\n    ", 1},
        {"%do i=1 %to 4;|", "\r\n    \r\n%END;", 1},
        {"%do %while(&more);|\r\n%end;", "\r\n    ", 1}
    };
    size_t i;
    SaDoc nested = parse("%macro load;\n  pRoC\tImPoRt\n%mend;");
    SaEdit edit;
    check(sa_enter(&nested, strlen("%macro load;\n  pRoC\tImPoRt"), "\n", spaces2, 1, 0, &edit) &&
          !strcmp(edit.text, "\n    DATAFILE=\n    OUT=\n    DBMS=\n    REPLACE;\n    SHEET=;\n    GETNAMES=;\n  RUN;") &&
          edit.count == 5 && edit.caret == strlen("\n    DATAFILE=") && edit.starts[0] == edit.caret &&
          !strcmp(edit.text + edit.starts[4], ";\n  RUN;"), "nested IMPORT preserves indentation and exposes five value fields");
    sa_edit_free(&edit); sa_free(&nested);
    for (i = 0; i < sizeof(cases)/sizeof(cases[0]); ++i) {
        char source[160]; SaDoc d; SaEdit e; size_t pos;
        strcpy(source, cases[i].source);
        pos = (size_t)(strchr(source, '|') - source);
        memmove(source + pos, source + pos + 1, strlen(source + pos));
        d = parse(source);
        check(sa_enter(&d, pos, "\r\n", spaces4, cases[i].enabled, 1, &e) && !strcmp(e.text, cases[i].edit), cases[i].source);
        sa_edit_free(&e); sa_free(&d);
    }
}
int main(void) {
    SaDoc d; SaEdit e; char *f; int i;
    const char *nested = "%macro CAT(a, b=mean(1,2), label='a,b', blank=);\r\n%let out=abc;\r\ndata result;\r\nif x then do;\r\nx=(1+2);\r\nend;\r\nrun;\r\nproc sql;\r\nselect * from result;\r\nquit;\r\n%do i=1 %to 3;\r\n%put &out;\r\n%end;\r\n%mend cat;";
    reference_slices();
    macro_argument_styles();
    macro_dataset_argument_styles();
    {
        const char *program = "proc sql; %let label=LEFT(Text) DATA=work.literal; "
            "%let value=\n  V1.0 & 2.Demographics; "
            "%let computed=%CHECK_SUBJID(DATA=RAW.PM); "
            "select A.id from work.real as A; quit;";
        static const struct { const char *text; int style; } cases[] = {
            {"LEFT(Text)", SA_STYLE_DEFAULT}, {"work.literal", SA_STYLE_DEFAULT},
            {"V1.0", SA_STYLE_DEFAULT}, {"2.Demographics", SA_STYLE_DEFAULT},
            {"RAW.PM", SA_STYLE_DATASET}, {"A.id", SA_STYLE_COLUMN},
            {"work.real", SA_STYLE_DATASET}
        };
        SaDoc let = parse(program);
        for (size_t j = 0; j < sizeof(cases) / sizeof(cases[0]); ++j) {
            const char *match = strstr(let.text, cases[j].text);
            check(match && sa_contextual_style(&let, sa_token_at(&let, (size_t)(match - let.text))) == cases[j].style,
                cases[j].text);
        }
        sa_free(&let);
    }
    procedure_fields();
    enter_templates();
    let_alignment();
    macro_argument_alignment();
    inline_macro_argument_alignment();
    tab_alignment();
    macro_templates();
    comment_enter();
    statement_enter();
    parenthesized_drop_enter();
    d = parse("proc sql; select LEFT /* gap */ (name), RIGHT(name), DM.id from t as DM LEFT JOIN q on t.id=q.id; "
        "quit; DM 'log; clear'; DM output \"clear\"; title 'LEFT(name)'; data x; x = obj.left(1); run;");
    {
        int functions = 0, statements = 0;
        for (i = 0; i < d.nt; ++i) {
            int style = sa_contextual_style(&d, i);
            if (style == SA_STYLE_FUNCTION) ++functions;
            if (style == SA_STYLE_STATEMENT) ++statements;
        }
        check(functions == 2 && statements == 2,
            "contextual colors select calls and DM commands while leaving joins, aliases, qualified names and quotes alone");
    }
    sa_free(&d);
    d = parse("/* before */ LiBnAmE /* between */\nTaBlE clear; "
        "proc sql; create table TABLE.results as select libname from work.TABLE; quit; "
        "%if &flag %then libname LEFT (work); "
        "libname _all_ list; if x = . then x=1; /* LIBNAME TABLE */");
    {
        const struct { const char *text; int style; } cases[] = {
            {"TaBlE clear", SA_STYLE_IDENTIFIER}, {"TABLE.results", SA_STYLE_DATASET},
            {"results as", SA_STYLE_DATASET}, {"work.TABLE", SA_STYLE_DATASET},
            {"TABLE;", SA_STYLE_DATASET}, {"LEFT (work)", SA_STYLE_IDENTIFIER},
            {"LiBnAmE /*", SA_STYLE_DEFAULT}, {"table TABLE", SA_STYLE_DEFAULT},
            {"from work", SA_STYLE_DEFAULT}, {"_all_ list", SA_STYLE_DEFAULT},
            {"then x=1", SA_STYLE_DEFAULT}, {"TABLE */", SA_STYLE_DEFAULT}
        };
        for (i = 0; i < (int)(sizeof(cases) / sizeof(cases[0])); ++i) {
            const char *match = strstr(d.text, cases[i].text);
            check(match && sa_contextual_style(&d, sa_token_at(&d, (size_t)(match - d.text))) == cases[i].style,
                cases[i].text);
        }
    }
    sa_free(&d);
    d = parse("proc sql; create table TEMP.ADSL_EN as select BASE.*, En.ICDTC, T.X, 1.25, 'Q.R', &v.suffix "
        "from TEMP.ADSL_DM as BASE left join RAW.EN as En on BASE.SUBJID=En.SUBJID "
        "where En.VISIT=0 order by BASE.SUBJID, T.Y; "
        "select a.from from (select q.a from raw.inner) a, raw.outer q order by a.from, q.b; "
        "%let filename=sample.sas; quit; data result.one; merge raw.first raw.second; run; "
        "proc sort data=lib.in out=lib.out; run; /* no.reference */");
    {
        const struct { const char *text; int role; } cases[] = {
            {"TEMP.ADSL_EN", SA_STYLE_DATASET}, {"TEMP.ADSL_DM", SA_STYLE_DATASET}, {"RAW.EN", SA_STYLE_DATASET},
            {"BASE.*", SA_STYLE_COLUMN}, {"En.ICDTC", SA_STYLE_COLUMN}, {"T.X", SA_STYLE_COLUMN},
            {"BASE.SUBJID", SA_STYLE_COLUMN}, {"En.SUBJID", SA_STYLE_COLUMN}, {"En.VISIT", SA_STYLE_COLUMN},
            {"T.Y", SA_STYLE_COLUMN}, {"a.from", SA_STYLE_COLUMN}, {"raw.inner", SA_STYLE_DATASET},
            {"raw.outer", SA_STYLE_DATASET}, {"q.b", SA_STYLE_COLUMN}, {"result.one", SA_STYLE_DATASET},
            {"raw.first", SA_STYLE_DATASET}, {"raw.second", SA_STYLE_DATASET}, {"lib.in", SA_STYLE_DATASET},
            {"lib.out", SA_STYLE_DATASET}, {"1.25", SA_STYLE_DEFAULT}, {"Q.R", SA_STYLE_DEFAULT},
            {"&v.suffix", SA_STYLE_DEFAULT}, {"sample.sas", SA_STYLE_DEFAULT}, {"no.reference", SA_STYLE_DEFAULT}
        };
        for (i = 0; i < (int)(sizeof(cases) / sizeof(cases[0])); ++i) {
            const char *match = strstr(d.text, cases[i].text);
            int covered = match != NULL;
            for (size_t j = 0; covered && j < strlen(cases[i].text); ++j) {
                int t = sa_token_at(&d, (size_t)(match - d.text) + j);
                covered = t >= 0 && d.tokens[t].reference_style == cases[i].role;
            }
            check(covered, cases[i].text);
        }
    }
    sa_free(&d);
    d = parse(nested);
    check(d.nm == 1 && d.macros[0].valid && d.macros[0].count == 4, "multiline-capable macro signature");
    check(!d.macros[0].params[0].keyword && d.macros[0].params[1].keyword, "positional and keyword parameters distinguished");
    check(!strcmp(d.macros[0].params[1].value, "mean(1,2)") && !strcmp(d.macros[0].params[2].value, "'a,b'"), "nested commas and quoted defaults preserved");
    check(kinds(&d, SA_SELECT) == 0 && kinds(&d, SA_PROC) == 1 && kinds(&d, SA_DO) == 1 && kinds(&d, SA_MDO) == 1, "SQL SELECT is not DATA-step SELECT");
    check(d.nd == 0, "balanced nested fixture has no warnings");
    check(sa_definition(&d, "OUT", SA_SYM_VAR, d.length) >= 0 && sa_definition(&d, "cat", SA_SYM_MACRO, 0) >= 0, "case-insensitive symbol definitions");
    check(sa_skeleton(&d.macros[0], "\r\n", "  ", 0, &e), "generate mixed macro skeleton");
    check(strstr(e.text, "/* a */ ") && !strstr(e.text, "a=") && strstr(e.text, "b=mean(1,2)"), "positional placeholders do not become keyword assignments");
    check(e.count == 4 && e.starts[0] == e.ends[0] && e.ends[1] > e.starts[1] && e.text[strlen(e.text)-1] == ')', "tab stops and no invented macro-call semicolon");
    sa_edit_free(&e); sa_free(&d);
    d = parse("/* %macro false; do; */\n* don't parse %macro fake;\n%* proc sql;\nx='do; %macro nope;';\ndata x; input x; datalines;\ndo; %macro data;\n;\nrun;");
    check(d.nm == 0 && kinds(&d, SA_DO) == 0 && kinds(&d, SA_PROC) == 0, "comments strings and inline data excluded");
    check(sa_context(&d, 4) == SA_COMMENT && sa_context(&d, (size_t)(strstr(d.text, "nope")-d.text)) == SA_STRING, "lexical cursor context"); sa_free(&d);
    d = parse("%macro TEST;\n%do;\n%mend ABC;"); check(d.nd >= 2, "mismatched name and missing macro END warnings"); sa_free(&d);
    d = parse("data a; x=1;\nproc print; run;"); check(d.nd == 1 && d.diagnostics[0].severity == 2, "implicit step ending is hint not error"); sa_free(&d);
    d = parse("proc sql; select x from y; run;"); check(d.nd >= 1 && d.blocks[0].close < 0, "RUN does not terminate SQL block"); sa_free(&d);
    d = parse("x='unterminated"); check(d.nd == 1 && sa_context(&d, d.length) == SA_STRING, "unclosed quote at EOF"); sa_free(&d);
    d = parse("/* unfinished"); check(d.nd == 1 && sa_context(&d, d.length) == SA_COMMENT, "unclosed block comment at EOF"); sa_free(&d);
    d = parse("run"); check(sa_enter(&d, d.length, "\r\n", spaces4, 1, 1, &e) && !strcmp(e.text, ";\r\n"), "safe semicolon RUN"); sa_edit_free(&e); sa_free(&d);
    d = parse("proc means data=test"); check(sa_enter(&d, d.length, "\n", spaces4, 1, 1, &e) && !strcmp(e.text, "\n"), "multiline PROC never terminated automatically"); sa_edit_free(&e); sa_free(&d);
    d = parse("set first"); check(sa_enter(&d, d.length, "\n", spaces4, 1, 1, &e) && !strcmp(e.text, "\n"), "safe mode preserves multiline SET"); sa_edit_free(&e);
    check(sa_enter(&d, d.length, "\n", spaces4, 1, 2, &e) && !strcmp(e.text, ";\n"), "aggressive mode is opt-in"); sa_edit_free(&e); sa_free(&d);
    d = parse("%CAT(x)"); check(sa_enter(&d, d.length, "\n", spaces4, 1, 1, &e) && !strcmp(e.text, ";\n"), "standalone macro invocation receives a semicolon in Safe mode"); sa_edit_free(&e); sa_free(&d);
    d = parse("  %macro test;"); check(sa_enter(&d, d.length, "\n", spaces4, 1, 1, &e) && !strcmp(e.text, "\n    \n  %MEND test;") && e.caret == 5, "macro closer is uppercase and preserves name indent and cursor"); sa_edit_free(&e); sa_free(&d);
    d = parse("do;\nend;"); check(sa_enter(&d, 3, "\n", spaces4, 1, 1, &e) && !strstr(e.text, "END;"), "existing matching closer not duplicated"); sa_edit_free(&e); sa_free(&d);
    d = parse("%if x %then %do;"); check(sa_enter(&d, d.length, "\r", spaces2, 1, 1, &e) && !strcmp(e.text, "\r  \r%END;"), "conditional macro DO completion"); sa_edit_free(&e); sa_free(&d);
    d = parse("do;"); check(sa_enter(&d, d.length, "\n", spaces4, 1, 1, &e) && !strcmp(e.text, "\n    \nEND;"), "ordinary DO adds uppercase END"); sa_edit_free(&e); sa_free(&d);
    d = parse("x='line"); check(!sa_enter(&d, d.length, "\n", spaces4, 1, 2, &e), "no automatic edit inside string"); sa_free(&d);
    d = parse("data a;\nif x then do;\nx=1;\nend;\nrun;\n"); f = sa_format(&d, 0, d.length, spaces4);
    check(f && !strcmp(f, "data a;\n    if x then do;\n        x=1;\n    end;\nrun;\n"), "structural indentation"); free(f); sa_free(&d);
    d = parse("data a;\ninput x;\ndatalines;\n  raw text\n;\nrun;\n"); f = sa_format(&d, 0, d.length, spaces4);
    check(f && strstr(f, "\n  raw text\n;\n"), "formatter preserves inline data bytes"); free(f); sa_free(&d);
    check(sa_snippet("pfreq", "\n", "", spaces4, &e) && e.count == 2 && !strcmp(e.text, "PROC FREQ DATA=;\n    TABLES ;\nRUN;"), "uppercase PROC FREQ snippet stops"); sa_edit_free(&e);
    check(sa_snippet("psql", "\r\n", "    ", spaces4, &e) && e.count == 3 && !strcmp(e.text, "PROC SQL;\r\n        SELECT \r\n        FROM \r\n        WHERE ;\r\n    QUIT;"), "uppercase SQL snippet and CRLF indentation"); sa_edit_free(&e);
    check(sa_snippet("pDaTa", "\n", "", spaces4, &e) && e.count == 2 && !strcmp(e.text, "DATA ;\n    SET ;\nRUN;"), "mixed-case trigger generates uppercase DATA template"); sa_edit_free(&e);
    check(sa_snippet("%MACRO", "\r\n", "  ", spaces4, &e) && e.count == 3 &&
        !strcmp(e.text, "%MACRO ();\r\n    \r\n  %MEND;"), "macro definition template includes parameters body and MEND with CRLF indentation"); sa_edit_free(&e);
    check(sa_snippet("%DO", "\n", "", spaces4, &e) && e.count == 1 && !strcmp(e.text, "%DO;\n    \n%END;"), "macro DO template includes END"); sa_edit_free(&e);
    check(sa_snippet("%IF", "\n", "", spaces4, &e) && e.count == 2 && !strcmp(e.text, "%IF  %THEN %DO;\n    \n%END;"), "macro IF template includes condition body and END"); sa_edit_free(&e);
    d = parse("%macro q(a=%str(a,b; c),b=%str(%'));\n%mend;\n%let out=x; title \"Result &out\";");
    check(d.nm == 1 && d.macros[0].valid && d.macros[0].count == 2 && d.nd == 0, "macro quoting masks commas semicolons and escaped unmatched quote");
    { int refs = 0; for (i = 0; i < d.ns; ++i) if (d.symbols[i].kind == SA_SYM_VAR && !d.symbols[i].definition && sa_equal(d.symbols[i].name, "out")) ++refs; check(refs == 1, "macro references in double quoted strings indexed"); } sa_free(&d);
    d = parse("%macro many(\n    x,\n    y=\n);"); check(sa_enter(&d, d.length, "\n", spaces4, 1, 1, &e) && strstr(e.text, "%MEND many;"), "multiline macro header structural completion"); sa_edit_free(&e); sa_free(&d);
    { char *large = calloc(1, 400001); size_t n = 0; for (i = 0; i < 10000; ++i) n += sprintf(large + n, "do;\nx=1;\nend;\n"); d = parse(large); f = sa_format(&d, 0, d.length, spaces4); check(d.nb == 10000 && f && strlen(f) > d.length, "large block list formatting completes with bounded memory"); free(f); sa_free(&d); free(large); }
    for (i = 0; i < 200; ++i) { char fuzz[512]; int j; unsigned x = (unsigned)i + 1; for (j = 0; j < 511; ++j) { x = x * 1664525u + 1013904223u; fuzz[j] = "abc%&;()'\"/* \r\n"[x % 15]; } fuzz[511] = 0; d = parse(fuzz); sa_free(&d); }
    printf("SAS engine: %d checks, %d failures\n", checks, failures); return failures ? 1 : 0;
}
