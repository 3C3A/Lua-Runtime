# 루아 런타임 5.5.1 (x86) — 사용 설명서

## 1. 개요

루아 런타임은 Windows용 32비트(x86) Lua 5.5.1 실행 환경이다. Lua 소스 파일을 실행하고, Lua 소스를 내장한 EXE 또는 DLL을 생성하며, JSON으로 지정한 추가 리소스를 패키징할 수 있다. 별도 DLL인 `gui.dll`과 `rsrc.dll`은 Lua 스크립트에서 각각 Win32 GUI 기능과 PE 리소스 읽기 기능을 제공한다.

### 구성 요소

| 파일 | 역할 |
|---|---|
| `lua.exe` | Lua 스크립트 실행, 패키징, 소스 복원, `.rsrc` 생성 명령을 처리한다. |
| `lua_stub.exe` | `enbin`이 EXE를 만들 때 사용하는 실행 템플릿이다. |
| `lua_runtime.dll` | `dll`이 패키지 DLL을 만들 때 사용하는 DLL 템플릿이다. |
| `gui.dll` | `require("gui")`로 불러오는 Win32 GUI 모듈이다. |
| `rsrc.dll` | `require("rsrc")`로 불러오는 PE RCDATA 리소스 모듈이다. |
| `lua.dll` | `lua_stub.exe`가 내장 스크립트를 실행할 때 임시 파일로 추출해 로드하는 Lua 엔진 DLL이다. 패키저는 이 파일의 바이트를 RCDATA 리소스 ID `31002`에 넣는다. |
| `lua.rc` | `lua.exe`의 VERSIONINFO와 `lua.dll` RCDATA 리소스를 지정하는 리소스 스크립트다. |
| `*.rsrc` | JSON 리소스 설정에서 생성하는 루아 런타임 전용 리소스 묶음 파일이다. |

Lua 엔진 버전은 **5.5.1**, 실행 파일 구조는 **x86(32비트)**이다. 제공된 `lua.rc`의 PE 파일 버전 `1.0.0.0`은 Lua 엔진 버전과 별개의 파일 메타데이터다.

### 1.1 Lua 원본 코드와 라이선스

이 런타임에 포함되는 Lua 엔진은 Lua 공식 개발 저장소의 소스 코드를 바탕으로 한다.

- 저장소: [https://github.com/lua/lua](https://github.com/lua/lua)
- 공식 사이트: [https://www.lua.org/](https://www.lua.org/)
- 공식 다운로드: [https://www.lua.org/download.html](https://www.lua.org/download.html)
- Lua 5.5.1의 공식 `lua.h`: [https://www.lua.org/source/5.5/lua.h.html](https://www.lua.org/source/5.5/lua.h.html)
- 라이선스 안내: [https://www.lua.org/copyright.html](https://www.lua.org/copyright.html)

Lua 5.5.1의 공식 배포본은 2026년 7월 24일 공개되었다. Lua의 저작권 표기는 다음과 같다.

```text
Copyright (C) 1994-2026 Lua.org, PUC-Rio.
```

Lua는 MIT License로 배포된다. 저작권 고지와 허가 고지는 소프트웨어의 모든 사본 또는 상당 부분에 포함해야 한다. 라이선스 전문은 다음과 같다.

```text
Copyright (C) 1994-2026 Lua.org, PUC-Rio.

Permission is hereby granted, free of charge, to any person obtaining
a copy of this software and associated documentation files (the
"Software"), to deal in the Software without restriction, including
without limitation the rights to use, copy, modify, merge, publish,
distribute, sublicense, and/or sell copies of the Software, and to
permit persons to whom the Software is furnished to do so, subject to
 the following conditions:

The above copyright notice and this permission notice shall be
included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY
CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,
TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE
SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
```

배포본을 만들 때는 사용한 Lua 원본 배포본에 포함된 저작권 고지와 라이선스 전문을 보존한다. Lua 엔진의 저작권·라이선스와 이 프로젝트의 Windows 래퍼(`lua.cpp`), GUI 모듈(`gui.cpp`), 리소스 모듈(`rsrc.cpp`)의 저작권·라이선스는 서로 구분한다. 이 문서는 Lua 엔진의 라이선스가 프로젝트의 나머지 코드에도 자동으로 적용된다고 주장하지 않는다.

## 2. 실행 환경과 모듈 배치

### 기본 실행

```bat
lua.exe script.lua
```

스크립트에 인수를 전달할 수 있다.

```bat
lua.exe script.lua first second
```

`lua.exe`에 `.lua` 파일이나 패키징된 EXE/DLL을 끌어다 놓아 실행할 수도 있다.

### 외부 모듈 배치

런타임은 Lua 기본 검색 경로를 유지하면서 스크립트/패키지 파일이 있는 폴더와 실행 프로세스의 EXE가 있는 폴더를 검색 경로에 추가한다. Lua 모듈 검색 경로에는 각각 다음 패턴이 추가된다.

- `package.path`: `?.lua`, `?/init.lua`
- `package.cpath`: `?.dll`

일반적인 `lua.exe script.lua` 실행에서는 스크립트 폴더와 `lua.exe` 폴더가 검색 대상이다. 패키지 EXE를 직접 실행하면 패키지 EXE 폴더가 스크립트 폴더가 된다. `lua_runtime.dll`을 다른 프로그램이 직접 로드해 실행하는 경우에는 런타임 DLL 폴더와 호스트 프로그램 EXE 폴더가 검색 대상이 된다.

Lua 모듈은 다음과 같이 불러온다.

```lua
local gui = require("gui")
local rsrc = require("rsrc")
```

`gui`와 `rsrc`는 각각 `require`의 반환값이며, 모듈 로드 시 전역 변수 `gui`, `rsrc`에도 같은 테이블이 설정된다. `math`는 Lua 표준 라이브러리이므로 별도 DLL이 필요하지 않다.

외부 모듈은 x86 DLL이어야 한다. `gui.dll`과 `rsrc.dll`은 `LuaRuntime_GetLuaAPI`가 제공하는 API 함수 포인터 테이블을 사용한다. 이 두 모듈은 자체 Lua 상태나 별도의 Lua 엔진을 만들지 않고 현재 런타임의 Lua 상태를 사용한다.

`files`에 `gui.dll`이나 `rsrc.dll`을 넣어 패키징하면 해당 DLL 파일의 바이트가 이름 있는 `RCDATA` 리소스로 저장된다. 그 리소스가 디스크의 DLL 파일로 자동 추출되거나 `require`에 의해 자동 로드되지는 않는다. `require("gui")`와 `require("rsrc")`는 `package.cpath`에서 실제 DLL 파일을 검색하므로, 모듈 DLL은 위 검색 경로에 실제 파일로 배치해야 한다.

### Lua 표준 라이브러리

런타임은 다음 표준 라이브러리를 연다.

- 기본 전역 환경 `_G`
- `coroutine`
- `table`
- `io`
- `os`
- `string`
- `math`
- `utf8`
- `package`
- `debug`

`io`와 `os`도 활성화되어 있으므로 이 실행 환경은 제한된 Lua 샌드박스가 아니다. 스크립트는 Lua 표준 라이브러리가 제공하는 파일·운영체제 기능을 사용할 수 있다.

### 문자열과 경로

GUI와 리소스 모듈에 전달하는 문자열은 UTF-8로 전달한다. 한글 경로와 한글 리소스 이름을 사용할 때도 Lua 소스 파일과 문자열을 UTF-8로 저장한다.

## 3. 명령줄 사용법

도움말은 다음 명령으로 표시한다.

```bat
lua.exe
lua.exe --help
lua.exe -h
lua.exe /?
lua.exe help
```

### 3.1 Lua 스크립트 실행

```bat
lua.exe <script.lua> [인수...]
```

예:

```bat
lua.exe hello.lua Alice
```

스크립트에서는 `arg` 테이블로 명령줄 인수를 읽는다. 로더는 Lua 소스를 텍스트 모드(`t`)로 읽으므로 사전 컴파일된 Lua 바이트코드는 입력으로 허용되지 않는다.

```lua
print("script:", arg[0])
print("first:", arg[1])
print("second:", arg[2])
```

- `arg[0]`은 실행한 스크립트의 경로다.
- `arg[1]`부터 명령줄에서 전달한 추가 인수가 들어간다.
- 스크립트 chunk의 `...`에도 `arg[1]`부터의 추가 인수가 순서대로 전달된다.
- 패키징된 EXE/DLL을 실행하면 `arg[0]`은 패키지 PE 파일의 경로다.

### 3.2 패키징된 EXE/DLL 실행

```bat
lua.exe <packed.exe 또는 packed.dll>
```

패키지 파일 내부에 내장된 Lua 스크립트를 실행한다. 일반 `.exe` 또는 `.dll`을 지정했는데 Lua 스크립트 리소스가 없으면 실행할 수 없다.

패키징된 EXE를 파일 탐색기나 명령 프롬프트에서 직접 실행하면 내장 스크립트가 실행되며, 이때 전달한 추가 명령줄 인수는 `arg[1]`부터 스크립트에 전달된다. 반면 `lua.exe <packed.exe 또는 packed.dll>` 방식은 현재 구현에서 패키지 경로만 실행 함수에 전달하므로, `lua.exe` 뒤에 추가한 인수는 내장 스크립트의 `arg` 테이블에 전달되지 않는다. 네이티브 프로그램이 패키지 DLL을 로드한 뒤 `LuaRuntime_RunArgs`를 호출하는 경우에는 인수를 전달할 수 있다.

### 3.3 EXE 패키징 — `enbin`

```bat
lua.exe <script.lua> enbin [output.exe] [resources.rsrc]
lua.exe <script.lua> <resources.rsrc> enbin [output.exe]
```

예:

```bat
lua.exe hello.lua enbin
lua.exe hello.lua enbin hello.exe
lua.exe hello.lua enbin hello.exe assets.rsrc
lua.exe hello.lua assets.rsrc enbin hello.exe
```

`enbin`은 Lua 소스와 `lua.dll`을 실행 파일 리소스에 넣은 EXE를 생성한다. 출력 파일을 생략하면 입력 Lua 파일의 확장자를 `.exe`로 바꾼 경로를 사용한다.

`.rsrc`를 함께 지정하면 그 안의 추가 파일·아이콘·매니페스트·버전 정보가 패키지에 포함된다.

### 3.4 DLL 패키징 — `dll`

```bat
lua.exe <script.lua> dll [output.dll] [resources.rsrc]
lua.exe <script.lua> <resources.rsrc> dll [output.dll]
```

예:

```bat
lua.exe hello.lua dll
lua.exe hello.lua dll hello.dll
lua.exe hello.lua dll hello.dll assets.rsrc
lua.exe hello.lua assets.rsrc dll hello.dll
```

`dll`은 Lua 스크립트를 내장한 DLL을 생성한다. 출력 파일을 생략하면 입력 Lua 파일의 확장자를 `.dll`로 바꾼 경로를 사용한다.

### 3.5 소스 복원 — `debin`

```bat
lua.exe <packed.exe 또는 packed.dll> debin [output.lua]
```

예:

```bat
lua.exe hello.exe debin
lua.exe hello.exe debin recovered.lua
```

출력 파일을 생략하면 입력 파일의 확장자를 `.lua`로 바꾼 경로에 저장한다.

`debin`이 복원하는 대상은 PE 파일의 RCDATA ID `31001`에 저장된 **Lua 소스 바이트**다. 입력 파일은 해당 리소스를 포함한 PE 이미지여야 한다. 일반적인 입력은 패키징된 EXE 또는 DLL이지만, 이 명령은 확장자만으로 EXE/DLL을 제한하지 않는다. 추가 파일, 아이콘, 매니페스트, VERSIONINFO를 원래 파일 구조로 추출하는 명령은 아니다.

### 3.6 JSON에서 `.rsrc` 생성 — `rsrc`

```bat
lua.exe <resources.json> rsrc [output.rsrc]
```

예:

```bat
lua.exe resources.json rsrc
lua.exe resources.json rsrc assets.rsrc
```

출력 파일을 생략하면 JSON 파일의 확장자를 `.rsrc`로 바꾼 경로를 사용한다. 생성된 `.rsrc`는 ZIP 파일이나 Windows PE의 `.rsrc` 섹션 파일이 아니라 루아 런타임 전용 바이너리 묶음이다. `enbin` 또는 `dll` 명령에 추가 리소스 입력으로 전달한다. 현재 형식은 매직 값 `LRSRC01`, 형식 버전 `1`, 항목 목록, 각 항목의 CRC32를 포함한다. 압축 파일 형식은 아니다.

### 3.7 패키징에 필요한 파일

패키징할 때 `lua.exe`는 실행 파일 자신에게 내장된 RCDATA ID `31002`에서 `lua.dll`을 읽는다. 또한 `lua.exe`와 같은 폴더에서 다음 템플릿을 찾는다.

- `enbin`: `lua_stub.exe`
- `dll`: `lua_runtime.dll`

따라서 EXE/DLL 패키징에는 해당 템플릿 파일과 `lua.exe` 내부의 `lua.dll` RCDATA 리소스가 필요하다. `lua.rc`는 `31002 RCDATA "lua.dll"` 항목으로 이 리소스를 지정한다. `lua_stub.exe`로 생성한 패키지 EXE는 실행 중 이 RCDATA를 임시 DLL 파일로 기록해 로드하고, 실행 정리 과정에서 해당 임시 파일을 삭제한다. `lua_runtime.dll` 템플릿은 Lua API를 DLL 내부에 링크해 사용하므로 실행 시 이 RCDATA를 임시 DLL로 추출하지 않는다. 다만 현재 패키저는 DLL 결과물에도 ID `31002` 리소스를 포함한다.

## 4. JSON 리소스 설정 파일

`rsrc` 명령의 입력은 UTF-8 JSON 객체다. UTF-8 BOM은 허용된다. 주석이나 후행 쉼표를 허용하는 JSON 확장 문법은 지원하지 않는다. JSON 파일 안의 상대 경로는 **JSON 파일이 있는 폴더**를 기준으로 해석한다.

### 4.1 전체 예시

```json
{
  "version": {
    "CompanyName": "Example",
    "FileDescription": "Lua application",
    "FileVersion": "1.2.0.0",
    "ProductName": "Example App",
    "ProductVersion": "1.2.0.0",
    "OriginalFilename": "example.exe",
    "InternalName": "example",
    "LegalCopyright": "Copyright (c) Example",
    "Comments": "Example application"
  },
  "icon": "app.ico",
  "manifest": "app.manifest",
  "files": {
    "readme.txt": "data/readme.txt",
    "config.json": {
      "path": "data/config.json"
    }
  }
}
```

### 4.2 `version`

`version`은 PE 파일의 VERSIONINFO에 기록할 메타데이터 객체다. 사용할 수 있는 항목은 다음과 같다.

| 항목 | 의미 |
|---|---|
| `CompanyName` | 회사 또는 제작자 이름 |
| `FileDescription` | 파일 설명 |
| `FileVersion` | 파일 버전 |
| `InternalName` | 내부 이름 |
| `LegalCopyright` | 저작권 문구 |
| `OriginalFilename` | 원래 파일 이름 |
| `ProductName` | 제품 이름 |
| `ProductVersion` | 제품 버전 |
| `Comments` | 추가 설명 |

각 항목은 문자열로 작성한다. `FileVersion`과 `ProductVersion`은 `1.2.3.4` 형태의 점으로 구분한 버전 문자열을 사용한다. 버전의 각 숫자 항목은 PE VERSIONINFO에 기록할 때 16비트 값 범위로 제한된다. 키는 위의 대문자 표기 또는 첫 글자를 소문자로 바꾼 표기를 사용할 수 있다. 예를 들어 `FileDescription`과 `fileDescription`은 모두 인식된다.

`version` 객체가 없으면 패키저는 `FileVersion`과 `ProductVersion`을 `1.0.0.0`으로 기록하고, `FileDescription`은 `Lua application`, `ProductName`은 `Lua Runtime Application`을 기본 문자열로 사용한다. JSON으로 생성되는 패키지의 VERSIONINFO 문자열 테이블은 영어(미국, `0409`)로 작성된다.

### 4.3 `icon`

`icon`에는 `.ico` 파일의 경로를 문자열로 지정한다.

```json
{
  "icon": "app.ico"
}
```

아이콘 파일은 Windows ICO 형식이어야 한다.

### 4.4 `manifest`

`manifest`에는 실행 파일에 포함할 매니페스트 파일의 경로를 문자열로 지정한다.

```json
{
  "manifest": "app.manifest"
}
```

### 4.5 `files`

`files`는 추가할 파일을 이름과 원본 경로로 연결한다. 이름은 패키지 안에서 사용할 리소스 이름이다.

객체 형식:

```json
{
  "files": {
    "readme.txt": "readme.txt",
    "settings.json": {
      "path": "config/settings.json"
    }
  }
}
```

배열 형식:

```json
{
  "files": [
    {
      "name": "readme.txt",
      "path": "readme.txt"
    },
    {
      "name": "settings.json",
      "path": "config/settings.json"
    }
  ]
}
```

- 객체 형식의 각 값은 경로 문자열 또는 `{ "path": "..." }` 객체다.
- 배열 형식의 각 항목에는 `name`과 `path`가 모두 있어야 한다.
- 파일 내용은 바이너리로 읽으므로 텍스트 파일뿐 아니라 바이너리 파일도 포함할 수 있다.
- 패키징 시 각 파일은 PE의 이름 있는 `RCDATA` 리소스로 추가된다.
- 배열 형식에서는 각 항목의 `name`과 `path`가 모두 비어 있지 않은 문자열이어야 한다. 객체 형식에서는 각 객체 키가 리소스 이름으로 사용된다.

### 4.6 패키징 순서 예시

```bat
lua.exe resources.json rsrc assets.rsrc
lua.exe app.lua assets.rsrc enbin app.exe
```

첫 번째 명령은 JSON 설정으로 `.rsrc` 파일을 만들고, 두 번째 명령은 Lua 스크립트와 해당 리소스 묶음을 EXE에 넣는다.

## 5. `rsrc.dll` — PE 리소스 읽기

`rsrc.dll`은 현재 Lua 스크립트를 실행하는 PE 이미지의 `RCDATA` 리소스를 읽는다. 현재 소스에서 `rsrc` 테이블에 등록하는 함수는 13개다. 패키징 과정에서 `files`에 추가한 파일은 이름 있는 `RCDATA` 리소스로 저장되므로 이 모듈로 읽을 수 있다.

```lua
local rsrc = require("rsrc")
```

### 5.1 리소스 이름과 ID

리소스 키에는 다음 중 하나를 사용한다.

- 문자열: JSON `files`에 지정한 리소스 이름
- 정수: 1부터 65535까지의 리소스 ID

### 5.2 함수

| 함수 | 사용법 | 반환값과 동작 |
|---|---|---|
| `rsrc.read(key)` | `rsrc.read("readme.txt")` | 리소스의 원본 바이트를 Lua 문자열로 반환한다. 없으면 `nil`이다. |
| `rsrc.readBytes(key)` | `rsrc.readBytes("data.bin")` | `read`와 동일한 바이너리 읽기 함수다. |
| `rsrc(key)` | `rsrc("readme.txt")` | `rsrc.read(key)`와 동일하다. |
| `rsrc.readText(key)` | `rsrc.readText("readme.txt")` | UTF-8 텍스트를 반환한다. 읽지 못하면 `nil, 오류문자열`을 반환한다. |
| `rsrc.require(key)` | `rsrc.require("config.json")` | 리소스 바이트를 반환한다. 이름/ID가 잘못되었거나 리소스가 없으면 Lua 오류를 발생시킨다. |
| `rsrc.exists(key)` | `rsrc.exists("config.json")` | 리소스가 있으면 `true`, 아니면 `false`다. |
| `rsrc.size(key)` | `rsrc.size("data.bin")` | 리소스 크기를 바이트 단위 정수로 반환한다. 없으면 `nil`이다. |
| `rsrc.list([includeInternal])` | `rsrc.list()` | 리소스 이름과 숫자 ID를 배열로 반환한다. 기본값은 런타임 내부 ID 제외다. |
| `rsrc.count([includeInternal])` | `rsrc.count()` | 열거된 리소스 개수를 반환한다. |
| `rsrc.modulePath()` | `rsrc.modulePath()` | 리소스를 읽는 대상 PE 파일의 경로를 반환한다. 경로를 얻지 못하면 `nil`이다. |
| `rsrc.type()` | `rsrc.type()` | 리소스 종류 문자열 `"RCDATA"`를 반환한다. |
| `rsrc.readFile(path, key)` | `rsrc.readFile("other.exe", "DATA")` | 다른 PE 파일의 이름 또는 ID가 지정된 RCDATA를 바이너리로 읽는다. 실패하면 `nil`이다. |
| `rsrc.readTextFile(path, key)` | `rsrc.readTextFile("other.exe", "TEXT")` | 다른 PE 파일의 RCDATA를 UTF-8 텍스트로 읽는다. 실패하면 `nil, 오류문자열`을 반환한다. |
| `rsrc.fileExists(path, key)` | `rsrc.fileExists("other.exe", "DATA")` | 다른 PE 파일에 해당 RCDATA가 있으면 `true`다. |

`readText`와 `readTextFile`은 UTF-8 데이터만 텍스트로 취급한다. UTF-8 BOM이 있으면 제거한 뒤 문자열을 반환한다. 다른 문자 인코딩을 자동으로 변환하지 않는다.

`read`와 `readBytes`는 텍스트 인코딩을 검사하지 않으므로 임의의 바이너리 데이터를 읽을 때 사용한다. Lua 문자열에는 0 바이트도 포함될 수 있다.

`readFile`, `readTextFile`, `fileExists`의 `path`는 일반 파일의 내용을 읽는 경로가 아니다. 해당 경로의 EXE/DLL을 PE 이미지 모드로 열고 그 안의 `RCDATA`를 대상으로 한다. 이 함수들은 해당 PE의 코드를 실행하지 않는다.

### 5.3 리소스 목록

```lua
for index, name in ipairs(rsrc.list()) do
    print(index, name)
end
```

`rsrc.list()`와 `rsrc.count()`는 런타임 내부 숫자 ID `31001`, `31002`, `31003`을 기본적으로 제외한다. `true`를 전달하면 내부 ID도 포함한다. 목록은 이름 리소스를 정렬해 먼저 반환하고, 그 뒤에 숫자 ID를 오름차순으로 반환한다. 리소스 열거 자체에 Windows 오류가 발생하면 두 함수는 `nil, Windows오류코드`를 반환한다.

```lua
local allResources = rsrc.list(true)
local allCount = rsrc.count(true)
```

이 내부 ID는 각각 내장 Lua 스크립트, 내장 `lua.dll`, `.rsrc` 패키지에 사용된다. `31003`은 추가 `.rsrc` 패키지를 함께 넣은 경우에 포함된다. 일반 사용자 파일을 추가할 때는 JSON의 `files` 항목에 이름을 지정한다.

### 5.4 오류 처리 예시

```lua
local rsrc = require("rsrc")

local data = rsrc.read("config.json")
if data == nil then
    print("리소스를 찾을 수 없습니다.")
else
    print("읽은 바이트 수:", #data)
end

local text, err = rsrc.readText("config.json")
if text == nil then
    print("텍스트 읽기 실패:", err)
else
    print(text)
end
```

`rsrc.read`가 반환한 데이터는 리소스 내용 자체다. 내용이 문장이나 메시지처럼 보이더라도 그 내용만으로 읽기 실패를 뜻하지 않는다. 리소스 부재 여부는 반환값 `nil` 등 함수의 반환 규칙으로 판단한다.

## 6. `gui.dll` — Win32 GUI

`gui.dll`은 Win32 API를 사용하는 GUI 모듈이다. 현재 소스에서 `gui` 테이블에 등록하는 함수는 182개다.

```lua
local gui = require("gui")
```

### 6.1 공통 규칙

**창 핸들**

창과 컨트롤 생성 함수는 핸들을 반환한다. 핸들은 내부적으로 Win32 `HWND`를 가리키는 Lua light userdata다. 반환된 값을 해당 GUI 함수에 그대로 전달한다. 숫자 ID로 변환하거나 문자열로 바꾸어 사용하지 않는다.

트리뷰 항목 핸들도 light userdata다. 메뉴 핸들은 light userdata로 반환된다.

**문자열**

GUI 함수의 제목, 레이블, 경로 등 문자열 인수는 UTF-8이다.

**좌표와 크기**

창과 컨트롤의 위치·크기는 Win32 좌표와 크기 단위를 사용한다. 자식 컨트롤을 만들 때 `x`, `y`는 부모 클라이언트 영역 기준이다. 최상위 창 생성 위치는 화면 좌표다.

**컨트롤 생성**

일반 컨트롤 생성 함수의 형식은 다음과 같다.

```lua
gui.createButton(parent, text, x, y, width, height [, extraStyle])
```

`createButton`을 포함한 기본 컨트롤 생성 함수는 부모 핸들, 텍스트, 위치, 너비, 높이를 받는다. 마지막 `extraStyle`은 각 컨트롤의 기본 스타일에 OR 연산으로 추가된다. 생성된 컨트롤은 `WS_CHILD | WS_VISIBLE` 스타일을 포함한다. 위치는 부모 클라이언트 영역 기준이며 좌표는 -32768~32767, 너비와 높이는 1~32767의 정수여야 한다.

일반 컨트롤 생성에 실패하면 `nil`을 반환한다. `createWindow`는 창 생성 실패 시 Lua 오류를 발생시킨다.

### 6.2 창과 컨트롤 생성 함수

#### 최상위 창과 캔버스

| 함수 | 인수 | 동작 |
|---|---|---|
| `createWindow(title, width, height [, x, y [, style [, exStyle [, parentOrOwner]]]])` | 제목, 크기, 선택적 위치·스타일·부모/소유자 | 새 창을 만들고 창 핸들을 반환한다. |
| `createWindowEx(...)` | `createWindow`와 동일 | 확장 창 생성 함수다. |
| `createCanvas(parent, x, y, width, height)` | 부모 핸들과 사각형 | 사용자 그리기용 자식 캔버스를 만들고 핸들을 반환한다. |

`createWindow`와 `createWindowEx`는 같은 구현을 호출한다. 기본 스타일은 `WS_OVERLAPPEDWINDOW`, 기본 확장 스타일은 `0`이다. 위치를 생략하면 Windows 기본 위치를 사용한다. 너비는 80~32767, 높이는 60~32767 범위의 정수여야 한다. 위치를 직접 지정하면 `x`, `y`는 각각 -32768~32767 범위의 정수여야 한다. 위치와 스타일을 건너뛰려면 해당 인수 자리에 `nil`을 전달해야 한다. `style`을 지정하면 기본 스타일을 대체하고, `exStyle`은 확장 스타일을 지정한다.

#### 기본 컨트롤

아래 함수는 모두 다음 형식을 사용한다.

```lua
gui.<함수>(parent, text, x, y, width, height [, extraStyle])
```

| 함수 | 생성되는 컨트롤 |
|---|---|
| `createButton` | 일반 버튼 |
| `createDefaultButton` | 기본 버튼 |
| `createLabel` | 텍스트 레이블 |
| `createEdit` | 한 줄 입력창 |
| `createMultilineEdit` | 여러 줄 입력창 |
| `createPasswordEdit` | 비밀번호 입력창 |
| `createCheckBox` | 체크박스 |
| `createRadioButton` | 라디오 버튼 |
| `createGroupBox` | 그룹 박스 |
| `createComboBox` | 목록 선택형 콤보박스 |
| `createEditableComboBox` | 직접 입력 가능한 콤보박스 |
| `createListBox` | 목록 상자 |
| `createProgressBar` | 진행 표시줄 |
| `createTrackBar` | 트랙바 |
| `createTabControl` | 탭 컨트롤 |
| `createListView` | 리스트뷰 |
| `createTreeView` | 트리뷰 |
| `createDateTime` | 날짜/시간 선택 컨트롤 |
| `createMonthCalendar` | 월간 달력 |
| `createUpDown` | 위·아래 조절 컨트롤 |
| `createIPAddress` | IP 주소 입력 컨트롤 |
| `createHotKey` | 단축키 입력 컨트롤 |
| `createScrollBar` | 가로 스크롤바 |
| `createPicture` | 비트맵 표시용 정적 컨트롤 |
| `createIconView` | 아이콘 표시용 정적 컨트롤 |
| `createRichEdit` | 여러 줄 Rich Edit 컨트롤 |

`createRichEdit`은 Windows의 `Msftedit.dll`을 불러와 컨트롤을 만든다. 해당 DLL을 불러오지 못하거나 컨트롤 생성에 실패하면 `nil`을 반환한다. `createPicture`의 이미지 파일은 Windows 비트맵(`.bmp`)이어야 하고, `createIconView`에 지정하는 아이콘 파일은 `.ico` 형식이어야 한다.

#### 사용자 지정 컨트롤

```lua
gui.createCustomControl(
    parent, className, text, x, y, width, height [, style [, exStyle]]
)
```

등록된 기본 컨트롤 팩토리 대신 Windows 컨트롤 클래스 이름을 직접 지정한다. 기본 스타일은 `WS_CHILD | WS_VISIBLE`이고, 전달한 `style`은 기본 스타일에 OR로 추가된다. `exStyle`은 확장 스타일 값이다. 인수 순서는 `parent, className, text, x, y, width, height [, style [, exStyle]]`이다.

#### 상태 표시줄·도구 모음·툴팁

| 함수 | 사용법 | 동작 |
|---|---|---|
| `createStatusBar(parent [, text])` | `gui.createStatusBar(win, "준비")` | 상태 표시줄을 만든다. |
| `createToolbar(parent)` | `gui.createToolbar(win)` | 도구 모음을 만든다. |
| `toolbarAddButton(toolbar, commandId, text)` | `gui.toolbarAddButton(tb, 100, "열기")` | 텍스트 버튼을 추가한다. |
| `toolbarAddSeparator(toolbar)` | `gui.toolbarAddSeparator(tb)` | 도구 모음 구분선을 추가한다. |
| `setStatusText(statusBar, text [, part])` | `gui.setStatusText(sb, "완료")` | 상태 표시줄의 지정 부분에 문자를 표시한다. 기본 부분 인덱스는 `0`이다. |
| `createToolTip(parent)` | `gui.createToolTip(win)` | 툴팁 컨트롤을 만든다. |
| `setToolTip(tooltip, control, text)` | `gui.setToolTip(tip, btn, "실행")` | 지정 컨트롤에 툴팁을 연결한다. |

#### 날짜·시간과 단축키 입력 컨트롤

```lua
gui.setDate(control, year, month, day [, hour [, minute [, second]]])
local year, month, day, hour, minute, second = gui.getDate(control)

gui.setHotKey(control, key, modifiers)
local key, modifiers = gui.getHotKey(control)
```

`setDate`와 `getDate`는 `createDateTime` 또는 `createMonthCalendar`로 만든 컨트롤에서 사용한다. `setDate`의 시·분·초 인수는 생략할 수 있으며 기본값은 0이다. `getDate`는 연도, 월, 일, 시, 분, 초 순서로 6개의 값을 반환한다. 월간 달력 컨트롤은 날짜 선택을 대상으로 하므로 시간 필드는 의미 있는 시간 설정으로 취급하지 않는다.

`setHotKey`와 `getHotKey`는 `createHotKey`로 만든 컨트롤에서 사용한다. 각각 키 코드와 수정 키 조합을 설정하거나 반환한다. 전역 단축키 등록 함수인 `registerHotKey`와는 별개의 기능이다.

### 6.3 창 조작 함수

| 함수 | 사용법 | 동작·반환 |
|---|---|---|
| `showWindow(handle [, command])` | `gui.showWindow(win)` | 창을 표시한다. 기본 표시 명령은 `SW_SHOW`다. |
| `hideWindow(handle)` | `gui.hideWindow(win)` | 창을 숨긴다. |
| `destroyWindow(handle)` | `gui.destroyWindow(win)` | 창을 즉시 파괴한다. |
| `closeWindow(handle)` | `gui.closeWindow(win)` | 창에 닫기 메시지를 게시한다. `onClose`가 실행될 수 있다. |
| `setText(handle, text)` | `gui.setText(label, "문자")` | 컨트롤 텍스트를 설정한다. |
| `getText(handle)` | `gui.getText(edit)` | 컨트롤 텍스트를 반환한다. |
| `setTitle(handle, text)` | `gui.setTitle(win, "제목")` | `setText`와 같은 함수다. |
| `getTitle(handle)` | `gui.getTitle(win)` | `getText`와 같은 함수다. |
| `setVisible(handle, visible)` | `gui.setVisible(win, false)` | 표시 여부를 설정한다. |
| `isVisible(handle)` | `gui.isVisible(win)` | 표시 상태를 반환한다. |
| `setEnabled(handle, enabled)` | `gui.setEnabled(btn, false)` | 활성화 여부를 설정한다. |
| `isEnabled(handle)` | `gui.isEnabled(btn)` | 활성화 상태를 반환한다. |
| `setFocus(handle)` | `gui.setFocus(edit)` | 해당 창/컨트롤에 포커스를 설정한다. |
| `bringToFront(handle)` | `gui.bringToFront(win)` | 전경으로 가져오기를 요청한다. |
| `centerWindow(handle)` | `gui.centerWindow(win)` | 창이 속한 모니터의 작업 영역 중앙에 배치한다. |
| `setPosition(handle, x, y)` | `gui.setPosition(win, 100, 100)` | 위치를 설정한다. |
| `setSize(handle, width, height)` | `gui.setSize(win, 640, 480)` | 크기를 설정한다. |
| `setRect(handle, x, y, width, height)` | `gui.setRect(win, 50, 50, 640, 480)` | 위치와 크기를 함께 설정한다. |
| `getRect(handle)` | `local x,y,w,h = gui.getRect(win)` | 화면 기준 사각형을 반환한다. |
| `getClientRect(handle)` | `local x,y,w,h = gui.getClientRect(win)` | 클라이언트 영역의 좌표와 크기를 반환한다. |
| `getClientSize(handle)` | `local w,h = gui.getClientSize(win)` | 클라이언트 영역의 너비와 높이를 반환한다. |
| `setMinimumSize(handle, width, height)` | `gui.setMinimumSize(win, 320, 200)` | 창의 최소 추적 크기를 설정한다. |
| `setMaximumSize(handle, width, height)` | `gui.setMaximumSize(win, 1280, 900)` | 창의 최대 추적 크기를 설정한다. |
| `clearSizeConstraints(handle)` | `gui.clearSizeConstraints(win)` | 해당 창의 최소·최대 크기 제한을 지운다. |
| `isWindow(handle)` | `gui.isWindow(win)` | 유효한 Win32 창 핸들인지 반환한다. |
| `getClassName(handle)` | `gui.getClassName(btn)` | Windows 창 클래스 이름을 반환한다. |
| `getWindowThreadId(handle)` | `local threadId, processId = gui.getWindowThreadId(win)` | 스레드 ID와 프로세스 ID를 반환한다. |
| `getParent(handle)` | `gui.getParent(control)` | 부모/소유자 핸들을 반환하거나 `nil`을 반환한다. |
| `setParent(child, parentOrNil)` | `gui.setParent(child, win)` | 부모 창을 바꾸고 이전 부모 핸들을 반환한다. 이전 부모가 없으면 성공해도 `nil`이며, 실패할 때도 `nil`이다. |
| `getStyle(handle [, extended])` | `gui.getStyle(win)` | 창 스타일을 정수로 반환한다. `extended=true`이면 확장 스타일이다. |
| `setStyle(handle, style [, extended])` | `gui.setStyle(win, style)` | 창 스타일을 설정한다. `extended=true`이면 확장 스타일이다. |
| `invalidate(handle)` | `gui.invalidate(canvas)` | 다시 그리기가 필요하다고 표시한다. |
| `update(handle)` | `gui.update(canvas)` | 대기 중인 그리기를 즉시 갱신하도록 요청한다. |
| `setTopmost(handle, enabled)` | `gui.setTopmost(win, true)` | 항상 위 창 여부를 설정한다. |
| `setOpacity(handle, alpha)` | `gui.setOpacity(win, 220)` | 창 투명도를 0~255로 설정한다. 0은 완전 투명, 255는 불투명이다. |

`getRect`는 `GetWindowRect` 결과를 반환하므로 화면 기준 좌표다. `getClientRect`는 창 내부 클라이언트 영역을 대상으로 한다.

`setMinimumSize`와 `setMaximumSize`는 창의 추적 크기 제한이다. 크기 인수는 각각 1~32767 범위여야 한다. 둘 다 설정되어 있으면 최소 크기는 최대 크기를 넘을 수 없고, 최대 크기는 최소 크기보다 작을 수 없다. 이 값은 Win32의 창 추적 크기 제한에 전달된다.

### 6.4 일반 컨트롤 값과 목록 조작

| 함수 | 사용법 | 적용 대상·동작 |
|---|---|---|
| `setCheck(handle, checked)` | `gui.setCheck(checkBox, true)` | 체크박스/라디오 버튼 체크 상태를 설정한다. |
| `getCheck(handle)` | `gui.getCheck(checkBox)` | 체크 여부를 Boolean으로 반환한다. |
| `addItem(handle, text)` | `gui.addItem(combo, "항목")` | 콤보박스, 리스트박스, 탭에 항목을 추가하고 1부터 시작하는 인덱스를 반환한다. 실패 시 `nil`이다. |
| `clearItems(handle)` | `gui.clearItems(list)` | 콤보박스, 리스트박스, 탭, 리스트뷰의 항목을 지운다. 리스트뷰의 열은 지우지 않는다. |
| `setSelection(handle, index)` | `gui.setSelection(combo, 2)` | 콤보박스, 리스트박스, 탭의 선택 항목을 지정한다. 항목 인덱스는 1부터 시작한다. |
| `getSelection(handle)` | `gui.getSelection(combo)` | 콤보박스, 리스트박스, 탭의 선택 인덱스를 반환한다. 선택이 없으면 `nil`이다. |
| `setRange(handle, minimum, maximum)` | `gui.setRange(progress, 0, 100)` | 진행 표시줄, 트랙바, 스크롤바, UpDown 범위를 설정한다. |
| `getRange(handle)` | `local min,max = gui.getRange(progress)` | 해당 컨트롤의 최소·최대 범위를 반환한다. |
| `setValue(handle, value)` | `gui.setValue(progress, 50)` | 진행 표시줄, 트랙바, 스크롤바, UpDown 값을 설정한다. |
| `getValue(handle)` | `gui.getValue(progress)` | 해당 컨트롤 값을 반환한다. |
| `setBuddy(upDown, buddy)` | `gui.setBuddy(spin, edit)` | UpDown 컨트롤에 연결할 Buddy 컨트롤을 설정하고 이전 Buddy를 반환한다. |

`setRange`와 `getRange`, `setValue`와 `getValue`는 진행 표시줄·트랙바·스크롤바·UpDown 컨트롤에 적용된다. 다른 컨트롤 핸들을 전달하면 `setRange`/`setValue`는 `false`, 조회 함수는 `nil`을 반환한다. `clearItems`는 리스트뷰의 행을 지우지만 열은 유지한다.

### 6.5 리스트뷰·탭·트리뷰

**리스트뷰**

| 함수 | 사용법 | 동작 |
|---|---|---|
| `listViewAddColumn(list, text, width)` | `gui.listViewAddColumn(view, "이름", 180)` | 열을 추가하고 1부터 시작하는 열 인덱스를 반환한다. |
| `listViewAddItem(list, text)` | `gui.listViewAddItem(view, "항목")` | 첫 번째 열에 새 행을 추가하고 1부터 시작하는 행 인덱스를 반환한다. |
| `listViewSetSubItem(list, row, column, text)` | `gui.listViewSetSubItem(view, 1, 2, "값")` | 행과 열의 텍스트를 설정한다. |
| `listViewGetText(list, row, column)` | `gui.listViewGetText(view, 1, 2)` | 지정 셀의 텍스트를 반환한다. |
| `listViewGetSelected(list)` | `gui.listViewGetSelected(view)` | 선택된 행 인덱스를 반환한다. 선택된 행이 없으면 `nil`이다. |
| `listViewSetSelected(list, row, selected)` | `gui.listViewSetSelected(view, 1, true)` | 행의 선택 상태를 설정한다. |
| `listViewDeleteItem(list, row)` | `gui.listViewDeleteItem(view, 1)` | 지정 행을 삭제한다. |
| `listViewClear(list)` | `gui.listViewClear(view)` | 모든 행을 지운다. |

리스트뷰 행·열 인덱스는 1부터 시작한다. `setSelection`의 인수도 1부터 시작하는 항목 인덱스다. 구현은 0을 내부 인덱스 `-1`로 변환해 컨트롤에 전달하므로 선택 해제에 사용할 수 있는지는 컨트롤 종류의 Windows 동작에 따른다.

**탭**

```lua
local index = gui.tabAddItem(tab, "페이지")
```

`tabAddItem`은 탭 항목을 추가하고 1부터 시작하는 인덱스를 반환한다. `addItem(tab, text)`도 탭 컨트롤에 항목을 추가한다.

**트리뷰**

| 함수 | 사용법 | 동작 |
|---|---|---|
| `treeAddItem(tree, text [, parentItem])` | `local item = gui.treeAddItem(tree, "하위 항목", root)` | 트리 항목을 추가하고 항목 핸들을 반환한다. 부모를 생략하면 루트 항목이다. |
| `treeGetSelected(tree)` | `local item = gui.treeGetSelected(tree)` | 선택된 트리 항목 핸들을 반환한다. |
| `treeGetParent(tree, item)` | `gui.treeGetParent(tree, item)` | 부모 항목 핸들을 반환한다. |
| `treeGetText(tree, item)` | `gui.treeGetText(tree, item)` | 항목 텍스트를 반환한다. |
| `treeSetText(tree, item, text)` | `gui.treeSetText(tree, item, "새 이름")` | 항목 텍스트를 설정한다. |
| `treeDeleteItem(tree, item)` | `gui.treeDeleteItem(tree, item)` | 항목을 삭제한다. |
| `treeExpand(tree, item, expanded)` | `gui.treeExpand(tree, item, true)` | 항목을 펼치거나 접는다. |
| `treeSelect(tree, item)` | `gui.treeSelect(tree, item)` | 항목을 선택한다. |

트리뷰 항목 핸들은 일반 창 핸들과 마찬가지로 light userdata다.

### 6.6 이벤트와 콜백

이벤트 등록 함수에는 Lua 함수(콜백)를 전달한다.

```lua
gui.onClick(button, function(handle)
    print("버튼 클릭", handle)
end)
```

이벤트 콜백의 **첫 번째 인수는 이벤트가 등록된 창 또는 컨트롤 핸들**이다. 이벤트에 따라 그 뒤에 추가 값이 전달된다.

#### 이벤트 등록 함수

| 함수 | 등록되는 이벤트 |
|---|---|
| `on(handle, eventName, callback)` | 지정한 이벤트 이름 |
| `onClick(handle, callback)` | `click` |
| `onChange(handle, callback)` | `change` |
| `onClose(handle, callback)` | `close` |
| `onInput(handle, callback)` | `input` |
| `onDestroy(handle, callback)` | `destroy` |
| `onMenu(handle, callback)` | `menu` |
| `onResize(handle, callback)` | `resize` |
| `onKeyDown(handle, callback)` | `keyDown` |
| `onKeyUp(handle, callback)` | `keyUp` |
| `onSysKeyDown(handle, callback)` | `sysKeyDown` |
| `onSysKeyUp(handle, callback)` | `sysKeyUp` |
| `onDpiChanged(handle, callback)` | `dpiChanged` |
| `onSelect(handle, callback)` | `select` |
| `onTimer(handle, callback)` | `timer` |
| `onPaint(handle, callback)` | `paint` |
| `onMouseDown(handle, callback)` | `mouseDown` |
| `onMouseUp(handle, callback)` | `mouseUp` |
| `onMouseMove(handle, callback)` | `mouseMove` |
| `onMouseWheel(handle, callback)` | `mouseWheel` |
| `onMouseHWheel(handle, callback)` | `mouseHWheel` |
| `onDoubleClick(handle, callback)` | `doubleClick` |
| `onChar(handle, callback)` | `char` |
| `onFocus(handle, callback)` | `focus` |
| `onBlur(handle, callback)` | `blur` |
| `onCommand(handle, commandId, callback)` | 지정한 명령 ID의 `command:<ID>` |
| `onNotify(handle, code, callback)` | 지정한 알림 코드의 `notify:<code>` |
| `onDropFiles(handle, callback)` | `dropFiles` |
| `onHotKey(handle, callback)` | `hotKey` |
| `onScroll(handle, callback)` | `scroll` |
| `unbind(handle, eventName)` | 등록한 이벤트 해제 |

`on(handle, eventName, callback)`의 이벤트 이름은 내부 이벤트 이름과 정확히 일치해야 한다. `onClick` 등의 전용 함수는 해당 이벤트 이름을 등록하는 단축 함수다.

#### 콜백에 전달되는 추가 인수

| 이벤트 | 콜백 형태 | 추가 인수 |
|---|---|---|
| `click` | `function(handle)` | 없음 |
| `change` | `function(handle [, value])` | 컨트롤 종류에 따라 추가 값이 달라진다. 체크박스/라디오 버튼은 Windows 체크 상태 정수, 트랙바는 현재 위치, 콤보박스·리스트박스는 1부터 시작하는 선택 인덱스, UpDown은 변경 후 예상 위치, DateTime은 Windows 날짜 변경 플래그, IP 주소 컨트롤은 0부터 시작하는 변경 필드 인덱스가 전달된다. 편집창의 `EN_CHANGE`와 편집형 콤보박스의 `CBN_EDITCHANGE`에는 추가 값이 없다. |
| `input` | `function(handle)` | 추가 인수 없음. 편집 컨트롤의 입력 갱신 알림이다. |
| `close` | `function(handle)` | 콜백이 Boolean `false`를 반환하면 닫기를 취소한다. |
| `destroy` | `function(handle)` | 추가 인수 없음. `createWindow`로 만든 창과 `createCanvas`로 만든 캔버스의 `WM_DESTROY`에서 발생한다. 기본 Windows 컨트롤 팩토리로 만든 일반 컨트롤의 파괴 알림은 이 이벤트로 전달되지 않는다. |
| `menu` | `function(handle, commandId)` | 메뉴 또는 도구 모음 명령 ID |
| `command` | `function(handle, commandId)` | 명령 ID |
| `notify` | `function(parent, control, code, controlId)` | 알림을 보낸 컨트롤 핸들, 알림 코드, 컨트롤 ID |
| `resize` | `function(handle, width, height)` | 클라이언트 영역 크기 |
| `keyDown`, `keyUp` | `function(handle, virtualKey)` | 가상 키 코드 |
| `sysKeyDown`, `sysKeyUp` | `function(handle, virtualKey)` | 시스템 가상 키 코드 |
| `char` | `function(handle, characterCode)` | `WM_CHAR`의 UTF-16 코드 단위 값 |
| `mouseDown`, `mouseUp` | `function(handle, x, y, button)` | 컨트롤 기준 좌표와 버튼 번호. 왼쪽=1, 오른쪽=2, 가운데=3. 단, `guiWindowProc`를 사용하는 최상위 창·캔버스는 가운데 버튼의 `mouseUp` 메시지를 처리하지 않는다. |
| `mouseMove` | `function(handle, x, y)` | 컨트롤 기준 좌표 |
| `doubleClick` | `function(handle [, x, y, button])` | 창/일반 자식 컨트롤의 마우스 더블클릭은 좌표와 버튼 번호를 전달한다. 리스트박스의 더블클릭과 리스트뷰의 `NM_DBLCLK`/`LVN_ITEMACTIVATE` 알림은 추가 인수 없이 전달된다. |
| `mouseWheel`, `mouseHWheel` | `function(handle, x, y, delta)` | 컨트롤 기준 좌표와 휠 변화량 |
| `focus`, `blur` | `function(handle, state)` | 포커스 획득은 `1`, 포커스 상실은 `0` |
| `dpiChanged` | `function(handle, dpiX, dpiY)` | 가로·세로 DPI 값 |
| `select` | `function(handle, selection)` | 콤보박스·리스트박스·탭·리스트뷰는 1부터 시작하는 인덱스, 트리뷰는 트리 항목 핸들 |
| `timer` | `function(handle, timerId)` | 타이머 ID |
| `paint` | `function(canvas)` | 캔버스의 그리기 이벤트. `createCanvas`로 만든 캔버스에서 발생한다. |
| `dropFiles` | `function(handle, paths)` | UTF-8 경로 문자열이 들어 있는 Lua 배열 |
| `hotKey` | `function(handle, id, modifiers, virtualKey)` | 등록한 ID, 수정 키 조합, 가상 키 코드 |
| `scroll` | `function(handle, scrollCode, position)` | 스크롤 코드와 위치 |
| `expand` | `function(tree, itemHandle)` | 트리 항목 펼침 알림. `gui.on(tree, "expand", callback)`으로 등록한다. |

이벤트는 Windows 메시지에 의해 발생한다. 예를 들어 버튼은 클릭 시 `click`, 체크박스/라디오 버튼은 클릭 후 `change`, 편집창은 내용 변경 시 `change`와 입력 갱신 시 `input` 이벤트를 보낸다.

체크박스/라디오 버튼의 `change` 값은 Boolean이 아니라 Windows 체크 상태 정수다. 일반 체크박스/라디오 버튼은 보통 `0`(해제) 또는 `1`(체크)을 전달한다. 사용자 지정 스타일로 3상태 체크박스를 만든 경우에는 `2`(불확정 상태)도 가능하다. `gui.getCheck`의 반환값은 체크 여부를 나타내는 Boolean이다.

`onClose`는 `WM_CLOSE` 메시지 처리에 연결된다. 일반적인 사용 대상은 `createWindow`로 만든 최상위 창이다. 콜백이 Boolean `false`를 반환하면 닫기 요청이 취소된다. 그 외 반환값은 닫기 취소로 처리하지 않는다. `closeWindow`는 `WM_CLOSE`를 게시하지만 `destroyWindow`는 즉시 파괴하므로 `onClose`를 거치지 않는다.

`onDropFiles`를 사용하려면 파일 드롭을 허용해야 한다.

```lua
gui.enableFileDrop(window, true)
gui.onDropFiles(window, function(handle, paths)
    for i, path in ipairs(paths) do
        print(i, path)
    end
end)
```

전역 단축키는 창에 등록한다.

```lua
local id = 1
local ok = gui.registerHotKey(window, id, gui.MOD_CONTROL | gui.MOD_SHIFT, string.byte("K"))
if ok then
    gui.onHotKey(window, function(handle, hotKeyId, modifiers, virtualKey)
        print("hotkey:", hotKeyId, modifiers, virtualKey)
    end)
end
```

`registerHotKey`의 수정 키에는 `MOD_ALT`, `MOD_CONTROL`, `MOD_SHIFT`, `MOD_WIN`, `MOD_NOREPEAT`를 사용할 수 있다. 키 값은 가상 키 코드다. 등록 해제는 `gui.unregisterHotKey(window, id)`로 한다.

이벤트는 등록할 수 있는 핸들이 유효하다는 이유만으로 모든 종류의 창에서 동일하게 발생하지 않는다. 이벤트가 실제로 전달되는지는 해당 창에 적용되는 메시지 처리 절차가 그 메시지를 처리하는지에 따라 달라진다. `onClose`, `onResize`, `onDpiChanged`, `onTimer`는 `guiWindowProc`가 처리하는 창에 연결되며, 주된 대상은 `createWindow`로 만든 창과 `createCanvas`로 만든 캔버스다. 일반 기본 컨트롤 팩토리로 만든 자식 컨트롤의 서브클래스 절차는 이 네 메시지를 처리하지 않는다. `onPaint`는 별도로 `createCanvas`에서만 발생한다.

`onTimer`는 `guiWindowProc`가 처리하는 창에 타이머 메시지가 도착했을 때 호출된다. 일반 기본 컨트롤 핸들에 `setTimer`를 설정해도 해당 컨트롤의 서브클래스 절차는 `WM_TIMER` 이벤트를 전달하지 않는다.

콜백 안에서 Lua 오류가 발생하면 해당 오류 문자열은 `OutputDebugStringA`를 통해 Windows 디버그 출력으로 전달된다. 일반 콘솔 오류 출력으로 다시 출력되지는 않는다.

### 6.7 GUI 타이머와 메시지 루프

이 절의 타이머는 `gui.dll`이 제공하는 **창 메시지 타이머**다. `lua.cpp`의 Lua 스크립트 실행 시간이나 런타임 경과 시간을 측정하는 타이머가 아니다.

| 함수 | 사용법 | 동작·반환 |
|---|---|---|
| `setTimer(handle, interval)` | `gui.setTimer(win, 1000)` | 1000ms 간격 타이머를 만들고 타이머 ID를 반환한다. |
| `setTimer(handle, timerId, interval)` | `gui.setTimer(win, 1, 500)` | 지정 ID로 타이머를 만든다. |
| `killTimer(handle, timerId)` | `gui.killTimer(win, id)` | 타이머를 중지한다. |
| `messageLoop()` | `local code = gui.messageLoop()` | 메시지를 계속 처리하고 종료 메시지를 받으면 종료 코드를 반환한다. |
| `pumpMessages([limit])` | `local running, count = gui.pumpMessages()` | 대기 중인 메시지를 최대 `limit`개 처리한다. 기본 한도는 1000개다. |
| `postQuit([code])` | `gui.postQuit(0)` | 메시지 루프 종료 메시지를 게시한다. 기본 코드는 0이다. |

타이머 간격 단위는 밀리초다. `setTimer`의 간격은 1~2147483647 범위여야 한다. 타이머 생성에 실패하거나 창 핸들이 유효하지 않으면 `nil`을 반환한다. 2인수 형식에서는 Windows가 정한 타이머 ID를 반환하며, 3인수 형식에서는 지정 ID를 사용한다. 반환된 ID를 `killTimer`에 전달한다.

`messageLoop`는 종료 메시지를 받을 때까지 대기한다. `pumpMessages`는 현재 대기 중인 메시지만 처리한 뒤 반환한다. 처리 한도는 1~100000으로 제한되며 기본값은 1000이다. 메시지 처리 중 종료 메시지를 받으면 `false, 종료코드`, 그 외에는 `true, 처리한메시지수`를 반환한다.

`gui.createWindow`로 만든 창을 모두 파괴하면 GUI 모듈은 `WM_QUIT`을 게시한다. 따라서 일반적인 창 프로그램은 마지막 `createWindow` 창이 파괴될 때 `messageLoop`가 종료된다. `closeWindow`는 `WM_CLOSE`를 게시하므로 `onClose`에서 닫기를 취소할 수 있지만, `destroyWindow`는 즉시 파괴한다.

### 6.8 메뉴

| 함수 | 사용법 | 동작 |
|---|---|---|
| `createMenu()` | `local menu = gui.createMenu()` | 메뉴 핸들을 반환한다. |
| `createPopupMenu()` | `local popup = gui.createPopupMenu()` | 팝업 메뉴 핸들을 반환한다. |
| `appendMenu(menu, id, text)` | `gui.appendMenu(menu, 100, "열기")` | 메뉴 항목을 추가한다. |
| `appendSubMenu(menu, submenu, text)` | `gui.appendSubMenu(menu, popup, "파일")` | 하위 메뉴를 추가한다. |
| `appendSeparator(menu)` | `gui.appendSeparator(menu)` | 구분선을 추가한다. |
| `setMenu(window, menu)` | `gui.setMenu(win, menu)` | 창에 메뉴를 연결한다. |
| `checkMenuItem(menu, id, checked)` | `gui.checkMenuItem(menu, 100, true)` | 메뉴 항목 체크 상태를 설정한다. |
| `enableMenuItem(menu, id, enabled)` | `gui.enableMenuItem(menu, 100, false)` | 메뉴 항목 활성화 상태를 설정한다. |

메뉴 항목을 선택하면 해당 창의 `menu` 이벤트와 `command` 이벤트가 발생한다. `onCommand(window, id, callback)`으로 특정 명령 ID에만 콜백을 연결할 수 있다.

### 6.9 대화상자

| 함수 | 사용법 | 반환 |
|---|---|---|
| `messageBox(text [, caption [, flags [, owner]]])` | `gui.messageBox("저장했습니다", "알림")` | Windows 메시지 상자 결과 ID. 기본 제목은 `Lua Application`, 기본 플래그는 `MB_OK | MB_ICONINFORMATION`이다. |
| `openFileDialog([filter [, title [, initialDirectory]]])` | `gui.openFileDialog("Lua (*.lua)|*.lua|All Files (*.*)|*.*")` | 선택한 파일 경로 또는 취소 시 `nil`. 기본 제목은 `Open File`, 기본 필터는 모든 파일이다. |
| `saveFileDialog([filter [, title [, initialDirectory]]])` | `gui.saveFileDialog("Text (*.txt)|*.txt")` | 저장 경로 또는 취소 시 `nil`. 기본 제목은 `Save File`이며 기존 파일을 덮어쓸 때 확인한다. |
| `selectFolder([title])` | `gui.selectFolder("폴더 선택")` | 파일 시스템 폴더 경로 또는 취소 시 `nil`. 기본 제목은 `Select Folder`다. |
| `chooseColor([initialColor [, owner]])` | `gui.chooseColor(0xFFFFFF)` | 선택 색상을 `0xRRGGBB` 정수로 반환하거나 취소 시 `nil` |
| `chooseFont([face [, size [, bold [, italic [, owner]]]]])` | `gui.chooseFont("Segoe UI", 10, false, false)` | 기본 글꼴은 `Segoe UI`, 기본 크기는 10pt다. 성공하면 글꼴 이름, 크기(pt), 굵게 여부, 기울임 여부, `0xRRGGBB` 색상 정수의 5개 값을 반환하고 취소하면 `nil`을 반환한다. |

파일 대화상자의 필터는 설명과 패턴을 `|`로 구분한다. 예를 들어 `"Lua (*.lua)|*.lua|All Files (*.*)|*.*"` 형식을 사용한다.

### 6.10 색상·글꼴·아이콘·이미지

| 함수 | 사용법 | 동작 |
|---|---|---|
| `setColor(handle, textColor, backgroundColor)` | `gui.setColor(label, 0xFFFFFF, 0x202020)` | 컨트롤 텍스트와 배경 색상을 설정한다. |
| `setFont(handle [, face [, size [, bold [, italic]]]])` | `gui.setFont(label, "Segoe UI", 12, true, false)` | 컨트롤 글꼴을 설정한다. 기본 글꼴은 `Segoe UI`, 기본 크기는 10pt이며 크기 범위는 1~200pt다. |
| `setWindowIcon(window, path)` | `gui.setWindowIcon(win, "app.ico")` | `.ico` 파일에서 창 아이콘을 읽어 설정한다. |
| `setBitmap(picture, path)` | `gui.setBitmap(pic, "image.bmp")` | 비트맵 컨트롤에 비트맵 파일을 설정한다. |
| `setControlIcon(control, path)` | `gui.setControlIcon(iconView, "icon.ico")` | 정적 아이콘 컨트롤에 `.ico` 파일을 설정한다. |

색상 인수는 `0xRRGGBB` 정수다. 글꼴 크기는 포인트 단위다.

### 6.11 Windows 메시지와 시스템 기능

| 함수 | 사용법 | 동작·반환 |
|---|---|---|
| `sendMessage(handle, message [, wParam [, lParam]])` | `gui.sendMessage(control, messageId, 0, 0)` | 동기식 Windows 메시지를 보내고 결과 정수를 반환한다. 유효하지 않으면 `nil`이다. |
| `postMessage(handle, message [, wParam [, lParam]])` | `gui.postMessage(win, messageId, 0, 0)` | 비동기식 메시지를 게시하고 성공 여부를 Boolean으로 반환한다. |
| `getSystemMetric(index)` | `gui.getSystemMetric(gui.SM_CXSCREEN)` | Windows 시스템 메트릭 값을 반환한다. |
| `getDpi(handle)` | `gui.getDpi(win)` | 창 DPI 값을 반환한다. `GetDpiForWindow`를 사용할 수 없으면 장치 컨텍스트의 수직 DPI로 대체하며, 얻지 못하면 `nil`이다. |
| `getKeyState(virtualKey)` | `gui.getKeyState(0x41)` | `GetAsyncKeyState`를 사용해 가상 키(0~255)가 현재 눌려 있는지 Boolean으로 반환한다. |
| `captureMouse(handle)` | `gui.captureMouse(win)` | 마우스 캡처를 설정하고 이전 캡처 창 핸들을 반환한다. |
| `releaseMouse(handle)` | `gui.releaseMouse(win)` | 해당 창이 가진 마우스 캡처를 해제하고 결과를 Boolean으로 반환한다. |
| `setCursor(cursorId)` | `gui.setCursor(gui.IDC_HAND)` | 커서를 지정한 시스템 커서로 바꾼다. |
| `getCursorPos()` | `local x,y = gui.getCursorPos()` | 화면 기준 마우스 좌표를 반환한다. |
| `setCursorPos(x, y)` | `gui.setCursorPos(400, 300)` | 화면 기준 마우스 좌표를 설정한다. |
| `adjustWindowRect(width, height [, style [, exStyle [, hasMenu]]])` | `gui.adjustWindowRect(640, 480)` | 원하는 클라이언트 크기에 필요한 창 전체 사각형을 계산해 반환한다. |

`adjustWindowRect`는 `left, top, width, height` 네 값을 반환한다. 기본 창 스타일은 `WS_OVERLAPPEDWINDOW`이고 기본 확장 스타일은 `0`이다.

### 6.12 캔버스 그리기

그리기 함수는 유효한 창 또는 컨트롤 핸들에 사용할 수 있다. 아래 예제처럼 `createCanvas`와 `onPaint`를 함께 사용하면 캔버스가 다시 그려질 때 그림을 다시 출력할 수 있다.

함수는 다음과 같다.

| 함수 | 사용법 | 동작 |
|---|---|---|
| `drawLine(handle, x1, y1, x2, y2, color [, width])` | `gui.drawLine(canvas, 0, 0, 100, 100, 0xFF0000)` | 선을 그린다. 선 두께 기본값은 1이며 1~64 범위다. |
| `drawRect(handle, x, y, width, height, color)` | `gui.drawRect(canvas, 10, 10, 100, 50, 0xFFFFFF)` | 사각형 윤곽선을 그린다. |
| `fillRect(handle, x, y, width, height, color)` | `gui.fillRect(canvas, 10, 10, 100, 50, 0x202020)` | 사각형을 채운다. |
| `drawEllipse(handle, x, y, width, height, color)` | `gui.drawEllipse(canvas, 10, 10, 80, 80, 0x00FF00)` | 타원 윤곽선을 그린다. |
| `fillEllipse(handle, x, y, width, height, color)` | `gui.fillEllipse(canvas, 10, 10, 80, 80, 0x00FF00)` | 타원을 채운다. |
| `drawText(handle, text, x, y, color)` | `gui.drawText(canvas, "Hello", 10, 10, 0xFFFFFF)` | 텍스트를 그린다. |
| `clearCanvas(handle, color)` | `gui.clearCanvas(canvas, 0x000000)` | 클라이언트 영역 전체를 지정 색으로 채운다. |

권장 사용 형태:

```lua
local canvas = gui.createCanvas(window, 10, 10, 400, 240)

gui.onPaint(canvas, function(handle)
    gui.clearCanvas(handle, 0x202020)
    gui.drawLine(handle, 10, 10, 200, 100, 0x00FF00)
    gui.fillRect(handle, 20, 120, 80, 40, 0x0000FF)
    gui.drawText(handle, "Canvas", 120, 120, 0xFFFFFF)
end)

gui.invalidate(canvas)
```

`onPaint` 안에서 그리기 함수를 호출하면 현재 페인트 작업의 장치 컨텍스트를 사용한다. 그리기 함수를 `onPaint` 밖에서 호출하면 임시 장치 컨텍스트를 사용하므로 이후 다시 그려질 때 그림이 유지된다고 보장되지 않는다. 지속적으로 표시할 그림은 `onPaint`에서 다시 그리도록 작성하고, 캔버스가 다시 그려져야 할 때 `invalidate`를 호출한다.

### 6.13 클립보드

| 함수 | 사용법 | 반환 |
|---|---|---|
| `clipboardSet(text)` | `gui.clipboardSet("복사할 내용")` | 클립보드 기록 성공 여부(Boolean) |
| `clipboardGet()` | `local text = gui.clipboardGet()` | 유니코드 텍스트를 UTF-8 문자열로 반환한다. 텍스트를 읽을 수 없으면 `nil`이다. |

### 6.14 `gui`에 등록된 상수

아래 상수는 `gui` 테이블에 정수로 등록된다.

**메시지 상자와 결과 ID**

```text
MB_OK, MB_OKCANCEL, MB_YESNO, MB_YESNOCANCEL
MB_ICONINFORMATION, MB_ICONWARNING, MB_ICONERROR, MB_ICONQUESTION
MB_DEFAULT_DESKTOP_ONLY
IDOK, IDCANCEL, IDYES, IDNO
```

**창 표시 명령**

```text
SW_SHOW, SW_HIDE, SW_MINIMIZE, SW_MAXIMIZE
```

**창 스타일**

```text
WS_OVERLAPPEDWINDOW, WS_POPUP, WS_CHILD, WS_VISIBLE, WS_DISABLED
WS_BORDER, WS_CAPTION, WS_THICKFRAME, WS_MINIMIZEBOX, WS_MAXIMIZEBOX
WS_TABSTOP, WS_GROUP, WS_CLIPCHILDREN, WS_CLIPSIBLINGS
WS_SYSMENU, WS_VSCROLL, WS_HSCROLL
WS_EX_TOPMOST, WS_EX_TOOLWINDOW
```

**버튼·편집창·콤보박스 스타일**

```text
BS_PUSHBUTTON, BS_DEFPUSHBUTTON, BS_AUTOCHECKBOX
BS_AUTORADIOBUTTON, BS_CHECKBOX, BS_RADIOBUTTON, BS_GROUPBOX
ES_MULTILINE, ES_PASSWORD, ES_READONLY, ES_NUMBER, ES_WANTRETURN
CBS_DROPDOWN, CBS_DROPDOWNLIST, CBS_SORT
```

**목록·탭·스크롤 스타일**

```text
LBS_MULTIPLESEL, LBS_EXTENDEDSEL
LVS_REPORT, LVS_ICON, LVS_LIST
TVS_HASLINES, TVS_HASBUTTONS
TBS_AUTOTICKS
SBS_HORZ, SBS_VERT
```

**시스템 메트릭**

```text
SM_CXSCREEN, SM_CYSCREEN, SM_CXVSCROLL, SM_CYHSCROLL
SM_CYCAPTION, SM_CYMENU, SM_CXFRAME, SM_CYFRAME
```

**전역 단축키 수정 키**

```text
MOD_ALT, MOD_CONTROL, MOD_SHIFT, MOD_WIN, MOD_NOREPEAT
```

**알림 코드**

```text
NM_CLICK, NM_DBLCLK, NM_CUSTOMDRAW
LVN_ITEMCHANGING, LVN_ITEMCHANGED, LVN_COLUMNCLICK, LVN_ITEMACTIVATE
TVN_SELCHANGINGW, TVN_SELCHANGEDW, TVN_ITEMEXPANDEDW
TCN_SELCHANGING, TCN_SELCHANGE
DTN_DATETIMECHANGE, UDN_DELTAPOS, IPN_FIELDCHANGED
```

**스크롤 코드**

```text
SB_LINEUP, SB_LINEDOWN, SB_PAGEUP, SB_PAGEDOWN
SB_THUMBPOSITION, SB_THUMBTRACK, SB_TOP, SB_BOTTOM, SB_ENDSCROLL
```

**커서 ID**

```text
IDC_ARROW, IDC_IBEAM, IDC_WAIT, IDC_CROSS, IDC_UPARROW
IDC_SIZEWE, IDC_SIZENS, IDC_SIZEALL, IDC_NO, IDC_HAND, IDC_HELP
```

이 목록은 `gui.dll`이 직접 등록한 상수다. Windows SDK의 모든 상수가 자동으로 `gui` 테이블에 들어가는 것은 아니다.

## 7. 기본 예제

### 7.1 콘솔 스크립트

```lua
local name = arg[1] or "World"
print("Hello, " .. name)
```

실행:

```bat
lua.exe hello.lua Alice
```

### 7.2 GUI 창

```lua
local gui = require("gui")

local window = gui.createWindow("Lua GUI", 640, 420)
local label = gui.createLabel(window, "버튼을 눌러 보세요.", 20, 20, 400, 28)
local button = gui.createButton(window, "누르기", 20, 60, 120, 36)

gui.onClick(button, function(handle)
    gui.setText(label, "버튼이 눌렸습니다.")
end)

gui.showWindow(window)
gui.messageLoop()
```

### 7.3 패키지 리소스 읽기

`resources.json`:

```json
{
  "files": {
    "message.txt": "message.txt"
  }
}
```

패키징:

```bat
lua.exe resources.json rsrc assets.rsrc
lua.exe app.lua assets.rsrc enbin app.exe
```

`app.lua`:

```lua
local rsrc = require("rsrc")

local message = rsrc.readText("message.txt")
if message then
    print(message)
else
    print("message.txt 리소스를 찾지 못했습니다.")
end
```

## 8. DLL로 빌드한 런타임의 내보내기 함수

`lua_runtime.dll` 템플릿은 애플리케이션에서 호출하는 다음 함수를 내보낸다. 네이티브 프로그램이 이 DLL을 로드한 뒤 `GetProcAddress`로 함수 주소를 얻어 호출할 수 있다.

| 함수 | 원형 | 동작 |
|---|---|---|
| `LuaRuntime_Run` | `int LuaRuntime_Run(void)` | DLL에 내장된 Lua 스크립트를 실행한다. |
| `LuaRuntime_RunArgs` | `int LuaRuntime_RunArgs(int argc, const char** argv)` | DLL에 내장된 스크립트를 실행하고 전달한 문자열 인수를 `arg[1]`부터 제공한다. `arg[0]`은 DLL 경로다. |
| `LuaRuntime_Version` | `const char* LuaRuntime_Version(void)` | `"Lua Runtime 5.5.1 / x86"` 문자열을 반환한다. |

`lua.exe <packed.dll>` 방식과 네이티브 프로그램이 `lua_runtime.dll`을 직접 로드해 내보내기 함수를 호출하는 방식은 별개다. 전자는 DLL 파일을 PE 리소스 이미지로 열어 스크립트를 `lua.exe`에서 실행한다. 후자는 DLL 자체를 로드한 프로그램이 `LuaRuntime_Run` 또는 `LuaRuntime_RunArgs`를 호출한다.

실행 결과 코드는 다음과 같다.

- `0`: 스크립트 실행 성공
- `1`: Lua 스크립트 실행 중 오류
- `2`: Lua 상태 생성, 엔진 로드, 내장 스크립트 확인 등 런타임 초기화/실행 준비 실패

`LuaRuntime_RunArgs`의 `argv` 문자열은 UTF-8로 전달한다. `argc`개의 null이 아닌 포인터가 가리키는 문자열은 Lua `arg[1]`부터 순서대로 들어가며, `argv`가 null이거나 개별 항목 포인터가 null이면 해당 항목은 건너뛴다. `arg[0]`에는 런타임 DLL의 경로가 들어간다.

런타임 DLL은 모듈 연동을 위해 `LuaRuntime_GetLuaAPI`와 `LuaRuntime_GetResourceModule`도 내보낸다. 이는 외부 애플리케이션이 직접 호출하는 주 실행 API가 아니라 `gui.dll`·`rsrc.dll`이 현재 Lua API 테이블과 리소스 소유 PE를 확인할 때 사용하는 연결 함수다. `gui.dll`은 정리 과정에서 호출되는 `LuaRuntime_GuiCleanup`을 별도로 내보낸다.

## 9. 반환값과 오류 처리

- GUI 함수는 성공 여부를 Boolean으로 반환하는 경우가 많다. 함수별 반환 규칙은 각 항목에 적힌 내용을 따른다.
- GUI 컨트롤 생성은 실패 시 `nil`을 반환한다. `createWindow`는 창 생성 실패 시 Lua 오류를 발생시킨다.
- `rsrc.read`, `rsrc.readBytes`, `rsrc.readFile`은 리소스가 없거나 읽을 수 없으면 `nil`을 반환한다.
- `rsrc.readText`와 `rsrc.readTextFile`은 텍스트 읽기 실패 시 `nil, 오류문자열`을 반환한다.
- `rsrc.require`는 리소스가 없으면 Lua 오류를 발생시킨다.
- Lua 실행 오류는 `[Lua 오류]` 접두사와 함께 표준 오류 출력으로 표시된다.
- 패키징 명령의 런타임 오류는 `[오류]`, 성공 안내는 `[완료]` 접두사로 표시된다.
- 정상적인 Lua 스크립트 실행에는 런타임 배너나 별도 성공 문구가 출력되지 않는다. 스크립트의 `print` 결과가 그대로 표시된다.

리소스를 읽은 결과 문자열은 실제 리소스 데이터다. 그 문자열의 문구가 오류처럼 보이는지 여부와 리소스 읽기 성공 여부는 별개다. 읽기 성공 여부는 반환값을 기준으로 확인한다.

## 10. 사용 시 주의사항

- `io`, `os`, `debug` 표준 라이브러리가 활성화되어 있다. 출처를 확인하지 않은 Lua 스크립트나 패키지를 실행하지 않는다.
- `destroyWindow`로 파괴한 창 핸들은 더 이상 유효하지 않다. 다시 사용하기 전에 `isWindow(handle)`로 확인한다.
- `messageLoop`는 종료 메시지를 받을 때까지 현재 Lua 실행 흐름을 점유한다. 창과 이벤트 등록을 마친 뒤 호출한다.
- `lua.cpp`에는 런타임 실행 시간이나 경과 시간을 표시하는 타이머 기능이 없다. `setTimer`, `killTimer`, `onTimer`는 `gui.dll`의 창 메시지 타이머 API다.
- 바이너리 리소스는 `read` 또는 `readBytes`로 읽고, UTF-8 텍스트인 경우에만 `readText`를 사용한다.
- `rsrc.read`가 반환한 값은 리소스 데이터다. 성공 여부는 내용의 문구가 아니라 반환값이 `nil`인지 확인해 판단한다.
- `.rsrc`를 생성하기 전에 JSON에서 지정한 파일 경로와 파일 이름이 올바른지 확인한다. 상대 경로는 JSON 파일이 있는 폴더에서 해석된다.
- GUI 이벤트 콜백은 이벤트에 따라 추가 인수의 개수와 형식이 다르다. 해당 이벤트 표에 맞춰 콜백의 매개변수를 작성한다.

## 11. 파일·버전 정보 요약

제공된 `lua.rc`에는 다음 항목이 들어 있다. 아래 메타데이터는 현재 업로드된 리소스 스크립트의 실제 값이며, 문서와 제품 명칭을 `루아 런타임`으로 바꾸는 것만으로 자동 변경되지는 않는다.

- VERSIONINFO 언어: 한국어(대한민국), 코드 페이지 1200
- PE `FileVersion`: `1.0.0.0`
- PE `ProductVersion`: `1.0.0.0`
- `FileDescription`: `루아 컴파일러`
- `InternalName`: `lua.exe`
- `OriginalFilename`: `lua.exe`
- `ProductName`: `lua`
- RCDATA 리소스 ID `31002`: `lua.dll`

`lua.rc`의 `FileDescription`은 현재 `루아 컴파일러`, `ProductName`은 `lua`다. 따라서 Windows 파일 속성에 표시되는 이름까지 `루아 런타임`으로 통일하려면 `lua.rc`의 해당 문자열도 별도로 변경해야 한다. 제공된 `lua.cpp`의 도움말 머리글은 `Lua Runtime 사용 설명서`, `LuaRuntime_Version()`의 반환 문자열은 `Lua Runtime 5.5.1 / x86`이다.

루아 런타임의 Lua 엔진 버전 문자열은 `LuaRuntime_Version()`에서 `Lua Runtime 5.5.1 / x86`으로 반환된다. PE VERSIONINFO의 `1.0.0.0`과 Lua 엔진 버전 `5.5.1`은 서로 다른 값이다. `lua.rc`에 정의된 원본 `lua.exe` VERSIONINFO는 한국어 리소스지만, JSON으로 패키징한 EXE/DLL의 VERSIONINFO는 패키저가 영어(미국, `0409`) 문자열 테이블로 생성한다.

---

## 부록 A. 기능별 빠른 찾아보기

| 영역 | 함수 |
|---|---|
| 창 생성 | `createWindow`, `createWindowEx`, `createCanvas`, `createCustomControl` |
| 기본 컨트롤 생성 | `createButton`, `createDefaultButton`, `createLabel`, `createEdit`, `createMultilineEdit`, `createPasswordEdit`, `createCheckBox`, `createRadioButton`, `createGroupBox`, `createComboBox`, `createEditableComboBox`, `createListBox` |
| 공용 컨트롤 생성 | `createProgressBar`, `createTrackBar`, `createTabControl`, `createListView`, `createTreeView`, `createDateTime`, `createMonthCalendar`, `createUpDown`, `createIPAddress`, `createHotKey`, `createScrollBar`, `createPicture`, `createIconView`, `createRichEdit` |
| 보조 UI 생성 | `createStatusBar`, `createToolbar`, `createToolTip`, `toolbarAddButton`, `toolbarAddSeparator`, `setToolTip`, `setStatusText` |
| 날짜·단축키 컨트롤 | `setDate`, `getDate`, `setHotKey`, `getHotKey` |
| 창 조작 | `showWindow`, `hideWindow`, `destroyWindow`, `closeWindow`, `setText`, `getText`, `setTitle`, `getTitle`, `setVisible`, `isVisible`, `setEnabled`, `isEnabled`, `setFocus`, `bringToFront`, `centerWindow`, `setPosition`, `setSize`, `setRect`, `getRect`, `getClientRect`, `getClientSize`, `isWindow`, `getClassName`, `getWindowThreadId`, `getParent`, `setParent`, `getStyle`, `setStyle`, `setMinimumSize`, `setMaximumSize`, `clearSizeConstraints`, `invalidate`, `update`, `setTopmost`, `setOpacity` |
| 컨트롤 데이터 | `setCheck`, `getCheck`, `addItem`, `clearItems`, `setSelection`, `getSelection`, `setRange`, `getRange`, `setValue`, `getValue`, `setBuddy` |
| 리스트뷰 | `listViewAddColumn`, `listViewAddItem`, `listViewSetSubItem`, `listViewClear`, `listViewGetSelected`, `listViewGetText`, `listViewSetSelected`, `listViewDeleteItem` |
| 탭·트리뷰 | `tabAddItem`, `treeAddItem`, `treeGetSelected`, `treeGetParent`, `treeGetText`, `treeSetText`, `treeDeleteItem`, `treeExpand`, `treeSelect` |
| 이벤트 | `on`, `onClick`, `onChange`, `onClose`, `onInput`, `onDestroy`, `onMenu`, `onDropFiles`, `enableFileDrop`, `registerHotKey`, `unregisterHotKey`, `onHotKey`, `onScroll`, `onResize`, `onKeyDown`, `onKeyUp`, `onSysKeyDown`, `onSysKeyUp`, `onDpiChanged`, `onSelect`, `onTimer`, `onPaint`, `onMouseDown`, `onMouseUp`, `onMouseMove`, `onMouseWheel`, `onMouseHWheel`, `onDoubleClick`, `onChar`, `onFocus`, `onBlur`, `onCommand`, `onNotify`, `unbind` |
| GUI 메시지 루프·타이머 | `setTimer`, `killTimer`, `messageLoop`, `pumpMessages`, `postQuit` |
| 메뉴·대화상자 | `createMenu`, `createPopupMenu`, `appendMenu`, `appendSubMenu`, `appendSeparator`, `setMenu`, `checkMenuItem`, `enableMenuItem`, `messageBox`, `openFileDialog`, `saveFileDialog`, `selectFolder`, `chooseColor`, `chooseFont` |
| 외형·이미지 | `setColor`, `setFont`, `setWindowIcon`, `setBitmap`, `setControlIcon` |
| Windows 기능 | `sendMessage`, `postMessage`, `getSystemMetric`, `getDpi`, `getKeyState`, `captureMouse`, `releaseMouse`, `setCursor`, `getCursorPos`, `setCursorPos`, `adjustWindowRect` |
| 그리기·클립보드 | `drawLine`, `drawRect`, `fillRect`, `drawEllipse`, `fillEllipse`, `drawText`, `clearCanvas`, `clipboardSet`, `clipboardGet` |
| RCDATA 읽기 | `read`, `readBytes`, `readText`, `require`, `exists`, `size`, `list`, `count`, `modulePath`, `type`, `readFile`, `readTextFile`, `fileExists` |

*이 문서는 제공된 `lua.cpp`, `gui.cpp`, `rsrc.cpp`, `lua_module_api.h`, `lua.rc`의 구현을 기준으로 작성했다.*
