/* # SAS Outline에 오신 것을 환영합니다 */
/* ## 이 예제 사용법 */
/* 제목을 클릭하면 해당 코드로 이동합니다. # / ## / ### 주석은 계층을 표시합니다. */
/* 앱의 outline 설정에서 글꼴 크기와 섹션 구분 기준을 조절할 수 있습니다. */
/* 상단의 Font (pt), Section =, Sub * = 항목에서 글꼴과 인식 기준을 바꿉니다. */

/* # 1. 섹션 만들기 */
/* ## # 제목 주석 */
/* '# 제목'만 입력하고 Enter를 누르면 SAS 블록 주석 제목으로 바뀝니다. */
/* # 1단계 제목 */
/* ## 2단계 제목 */
/* ### 3단계 제목 */
/* #### 4단계 제목 */
/* 깊이는 최대 6단계까지 사용할 수 있습니다. */
/* '=' 구분선, 별표 배너, 위·가운데·아래 줄의 블록 주석도 섹션으로 인식됩니다. */
/*================================================================================*/
/* 블록 주석 제목 예시 */
/*================================================================================*/

/* ## 구분선 자동 주석 */
/* 코드 줄에 하이픈을 기준 개수 이상 입력하고 Enter를 누르면 SAS 별표 주석 구분선으로 바뀝니다. */
/* 예: ----------------  ->  *----------------------------------------------------------------; */

/* ## @ 개수로 색상 표시 */
/* 제목에 @를 넣으면 outline에서 @ 표시는 숨겨지고, 개수에 따라 배경색이 바뀝니다. */
/* @ 1개는 빨강, 2개는 청록, 3개는 연두, 4개는 분홍, 5개 이상은 보라색입니다. */
/* # @ 강조 섹션 — 빨강 */
/* ## @@ 강조 섹션 — 청록 */
/* ### @@@ 강조 섹션 — 연두 */
/* #### @@@@ 강조 섹션 — 분홍 */
/* ##### @@@@@ 강조 섹션 — 보라 */

/* # 2. 아웃라인 탐색 */
/* 제목을 한 번 클릭하면 코드 창에서 해당 제목이 화면 맨 위에 오도록 이동합니다. */
/* 왼쪽 끝의 빨간 점은 코드 커서가 속한 섹션이며, 모든 계층에서 같은 열에 표시됩니다. */
/* Reveal current section in outline 단축키는 현재 섹션을 선택하고 아웃라인을 그 위치로 스크롤합니다. */
/* 검색 칸에 제목 일부를 입력하고 Enter를 누르면 다음 결과로 이동합니다. */
/* 분리된 창은 Dock to editor 버튼 또는 View 메뉴의 SAS Outline 명령으로 다시 고정할 수 있습니다. */
/* 패널의 목록에서 Sections, DATA / PROC / Macros / Variables, Diagnostics, References / Definitions, */
/* Macro library 보기를 전환합니다. 결과에서 위치를 찾고 Ctrl+클릭으로 정의를 따라갈 수 있습니다. */

/* # 3. 접기와 펼치기 */
/* 전체 접기/전체 펼치기 버튼으로 아웃라인을 닫거나 엽니다. */
/* 현재 섹션 펼치기는 코드 커서가 있는 섹션의 하위 항목만 펼칩니다. */
/* 펼치기 제한 목록에서 #, ## 등 기준 레벨부터 접힌 상태로 둘 수 있습니다. */
/* 섹션 우클릭 > 전체 펼치기에서 제외를 켜면 전체 펼치기에서도 닫힌 상태로 유지됩니다. */

/* # 4. 섹션 코드 편집 */
/* 아웃라인 제목을 끌어 놓아 코드 블록 순서를 바꿉니다. 제목의 # 계층은 이동해도 유지됩니다. */
/* 하위 섹션 함께 이동 체크를 켜면 하위 블록도 따라가고, 끄면 선택한 블록만 이동합니다. */
/* 제목 우클릭 > 코드 복사 (하위 섹션 포함)는 다음 같은/상위 레벨 제목 직전까지 복사합니다. */
/* 제목 우클릭으로 이름 변경 또는 섹션 삭제도 가능합니다. 삭제는 하위 섹션 코드까지 포함합니다. */

/* # 5. 편집 설정과 단축키 */
/* Settings에서 매크로 폴더를 한 줄에 하나씩(최대 8개) 지정하고 Apply and rescan을 누릅니다. */
/* 라이브러리 갱신 중에도 이미 읽은 매크로는 사용할 수 있고, Macro library 보기에서 찾을 수 있습니다. */
/* Watch macro folders automatically를 켜면 매크로 폴더 변경을 감시합니다. */
/* 자동완성에는 SAS 키워드/PROC/함수, 현재 문서 기호, 매크로 라이브러리가 포함됩니다. */
/* 괄호·따옴표 닫기, DO/%DO/%MACRO 블록 완성, 자동 들여쓰기, 매크로 매개변수 골격도 설정할 수 있습니다. */
/* 스니펫 매개변수 이동은 Tab / Shift+Tab입니다. 완성 중 Esc를 누르면 매개변수 이동을 끝냅니다. */
/* Smart semicolon은 Off, Safe, Aggressive 중 선택합니다. Aggressive는 LET/PUT/SET/MERGE 등도 처리합니다. */
/* Format SAS selection / block / document 명령으로 선택 영역, 현재 블록, 문서 전체의 들여쓰기를 정리합니다. */
/* Parser folding 옵션은 SAS 기본 접기 레벨을 대체하므로 필요할 때만 켭니다. */
/* 구조 경고는 정적 참고 정보이며 SAS 프로그램이나 매크로를 실행하지 않습니다. */
/* Shortcuts 버튼에서 현재 키를 확인합니다. Current shortcut 또는 Not assigned 셀을 더블 클릭하고 */
/* 키 조합을 누른 뒤 놓으면 등록됩니다. 기존 Notepad++ 단축키와 겹치면 등록되지 않을 수 있습니다. */
/* 기본 예: Ctrl+Shift+C 주석 전환, Ctrl+Alt+Shift+Down 다음 같은/상위 섹션까지 선택, */
/* Ctrl+Shift++ / Ctrl+Shift+- 선택한 제목의 계층 조절. 현재 값은 Shortcuts 목록에서 확인하세요. */
/* Reveal current section in outline 단축키도 목록의 현재 설정을 따릅니다. */
/* 선택 없이 주석 키를 누르면 커서 행을 전환하고, 선택 중이면 선택 코드 블록을 처리합니다. */
/* %매크로이름 자동완성을 선택하거나 Enter/Tab으로 적용합니다. 매개변수는 Tab/Shift+Tab으로 이동합니다. */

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
