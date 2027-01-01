# MRBase 사용법

이 프로젝트를 **어떻게 작동시키는가**. 마커 번호를 바꾸고, 차량을 갈아끼우고, 세션을 돌리는 실무 절차.

| 문서 | 용도 |
|---|---|
| **이 문서** | 사용법 — 뭘 어디서 바꾸고 어떻게 돌리는가 |
| `Headset-Test-Checklist.md` | 헤드셋 실측 순서와 "정상인데 안 되는 것처럼 보이는" 경우 |
| `Varjo-Capabilities.md` | Varjo가 실제로 뭘 지원하는가 (사실관계 원전) |
| `Passthrough-Black-Screen.md` | **MR을 켰는데 검은 화면일 때** — 콘솔만으로 원인 가리기 |
| `MR-Environment.md` | **방을 어떻게 꾸미는가** — 검정 천·조명·바닥, 그리고 전후를 수치로 재는 법 |
| `Editor-Followup.md` | 에디터가 열려 있어야 하는 미완 작업 (PP_MR 알파, WBP 행, 마커 ID) |

**애셋 경로 규칙**: `/MRBase/...` = 플러그인(템플릿 공통, 건드리면 모든 프로그램에 영향).
`/Game/...` = 이 프로젝트(프로그램별 데이터). **프로그램마다 다른 값은 전부 `/Game/`에 둔다.**

---

## 1. 5분 시작

1. `GMTCK_MR.uproject` 열기
2. `/Game/Map/L_Main` 열기 → **Play**
3. 보여야 하는 것: 앞쪽 2.5m에 흰 큐브 차량과 모니터의 **MR Control 통합 창**(진행자용, §7).
   착용자는 실물 차량·부품을 보고, 진행자는 데스크톱 창을 조작한다(§7)

GameMode(`BP_MRGameMode`)가 `BP_MRPawn`을 자동 스폰한다. 레벨에 pawn을 배치할 필요 없다.

---

## 2. 조작 전체

### 키보드 (데스크톱 테스트용)

| 키 | 기능 |
|---|---|
| `M` | Mixed Reality (패스스루) on/off |
| `B` | VR 배경(하늘·바닥·안개) 보이기/숨기기 |
| `N` | Masking — 마스크 메시 모양대로 실제 세계 뚫기 |
| `K` | View Offset — 눈 위치 ↔ 패스스루 카메라 위치. **시작 값은 헤드셋 기본을 따른다(VR = 눈, MR = 카메라).** `K`나 튜닝 창으로 한 번 고르면 MR을 켜고 꺼도 그 값을 유지한다. `K`는 **0.5초에 걸쳐 부드럽게** 옮겨 간다(§7 Varjo 예제 기능) |
| `T` | Depth Test |
| `U` | Environment Depth Estimation |
| `Y` | **Depth Test Range on/off** (§2-1) |
| `←` `→` | **Depth Range NearZ 감소/증가** |
| `↓` `↑` | **Depth Range FarZ 감소/증가** |
| `V` | 마커 추적 on/off (MarkerAnchor 차량은 시작할 때 자동으로 켜진다) |
| `H` | 손 추적 시각화 |
| `R` | 재캘리브레이션 |
| `E` | 차량을 내 앞에 배치 |

### 넘버패드 — 차량 위치 미세조정 (§3-1)

**처음 조정을 시작할 때 내가 보고 있던 방향 기준**이다(2026-09-14 시점 기준으로 변경, **09-21 고정**).
차가 어느 쪽을 향해 있든 같은 키는 같은 방향으로 움직이고, **중간에 고개를 돌려도 축이 따라 돌지 않는다.**

| 키 | 차가 움직이는 방향 |
|---|---|
| `NumPad 7` / `NumPad 9` | 내게서 멀어짐 / 가까워짐 (머리 방향을 수평으로 편 기준) |
| `NumPad 1` / `NumPad 3` | 왼쪽 / 오른쪽 |
| `NumPad 0` / `NumPad .` | 위 / 아래 |
| `NumPad 4` / `NumPad 6` | 왼쪽으로 돌기 / 오른쪽으로 돌기 (위에서 볼 때 반시계 / 시계) |
| **저장** `NumPad Enter` | 한 번 누르면 새 평균 캡처 후 자동 저장. 필요 마커 전부를 계속 보이게 유지 |
| **초기화** `NumPad *` | 조정값을 0으로 |

### ★ 앞뒤·좌우가 꼬일 때 — `Keys move along` (2026-09-21)

**증상**: 키를 눌러도 원하는 대로 안 가고, `7`로 밀었다가 `9`로 당기면 제자리로 안 돌아온다.

**원인**: 축을 **누르는 순간의 머리 방향**에서 매번 새로 계산했다. 차를 맞추려면 A필러·콘솔·문턱을 번갈아 보게
되는데, 그때마다 "앞"이 달라졌다. 키를 **누른 채로** 고개를 돌리면 차가 곡선을 그리며 끌려갔다.
실측: 정면에서 10cm 밀고, 고개를 90° 돌린 채 10cm 당기면 **14.1cm 어긋난 채로 남는다**(되돌아오지 않는다).

**고침**: 축을 **처음 한 번 잡아서 고정**한다. 튜닝 창 `Vehicle placement → Keys move along`:

| 값 | 뜻 |
|---|---|
| **`Where I first faced`** (기본) | **처음 조정한 순간의 내 방향으로 고정.** 고개를 돌려도 축이 그대로다 → `7` 다음 `9`는 정확히 제자리 |
| `Where I look now` | 지금 보는 쪽 (09-21 이전 동작). 비교용으로만 |
| `The car's own axes` | 차의 앞/오른쪽(수평으로 편 것). 내가 어디를 보든 "멀어짐" = 차 앞쪽 |

- `"Away from me" is` 줄이 **지금 축이 내 시선에서 몇 도 틀어져 있는지** 알려 준다. 키가 옆으로 가는 느낌이면 이 숫자를 본다
- 축이 비뚤게 잡혔으면 **`Use the way I face now`**를 눌러 지금 보는 방향으로 다시 잡는다
- **마커를 다시 읽거나(`Re-read markers`) 차량을 바꾸면 축도 풀린다** — 새 정렬은 새로 잡는다

**회전 중심**은 `VehicleRoot → Placement → Nudge Pivot`이다. MarkerAnchor에서 Driver Eye Reference가 유효하면 그 눈 기준을 우선한다. 눈 기준이 없을 때 기본 `Markers`는 보이는 캘리브레이션 마커들의 중심이라,
마커 옆에서 먼저 맞춰 둔 부분이 돌려도 제자리에 남는다. `Viewer`(내 머리), `VehicleOrigin`(차 원점)도 고를 수 있다.

고급 창 Calibration 탭은 **차의 월드 위치**를 보여 준다(예전 패널의 X/Y/Z/Yaw는 차 기준 내부값이라 키 방향과 부호가 맞지 않았다).

⚠️ **NumLock이 꺼져 있으면 하나도 안 먹는다.** 꺼진 상태에서는 NumPad 7이 Home, 9가 PageUp으로
전달되어 매핑이 통째로 빗나간다. 아무 반응이 없으면 NumLock부터 확인한다.

이전에는 **차 기준 축 + 반대 방향**이라, 차가 돌아가 있거나 기울어 있으면 "왼쪽으로 돌기가 위로 움직이는" 식으로
축이 꼬였다.

### 마커가 비스듬히 붙어 있으면 차도 기우나 — 아니다

**`Placement → Keep Level`(기본 켬)이면 마커의 기울기는 버리고 방향(yaw)만 쓴다.** 마커를 벽이나 경사면에
비스듬히 붙여도 **차는 항상 수평**으로 놓인다.

- 왜: 마커 2개 이상일 때 쓰는 해법이 원래 수평을 가정한다. 1개일 때만 기울기를 통과시키면 **두 번째 마커가 보이는
  순간 차가 튄다.** 게다가 기울어진 차는 **조정 키의 축까지 기울여** 놓는다
- 끄면(= 마커 기울기를 그대로 따름) **차가 진짜로 기울어 서 있는 경우에만** 쓴다. 튜닝 창 `Keep level`
- ⚠️ **yaw는 따라간다.** 마커를 수평면에서 돌려 붙이면 차도 그만큼 돌아간다 — 기울기(pitch/roll)만 버린다

조정 속도는 `BP_MRPawn → VarjoInput → Offset Adjust Speed`(cm·deg/초, 기본 10).

### 아무 반응이 없는 키 — 제거된 매핑

`G` 시선 점, `I` foveation 오버레이, `F` 손목 클릭, `C` 전체 마커 Dynamic 전환은 매핑에서 제거했다.
턴테이블·트림 입력도 제거됐다. 키가 고장 난 것이 아니며, 마커별 Tracking Mode는 프로필에서 정한다.
`Y`와 방향키는 깊이 범위에 배선돼 있다. 넘버패드는 **NumLock**부터 확인한다.

### 2-1. Depth Test Range ★ flickering의 원인

**Depth Test를 켰는데 가상 물체가 심하게 깜빡인다면 거의 항상 range 문제다.**

Varjo 플러그인은 range가 **비활성이면 컴포지터에 `farZ = HUGE_VALF`를 넘긴다**
(`DepthPlugin.cpp:58-59`). 즉 **방 전체를 무한 거리까지** depth test 대상으로 삼는다.
추정 depth는 반사면·검은 표면·원거리에서 불안정하므로(§Varjo-Capabilities §3), 경계가 매 프레임
요동치며 이것이 flickering으로 보인다.

MRBase는 이제 range를 **기본으로 켜고 0.0–0.75m로 시작**한다. `Y`로 끄고 켤 수 있으며,
방향키로 경계를 실시간 조절한다. 패널에 현재 값이 표시된다(range가 꺼져 있으면 `unbounded`).

⚠️ **range 밖은 실세계가 통째로 사라진다.** 좁힐수록 안전한 게 아니라 **구멍이 커진다.**
손만 보이면 되면 0.75m, 대시보드까지면 1.2m 정도부터 시험한다.

조절 속도는 `BP_MRPawn → VarjoInput → Depth Range Adjust Speed`(m/s, 기본 0.5).

### 컨트롤러 (Varjo XR-4)

| 입력 | 기능 |
|---|---|
| 왼쪽 `A` / `B` | 좌/우 연속 회전 토글 |
| 오른쪽 스틱 상/하 | 차량 순환 |
| (미배정) | 착좌 위치 순환 — `CycleManikinAction`에 IA를 지정하면 동작 (§6) |

⚠️ 스틱 순환은 히스테리시스가 걸려 있다(0.6 진입 / 0.3 복귀). 한 번 튕기면 한 칸만 넘어간다.

---

## 3. 마커 설정 바꾸기 ★ 가장 자주 하는 작업

**편집 위치**: `/Game/Vehicle/Example/DA_MarkerProfile_TestCar`
(프로그램마다 새로 만든다 — `UMRMarkerProfile` 타입의 Data Asset)

`Markers` 배열에 엔트리를 추가한다. 엔트리 하나 = 물리 마커 하나.

| 필드 | 의미 |
|---|---|
| **Marker Id** | 마커에 인쇄된 번호. **이것이 안 맞으면 그 마커는 통째로 무시된다** |
| **Role** | `Calibration`(차량 정렬) / `DynamicObject`(움직이는 실물 추종, 미구현) / `Reserved` |
| **Local Offset** | **마커가 차량 기준 어디에 있는가** — 아래 참조 |
| **Tracking Mode** | `Stationary`(고정물, 필터 강함) / `Dynamic`(움직이는 것, 예측 on) |
| **Timeout** | 마커를 놓친 뒤 유지할 시간(초) |
| **Label** | 사람이 읽을 이름 (에디터 목록 표시용) |
| **Target Tag** | DynamicObject가 따라갈 액터 태그 (지금은 미사용) |

### Local Offset — 여기서 대부분 틀린다

**Local Offset은 "마커가 차량 좌표계에서 어디에 있는가"다.** 차량의 위치가 아니다.

계산은 이렇게 돈다:

```
차량월드 = Local Offset⁻¹ × 마커월드
```

즉 *"이 마커는 차 원점에서 앞으로 120cm, 위로 80cm에 붙어 있다"*고 알려주면, 시스템이 마커를
찾았을 때 **차를 거꾸로 계산해서** 그 자리에 놓는다.

**실측 절차** (설계 단계에서 부착 지점을 정할 수 있을 때):
1. 차량 3D 모델에서 마커를 붙일 지점의 좌표를 읽는다 (차 원점 기준, cm)
2. 실물에도 **같은 자리에** 마커를 붙인다
3. 그 좌표를 Local Offset의 Translation에 넣는다
4. 마커가 기울어져 붙는다면 Rotation도 넣는다 (대시보드 경사 등)

**Local Offset을 0으로 두면** 차량 원점이 마커 위에 정확히 얹힌다. 테스트할 땐 이게 편하다.

현장에서 마커를 손으로 붙이는 경우는 이 실측이 불가능하다 → **§3-1**로.

---

## 3-1. 현장 캘리브레이션 ★ 마커 위치를 모를 때

clay 모형에 마커를 손으로 붙이면 **붙인 자리를 차량 좌표계로 잴 방법이 없다.** authored
Local Offset은 그때 의미가 없다. 그래서 반대로 한다 — **눈으로 맞춘 뒤, 그 상태에서 마커가
어디 있었는지를 기록**한다.

### 절차

1. 마커를 잘 보이는 고정 부위에 붙이고, 사용할 번호를 차량 Marker Profile에 `Calibration`으로 등록한다.
2. 차량 Data Asset의 `Driver Eye Reference`를 설정하고 §7의 `Initial Alignment`로 대략 맞춘다.
   기존 `E` 수동 배치도 사용할 수 있다. 마커 추적은 XR 세션 준비 뒤 자동으로 시작한다.
3. 넘버패드나 Placement의 `− / +`로 실물 기준과 맞춘다.
4. 차량과 마커를 고정한 채 등록된 보정 마커 전부를 시야에 넣는다. Marker Follower가 쓰는 ID는 보정에서 제외한다.
5. `Confirm fit`, `Save alignment` 또는 넘버패드 `Enter`를 **한 번** 누른다. 이전 관측은 저장 표본에 쓰지 않는다.
6. 마커당 새 표본 10개가 모이면 평균으로 자동 저장한다. 저장 중 Lost·0.5초 관측 만료·차량 이동·교체가 생기면 요청 전체를 취소한다. 10초 안에 표본을 채우지 못해도 취소한다. 빠진 ID·부족한 표본 수·실패 이유가 표시되며, 다시 누르면 새 캡처를 시작한다.

다음 실행은 필요한 마커 **전부**가 관측되고 정착이 끝나야 복원한다. 하나라도 빠지면 차를 움직이지 않고 빠진 ID를 표시한다.
필요 마커가 한 개인 프로필은 그 한 개로 보정·복원할 수 있다. 미세조정·눈 정렬처럼 사용자가 직접 차를 옮기는 기능은 그대로다.
`MR.LearnMarkers`도 등록된 필요 마커 전부가 관측 중일 때만 학습한다. 미등록 번호 추가는 유지하되 Marker Follower 번호는 추가하지 않는다.
원본 초기화는 관측 없이 원본 오프셋 파일을 쓰므로 이 저장 조건에서 제외한다.

### 왜 마커가 필요한가 — 첫 정렬은 어차피 수동인데

**마커는 첫 정렬을 자동화하는 물건이 아니라, 한 번 맞춘 것을 세션을 넘어 재현하는 물건이다.**

앱이나 헤드셋을 다시 켰을 때 **트래킹 원점이 유지되는지는 추적 환경에 달려 있다.** 저장은 차량 Root 월드 포즈(`worldPose`)와 같은 캡처 평균의 마커 월드 좌표(`markerWorld`)도 기록한다.
복원 시 모든 마커 평균이 저장 위치에서 0.3cm 이내이면 저장한 차량 월드 포즈를 그대로 쓴다. 단일 마커는 yaw 차이도 0.3deg 이내여야 한다.
넘으면 저장된 마커↔차량 관계로 다시 계산한다. 새 필드가 없는 기존 파일과 원본 초기화 파일도 마커 기준으로 복원한다.
상태와 `LogMRAlignment`에 `Restored saved world pose` 또는 `Restored from markers`와 최대 원점 이동 거리(cm)가 표시된다.
`MR.DumpMarkers`로 현재 마커 월드 위치·회전(cm·deg)을 로그에 남긴다. 헤드셋 검증은 별도이며 아직 `not-tested`다.

| | 마커 없음 | 마커 + 학습 |
|---|---|---|
| 설치 (1회) | 눈으로 맞춤 | 눈으로 맞춤 + 학습 |
| 앱 재시작 | **다시 맞춤** | 자동 |
| 헤드셋 재부팅 | **다시 맞춤** | 자동 |
| 착용자 교체 | **다시 맞춤** | 자동 |
| 시간 경과 드리프트 | 밀린 채로 | 마커 보일 때마다 보정 |

1~2주 운영이면 재시작이 수십 번이다. **설치 1회의 수동 정렬 대 수십 번의 수동 정렬**이 차이다.

### 저장 위치

```
Saved/MRBase/MarkerCalib_<id>_<vehicle-key>.json          ← 현재 값
Saved/MRBase/MarkerCalib_<id>_<vehicle-key>.startup.json  ← 세션 시작 시 백업
```

이름이 `CXMR`이던 때의 `Saved/CXMR`가 있고 `Saved/MRBase`가 없으면 처음 실행할 때 한 번 복사한다. 원본은 그대로 둔다.

`<id>`는 마커 프로필의 **Calibration Id**다. `<vehicle-key>`는 차량 Data Asset 경로의 해시다.
같은 마커 프로필을 쓰는 차량도 별도 파일을 사용한다. 기존 마커 전용 파일은 차량별 파일이 없을 때 읽는다.

`.startup`은 **되돌리기용**이다. 하루 종일 만지다 망쳐도 아침 상태로 갈 수 있다 —
`.startup.json`을 `.json`으로 복사하고 다시 로드하면 된다. 실수는 보통 연속으로 일어나므로
"직전 값"보다 "오늘 시작 전"이 실제로 필요한 지점이다.

내용은 **앵커 기준 마커 포즈**, 검증한 마커 ID, 기준 ID와 차량 식별 정보다. 새 정렬 저장은 차량 월드 포즈와 저장에 쓴 평균 마커 월드 포즈도 포함한다. 원점 비교 후 그대로 재사용하거나 마커 기준으로 계산한다.

기존 파일 형식 예시다. 새 정렬 저장에는 `alignmentVersion`, `alignmentMarkers`, `primaryMarker`와 차량 식별 정보도 들어간다.

```json
{
  "profile": "DA_MarkerProfile_TestCar",
  "units": "cm, degrees; marker pose in anchor-local space",
  "markers": [
    { "id": 5, "label": "A", "x": 210.4, "y": -85.2, "z": 12.0, "pitch": 0, "yaw": 90.0, "roll": 0 }
  ]
}
```

**텍스트로 둔 이유**: 원격 지원에서 "그 파일 열어서 숫자 불러주세요"가 되고, 현장 실측값을
메일로 되받아 다음 납품에 반영할 수 있다.

⚠️ **쿠킹된 빌드는 자기 데이터 애셋을 저장하지 못한다.** `MarkPackageDirty()`는 에디터에서만
의미가 있다. 이 JSON이 없으면 **앱을 끄는 순간 캘리브레이션이 사라진다.**

### 콘솔 명령

| 명령 | 하는 일 |
|---|---|
| `MR.LearnMarkers` | 지금 차량 포즈 기준으로 마커 배치를 학습하고 저장 |
| `MR.SaveCalibration` | 현재 값을 복원 정보와 함께 재저장. 수동 조정 후에는 확인·캡처 절차를 따름 |
| `MR.ResetCalibration` | 원본 마커 값으로 복원. 차량별 원본 저장으로 이전 공용 파일 재적용 방지 |

`NumPad Enter` 한 번으로 새 캡처·자동 저장을 요청한다. 모든 필요 마커를 유지하고 완료를 기다린다.

### 마커를 어디에 붙일 것인가

| 원칙 | 이유 |
|---|---|
| **움직이는 부품은 금지** | 문·후드·트렁크에 붙이면 **열리는 순간 캘리브레이션이 깨진다** |
| 3개 이상 | 하나 가려져도 버틴다 |
| **서로 최대한 멀리** | 마커 사이 기준선이 길수록 yaw가 안정된다 |
| 높이를 다르게 | 전부 한 평면이면 그 평면 수직 방향 추정이 약해진다 |
| 사람이 서는 위치에서 보이게 | 리뷰 중에도 계속 보정된다 |

차 외부가 실내보다 낫다 — 실내는 좁아 시야에 안 들어오는 각도가 많고 어둡다.
좌우 펜더에 하나씩(기준선 확보) + 루프나 후드에 하나(높이 차) 정도가 좋은 분포다.

clay 표면 보호도 감안한다. 직접 붙이면 자국이 남으므로 저점착 테이프나 별도 스탠드를 쓴다.
**받침대에 붙인다면 clay와 받침대가 절대 움직이지 않아야 한다** — 청소하려고 살짝만 밀어도
전부 틀어진다.

### 한계

- 학습 시점에 **등록된 필요 마커 전부가 관측 중이어야** 한다. 부족하면 학습·저장을 거부하고 빠진 ID를 표시한다
- 마커가 물리적으로 밀리면 저장값이 거짓이 된다 → 다시 Learn
- id 0은 Varjo가 무효 값으로 쓰므로 학습하지 않는다
- 마커가 기울어 붙어 있어도(수직면 등) `Keep Level`이 켜져 있으면 차는 수평으로 놓인다

### 마커 몇 개를 쓸 것인가

`VehicleRoot` 액터 → `Placement` 컴포넌트에서 설정한다.

| 설정 | 의미 |
|---|---|
| **Mode** | `MarkerAnchor`(마커 정렬) / `PawnRelative`(내 앞에 수동 배치) |
| **필요 마커** | 프로필의 유효한 Calibration ID 전부. Marker Follower ID 제외. 별도 최소 개수 설정은 제거됨 |
| **Freeze After Calibration** | 완료 후 이 컴포넌트가 차량 재배치를 멈춤 |
| **Stop Marker Tracking When Calibrated** | ⚠️ **기본 off로 둘 것.** 켜면 헤드셋의 마커 추적이 **전역으로** 꺼져서 DynamicObject 마커까지 죽는다 |
| **Start Marker Tracking On Begin Play** | 기본 on. 시작할 때 마커 추적을 켠다(세션이 올라올 때까지 20초 재시도) |
| **Calibration Settle Seconds** | 기본 1.5. 마커가 충분히 보인 뒤 이 시간 동안 갱신을 받고 고정한다 — 첫 샘플의 노이즈를 굳히지 않게 |
| **Average Marker Samples** | 기본 on. 정착 시간 동안 받은 마커 표본을 평균낸다. 흔들림(mm)과 표본 수는 고급 창 Calibration의 Marker steadiness에서 확인 |

**단일 마커는 각도 노이즈가 증폭된다**(레버암). 마커 하나의 방향이 1° 틀어지면 3m 떨어진 차 뒤쪽은
5cm 밀린다. **마커 2개 이상을 쓰면** 시스템이 마커 *위치*들 사이의 기준선으로 yaw를 계산하고
roll/pitch는 0으로 고정한다(차는 바닥에 평평히 놓인다는 가정) — 훨씬 안정적이다.

### 지금 프로젝트 상태

`DA_MarkerProfile_TestCar`의 작성값은 이 작업에서 변경하지 않았다. ID 0은 무효이며 보정에 쓰지 않는다.
→ 실물 마커로는 **Learn을 한 번 해야** 레이아웃이 생긴다. 이후 `Saved/MRBase/MarkerCalib_DA_MarkerProfile_TestCar.json`에 남는다.

---

## 3-2. 마커를 따라가는 메시 만들기

### 예제 레벨로 바로 시험하기

1. `/Game/Map/L_DynamicMarker`를 연다.
2. 실물 박스에 붙인 마커 번호가 300이 아니면, World Outliner에서 `BP_DynamicMarkerBox`를 고르고 Details의 `Marker Id`를 바꾼다. **PIE를 멈춘 상태에서** 바꾼다. PIE 중에 바꾼 번호는 반영되지 않는다.
3. 박스 크기가 30 cm가 아니면 같은 액터의 Scale을 바꾼다. **Scale = 실제 길이(cm) ÷ 100**이다. 예를 들어 30 cm는 0.3, 40 cm는 0.4다. 가로·세로·높이가 다르면 X·Y·Z에 따로 넣는다.
4. VR Preview를 누른다. 마커가 보이면 메시가 박스로 간다.
5. 메시가 박스와 어긋나면 `Marker To Actor`로 맞춘다. 마커가 윗면 가운데에 붙어 있으면, 박스 중심은 마커에서 박스 높이의 절반만큼 안쪽에 있다. 어느 축이 면 바깥인지는 고급 창 Diagnostics → `Marker axes and labels`로 본다.

### 직접 만드는 법

1. Content Browser에서 `/Game/` 아래 원하는 폴더에 Blueprint Class를 만들고, 부모로 **MR Marker Follower**를 고른다(예: `BP_Dynamic`).
2. BP를 열어 루트 아래에 Static Mesh를 붙인다. 실물 박스 치수에 맞춘다(엔진 큐브는 100 cm, 30 cm 박스면 Scale 0.3).
3. Class Defaults(또는 레벨에 놓은 뒤 Details)에서 `Marker Id`에 박스에 붙인 마커 번호를 넣는다. **차량 보정 마커와 다른 번호**를 쓴다.
4. `Tracking Mode`를 고른다. 움직이는 물체는 Dynamic이다.
5. 레벨에 놓는다. 위치는 상관없다. 마커가 보이면 그 자리로 간다.
6. 메시가 실물 박스와 어긋나면 `Marker To Actor`로 맞춘다. 마커가 박스 윗면 가운데에 있다면, 박스 중심은 마커에서 박스 높이의 절반만큼 면 안쪽이다. 어느 축이 면 바깥인지는 마커 축 표시로 확인한다.

값은 `MR → Marker Follower`에 있다. `Follow`를 끄면 현재 위치에서 멈추고, 켜면 다음 마커 이벤트부터 따라간다.
`When Lost` 기본은 Hold(마지막 자리 유지), Hide면 숨겼다가 다시 관측되면 나타난다.
라벨은 `waiting`(아직 관측 안 됨), `lost`(놓침), 런타임이 보고한 `Dynamic`/`Stationary`다. 모드를 읽을 수 없으면 `mode ?`다.
`Marker Id` 0은 동작하지 않는다. 마커 추적이 꺼져 있으면 `V` 또는 컨트롤 창으로 켠다.
키·버튼은 BP의 `Set Follow`/`Set Tracking Mode`에 연결할 수 있으며, `Is Marker Tracked`와 `On Marker Found`/`On Marker Lost`로 색 등을 바꿀 수 있다.
같은 번호의 follower가 둘이면 둘 다 따라가며 마지막 모드 요청이 이긴다. 종료하면 보정 마커는 프로필 모드, 그 밖의 마커는 Stationary로 되돌린다.

이 C++ 부모는 플러그인 코드다. 자식 BP·메시·레벨 배치는 프로젝트의 `/Game/` 데이터로 만들고 `/MRBase/` 공통 애셋은 바꾸지 않는다.
헤드셋 시험은 [체크리스트 §15-4](Headset-Test-Checklist.md#15-4-박스에-붙인-마커를-메시가-잘-따라가는가)로 한다. 로컬 자동화는 실제 추적 지연·떨림을 확인하지 않는다.

---

## 3-3. 기준점으로 맞추기 — 마커 하나를 옮겨 가며 재기

눈으로 맞추는 대신, 실물의 정해진 지점을 마커로 재서 차를 놓는다. 실차에 새 디자인을 덮어 볼 때와 시팅벅에서 쓴다.
맞춰야 할 실물이 없으면(빈 방에서 차만 보기) 필요 없다. `E`로 놓고 §3-1로 저장한다.
**헤드셋에서는 아직 확인하지 않았다(`not-tested`).** 확인 순서는 [체크리스트 §3-1](Headset-Test-Checklist.md#3-1-기준점으로-맞추기-not-tested).

### 준비 (차량마다 한 번)

1. 차량 Blueprint(`/Game/`)를 열고 **MR Align Point**를 3~4개 더한다.
2. 각 점의 Location에 그 지점의 차량 좌표(cm)를 넣는다. 메시 위가 아니어도 된다. `Order`는 재는 순서, `Label`은 창에 보일 이름이다.
3. 시트나 핸들처럼 위치를 바꾸는 부분은 `Check Only`를 켠다. 차를 놓는 데는 쓰지 않고 오차만 보여 준다.
4. 측정용 마커를 평평한 판에 붙인다. 다른 마커가 쓰지 않는 번호여야 한다.
5. 고급 창 Calibration → **Measuring marker**에 그 번호를 넣는다. 이 PC에 저장된다. 0이면 측정이 꺼진다.

| 상황 | 기준점으로 쓸 곳 |
|---|---|
| 이전 모델 실차에 새 디자인 덮기 | 두 차가 공유하는 지점. **실차 지점의 좌표를 새 디자인과 같은 차량 좌표계로** 넣는다. 바뀐 부위는 쓰지 않는다 |
| 의자나 간단한 시팅벅 | 벅의 고정된 프레임. 의자밖에 없으면 의자를 정해 둔 위치에 놓고 잰다. 정렬 뒤 의자를 움직여도 차는 따라가지 않는다 |
| Universal seating buck | 고정 프레임은 정렬용, 시트와 핸들은 `Check Only`. 벅이 그 차 치수대로 세팅됐는지 cm로 보인다 |

Universal buck처럼 차마다 벅 세팅이 바뀌면 차량을 바꿀 때마다 다시 잰다. 그런 차량끼리는 `Alignment Group`을 같게 두지 않는다. 같은 그룹은 정렬 하나를 함께 쓴다.

### 재고 맞추기

헤드셋을 쓴 사람이 마커를 들고, 다른 사람이 컨트롤 창 Calibration → **Align with reference points**를 누른다. 이 항목은 기준점이 있는 차량에서만 보인다.

1. 마커 **중심**을 실물의 지점에 대고 `Measure`를 누른다. 먼저 가만히 보고, `Now move your head sideways`가 나오면 마커는 그대로 두고 머리만 옆으로 옮긴다. 깊이 오차를 줄이려고 두 방향에서 잰다.
2. 정렬용 점을 모두 재면 `Align car to points`가 켜진다. 누르면 차가 옮겨지고 평균 오차와 가장 큰 오차가 나온다.
3. 확인하려면 아무 점이나 다시 `Measure`한다. **재는 것만으로는 차가 움직이지 않는다.** `0.7 cm off. Real point is 0.6 forward`는 실물 지점이 가상 지점보다 차 앞쪽으로 0.6cm 있다는 뜻이다.
4. 평소처럼 저장한다(`Save alignment` 또는 `NumPad Enter`). 다음 실행부터는 고정 마커로 복원하므로 다시 재지 않는다. **고정 마커는 따로 있어야 한다**(§3-1).

- 점끼리의 거리가 차량 치수와 평균 2cm(`Max Calibration Fit Error`) 넘게 다르면 차를 옮기지 않고 가장 크게 어긋난 점을 알려 준다.
- 점은 서로 멀수록 방향이 정확하다. 두 점으로도 되지만 세 점부터 어느 점이 이상한지 가늠할 수 있다.
- 차는 수평으로만 놓는다. 실물이 기울어 있으면 그 기울기는 오차로 남는다.
- 잰 값은 저장하지 않는다. 차량을 바꾸거나, 헤드셋 세션이 다시 시작되거나, 리센터하거나, Pawn 위치·방향이 바뀌면 이전 측정을 버리므로 다시 잰다.

10월에 `main`에서 뺀 "손끝으로 박스 모서리 짚기"와 목적은 같고, 손 추적 대신 마커로 잰다(2026-12-30 사용자 결정).

---

## 3-4. 손으로 미는 가상 문

실물이 없는 부품을 실제 손으로 움직인다. 부품은 공용 플러그인 `XRVehicle`, 손 판정은 `XRHands`가 맡고, `BP_MRPawn`의 `HandInteraction`이 Varjo 손 추적을 여기에 연결한다.
**헤드셋에서는 아직 확인하지 않았다(`not-tested`).** 확인 순서는 [체크리스트 §8-1](Headset-Test-Checklist.md#8-1-손으로-문-밀기-not-tested).

### 예제 레벨로 바로 시험하기

1. `/Game/Map/L_VirtualDoor`를 열고 VR Preview를 누른다.
2. 문이 있을 자리를 보고 `E`를 누른다. 문이 70 cm 앞에 사용자를 향해 선다. 넘버패드로 옮길 수 있다(§3-1). 이 레벨은 위치를 저장하지 않는다.
3. 손바닥으로 문을 민다. 닿은 동안 문이 초록색이 되고, 반대쪽으로 최대 80도까지 돌아간다. 손을 떼면 그 자리에 멈춘다.
4. 닫으려면 문 뒤쪽 면을 민다.

문은 폭 90 cm, 높이 100 cm, 두께 4 cm의 단순한 판이다. 실제 차량 문의 치수가 아니다.

### 직접 만드는 법

1. `/Game/` 아래에 Blueprint를 만들고 부모로 **XRPushPart**를 고른다. `/Game/Examples/BP_VirtualDoor`를 복제해도 된다.
2. 노란 화살표(`Axis`)를 경첩 선에 맞춘다. 문 메시는 `Mover` 아래에 둔다.
3. `ContactBox`를 문 면에 맞춘다. 초록색 화살표가 앞면이다.
4. `Min Value`·`Max Value`에 각도를 넣는다. `Setup → Preview`를 켜면 플레이하지 않고 움직여 볼 수 있다. 잘못된 설정은 `Problems`에 나온다.
5. 차와 함께 움직이게 하려면 차량 Blueprint 안에 Child Actor로 넣거나, 레벨에서 차량 Root 액터 아래에 붙인다.

### 알아둘 것

- **실제 손은 가상 문에서 멈추지 않는다.** 문이 손을 따라 밀려난다. 끝까지 열린 문을 계속 밀어 20 cm(`Break Depth`) 넘게 들어가면 접촉이 풀린다.
- 손 추적이 0.5초 안에, 놓친 자리에서 5 cm 안으로 돌아오면 밀던 것이 이어진다. 아니면 접촉이 풀리고 문은 그 자리에 멈춘다.
- 손이 문 앞이나 뒤에 가려 보이는 방식은 Varjo Base Occlusion이 정한다(§2-1). 문 판정은 가림 설정과 상관없다.
- 손이 닿기 전이나 지나서 반응하면 문이 아니라 손 위치가 어긋난 것이다. `Snap hand to marker`로 맞춘다([체크리스트 §8](Headset-Test-Checklist.md#8-손-추적--h-키)).

---

## 3-5. 실물 문을 따라 열리는 가상 문

실물 문에 마커를 붙이면, 실물을 여닫는 만큼 가상 문이 같은 각도로 열린다. 이전 모델 실차에 새 디자인을 덮어 볼 때나 문이 달린 벅에서 쓴다. 실물 문이 없으면 §3-4를 쓴다.
**헤드셋에서는 아직 확인하지 않았다(`not-tested`).** 확인 순서는 [체크리스트 §15-7](Headset-Test-Checklist.md#15-7-실물-문을-따라-열리는-가상-문-not-tested).

마커에서는 **경첩 둘레의 각도만** 읽는다. 가상 문은 경첩에서 벗어나지 않고, 마커를 비스듬히 붙여도 된다. 후드·테일게이트처럼 경첩으로 도는 것에도 쓸 수 있다.

### 예제 레벨로 바로 시험하기

경첩이 세로인 실물 문이면 된다. 캐비닛 문이나 방문도 좋다.

1. 문의 손잡이 쪽 면에 마커 300을 붙인다. 번호가 다르면 PIE를 멈춘 상태에서 `BP_MarkerDoor`의 `Marker Id`를 바꾼다.
2. `/Game/Map/L_MarkerDoor`를 열고 VR Preview를 누른다.
3. 실물 문을 **닫고** 정면에 서서 `E`를 누른다. 가상 문이 70 cm 앞에 선다. 경첩은 왼쪽이다.
4. 넘버패드로 가상 문의 경첩을 실물 경첩에 맞춘다(§3-1). 이 레벨은 위치를 저장하지 않는다.
5. 마커가 보이는 상태로 고급 창 Calibration → **Set doors closed**의 `Run`을 누른다. `1 of 1 set`이 나오면 된다.
6. 실물 문을 여닫는다.

가상 문은 폭 90 cm, 높이 100 cm의 단순한 판이다. 실물 크기와 달라도 각도는 맞는다. 경첩이 오른쪽인 문이면 레벨에서 `BP_MarkerDoor`를 경첩 자리로 옮기고 Z축으로 180도 돌린다.

### 차량에 넣는 법

1. `/Game/` 아래에 Blueprint를 만들고 부모로 **MR Marker Door**를 고른다. `/Game/Examples/BP_MarkerDoor`를 복제해도 된다.
2. 문 메시를 `Mover` 아래에 **닫힌 자세로** 둔다. 액터 원점이 경첩이고 파란 화살표(Z)가 경첩 축이다. 문 메시가 차체와 나뉘어 있어야 한다.
3. `Marker Id`에 번호를 넣는다. 차량 보정 마커와 다른 번호를 쓴다. 문마다 번호가 달라야 한다.
4. `Min Angle`·`Max Angle`에 열리는 범위를 넣는다. 0이 닫힘이다. 여는 방향은 부호로 정한다.
5. 차량 Blueprint 안에 Child Actor로 넣고 경첩 자리에 놓는다. 이렇게 하면 차량마다 문과 닫힌 기준이 따로 있다. 레벨에서 차량 Root 액터 아래에 붙이면 차량을 바꿔도 같은 문과 같은 기준을 쓴다.
6. 차량 위치를 먼저 맞춘 뒤 실물 문을 모두 닫고 **Set doors closed**를 누른다.

### 알아둘 것

- 마커는 경첩에서 **멀리** 붙인다. 멀수록 각도가 덜 떨린다. 10 cm보다 가까우면 쓰지 않는다.
- 닫힌 기준은 문이 붙은 액터(차량 Blueprint 또는 Root)·문 Blueprint·마커 번호별로 `Saved/MRBase/Tuning.json`에 저장되어 다음 실행에도 쓴다. 마커를 옮겨 붙였거나 차량 위치를 다시 맞춰 문이 조금 열려 보이면 다시 누른다.
- `Set doors closed`가 거절하는 이유는 버튼 옆에 나온다. `not in view`는 마커가 안 보임, `moving`은 문이 움직이는 중, `too close to the hinge`는 경첩에 너무 가까움이다. 거절되면 이전 기준을 그대로 쓴다. 문이 여럿이면 첫 번째 이유만 나온다.
- 마커가 가려지면 문은 마지막 각도에 멈춘다. `When Lost`를 Hide로 바꾸면 숨는다.
- 문에 붙인 마커는 차량 위치를 맞추는 데 쓰이지 않는다. 프로필에 같은 번호가 있어도 제외된다.
- 가상 차량의 경첩이 실물 경첩과 어긋난 만큼 많이 열었을 때 각도도 어긋난다. 차량 정렬이 먼저다.
- 가상 문은 손을 읽지 않는다. 손으로 미는 문(§3-4)과는 다른 Blueprint다.

---

## 3-6. 실물 짐을 가상 트렁크에 싣기

실물 상자나 가방에 마커를 붙여 들고 옮기면 같은 크기의 가상 짐이 따라가고, 가상 트렁크에 닿으면 **빨갛게** 변한다. 짐을 넣고 빼는 동작과 놓을 자리를 볼 때 쓴다.
**헤드셋에서는 아직 확인하지 않았다(`not-tested`).** 확인 순서는 [체크리스트 §15-8](Headset-Test-Checklist.md#15-8-실물-짐을-가상-트렁크에-싣기-not-tested).

### 예제 레벨로 바로 시험하기

준비물은 상자 1~3개, 마커 300·301·302, 높이 70 cm쯤의 테이블이다. **가상 트렁크는 짐을 받쳐 주지 못하므로** 테이블이 트렁크 바닥 역할을 한다. 상자가 하나면 300만 붙인다.

1. 상자를 세워 둔 자세에서 **윗면 가운데**에 마커를 붙인다. 마커의 변을 상자의 변과 나란히 맞춘다.
2. `/Game/Map/L_TrunkLoading`을 연다. `Cargo_300`·`Cargo_301`·`Cargo_302`의 Scale을 실물에 맞춘다. **Scale = 실제 길이(cm) ÷ 100**이고, X는 마커 그림의 위쪽 방향, Y는 옆 방향, Z는 높이다. 마커 번호가 다르면 `Marker Id`를 바꾼다. 둘 다 PIE를 멈춘 상태에서 한다.
3. VR Preview를 누르고, 테이블 앞에 서서 `E`를 누른다. 가상 트렁크가 70 cm 앞에 선다.
4. 넘버패드로 트렁크 바닥을 테이블 윗면에 맞춘다(§3-1). 이 레벨은 위치를 저장하지 않는다.
5. 상자를 들어 트렁크에 넣는다. 벽에 닿으면 짐이 빨개지고 라벨에 닿은 부분의 이름이 나온다(예: `touching SideLeft`).

| 처음 크기 (X × Y × 높이) | |
|---|---|
| 트렁크 안쪽 | 깊이 90 × 폭 100 × 옆벽 높이 45 cm, 바닥 높이 70 cm, 입구 턱 10 cm |
| `Cargo_300` | 40 × 55 × 20 cm |
| `Cargo_301` | 50 × 75 × 30 cm |
| `Cargo_302` | 30 × 40 × 30 cm |

모두 시험용으로 정한 값이고 실제 차량이나 가방의 치수가 아니다.

### 실제 차량과 짐으로 바꾸는 법

1. **차량:** 차량 위치를 맞춘 레벨(`L_Main` 등)에 `/Game/Examples/BP_MarkerCargo`를 놓으면 된다. 차량 Root 아래에 있는 메시는 모두 판정 대상이다. 예제 트렁크는 넣지 않는다.
2. **차량 메시의 Collision이 켜져 있어야 한다**(`Query Only`면 충분). `No Collision`인 메시는 뚫고 지나가도 빨개지지 않는다. 쓰기 전에 짐을 벽에 일부러 넣어 빨개지는지 확인한다.
3. **짐:** `BP_MarkerCargo`를 `/Game/` 아래에 복제하고 `CargoMesh`를 바꾼다. 액터 원점이 마커 자리이므로, 메시의 윗면 가운데가 원점에 오게 둔다. 마커를 다른 면에 붙일 때는 `Marker To Actor`로 맞춘다.
4. 짐마다 마커 번호가 달라야 하고, 차량 보정 마커와도 달라야 한다.

### 알아둘 것

- **빨개지지 않았다고 "들어간다"고 판단하지 않는다.** 마커 오차와 차량 정렬 오차가 그대로 더해진다. 치수는 CAD로 확인한다.
- `Tolerance`(처음 1.5 cm)보다 얕게 닿은 것은 표시하지 않는다. 바닥에 놓인 짐이 마커 떨림만으로 빨개지지 않게 하기 위해서다. 짐의 각 면에서 안쪽으로 잰 값이라, 짐을 기울여 모서리로 닿으면 최대 1.7배(약 2.6 cm)까지 표시되지 않을 수 있다. 바닥에 놓기만 해도 빨개지면 트렁크 높이를 먼저 맞추고, 그래도 그러면 값을 키운다.
- 짐은 메시를 감싸는 **상자**로 판정한다. 둥근 가방은 모서리 쪽에서 실제보다 먼저 닿는다.
- 차량은 단순 충돌이 아니라 실제 면으로 판정한다. 메시의 Collision Complexity가 `Use Simple Collision As Complex`면 단순 충돌을 쓰므로 빈 트렁크에서도 빨개질 수 있다.
- 짐끼리 닿은 것은 표시하지 않는다.
- 짐 메시는 Nanite를 끈다. Nanite 메시에는 빨간색이 그려지지 않는다. 라벨에는 나온다.
- 마커가 가려지면 짐은 마지막 자리에 멈춘다. `When Lost`를 Hide로 바꾸면 숨는다.
- 실물이 가상 트렁크 뒤로 가려 보이는 방식은 다른 레벨과 같다(§2-1).

---

## 3-7. 실제 컵을 가상 컵홀더에 꽂기

실제 컵의 뚜껑에 마커를 붙이면, 가상 컵홀더에 컵 모양의 구멍이 뚫려 **실제 컵이 그대로 보인다**. 컵홀더 안에 들어간 아래쪽은 가상 벽에 가려진다. 짐(§3-6)은 가상 상자를 보여 주고, 컵은 실물을 보여 주는 점이 다르다.
**헤드셋에서는 아직 확인하지 않았다(`not-tested`).** 확인 순서는 [체크리스트 §15-9](Headset-Test-Checklist.md#15-9-실제-컵을-가상-컵홀더에-꽂기-not-tested).

### 예제 레벨로 바로 시험하기

준비물은 컵, 평평한 뚜껑이나 판지, 마커 200(50 mm), 높이 70 cm쯤의 테이블이다. **가상 컵홀더는 컵을 받쳐 주지 못하므로** 테이블이 컵홀더 바닥 역할을 한다.

1. 뚜껑 **한가운데**에 마커를 평평하게 붙인다. 50 mm 마커는 번호가 200~299다. 300번대는 150 mm라 줄여 인쇄하면 위치가 어긋난다. 0.5 m 안에서 보는 것이 좋다.
2. `/Game/Map/L_CupHolder`를 연다. `Cup_200`의 Scale을 실물에 맞춘다. **Scale = 실제 길이(cm) ÷ 100**이고, X와 Y는 컵 지름, Z는 마커 면까지의 높이다. 처음 값은 지름 8 cm, 높이 12 cm다. 마커 번호가 다르면 `Marker Id`를 바꾼다. 둘 다 PIE를 멈춘 상태에서 한다.
3. VR Preview를 누르고, 테이블 앞에서 `E`를 누른다. 컵홀더가 70 cm 앞에 선다.
4. 넘버패드로 컵홀더 **구멍 바닥**을 테이블 윗면에 맞춘다(§3-1). 이 레벨은 위치를 저장하지 않는다.
5. MR을 켠 상태에서 **`N`(마스킹)을 켠다.** 켜지 않으면 컵이 컵홀더 뒤에 가려 보이지 않는다.
6. 컵을 들어 구멍에 넣는다.

컵홀더는 폭 28 × 깊이 16 cm 상자에 지름 9 cm, 깊이 7 cm 구멍 두 개를 뚫은 것이다. 시험용으로 정한 값이고 실제 차량의 치수가 아니다.

### 실제 차량에서 쓰는 법

1. 차량 위치를 맞춘 레벨에 `/Game/Examples/BP_MarkerCup`을 놓는다. 예제 컵홀더는 넣지 않는다. 차량 메시의 컵홀더가 실제로 파여 있어야 한다.
2. 모양이 다른 컵은 `BP_MarkerCup`을 `/Game/` 아래에 복제하고 `CupMask`의 메시를 바꾼다. 액터 원점이 마커 자리다. 컵 메시에는 마스크 설정이 들어 있으므로 컴포넌트를 지우지 말고 메시만 바꾼다.
3. 이 Blueprint에 `MR Scene Object`를 붙이지 않는다. 마커 번호 라벨까지 마스크가 되어 사라진다.

### 알아둘 것

- **컵을 움직이는 동안에는 구멍이 조금 늦게 따라온다.** 컵 가장자리가 가상 화면에 잘려 보일 수 있다. 놓고 나면 맞는다. 거슬리면 Scale을 5~10% 키운다.
- **손은 보이지 않는다.** 구멍은 컵 모양뿐이라, 컵홀더 앞에 온 손은 가상 화면에 덮인다. 손은 Varjo Base Occlusion으로 본다(§2-1).
- 손으로 뚜껑을 덮으면 마커를 놓친다. 컵 옆을 잡는다. 놓치면 구멍은 마지막 자리에 멈춘다.
- **컵이 들어가는지, 틈이 몇 mm인지는 이것으로 판단하지 않는다.** 마커 오차가 구멍의 여유보다 클 수 있다. 치수는 CAD로 확인한다.
- 닿았는지는 알려 주지 않는다. 접촉 표시가 필요하면 §3-6의 `BP_MarkerCargo`에 컵 메시를 넣는다. 이때는 실제 컵 대신 가상 컵이 보인다.

---

## 3-8. 세션 기록

한 사람이 차량을 평가하는 동안의 머리·시선·손·차량 위치, 정렬 오차, 과제별 시간·평점·의견을 파일로 남긴다. 헤드셋 시험 전이다(`not-tested`).

### 쓰는 법

1. 기준점으로 맞춘다([§3-3](#3-3-기준점으로-맞추기--마커-하나를-옮겨-가며-재기)). 시트·핸들처럼 확인만 할 점도 잰다. 이때 잰 오차가 세션마다 같이 저장된다.
2. **Advanced settings → Diagnostics → Session recording**에서 `Participant number`를 바꾼다. 이름은 넣지 않는다. 번호는 앱을 껐다 켜면 1로 돌아간다.
3. `Start recording`의 `Run`을 누른다. `Recording` 줄에 `P012 · 1:05 · gaze 96% · hands L 80% R 91%`처럼 나온다. **gaze나 hands가 0%면 바로 멈추고 원인을 찾는다**([§9](#9-증상--원인)).
4. 바로 아래 **Tasks and ratings**에서 과제를 진행한다.
5. 끝나면 `Stop recording`. 그냥 앱을 닫아도 저장된다.

### 과제·평점·의견

진행자가 데스크톱 창에서 누른다. 헤드셋을 쓴 참가자는 말로 답한다.

1. `Task`에서 과제를 고른다. 아래 줄은 모두 고른 과제의 것이다.
2. 참가자가 시작할 때 `Start task`, 끝날 때 `End task`. 진행 중에는 다른 과제를 고를 수 없다.
3. 얼마나 쉬웠는지 묻고 1~7을 누른다(1 매우 어려움, 7 매우 쉬움). 과제를 끝내야 누를 수 있다. 잘못 눌렀으면 다른 숫자를 누른다.
4. `Comment`에 참가자가 한 말을 적고 `Save`나 Enter. 과제 도중에도 적을 수 있다. 이름은 적지 않는다.
5. `Progress` 줄에 `not rated`가 남아 있지 않은지 보고 다음 과제로 간다.

- 같은 과제를 다시 시작하면 두 번째 시도(`attempt 2`)로 남는다. 앞의 기록은 지워지지 않는다.
- `Save`를 누르지 않은 의견도 다른 과제를 고르거나, 과제를 시작하거나, 기록을 끝낼 때 저장된다.
- 과제 도중에 기록을 끝내면 과제도 같이 끝나고 `reason=stop`으로 남는다.

과제 이름은 `Config/DefaultGame.ini`에 적고 앱을 다시 켠다. 적지 않으면 `Task 1`~`Task 5`다. 프로그램 전용 이름은 그 프로젝트 브랜치에만 둔다. **평가를 시작한 뒤에는 이름을 바꾸지 않는다.** 파일에서 다른 과제가 된다.

```ini
[/Script/GMTCK_MR.MRSessionRecorder]
+Tasks="Reach the cup holder"
+Tasks="Open the door"
```

결과는 프로젝트의 `Saved/XRRecord/P012_날짜-시각/`에 세션마다 새 폴더로 생긴다. Git에는 올라가지 않는다.

### 파일

| 파일 | 내용 |
|---|---|
| `session.json` | 참가자 번호, 시작 시각(UTC), 레벨, 헤드셋과 런타임 버전, 시선 추적기 유무. 끝나면 길이, 프레임 수, 추적된 비율(`tracked_share`). `complete`가 `false`면 앱이 비정상 종료한 세션이다 |
| `frames.csv` | 프레임마다 한 줄. 머리 위치·방향, 시선 시작점·방향, 양손의 손바닥·손목·엄지 끝·검지 끝, 차량 원점 |
| `events.csv` | 가끔 생기는 일. 아래 표 |

| `type` | `name` / `value` / `x,y,z` |
|---|---|
| `task_start` | 과제 이름 / 몇 번째 시도 |
| `task_end` | 과제 이름 / 걸린 시간(초). `note`의 `reason=stop`은 기록이 끝나서 같이 끝난 것이다 |
| `rating` | 과제 이름 / 평점. 같은 `attempt`에 여러 줄이면 **마지막 줄이 유효하다** |
| `comment` | 과제 이름 / 몇 번째 시도(0이면 시작 전). 의견은 `note`에 있다 |
| `align_point` | 맞추는 데 쓴 기준점 / 오차(cm) / 차량 기준 앞·오른쪽·위(cm) |
| `align_check` | 확인만 하는 점. 나머지는 위와 같다. **정렬이 얼마나 맞았는지는 이 값으로 말한다** |
| `marker_fit` | 마지막으로 마커에 맞췄을 때, 보인 마커들과 저장된 배치의 차이(cm). 지금 차 위치의 오차가 아니다 |
| `marker_found`, `marker_lost` | 마커 번호 |
| `vehicle`, `mode`, `level` | 차량 프로파일 이름, `MR`/`VR`, 레벨 이름 |
| `recenter` | 추적 원점이 바뀌었거나 헤드셋 세션이 새로 시작됨. 앞뒤의 월드 좌표를 그대로 비교하면 안 된다 |

정렬 오차 줄에서 `note`의 `reason`은 언제의 값인지다. `start`·`stop`은 기록의 시작과 끝(레벨을 옮길 때도 `stop`), `measured`는 점을 잰 직후, `aligned`는 차를 맞춘 직후다. `spread_cm`은 잴 때 마커가 흔들린 정도다.

### 보고서

`Scripts/SessionReport.bat`을 더블클릭하면 `Saved/XRRecord`의 기록을 모두 모아 `Saved/XRRecord/report.html` 하나로 만들고 브라우저로 연다. 다른 PC의 기록은 폴더째 `Saved/XRRecord` 안에 복사하거나, 기록이 든 폴더를 `.bat` 위에 끌어다 놓는다. 다시 실행하면 보고서만 새로 쓰고 기록은 고치지 않는다. 따로 설치할 것은 없다(Unreal에 든 Python을 쓰고, 없으면 PC의 Python을 쓴다).

| 칸 | 내용 |
|---|---|
| **Check before using** | 쓰기 전에 볼 것. 평점이 없는 과제, 하지 않은 과제, 재지 않은 정렬 오차, 과제 중에 달라진 정렬·모드·차량, 비정상 종료, 한 번호로 된 기록 여러 개 |
| **Time**, **Ease** | 과제별 사람 수(N), 시간과 평점의 중앙값, 사람마다의 값 |
| **Comments** | 과제별 의견과 그때의 평점 |
| **Alignment error** | 확인만 하는 점(`align_check`)의 오차. 기록과 차량마다 마지막 값 하나(MR과 VR은 나누지 않음) |
| **Recordings** | 기록마다의 길이와 추적 비율, 모든 시도 |

- **한 사람은 과제마다 한 번만 센다.** `End task`로 끝낸 마지막 시도를 쓴다. 도중에 기록이 끝난 시도(`reason=stop`)는 시간으로 쓰지 않는다. 쓴 것과 쓰지 않은 것은 `Every attempt`에 있다.
- MR과 VR, 헤드셋, 차량이 다르면 줄을 나눈다. 같은 사람들이 둘 다 했는지는 보고서가 맞춰 주지 않는다. N이 다르면 중앙값끼리 바로 비교하지 않는다.
- 참가자 번호를 바꾸지 않아 다른 사람이 같은 번호가 됐으면 `session.json`의 `participant`를 고치고 다시 만든다.
- 빠진 값은 채우지 않는다. 시선과 손의 움직임(`frames.csv`)은 아직 분석하지 않는다.
- 의견이 그대로 들어간다. 다른 사람에게 보내기 전에 이름이 없는지 본다.

### 알아둘 것

- 좌표는 cm, 각도는 도이고 언리얼 월드 기준이다. 차량 기준으로 바꾸려면 같은 줄의 `car_*`를 쓴다.
- `events.csv`는 UTF-8이다. 엑셀에서 더블클릭으로 열면 한글 의견이 깨질 수 있다. 엑셀의 데이터 > 텍스트/CSV에서 가져오기에서 UTF-8을 고른다.
- 추적하지 못한 값은 **빈칸**이고 `*_ok`가 0이다. 0으로 바꿔 읽지 않는다.
- 재지 않은 기준점은 줄이 없다. 잰 뒤에 원점이 바뀐 점도 그 뒤로는 쓰지 않는다. 오차가 아닌 값이 되기 때문이다.
- `align_point`의 오차는 맞추고 나면 당연히 작다. 그 점에 맞췄기 때문이다.
- `start`와 `stop`의 오차는 차를 옮겼을 때만 달라진다. 추적이 서서히 틀어진 것까지 알려면 끝내기 전에 기준점을 다시 잰다.
- 시선은 두 눈을 합친 방향 하나이고 화면 프레임 속도로 저장된다. 동공 크기나 눈별 값은 Varjo Base의 시선 로그로 따로 남긴다([Varjo-Capabilities §8](Varjo-Capabilities.md)). `unix_ms`로 두 기록을 맞춘다.
- 저장 기능은 플러그인 `XRRecord`에 있고 VR 프로젝트에서도 같은 형식으로 쓸 수 있다. 손·차량·정렬 오차를 넘기는 코드는 `Source/GMTCK_MR/MRSessionRecorder.cpp`다. Blueprint에서 `XR Record`의 `Start Task`, `End Task`, `Rate Task`, `Add Comment`로 같은 줄을 남기고, 그 밖의 줄은 `Add Event`로 더한다.

---

## 4. 차량 추가 / 교체

### 차량 프로파일 (`UMRVehicleProfile`)

`/Game/Vehicle/[프로그램]/DA_Vehicle_XXX`

| 필드 | 의미 |
|---|---|
| **Display Name** | 패널에 표시될 이름 |
| **Vehicle Actor** | 차량 지오메트리를 담은 Actor 클래스(BP) |
| **Marker Profile** | 이 차의 캘리브 설정. **차를 바꾸면 마커 설정도 따라온다** |
| **Vehicle Root Offset** | 모델 피벗이 마커 오프셋 기준과 어긋날 때 보정 |
| **Ergonomics** | 선택적으로 추가한 Ergonomics 컴포넌트의 퍼센타일 착좌 데이터 |

### 차량 목록 (`UMRVehicleCatalog`)

`Vehicles` 배열에 프로파일들을 넣으면 차량 순환이 동작한다.
**카탈로그를 지정하지 않으면 차량 순환만 조용히 무시된다**.

### 배선

`VehicleRoot` 액터 → `Loader` 컴포넌트 → `Profile`(시작 차량) / `Catalog`(순환 목록)

⚠️ **차량 액터는 반드시 `VehicleRoot` 아래로 스폰된다.** 직접 레벨에 배치하지 말 것 —
캘리브레이션은 `VehicleRoot`의 앵커를 움직이고, 차량은 그 자식이라 따라온다.
**차를 바꿔도 재캘리브가 필요 없는 이유가 이 구조다.**

---

## 5. 배경과 마스크 오브젝트

액터에 **`MR Scene Object` 컴포넌트**를 붙이고 Role만 고르면 된다. 중앙 목록은 없다 —
**역할이 없는 액터는 항상 보인다.**

| Role | 동작 | 쓰는 곳 |
|---|---|---|
| **VR Only** | VR 배경을 끄면 **화면에서만** 빠진다(조명·반사·스카이라이트에는 남음) | 하늘, 바닥, 벽, 안개, 구름 — **MR에서 실제 세계를 가리는 모든 것** |
| **Mask Mesh** | CustomDepth에만 그려진다(평소 안 보임). 마스킹을 켜면 그 모양대로 패스스루가 뚫린다 | 실물 스티어링 휠·시트 자리에 놓는 프록시 |

⚠️ **새 레벨을 만들면 배경 오브젝트에 VROnly를 붙이는 것을 잊기 쉽다.** 안 붙이면 MR을 켜도
가상 하늘이 남아 "MR이 안 된다"처럼 보인다. `L_Main`에는 SkyAtmosphere / HeightFog /
VolumetricCloud / SkySphere / Floor에 붙어 있다.

**Mask Mesh는 코드가 렌더 플래그 7개를 강제한다**(CustomDepth on, Main·Depth·Shadow·Reflection·
Sky·RayTracing·Decal off). 수동 설정 불필요.

### L_Main 조명 (2026-09-15 조정)

실시간 조명은 그대로 두고, 흰 clay·차 표면의 형태가 보이게 맞췄다(Varjo 예제 맵은 구운 조명이다). 새 레벨도 이 값에서 출발한다.

| 항목 | 값 | 이유 |
|---|---|---|
| 태양 (Directional Light) | **2.5 lux**, pitch −40 / yaw 40 | 6 lux에서는 흰 면이 포화됐고, 보는 사람 뒤에서 비추면 두 면이 같은 밝기라 형태가 사라졌다 |
| Sky Light | 실시간 캡처, **아래 반구 검정**, 강도 **1.5** | 바닥 반사로 그림자 면이 뜨지 않게, 대신 전체 채움을 조금 올림 |
| 반사 캡처 | 차 주변 Sphere Reflection Capture(반경 15m), 빌드 데이터 `L_Main_BuiltData` | 반사 캡처가 없었다 |

PIE 흰 큐브(노출 0): 밝은 면 228 / 그림자 면 108. VR 배경을 숨겨도(MR) 같은 값이다.

---

## 6. 착좌 위치 (Human Factors)

`UMRErgonomicsProfile`의 `Positions[]`: `{Name, Eye Point, bHasHipPoint, Hip Point}`
Eye Point는 **차량 로컬 좌표**다(차와 함께 움직인다).

**조작**: `VarjoInput → Cycle Manikin Action`에 Axis1D IA를 지정하면 스틱 flick으로 순환한다
(차량 순환과 같은 히스테리시스).

컨트롤 창 **Ergonomics 컴포넌트의 RequestErgonomicsStep**으로도 순환한다(2026-09-15부터. 예전 WBP 패널에는 이 행이 없었다).

⚠️ **차량 프로파일에 ergonomics 애셋이 연결돼 있어야 동작한다.** 안 걸려 있으면
`ResolveProfile()`이 null을 반환해 눌러도 조용히 아무 일도 일어나지 않는다.

동작이 모드에 따라 **정반대**다:
- **VR**: 세계가 가상이므로 **내 시점을 옮긴다**
- **MR**: 실제 몸은 못 옮기므로 **차를 옮긴다**
- **MR + MarkerAnchor**: **아무것도 안 옮긴다.** eye point가 이미 물리적으로 실재하므로
  (실물 시트) 차를 옮기면 캘리브레이션과 싸운다. 로그에 이유가 찍힌다

⚠️ Hip Point는 저장만 하고 아직 이동에 쓰지 않는다. VehicleRoot에는 Ergonomics가 기본으로 없으므로 필요한 차량에 명시적으로 추가한다.

---

## 7. 컨트롤 패널 조정

### MR Control과 Advanced settings

기본 창 **MR Control**(480×820)은 MR/VR, 헤드셋과 정렬 상태를 항상 위에 표시한다. 탭은 **Calibration / Vehicle**이다. 내용이 길면 탭 안만 스크롤한다. 두 창 모두 크기를 바꿀 수 있다.

앱은 기본적으로 MR을 요청하고, OpenXR 세션이 실행되면 **MR → 깊이 테스트 → 깊이 범위 → (깊이 테스트가 켜졌을 때만) 실세계 깊이 추정** 순서로 적용한다. 깊이 테스트는 기본으로 꺼져 있으므로 실세계 깊이 추정도 적용하지 않는다. 저장된 `Depth.Test: 1`이 있으면 그 값이 우선한다. 손 가림은 Varjo Base Pro 4.16 이상의 **Occlusion → Hands**로 한다. 앱 깊이 테스트와 함께 켜지 않는다. 세션 전에는 Varjo 런타임을 호출하지 않는다. 20초 동안은 시작 대기, 이후에는 `Headset not running`이다. 늦게 세션이 시작돼도 요청을 적용한다. `Advanced settings… → MR → Start in MR`을 끄면 다음 실행은 VR로 시작한다.

**Calibration**의 Markers는 프로필의 필요 마커와 관측 여부다. 저장 없이 처음 맞췄거나 조정한 상태에서 모든 마커가 보이면 **Save alignment**를 한 번 누른다. 새 표본을 평균내 자동 저장한다. Enter도 같은 저장 요청이다. 저장 중 마커가 빠지면 취소하고 다시 요청해야 한다. 파일 교체 성공 뒤에만 저장 완료다. 표본 수·시간 제한은 §3-1과 같다.

**Fine-adjust position**은 이동 간격 0.1 / 1 / 5 cm와 Away / Toward / Left / Right / Up / Down / Turn 버튼을 제공한다. 넘버패드와 같은 조정 경로이며 `Change since last save`는 저장·Discard changes·Recalibrate 뒤의 누적 조정량(cm, °)이다. **Discard changes**는 임시 조정만 버린다. **Recalibrate**는 마커를 다시 읽는다.

**처음 목업을 맞출 때**:
1. 차량 Data Asset에서 `Has Driver Eye Reference`를 켜고, 원본 차량 액터 로컬 좌표로 눈 위치와 정면(+X)을 넣는다. `VehicleRootOffset`은 별도로 유지한다.
2. `/Game/`의 Marker Profile에 고정 보정 마커 ID와 `Calibration` 역할을 설정한다. Marker Follower가 쓰는 ID는 제외한다.
3. 운전자석에 자연스럽게 앉아 정면을 보고 **First-time setup for a new rig → Align to my eyes**를 누른다. 3초 뒤 유효한 HMD 위치·yaw로 한 번 배치한다. 다시 누르면 취소한다.
4. 실물과 비교해 미세조정하고 모든 마커가 보이는 동안 **Save alignment**를 한 번 누른다.

다음 실행에는 모든 필요 마커의 정착 평균 뒤 자동 복원한다. 원점이 유지됐으면 저장 월드 포즈, 움직였거나 구 파일이면 마커로 재계산한다. 이미 완료한 정렬은 가림·재관측으로 움직이지 않는다. 실물 마커·모델 오프셋·좌석이 달라지면 다시 맞춰 저장한다.

**Vehicle**은 Loader 카탈로그의 실제 차량을 선택한다. `Alignment group`은 그룹이 있는 경우만 보인다. 같은 목업의 차량은 같은 그룹과 같은 마커 구성을 쓰고 모델 원점 차이는 `VehicleRootOffset`으로 맞춘다. 그룹 이름을 바꾼 뒤에는 차량을 다시 로드한다. 그룹 저장은 `Saved/MRBase/AlignmentGroup_*.json`, 그룹이 `None`이면 차량별 `MarkerCalib_*.json`이다. 다른 마커 구성은 그룹 저장을 적용·덮어쓰지 않는다.

**Advanced settings…**는 별도 창(560×760)을 연다. 다시 누르면 기존 창이 앞으로 온다. X로 숨긴 뒤 다시 열면 같은 위치·탭이며, 기본 창을 닫거나 PIE를 끝내면 둘 다 닫힌다. 에디터 `MR Settings` 버튼도 이 창을 연다. `MR Control` 버튼과 콘솔 `MR.Tuning`은 기본 창을 연다.

| 고급 탭 | 내용 |
|---|---|
| MR | 시작 모드, 깊이·범위, MR 가상 노출, Render from, Scene masks |
| VR | VR 가상 노출, Virtual background |
| Calibration | 관측 수치, 마커 평균·원점 허용 오차, 조정 방향·회전 중심, 레이아웃 학습·공용 저장 삭제 |
| Diagnostics | 손·마커 오버레이, 손 정렬, 모니터 카메라, 마커 추적·Dynamic·로그 |

행의 문구·도움말은 창에 보인다. MR/VR 행은 **그 모드에서 적용할 값**이며 다른 모드에서도 바꿀 수 있다. MR의 깊이 값과 VR의 배경 값은 모드 전환으로 바뀌지 않는다. `B`는 VR에서는 배경 설정을 바꾸고, MR에서는 실제 배경만 임시로 토글한다. 마커 추적을 끄면 자동 시작도 하지 않는다.

아래 변경 수, 탭의 `●`, 행의 `Changed · default …`는 **고급 창에 행이 있는 설정 중 Default와 다른 값**이다. 저장 여부와 무관하다. H 키로 켠 손 표시나 세션용 Dynamic도 센다. 탭의 `Reset … to defaults`는 그 탭 설정만 되돌린다. Snap으로 저장하는 손 보정 결과는 창에 행이 없으므로 세지도 초기화하지도 않는다.

영속화 대상은 조작을 마칠 때 `Saved/MRBase/Tuning.json`에 저장한다. 깊이 테스트·실세계 깊이 추정은 저장된다. 마커 추적·Dynamic·오버레이·배경은 세션 설정이다. `Calibration → Delete saved alignment for <group>`은 **Delete → Click again to delete**를 5초 안에 눌러야 삭제된다. 손 보정은 `Diagnostics → Snap hand to marker`를 다시 실행한다.

헤드셋·패키지 검증은 별도다. 이 PC의 합성 Slate 미리보기는 실제 패스스루·마커·손 추적 검증이 아니다. 게임 단축키는 게임 화면에 포커스를 둔다. 기본 창에 포커스가 있어도 Enter는 저장 요청이다.

### MR/VR 노출 프리셋

**MR - Real environment**는 실제 방, **VR - Virtual environment**는 가상 장면이다.
헤드셋 세션이 없으면 하드웨어 설정은 사용할 수 없으며, MR 전용 깊이·마스킹 설정은 VR에서 비활성화된다.
렌더러는 같은 구성을 유지한다. 실제 foveated rendering은 남아 있고 디버그 오버레이만 제거했다.

`MR virtual exposure`와 `VR virtual exposure`는 각각 저장한다. 패스스루 카메라 밝기가 아니라
unbound Post Process Volume의 가상 장면 노출(EV)이다. 카메라 노출은 Varjo Base에서 정한다.
저장값도 사용자 조작도 없는 모드는 레벨의 원래 override 여부와 bias를 유지한다.
한 모드만 조정했다면 다른 모드로 전환할 때 레벨 기준값으로 돌아간다.
기존 `Tuning.json`의 `Display.Exposure`만 있고 새 두 키가 모두 없으면 그 값을 MR·VR 양쪽 초기 프리셋으로 쓴다.

디자인 옵션은 `project/pqdq-usb-access` 브랜치에 있다.

### 마이그레이션과 범위

VehicleRoot는 VehicleAnchor + Placement + Loader를 중심으로 쓴다. VehicleAnchor는 캘리브레이션만 움직인다.
턴테이블·트림/CMF·손목 클릭·핀치 잡기·박스 맞추기·플러그 끝 추정·시선 점·foveation 디버그 표시는 제거했다.
마커 진단·level-fit·실제 생성 손 접촉은 남아 있다. Ergonomics는 필요할 때 명시적으로 추가하는 선택 API다.

번들 입력/Pawn/Root 이관은 `Scripts/MigrateDesignReviewAssets.py`, 읽기 검증은 `Scripts/VerifyDesignReviewAssets.py`다.
프로그램별 Blueprint에 옛 컴포넌트·입력·함수 호출이 남았다면 제거 후 컴파일한다.
옛 트림 설정이 조립체로 자동 변환되거나 실제 CAD 차량이 자동 분해되지는 않는다.
조립체 Construction/BeginPlay가 외부 액터·파일·전역 상태를 바꾸면 실패한 교체가 그 부작용까지 되돌릴 수 없다.
실물 케이블 깊이·주관적 피드백·설계 우열은 현장에서 확인한다. 템플릿의 손 접촉은 삽입 성공이 아니다.

**프로젝트 브랜치에서 항목 추가하기** — 창은 기능을 모르고, 기능이 스스로 등록한다. 템플릿을 고칠 필요가 없다.

```cpp
// BeginPlay
FMRTunable T;
T.Id = "Hands.RadiusScale";            // Tuning.json 키 — 바꾸면 저장값을 잃는다
T.Category = INVTEXT("Virtual hands");
T.Label = INVTEXT("Finger thickness");
T.Kind = EMRTunableKind::Float;      // Bool / Float / Choice / Stepper / Action / Readout
T.Min = 0.5f; T.Max = 2.0f; T.Delta = 0.05f; T.Default = 1.0f; T.bPersist = true;
T.Get = [this] { return RadiusScale; };
T.Set = [this](float V) { RadiusScale = V; };
T.Owner = this;
GetWorld()->GetGameInstance()->GetSubsystem<UMRTuningSubsystem>()->Register(MoveTemp(T));

// EndPlay
Tuning->UnregisterOwner(this);
```

BP·Python에서는 `Set Tunable Value` / `Get Tunable Value` / `Invoke Tunable` / `Get Tunable Text`로 같은 항목을 다룬다.

### Varjo 예제에서 가져온 기능 (2026-09-15)

Varjo 예제 맵(`/Game/VRTemplate/Maps/VRTemplateMap`)에 있고 MRBase에 없던 것들이다. 코드는 전부 MRBase 플러그인에 있고,
애셋은 `/MRBase/`에만 있다(`/Game/` 참조 없음). **헤드셋 실측 전이다** — PIE에는 헤드셋이 없어 실제 foveation·손 추적·
모니터 스펙테이터 화면 자체는 확인하지 못했다. 확인 순서는 `Headset-Test-Checklist.md` §8·§11·§14.

| 기능 | 켜는 법 | 보여 주는 것 |
|---|---|---|
| **View Offset 부드러운 전환** | `K`, 컨트롤 창 `Render from` | 눈 ↔ 카메라 위치를 0.5초에 걸쳐 옮긴다. 한 번에 바꾸면 가상 장면 전체가 툭 튄다 |
| **마커 라벨** | 고급 창 Diagnostics → `Marker axes and labels`, 또는 `MR.DebugMarkers 1` | 마커마다 `ID 12  Stationary` 글자(놓치면 빨강 `LOST`)와 반투명 판. 레벨 안 물체라 **헤드셋에서도** 마커 위에 보인다 |
| **모니터 화면** | 고급 창 Diagnostics의 Monitor | 헤드셋 미러 대신 ① 착용자 시점을 흔들림 줄이고 수평 유지 ② 차 주위를 천천히 도는 화면 |

**View Offset 전환** — `K`와 컨트롤 창 버튼은 전환, 튜닝 창 `View offset` 숫자는 즉시 바뀐다. 전환 시간은 튜닝 창
`View offset glide`(기본 0.5초, 0 = 즉시, 저장됨). 도중에 런타임이 값을 받지 않으면 그 자리에서 멈추고 로그에
`View offset glide stopped at`이 찍힌다 — 헤드셋이 없는 PIE에서는 항상 이렇게 멈춘다.

**마커 라벨** — 모드는 플러그인이 **지금** 그 마커에 걸고 있는 값이다. 캘리브레이션 마커는 처음 보일 때 마커 프로파일
항목의 `Tracking Mode`가 걸리므로, 라벨이 그 값과 다르면 설정이 안 먹은 것이다. 헤드셋이 보고한 적 없는 마커는 `mode ?`로 나온다.
(움직이는 실물에 메시를 겹칠 때는 §3-2의 **MR Marker Follower**를 쓴다. 프로필의 DynamicObject 역할만 지정해서는 메시가 따라가지 않는다.)
예전 화면 글자(`DrawDebugString`)는 라벨로 바꿨다.

**모니터 화면** — 두 번째 카메라가 장면을 한 번 더 그리므로(성능 비용) 기본은 꺼짐(`Headset mirror`)이다. 고른 값은 PC별로
저장된다. 해상도는 `BP_MRPawn → Spectator → Resolution`(기본 1920×1080).
⚠️ **MR에서는 이 화면에 실제 방이 나오지 않는다.** 패스스루 영상은 헤드셋 런타임 안에서 합성되어 엔진에 오지 않는다.
헤드셋이 없으면(PIE) 띄울 스펙테이터 화면이 없어 텍스처에만 그린다(튜닝 창 `Monitor picture`가 알려 준다).

---

## 8. 새 프로그램용으로 세팅하기

이 템플릿은 **프로그램마다 복제해서** 쓴다. 복제 후 바꿀 것은 전부 `/Game/` 안이다.

1. `/Game/Vehicle/[프로그램]/` 폴더 생성
2. **마커 프로파일** 생성 → 실물 마커 ID와 실측 오프셋 입력 (§3)
3. **차량 프로파일** 생성 → 차량 BP, 마커 프로파일 (§4)
4. 여러 대면 **카탈로그** 생성
5. `AMRVehicleRoot`의 **BP 서브클래스**를 만들어 레벨에 배치 → `Loader`에 프로파일·카탈로그 지정
6. 레벨의 배경 오브젝트에 **VROnly** 부착 (§5)
7. 실물을 가릴 자리에 **Mask Mesh** 배치 (§5)

**`/MRBase/` 안은 건드리지 않는다.** 거기를 고치면 모든 프로그램에 영향이 간다.

---

## 9. 증상 → 원인

| 증상 | 먼저 볼 것 |
|---|---|
| 차량 순환이 안 된다 | `Loader → Catalog` 미지정 |
| 차량이 아예 안 나온다 | `Loader → Profile`이 비었거나, 프로파일의 `Vehicle Actor`가 비었다. 로그에 경고가 찍힌다 |
| **Depth Test를 켜면 가상 물체가 심하게 깜빡인다** | **Depth Range가 꺼져 있다 → `Y`로 켜고 방향키로 좁힌다 (§2-1)** |
| **MR을 켜도 패스스루가 안 뜨고 검정 화면이다** | 알파가 0이어야 실세계가 보인다. PPV의 `PP_MR`이 마스크 바깥까지 불투명하게 칠하고 있는지 의심 — PPV blendables에서 `PP_MR`을 빼고 재현되는지 본다 |
| 마커를 인식해도 차가 안 움직인다 | 마커 ID가 프로파일에 없다 / Role이 `Calibration`이 아니다 / 이미 freeze됐다(`R`로 재캘리브) |
| **로그에 `contains id 0` 경고** | 프로파일이 ID 0으로 authoring돼 있다. 0은 Varjo가 무효값으로 거부한다 — 실물에 인쇄된 번호를 넣는다 (§3) |
| 착좌 순환이 반응 없다 | Settings의 Authored eye position `[-][+]`을 쓰거나 `Cycle Manikin Action`에 IA를 지정한다. 차량 프로파일에 ergonomics 애셋이 있어야 한다 (§6) |
| `Align with reference points`가 안 보인다 | 불러온 차량 Blueprint에 MR Align Point가 없다 (§3-3) |
| `Measure`를 눌러도 값이 안 나온다 | 창 아래 줄에 이유가 나온다. 마커 번호 미설정, 다른 용도와 겹치는 번호, 추적 꺼짐, 마커가 안 보임 (§3-3) |
| 차가 마커에서 어긋난 곳에 놓인다 | `Local Offset`이 틀렸다 (§3) |
| MR을 켜도 실제 세계가 안 보인다 | 배경 오브젝트에 VROnly가 없다 → `B`로 확인 |
| 패널의 Mixed Reality가 안 켜진다 | CVar를 못 찾은 것. 로그에 `LogMRBase: Warning: Mixed reality toggle ignored` |
| 손이 허공에 얼어붙어 있다 | 그럴 수 없다 — 추적이 끊기면 그리지 않는다. 보인다면 실제로 추적 중이다 |
| `H`를 눌러도 손이 안 나온다 | 로그 `LogMRHands: Hand tracker present: NO`면 `OpenXRHandTracking` 플러그인. `present: yes`인데 `hand data received: left no, right no`이고 5초 뒤 `No hand data from the OpenXR runtime` 경고가 뜨면 **앱이 아니라 런타임이 손을 한 번도 보내지 않은 것**이다 → Varjo Base > Settings > System > Experimental > Hand tracking(Varjo / Ultraleap, Ultraleap이면 추적 서비스도)을 확인하고 플레이를 다시 시작한다 |
| 세션 기록에서 gaze가 0%다 | Varjo Base에서 eye tracking을 허용했는지, 시선 보정을 했는지 본다. 끝난 세션의 `session.json`에서 `eye_tracker`가 `false`면 앱이 추적기를 못 찾은 것이다 (§3-8) |
| 손으로 밀어도 가상 문이 안 움직인다 | `H`로 손이 잡히는지 먼저 본다. 잡히면 문의 `Locked`와 `Setup → Problems`, Pawn이 `BP_MRPawn`인지 본다 (§3-4) |
| 실물 문을 열어도 가상 문이 안 열린다 | 문 위 라벨을 본다. `waiting`·`lost`면 마커가 안 보이는 것, `closed position not set`이면 문을 닫고 고급 창 Calibration의 `Set doors closed`를 누른다 (§3-5) |
| 짐이 차에 들어갔는데 빨개지지 않는다 | 차량 메시의 Collision이 `No Collision`인지, 메시가 차량 Root 아래에 있는지 본다. 라벨에 `touching`이 나오는데 색만 안 변하면 짐의 `Contact Overlay`가 비었거나 짐 메시가 Nanite다 (§3-6) |
| 짐이 계속 빨갛다 | 라벨의 `touching` 뒤 이름이 닿은 메시다. 바닥이면 트렁크 높이를 맞추거나 `Tolerance`를 키운다 (§3-6) |
| 실제 컵이 안 보이고 컵홀더만 보인다 | `N`(마스킹)이 켜졌는지, 컵 위 라벨이 `waiting`·`lost`가 아닌지 본다 (§3-7) |
| 캘리브 후 다른 마커가 안 잡힌다 | `Stop Marker Tracking When Calibrated`가 켜져 있다 → 끈다 |
| **넘버패드를 눌러도 차가 안 움직인다** | ① **NumLock 확인** ② 로그에 `Marker offset adjusted`가 찍히는지 본다. 안 찍히면 입력이 도달하지 않은 것이고, 찍히는데 안 움직이면 배치 계산 쪽이다 |
| 재시작하면 캘리브레이션이 사라진다 | `Saved/MRBase/MarkerCalib_*.json`이 있는지 확인. 없으면 저장이 안 된 것 — `MR.SaveCalibration`을 치면 경로가 로그에 찍힌다 (§3-1) |
| Learn이 아무것도 안 한다 | 마커가 하나도 안 잡혔다 — 마커 추적이 켜졌는지, 튜닝 창 `Calibration markers`의 `in view` 수를 본다. 로그에 이유가 찍힌다 |
| 문을 열었더니 차가 튄다 | 차량 보정 마커가 문에 붙어 있다. 보정 마커는 움직이는 부품에 붙이면 안 된다 (§3-1). 문을 따라가게 하려면 다른 번호로 §3-5를 쓴다 |
| 모니터 화면에 실제 방이 안 나온다 | 정상 — 관전 카메라에는 패스스루가 없다. Monitor를 `Headset mirror`로 |
| **플레이를 누르자마자 에디터가 꺼진다** — 콜스택 `VarjoOpenXR` → `UVarjoOpenXRFunctionLibrary::SetViewOffset` → `MRTuningWindowComponent` | 09-15 수정 전 빌드의 버그다. 튜닝 창이 저장된 View offset을 헤드셋 세션이 뜨기 전에 보냈고, Varjo 런타임이 빈 세션을 읽다 죽었다. 최신을 받아 빌드한다. 빌드 전까지는 `Saved/MRBase/Tuning.json`에서 `"MR.ViewOffset"` 줄을 지운다. 지금은 세션이 뜬 뒤에 적용되고 로그에 `View offset ... will be applied once the headset session is running`이 찍힌다 |

**로그 카테고리**: `LogMRBase`(서브시스템) `LogMRHands`(손) `LogXRRecord`(세션 기록) `LogMRDebug`(마커)
`LogMRErgo`(착좌) `LogMRPawn`(패널) `LogMRPlacement`(배치·캘리브) `LogMRPoints`(기준점 측정) `LogMRMask`(마스킹)
`LogMRVehicle`(차량 로더) `LogMRInput`(입력) `LogMRSpectator`(모니터 화면)

**마커 계측기**: 콘솔에 `MR.DebugMarkers 1`, 또는 고급 창 Diagnostics → `Marker axes and labels` — 플러그인이 보고하는 마커 pose를 **가공 없이** 그린다.
캘리브가 이상할 때 "마커를 못 보는 것"인지 "오프셋이 틀린 것"인지 가른다.

---

## 10. 개발 작업

**빌드** (C++ 수정 후):
```
Engine/Build/BatchFiles/Build.bat GMTCK_MREditor Win64 Development -Project=<절대경로>/GMTCK_MR.uproject
```

⚠️ **에디터를 반드시 먼저 닫는다.** 에디터가 `.uasset`을 잠그기 때문에 **빌드·git 브랜치 전환·머지**
중 실패하면 워킹트리가 반쯤 지워진다(실제로 겪음). 복구 전에 사용자 변경과 새 파일부터 확인한다. 광범위한 restore/reset으로 변경을 지우지 않는다.

**애셋 작업도 기존 에디터를 먼저 닫는다.** 자동화용 에디터 한 개만 실행하고 끝나면 종료한다. C++ 빌드와 애셋 작업은 나눈다.

**설정을 Blueprint 클래스 기본값으로 넣을 때 주의**: Python으로 CDO를 고치면 PIE가 블루프린트를
재인스턴싱하며 값을 날린다. 에디터 UI로 넣거나 C++ 생성자에서 기본값을 준다.
