# 시험지 변환기 (Exam Restyler)

문제집 사진, 다른 학교 시험지, 스캔 PDF 같은 **시험 문제 이미지/PDF** 를 넣으면 문제를 **글자 그대로** 옮겨 적고,
그림·그래프·표를 **깨끗한 벡터로 다시 그려서**, **인천포스코고등학교 중간·기말고사 양식의 인쇄용 PDF** 로 만들어 주는
내 노트북 전용 웹 앱입니다. 편집 화면 없이 **파일 올리기 → 머리말 입력 → 생성 → PDF 다운로드** 로 끝납니다.

- AI 작업은 모두 내 **Claude Max 구독**으로 로그인한 **Claude Code(`claude -p`)** 가 합니다. API 키나 유료 API 는 쓰지 않습니다.
- 인터넷은 `claude` 호출에만 씁니다. 글꼴·수식(KaTeX)·화면은 모두 이 폴더 안에 들어 있습니다.
- `http://127.0.0.1:8765` (내 컴퓨터) 에서만 열리고, 업로드·공유 기능은 없습니다.

> ⚠️ **샘플 시험지 미제공 상태로 만든 버전입니다.** 작업 지시서가 말한 `samples/` 의 학교 시험지 3종이 업로드되지 않아서,
> 양식 수치(여백·글자 크기·보기 상자 등)는 지시서 §5 의 설명대로 만들었습니다. 샘플을 넣고 맞추는 방법은 아래
> "샘플로 양식 맞추기" 와 `docs/style-notes.md` 를 보세요.

---

## 1. 준비물

| 항목 | 내용 |
|---|---|
| Windows 10/11 | RAM 8GB 이상 권장 |
| Python 3.11 이상 | https://www.python.org/downloads/windows/ — 설치할 때 **"Add python.exe to PATH"** 체크 |
| Claude Code | https://claude.ai/download 또는 PowerShell 에서 `irm https://claude.ai/install.ps1 \| iex` |
| Claude Max 로그인 | 명령 프롬프트에서 `claude` 실행 → `/login` → Max 계정으로 로그인 |
| 인터넷 | 처음 실행할 때 파이썬 패키지와 Chromium(약 150MB)을 내려받습니다 |

### claude 로그인 확인

명령 프롬프트(cmd)에서:

```
claude --version
claude -p "안녕이라고만 답해"
```

두 번째 명령이 답을 출력하면 준비 완료입니다. "로그인이 필요합니다/Invalid API key" 가 나오면 `claude` 를 실행해서 `/login` 하세요.

### ⚠️ ANTHROPIC_API_KEY 환경 변수 주의

`ANTHROPIC_API_KEY` 환경 변수가 설정되어 있으면 `claude` 가 **Max 구독이 아니라 API 사용량으로 과금**됩니다.
그래서 이 앱은 이 변수가 있으면 **시작하지 않고 한국어 오류를 보여 줍니다.** (또 안전장치로, `claude` 를 부를 때 이 변수를 지운 채로 실행합니다.)

지우는 법: **설정 → 시스템 → 정보 → 고급 시스템 설정 → 환경 변수** 에서 `ANTHROPIC_API_KEY` 를 삭제하고, 새 명령 프롬프트에서 다시 실행하세요.
(그 창에서만 잠깐 지우려면 `set ANTHROPIC_API_KEY=`)

## 2. 실행

**`run.bat` 을 더블클릭**하세요. 처음에는 몇 분 걸립니다.

1. 파이썬 가상환경(`.venv`)이 없으면 만들고
2. 필요한 패키지를 설치하고 (`pyproject.toml` 이 바뀌었을 때만 다시 설치)
3. Playwright Chromium 을 한 번 설치하고
4. 서버를 켜고 브라우저에서 `http://127.0.0.1:8765` 를 엽니다.

검은 창을 닫으면 앱이 꺼집니다. 시작할 때 `claude --version` 과 API 키 검사를 하고, 문제가 있으면 창에 이유를 보여 줍니다.

## 3. 사용법

1. **파일 올리기** — PDF, JPG, PNG, WEBP (HEIC 는 `pillow-heif` 가 설치되면 가능). 여러 개를 올리면 목록 순서대로 이어 붙입니다.
   목록에서 끌어서 순서를 바꾸거나 ↑↓ ✕ 로 정리하세요.
2. **시험지 머리말** — 학년도, 학기·고사명(예: 2학기 2차 고사), 학년, 과목, 해당 학년(예: 1학년 1~8반), 실시 일자, 교시, 용지(B4/A4).
   과목을 비워 두면 Claude 가 시험지에서 읽어 채웁니다. 마지막 입력값은 `settings.json` 에 저장되어 다음에 그대로 나옵니다.
   - **AI로 정답 풀기**(기본 꺼짐): 문항마다 Claude 가 풀어서 정답표에 "*AI 추정" 으로 표시합니다.
   - **정답표 페이지 포함**(기본 켜짐): 원본에 정답(정답 쪽, 표시된 정답)이 있거나 AI 로 풀었을 때 마지막에 "정답표" 쪽을 붙입니다.
     정답표 쪽은 시험지 쪽수 `[n/N]` 에 들어가지 않습니다.
3. **생성** — 진행 상황(단계, 쪽 k/n, 지금 실행 중인 Claude 호출)이 실시간으로 보입니다.
4. **PDF 다운로드** 와 **보고서**
   - 확인이 필요한 글자 ⟦?⟧: Claude 가 확신하지 못한 글자 (PDF 에는 그냥 그 글자로 들어갑니다 — 꼭 확인하세요)
   - 그림: SVG 로 다시 그렸는지, 원본 이미지를 정리해서 썼는지(그 이유)
   - 배점이 없는 문항, 번호 바꾸기 표(원본 번호 → 새 번호), 정답, 경고, 걸린 시간·Claude 호출 수
   - 원본 ↔ 결과 비교 이미지 (`jobs/<작업>/qa/compare_pXX.png`)
5. **머리말 반영해 다시 렌더링** — 과목·날짜·용지 등을 고친 뒤 누르면 **Claude 를 다시 부르지 않고** PDF 만 새로 만듭니다.
6. **이어서 실행** — 사용량 한도나 오류로 멈춘 작업을 이어서 합니다. 이미 끝난 쪽·그림은 다시 하지 않습니다.
7. **작업 목록** 에서 예전 작업을 열거나 PDF 를 다시 받을 수 있습니다.

## 4. 이렇게 동작합니다

1. **파일 읽기·보정**: PDF 는 쪽마다 200dpi 로 그림으로 바꾸고(한 번에 한 쪽만 메모리에), 사진은 회전(EXIF)·종이 사각형 원근 보정·조명 얼룩 제거·
   기울기 보정(0.3° 넘을 때만)·대비 보정을 합니다.
2. **문제 추출**: 쪽마다 `claude -p` 1회. 쪽 전체 + 확대한 조각 이미지를 읽고 지문·보기·선지·배점·표·그림 위치를 JSON 으로 돌려줍니다.
   형식이 틀리면 오류를 알려 주고 다시 받습니다(최대 2회). 손글씨는 무시합니다.
3. **문항 정리**: 쪽을 넘어간 문항을 이어 붙이고, 선택형 1..N → 서답형 1..M 순서로 번호를 다시 매기고, 배점 합계를 계산합니다.
4. **그림 다시 그리기**: 그림마다 잘라서 Claude 가 SVG(벡터)로 다시 그림 → 화면에 그려 원본과 비교 검증 → 다르면 고쳐서 다시(최대 2번) →
   그래도 다르면 원본 그림을 깨끗하게 정리해서 씁니다. 사진·삽화는 처음부터 원본 정리본을 씁니다. 표는 항상 진짜 표로 다시 만듭니다.
5. **조판**: 학교 양식(B4 2단, 표지 상자, <보기> 상자, 선지 자동 배치, 꼬리말 `[n/N]`)으로 배치해서 PDF 를 만듭니다.

Claude 호출은 동시에 최대 2개(`config.toml` 의 `concurrency`)입니다. 6쪽 시험지 기준 대략 쪽당 추출 1회 + 그림당 2~4회입니다.

## 5. 설정 (`config.toml`)

자주 바꿀 만한 것:

| 키 | 설명 |
|---|---|
| `[claude] concurrency` | 동시에 실행할 claude 호출 수 (기본 2) |
| `[claude] model`, `model_extract`, `model_figure`, `model_verify`, `model_solve` | 작업별 모델 (`""` = claude 기본값, 예: `"sonnet"`, `"opus"`) |
| `[claude] timeout_seconds`, `figure_timeout_seconds` | 호출 1회 제한 시간 |
| `[claude] rate_limit_max_wait_minutes` | 사용량 한도 때 자동으로 기다리는 최대 시간 (기본 300분) |
| `[ingest] dpi` | PDF 래스터 해상도 (기본 200) |
| `[figures] max_revisions`, `verify`, `raster_kinds` | 그림 검증/수정 횟수, 원본 이미지로 쓸 그림 종류 |
| `[layout] paper`, `a4_scale` | 기본 용지, A4 축소 비율 |
| `[school] …` | 학교 이름, 워드마크 글자, 저작권 문구, 마지막 확인사항 문구 |
| `[render] browser_channel` | Chromium 설치가 안 되면 `"msedge"` (윈도우 기본 Edge 사용) |

전체를 바꾸지 말고 같은 폴더에 `config.local.toml` 을 만들어 바꿀 값만 적어도 됩니다.

## 6. 글꼴 바꾸기 (함초롬바탕, HY 글꼴 등)

기본 글꼴은 무료 글꼴(OFL)인 **Noto Serif KR**(본문, 신명조 대용)과 **Noto Sans KR**(제목·번호, 견고딕/중고딕 대용)이며 앱 안에 들어 있습니다.
학교 시험지와 더 똑같이 하려면:

1. 쓰고 싶은 글꼴(예: 함초롬바탕, HY신명조, HY견고딕)을 **Windows 에 설치**합니다 (글꼴 파일 우클릭 → 설치).
2. `app/templates/exam.css` 맨 위 `:root` 의 글꼴 변수를 바꿉니다:
   ```css
   --font-body: '함초롬바탕', 'Noto Serif KR', 'KaTeX_Main', 'KaTeX_AMS', serif;
   --font-gothic: 'HY견고딕', 'Noto Sans KR', 'KaTeX_AMS', sans-serif;
   ```
3. 작업 화면에서 **다시 렌더링** 하면 바로 반영됩니다 (Claude 호출 없음).

설치된 글꼴은 이름으로 바로 쓸 수 있고, 없으면 다음 글꼴(Noto)로 넘어갑니다.

## 7. 문제 해결

| 증상 | 해결 |
|---|---|
| 창에 `[중단] 환경 변수 ANTHROPIC_API_KEY…` | 위 "API 키 주의" 대로 변수를 지우고 다시 실행 |
| `[중단] claude CLI 를 실행할 수 없습니다` | Claude Code 설치 후 새 명령 프롬프트에서 `claude --version` 확인 |
| "claude 로그인이 필요합니다" 오류 | `claude` 실행 → `/login` → Max 계정 로그인 후 **이어서 실행** |
| 노란 배너 "Claude 사용량 한도에 도달했습니다 … 까지 기다렸다가 자동으로 다시 시도" | **그대로 두면 됩니다.** 한도가 풀리는 시각까지 모든 호출이 함께 기다렸다가 자동으로 이어 갑니다. 창을 닫았다면 나중에 **이어서 실행** |
| `Playwright Chromium could not be installed` | `config.toml` 의 `[render]` 에 `browser_channel = "msedge"` |
| 포트 8765 사용 중 | 이미 켜져 있는 것입니다. 브라우저에서 http://127.0.0.1:8765 를 여세요. 또는 `run.bat --port 8766` |
| 글자 하나가 틀림 | 보고서의 ⟦?⟧ 목록 확인. 원본 사진이 흐리면 더 밝고 반듯하게 다시 찍어서 올리세요 |
| 그림이 "원본 이미지 사용" | 보고서의 사유 확인. 복잡한 그림은 `max_revisions` 를 늘리거나 `model_figure = "opus"` |
| 문항이 빠짐/중복 | 보고서 경고(번호 건너뜀/중복)를 확인하고 **이어서 실행** 전에 `jobs/<작업>/json/page_NNN.json` 을 지우면 그 쪽만 다시 추출합니다 |
| HEIC 사진이 안 열림 | `.venv\Scripts\pip install pillow-heif` 또는 JPG 로 바꿔서 올리기 |

작업마다 `jobs/<작업ID>/claude_log.jsonl` 에 모든 Claude 호출(시간, 성공 여부, 오류)이, 오류가 나면 `error.txt` 에 자세한 내용이 남습니다.

## 8. 샘플로 양식 맞추기 (해야 할 일)

1. 학교 시험지 PDF 3개(물리학·통합사회2·경제)를 `samples/` 에 넣습니다. (저작권 때문에 git 에는 올라가지 않게 해 두었습니다.)
2. `.venv\Scripts\python -m app.tools.measure_samples` → 쪽마다 여백·단 간격·굵은 줄 위치·본문 글자 크기 추정치가 나오고
   `samples/_pages/` 에 쪽 이미지가 생깁니다.
3. `app/templates/exam.css` 의 변수를 고치고 `docs/style-notes.md` 의 출처 칸을 실제 샘플 쪽으로 바꿉니다.
   `python -m app.tools.render_fixture --png` 로 결과를 바로 확인할 수 있습니다.
4. 실제 왕복 테스트: `set RUN_GOLDEN=1` 후 `.venv\Scripts\python -m pytest -m golden -s`
   (물리 1–2쪽 손 전사본 `tests/golden/physics_p1-2.txt` 를 만들면 글자 비교까지 합니다.)

## 9. 개발자용

```
.venv\Scripts\python -m pytest            # 단위 + 가짜 claude 로 전체 파이프라인 (실제 호출 없음, 약 40초)
.venv\Scripts\python -m app.tools.render_fixture physics --png      # 손으로 만든 예제로 양식만 렌더링
.venv\Scripts\python -m app.tools.run_job 시험.pdf --subject 물리학  # 웹 없이 명령줄로 전체 실행
.venv\Scripts\python -m app --no-browser --port 8765                # 서버만 실행
```

폴더 구조와 설계 결정은 `docs/architecture.md`, 양식 수치는 `docs/style-notes.md` 에 있습니다.

## 10. 저작권·개인 사용

이 앱은 개인 사용을 위한 것입니다. 만들어진 시험지에는 샘플과 같이 학교 저작권 문구가 들어갑니다.
업로드·공유 기능은 없고, 모든 파일은 이 폴더의 `jobs/` 안에만 저장됩니다.

포함된 글꼴: Noto Serif KR / Noto Sans KR (SIL Open Font License 1.1), KaTeX (MIT).
