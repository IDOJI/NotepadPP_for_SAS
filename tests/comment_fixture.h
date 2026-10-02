/* User's selection, with CRLF and Korean UTF-8 preserved byte for byte. */
static const char nested_comment_original[] =
    "DATA OUTDAT.EXAMPLE_OUT;\r\n"
    "SET WORK.EXAMPLE_GENDER\r\n"
    "WORK.EXAMPLE_AGE_N\r\n"
    "WORK.EXAMPLE_AGE_C;\r\n"
    "/*WORK.EXAMPLE_HEIGHT*/\r\n"
    "/*WORK.EXAMPLE_WEIGHT;*/\r\n"
    "IF NAME=\"\xEC\x97\xB0\xEB\xA0\xB9, n(%)\" THEN PVALUE=\"\";\r\n"
    "RUN;";
static const char nested_comment_flat[] =
    "DATA OUTDAT.EXAMPLE_OUT;\r\n"
    "SET WORK.EXAMPLE_GENDER\r\n"
    "WORK.EXAMPLE_AGE_N\r\n"
    "WORK.EXAMPLE_AGE_C;\r\n"
    "WORK.EXAMPLE_HEIGHT\r\n"
    "WORK.EXAMPLE_WEIGHT;\r\n"
    "IF NAME=\"\xEC\x97\xB0\xEB\xA0\xB9, n(%)\" THEN PVALUE=\"\";\r\n"
    "RUN;";
