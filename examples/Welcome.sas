/* # SAS Outline Welcome */
/* ## 섹션 만들기 */
/* 줄 시작에 #을 1~6개 입력하고 Space를 누른 뒤 제목을 쓰면 섹션 주석이 됩니다. */
/* 예: #을 입력하고 Space를 누른 다음 표시된 주석 안에 제목을 입력합니다. */
/* 등호·별표 구분선과 위아래 테두리가 있는 블록 주석도 지정한 기준 개수부터 인식됩니다. */
/* 하이픈을 4개 이상 입력하고 Enter를 누르면 긴 SAS 별표 주석 구분선으로 바뀝니다. */
/* 제목의 @ 개수는 아웃라인에서 숨겨지고 색상은 1개 빨강, 2개 청록, 3개 연두, 4개 분홍, 5개 이상 보라입니다. */
/* # @ 빨강 예시 */
/* ## @@ 청록 예시 */
/* ### @@@ 연두 예시 */
/* #### @@@@ 분홍 예시 */
/* ##### @@@@@ 보라 예시 */

/* ## 이동과 검색 */
/* 제목을 한 번 클릭하면 해당 코드가 화면 맨 위에 오고 왼쪽 빨간 점은 현재 커서의 섹션을 표시합니다. */
/* 검색 칸에서 제목을 찾고 Reveal current section 단축키로 현재 섹션을 아웃라인에서 표시합니다. */
/* 검색 후 Enter를 누르면 다음 결과로, Esc를 누르면 검색 지우기로 이동합니다. */
/* Ctrl+Shift+S는 코드 커서가 있는 섹션을 아웃라인에 찾아 표시합니다. */
/* Dock to editor 또는 View 메뉴에서 아웃라인을 다시 고정할 수 있습니다. */

/* ## 접기와 편집 */
/* 전체 접기·펼치기, 현재 섹션 펼치기, 레벨 제한, 섹션별 펼치기 제외를 사용할 수 있습니다. */
/* 아웃라인의 제목 옆 펼침 표시를 눌러 해당 섹션의 하위 항목을 접거나 펼칩니다. */
/* 제목을 끌어 코드 순서를 바꾸고 하위 섹션 함께 이동 체크로 자식 블록의 이동 여부를 정합니다. */
/* 제목 우클릭 메뉴에서 하위 코드를 포함해 복사·이름 변경·삭제할 수 있습니다. */
/* 제목이 포함된 여러 줄을 선택하고 Ctrl+Shift++ 또는 Ctrl+Shift+-로 # 계층을 함께 바꿉니다. */
/* 하나라도 1~6단계 범위를 벗어나면 전체 변경을 멈춰 상대 계층을 유지합니다. */
/* 선택 영역이 유지되며 Ctrl+Z 한 번으로 계층 변경을 되돌릴 수 있습니다. */
/* Ctrl+Alt+Shift+아래 방향키는 현재 섹션부터 다음 같은 단계 또는 상위 단계 제목 앞까지 선택합니다. */

/* ## SAS 도구와 단축키 */
/* 보기 목록에서 Sections, SAS 구조, 진단, 참조·정의, 매크로 라이브러리를 선택합니다. */
/* Settings에서 글꼴·인식 기준·매크로 폴더와 자동완성·들여쓰기·주석 등 편집 도움 기능을 설정합니다. */
/* Plugins > SAS Outline > New SAS file...에서 저장 위치를 고르면 .sas 파일을 만들고 바로 엽니다. */
/* Shortcuts에서 현재 키를 확인하고 단축키 셀을 더블 클릭한 뒤 원하는 키를 눌러 등록합니다. */
/* 위 단축키는 기본값이며 Shortcuts에서 변경한 경우 현재 등록된 키를 사용하세요. */
/* 구조 경고는 참고용이며 SAS 코드를 실행하지 않습니다. */

/* ## 매크로 라이브러리 */
/* Settings에서 매크로가 들어 있는 C: 또는 D:의 일반 폴더 경로를 추가하고 설정을 저장합니다. */
/* 보기 목록에서 Macro Library를 선택하면 검색된 매크로를 볼 수 있습니다. */
/* 목록에서 매크로를 선택하면 해당 파일을 열 수 있습니다. */
/* 폴더가 바뀐 경우 Plugins > SAS Outline > Rescan SAS macro library를 사용합니다. */

/* # 실행 예제: SASHELP.CLASS */
/* ## 데이터 만들기 */
options nodate nonumber;
%let example_name = class_demo;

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

/* ## 매크로 예제 */
%macro show_sample(data=, maxobs=5);
    proc print data=&data. (obs=&maxobs.);
    run;
%mend;

%show_sample(data=work.&example_name., maxobs=5);
