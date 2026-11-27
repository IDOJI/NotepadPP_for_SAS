/* # SAS Editor */
/* Click a heading to jump to it. Use Outline, Structure, and Diagnostics to
   navigate the same file. Choose View > Appearance to change the theme. */

/* ## Prepare measurements */
data work.class_measurements;
    set sashelp.class;
    height_cm = height * 2.54;
run;

/* ## Compare age groups */
proc means data=work.class_measurements mean min max;
    class age;
    var height_cm;
run;

/* # Explore a macro */
%macro report(age=14);
    proc print data=work.class_measurements;
        where age = &age.;
    run;
%mend;

%report(age=14);
