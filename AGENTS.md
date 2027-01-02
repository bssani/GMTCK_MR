# GMTCK_MR — 공용 혼합현실 차량 평가 템플릿 (UE 5.8 + Varjo XR-4)

Varjo XR-4 MR로 실물(clay 모형·의자·박스) 위에 가상 차량을 겹쳐 보는 차량 평가 템플릿이다. 핵심은 이식할 수 있는 플러그인 `Plugins/MRBase/`이고, 프로그램마다 이 프로젝트를 복제해 `/Game/` 데이터만 바꿔 쓴다.

작업 전에 읽을 것:

- [Docs/Operating-Guide.md](Docs/Operating-Guide.md) — 지금 있는 기능과 조작, 애셋 경로 규칙
- [Docs/Varjo-Capabilities.md](Docs/Varjo-Capabilities.md) — Varjo가 실제로 지원하는 것(사실관계 원본)
- [Docs/Headset-Test-Checklist.md](Docs/Headset-Test-Checklist.md) — 헤드셋 시험 순서, 정상인데 안 되는 것처럼 보이는 경우
- 할 일과 관련된 이전 명세 `Docs/Specs/`와 리뷰 `Docs/Reviews/`

이 파일은 Codex와 Claude Code가 함께 읽는 규칙의 원본이다. `CLAUDE.md`는 이 파일을 가져오고 Claude 전용 내용만 덧붙인다. 규칙을 바꿀 때는 이 파일을 고친다. 명령·순서 같은 절차는 [Docs/Agent-Workflow.md](Docs/Agent-Workflow.md)에 있다.

## 작업 방식 — 구현은 Claude, 검토는 Codex (사용자 2026-12-29)

- 사용자가 할 일을 한 문장으로 준다(`/work <할 일>`). Claude가 브랜치 → 계획과 합격 기준 → 구현 → 빌드·시험 → Codex 읽기 전용 검토 → 로컬 커밋까지 이어서 하고 짧게 보고한다. 중간 승인을 기다리지 않는다.
- 요청에 필요한 것만 바꾼다. 요청에 없는 기능·리팩터링·"나중에 쓸" 추상화를 더하지 않는다.
- 요청이 이 파일의 확정 제약·`Docs/`·플러그인 소스와 어긋나면 임의로 해석하지 말고 멈춰서 묻는다.
- 브랜치는 `main`(템플릿 작업) 또는 `project/<이름>`(그 프로그램 작업)에서 만든 `feat/`·`fix/`·`docs/`·`chore/` + 짧은 영어 이름이다. 바꾼 파일만 이름으로 stage한다.
- 커밋 본문에 쓴다: ① 바뀐 것 ② 합격 기준별 결과 ③ 쓴 Varjo·엔진 API를 확인한 곳(경로:줄), 추정이면 추정이라고 ④ 빌드·시험 결과 ⑤ 직접 확인할 것 — 에디터에서 볼 것, 헤드셋 시험([Headset-Test-Checklist](Docs/Headset-Test-Checklist.md)의 절 번호).
- **push·머지·PR·브랜치 삭제는 사용자 승인 뒤에 한다.** 빌드와 시험을 통과하지 않은 코드는 머지하지 않는다. 승인받으면 Claude가 머지·push하고 짧은 작업 브랜치를 지운다. `project/*` 브랜치는 지우지 않는다.
- **Codex는 검토만 한다.** 파일 수정·빌드·Git 상태 변경을 하지 않는다. Claude가 `codex exec --sandbox read-only`로 부른다. 이번 diff가 만든 문제만, `파일:줄`·실패하는 상황·심각도(높음/중간/낮음)로 적는다. 취향 지적은 하지 않는다.
- Claude는 지적을 코드로 확인해 실제 문제만 고치고, 고치지 않은 것은 이유를 보고한다. 검토는 최대 2회다. Codex 호출이 안 되면 "검토 미검증"으로 보고한다.
- **일을 키우지 않는다.** 하위 에이전트·끝없는 검토 반복 없음. `-DisableAdaptiveUnity` 빌드와 전체 자동화 시험은 커밋 전에 한 번, 검토 지적을 고쳤으면 다시 한 번 한다. 중간에는 바꾼 부분의 시험만 돌린다. 가장 단순한 방법으로 하고, 단순한 방법이 없으면 묻는다.
- **`Docs/Specs/`·`Docs/Reviews/`·`HANDOFF.md`는 이전 방식의 기록이다.** 거기 적힌 결정과 명세 ID는 계속 유효하니 관련된 것은 읽고 지킨다. 새 명세·리뷰 파일은 사용자가 원할 때만 쓴다. 이 기록들에 나오는 `CXMR`는 지금의 `MRBase`다(2026-12-30 이름 변경, 아래 확정 제약). 오래 남을 결정은 관련 `Docs/` 문서에 적는다.
- 절차·명령·로그 위치는 [Docs/Agent-Workflow.md](Docs/Agent-Workflow.md).

## 코드 주석·UI 문구

- UI 문구와 에디터 툴팁은 영어로 쓴다.
- 데스크톱 창(컨트롤 창·고급 설정 창)의 모양과 문구는 [Docs/Specs/control-window/prototype.html](Docs/Specs/control-window/prototype.html)이 기준이다(CX Toolkit "Showroom" 색, Pretendard Std 글꼴, 2026-10-14 사용자 승인). 새 행·문구를 더할 때도 이 시안의 말투와 형식을 따른다.
- 코드 주석은 짧은 한국어로 쓴다. 끝을 `~함`·`~음`이나 명사로 맺는다. 무엇을 하는지보다 **왜** 그런지를 쓴다. 지금 코드의 주석이 기준이다.

```cpp
// 저장 ID와 동작은 유지하고 표시 문구만 바꿈.
// 레벨 기준값은 프리셋 적용 전에 보관함.
// 일시정지·시간 배율에 영향받지 않음.
```

- 익명 네임스페이스 헬퍼는 파일마다 구분되는 이름으로 짓는다. unity 빌드에서 같은 이름이 한 번역 단위로 묶여 충돌한다(2026-09-15 `HasRange`·`IndexTip`).

## 확정 제약 — 바꾸려면 사용자 승인

- **이식성.** `Plugins/MRBase/`의 코드와 `/MRBase/...` 애셋은 프로젝트 모듈과 `/Game/...` 콘텐츠에 의존하지 않는다. 프로그램마다 다른 값(차량·마커 번호·정렬값)은 `/Game/`이나 설정 파일에 둔다. 애셋 경로를 쓸 때는 항상 `/MRBase/...`(플러그인, 모든 프로그램에 영향)인지 `/Game/...`(이 프로젝트)인지 밝힌다.
- **`Plugins/XRHands`·`Plugins/XRVehicle`은 VR 프로젝트와 같이 쓰는 복사본이다(사용자 2026-12-30).** 원본은 VRProjectKit이고 지금 받은 커밋은 `c4e7198`이다. 여기서 고치지 않는다. 원본을 고친 뒤 두 폴더를 통째로 다시 받고 이 커밋 번호를 바꾼다. `MRBase`는 `XRHands`에만 의존하고 `XRVehicle`에는 의존하지 않는다. 손과 부품을 같이 쓰는 시험은 프로젝트 모듈(`Source/GMTCK_MR/Tests`)에 둔다.
- **이름은 `MRBase`다(사용자 2026-12-30, 이전 이름 `CXMR`).** 플러그인·모듈·애셋 경로·시험 접두어는 `MRBase`, 클래스와 콘솔 명령은 `MR`로 시작한다. 옛 이름으로 저장된 애셋과 브랜치는 `Plugins/MRBase/Config/DefaultMRBase.ini`가 새 이름으로 이어 주므로 지우지 않는다. `project/pqdq-usb-access`는 아직 옛 이름이다.
- **Varjo 사실관계는 소스가 기준이다.** 우선순위: `Plugins/VarjoPlugin/Source/**`(VarjoOpenXR 1.2.8) > [Docs/Varjo-Capabilities.md](Docs/Varjo-Capabilities.md) > Varjo 공식 문서. 공식 지원 매트릭스와 일부 문서는 틀린 것이 확인됐다. 엔진 API는 `C:\Program Files\Epic Games\UE_5.8\Engine\Source\` 헤더로 확인한다.
- **Varjo 런타임 함수는 OpenXR 세션이 running일 때만 부른다.** 세션 전에 부르면 헤드셋 PC에서 플레이 시작 즉시 크래시가 났다(2026-09-15). 이 PC의 PIE로는 재현되지 않는다.
- **MR 알파.** 언리얼 내부 알파는 0이 불투명이다. `PP_MR`의 Opacity는 `(1 − 씬 알파) × 구멍 계수`다. 반대로 넣으면 VR이 반투명, MR이 검정이 된다(2026-09-13~14). 알파를 내보내지 않는 후처리 머티리얼은 `PostProcessInput0`을 읽어야 알파가 보존된다.
- **VR 전용 오브젝트를 MR에서 숨길 때는 main pass만 끈다.** 액터를 숨기면 실시간 스카이라이트가 꺼져 남은 메시가 어두워진다(2026-09-14).
- **헤드셋에서 확인하기 전까지 시험 상태는 `not-tested`다.** 자동화 시험·PIE 통과는 헤드셋 통과가 아니다. 커밋·문서·보고에 헤드셋 검증을 주장하지 않는다. 헤드셋 시험은 사용자가 별도의 헤드셋 PC에서 한다 — 이 PC에는 Varjo 런타임이 없다.
- **실제 차량 데이터를 추측하지 않는다.** CAD 파트 분할, 슬롯·마운트 위치, 트림·CMF 값은 프로퍼티로 두고 근사임을 드러낸다. 메시를 고치지 않는다.
- **플러그인 `Content/` 아래 `.uasset`은 할 일에 들어 있는 것만 바꾼다.** diff에 다른 바이너리가 있으면 의도한 변경인지 보고한다. 사용자 작업일 수 있으니 restore·삭제하지 않는다.

## 브랜치

- `main` = 템플릿. `project/<이름>` = 프로그램별 장기 브랜치(머지해서 지우는 대상이 아니다). 템플릿 수정은 `main`에 넣고 프로젝트 브랜치로 merge해서 받는다.
- **`main`에는 기본 기능만 둔다(2026-10-14 사용자 결정).** 프로그램 전용 기능은 그 `project/<이름>`에만 둔다. 지금 `project/pqdq-usb-access` 전용: USB 포트 표식, USB 손 접촉, 디자인 옵션(파트 교체). 무엇이 `main`에 남는지는 [Docs/Specs/main-basic.md](Docs/Specs/main-basic.md) "목적".
- 짧은 작업 브랜치(`feat/*`·`fix/*` 등)는 머지 직후 지운다.

## 빌드·환경

- UE 5.8(엔진 `C:\Program Files\Epic Games\UE_5.8`). 모듈: 프로젝트 `GMTCK_MR`, 플러그인 `MRBase`·`MRBaseEditor`, 공용 복사본 `XRHands`·`XRVehicle`, 세션 기록과 평가용 표적 `XRRecord`(원본이 이 리포에 있고 VR 프로젝트로 옮겨 쓸 수 있게 `MRBase`·Varjo에 의존하지 않는다).
- 빌드: `Engine/Build/BatchFiles/Build.bat GMTCK_MREditor Win64 Development -Project=C:\Git\GMTCK_MR\GMTCK_MR.uproject -WaitMutex`. 작업 끝의 확인 빌드에는 `-DisableAdaptiveUnity`를 붙인다 — 평소 빌드는 git에서 바뀐 파일을 따로 컴파일해 unity 이름 충돌을 숨긴다.
- 자동화 시험은 `MRBase.`·`GMTCK_MR.`·`VRProjectKit.`(공용 부품) 접두어 전체다. 명령은 [Agent-Workflow §2](Docs/Agent-Workflow.md#2-명령).
- **에디터는 `.uasset`을 잠근다.** 빌드·브랜치 전환·머지 전에 Unreal Editor가 닫혀 있는지 본다. 에디터가 켜진 채 머지하다 실패하면 작업 트리가 반쯤 지워진다(2026-07-22).
- **`Plugins/VarjoPlugin`은 Varjo 1.2.8 원본에 버그 수정 두 곳을 더한 것이다.** 출처와 다시 넣을 수정은 [Varjo-Capabilities §0.1](Docs/Varjo-Capabilities.md)에 있다. 플러그인을 새 버전으로 바꿀 때 이 수정이 빠지지 않았는지 본다.
- **UnrealAgent와 McpAutomationBridge는 쓰지 않는다(사용자 2026-12-30).** 엔진 공식 MCP로 바꿨고 `.uproject`에서 꺼 두었다. 다시 켜거나 MRBase 코드·애셋에서 참조하지 않는다.
- **에디터 MCP**는 UE 5.8 공식 플러그인 `ModelContextProtocol`이고 주소는 `http://127.0.0.1:8010/mcp`다. Claude는 `.mcp.json`, Codex는 `.codex/config.toml`의 `unreal-mcp`로 붙는다(둘 다 이 PC 전용, `.gitignore`). 에디터가 열려 있을 때만 동작한다. 설정은 [Agent-Workflow §3](Docs/Agent-Workflow.md#3-에디터-mcp).
  - Claude는 할 일에 에디터 작업(레벨·Blueprint·애셋 값)이 들어 있을 때만 MCP로 쓴다. 그 밖에는 읽기만 한다. 끝나면 저장하고, 내가 연 에디터를 닫는다. Codex는 MCP를 쓰지 않는다.
  - 애셋 삭제·이름 바꾸기, `Config/*.ini` 변경, 할 일에 없는 기존 레벨·애셋 수정은 하지 않는다. MCP의 Python 실행으로 이 금지를 우회하지 않는다.
  - 시작할 때 사용자 에디터가 이미 열려 있으면 빌드하지 않고 MCP로 쓰지도 않는다. 저장하지 않은 사용자 작업과 부딪힐 수 있다. 그렇게 보고하고 멈춘다.
