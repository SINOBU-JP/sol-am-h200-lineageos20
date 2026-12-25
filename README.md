# SKT 쏠(AM-H200) 비공식 LineageOS 20 / 안드로이드 13

SKT 쏠에서 안드로이드 13을 쓸 수 있게 수정한 비공식 롬의 소스입니다. LineageOS 공식 롬이 아닙니다.
롬 파일은 이 저장소의 **Releases**에 있고, 설치 방법은 롬 zip 안의 `설치안내.txt`에 있습니다.

## AI 사용 고지

이 포팅은 Anthropic의 AI인 **Claude**(Claude Code)를 사용해 만들었습니다.
원인 분석, 코드와 패치 작성, 이미지 제작, 문서 작성에 Claude를 썼고, 실제 폰에서의 동작은 제가 직접 써 보며 확인했습니다. 일부 점검은 Claude가 USB 디버깅으로 했습니다.
쏠 한 대에서만 시험했으니 감안하고 사용해 주세요.

## 주의

- SKT 쏠 AM-H200 전용입니다. 해외판 6045에는 설치하지 마세요.
- 모바일 데이터(LTE/3G), GPS, NFC는 안 됩니다. 인터넷은 와이파이로만 됩니다.
- 켤 때 로고 화면이 지지직거리거나 기록(글자)이 주르륵 지나갈 수 있습니다.
- 켜 둔 채 가만히 두면 가끔 폰이 꺼지는 것 같습니다. 원인은 아직 모릅니다.
- 설치하면 폰의 데이터가 모두 지워집니다. 먼저 백업하세요.
- TWRP를 설치하지 않은 폰에서 순정으로 되돌리는 것은 아직 해보지 않았습니다.
- 고장의 책임은 설치하는 본인에게 있습니다.

## 소스와 라이선스

수정한 부분은 원본 버전에 적용하는 패치로 들어 있습니다.
원본 주소, 버전, 구성 요소별 라이선스는 [README.txt](README.txt)에 있습니다.

- 원본 롬: [GloDroidCommunity/qcom-msm8916-series](https://github.com/GloDroidCommunity/qcom-msm8916-series)
- 커널 원본: [vknecht/msm8916-mainline-linux](https://github.com/vknecht/msm8916-mainline-linux)

원본을 만든 GloDroidCommunity, vknecht, msm8916-mainline, LineageOS, libcamera 개발자분들께 감사드립니다.
