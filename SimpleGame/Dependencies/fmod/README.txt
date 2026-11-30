FMOD Engine (Core API) 2.03.08 - Firelight Technologies Pty Ltd.  https://www.fmod.com
사운드 재생에 쓴다 (SimpleGame/Audio.cpp).

git 에 올리는 것
  lib/x64/fmod.dll, lib/x86/fmod.dll   EULA 가 배포를 허용하는 런타임
  LICENSE.TXT, README.txt

git 에 올리지 않는 것 (.gitignore)
  inc/, lib/*/fmod_vc.lib
  EULA 1.3 iii: 런타임 DLL 말고는 SDK 파일을 배포할 수 없다. 이 리포는 공개라서 뺐다.

다른 PC 에서 빌드하려면
  1. fmod.com > Download > FMOD Engine > Windows 2.03.08 을 받아 설치한다 (무료 계정 필요).
  2. 설치 폴더(기본 C:\Program Files (x86)\FMOD SoundSystem\FMOD Studio API Windows)에서 복사한다.
       api\core\inc\*.h, *.hpp          -> inc\
       api\core\lib\x64\fmod_vc.lib     -> lib\x64\
       api\core\lib\x86\fmod_vc.lib     -> lib\x86\
  빌드가 끝나면 fmod.dll 이 exe 옆으로 복사된다 (vcxproj 빌드 후 이벤트).

크레딧
  EULA 3절: 게임 안에 "FMOD" 와 "Firelight Technologies Pty Ltd." 가 든 크레딧 줄이 있어야 한다.
  F4 옵션 창 아래에 표시한다.
