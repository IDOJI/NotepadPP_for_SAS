/* # Summarize class data */
PROC SQL;
    SELECT sex, COUNT(*) AS students
    FROM sashelp.class
    GROUP BY sex;
QUIT;
