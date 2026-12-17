# Witness Map Viewer

**The Witness**에서 아직 풀지 않은 퍼즐과 내 위치를 한눈에 볼 수 있는 Windows x64용 지도입니다. 일반 패널은 장소 사진으로, 환경 퍼즐은 문양과 대략적인 탐색 범위로 안내합니다. 게임 메모리와 설치 파일, 저장 데이터는 읽기만 합니다.

## 시작하기

게임이 설치된 PC에서 `WitnessMap.exe`를 실행하세요. 실행 파일이 없다면 먼저 [소스에서 빌드](#빌드)하세요.

**처음 한 번은 게임을 종료한 상태에서 지도를 열어 주세요.** 이때 게임 설치 파일에서 환경 퍼즐 문양을 읽어 저장합니다. 이후에는 게임과 지도를 어떤 순서로 실행해도 자동으로 연결됩니다.

## 지도 읽기

| 표시 | 의미 | 사용법 |
| --- | --- | --- |
| 빨간 점 | 내 위치 | **내 위치**를 누르면 지도가 내 위치를 중심으로 이동합니다. |
| 색깔 점 | 미해결 패널 | 가까울수록 파란색, 멀수록 노란색입니다. 점을 누르면 이름, 좌표, 장소 사진과 한국어 안내가 열립니다. |
| 금색 기둥 | 오벨리스크 | 옆 숫자는 남은 환경 퍼즐 수입니다. 기둥을 누르면 면별로 문양을 볼 수 있습니다. |
| 금색 원 | 선택한 문양의 탐색 범위 | 정확한 시작점이나 시선 방향, 정답 경로는 표시하지 않습니다. |

**레이어**에서 표시할 항목과 점 크기를 조절할 수 있습니다. **내 위치 따라가기**를 켜면 이동에 맞춰 지도가 움직입니다. 지도를 직접 드래그하면 따라가기가 해제됩니다.

### 환경 퍼즐 찾기

오벨리스크 6개에 속한 환경 퍼즐 135개를 지원합니다.

1. **오벨리스크**를 누르고 남은 문양 중 하나를 선택합니다.
2. **금색 원**이 표시되면 지도를 확대하거나 드래그해 주변 지형을 살펴봅니다. 좌우 방향키로 다른 문양의 범위도 확인할 수 있습니다.
3. 확대된 문양을 다시 누르면 목록으로 돌아가고 이전 지도 위치와 배율이 복원됩니다.

탐색 범위는 높이가 다른 장소나 바다를 포함할 수 있습니다. 현재 진행 상황에서 해당 장소에 접근할 수 있는지는 판단하지 않습니다. 문양의 면 번호는 구분용이며 방위와 무관합니다.

## 조작법

| 동작 | 마우스 또는 키보드 |
| --- | --- |
| 지도 이동 | 드래그 |
| 확대·축소 | 지도 위에서 휠 또는 `+` / `-` |
| 섬 전체 보기 | 우클릭 또는 `Home` |
| 내 위치로 이동 | `Space` |
| 레이어 열기·닫기 | `L` |
| 오벨리스크 표시·숨기기 | `O` |
| 겹친 패널, 문양 또는 페이지 전환 | **이전** / **다음** 또는 `←` / `→` (문양 창에서는 휠도 가능) |
| 열린 사진이나 문양 창 닫기 | `Esc` |

## 진행 상황과 문제 해결

**레이어 → 진행 상황**에서 해결한 퍼즐 수와 내 좌표를 확인할 수 있습니다.

- **게임 연결됨** — `witness64_d3d11.exe`에서 내 위치는 약 0.1초마다, 퍼즐 상태는 약 1초마다 읽습니다. 일반 패널 523개 중 한 번이라도 해결한 패널은 지도에서 제외합니다.
- **환경 · 최근 저장** — 게임이 꺼져 있으면 `%APPDATA%\The Witness`에서 가장 최근에 수정된 `.witness_campaign` 파일을 읽습니다. 저장 기록을 확인할 수 있으면 환경 퍼즐 진행 상황만 표시합니다.
- **물음표 표시** — 해결 여부를 확인할 수 없는 환경 퍼즐입니다. 일반 패널의 상태를 읽지 못한 경우에도 전체 진행률 계산을 보류합니다.

<details>
<summary>오벨리스크에 문양이 보이지 않아요</summary>

게임이 실행 중이면 문양이 들어 있는 `data-pc.zip`이 잠길 수 있습니다. 지도를 열어 둔 채 게임을 저장하고 종료하면 자동으로 다시 읽습니다. 다른 Steam 라이브러리에 설치했다면 지도를 켜 둔 상태에서 게임을 한 번 실행한 뒤 종료하세요.

문양은 `%LOCALAPPDATA%\WitnessMap\glyphs-v1.bin`에 저장됩니다. 이 파일에는 퍼즐 진행 상황이 포함되지 않습니다. 캐시가 손상되면 설치 파일에서 다시 생성합니다.

</details>

<details>
<summary>표시된 위치에서 패널을 찾을 수 없어요</summary>

섬 지도는 수평 좌표를 사용하므로 위치에 약간의 오차가 있고 지하 패널도 지표면에 겹쳐 보입니다. 장소 사진과 높이 좌표(Z)를 함께 확인하세요. 같은 장소의 여러 패널이 사진을 공유할 수 있습니다.

</details>

## 빌드

Visual Studio 2026에서 **C++를 사용한 데스크톱 개발**, MSVC v145, Windows SDK를 설치합니다. 별도의 외부 패키지는 필요하지 않습니다.

저장소 루트에서 Visual Studio 개발자 PowerShell을 열고 실행하세요.

```powershell
MSBuild.exe WitnessMap.sln /m /p:Configuration=Release /p:Platform=x64
.\x64\Release\WitnessMap.exe
```

지도와 장소 사진은 실행 파일에 포함됩니다.

## 출처와 라이선스

[jbzdarkid/witness-trainer](https://github.com/jbzdarkid/witness-trainer)를 기반으로 만든 지도 앱입니다. 원본의 523개 패널 목록과 게임 상태를 판독하는 방식을 사용합니다. 소프트웨어의 저작권 고지와 MIT 라이선스 전문은 [LICENSE](LICENSE)에 있습니다.

오벨리스크 좌표와 문양 이름은 로컬 게임 데이터에서 확인했습니다. 파일 구조는 [the-witness-research](https://github.com/widberg/the-witness-research), 면별 분류는 [Archipelago WitnessLogic](https://github.com/ArchipelagoMW/Archipelago/blob/main/worlds/witness/data/WitnessLogic.txt), 실시간 해결 상태는 [Witness APGameData](https://github.com/NewSoupVi/The-Witness-Randomizer-for-Archipelago/blob/master/Source/Archipelago/APGameData.h)를 참고했습니다.

### 지도와 사진

지도와 장소 사진의 권리는 각 권리자에게 있으며, 이 프로젝트의 MIT 라이선스에서 제외됩니다. 아래 원본 가이드에는 퍼즐 정답이 포함될 수 있습니다.

- 섬 지도 — NewSoupVi의 [Witness Archipelago Tracker](https://github.com/NewSoupVi/witness_archipelago_tracker/blob/main/images/WitnessMapWithUnderground.png)
- 장소 사진 — Innocentive의 [퍼즐 위치 가이드](https://steamcommunity.com/sharedfiles/filedetails/?id=619155228)와 Toysoldier의 [게임 가이드](https://steamcommunity.com/sharedfiles/filedetails/?id=609603354) 중 Island Map 섹션
