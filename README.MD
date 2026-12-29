## 루아 런타임 설명서

인터프리터 ㄱㄴ, 32비트

### 원본 코드및 라이센스

* 저장소: [https://github.com/lua/lua](https://github.com/lua/lua)
* 공식 사이트: [https://www.lua.org/](https://www.lua.org/)
* 공식 다운로드: [https://www.lua.org/download.html](https://www.lua.org/download.html)
* Lua 5.5.1의 공식 `lua.h`: [https://www.lua.org/source/5.5/lua.h.html](https://www.lua.org/source/5.5/lua.h.html)
* 라이선스 안내: [https://www.lua.org/copyright.html](https://www.lua.org/copyright.html)
루아 라이센스정보:

```
Copyright © 1994–2026 Lua.org, PUC-Rio.
Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
```

```
Lua Runtime 사용 설명서
========================

일반 실행 (드래그 앤 드롭 지원):
  lua.exe <script.lua> \[인수...]
  lua.exe <packed.exe 또는 packed.dll> \[인수...]

컴파일 / 패키징:
  lua.exe <script.lua> enbin \[output.exe] \[resources.rsrc]
  lua.exe <script.lua> <resources.rsrc> enbin \[output.exe]
  lua.exe <script.lua> dll \[output.dll] \[resources.rsrc]
  lua.exe <script.lua> <resources.rsrc> dll \[output.dll]
  lua.exe <resources.json> rsrc \[output.rsrc]

소스 복원:
  lua.exe <packed.exe 또는 packed.dll> debin \[output.lua]

옵션 설명:
  enbin   Lua 소스와 Lua DLL을 실행 파일의 .rsrc에 넣어 독립 EXE 생성
  debin   패키지에 저장된 Lua 소스의 원본 바이트 복원
  dll     Lua 스크립트가 내장된 DLL 생성
  rsrc    JSON 리소스 설명서에서 .rsrc 패키지 생성

외부 라이브러리:
  gui.dll       Win32 창, 버튼, 레이블, 입력창 및 클릭 이벤트
  rsrc.dll      실행 파일에 내장된 RCDATA 파일 읽기
  gui.dll과 rsrc.dll은 require("gui"), require("rsrc")로 로드
  math는 Lua 기본 라이브러리로 별도 모듈 설치가 필요하지 않습니다.

JSON 리소스 파일 예시:
  {"icon":"app.ico","files":{"바나나.txt":"banana.txt"}}

예시:
  lua.exe hello.lua
  lua.exe hello.lua enbin hello.exe
  lua.exe resources.json rsrc resources.rsrc
  lua.exe hello.lua resources.rsrc enbin hello.exe
  lua.exe hello.exe debin recovered.lua

도움말: lua.exe --help  또는  lua.exe -h
스크립트 실행 시 런타임 배너나 성공 안내문은 출력하지 않습니다.
콘솔에는 스크립트가 직접 출력한 내용과 오류만 표시됩니다.
```

### 라이브러리

#### RSRC

rsrc(key), 입력 형식: 문자열(리소스 이름) 또는 정수(리소스 ID, 1\~65535), 출력: 리소스의 원본 바이트 문자열. 실패 시 nil.

rsrc.read(key), 입력 형식: 문자열(리소스 이름) 또는 정수(리소스 ID, 1\~65535), 출력: 리소스의 원본 바이트 문자열. 실패 시 nil.

rsrc.readBytes(key), 입력 형식: 문자열 또는 정수, 출력: 리소스의 원본 바이트 문자열. `read()`와 동일하며 바이너리 데이터에 사용.

rsrc.readText(key), 입력 형식: 문자열 또는 정수, 출력: UTF-8 문자열. 실패 시 nil과 오류 문자열 반환. UTF-8 BOM은 자동 제거.

rsrc.require(key), 입력 형식: 문자열 또는 정수, 출력: 리소스의 원본 바이트 문자열. 리소스가 없거나 입력값이 잘못되면 Lua 오류 발생.

rsrc.exists(key), 입력 형식: 문자열 또는 정수, 출력: 리소스가 존재하면 true, 존재하지 않거나 입력값이 잘못되면 false.

rsrc.size(key), 입력 형식: 문자열 또는 정수, 출력: 리소스 크기(Byte 단위 정수). 실패 시 nil.

rsrc.list(\[includeInternal]), 입력 형식: 선택적 Boolean. true이면 런타임 내부 리소스도 포함하며, 생략하거나 false이면 제외. 출력: 리소스 이름과 숫자 ID가 들어 있는 배열.

rsrc.count(\[includeInternal]), 입력 형식: 선택적 Boolean. true이면 런타임 내부 리소스도 포함하며, 생략하거나 false이면 제외. 출력: 리소스 개수(정수).

rsrc.modulePath(), 입력 형식: 없음. 출력: 현재 리소스를 읽는 대상 PE 파일의 경로(UTF-8 문자열). 실패 시 nil.

rsrc.type(), 입력 형식: 없음. 출력: 리소스 종류를 나타내는 문자열 "RCDATA".

rsrc.readFile(path, key), 입력 형식: path는 다른 EXE/DLL의 경로(문자열), key는 리소스 이름(문자열) 또는 ID(1\~65535 정수). 출력: 해당 PE 파일의 리소스 원본 바이트 문자열. 실패 시 nil.

rsrc.readTextFile(path, key), 입력 형식: path는 다른 EXE/DLL의 경로(문자열), key는 리소스 이름 또는 ID(1\~65535 정수). 출력: 해당 PE 파일의 UTF-8 리소스 문자열. 실패 시 nil과 오류 문자열 반환. UTF-8 BOM은 자동 제거.

rsrc.fileExists(path, key), 입력 형식: path는 다른 EXE/DLL의 경로(문자열), key는 리소스 이름 또는 ID(1\~65535 정수). 출력: 해당 PE 파일에 리소스가 존재하면 true, 그렇지 않으면 false.

```
\*\*이거 안보고 찐빠나면 개추\*\*
- 문자열 인수는 UTF-8 형식이어야 합니다.
- `key`에 숫자를 넣으면 리소스 ID로 처리합니다.
- `read`, `readBytes`, `require`는 바이너리 데이터도 읽을 수 있습니다.
- `readText`, `readTextFile`은 UTF-8 텍스트 전용입니다.
- `readFile`, `readTextFile`, `fileExists`의 `path`는 일반 파일이 아니라 Windows PE 형식의 EXE 또는 DLL 경로입니다.
예제:

local rsrc = require("rsrc")

local text, err = rsrc.readText("바나나.txt")

assert(text, tostring(err))

print("파일 크기:", #text)
print("파일 내용:")
print(text)
```

대충 `바나나.txt`가 exe의 리소스에 있다고 치면 그 `바나나.txt`의 크기랑 내용을 출력하는 코드



#### GUI

`gui.dll`에 등록된 **182개 함수**를 `gui.cpp` 구현 기준으로 정리했습니다.

**공통 입력 규칙**

* `handle`: GUI 창 또는 컨트롤 생성 함수가 반환한 핸들(Lua lightuserdata).
* `text`, `title`, `path`: UTF-8 문자열.
* `x`, `y`, `width`, `height`: 정수형 좌표 및 크기.
* `color`: `0xRRGGBB` 형식의 정수.
* `true`, `false`: Boolean.
* `\[값]`: 생략 가능한 선택 인수.

**1. 창 및 컨트롤 생성**

**기본 창**

`gui.createWindow(title, width, height, \[x, y, style, exStyle, parentOrOwner])`, 입력 형식: 제목 문자열, 너비·높이 정수, 선택적 위치·스타일 정수와 부모/소유자 핸들, 출력: 생성된 창 핸들. 실패 시 Lua 오류.

`gui.createWindowEx(title, width, height, \[x, y, style, exStyle, parentOrOwner])`, 입력 형식: `createWindow`와 동일, 출력: 생성된 창 핸들. 실패 시 Lua 오류.

`gui.createCanvas(parent, x, y, width, height)`, 입력 형식: 부모 창 핸들, 좌표와 크기 정수, 출력: 캔버스 핸들. 생성 실패 시 nil, 잘못된 부모나 크기이면 Lua 오류.

`gui.createCustomControl(parent, className, text, x, y, width, height, \[style], \[exStyle])`, 입력 형식: 부모 핸들, Windows 컨트롤 클래스 문자열, 텍스트 문자열, 좌표와 크기 정수, 선택적 스타일 정수, 출력: 생성된 컨트롤 핸들. 실패 시 nil, 잘못된 인수이면 Lua 오류.

**일반 컨트롤**

아래 함수들은 모두 다음 형식으로 값을 입력한다.

`gui.<함수>(parent, text, x, y, width, height, \[extraStyle])`

입력 형식: 부모 핸들, 텍스트 문자열, 좌표와 크기 정수, 선택적 추가 스타일 정수.

출력: 생성된 컨트롤 핸들. 실제 생성 실패 시 nil, 잘못된 부모나 크기이면 Lua 오류.

`gui.createButton(...)`, 출력: 일반 버튼 핸들.

`gui.createDefaultButton(...)`, 출력: 기본 버튼 핸들.

`gui.createLabel(...)`, 출력: 텍스트 레이블 핸들.

`gui.createEdit(...)`, 출력: 한 줄 입력창 핸들.

`gui.createMultilineEdit(...)`, 출력: 여러 줄 입력창 핸들.

`gui.createPasswordEdit(...)`, 출력: 비밀번호 입력창 핸들.

`gui.createCheckBox(...)`, 출력: 체크박스 핸들.

`gui.createRadioButton(...)`, 출력: 라디오 버튼 핸들.

`gui.createGroupBox(...)`, 출력: 그룹 박스 핸들.

`gui.createComboBox(...)`, 출력: 목록 선택형 콤보박스 핸들.

`gui.createEditableComboBox(...)`, 출력: 직접 입력 가능한 콤보박스 핸들.

`gui.createListBox(...)`, 출력: 목록 상자 핸들.

`gui.createProgressBar(...)`, 출력: 진행 표시줄 핸들.

`gui.createTrackBar(...)`, 출력: 트랙바 핸들.

`gui.createTabControl(...)`, 출력: 탭 컨트롤 핸들.

`gui.createListView(...)`, 출력: 리스트뷰 핸들.

`gui.createTreeView(...)`, 출력: 트리뷰 핸들.

`gui.createDateTime(...)`, 출력: 날짜 및 시간 선택 컨트롤 핸들.

`gui.createMonthCalendar(...)`, 출력: 월간 달력 핸들.

`gui.createUpDown(...)`, 출력: 위·아래 조절 컨트롤 핸들.

`gui.createIPAddress(...)`, 출력: IP 주소 입력 컨트롤 핸들.

`gui.createHotKey(...)`, 출력: 단축키 입력 컨트롤 핸들.

`gui.createScrollBar(...)`, 출력: 가로 스크롤바 핸들.

`gui.createPicture(...)`, 출력: 비트맵 표시용 컨트롤 핸들.

`gui.createIconView(...)`, 출력: 아이콘 표시용 컨트롤 핸들.

`gui.createRichEdit(parent, text, x, y, width, height, \[extraStyle])`, 입력 형식: 부모 핸들, 텍스트, 좌표와 크기 정수, 선택적 추가 스타일 정수, 출력: Rich Edit 핸들. `Msftedit.dll`을 불러오지 못하거나 생성에 실패하면 nil.

**상태 표시줄 및 도구 모음**

`gui.createStatusBar(parent, \[text])`, 입력 형식: 부모 핸들, 선택적 초기 텍스트 문자열, 출력: 상태 표시줄 핸들. 생성 실패 시 nil, 잘못된 부모이면 Lua 오류.

`gui.createToolbar(parent)`, 입력 형식: 부모 창 핸들, 출력: 도구 모음 핸들. 실패 시 nil.

`gui.toolbarAddButton(toolbar, commandId, text)`, 입력 형식: 도구 모음 핸들, 명령 ID 정수(1\~65535), 버튼 문자열, 출력: 성공 여부 Boolean.

`gui.toolbarAddSeparator(toolbar)`, 입력 형식: 도구 모음 핸들, 출력: 구분선 추가 성공 여부 Boolean.

`gui.createToolTip(parent)`, 입력 형식: 부모 핸들, 출력: 툴팁 핸들. 실패 시 nil.

`gui.setToolTip(tooltip, control, text)`, 입력 형식: 툴팁 핸들, 대상 컨트롤 핸들, 툴팁 문자열, 출력: 연결 성공 여부 Boolean.

`gui.setStatusText(statusBar, text, \[part])`, 입력 형식: 상태 표시줄 핸들, 텍스트 문자열, 선택적 부분 인덱스 정수(기본값 0), 출력: 설정 성공 여부 Boolean.

**날짜 및 단축키 컨트롤**

`gui.setDate(handle, year, month, day, \[hour], \[minute], \[second])`, 입력 형식: 날짜/달력 컨트롤 핸들, 연도·월·일 정수, 선택적 시·분·초 정수(기본값 0), 출력: 설정 성공 여부 Boolean. 잘못된 날짜이면 Lua 오류.

`gui.getDate(handle)`, 입력 형식: 날짜/달력 컨트롤 핸들, 출력: 연도, 월, 일, 시, 분, 초의 정수 6개. 실패 시 nil.

`gui.setHotKey(handle, key, modifiers)`, 입력 형식: HotKey 컨트롤 핸들, 가상 키 코드 정수, 수정 키 조합 정수, 출력: 설정 성공 여부 Boolean.

`gui.getHotKey(handle)`, 입력 형식: HotKey 컨트롤 핸들, 출력: 가상 키 코드와 수정 키 조합 정수 2개. 실패 시 nil.

**2. 창 조작**

`gui.showWindow(handle, \[command])`, 입력 형식: 창 핸들, 선택적 Windows 표시 명령 정수(기본값 `SW\_SHOW`), 출력: 성공 여부 Boolean.

`gui.hideWindow(handle)`, 입력 형식: 창 핸들, 출력: 숨기기 성공 여부 Boolean.

`gui.destroyWindow(handle)`, 입력 형식: 창 핸들, 출력: 창 파괴 성공 여부 Boolean.

`gui.closeWindow(handle)`, 입력 형식: 창 핸들, 출력: 닫기 메시지 게시 성공 여부 Boolean.

`gui.setText(handle, text)`, 입력 형식: 창 또는 컨트롤 핸들, 텍스트 문자열, 출력: 설정 성공 여부 Boolean.

`gui.getText(handle)`, 입력 형식: 창 또는 컨트롤 핸들, 출력: 텍스트 문자열. 실패 시 nil.

`gui.setTitle(handle, text)`, 입력 형식: 창 핸들, 제목 문자열, 출력: 설정 성공 여부 Boolean. `setText`와 동일.

`gui.getTitle(handle)`, 입력 형식: 창 핸들, 출력: 제목 문자열. `getText`와 동일.

`gui.setVisible(handle, visible)`, 입력 형식: 창 핸들, 표시 여부 Boolean, 출력: 설정 성공 여부 Boolean.

`gui.isVisible(handle)`, 입력 형식: 창 핸들, 출력: 표시 상태 Boolean.

`gui.setEnabled(handle, enabled)`, 입력 형식: 창 또는 컨트롤 핸들, 활성화 여부 Boolean, 출력: 설정 성공 여부 Boolean.

`gui.isEnabled(handle)`, 입력 형식: 창 또는 컨트롤 핸들, 출력: 활성화 상태 Boolean.

`gui.setFocus(handle)`, 입력 형식: 창 또는 컨트롤 핸들, 출력: 포커스 설정 여부 Boolean.

`gui.bringToFront(handle)`, 입력 형식: 창 핸들, 출력: 전경 가져오기 요청 성공 여부 Boolean.

`gui.centerWindow(handle)`, 입력 형식: 창 핸들, 출력: 모니터 작업 영역 중앙 배치 성공 여부 Boolean.

`gui.setPosition(handle, x, y)`, 입력 형식: 창 핸들, 화면 좌표 정수, 출력: 위치 설정 성공 여부 Boolean.

`gui.setSize(handle, width, height)`, 입력 형식: 창 핸들, 너비·높이 정수(1 이상), 출력: 크기 설정 성공 여부 Boolean.

`gui.setRect(handle, x, y, width, height)`, 입력 형식: 창 핸들, 위치와 크기 정수(너비·높이 1 이상), 출력: 설정 성공 여부 Boolean.

`gui.setMinimumSize(handle, width, height)`, 입력 형식: 창 핸들, 최소 너비·높이 정수(1\~32767), 출력: 제한 설정 성공 여부 Boolean.

`gui.setMaximumSize(handle, width, height)`, 입력 형식: 창 핸들, 최대 너비·높이 정수(1\~32767), 출력: 제한 설정 성공 여부 Boolean.

`gui.clearSizeConstraints(handle)`, 입력 형식: 창 핸들, 출력: 크기 제한을 제거했는지 여부 Boolean.

`gui.getRect(handle)`, 입력 형식: 창 핸들, 출력: 화면 기준 왼쪽 좌표, 위쪽 좌표, 너비, 높이의 정수 4개. 실패 시 nil.

`gui.getClientRect(handle)`, 입력 형식: 창 핸들, 출력: 클라이언트 영역의 왼쪽 좌표, 위쪽 좌표, 너비, 높이의 정수 4개. 실패 시 nil.

`gui.getClientSize(handle)`, 입력 형식: 창 핸들, 출력: 클라이언트 영역 너비와 높이 정수 2개. 실패 시 nil.

`gui.isWindow(handle)`, 입력 형식: 핸들, 출력: 유효한 Windows 창인지 여부 Boolean.

`gui.getClassName(handle)`, 입력 형식: 창 또는 컨트롤 핸들, 출력: Windows 클래스 이름 문자열. 실패 시 nil.

`gui.getWindowThreadId(handle)`, 입력 형식: 창 핸들, 출력: 스레드 ID와 프로세스 ID 정수 2개. 실패 시 nil.

`gui.getParent(handle)`, 입력 형식: 창 또는 컨트롤 핸들, 출력: 부모/소유자 핸들. 없으면 nil.

`gui.setParent(child, parentOrNil)`, 입력 형식: 자식 핸들, 새 부모 핸들 또는 nil, 출력: 이전 부모 핸들. 이전 부모가 없거나 실패하면 nil.

`gui.getStyle(handle, \[extended])`, 입력 형식: 핸들, 선택적 Boolean(기본값 false), 출력: 창 스타일 정수. `extended=true`이면 확장 스타일을 반환. 실패 시 nil.

`gui.setStyle(handle, style, \[extended])`, 입력 형식: 핸들, 스타일 정수(0\~4294967295), 선택적 확장 스타일 여부 Boolean, 출력: 설정 성공 여부 Boolean.

`gui.invalidate(handle)`, 입력 형식: 창 또는 컨트롤 핸들, 출력: 다시 그리기 요청 성공 여부 Boolean.

`gui.update(handle)`, 입력 형식: 창 또는 컨트롤 핸들, 출력: 대기 중인 화면 갱신 성공 여부 Boolean.

**3. 컨트롤 값과 목록**

`gui.setCheck(handle, checked)`, 입력 형식: 체크박스/라디오 버튼 핸들, 체크 여부 Boolean, 출력: 설정 성공 여부 Boolean.

`gui.getCheck(handle)`, 입력 형식: 체크박스/라디오 버튼 핸들, 출력: 체크 여부 Boolean.

`gui.addItem(handle, text)`, 입력 형식: 콤보박스·리스트박스·탭 핸들, 항목 문자열, 출력: 1부터 시작하는 항목 인덱스 정수. 실패 시 nil.

`gui.clearItems(handle)`, 입력 형식: 콤보박스·리스트박스·탭·리스트뷰 핸들, 출력: 삭제 성공 여부 Boolean.

`gui.setSelection(handle, index)`, 입력 형식: 콤보박스·리스트박스·탭 핸들, 선택 인덱스 정수(1부터 시작), 출력: 설정 성공 여부 Boolean. 콤보박스와 리스트박스는 0으로 선택 해제 가능.

`gui.getSelection(handle)`, 입력 형식: 콤보박스·리스트박스·탭 핸들, 출력: 현재 선택된 인덱스 정수(1부터 시작). 선택이 없으면 nil.

`gui.setRange(handle, minimum, maximum)`, 입력 형식: 진행 표시줄·트랙바·스크롤바·UpDown 핸들, 최소·최대 정수, 출력: 설정 성공 여부 Boolean.

`gui.getRange(handle)`, 입력 형식: 진행 표시줄·트랙바·스크롤바·UpDown 핸들, 출력: 최소·최대 정수 2개. 실패 시 nil.

`gui.setValue(handle, value)`, 입력 형식: 진행 표시줄·트랙바·스크롤바·UpDown 핸들, 값 정수, 출력: 설정 성공 여부 Boolean.

`gui.getValue(handle)`, 입력 형식: 진행 표시줄·트랙바·스크롤바·UpDown 핸들, 출력: 현재 값 정수. 실패 시 nil.

**4. 리스트뷰·탭·트리뷰**

`gui.listViewAddColumn(list, text, width)`, 입력 형식: 리스트뷰 핸들, 열 이름 문자열, 너비 정수(1 이상), 출력: 1부터 시작하는 열 인덱스. 실패 시 nil.

`gui.listViewAddItem(list, text)`, 입력 형식: 리스트뷰 핸들, 첫 번째 열에 표시할 문자열, 출력: 1부터 시작하는 행 인덱스. 실패 시 nil.

`gui.listViewSetSubItem(list, row, column, text)`, 입력 형식: 리스트뷰 핸들, 행·열 인덱스(1부터 시작), 텍스트 문자열, 출력: 설정 성공 여부 Boolean.

`gui.listViewClear(list)`, 입력 형식: 리스트뷰 핸들, 출력: 전체 행 삭제 성공 여부 Boolean. 열은 삭제하지 않음.

`gui.listViewGetSelected(list)`, 입력 형식: 리스트뷰 핸들, 출력: 선택된 행 인덱스(1부터 시작). 선택이 없으면 nil.

`gui.listViewGetText(list, row, column)`, 입력 형식: 리스트뷰 핸들, 행·열 인덱스(1부터 시작), 출력: 해당 셀의 텍스트 문자열. 실패 시 nil.

`gui.listViewSetSelected(list, row, selected)`, 입력 형식: 리스트뷰 핸들, 행 인덱스(1부터 시작), 선택 여부 Boolean, 출력: 설정 성공 여부 Boolean.

`gui.listViewDeleteItem(list, row)`, 입력 형식: 리스트뷰 핸들, 행 인덱스(1부터 시작), 출력: 삭제 성공 여부 Boolean.

`gui.tabAddItem(tab, text)`, 입력 형식: 탭 핸들, 탭 이름 문자열, 출력: 1부터 시작하는 탭 인덱스. 실패 시 nil.

`gui.treeAddItem(tree, text, \[parentItem])`, 입력 형식: 트리뷰 핸들, 항목 문자열, 선택적 부모 항목 핸들, 출력: 생성된 트리 항목 핸들. 실패 시 nil.

`gui.treeGetSelected(tree)`, 입력 형식: 트리뷰 핸들, 출력: 선택된 항목 핸들. 선택이 없으면 nil.

`gui.treeGetParent(tree, item)`, 입력 형식: 트리뷰 핸들, 항목 핸들, 출력: 부모 항목 핸들. 부모가 없거나 실패하면 nil.

`gui.treeGetText(tree, item)`, 입력 형식: 트리뷰 핸들, 항목 핸들, 출력: 항목 텍스트 문자열. 실패 시 nil.

`gui.treeSetText(tree, item, text)`, 입력 형식: 트리뷰 핸들, 항목 핸들, 새 텍스트 문자열, 출력: 설정 성공 여부 Boolean.

`gui.treeDeleteItem(tree, item)`, 입력 형식: 트리뷰 핸들, 항목 핸들, 출력: 삭제 성공 여부 Boolean.

`gui.treeExpand(tree, item, expanded)`, 입력 형식: 트리뷰 핸들, 항목 핸들, 펼침 여부 Boolean, 출력: 실행 성공 여부 Boolean.

`gui.treeSelect(tree, item)`, 입력 형식: 트리뷰 핸들, 항목 핸들, 출력: 선택 성공 여부 Boolean.

`gui.setBuddy(upDown, buddy)`, 입력 형식: UpDown 핸들, 연결할 컨트롤 핸들, 출력: 이전 Buddy 핸들. 없거나 실패하면 nil.

**5. 이벤트 등록**

공통 입력 형식은 이벤트 대상 핸들과 Lua 콜백 함수입니다.

콜백 함수는 기본적으로 이벤트 대상 핸들을 첫 번째 인수로 받습니다. 등록 성공 시 true를 반환하며, 잘못된 핸들이나 콜백 함수이면 Lua 오류가 발생합니다.

`gui.on(handle, eventName, callback)`, 입력 형식: 이벤트 대상 핸들, 이벤트 이름 문자열, 콜백 함수, 출력: 등록 성공 여부 Boolean.

`gui.onClick(handle, callback)`, 입력 형식: 핸들, 콜백 함수, 출력: 등록 성공 여부 Boolean. 클릭 시 `callback(handle)`.

`gui.onChange(handle, callback)`, 입력 형식: 핸들, 콜백 함수, 출력: 등록 성공 여부 Boolean. 값 변경 시 `callback(handle, value)` 또는 컨트롤 종류에 따라 `callback(handle)`.

`gui.onClose(handle, callback)`, 입력 형식: 창 핸들, 콜백 함수, 출력: 등록 성공 여부 Boolean. `callback(handle)`이 Boolean false를 반환하면 닫기 요청을 취소.

`gui.onInput(handle, callback)`, 입력 형식: 핸들, 콜백 함수, 출력: 등록 성공 여부 Boolean. 입력 변경 시 `callback(handle)`.

`gui.onDestroy(handle, callback)`, 입력 형식: 핸들, 콜백 함수, 출력: 등록 성공 여부 Boolean. 파괴 시 `callback(handle)`.

`gui.onMenu(handle, callback)`, 입력 형식: 창 핸들, 콜백 함수, 출력: 등록 성공 여부 Boolean. 메뉴 명령 시 `callback(handle, commandId)`.

`gui.onDropFiles(handle, callback)`, 입력 형식: 창 핸들, 콜백 함수, 출력: 등록 성공 여부 Boolean. 파일을 드롭하면 `callback(handle, paths)`가 호출되며 `paths`는 경로 문자열 배열.

`gui.enableFileDrop(handle, enabled)`, 입력 형식: 창 핸들, 허용 여부 Boolean, 출력: 설정 성공 여부 Boolean.

`gui.registerHotKey(handle, id, modifiers, key)`, 입력 형식: 창 핸들, 단축키 ID 정수(1\~49151), 수정 키 조합 정수, 가상 키 코드 정수(1\~255), 출력: 등록 성공 여부 Boolean.

`gui.unregisterHotKey(handle, id)`, 입력 형식: 창 핸들, 등록한 ID 정수, 출력: 등록 해제 성공 여부 Boolean.

`gui.onHotKey(handle, callback)`, 입력 형식: 창 핸들, 콜백 함수, 출력: 등록 성공 여부 Boolean. 단축키 실행 시 `callback(handle, id, modifiers, virtualKey)`.

`gui.onScroll(handle, callback)`, 입력 형식: 핸들, 콜백 함수, 출력: 등록 성공 여부 Boolean. 스크롤 시 `callback(handle, scrollCode, position)`.

`gui.onResize(handle, callback)`, 입력 형식: 핸들, 콜백 함수, 출력: 등록 성공 여부 Boolean. 크기 변경 시 `callback(handle, width, height)`.

`gui.onKeyDown(handle, callback)`, 입력 형식: 핸들, 콜백 함수, 출력: 등록 성공 여부 Boolean. 키를 누르면 `callback(handle, virtualKey)`.

`gui.onKeyUp(handle, callback)`, 입력 형식: 핸들, 콜백 함수, 출력: 등록 성공 여부 Boolean. 키를 놓으면 `callback(handle, virtualKey)`.

`gui.onSysKeyDown(handle, callback)`, 입력 형식: 핸들, 콜백 함수, 출력: 등록 성공 여부 Boolean. 시스템 키를 누르면 `callback(handle, virtualKey)`.

`gui.onSysKeyUp(handle, callback)`, 입력 형식: 핸들, 콜백 함수, 출력: 등록 성공 여부 Boolean. 시스템 키를 놓으면 `callback(handle, virtualKey)`.

`gui.onDpiChanged(handle, callback)`, 입력 형식: 핸들, 콜백 함수, 출력: 등록 성공 여부 Boolean. DPI 변경 시 `callback(handle, dpiX, dpiY)`.

`gui.onSelect(handle, callback)`, 입력 형식: 핸들, 콜백 함수, 출력: 등록 성공 여부 Boolean. 선택 변경 시 `callback(handle, selection)`.

`gui.onTimer(handle, callback)`, 입력 형식: 창 또는 컨트롤 핸들, 콜백 함수, 출력: 등록 성공 여부 Boolean. 타이머 메시지 발생 시 `callback(handle, timerId)`.

`gui.onPaint(handle, callback)`, 입력 형식: 캔버스 핸들, 콜백 함수, 출력: 등록 성공 여부 Boolean. 캔버스 그리기 시 `callback(handle)`.

`gui.onMouseDown(handle, callback)`, 입력 형식: 핸들, 콜백 함수, 출력: 등록 성공 여부 Boolean. 마우스 버튼 누름 시 `callback(handle, x, y, button)`.

`gui.onMouseUp(handle, callback)`, 입력 형식: 핸들, 콜백 함수, 출력: 등록 성공 여부 Boolean. 마우스 버튼 놓음 시 `callback(handle, x, y, button)`.

`gui.onMouseMove(handle, callback)`, 입력 형식: 핸들, 콜백 함수, 출력: 등록 성공 여부 Boolean. 마우스 이동 시 `callback(handle, x, y)`.

`gui.onMouseWheel(handle, callback)`, 입력 형식: 핸들, 콜백 함수, 출력: 등록 성공 여부 Boolean. 세로 휠 입력 시 `callback(handle, x, y, delta)`.

`gui.onMouseHWheel(handle, callback)`, 입력 형식: 핸들, 콜백 함수, 출력: 등록 성공 여부 Boolean. 가로 휠 입력 시 `callback(handle, x, y, delta)`.

`gui.onDoubleClick(handle, callback)`, 입력 형식: 핸들, 콜백 함수, 출력: 등록 성공 여부 Boolean. 더블클릭 시 컨트롤 종류에 따라 `callback(handle, x, y, button)` 또는 `callback(handle)`.

`gui.onChar(handle, callback)`, 입력 형식: 핸들, 콜백 함수, 출력: 등록 성공 여부 Boolean. 문자 입력 시 `callback(handle, characterCode)`.

`gui.onFocus(handle, callback)`, 입력 형식: 핸들, 콜백 함수, 출력: 등록 성공 여부 Boolean. 포커스 획득 시 `callback(handle, 1)`.

`gui.onBlur(handle, callback)`, 입력 형식: 핸들, 콜백 함수, 출력: 등록 성공 여부 Boolean. 포커스 상실 시 `callback(handle, 0)`.

`gui.onCommand(handle, commandId, callback)`, 입력 형식: 창 핸들, 명령 ID 정수(0\~65535), 콜백 함수, 출력: 등록 성공 여부 Boolean. 해당 명령 시 `callback(handle, commandId)`.

`gui.onNotify(handle, code, callback)`, 입력 형식: 창 핸들, 알림 코드 정수, 콜백 함수, 출력: 등록 성공 여부 Boolean. 해당 알림 시 `callback(parent, control, code, controlId)`.

`gui.unbind(handle, eventName)`, 입력 형식: 핸들, 등록했던 이벤트 이름 문자열, 출력: 이벤트 해제 성공 여부 Boolean.

**6. 타이머 및 메시지 루프**

아래 타이머는 런타임 전체의 실행 시간 측정 기능이 아니라 **GUI 창에 설정하는 Windows 타이머**입니다.

`gui.setTimer(handle, interval)`, 입력 형식: 창 핸들, 간격 밀리초 정수(1\~2147483647), 출력: 생성된 타이머 ID. 실패 시 nil.

`gui.setTimer(handle, timerId, interval)`, 입력 형식: 창 핸들, 타이머 ID 정수, 간격 밀리초 정수, 출력: 생성된 타이머 ID. 실패 시 nil.

`gui.killTimer(handle, timerId)`, 입력 형식: 창 핸들, 타이머 ID 정수, 출력: 중지 성공 여부 Boolean.

`gui.messageLoop()`, 입력 형식: 없음, 출력: 메시지 루프가 종료될 때 종료 코드 정수. 메시지 수신 오류 시 Lua 오류.

`gui.pumpMessages(\[limit])`, 입력 형식: 선택적 메시지 처리 한도 정수(기본값 1000, 범위 1\~100000), 출력: 실행 중이면 `true, 처리한 메시지 수`, 종료 메시지를 받으면 `false, 종료 코드`.

`gui.postQuit(\[code])`, 입력 형식: 선택적 종료 코드 정수(기본값 0), 출력: 없음. 메시지 루프 종료 메시지를 게시.

**7. 메뉴**

`gui.createMenu()`, 입력 형식: 없음, 출력: 메뉴 핸들. 실패 시 nil.

`gui.createPopupMenu()`, 입력 형식: 없음, 출력: 팝업 메뉴 핸들. 실패 시 nil.

`gui.appendMenu(menu, id, text)`, 입력 형식: 메뉴 핸들, 항목 ID 정수, 표시 문자열, 출력: 추가 성공 여부 Boolean.

`gui.appendSubMenu(menu, submenu, text)`, 입력 형식: 부모 메뉴 핸들, 하위 메뉴 핸들, 표시 문자열, 출력: 추가 성공 여부 Boolean.

`gui.appendSeparator(menu)`, 입력 형식: 메뉴 핸들, 출력: 구분선 추가 성공 여부 Boolean.

`gui.setMenu(window, menu)`, 입력 형식: 창 핸들, 메뉴 핸들, 출력: 연결 성공 여부 Boolean.

`gui.checkMenuItem(menu, id, checked)`, 입력 형식: 메뉴 핸들, 명령 ID 정수, 체크 여부 Boolean, 출력: 설정 성공 여부 Boolean.

`gui.enableMenuItem(menu, id, enabled)`, 입력 형식: 메뉴 핸들, 명령 ID 정수, 활성화 여부 Boolean, 출력: 설정 성공 여부 Boolean.

**8. 대화상자**

`gui.messageBox(text, \[caption], \[flags], \[owner])`, 입력 형식: 본문 문자열, 선택적 제목 문자열(기본값 `"Lua Application"`), Windows 메시지 상자 옵션 정수(기본값 `MB\_OK | MB\_ICONINFORMATION`), 선택적 부모 창 핸들, 출력: Windows 메시지 상자 결과 ID 정수.

`gui.openFileDialog(\[filter], \[title], \[initialDirectory])`, 입력 형식: 선택적 파일 필터 문자열, 제목 문자열, 초기 폴더 경로 문자열, 출력: 선택한 파일 경로 문자열. 취소하면 nil.

`gui.saveFileDialog(\[filter], \[title], \[initialDirectory])`, 입력 형식: `openFileDialog`와 동일, 출력: 저장할 파일 경로 문자열. 취소하면 nil. 기존 파일이면 덮어쓰기 확인.

`gui.selectFolder(\[title])`, 입력 형식: 선택적 대화상자 제목 문자열, 출력: 선택한 폴더 경로 문자열. 취소하면 nil.

`gui.chooseColor(\[initialColor], \[owner])`, 입력 형식: 초기 색상 정수(기본값 흰색 `0xFFFFFF`), 선택적 부모 창 핸들, 출력: 선택한 `0xRRGGBB` 색상 정수. 취소하면 nil.

`gui.chooseFont(\[face], \[size], \[bold], \[italic], \[owner])`, 입력 형식: 글꼴 이름 문자열(기본값 `"Segoe UI"`), 크기 정수(기본값 10pt, 범위 1\~200), 굵게 여부 Boolean, 기울임 여부 Boolean, 부모 창 핸들, 출력: 글꼴 이름, 크기, 굵게 여부, 기울임 여부, 색상 정수의 5개 값. 취소하면 nil.

**9. 색상·글꼴·아이콘·이미지**

`gui.setColor(handle, textColor, backgroundColor)`, 입력 형식: 컨트롤 핸들, 글자 색상 정수, 배경 색상 정수(`0xRRGGBB`), 출력: 설정 성공 여부 Boolean.

`gui.setFont(handle, \[face], \[size], \[bold], \[italic])`, 입력 형식: 컨트롤 핸들, 글꼴 이름 문자열(기본값 `"Segoe UI"`), 크기 정수(기본값 10pt, 1\~200), 굵게 여부 Boolean, 기울임 여부 Boolean, 출력: 설정 성공 여부 Boolean.

`gui.setWindowIcon(handle, path)`, 입력 형식: 창 핸들, ICO 파일 경로 문자열, 출력: 설정 성공 여부 Boolean.

`gui.setTopmost(handle, enabled)`, 입력 형식: 창 핸들, 항상 위 여부 Boolean, 출력: 설정 성공 여부 Boolean.

`gui.setOpacity(handle, alpha)`, 입력 형식: 창 핸들, 투명도 정수(0\~255), 출력: 설정 성공 여부 Boolean. 0은 완전 투명, 255는 불투명.

`gui.setBitmap(control, path)`, 입력 형식: 비트맵 정적 컨트롤 핸들, BMP 파일 경로 문자열, 출력: 설정 성공 여부 Boolean.

`gui.setControlIcon(control, path)`, 입력 형식: 아이콘 정적 컨트롤 핸들, ICO 파일 경로 문자열, 출력: 설정 성공 여부 Boolean.

**10. Windows 메시지 및 시스템 기능**

`gui.sendMessage(handle, message, \[wParam], \[lParam])`, 입력 형식: 창 핸들, Windows 메시지 ID 정수, 선택적 WPARAM·LPARAM 정수(기본값 0), 출력: 메시지 처리 결과 정수. 유효하지 않으면 nil.

`gui.postMessage(handle, message, \[wParam], \[lParam])`, 입력 형식: 창 핸들, Windows 메시지 ID 정수, 선택적 WPARAM·LPARAM 정수(기본값 0), 출력: 메시지 게시 성공 여부 Boolean.

`gui.getSystemMetric(index)`, 입력 형식: Windows 시스템 메트릭 인덱스 정수, 출력: 시스템 메트릭 값 정수.

`gui.getDpi(handle)`, 입력 형식: 창 핸들, 출력: DPI 정수. 실패 시 nil.

`gui.getKeyState(virtualKey)`, 입력 형식: 가상 키 코드 정수(0\~255), 출력: 현재 눌림 여부 Boolean.

`gui.captureMouse(handle)`, 입력 형식: 창 또는 컨트롤 핸들, 출력: 이전에 마우스를 캡처한 창 핸들. 이전 캡처가 없으면 nil.

`gui.releaseMouse(handle)`, 입력 형식: 창 또는 컨트롤 핸들, 출력: 마우스 캡처 해제 여부 Boolean.

`gui.setCursor(cursorId)`, 입력 형식: Windows 시스템 커서 ID 정수, 출력: 변경 성공 여부 Boolean.

`gui.getCursorPos()`, 입력 형식: 없음, 출력: 화면 기준 마우스 X·Y 좌표 정수 2개. 실패 시 nil.

`gui.setCursorPos(x, y)`, 입력 형식: 화면 기준 X·Y 좌표 정수, 출력: 위치 변경 성공 여부 Boolean.

`gui.adjustWindowRect(width, height, \[style], \[exStyle], \[hasMenu])`, 입력 형식: 클라이언트 너비·높이 정수, 창 스타일 정수(기본값 `WS\_OVERLAPPEDWINDOW`), 확장 스타일 정수(기본값 0), 메뉴 존재 여부 Boolean(기본값 false), 출력: 왼쪽, 위쪽, 전체 너비, 전체 높이 정수 4개. 실패 시 nil.

**11. 그리기**

`gui.drawLine(handle, x1, y1, x2, y2, color, \[width])`, 입력 형식: 창 또는 캔버스 핸들, 시작·끝 좌표 정수, 색상 정수(`0xRRGGBB`), 선 굵기 정수(기본값 1, 1\~64), 출력: 그리기 성공 여부 Boolean.

`gui.drawRect(handle, x, y, width, height, color)`, 입력 형식: 핸들, 사각형 위치·크기 정수, 색상 정수, 출력: 사각형 윤곽선 그리기 성공 여부 Boolean.

`gui.fillRect(handle, x, y, width, height, color)`, 입력 형식: 핸들, 사각형 위치·크기 정수, 색상 정수, 출력: 사각형 채우기 성공 여부 Boolean.

`gui.drawEllipse(handle, x, y, width, height, color)`, 입력 형식: 핸들, 타원 위치·크기 정수, 색상 정수, 출력: 타원 윤곽선 그리기 성공 여부 Boolean.

`gui.fillEllipse(handle, x, y, width, height, color)`, 입력 형식: 핸들, 타원 위치·크기 정수, 색상 정수, 출력: 타원 채우기 성공 여부 Boolean.

`gui.drawText(handle, text, x, y, color)`, 입력 형식: 핸들, 텍스트 문자열, 좌표 정수, 색상 정수, 출력: 텍스트 그리기 성공 여부 Boolean.

`gui.clearCanvas(handle, color)`, 입력 형식: 핸들, 채우기 색상 정수, 출력: 클라이언트 영역 지우기 성공 여부 Boolean.

**12. 클립보드**

`gui.clipboardSet(text)`, 입력 형식: UTF-8 텍스트 문자열, 출력: 클립보드 기록 성공 여부 Boolean.

`gui.clipboardGet()`, 입력 형식: 없음, 출력: 클립보드의 유니코드 텍스트를 UTF-8 문자열로 반환. 읽지 못하면 nil.

**안봤다가 버그나면 개추**

1. GUI 핸들은 일반 정수나 문자열이 아닙니다. 생성 함수가 반환한 핸들을 그대로 다른 GUI 함수에 전달해야 합니다.
2. 일반 컨트롤의 좌표는 부모 클라이언트 영역 기준이고, 최상위 창의 좌표는 화면 기준입니다.
3. 리스트뷰 행·열, 콤보박스·리스트박스·탭의 일반적인 인덱스는 1부터 시작합니다. `setSelection`에서 콤보박스와 리스트박스는 0으로 선택 해제가 가능합니다.
4. `setRange`, `getRange`, `setValue`, `getValue`는 진행 표시줄·트랙바·스크롤바·UpDown에서만 사용할 수 있습니다.
5. 모든 콜백은 이벤트 대상 핸들을 첫 번째 인수로 받습니다. 이벤트별 추가 인수는 위의 이벤트 항목을 따릅니다.
6. `gui.onPaint`는 `createCanvas`로 만든 캔버스의 그리기 이벤트에 사용하는 것이 기본입니다. 일반 창의 모든 그리기 작업을 자동으로 처리하는 함수는 아닙니다.
7. `gui.setTimer`는 GUI 메시지 타이머입니다. 런타임 실행 시간 측정 타이머와는 별개입니다.
8. 색상 입력은 RGB 순서의 `0xRRGGBB`이며, 알파값은 `setOpacity`에서 별도로 지정합니다.

예제:

```
-- Lua Runtime: broad Win32 GUI module demonstration
local gui = require("gui")

local window = assert(gui.createWindow("Lua Runtime - Complete GUI Demo", 980, 700),
    "could not create main window")
gui.centerWindow(window)
gui.setMinimumSize(window, 820, 600)

local heading = gui.createLabel(window, "Win32 GUI module", 18, 12, 420, 32)
gui.setFont(heading, "Segoe UI", 17, true)

local status = gui.createStatusBar(window, "Ready")
local elapsed = 0
local timer = gui.setTimer(window, 1000)

gui.onTimer(window, function(hwnd, id)
    if id == timer then
        elapsed = elapsed + 1
        gui.setStatusText(status, "Running: " .. elapsed .. " sec")
    end
end)

-- Menus and command routing
local mainMenu = gui.createMenu()
local fileMenu = gui.createPopupMenu()
gui.appendMenu(fileMenu, 1001, "About")
gui.appendSeparator(fileMenu)
gui.appendMenu(fileMenu, 1002, "Exit")
gui.appendSubMenu(mainMenu, fileMenu, "File")
gui.setMenu(window, mainMenu)
gui.onCommand(window, 1001, function()
    gui.messageBox("Lua 5.5.1 Win32 module", "About")
end)
gui.onCommand(window, 1002, function()
    gui.closeWindow(window)
end)

-- Text controls, checkbox, radio, combo box and input events
local nameLabel = gui.createLabel(window, "Name", 20, 60, 70, 24)
local nameEdit = gui.createEdit(window, "Lua", 90, 56, 210, 28)
local greet = gui.createDefaultButton(window, "Greet", 310, 56, 90, 28)
local result = gui.createLabel(window, "Enter a name and press Greet.", 20, 92, 520, 26)

gui.onClick(greet, function()
    gui.setText(result, "Hello, " .. gui.getText(nameEdit) .. "!")
end)
gui.onInput(nameEdit, function()
    -- EN\_UPDATE is raised while the user edits the text.
end)

local check = gui.createCheckBox(window, "Enable feature", 20, 128, 160, 24)
gui.onChange(check, function(\_, checked)
    gui.setText(result, "Feature enabled: " .. tostring(checked == 1))
end)
local radioA = gui.createRadioButton(window, "Option A", 190, 128, 100, 24, gui.WS\_GROUP)
local radioB = gui.createRadioButton(window, "Option B", 295, 128, 100, 24)
gui.setCheck(radioA, true)

gui.createLabel(window, "Language", 20, 164, 80, 22)
local combo = gui.createComboBox(window, "", 100, 160, 200, 180)
for \_, item in ipairs({"Lua", "C++", "Assembly", "Python"}) do
    gui.addItem(combo, item)
end
gui.setSelection(combo, 1)
gui.onSelect(combo, function(\_, index)
    gui.setText(result, "Language index: " .. tostring(index))
end)

-- Range controls
local trackLabel = gui.createLabel(window, "Trackbar: 25", 20, 205, 160, 22)
local track = gui.createTrackBar(window, "", 20, 228, 340, 42)
gui.setRange(track, 0, 100)
gui.setValue(track, 25)
local progress = gui.createProgressBar(window, "", 20, 273, 340, 22)
gui.setRange(progress, 0, 100)
gui.setValue(progress, 25)
gui.onChange(track, function(\_, value)
    gui.setValue(progress, value)
    gui.setText(trackLabel, "Trackbar: " .. tostring(value))
end)

-- TreeView and ListView
local tree = gui.createTreeView(window, "", 390, 56, 250, 220)
local root = gui.treeAddItem(tree, "Project")
local src = gui.treeAddItem(tree, "Source", root)
gui.treeAddItem(tree, "main.lua", src)
gui.treeAddItem(tree, "gui.lua", src)
gui.treeAddItem(tree, "Resources", root)
gui.treeAddItem(tree, "icon.ico", root)
gui.onSelect(tree, function(\_, item)
    local text = gui.treeGetText(tree, item)
    gui.setText(result, "Tree selection: " .. tostring(text))
end)

local tableView = gui.createListView(window, "", 660, 56, 290, 220)
gui.listViewAddColumn(tableView, "Name", 165)
gui.listViewAddColumn(tableView, "Type", 95)
local row = gui.listViewAddItem(tableView, "hello.lua")
gui.listViewSetSubItem(tableView, row, 2, "Lua")
row = gui.listViewAddItem(tableView, "gui.dll")
gui.listViewSetSubItem(tableView, row, 2, "Module")
row = gui.listViewAddItem(tableView, "data.bin")
gui.listViewSetSubItem(tableView, row, 2, "RCDATA")
gui.onSelect(tableView, function(\_, index)
    gui.setText(result, "ListView row: " .. tostring(index))
end)

-- Date/time and up-down controls
local dateLabel = gui.createLabel(window, "Date", 390, 292, 60, 22)
local dateControl = gui.createDateTime(window, "", 450, 288, 190, 28)
gui.setDate(dateControl, 2026, 12, 27)
gui.onChange(dateControl, function()
    local year, month, day = gui.getDate(dateControl)
    gui.setText(result, string.format("Date: %04d-%02d-%02d", year, month, day))
end)

local spinEdit = gui.createEdit(window, "5", 660, 290, 80, 26)
local spin = gui.createUpDown(window, "", 740, 290, 22, 26)
gui.setRange(spin, 0, 100)
gui.setBuddy(spin, spinEdit)
gui.onChange(spin, function(\_, value)
    gui.setText(result, "Spin value: " .. tostring(value))
end)

-- Canvas drawing
local canvas = gui.createCanvas(window, 20, 320, 340, 190)
gui.onPaint(canvas, function(c)
    gui.clearCanvas(c, 0xFFFFFF)
    gui.drawLine(c, 10, 10, 325, 10, 0x2563EB, 2)
    gui.drawRect(c, 15, 25, 90, 65, 0x166534)
    gui.fillRect(c, 125, 25, 90, 65, 0xBBF7D0)
    gui.drawEllipse(c, 235, 25, 90, 65, 0xB45309)
    gui.fillEllipse(c, 15, 110, 90, 55, 0xBFDBFE)
    gui.drawText(c, "Drawing with GDI", 125, 130, 0x111827)
end)

-- Dialogs, clipboard, colors and fonts
local openButton = gui.createButton(window, "Open file", 390, 350, 110, 30)
gui.onClick(openButton, function()
    local path = gui.openFileDialog("Lua files|\*.lua|All files|\*.\*", "Open a file")
    if path then gui.setText(result, "Selected: " .. path) end
end)

local folderButton = gui.createButton(window, "Select folder", 510, 350, 120, 30)
gui.onClick(folderButton, function()
    local path = gui.selectFolder("Select a folder")
    if path then gui.setText(result, "Folder: " .. path) end
end)

local colorButton = gui.createButton(window, "Choose color", 640, 350, 115, 30)
gui.onClick(colorButton, function()
    local color = gui.chooseColor(0x2456A6, window)
    if color then
        gui.setColor(result, 0x202020, color)
        gui.setText(result, string.format("Background color: #%06X", color))
    end
end)

local fontButton = gui.createButton(window, "Choose font", 765, 350, 110, 30)
gui.onClick(fontButton, function()
    local face, size, bold, italic, color = gui.chooseFont("Segoe UI", 10, false, false, window)
    if face then
        gui.setFont(result, face, size, bold, italic)
        gui.setText(result, string.format("Font: %s, %d pt", face, size))
        gui.setColor(result, color, 0xFFFFFF)
    end
end)

local copyButton = gui.createButton(window, "Copy text", 390, 390, 110, 30)
gui.onClick(copyButton, function()
    gui.clipboardSet(gui.getText(result))
    gui.messageBox("Copied.", "Clipboard")
end)
local pasteButton = gui.createButton(window, "Paste text", 510, 390, 110, 30)
gui.onClick(pasteButton, function()
    local text = gui.clipboardGet()
    if text then gui.setText(result, text) end
end)

-- File drop and global hotkey (Ctrl+N)
gui.enableFileDrop(window, true)
gui.onDropFiles(window, function(\_, files)
    if #files > 0 then
        gui.setText(result, "Dropped: " .. files\[1] .. " (" .. #files .. " file(s))")
    end
end)

gui.onHotKey(window, function(\_, id, modifiers, key)
    if id == 1 then
        gui.setText(result, "Hotkey received: Ctrl+N")
    end
end)
local hotKeyRegistered = gui.registerHotKey(window, 1, gui.MOD\_CONTROL + gui.MOD\_NOREPEAT, string.byte("N"))

-- Tooltip, window events, sizing and system details
local tooltip = gui.createToolTip(window)
gui.setToolTip(tooltip, greet, "Click to greet the entered name")
gui.onResize(window, function(\_, width, height)
    gui.setStatusText(status, string.format("Window: %d x %d", width, height))
end)
gui.onKeyDown(window, function(\_, key)
    if key == 27 then gui.closeWindow(window) end -- Escape
end)
gui.onClose(window, function()
    gui.killTimer(window, timer)
    if hotKeyRegistered then gui.unregisterHotKey(window, 1) end
    return true
end)

gui.showWindow(window)
gui.messageLoop()
```

설명 못하니까 님이 돌려보셈

