# 에이전트 작업 방식과 기록 체계

이 문서는 Codex·Claude·사용자가 이 리포에서 **어떻게 일하고, 알게 된 것을 어디에 모으는지** 적은 것이다. 지켜야 할 규칙은 [AGENTS.md](../AGENTS.md)에 있고, 이 문서는 그 규칙을 수행하는 절차와 명령을 담는다.

작성 2026-10-14 (Claude). 절차가 바뀌면 이 문서를 고친다.

---

## 1. 역할과 흐름

| 누가 | 하는 일 | 못 하는 일 |
|---|---|---|
| **Claude** (Claude Code, 로컬) | 계획, 구현, 빌드·자동화 시험, 에디터 작업(MCP), 문서, 로컬 커밋 | 승인 없는 push·머지·PR |
| **Codex** (`codex exec`, 읽기 전용) | diff 검토 | 파일 수정, 빌드, Git 상태 변경 |
| **사용자** | 할 일과 결정, 헤드셋 PC에서 시험, 실물 배치(마커·박스·조명), push·머지 승인 | — |

1. 사용자가 Claude에 보낸다: `/work <할 일 한 문장>`.
2. Claude가 `main`(템플릿 작업) 또는 `project/<이름>`(그 프로그램 작업)에서 새 브랜치를 만들고, 계획과 합격 기준을 대화에 쓴다.
3. 구현하고 빌드·시험을 돌린다(§2).
4. Codex가 diff를 읽기 전용으로 검토한다. Claude는 실제 문제만 고치고 빌드·시험을 다시 돌린다. 검토는 최대 2회.
5. 로컬 커밋하고 보고한다. 커밋 본문은 AGENTS.md의 ①~⑤.
6. 사용자가 승인하면 push·머지한다.

- 작업 전에 `git branch --show-current`, `git status`를 본다. 추적 중인 파일에 커밋 안 된 변경이 있으면 멈추고 묻는다.
- Claude가 쓴 코드는 Codex가 검토한다. 쓴 쪽이 자기 코드를 검토하면 독립 확인이 없다.
- 템플릿(`main`) 변경을 프로젝트 브랜치가 받아야 하면 머지한 뒤 이어서 merge·빌드한다(§2.4).
- **여러 작업을 한 번에 할 때는 브랜치를 쌓는다.** 뒤 작업이 앞 작업의 결과를 쓰면 앞 작업 브랜치 끝에서 만들고, `<앞 브랜치>...<뒤 브랜치>` diff로 검토하고, 앞에서부터 차례로 머지한다.
- 헤드셋 시험 결과(로그·관찰)를 받으면 Claude가 [Headset-Test-Checklist.md](Headset-Test-Checklist.md)나 관련 문서에 기록한다.

### 1.1 이 리포의 이전 방식

| 기간 | 방식 | 남은 기록 |
|---|---|---|
| 2026-07 ~ 2026-09-21 | Claude 혼자 기획·구현·빌드·에디터 조작·커밋 | 커밋(Claude 공동 저자), `Docs/Operating-Guide.md` 등 |
| 2026-10-06 ~ 2026-10-08 | Codex 혼자 superpowers 흐름(설계 → 계획 → 구현 → 자체 검증) | `Docs/superpowers/`, `Docs/Plans/`, `Docs/Design-Review-Validation.md` |
| 2026-10-14 ~ 2026-12-28 | Claude 명세·리뷰, Codex 앱 구현 | `Docs/Specs/`, `Docs/Reviews/` |
| 2026-12-29 ~ | 이 문서의 방식 | 커밋 본문 ①~⑤ |

---

## 2. 명령

### 2.1 시작 전

- 규칙 파일(AGENTS.md·CLAUDE.md), 할 일과 관련된 이전 명세를 읽는다.
- `git branch --show-current`, `git status` — 작업 폴더가 깨끗한지, 누가 브랜치를 바꿔 두었는지.
- Unreal Editor가 켜져 있는지: `tasklist /FI "IMAGENAME eq UnrealEditor.exe"`. **켜져 있으면 빌드·브랜치 전환·머지를 하지 않는다.**

### 2.2 빌드

에디터를 닫고 실행한다.

```
"C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat" GMTCK_MREditor Win64 Development -Project="C:\Git\GMTCK_MR\GMTCK_MR.uproject" -WaitMutex -DisableAdaptiveUnity
```

- 통과 기준: `Result: Succeeded`, MRBase·GMTCK_MR 모듈의 `warning`·`error` 0.
- **`-DisableAdaptiveUnity`는 커밋 전 확인 빌드에 붙인다.** 평소 빌드는 git에서 바뀐 파일을 unity 밖에서 따로 컴파일해 익명 네임스페이스 이름 충돌이 안 보인다. 헤드셋 PC의 첫 빌드는 unity 빌드라 거기서 터진다(2026-09-15).
- 다른 세션이 5.8로 다른 프로젝트를 빌드하고 있으면 `Build.bat is already running`이 나오고 순서를 기다린다. 멈춘 것이 아니니 상대 프로세스를 끄지 않는다.

### 2.3 자동화 시험

2026-10-07 Codex가 쓴 명령이다(헤드셋 없이, 화면 밖 렌더링).

```
"C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "C:\Git\GMTCK_MR\GMTCK_MR.uproject" -unattended -nop4 -nosplash -RenderOffscreen -nohmd -nocef -ddc=InstalledNoZenLocalFallback -SharedDataCachePath=None -ShaderWorkingDir="C:\Git\GMTCK_MR\Intermediate\ShaderWorking" -ExecCmds="Automation RunTests MRBase.+GMTCK_MR.+VRProjectKit.;Quit" -TestExit="Automation Test Queue Empty" -abslog="C:\Git\GMTCK_MR\Saved\<이름>.log"
```

- `GMTCK_MR.`은 여러 플러그인을 같이 쓰는 시험, `VRProjectKit.`은 공용 플러그인(`XRVehicle`, `XRRecord`)에 든 시험이다.
- 바꾼 부분만 돌릴 때는 `MRBase.` 대신 `MRBase.Alignment`처럼 좁힌다. 지금 접두어: `MRBase.Alignment`, `MRBase.Hands`, `MRBase.MarkerCargo`, `MRBase.MarkerDoor`, `MRBase.MarkerFollower`, `MRBase.Panels`, `MRBase.Parts`, `MRBase.PointAlignment`, `MRBase.Regression`, `MRBase.ReviewFix`, `MRBase.ReviewState`, `MRBase.USB`.
- 결과: 로그의 `Found N automation tests`, 각 `Result={Success}`, `TEST COMPLETE. EXIT CODE: 0`.
- 세션 보고서(`Scripts/SessionReport.py`)의 시험은 에디터 없이 `py Scripts/test_session_report.py`로 돌린다. `events.csv`나 `session.json`에 쓰는 내용을 바꾸면 이것도 돌린다. 표적 인쇄(`Scripts/StudyMarks.py`)의 시험은 `py Scripts/test_study_marks.py`다.
- **자동화 시험 통과는 헤드셋 시험 통과가 아니다.** 마커·손 추적·패스스루·깊이는 헤드셋에서만 확인된다.

### 2.4 프로젝트 브랜치에 템플릿 변경 넣기

`main` 변경을 `project/<이름>`에 넣을 때는 작업 폴더를 건드리지 않게 별도 worktree에서 merge·빌드한다.

- worktree 경로가 길면 UBT가 "action paths are longer than 260 characters"로 실패한다. `subst W: <worktree의 상위 폴더>`로 짧게 만든 뒤 `W:\...\GMTCK_MR.uproject`로 빌드하고, 끝나면 `subst W: /D`.
- 빌드는 `-DisableAdaptiveUnity`로 한다. 성공한 뒤에만 push한다.
- 지울 때 `git worktree remove --force`가 긴 경로 때문에 폴더 삭제에 실패할 수 있다. 그때는 폴더를 지운 뒤 `git worktree prune`.
- **`main`에서 프로그램 전용 기능을 지운 머지는 프로젝트 브랜치에 `git merge -s ours <그 머지>`로 기록만 한다.** 그냥 merge하면 프로젝트 브랜치에서도 지워진다. 먼저 그 직전까지의 `main`을 평소처럼 받아 두어야 다른 템플릿 변경이 버려지지 않는다. 그래서 지우는 작업 브랜치에는 지우는 커밋만 담는다(첫 사례: [main-basic.md](Specs/main-basic.md)).

### 2.5 애셋·맵 확인

- `Scripts/VerifyDesignReviewAssets.py` — 번들 애셋과 템플릿 맵(`/Game/Map/L_Main`)을 로드해 Root·Loader 구조를 저장 없이 확인한다(2026-10-08 Codex 작성).
- 애셋 구조를 바꾸는 마이그레이션 스크립트는 할 일에 들어 있을 때만 쓴다. `Scripts/MigrateDesignReviewAssets.py`는 2026-10-08 실행 때 관계없는 번들 애셋까지 다시 저장했다.

---

## 3. 에디터 MCP

UE 5.8 엔진에 들어 있는 공식 플러그인 `ModelContextProtocol`을 쓴다(2026-12-30, 그전에는 UnrealAgent). 주소는 `http://127.0.0.1:8010/mcp`이고 에디터가 열려 있을 때만 동작한다. 기본 포트 8000은 이 PC의 다른 UE 프로젝트가 쓰므로, 엉뚱한 에디터에 붙지 않게 8010으로 나눴다.

| 무엇 | 어디 |
|---|---|
| 플러그인 켜기 | `GMTCK_MR.uproject` — `ModelContextProtocol`, `EditorToolset`, `AutomationTestToolset`. 모두 에디터 타깃 전용이라 패키지 빌드에는 안 들어간다 |
| 포트와 자동 시작 | `Saved/Config/WindowsEditor/EditorPerProjectUserSettings.ini`(이 PC 전용) |
| Claude Code 등록 | 리포 루트 `.mcp.json`의 `unreal-mcp`(이 PC 전용, `.gitignore`) |
| Codex 등록 | 리포 `.codex/config.toml`의 `unreal-mcp`(이 PC 전용, `.gitignore`) |

새 PC에서는 위 ini에 아래를 넣고 에디터를 다시 켠다.

```ini
[/Script/ModelContextProtocolEngine.ModelContextProtocolSettings]
ServerPortNumber=8010
bAutoStartServer=True
```

도구는 `list_toolsets` → `describe_toolset` → `call_tool` 순서로 찾아서 부른다. 다른 도구 묶음이 필요하면 `.uproject`에 그 Toolset 플러그인을 더한다. 한꺼번에 켜는 `AllToolsets`는 GAS·PCG·Niagara까지 끌어오므로 쓰지 않는다.

에디터와 빌드가 작업 폴더 하나를 같이 쓰므로 한 작업 안에서 순서를 지킨다: 코드 단계(에디터 닫힘, 빌드·시험) → 에디터 단계(에디터 열림, MCP) → 다시 코드가 필요하면 에디터를 닫고 코드 단계로.

**Claude:** 읽기는 자유롭게 한다(레벨 액터, 애셋 값, 출력 로그, 스크린샷). 에디터가 꺼져 있으면 Claude가 직접 켠다.

1. 쓰기는 할 일에 레벨·Blueprint·애셋 값 작업이 들어 있을 때만 한다.
2. C++ 빌드·시험을 먼저 통과시키고, 에디터를 열어 작업하고, 저장하고, 스크린샷·조회로 확인한 뒤 내가 연 에디터를 닫는다.
3. 시작할 때 사용자 에디터가 이미 열려 있으면 쓰지 않고, 저장하고 닫아 달라고 한다.
4. 하지 않는 것: 애셋 삭제·이름 바꾸기, `Config/*.ini` 변경, 할 일에 없는 기존 레벨·애셋 수정, Python 실행으로 이 금지를 우회하는 것.
5. 바뀐 `.umap`·`.uasset` 경로, MCP로 한 작업, 확인 스크린샷 경로, 사용자가 에디터에서 볼 것을 보고한다. 바이너리는 diff 검토가 안 되므로 MCP로 다시 읽어 확인한다.

**Codex:** 검토만 하므로 MCP를 쓰지 않는다. 위 표의 등록은 남겨 둔다.

### 3.1 에디터 Python 함정 (Claude가 2026-07~09에 실제로 겪은 것)

- **위젯을 옮길 때 지우지 말고 떼어 붙인다.** `clear_children()` 뒤 `compile`·저장하면 부모에서 떨어진 위젯이 영구 삭제된다. `BindWidgetOptional`이면 컴파일 오류도 안 나서 조용히 기능이 사라진다. `get_parent().remove_child(x)` → 새 부모에 add.
- **Python으로 위젯을 지운 뒤에는 컴파일 + 강제 저장**(`save_asset(path, only_if_is_dirty=False)`)까지 한다. 안 하면 변수 GUID가 남아 WBP를 로드할 때마다 `was deleted but still has a GUID` 오류가 찍힌다.
- **Blueprint 클래스 기본값을 Python으로 CDO에 넣으면 PIE 재인스턴싱이 값을 날린다**([Operating-Guide](Operating-Guide.md) 끝). C++ 생성자에서 기본값을 주거나 사용자가 할 일로 보고한다.
- IMC 키 매핑은 `default_key_mappings` struct 안의 `mappings`를 꺼내 고친 뒤 struct와 애셋에 **둘 다** 되써야 저장된다.
- 헤드리스 커맨드릿(`-run=pythonscript`)은 애셋 레지스트리 스캔 전에 시작한다. `scan_paths_synchronous` + `wait_for_completion` 없이 `load_asset`하면 전부 `None`이다. 종료 코드는 성공해도 1일 수 있으니 로그에 찍은 고유 태그로 판정한다.
- 이름(enum 멤버, 프로퍼티)은 추측하지 말고 `dir()`로 확인한다. 예: `InputActionValueType.AXIS1D`.
- BP 이벤트 그래프는 Python으로 짤 수 없다. 로직은 C++에 둔다.

---

## 4. 에이전트가 못 하는 것 — 사용자 몫

- **헤드셋 시험.** 헤드셋 PC는 이 PC와 다르다. 이 PC에는 Varjo 런타임이 없어 마커·손 추적·패스스루·깊이를 확인할 수 없다. 순서는 [Headset-Test-Checklist.md](Headset-Test-Checklist.md).
- Varjo Base 설정(손 추적 실험 기능, 추적 환경 평가 등), 실물 배치(마커·박스·검정 천·조명 — [MR-Environment.md](MR-Environment.md)).
- 머지 승인.

---

## 5. 기록 체계

**세션 대화는 남지 않는다.** 결정·실측·근거는 그 자리에서 파일로 남긴다. **Codex와 Claude의 메모리는 공유되지 않는다.** 둘 다 알아야 하는 것은 리포 파일에 쓴다.

| 무엇 | 어디에 |
|---|---|
| 매번 지킬 규칙 | `AGENTS.md` (Codex·Claude 공통 원본, `CLAUDE.md`가 가져온다) |
| 이전 명세·리뷰(2026-12-29 전) | `Docs/Specs/`, `Docs/Reviews/` — 결정은 계속 유효하다 |
| 작업 보고 | 커밋 메시지 본문 ①~⑤ |
| 기능과 조작 | `Docs/Operating-Guide.md` |
| Varjo 사실관계 | `Docs/Varjo-Capabilities.md` |
| 헤드셋 시험 순서 | `Docs/Headset-Test-Checklist.md` |
| 일하는 방식 | 이 문서 |

원칙:

- **같은 사실을 두 곳에 쓰지 않는다.** 규칙은 AGENTS.md 하나, Varjo 사실은 Varjo-Capabilities 하나. 한쪽이 바뀌면 다른 쪽이 낡는다.
- **실측은 날짜·환경·기기 상태와 함께 적는다.** 예: "헤드셋 PC, Varjo Base 4.11.1, 마커 3개".
