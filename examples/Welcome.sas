/* ========================================================================================== */
/* # SAS Outline */
/* ========================================================================================== */
/* Click Summary statistics in the outline to jump to the PROC MEANS step. */
/* Press Ctrl+Shift+O to show or hide the panel. */

/* ## Write a heading */
/* Type # on a blank line and press Space. Write the title between the two borders. */
/* Use ## for a child and ### for its child. Headings can go six levels deep. */

/* ### Comment banners */
/* A three-line banner makes a top-level heading. End the last line with a semicolon. */
*======================================================================*
* Class records
*======================================================================*;
/* These two-line banners each make a second-level heading. */
*======================================================================*
* Import measurements;
************************************************************************;
* Check age groups;

/* ### Dividers */
/* Type ----, ==== or #### on its own line and press Enter for a divider made of that character. */
*----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------;

/* ### Heading colors */
/* Add @ signs to color a title in the outline. The signs appear only in the source. */
/* # @ Red */
/* ## @@ Teal */
/* ### @@@ Lime */
/* #### @@@@ Pink */
/* ##### @@@@@ Orange */
/* ###### @@@@@@ Purple */

/* # Work with the outline */
/* ## Find a section */
/* Click a title to bring its code to the top of the editor. The red dot marks the current section. */
/* Type part of a title in the search box. Enter finds the next match. Esc clears the search. */
/* Press Ctrl+Shift+S to find the cursor's section in the outline. */
/* Press Alt+Shift+R to lock this tab while you browse or copy code. Press it again to edit. */
/* To put a floating panel back beside the editor, click Dock to editor. */

/* ## Fold headings */
/* Click the arrow beside a title to fold or unfold its children. */
/* Collapse All shows only top-level titles. To show two levels, choose ## and click Expand All. */
/* Choose no limit to show every level. To keep a branch folded, right-click it and exclude it from Expand All. */
/* Expand Current Section opens the branch at the cursor, including its deeper headings. */

/* ## Move a section */
/* Drop a ## or deeper subsection onto the middle of another title to move it under that title. */
/* Its code and children move together, and their # levels adjust to the new parent. */
/* Drop at the top or bottom edge of a same-level heading to place the section before or after it. */
/* To change depth in place, right-click the heading and choose the command to add or remove one #. */
/* Try dragging Macro completion to the top edge of Work with the outline. Press Ctrl+Z to undo the move. */
/* In the full workspace, dropping on the center of a # title can nest the dragged section under it. */
/* Right-click a title to rename it, delete it, or copy the section with its code. */
/* In the editor, select heading lines and use Ctrl+Shift++ or Ctrl+Shift+- to change their depth together. */
/* The selection must fit within levels 1 through 6. Ctrl+Z undoes the change in one step. */
/* Ctrl+Alt+Shift+Down selects the current section through its last child. */

/* ## Files, tabs, and settings */
/* Click Template beside Theme to open a fresh SAS tab from a saved program. */
/* Add your own .sas files to the Templates folder beside the portable EXE. */
/* Choose File > New SAS file... to name and open a new file. */
/* With .sas files associated with the portable launcher, double-click another file to open it in a new tab. */
/* Ctrl+Tab moves right through the open tabs. On the last tab it takes you back to the first. */
/* Ctrl+Shift+Tab moves left. On the first tab it takes you to the last. */
/* Use the view list to switch between sections, SAS structure, diagnostics, references, and the macro library. */
/* To reindent code, select the lines and choose Plugins > SAS Outline > Format SAS selection (indentation). */
/* Font (pt) sets the outline text size. Under Settings, use the advanced options to set minimum banner lengths. */
/* Click Apply to use the new lengths. Explicit # headings always use the depth you type. */
/* Press Ctrl+Alt+Shift+S to find a command by name or shortcut. Double-click its shortcut to assign new keys. */

/* ## Read PROC SQL colors */
/* LEFT JOIN uses the keyword color. In left(name), LEFT uses the function color. */
/* DM is a table name or alias in DM.id. At the start of dm 'log; clear'; it is a command. */

/* # Macro completion */
/* ## Write a definition */
/* On a blank line, type %ma and choose %MACRO with Tab, Enter, or a click. */
/* Type the name, press Tab for the parameters, then Tab again for the body. %MEND is already in place. */
/* Shift+Tab moves back a field. Esc ends field navigation. */
/* Try %DO for a paired %END, %IF for a conditional block, or %LET for a name and value. */
/* Type PROC SQL; and press Enter. Write the query on the blank line above QUIT;. */
/* In an expression, complete %SCAN, type the first argument, then press Tab for the second. */
/* Turn these on or off in Settings under Complete SAS blocks and macro templates. */
/* Generated SAS keywords are uppercase. Completing a name on a line with arguments keeps those arguments. */
/* To open suggestions manually, choose Plugins > SAS Outline > Complete SAS code / macro. */

/* ## Use your own macros */
/* Add a macro folder on C: or D: in Settings and rescan. Select Macro Library to browse the definitions. */
/* Click a macro in the list to open its file. In the editor, type % and part of its name to complete a call. */
/* The completion includes the defined parameters. If definitions disagree on parameters, it inserts just the name. */
/* After changing a library folder, choose Plugins > SAS Outline > Rescan SAS macro library. */

/* # Example using SASHELP.CLASS */
/* ## Comment and uncomment code (Ctrl+Shift+C) */
/* Click anywhere on the OPTIONS line below. Press Ctrl+Shift+C to comment out that line. */
/* Press Ctrl+Shift+C again to remove the comment and restore the statement. */
options nodate nonumber;

/* To toggle several lines, select the whole PROC MEANS step under Summary statistics, */
/* from PROC MEANS through RUN. Press Ctrl+Shift+C twice, keeping the selection between presses. */

/* ## Group the students by age */
%let example_name = class_demo;

data work.&example_name.;
    set sashelp.class;
    length age_group $8;
    if age < 13 then age_group = "Younger";
    else age_group = "Older";
run;

/* ## Summary statistics */
proc means data=work.&example_name. n mean std;
    class sex;
    var age height weight;
run;

/* ## Print a sample */
%macro show_sample(data=, maxobs=5);
    proc print data=&data. (obs=&maxobs.);
    run;
%mend;

%show_sample(data=work.&example_name., maxobs=5);
