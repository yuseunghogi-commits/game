# 담금질

친구 다섯 명이 함께 하는 검 강화 게임입니다. 휴대폰 브라우저에서 열고, 홈 화면에 설치하면 앱처럼 쓸 수 있어요.
게임 화면이 곧 단톡방이에요. "강화"라고 보내면 대장간지기 깍지가 검을 두드리고, 친구들의 결과와 채팅이 한 방에 모여요.
검을 +0에서 +20까지 두드리고, +20 검에 재료 검을 합성해 +21에 도전합니다.

단톡방에서 보낼 수 있는 말: `강화` `판매` `상급강화` `교체` `합성` `배틀` `배틀 (친구 이름)` `출석` `선물` `내 검` `확률` `랭킹` `도움말`.
버튼을 눌러도 똑같고, 다른 말은 친구들에게 그대로 전해져요. 말풍선 옆 갈색 숫자는 아직 안 읽은 사람 수예요.

- 서버: Python 3.11 이상, Flask, SQLite
- 화면: 설치형 웹앱(PWA). 빌드 과정과 외부 주소 요청이 없어요
- 검 60종과 +21 무기 12종의 그림은 이미지 파일 없이 코드가 그려요

목차: [혼자 바로 해 보기](#혼자-바로-해-보기) · [내 컴퓨터에서 켜 보기](#내-컴퓨터에서-켜-보기) · [PythonAnywhere에 올리기](#pythonanywhere에-올리기) · [친구 초대하기](#친구-초대하기) · [새 버전으로 바꾸기](#새-버전으로-바꾸기) · [백업과 되돌리기](#백업과-되돌리기) · [무료 앱 유지하기](#무료-앱-유지하기) · [문제가 생겼을 때](#문제가-생겼을-때) · [개발](#개발)

## 혼자 바로 해 보기

서버 없이 브라우저 안에서만 도는 버전도 있어요. 규칙과 확률은 똑같고, 친구 넷은 컴퓨터(이름에 "봇")가 맡아요.

```bash
python3 tools/make_solo.py        # dist/solo/index.html 파일 하나가 생겨요
```

이 파일을 브라우저로 열거나 웹에 올리면 가입 없이 바로 시작돼요. 기록은 여는 사람의 브라우저에 저장돼요. claude.ai 아티팩트로 올리고 `db`와 `user`를 켜면, 저장 권한이 있는 사람은 계정에도 저장돼요.
친구 다섯이 한 방에서 같이 하려면 아래의 서버 버전이 필요해요.

## 내 컴퓨터에서 켜 보기

```bash
cd damgeumjil
python3 -m venv .venv
. .venv/bin/activate              # 윈도우: .venv\Scripts\activate
pip install -r requirements.txt
APP_ENV=development python wsgi.py # 윈도우 PowerShell: $env:APP_ENV="development"; python wsgi.py
```

브라우저에서 `http://127.0.0.1:5000`을 엽니다. 개발용 초대 코드는 `dev-invite`, 관리자 코드는 `dev-admin`이에요.
이 코드들은 개발할 때만 통하고, 실제 서버는 이 값으로 켜지지 않아요.

## PythonAnywhere에 올리기

무료 계정으로 충분해요. 아래에서 `내아이디`는 PythonAnywhere 아이디로 바꿔 주세요.
사이트 메뉴 이름은 조금씩 바뀔 수 있어요.

### 1. 계정 만들기

1. <https://www.pythonanywhere.com> 에서 무료 계정(Beginner)을 만듭니다.
2. 아이디가 게임 주소가 돼요: `https://내아이디.pythonanywhere.com`

### 2. 파일 올리기

**방법 A. Git (추천: 나중에 업데이트가 쉬워요)**

위쪽 메뉴 **Consoles** → **Bash**를 열고 붙여 넣습니다.

```bash
git clone -b claude/eloquent-maxwell-vu7fax https://github.com/yuseunghogi-commits/game.git ~/game
```

다른 가지(branch)에 합쳤다면 `-b` 뒤의 이름만 바꾸면 돼요.

**방법 B. zip 파일**

1. GitHub에서 이 가지를 고르고 **Code → Download ZIP**으로 받습니다.
2. PythonAnywhere의 **Files** 탭에서 zip 파일을 올립니다.
3. Bash 콘솔에서 풀어 줍니다.

```bash
mkdir -p ~/game && unzip -o ~/올린파일이름.zip -d ~/unzipped && cp -r ~/unzipped/*/. ~/game/ && rm -r ~/unzipped
```

어느 방법이든 `~/game/damgeumjil` 폴더 안에 `wsgi.py`가 보이면 성공이에요.

```bash
ls ~/game/damgeumjil
```

### 3. 가상환경 만들기

같은 Bash 콘솔에서 실행합니다. 나온 파이썬 버전을 기억해 두세요. 3.11 이상이어야 해요.

```bash
cd ~/game/damgeumjil
python3 --version
python3 -m venv .venv
.venv/bin/pip install -r requirements.txt
```

### 4. 비밀값과 데이터베이스 만들기

```bash
.venv/bin/python tools/setup.py
```

이 명령이 하는 일은 두 가지예요.

- `instance/config.py`에 새 비밀값(`SECRET_KEY`, `INVITE_CODE`, `ADMIN_CODE`)을 만듭니다.
- `instance/game.db` 데이터베이스를 준비합니다.

화면에 나온 **초대 코드**는 친구에게, **관리자 코드**는 나만 알고 있으면 됩니다.
다시 보고 싶으면 `.venv/bin/python tools/setup.py show`를 실행하세요.
`instance` 폴더는 Git에 올라가지 않아요. 이 폴더의 내용을 채팅이나 GitHub에 올리지 마세요.

### 5. 웹 앱 만들기

1. **Web** 탭 → **Add a new web app** → **Next**
2. **Manual configuration**을 고릅니다. (Flask를 고르면 안 돼요)
3. 3단계에서 본 것과 **같은 파이썬 버전**을 고릅니다.

### 6. Web 탭 설정

| 항목 | 넣을 값 |
|---|---|
| Source code | `/home/내아이디/game/damgeumjil` |
| Working directory | `/home/내아이디/game/damgeumjil` |
| Virtualenv | `/home/내아이디/game/damgeumjil/.venv` |

**Static files**에는 한 줄을 추가합니다.

| URL | Directory |
|---|---|
| `/static/` | `/home/내아이디/game/damgeumjil/app/static` |

**Force HTTPS**는 켭니다. 로그인 쿠키가 https에서만 동작해요.

### 7. WSGI 파일

Web 탭의 **WSGI configuration file** 링크를 눌러 열고, 내용을 전부 지운 뒤 이것만 넣고 저장합니다.

```python
import sys

path = "/home/내아이디/game/damgeumjil"
if path not in sys.path:
    sys.path.insert(0, path)

from wsgi import application
```

### 8. 켜기

Web 탭의 초록색 **Reload** 버튼을 누르고 `https://내아이디.pythonanywhere.com`을 엽니다.
제목과 까치 깍지가 보이면 성공이에요. 안 보이면 [문제가 생겼을 때](#문제가-생겼을-때)를 봐 주세요.

## 친구 초대하기

1. 내가 먼저 들어가서 이름과 PIN 6자리를 정합니다.
2. **더보기 → 설정 → 관리자 되기**에 관리자 코드를 넣습니다.
3. 친구에게 주소와 초대 코드를 보냅니다. 정원은 5명이고, 자리가 차면 더 들어올 수 없어요.
4. 친구에게 **설정 → 홈 화면에 설치**도 알려 주세요. 아이폰은 꼭 사파리로 열어야 해요.

친구가 PIN을 잊으면 관리자가 **설정 → 친구 PIN 초기화**에서 새로 정해 줄 수 있어요. 그 친구의 다른 기기는 모두 로그아웃됩니다.
관리자가 한 일은 전부 단톡방에 올라가고, 관리자도 골드, 단계, 확률은 바꿀 수 없어요.

## 새 버전으로 바꾸기

게임 기록은 `instance` 폴더에만 있어요. **이 폴더만 지우지 않으면 기록은 그대로입니다.**

```bash
cd ~/game/damgeumjil
.venv/bin/python tools/backup.py          # 먼저 백업
git rev-parse --short HEAD                # 지금 버전 번호를 적어 두세요 (되돌릴 때 필요)
git pull
.venv/bin/pip install -r requirements.txt
```

그다음 Web 탭에서 **Reload**를 누릅니다. 접속해 있던 친구에게는 "새 버전" 버튼이 나타나요.

zip으로 올렸다면 새 zip으로 2단계(방법 B)의 명령을 다시 실행하면 됩니다. zip에는 `instance` 폴더가 없어서 기록을 덮어쓰지 않아요.

### 예전 버전으로 되돌리기

```bash
cd ~/game/damgeumjil
git checkout 적어둔번호
```

Web 탭에서 **Reload**를 누릅니다. 다시 최신으로 가려면 `git checkout claude/eloquent-maxwell-vu7fax`를 실행하고 Reload하세요.
zip을 쓴다면 예전 zip으로 2단계를 다시 하면 됩니다.

## 백업과 되돌리기

- 매일 첫 접속 때 자동으로 백업하고, 자동 백업은 최근 7개만 남깁니다. 위치는 `instance/backups`예요.
- 관리자는 **설정 → 백업 내려받기**로 파일을 받을 수 있어요. 가끔 받아 두면 안전해요. 이 파일에는 친구들의 이름과 암호화된 PIN이 들어 있으니 다른 사람에게 주지 마세요.
- 직접 만든 백업(`manual-…`)과 되돌리기 직전 저장본(`before-restore-…`)은 자동으로 지워지지 않아요. 필요 없으면 Files 탭에서 지우세요.

되돌리는 방법:

1. 친구들에게 잠깐 멈춰 달라고 하고, Web 탭에서 **Disable**(또는 끄기)을 누릅니다.
2. Bash 콘솔에서 실행합니다.

```bash
cd ~/game/damgeumjil
.venv/bin/python tools/backup.py list
.venv/bin/python tools/backup.py restore game-2026-03-10.db   # 목록에서 고른 이름
```

3. Web 탭에서 다시 켜고 **Reload**를 누릅니다.

되돌리기 직전의 상태도 먼저 저장되니, 잘못 골랐어도 다시 돌아올 수 있어요.

## 무료 앱 유지하기

무료 웹 앱은 쓰지 않으면 **1개월 뒤에 꺼집니다.** 게임 접속이 아니라 **주인이 직접 연장**해야 해요.

- 한 달에 한 번 PythonAnywhere에 로그인해서 **Web 탭**의 연장 버튼(예: *Run until 1 month from today*)을 누르세요.
- 휴대폰 달력에 3주마다 알림을 걸어 두면 편해요.
- 꺼졌더라도 파일과 기록은 남아 있어요. 로그인해서 연장하고 Reload하면 다시 열립니다.

## 문제가 생겼을 때

| 증상 | 확인할 것 |
|---|---|
| "Something went wrong" 화면 | Web 탭의 **Error log** 맨 아래를 보세요. |
| 로그에 `필수 설정이 없어서 시작하지 않아요` | 4단계 `tools/setup.py`를 실행했는지, WSGI 파일의 경로가 맞는지 보세요. |
| 로그에 `No module named 'flask'` | Virtualenv 경로와, 웹 앱의 파이썬 버전이 가상환경과 같은지 보세요. |
| 글자만 나오거나 화면이 멈춤 | Static files의 URL이 `/static/`이고 폴더가 `app/static`으로 끝나는지 보세요. |
| 로그인이 바로 풀림 | 주소가 `https://`로 시작하는지, Force HTTPS가 켜져 있는지 보세요. |
| 모두 로그아웃됨 | `instance/config.py`의 `SECRET_KEY`가 바뀌면 그래요. 다시 로그인하면 됩니다. |
| `여러 번 틀려서 잠시 잠겼어요` | 15분 기다리면 풀려요. PIN을 잊었다면 관리자가 초기화해 줄 수 있어요. |

## 개발

```bash
pip install -r requirements-dev.txt
python -m playwright install chromium     # 이미 크로미움이 있으면 CHROMIUM_PATH=/경로 로 대신할 수 있어요
sh tools/check.sh                         # 모든 테스트 (Node 20 이상 필요)
python tools/simulate.py                  # 확률 시뮬레이션
```

구조와 규칙은 [CLAUDE.md](CLAUDE.md), 만들면서 정한 것은 [DECISIONS.md](DECISIONS.md)에 있습니다.
게임 이름은 `app/config.py`의 `APP_NAME` 한 곳에서 바꿉니다.

## 저작권과 라이선스

- 검 이름, 이야기, 그림, 소리, 까치 깍지는 이 게임을 위해 새로 만든 것입니다.
