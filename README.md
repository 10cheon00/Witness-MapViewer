# Witness Map Viewer

The Witness의 Windows x64용 읽기 전용 지도입니다. 게임을 실행하면 플레이어의 위치와 현재 저장 데이터에서 풀지 않은 퍼즐 패널을 자동으로 표시합니다. 게임 파일이나 메모리, 저장 데이터를 수정하지 않습니다.

## 실행과 조작

`x64\Release\WitnessMap.exe`를 실행하세요. 지도와 장소 사진은 실행 파일에 포함됩니다. 게임이 꺼져 있으면 빈 섬 지도가 열리고, `witness64_d3d11.exe`가 실행되면 자동으로 연결됩니다.

- **붉은 점**은 내 위치입니다. 상단 **내 위치** 버튼이나 스페이스바를 누르면 내 위치로 이동합니다. **내 위치 따라가기**를 켜면 이동할 때 지도가 따라옵니다. 직접 드래그하면 따라가기가 해제됩니다.
- **색깔 점**은 미해결 퍼즐입니다. 수평 거리가 가까우면 파란색, 멀면 노란색입니다. 점을 누르면 퍼즐 이름, 좌표, 정답이 표시되지 않은 장소 사진과 한국어 안내가 열립니다. 같은 장소의 여러 패널이 사진을 공유할 수 있습니다.
- 점이 겹칠 때는 **이전**과 **다음** 또는 좌우 방향키로 이동합니다. 빈 지도나 Esc를 누르면 사진이 닫힙니다.
- 마우스 휠 또는 +와 −로 확대·축소하고 드래그해서 이동합니다. 우클릭, Home 또는 우측 상단의 화살표 버튼으로 섬 전체를 봅니다.
- **레이어** 버튼이나 L 키로 패널을 열고 닫습니다. 표시 항목과 점 크기를 조정하거나 **진행 상황**에서 해결한 패널 수와 내 좌표를 볼 수 있습니다.

## 표시 범위

기존 패널 목록 523개를 기준으로 현재 해결됐거나 이전에 해결한 기록이 있는 패널은 제외합니다. 위치는 약 0.1초, 퍼즐 상태는 약 1초마다 확인합니다. 읽지 못한 패널은 해결한 것으로 계산하지 않으며 다시 확인하는 동안 전체 진행률은 표시하지 않습니다.

게임의 수평 좌표를 섬 이미지에 맞춰 표시하므로 위치에 약간의 오차가 있습니다. 지하에 있는 패널도 지표면에 겹쳐 보입니다. 사진 안내와 높이(Z)를 함께 확인하세요.

## 빌드

Visual Studio 2026의 C++ 데스크톱 개발 도구, MSVC v145와 Windows SDK가 필요합니다. 외부 패키지 설치 없이 저장소 루트에서 개발자 PowerShell로 빌드할 수 있습니다.

```powershell
MSBuild.exe WitnessMap.sln /m /p:Configuration=Release /p:Platform=x64
```

## 코드 출처와 라이선스

[jbzdarkid/witness-trainer](https://github.com/jbzdarkid/witness-trainer)를 기반으로 만든 지도 앱입니다. 원본의 523개 패널 목록과 게임 상태를 판독하는 방식을 사용합니다. 소프트웨어의 저작권 고지와 MIT 라이선스 전문은 [LICENSE](LICENSE)에 있습니다.

## 이미지 출처

지도와 장소 사진의 권리는 각 권리자에게 있으며, 이 프로젝트의 MIT 라이선스에서 제외됩니다. 아래 원본 가이드에는 퍼즐 정답이 포함될 수 있습니다.

- 섬 지도 — NewSoupVi의 [Witness Archipelago Tracker](https://github.com/NewSoupVi/witness_archipelago_tracker/blob/main/images/WitnessMapWithUnderground.png)
- 장소 사진 — Innocentive의 [퍼즐 위치 가이드](https://steamcommunity.com/sharedfiles/filedetails/?id=619155228)와 Toysoldier의 [게임 가이드](https://steamcommunity.com/sharedfiles/filedetails/?id=609603354) 중 Island Map 섹션
