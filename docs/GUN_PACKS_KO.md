# 총기 팩으로 총기 추가하기

총기 팩은 무기 레코드가 든 일반 플러그인(ESP/ESL)과 텍스트 파일 하나로 이루어집니다. 게임을 불러올 때 헤이즈 DLL이 텍스트 파일을 읽고, 내 무기에 발사·장전·정조준·HUD·퍽·상점 기능을 연결합니다. 코드를 작성할 필요가 없습니다.

[English](GUN_PACKS.md) · [전체 줄 형식(영어)](GUN_PACK_RECORDS.md) · [FormID 목록](FORMS.md)

## 기본 원리: 모든 총에는 기반 총이 있다

팩 총기는 본편 총 하나를 **기반 총**으로 지정합니다. 따로 적지 않은 것(동작, 시간, 소리, 반동, 거리별 피해 감소)은 기반 총의 것을 씁니다. 그래서 처음에는 무기 레코드와 `GUN` 줄 하나면 되고, 달라지는 부분만 줄을 추가합니다.

## 1. 플러그인 만들기

1. xEdit이나 Creation Kit에서 `Haze_Arsenal.esp`를 마스터로 하는 플러그인을 만듭니다.
2. 기반 총의 무기 레코드를 **새 레코드로** 복사합니다. 다른 모델을 쓴다면 1인칭 `STAT`(`WNAM` 항목)도 복사합니다.
3. 에디터 ID, 이름, 피해, 무게, 모델을 바꿉니다. 석궁 무기 유형과 복사된 키워드는 그대로 둡니다. 키워드로 동작 세트를 고르고, 무기 유형이 다르면 등록이 거부됩니다.

모델은 직접 만든 것이나 허가받은 것을 쓰세요. 본편 모델을 다시 쓸 때는 경로만 지정하고 파일을 내 모드에 복사하지 마세요.

## 2. 텍스트 파일 만들기

UTF-8로 `Data/SKSE/Plugins/HazeArsenal/Guns/<내 팩>.txt`에 저장합니다.

```text
PACK|haze-gun-pack/v1|My Pack
GUN|MyPack.esp|0x800|0x1000|assault|0|automatic|30|1.0|0|My Rifle
SHOP|MyPack.esp|0x800|4000|1|0
```

`GUN` 줄의 항목:

| 항목 | 뜻 |
|---|---|
| 플러그인, FormID | 내 무기. FormID는 로드 순서 앞자리를 뺀 값 |
| 기반 총 | 본편 총의 FormID([FORMS.md](FORMS.md)). 아킴보는 쓸 수 없음 |
| 퍽 분류 | `assault` `smg` `pistol` `dmr` `sniper` `shotgun`: 적용할 사격술 퍽 |
| 탄약 | `0` 돌격소총, `1` SMG, `2` 권총, `3` DMR, `4` 저격, `5` 산탄 |
| 발사 방식 | `automatic` `semi` `bolt` `lever` |
| 장탄수 | 1~500 |
| 연사 배율 | 분당 600발의 배수 |
| 반자동 간격 | `semi`에서 발사 사이 시간(초). 0이면 연사 배율 사용 |
| 이름 | HUD에 표시할 이름, 1~100자 |

피해량은 이 파일이 아니라 무기 레코드에서 정합니다.

## 3. 필요한 기능 더하기

| 하려는 것 | 줄 |
|---|---|
| 반동, 탄퍼짐, 확대 배율, 탄속 변경 | `STAT` |
| 헤이즈 상점 판매, 티어, 가격 | `SHOP` |
| 기반 총의 부품과 강화 사용(부착 위치가 같은 모델만) | `MODS` |
| 티어별 강화 목표 | `TIER` |
| 거리별 피해 감소 | `FALLOFF` |
| 직접 만든 동작의 장전·노리쇠 시간 | `TIME`, `CLIP`, `CHAMBER` |
| 총구 화염 위치 | `MUZZLE` |
| 발사·장전 소리 | `SOUND`, `CUE` |
| 산탄 수, 한 발씩 장전 | `SHOTGUN`, `FEED` |
| 정조준 조준선 | `SIGHTLINE`, `SIGHTEYE` |
| 떨어지는 탄창 | `VISUAL`, `MAGAZINE`, `MAGPIECE` |
| 모델이 있는 선택 부품 | `MODSTYLE`, `MODSLOT`, `MODLOOK` 등 `MOD...` 줄 |
| 움직이는 노리쇠·슬라이드·방아쇠 | 부품 동작 파일 |

`REPLACE`는 총을 추가하지 않고 본편 총의 모델을 바꿉니다. 이때는 내 플러그인의 무기 레코드가 최종 적용되어야 합니다.

직접 만든 동작은 내 무기 FormID를 조건으로 하는 Open Animation Replacer 세트로 넣습니다.

## 4. 검사하기

검사기를 한 번 빌드한 뒤([BUILDING.md](BUILDING.md)) 내 파일을 넣어 실행합니다.

```text
HazePackCheck MyPack.txt
```

게임과 같은 해석 코드를 쓰며, 거부된 줄과 이유를 보여 줍니다. 플러그인은 확인하지 못하므로, 게임을 불러온 뒤 `문서/My Games/Skyrim Special Edition/SKSE/UFGNative.log`도 확인하세요.

- `Gun pack '...'`: 파일을 읽었음. 총 수와 거부된 줄 수 표시
- `Gun pack rejected`: 줄이 잘못됨
- `Gun pack refused`: 줄은 맞지만 무기를 등록하지 못함(예: 기반 총과 무기 유형이 다름)

## 규칙

- `PACK`이 첫 줄이어야 합니다. 총에 관한 줄은 그 총의 `GUN` 또는 `REPLACE` 줄 뒤에 적습니다.
- 잘못된 줄은 그 줄만 빠집니다. `PACK` 줄이 잘못되면 파일 전체가 거부됩니다.
- 모르는 종류의 줄은 무시합니다. 그래서 새 버전용 팩도 옛 버전에서 아는 줄은 동작합니다.
- `#`으로 시작하는 줄은 설명입니다.
- 추가 총기는 모든 팩을 합쳐 최대 64정입니다.
- 배포한 총의 FormID는 바꾸지 마세요. 세이브가 그 값을 기억합니다.

## 예제

[HazePack_Example.txt](../examples/gun_pack/HazePack_Example.txt)에 본편 총을 기반으로 한 총 두 정이 있습니다. 1단계 방법으로 무기 `0x800`과 `0x801`이 든 `HazePack_Example.esp`를 직접 만들어야 합니다.
