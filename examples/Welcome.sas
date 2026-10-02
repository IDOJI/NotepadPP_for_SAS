/* # SAS Outline에 오신 것을 환영합니다 */
/* ## 이 예제 사용법 */
/* 제목을 클릭하면 해당 코드로 이동합니다. # / ## / ### 주석은 계층을 표시합니다. */
/* 앱의 outline 설정에서 글꼴 크기와 섹션 구분 기준을 조절할 수 있습니다. */

/* # 예제 분석: SASHELP.CLASS */
/* ## 설정 */
options nodate nonumber;
%let example_name = class_demo;

/* ## 분석용 데이터 만들기 */
data work.&example_name.;
    set sashelp.class;
    length age_group $8;
    if age < 13 then age_group = "Younger";
    else age_group = "Older";
run;

/* ## 요약 통계 */
proc means data=work.&example_name. n mean std;
    class sex;
    var age height weight;
run;

/* ### 그룹별 데이터 확인 */
proc print data=work.&example_name. (obs=8);
    var name sex age age_group height weight;
run;

/* # 매크로·파일 설정 예시 */
/* 실제 경로를 지정한 뒤 필요한 문장만 주석 해제해서 사용하세요.
   이 예제에는 개인 프로젝트 경로나 실제 데이터 파일이 포함되어 있지 않습니다.
*/
/* ## 라이브러리 연결 예시 */
/* libname project "C:\YOUR_PROJECT\data"; */

/* ## 로그 파일 지정 예시 */
/* proc printto log="YOUR_LOG_FILE.log" new; */
/* run; */
/* proc printto; */
/* run; */

/* ## 매크로 정의와 호출 */
%macro show_sample(data=, maxobs=5);
    proc print data=&data. (obs=&maxobs.);
    run;
%mend;

%show_sample(data=work.&example_name., maxobs=5);
