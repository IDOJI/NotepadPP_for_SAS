/* Query example */
proc sql;
    create table work.summary as
    SeLeCt DM.*, EN.visit label="방문 일자", abs(EN.score) as score,
           LeFt (EN.name) as first, right(EN.name) as last,
           left /* keep this comment */ (EN.name) as trimmed
       from work.subjects as DM
    LEFT join work.visits as EN
      on DM.id = EN.id and EN.visit = 0
    RIGHT OUTER JOIN work.names as N on N.id = DM.id
	   order BY DM.id;
quit;
Dm 'log; clear'; dm output "clear";
/* left(comment) and dm 'log' */
%let literal="right(quoted)";
%let text='it''s left(literal)';
%let report=summary;

LIBNAME RAW "&path_raw.";
LIBNAME STAT "&path_stat.";
LIBNAME TEMP "&path_temp.";
LIBNAME TABLE "&path_table." access=readonly;
LiBnAmE /* library */ SeLeCt clear;
proc sql;
    create table TABLE.results as select * from work.TABLE;
    alter table TABLE.results add status char(1);
    drop table TABLE.results;
quit;

proc sql;
    create table TEMP.ADSL_EN as
    select BASE.*, EN.ICDTC label="EN.ICDTC"
    from TEMP.ADSL_DM as BASE
    left join RAW.EN as EN on BASE.SUBJID = EN.SUBJID
    where EN.VISIT = 1.25 /* BASE.SUBJID */
    order by BASE.SUBJID;
quit;

LIBNAME /* edit probe */
    TABLE clear;

data _null_;
    cleaned = compress("example", '"', "");
    note = 'it''s a "quoted" value';
    message = "say ""hello"" to O'Brien";
    lines = 'first "line
second ''line''';
    empty = '';
run;
%let apostrophe = %str(%');
%* Reporter's note about "quotes";
proc contents data=work.example noprint; run;
data work.quote_check; set work.example; if name="GROUP"; run;
data work.people;
    input name $40.;
    datalines4;
O'Brien
a record with an unmatched "
;;;;
run;
proc print data=work.people; run;

proc /* format options can span lines */
    format;
    /* Common formats */
    vAlUe VISIT
        0 = "등록"
        1 = "V1";
    value value 1 = "VALUE text";
    invalue visit_in 'V1' = 1 other = .;
    picture visit_pic 0-9 = '09';
run;
data work.format_check;
    value = 1;
    picture = value;
run;

data TEMP.flags;
    set TEMP.flags(rename=(flag=flag_raw));
    array raw_val[1] $ flag_raw;
    array fmt_val[1] flag;
    do i = 1 to DIM(raw_val);
        select (UPCASE(STRIP(raw_val[i])));
            when ("YES") fmt_val[i] = 1;
            when ("NO") fmt_val[i] = 2;
            OTHERWISE DO;
                putlog "ERROR: Invalid Yes/No value." i=;
                ABORT CANCEL;
            end;
        end;
    end;
    otherwise = 0;
    cancel = 1;
    dim = strip;
run;

%CHECK_SUBJID(BASE=TEMP.ADSL_CT, DATA=RAW.PM, VISIT=1);
/* ## Left Join */
%LEFT_JOIN(
    X   = TEMPDAT.DATASET_DM,
    Y   = TEMPDAT.DATASET_EN,
    BY  = SUBJID,
    OUT = TEMPDAT.DATASET_DM_EN
);
/* ## Full Join */
%FULL_JOIN(
    X   = TEMPDAT.ADCTH_CTHY,
    Y   = RAWDAT.CTH,
    BY  = SUBJID,
    OUT = TEMPDAT.AD
);
%JOIN_WITH_OPTIONS(
    X /* left input */ = TMPDATA.LEFT_IN(DROP=VISIT),
    BY %* join keys;
        = SUBJECT_ID
);
%check_nested(label="a,b", value=%inner(where=2),
              DaTa /* input */ = work.followup);
%TABLE_SETUP(
    TITLE = Table &TABLE_NO. 인구통계학적 특성: PP Set,
    SOURCE = ADSL,
    GRP = GRPNUM,
    GRP_CONDITION = WHERE GRPNUM IN(1,2)
);
%TABLE_SETUP(
    LABEL /* caption */ =
        Population (Eligible,
        Table Set %SYSFUNC(MAX(3,9))
        Report),
    GRP_CONDITION = WHERE GRPNUM IN(3,4)
);

/* Unquoted macro values are text, independent of the theme. */
%let cfg_protocol = STUDY-05;
%let cfg_title = 1.Analysis Sets & 2.Demographics V1.0 50%;
%let cfg_date = 2026-12-10;
%let cfg_words = LEFT(Text) DATA=work.literal;
%let cfg_ref = &cfg_title. &&cfg_indirect.;
%let cfg_multi =
    *continued & 3.Followup
    /* value comment */ V2.0;
%let cfg_expr = %eval(31+2) Final-09;
%let cfg_quoted = "quoted & value";
data work.let_followup; z = 987 + 4; if a & b then z = 5; run;

%IF NOT &_TFL_PUBLISHED.
    OR &SYSCC.>4 AND &ready %THEN %DO;
    %PUT NOTE: PUBLISHED=&_TFL_PUBLISHED.;
    %PUT "한글 &&quoted_indirect.. &quoted_ref." '&literal_ref.' /* &comment_ref. */;
    %LET _TFL_CLOSE_RC=&SYSERR.;
    %LET _TFL_CLOSE_CC=%SYSFUNC(MAX(&SYSCC.,&_TFL_CLOSE_RC.));
    %PUT %SUPERQ(_TFL_CLOSE_RC);
%END;

%LET RTF_OUTPUT_SUFFIX = %NRSTR(DLTS-05_TFLs Program(V1.0)_1.Analysis Sets & 2.Demographics_&TEMP_NAME.)&TEMP_NAME.;
%let cfg_masked = %nrstr(
    (masked &no_expand. &&mask_suffix.. R&D %) literal); 3.Mask
);
%let cfg_after_mask = %eval(47+6) &after_mask.;

%MACRO RUN_INIT;
%MEND RUN_INIT;
%MACRO PP_CONT(VAR, TITLE);
    %CONT_P(NAME="&TITLE.", OX=WHERE PPROTFN=1);
    TITLE "Output caption";
%MEND PP_CONT;
%MACRO TEST_HEADER(
    VAR,
    /* Positional and keyword parameters can share a header. */
    TiTlE,
    DATA=%STR(note;more),
    LABEL=%SYSFUNC(STRIP(&TITLE.))
);
%MEND TEST_HEADER;
%RUN_INIT;
%NEXT_TFL(LEVEL=2);
%LET SYSCC=%SYSFUNC(MAX(&SYSCC.,8));
%IF &SYSCC.>4 %THEN %DO;
    %CHECK_DATASETS;
%END;
%INCLUDE "init.sas";

/* #NoSpace */
/* ======= */
/* # */
/* # Inline note */ %PUT Finished;
title "/* ## Quoted text */";

/* ============================ */
/* */
/* Project: PK summary */
/* Owner: 통계 팀 */
	/* Output: analysis tables */
/* ============================ */
