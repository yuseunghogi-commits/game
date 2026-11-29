# samples/

학교 시험지 PDF 3종(물리학, 통합사회2, 경제 — 각 6쪽)을 이 폴더에 넣으세요.
저작권 보호 문서이므로 `*.pdf` / 이미지는 git 에 올라가지 않도록 `.gitignore` 에 등록되어 있습니다.

- 양식 측정: `python -m app.tools.measure_samples`
- 왕복(골든) 테스트: `RUN_GOLDEN=1 python -m pytest -m golden -s`
