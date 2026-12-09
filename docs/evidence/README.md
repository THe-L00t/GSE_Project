# 실행 증거 (2026-12-09)

`x64/Release/SimpleGame.exe` 를 **이 리포를 새로 클론한 폴더**에서 빌드 없이 실행해 얻은 화면·상태·콘솔이다. 사람이 손으로 하지 않고 `capture.py` 가 게임 창에만 키를 보냈다(시연용 F2·F5 사용).

- 실행 환경: Windows 11, RTX 4070 Laptop, 창 1280×720
- 이번 실행의 월드 시드: `4C4A127254DA5DD8` (실행마다 새로 정해진다)
- 다시 만들기: `python capture.py <exe 폴더> <출력 폴더>` (Python 3 + Pillow, Windows). 게임 소리가 난다.

## 화면

| 파일 | 무엇 | 보이는 기준 |
|---|---|---|
| `00_monitor_ask.jpg` | 오프닝 영상 뒤 「상태 모니터 창을 띄울까요?」 | 상태 모니터 |
| `01_title.jpg` | 타이틀, 물안개 마을 첫 아침 | 쿼터뷰 |
| `02_route32_start.jpg` | 32번 국도 시작, 청크 (0,0), 생성된 청크 31 | 쿼터뷰, 무한 확장(오른쪽 위 시드·청크·해시) |
| `03_stats_window.jpg` | 능력치 창(C): 힘·체력·민첩·감각, 배분 전후 수치 | RPG |
| `04_route32_walked.jpg` | 남동쪽으로 걸은 뒤 청크 (1,1), 생성된 청크 43. 하율이 차 뒤에 서면 가린 모델에 구멍이 뚫린다 | 무한 확장, 오픈 월드 |
| `05_great_tree.jpg` | F5 로 이야기 장소를 따라 큰 나무 밑 집까지. 청크 (−5,29), 생성된 청크 339, 남은 옛 세상 0% | 오픈 월드(같은 청크 맵 안 약 700m), 무한 확장 |
| `06_hayul_map.jpg` | 하율의 지도(M): 가 본 곳은 그림, 목표는 ? 표시 | 오픈 월드 진행 |

## 상태 (`http://localhost:8080/state`)

| 파일 | 때 | 볼 곳 |
|---|---|---|
| `state_title.json` | 타이틀 | `world.level` = VILLAGE |
| `state_route32_start.json` | 국도 시작 | `world.chunk` [0,0], `player.level` 1, `growth.stats` |
| `state_route32_walked.json` | 걸은 뒤 | `world.chunk` [1,1], `enemies` |
| `state_great_tree.json` | 큰 나무 도착 | `story.rootReached` true, `story.root`·`ridge`·`parents` 좌표(시드마다 다름), `places` 네 장소, `home` |

## 콘솔 (`run_console.txt`)

셰이더 12쌍 컴파일, 모델 78개·소리 123개·곡 14곡 로딩, `Monitor on: http://localhost:8080`, 그 뒤 1초마다 성능 줄(`FPS … | CPU update … draw … | GPU …`). 이번 실행은 대부분 240 FPS(1% low 190~215), CPU 갱신 0.1~0.2 ms.
