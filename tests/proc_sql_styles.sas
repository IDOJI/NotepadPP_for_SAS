/* Query example */
proc sql;
    create table work.summary as
    SeLeCt DM.*, EN.visit label="방문 일자", abs(EN.score) as score
    from work.subjects as DM
    LEFT join work.visits as EN
      on DM.id = EN.id and EN.visit = 0
    order BY DM.id;
quit;
%let report=summary;
