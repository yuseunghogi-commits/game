<!-- prompt: solve v1 -->
Solve this Korean high-school exam question carefully.

The question as transcribed (JSON):
{{ question_json }}

For figures and layout, open the original page image(s) with the Read tool:
{%- for p in pages %}
- {{ p }}
{%- endfor %}

Work it out step by step in your head, double-check, then return ONLY JSON (no prose, no code fences):
{"answer": "…", "explanation": "한두 문장의 핵심 풀이", "confidence": "high"|"medium"|"low"}

- 선택형: "answer" is the circled numeral of the correct choice, e.g. "③" (several only if the question asks
  for several).
- 서답형: a concise model answer in Korean; with sub-questions answer each: "(1) … (2) …".
  Math in LaTeX between $…$ with doubled backslashes inside JSON ("$\\sqrt{2gh}$").
- If the question cannot be solved from the given information, answer "" and confidence "low".
