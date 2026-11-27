/* # Class measurements */
/* ## Prepare the source data */
%let minimum_age = 13;

data work.class_measurements;
    set sashelp.class;
    where age >= &minimum_age.;
    height_cm = round(height * 2.54, 0.1);
    label height_cm = "Height (cm)";
run;

/* ## Summarize by age */
proc means data=work.class_measurements mean min max;
    class age;
    var height_cm;
run;

/* # Review the results */
/* ## Compare with a SQL query */
proc sql;
    select age, count(*) as students,
           mean(height_cm) as mean_height format=6.1
    from work.class_measurements
    group by age
    order by age;
quit;
