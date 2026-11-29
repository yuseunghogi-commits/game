/* Exam Restyler UI — vanilla JS. */
(function () {
  'use strict';
  const $ = (s, el = document) => el.querySelector(s);
  const $$ = (s, el = document) => [...el.querySelectorAll(s)];
  const esc = (s) => String(s ?? '').replace(/[&<>"']/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]));
  const ALLOWED = /\.(pdf|jpe?g|png|webp|heic|heif|bmp|tiff?)$/i;
  const STEP_ORDER = ['ingest', 'extract', 'merge', 'figures', 'answers', 'render', 'qa'];
  const STEP_LABELS = { ingest: '파일 읽기·보정', extract: '문제 추출', merge: '문항 정리', figures: '그림 다시 그리기', answers: '정답 풀기', render: 'PDF 조판', qa: '비교 이미지' };
  const STATUS_KO = { queued: '대기', running: '진행 중', done: '완료', error: '오류', interrupted: '중단됨' };

  let files = [];          // [{file, key}]
  let health = null;
  let currentJob = null;   // job id shown in the panel
  let es = null;           // EventSource
  let startedAt = null;
  let timer = null;
  let stepsSeen = new Set();

  // ------------------------------------------------------------ health / settings
  async function loadHealth() {
    try {
      health = await (await fetch('/api/health')).json();
      const h = $('#health');
      if (health.claude.ok) {
        h.textContent = `claude ${health.claude.version || ''} · 동시 호출 ${health.concurrency}`;
        h.classList.remove('bad');
      } else {
        h.textContent = 'claude 사용 불가: ' + (health.claude.error || '');
        h.classList.add('bad');
      }
      if (health.api_key_problem) {
        const b = $('#apikey-warning');
        b.textContent = health.api_key_problem;
        b.hidden = false;
      }
    } catch (e) {
      $('#health').textContent = '서버에 연결할 수 없습니다';
    }
    updateGenerate();
  }

  async function loadSettings() {
    try {
      const s = await (await fetch('/api/settings')).json();
      setHeader(s);
    } catch (e) { /* ignore */ }
  }

  function getHeader() {
    const f = $('#header-form');
    const v = (n) => f.elements[n].value.trim();
    return {
      school_year: v('school_year'), exam_name: v('exam_name'), grade: v('grade'), subject: v('subject'),
      target_classes: v('target_classes'), exam_date: f.elements.exam_date.value, period: v('period'),
      paper: (f.querySelector('input[name=paper]:checked') || {}).value || 'B4',
      ai_solve: f.elements.ai_solve.checked, include_answer_page: f.elements.include_answer_page.checked,
    };
  }

  function setHeader(h) {
    const f = $('#header-form');
    for (const k of ['school_year', 'exam_name', 'grade', 'subject', 'target_classes', 'exam_date', 'period']) {
      if (h[k] !== undefined && f.elements[k]) f.elements[k].value = h[k] ?? '';
    }
    if (h.paper) { const r = f.querySelector(`input[name=paper][value="${h.paper}"]`); if (r) r.checked = true; }
    if (h.ai_solve !== undefined) f.elements.ai_solve.checked = !!h.ai_solve;
    if (h.include_answer_page !== undefined) f.elements.include_answer_page.checked = !!h.include_answer_page;
  }

  // ------------------------------------------------------------ files
  function addFiles(list) {
    let skipped = [];
    for (const file of list) {
      if (!ALLOWED.test(file.name)) { skipped.push(file.name); continue; }
      files.push({ file, key: Math.random().toString(36).slice(2) });
    }
    if (skipped.length) alert('지원하지 않는 형식이라 제외했습니다:\n' + skipped.join('\n'));
    renderFiles();
  }

  function fmtSize(n) {
    if (n > 1048576) return (n / 1048576).toFixed(1) + ' MB';
    return Math.max(1, Math.round(n / 1024)) + ' KB';
  }

  function renderFiles() {
    const ol = $('#file-list');
    ol.innerHTML = files.map((f, i) => `
      <li draggable="true" data-i="${i}">
        <span class="handle" title="끌어서 순서 바꾸기">⋮⋮</span>
        <span class="num">${i + 1}</span>
        <span class="name" title="${esc(f.file.name)}">${esc(f.file.name)}</span>
        <span class="size">${fmtSize(f.file.size)}</span>
        <button class="icon" data-act="up" title="위로">↑</button>
        <button class="icon" data-act="down" title="아래로">↓</button>
        <button class="icon" data-act="del" title="빼기">✕</button>
      </li>`).join('');
    updateGenerate();
  }

  function moveFile(from, to) {
    if (to < 0 || to >= files.length || from === to) return;
    const [x] = files.splice(from, 1);
    files.splice(to, 0, x);
    renderFiles();
  }

  function setupFiles() {
    const drop = $('#drop');
    const input = $('#file-input');
    drop.addEventListener('click', (e) => { if (e.target !== input) { e.preventDefault(); input.click(); } });
    drop.addEventListener('keydown', (e) => { if (e.key === 'Enter' || e.key === ' ') { e.preventDefault(); input.click(); } });
    input.addEventListener('change', () => { addFiles(input.files); input.value = ''; });
    ['dragenter', 'dragover'].forEach((t) => drop.addEventListener(t, (e) => {
      if (e.dataTransfer && [...e.dataTransfer.types].includes('Files')) { e.preventDefault(); drop.classList.add('over'); }
    }));
    ['dragleave', 'drop'].forEach((t) => drop.addEventListener(t, () => drop.classList.remove('over')));
    drop.addEventListener('drop', (e) => { e.preventDefault(); if (e.dataTransfer.files.length) addFiles(e.dataTransfer.files); });

    const ol = $('#file-list');
    ol.addEventListener('click', (e) => {
      const b = e.target.closest('button[data-act]');
      if (!b) return;
      const i = +b.closest('li').dataset.i;
      if (b.dataset.act === 'up') moveFile(i, i - 1);
      if (b.dataset.act === 'down') moveFile(i, i + 1);
      if (b.dataset.act === 'del') { files.splice(i, 1); renderFiles(); }
    });
    let dragFrom = null;
    ol.addEventListener('dragstart', (e) => {
      const li = e.target.closest('li'); if (!li) return;
      dragFrom = +li.dataset.i; li.classList.add('dragging');
      e.dataTransfer.effectAllowed = 'move';
      e.dataTransfer.setData('text/plain', String(dragFrom));
    });
    ol.addEventListener('dragend', () => { dragFrom = null; $$('#file-list li').forEach((l) => l.classList.remove('dragging', 'drop-before')); });
    ol.addEventListener('dragover', (e) => {
      if (dragFrom === null) return;
      e.preventDefault();
      $$('#file-list li').forEach((l) => l.classList.remove('drop-before'));
      const li = e.target.closest('li'); if (li) li.classList.add('drop-before');
    });
    ol.addEventListener('drop', (e) => {
      if (dragFrom === null) return;
      e.preventDefault();
      const li = e.target.closest('li');
      let to = li ? +li.dataset.i : files.length - 1;
      if (to > dragFrom) to -= 1;
      moveFile(dragFrom, Math.max(0, to));
    });
  }

  function updateGenerate() {
    const ok = files.length > 0 && health && health.claude.ok && !health.api_key_problem;
    $('#generate').disabled = !ok;
    $('#gen-note').textContent = !files.length ? '파일을 먼저 올려 주세요' : (health && !health.claude.ok ? 'claude CLI 를 사용할 수 없습니다' : '');
  }

  // ------------------------------------------------------------ jobs
  async function generate() {
    const btn = $('#generate');
    btn.disabled = true;
    $('#gen-note').textContent = '업로드 중…';
    const fd = new FormData();
    for (const f of files) fd.append('files', f.file, f.file.name);
    fd.append('header', JSON.stringify(getHeader()));
    try {
      const r = await fetch('/api/jobs', { method: 'POST', body: fd });
      const d = await r.json();
      if (!r.ok) throw new Error(d.detail || r.statusText);
      $('#gen-note').textContent = '';
      await openJob(d.id, true);
      loadJobs();
    } catch (e) {
      $('#gen-note').textContent = '실패: ' + e.message;
    } finally {
      updateGenerate();
    }
  }

  async function loadJobs() {
    try {
      const jobs = await (await fetch('/api/jobs')).json();
      $('#jobs-body').innerHTML = jobs.length ? jobs.map((j) => `
        <tr data-id="${j.id}" class="${j.id === currentJob ? 'current' : ''}">
          <td>${esc((j.created_at || '').replace('T', ' ').slice(0, 16))}</td>
          <td>${esc(j.header.school_year)} ${esc(j.header.exam_name)} · ${esc(j.title)}<br><span class="muted">${esc(j.files.map((f) => f.name).join(', '))}</span></td>
          <td><span class="pill ${j.status}">${STATUS_KO[j.status] || j.status}</span></td>
          <td>${j.pages_out ?? ''}</td>
          <td class="acts">
            <button class="small" data-open="${j.id}">열기</button>
            ${j.has_pdf ? `<a class="button small" href="/api/jobs/${j.id}/pdf">PDF</a>` : ''}
          </td>
        </tr>`).join('') : '<tr><td colspan="5" class="muted">아직 작업이 없습니다</td></tr>';
    } catch (e) { /* ignore */ }
  }

  async function openJob(id, fresh) {
    currentJob = id;
    if (es) { es.close(); es = null; }
    stepsSeen = new Set();
    $('#job-panel').hidden = false;
    $('#log').innerHTML = '';
    $('#result').hidden = true;
    $('#error-box').hidden = true;
    $('#wait-banner').hidden = true;
    $('#resume-box').hidden = true;
    $('#active-calls').innerHTML = '';
    renderSteps();
    const d = await (await fetch(`/api/jobs/${id}`)).json();
    $('#job-title').textContent = `${d.header.school_year} ${d.header.exam_name} · ${d.title}`;
    if (!fresh) setHeader(d.header);
    showStatus(d.status);
    if (d.status === 'running' || d.status === 'queued') {
      startedAt = Date.now();
      connect(id);
    } else {
      showFinished(d);
    }
    $('#job-panel').scrollIntoView({ behavior: 'smooth', block: 'start' });
    loadJobs();
  }

  function showStatus(st) {
    const p = $('#job-status');
    p.className = 'pill ' + st;
    p.textContent = STATUS_KO[st] || st;
  }

  function renderSteps(active) {
    $('#steps').innerHTML = STEP_ORDER.map((s) => {
      const cls = s === active ? 'active' : stepsSeen.has(s) ? 'done' : '';
      return `<li class="${cls}">${STEP_LABELS[s]}</li>`;
    }).join('');
  }

  function log(msg, level) {
    const li = document.createElement('li');
    li.className = level || '';
    li.textContent = `${new Date().toLocaleTimeString()}  ${msg}`;
    $('#log').appendChild(li);
    $('#log').scrollTop = 1e9;
  }

  function tick() {
    if (!startedAt) return;
    const s = Math.round((Date.now() - startedAt) / 1000);
    $('#elapsed').textContent = `· ${Math.floor(s / 60)}분 ${s % 60}초`;
  }

  function connect(id) {
    if (timer) clearInterval(timer);
    timer = setInterval(tick, 1000);
    es = new EventSource(`/api/jobs/${id}/events`);
    let curStep = null;
    es.onmessage = (m) => {
      const ev = JSON.parse(m.data);
      switch (ev.type) {
        case 'queued': showStatus('queued'); $('#step-label').textContent = '대기 중'; break;
        case 'started': showStatus('running'); startedAt = ev.ts * 1000; log(ev.mode === 'render' ? '다시 렌더링 시작' : '작업 시작'); break;
        case 'step':
          if (curStep) stepsSeen.add(curStep);
          curStep = ev.step; renderSteps(curStep);
          $('#step-label').textContent = ev.step_label; $('#step-count').textContent = ''; $('#bar-fill').style.width = '0';
          log(ev.step_label);
          break;
        case 'progress':
          $('#step-label').textContent = ev.step_label;
          $('#step-count').textContent = `${ev.current}/${ev.total}`;
          $('#bar-fill').style.width = (ev.total ? (100 * ev.current / ev.total) : 0) + '%';
          $('#step-msg').textContent = ev.message || '';
          if (ev.message) log(`${ev.step_label}: ${ev.message}`);
          break;
        case 'claude':
          $('#active-calls').innerHTML = (ev.active || []).map((a) => `<span>Claude · ${esc(a)}</span>`).join('');
          if (ev.state === 'start') $('#wait-banner').hidden = true;
          break;
        case 'wait': $('#wait-banner').textContent = ev.message; $('#wait-banner').hidden = false; break;
        case 'log': log(ev.message, ev.level); break;
        case 'inferred':
          if (!$('#header-form').elements.subject.value.trim()) {
            $('#header-form').elements.subject.value = ev.subject;
            $('#subject-hint').textContent = '자동 인식됨';
          }
          break;
        case 'done':
          if (curStep) stepsSeen.add(curStep); renderSteps();
          es.close(); es = null; clearInterval(timer);
          log(`완료 — ${ev.pages}쪽, Claude 호출 ${ev.calls}회, ${Math.round(ev.seconds)}초`);
          refreshJob(id);
          break;
        case 'error':
          es.close(); es = null; clearInterval(timer);
          refreshJob(id);
          break;
      }
    };
    es.onerror = () => { /* browser retries automatically */ };
  }

  async function refreshJob(id) {
    const d = await (await fetch(`/api/jobs/${id}`)).json();
    showStatus(d.status);
    showFinished(d);
    loadJobs();
  }

  function showFinished(d) {
    $('#active-calls').innerHTML = '';
    $('#wait-banner').hidden = true;
    if (d.status === 'error' || d.status === 'interrupted') {
      $('#error-box').textContent = d.error || '오류가 발생했습니다';
      $('#error-box').hidden = false;
      $('#resume-box').hidden = false;
      $('#step-label').textContent = d.status === 'error' ? '오류로 멈춤' : '중단됨';
    }
    if (d.has_pdf) {
      $('#result').hidden = false;
      $('#pdf-link').href = `/api/jobs/${d.id}/pdf`;
      $('#pdf-view').href = `/api/jobs/${d.id}/pdf?inline=true`;
      if (d.status === 'done') {
        $('#step-label').textContent = '완료';
        $('#bar-fill').style.width = '100%';
        $('#step-msg').textContent = '';
        STEP_ORDER.forEach((s) => stepsSeen.add(s)); renderSteps();
      }
    }
    if (d.report) renderReport(d.report, d.qa || []);
  }

  // ------------------------------------------------------------ report
  function table(headers, rows) {
    if (!rows.length) return '<div class="empty">없음</div>';
    return `<table><thead><tr>${headers.map((h) => `<th>${h}</th>`).join('')}</tr></thead><tbody>${rows.map((r) => `<tr>${r.map((c) => `<td>${c}</td>`).join('')}</tr>`).join('')}</tbody></table>`;
  }

  const FIG_STATUS = {
    svg_verified: ['<span class="okc">SVG (검증 통과)</span>'],
    svg_unverified: ['SVG (검증 안 함)'],
    png_fallback: ['<span class="bad">원본 이미지 사용</span>'],
    png_kind: ['원본 이미지 (그림/사진 종류)'],
    missing: ['<span class="bad">누락</span>'],
  };

  function renderReport(r, qa) {
    const c = r.counts || {};
    const st = r.stats || {};
    const fall = (r.figures || []).filter((f) => f.status.startsWith('png') || f.status === 'missing');
    $('#summary').innerHTML = [
      [c.mc_count ?? 0, `선택형 (배점 ${c.mc_points ?? 0})`],
      [c.written_count ?? 0, `서답형 (배점 ${c.written_points ?? 0})`],
      [`${st.pages_in ?? '?'}→${st.pages_out ?? '?'}`, '원본 → 결과 쪽수'],
      [(r.figures || []).length, `그림 (원본 이미지 ${fall.length})`],
      [(r.uncertain || []).length, '확인 필요 글자 ⟦?⟧'],
      [st.claude_calls ?? 0, `Claude 호출 · ${Math.round(st.total_seconds || 0)}초`],
    ].map(([v, l]) => `<div class="stat"><b>${esc(v)}</b><span>${esc(l)}</span></div>`).join('');

    const parts = [];
    parts.push('<h3>확인이 필요한 글자 (⟦?⟧)</h3>' + table(['문항', '글자', '앞뒤 문맥', '원본'],
      (r.uncertain || []).map((u) => [esc(u.question), `<b>${esc(u.char)}</b>`, esc(u.context), `${esc(u.source_file || '')} p${u.source_page ?? ''}`])));
    parts.push('<h3>그림</h3>' + table(['그림', '문항', '종류', '결과', '사유/문제점'],
      (r.figures || []).map((f) => [esc(f.id), esc(f.question), esc(f.kind), (FIG_STATUS[f.status] || [esc(f.status)])[0] + (f.rounds ? ` · 수정 ${f.rounds}회` : ''),
        esc(f.reason || (f.issues || []).join('; '))])));
    parts.push('<h3>배점이 없는 문항</h3>' + ((r.missing_points || []).length ? esc(r.missing_points.join(', ')) : '<div class="empty">없음</div>'));
    parts.push('<h3>번호 바꾸기 (원본 → 새 번호)</h3>' + table(['새 번호', '종류', '원본 번호', '원본 파일', '쪽'],
      (r.renumber_map || []).map((m) => [esc(m.new_label), m.kind === 'mc' ? '선택형' : '서답형', esc(m.source_number), esc(m.source_file || ''), esc(m.source_page ?? '')])));
    if ((r.answers || []).length) {
      const SRC = { answer_key: '정답표/표시', printed: '원본 표시', handwritten: '손글씨 표시(확인 필요)', ai: 'AI 추정' };
      parts.push('<h3>정답</h3>' + table(['문항', '정답', '배점', '출처'],
        r.answers.map((a) => [esc(a.label), esc(a.answer), esc(a.points ?? ''), esc(SRC[a.source] || a.source)])));
    }
    parts.push('<h3>경고</h3>' + ((r.warnings || []).length ? '<ul>' + r.warnings.map((w) => `<li>${esc(w)}</li>`).join('') + '</ul>' : '<div class="empty">없음</div>'));
    const steps = st.steps || {};
    parts.push('<h3>시간</h3>' + table(['단계', '초'], Object.entries(steps).map(([k, v]) => [esc(STEP_LABELS[k] || k), esc(v)])) +
      `<div class="muted">Claude 호출 ${st.claude_calls ?? 0}회 (실패 ${st.claude_failures ?? 0}), Claude 시간 합계 ${Math.round(st.claude_seconds || 0)}초, 전체 ${Math.round(st.total_seconds || 0)}초</div>`);
    if (qa.length) parts.push('<h3>원본 ↔ 결과 비교 이미지</h3><div class="qa">' + qa.map((u) => `<a href="${u}" target="_blank" rel="noopener"><img src="${u}" alt="" loading="lazy"></a>`).join('') + '</div>');
    $('#report-body').innerHTML = parts.join('');
  }

  // ------------------------------------------------------------ actions
  async function rerender() {
    if (!currentJob) return;
    const r = await fetch(`/api/jobs/${currentJob}/rerender`, {
      method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify({ header: getHeader() }),
    });
    const d = await r.json();
    if (!r.ok) { alert(d.detail || '실패'); return; }
    $('#result').hidden = true;
    startedAt = Date.now();
    connect(currentJob);
  }

  async function resume() {
    if (!currentJob) return;
    const r = await fetch(`/api/jobs/${currentJob}/resume`, { method: 'POST' });
    const d = await r.json();
    if (!r.ok) { alert(d.detail || '실패'); return; }
    $('#error-box').hidden = true;
    $('#resume-box').hidden = true;
    startedAt = Date.now();
    connect(currentJob);
  }

  function init() {
    setupFiles();
    $('#generate').addEventListener('click', generate);
    $('#rerender').addEventListener('click', rerender);
    $('#resume').addEventListener('click', resume);
    $('#refresh-jobs').addEventListener('click', loadJobs);
    $('#jobs-body').addEventListener('click', (e) => {
      const b = e.target.closest('button[data-open]');
      if (b) openJob(b.dataset.open, false);
    });
    $('#header-form').elements.subject.addEventListener('input', () => { $('#subject-hint').textContent = ''; });
    loadHealth();
    loadSettings();
    loadJobs();
  }
  init();
})();
