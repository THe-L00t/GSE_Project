# 네가 살 곳 (SimpleGame) — 게임소프트웨어공학 3-2 프로젝트

> A quarter-view (isometric) open-world RPG in C++ / OpenGL 3.3. The world past the tutorial is one seamless chunk map that grows without end from a seed: each chunk's seed is the hash of its parent chunk. Prebuilt: `x64/Release/SimpleGame.exe`.

포자가 마을에 닿아 할머니가 긴 잠에 든 날, 하율은 할머니의 연필 지도를 들고 남쪽으로 걷는다. 시드로 끝없이 자라는 길과 잠든 도시를 지나 큰 나무 밑에 부모님이 짓다 만 집을 마저 짓고 그곳에 산다.

- 게임 전체 기획: [docs/GameDesignDoc.md](docs/GameDesignDoc.md)
- 실행 화면·상태 JSON·콘솔 로그: [docs/evidence/](docs/evidence/README.md)

---

## 1. 과제 기준과 구현

| 기준 | 구현 | 코드 | 확인 |
|---|---|---|---|
| **오픈 월드** | 튜토리얼 마을을 떠나면 결말까지 로딩·지역 전환 없이 한 청크 맵을 걷는다. 이야기 장소(읍내·담벼락·송전탑·잠든 도시·부모님 자리·큰 나무·네 장소)는 시드마다 다른 자리에 반드시 생기고, 어느 순서로 닿아도 이야기가 이어진다 | `SimpleGame/GameRoute.cpp` `StreamChunks`·`PrepareChunkView`, `SimpleGame/ChunkMap.cpp` `PlaceSites`, `SimpleGame/GameHome.cpp` | `docs/evidence/05_great_tree.jpg` (원점에서 29청크, 약 700m), `state_great_tree.json` 의 `story` |
| **쿼터뷰 (아이소메트릭)** | 3D 모델 + 고정 **직교 투영** 카메라, 요 45° · 피치 30°, 화면 세로 20m | `SimpleGame/GameActors.cpp` `CameraActor::Apply` (`MatOrtho`), `SimpleGame/GameActors.h` (`elevation`·`orthoHeight`) | `docs/evidence/02_route32_start.jpg` |
| **무한히 확장** | 24m 청크. 원점 청크 시드 = `MixSeed(월드 시드)`, 나머지는 원점 쪽 **부모 청크 하나**의 내용 해시(FNV-1a 64) ⊕ 방향으로 시드를 받는다. 없는 청크를 부르면 이미 있는 조상부터 바깥으로 차례로 만든다. 멀어질수록 자연화 단계가 오르고 현대 흔적이 옅어진다 | `SimpleGame/ChunkMap.cpp` `ChunkMap::Get`·`ParentOf`·`Generate`, `SimpleGame/Random.h` | 국도 화면 오른쪽 위 「시드 · 청크 · 청크 해시 · 생성된 청크 · 남은 옛 세상」. `02`(31개) → `04`(43개) → `05`(339개) |
| **RPG** | 경험치·레벨업(`15 + 9L + 3L²`), 능력치 4종(힘·체력·민첩·감각) 배분 창, 근접 전투·구르기, 적 3종(진드기·허물·멧돼지, 거리에 따라 레벨), 아이템·배낭 8칸·유물 도감 8종, NPC 대화·퀘스트 목표, 생존 수치(물·음식·체온·포자) | `SimpleGame/Rpg.h/.cpp`, `SimpleGame/GameCombat.cpp`, `SimpleGame/GameSurvival.cpp`, `SimpleGame/GameStory.cpp` | `docs/evidence/03_stats_window.jpg`, `state_*.json` 의 `player`·`growth`·`bag`·`enemies` |

그 밖에: 실시간 렌더링(HDR·블룸·섀도맵·점광원 8·포자 파티클 7000·자연화 지면 셰이더·건물 가림 레이마칭), 시간대·계절·날씨, 블렌더 스크립트로 만든 모델 78개(스키닝 애니메이션), FMOD 사운드 스레드, 세이브 5슬롯, 오프닝 영상, 한국어 UI.

---

## 2. 빌드 없이 실행

**`x64/Release/SimpleGame.exe` 를 실행한다.** (Windows 10/11 x64, OpenGL 3.3 GPU)

- 옆의 `fmod.dll` 이 소리를 낸다. 셰이더·모델·소리는 exe 위치에서 `../../SimpleGame/` 을 찾아 읽으므로 리포 구조 그대로 두면 된다. 첫 실행 때 exe 옆에 `Cache/` 가 생긴다.
- 2026-12-09 이 리포를 새로 클론한 폴더에서 이렇게 실행해 확인했다(`docs/evidence/`).

### 빠른 시연 순서

| 할 일 | 키 |
|---|---|
| 오프닝 영상 건너뛰기 | 아무 키 |
| 「상태 모니터 창을 띄울까요?」 | Y (예) / N (아니오) |
| 타이틀 → 시작 | E (튜토리얼부터) |
| 튜토리얼 건너뛰고 32번 국도로 | **F2** (타이틀에서도) |
| 다음 이야기 장소로 순간 이동 | **F5** (국도에서. 대화가 열려 있으면 E 로 먼저 닫는다) |
| 시간 12배 | T |
| 능력치 창 · 배낭 · 도감 · 지도 | C · I · B · M |
| 이동 · 구르기 · 공격 · 상호작용 | WASD · Space · J(또는 마우스 왼쪽) · E |
| 멈춤 메뉴(저장·불러오기·설정·끝내기) | ESC |

F2·F5·T·F3 과 화면 오른쪽 위 시드·청크 표시는 **시연·채점용으로 일반 빌드에 남겨 둔 것**이다. 전체 조작은 `docs/Prototype.md` 2절.

---

## 3. 상태 모니터 (`http://localhost:8080/state`)

게임 안에 작은 HTTP 서버가 있어 지금 상태를 JSON 으로 낸다: `world`(레벨·시각·청크) · `perf`(FPS·CPU·GPU ms) · `player` · `growth`(능력치·이해도) · `bag` · `story`(장소 좌표·진행 플래그) · `places` · `home` · `dialog` · `enemies`. `http://localhost:8080` 은 같은 값을 보여 주는 페이지(`SimpleGame/Monitor.html`).

**켜는 법**: 오프닝 영상이 끝나면 게임이 묻는다 → **Y**. 또는 게임 중 **F3**. 켜면 기본 브라우저가 열린다.

> ⚠ **자동 실행 주의**: 모니터는 **사람이 Y 또는 F3 을 눌러야** 켜진다(실행만 해서는 꺼져 있다). 키 입력 없이 exe 를 띄우면 `/state` 는 응답하지 않는다. 자동으로 확인하려면 게임 창에 키를 보내야 한다 — `docs/evidence/capture.py` 가 그렇게 한다(스페이스로 영상 건너뛰기 → Y). 그렇게 얻은 JSON 이 `docs/evidence/state_*.json` 에 있다.

---

## 4. 소스에서 빌드

Visual Studio 2022 (v143, Windows SDK 10)에서 `SimpleGame.sln` 을 열고 `Release | x64` 로 빌드한다. 솔루션이 GLFW 3.5.1·GLEW 2.1.0 을 소스에서 정적 라이브러리로 함께 빌드한다.

> ⚠ **새로 클론한 리포는 그대로 빌드되지 않는다.** 사운드에 쓰는 FMOD Engine 2.03.08 의 헤더(`SimpleGame/Dependencies/fmod/inc/`)와 `fmod_vc.lib` 는 FMOD EULA 1.3 iii 가 공개 배포를 막아 git 에 없다(런타임 `fmod.dll` 만 허용되어 들어 있다). 그대로 빌드하면 `fmod.hpp` 를 찾지 못해 컴파일이 멈춘다.
>
> 빌드하려면: [fmod.com](https://www.fmod.com) → Download → FMOD Engine → Windows 2.03.08 설치(무료 계정) → 설치 폴더 `api\core\inc\*.h, *.hpp` 를 `SimpleGame\Dependencies\fmod\inc\` 로, `api\core\lib\x64\fmod_vc.lib` 를 `SimpleGame\Dependencies\fmod\lib\x64\` 로 복사. 자세한 것은 `SimpleGame/Dependencies/fmod/README.txt`.
>
> 빌드 없이 게임을 보려면 2절의 exe 를 쓴다.

빌드 뒤 `fmod.dll` 은 빌드 후 이벤트가 exe 옆으로 복사한다. 실행 중 콘솔에 셰이더 컴파일 결과, 리소스 로딩 줄, 1초마다 성능 줄이 찍힌다.

---

## 5. 리포 구성

| 경로 | 내용 |
|---|---|
| `SimpleGame/` | C++ 소스(약 2.1만 줄, cpp 33개), `Shaders/`(GLSL 19개), `Assets/`(모델·텍스처·소리·오프닝 프레임), `Fonts/`(나눔고딕), `Dependencies/`(GLFW·GLEW 소스, FMOD 런타임) |
| `Art/` | 리소스를 만드는 파이썬 스크립트: 블렌더 모델·리깅·애니메이션(`assets/`, `gse/`), 지면, 오프닝 영상(`cinema/`), 소리(`Audio/`). 사용법 `Art/README.md` |
| `docs/` | 기획·설계·구현 문서와 실행 증거 (아래) |
| `x64/Release/` | 빌드된 `SimpleGame.exe`, `fmod.dll` |

### 코드 지도

| 파일 | 역할 |
|---|---|
| `SimpleGame.cpp` | GLFW 창·루프·입력, 성능 측정, 상태 모니터 서버 켜기 |
| `Game.h` · `Game.cpp` | 게임 상태와 공용 규칙(이동·카메라·HUD). 주제별로 `GameVillage`(튜토리얼) · `GameRoute`(청크 스트리밍·국도) · `GameCombat` · `GameSurvival` · `GameStory` · `GameHome`(후반·결말) · `GameSave` · `GameTitle` · `GameCinema` · `GameAudio` · `GameWeather` · `GameUi` · `GameMonitor` 로 나뉜다 |
| `Actor` · `SceneGraph` · `GameActors` | 화면의 모든 모델과 판정 대상이 Actor, 부모-자식 씬그래프로 변환·그리기·삭제 |
| `ChunkMap` · `Random.h` | 청크 시드·생성·해시, 시가지·이야기 장소 배치 |
| `Rpg` | 능력치·경험치 규칙, 적·아이템 표 |
| `Renderer` · `Mesh` · `Models` · `Asset` · `Texture` · `Font` | OpenGL 렌더링, 모델·스키닝·텍스처·글꼴 |
| `Audio` | FMOD Core, 사운드 전용 스레드 |
| `DebugMonitor` | 상태 모니터 HTTP 서버 |

### 문서 지도

| 문서 | 내용 |
|---|---|
| [docs/GameDesignDoc.md](docs/GameDesignDoc.md) | **기획서 — 지금 게임 전체** (세계·스토리·시스템·기술, 초기 기획에서 바뀐 것) |
| [docs/Prototype.md](docs/Prototype.md) | 버전별(v0.1~v0.14) 요구사항 → 구현 → 코드 위치, 조작, RPG·청크 규칙과 수치, 렌더링 구성, 한계 |
| [docs/ContentDesign.md](docs/ContentDesign.md) | 튜토리얼·국도·국도 이후의 장면·배치·대사 설계 |
| [docs/GameConcept.md](docs/GameConcept.md) | 사용자 지시 원문과 결정의 누적 기록 |
| [docs/Completeness.md](docs/Completeness.md) | 완성도 점검(11-30)과 그 뒤 처리 |
| [docs/evidence/](docs/evidence/README.md) | 실행 화면·상태 JSON·콘솔 로그(2026-12-09) |

---

## 6. 알려진 한계

- 처음부터 결말까지 사람이 끝낸 기록이 아직 없다. 밸런스는 그 뒤 조정한다.
- 적은 길을 찾지 않아 건물 모서리에 걸릴 수 있고, 국도의 등불 사슴은 소품을 통과한다.
- 자동 저장이 없다(ESC 메뉴에서 직접 저장).
- 새 클론에서 빌드하려면 FMOD SDK 를 따로 받아야 한다(4절).

## 7. 브랜치

- `main`: 작업 단위 커밋(코드와 문서를 따로).
- `Release`: 버전 단위로 main 을 올린 브랜치(`v0.14`, `v0.15`, …).
