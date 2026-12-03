# Monster AI FSM

![build](../../actions/workflows/build.yml/badge.svg)
[![release](https://img.shields.io/github/v/release/lim-sungtae/monster-ai-fsm)](https://github.com/lim-sungtae/monster-ai-fsm/releases/latest)

게임 몬스터 AI를 **상태 기계(FSM)** 로 만든 C++20 예제입니다. 몬스터 여러 마리가 플레이어를 보고 쫓고, 공격하고, 너무 멀리 끌려가면 돌아갑니다. Win32 데모 화면에서 상태를 버튼으로 바꾸거나 플레이어를 움직이며 전이를 바로 볼 수 있습니다.

![demo](docs/images/demo.png)

## 특징

- **상태 객체 공유:** 상태 12개는 각각 객체가 하나뿐이고, 몬스터마다 다른 값은 몬스터 데이터에 둡니다. 몬스터가 늘어도 상태 객체는 늘지 않습니다.
- **데이터로 된 전이 규칙:** "지금 상태 / 조건 / 다음 상태"를 글자 테이블로 두고, 적힌 순서가 우선순위입니다. 코드를 고치지 않고 몬스터 성격을 바꿀 수 있습니다.
- **세 단계 생각 루프:** 상태 `Update`(그 상태의 일) → 규칙 테이블(상황 판단) → `Fallback`(시간 경과·도착 같은 상태 고유 전이). 한 번의 생각에서 전이는 최대 한 번입니다.
- **늘 같은 결과가 나오는 테스트:** 시간과 난수를 고정해서, 54초 시나리오가 실행할 때마다 같은 전이 로그를 냅니다.

자세한 설계(클래스·시퀀스·상태 다이어그램)는 [docs/design.md](docs/design.md)에 있습니다.

## 상태

| 상태 | 하는 일 |
| --- | --- |
| `idle` | 제자리 대기, 일정 시간 뒤 배회 |
| `patrol` | 집 주변 임의 지점으로 걸어감 |
| `chase` | 대상 쪽 공격 거리 안까지 달려감 |
| `attack` | 쿨다운마다 공격, 대상이 움직이면 사이사이 다시 다가감 |
| `flee` | 대상 반대쪽으로 도주. 끝까지 마치면 HP 채움 |
| `return` | 목줄 기준점으로 복귀. 도착할 때까지 무적이고 대상을 잡지 않으며 다른 상태로 바뀌지 않음. 도착하면 HP 채움 |
| `disabled` | 스폰 연출(1초)·기절(5초) 동안 행동 불가 |
| `cutscene` | 연출 재생 |
| `sleep` / `wake` | 잠, 맞으면 깨어남 |
| `recover` | 최대 HP의 25%를 더함(최대치 넘지 않음). 대상을 유지해 하던 전투로 돌아감(대상이 없으면 대기) |
| `dead` | 사망. 2초 동안 제자리에서 깜박이다 사라지고, 5초 뒤 처음 자리에서 다시 스폰. 그동안 다른 전환은 모두 거부 |

## 바로 실행하기

빌드하지 않고 실행해 보려면 [최신 릴리스](https://github.com/lim-sungtae/monster-ai-fsm/releases/latest)에서 zip을 받으세요.

1. **Assets** 의 `monster-ai-fsm-*.zip` 을 받아 압축을 풉니다.
2. `bin\monster_ai_demo.exe` 를 실행합니다.

Windows 10/11 64비트에서 별도 설치 없이 실행됩니다. zip에는 테스트 실행 파일(`unit_tests.exe`, `scenario_test.exe`)과 소스도 들어 있습니다.

## 빌드와 실행

필요한 것: CMake 3.20 이상, C++20 컴파일러. 데모 화면은 Windows(Visual Studio 2022 이상)에서만 빌드됩니다. 코어와 테스트는 표준 C++만 씁니다.

```powershell
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
build\Release\monster_ai_demo.exe
```

전이 로그를 파일로 보려면:

```powershell
build\Release\scenario_test.exe --log scenario.log
```

## 데모 조작

| 조작 | 동작 |
| --- | --- |
| 몬스터 클릭 | 선택(점선 사각형). 선택한 몬스터의 배회 반경·목줄 범위·시야·공격 거리가 보임 |
| 빈 곳 좌클릭 / WASD·방향키 | 플레이어가 걸어감. 거리에 따라 몬스터 상태가 바뀜 |
| 빈 곳 우클릭 | 플레이어 순간이동 |
| 상태 버튼 12개 | 선택한 몬스터의 상태를 바로 바꿈(거부되면 로그에 이유) |
| 피해 주기 / 대상 잊기 / 다시 스폰 | 선택한 몬스터에 적용 |
| 몬스터 추가 / 제거 | 최대 8마리 |
| 버튼을 모든 몬스터에 적용 | 위 버튼을 전부에 적용 |
| AI 자동 생각 | 끄면 상태가 버튼으로만 바뀜 |
| 안전지대 | 추격·공격 중인 몬스터가 돌아감 |

몬스터 색은 상태, 빨간 테두리는 대상을 잡았다는 뜻입니다.

## 폴더

```text
src/fsm/     FSM 코어(상태, 규칙 테이블, 조건, 생각 루프)
src/app/     Win32 데모 화면
tests/       단위 테스트, 시나리오 테스트
docs/        설계 문서, 그림
```

## 라이선스

[MIT](LICENSE)
