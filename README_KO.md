# 헤이즈의 무기고 (Haze's Arsenal)

스카이림 SE/AE용 현대 총기 모드 **헤이즈의 무기고**의 소스 코드와 모드 제작 문서입니다. 기준 버전은 **1.2.1**입니다.
[English](README.md)

모드 본체(플러그인, 모델, 텍스처, 소리, 동작, 설치 파일)는 [넥서스 모드](https://www.nexusmods.com/skyrimspecialedition/mods/197797)에서 받으세요. 이 저장소에는 게임 자산이 없으며, 그대로 설치할 수 있는 모드가 아닙니다.

## 내 총기를 추가하려면

**[docs/GUN_PACKS_KO.md](docs/GUN_PACKS_KO.md)부터 읽으세요.** 코드 없이 플러그인과 텍스트 파일 하나로 총기를 추가하는 방법을 단계별로 설명합니다. 진행하면서 아래 파일을 함께 참고하세요.

1. [예제 팩](examples/gun_pack/HazePack_Example.txt): 복사해서 고쳐 쓰는 작은 팩 파일
2. [docs/FORMS.md](docs/FORMS.md)(영어): 기반으로 삼을 본편 총의 FormID
3. [docs/BASE_GUN_DATA.md](docs/BASE_GUN_DATA.md)(영어): 본편 총별 총구 위치와 조준선 값. 본편 총의 모델을 그대로 쓸 때 복사합니다. 새 모델을 쓴다면 값을 직접 재야 합니다.
4. [docs/GUN_PACK_RECORDS.md](docs/GUN_PACK_RECORDS.md)(영어): 팩 파일에 쓸 수 있는 모든 줄

## 하려는 일에 맞는 문서

| 하려는 일 | 문서 |
|---|---|
| 코드 없이 내 총기 추가 | [docs/GUN_PACKS_KO.md](docs/GUN_PACKS_KO.md), [예제 팩](examples/gun_pack/HazePack_Example.txt) |
| 본편 총의 총구·조준선 값 복사 | [docs/BASE_GUN_DATA.md](docs/BASE_GUN_DATA.md) (영어) |
| 총기 팩 형식의 줄 찾아보기 | [docs/GUN_PACK_RECORDS.md](docs/GUN_PACK_RECORDS.md) (영어) |
| 수치·번역·호환 패치 제작 | [docs/PATCHING.md](docs/PATCHING.md) (영어) |
| FormID, 키워드, 전역 변수 찾기 | [docs/FORMS.md](docs/FORMS.md) (영어) |
| MCM 설정과 기본값 찾기 | [docs/SETTINGS.md](docs/SETTINGS.md) (영어) |
| Papyrus나 다른 SKSE 플러그인에서 연동 | [docs/SCRIPTING.md](docs/SCRIPTING.md) (영어) |
| DLL 빌드 | [docs/BUILDING.md](docs/BUILDING.md) (영어) |

## 지원 게임 버전

1.6.1170을 지원합니다. 1.5.97과 1.7.104는 시험 지원이며, 1.6.640과 VR은 지원하지 않습니다.

## 라이선스

- 이 모드를 위해 작성한 코드(C++, Papyrus, UI, 빌드 파일): [MIT](LICENSE)
- 외부 코드는 각자의 라이선스를 따릅니다: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). 빌드한 DLL에는 CommonLibSSE-NG(GPL-3.0-or-later)가 들어가므로 **DLL을 배포할 때는 GPL이 적용되며 소스를 함께 제공해야 합니다.**
- 선택 설치 항목인 Perfected Wheeler 호환 모듈의 수정판 `wheeler.dll`은 GPL-3.0-only이며 이 저장소에 포함되지 않습니다: [소스 내려받기](https://github.com/Among2377/Haze-s-Arsenal/releases/tag/wheeler-compat-1.3.9-source)
- 넥서스 배포본의 플러그인과 자산은 이 저장소에 없습니다. 패치와 애드온 제작·배포는 자유이고, 원본 재배포는 금지합니다: [ASSET_PERMISSIONS.md](ASSET_PERMISSIONS.md)
