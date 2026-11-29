/* In-page half of the layout engine (driven from app/pipeline/layout.py via Playwright).
   1. renderMath()           KaTeX for every .m[data-tex]
   2. settle()               wait until every unicode-range font slice has loaded
   3. measureChoices()       natural width of every choice  → Python decides the layout
   4. applyChoices(d)        set data-layout on each .choices
   5. fixLabels()            written-question hanging indent, points that wrapped
   6. geometry()/measure()   column heights + block/part boxes → Python packs
   7. applyPlan(plan)        move blocks/fragments into absolutely positioned columns
   8. checkOverflow()        safety net: report anything that sticks out of a column
*/
(function () {
  const ER = (window.ER = {});
  const raf = () => new Promise((r) => requestAnimationFrame(() => requestAnimationFrame(r)));

  ER.renderMath = function () {
    let errors = [];
    document.querySelectorAll('.m[data-tex]').forEach((el) => {
      const tex = el.getAttribute('data-tex');
      try {
        katex.render(tex, el, {
          throwOnError: true,
          displayMode: el.classList.contains('md'),
          strict: 'ignore',
          output: 'html',
          trust: false,
        });
      } catch (e) {
        try {
          katex.render(tex, el, { throwOnError: false, displayMode: el.classList.contains('md'), strict: 'ignore', output: 'html' });
        } catch (e2) { el.classList.add('m-err'); }
        errors.push({ tex: tex, error: String(e && e.message || e).slice(0, 160) });
      }
    });
    return errors;
  };

  ER.settle = async function () {
    for (let i = 0; i < 12; i++) {
      await document.fonts.ready;
      await raf();
      const pending = [...document.fonts].some((f) => f.status === 'loading');
      if (!pending && document.fonts.status === 'loaded') break;
    }
    // images (PNG fallbacks)
    await Promise.all([...document.images].map((img) => img.complete ? null : new Promise((r) => { img.onload = img.onerror = r; })));
    await raf();
    return true;
  };

  ER.measureChoices = function () {
    return [...document.querySelectorAll('#measure .choices')].map((c) => {
      const cs = getComputedStyle(c);
      return {
        id: c.dataset.cid,
        avail: c.getBoundingClientRect().width,
        em: parseFloat(cs.fontSize),
        widths: [...c.querySelectorAll(':scope > .ch')].map((ch) => ch.getBoundingClientRect().width),
      };
    });
  };

  ER.applyChoices = function (decisions) {
    document.querySelectorAll('#measure .choices').forEach((c) => {
      const d = decisions[c.dataset.cid] || 'col';
      c.classList.remove('measure');
      c.dataset.layout = d;
      c.style.setProperty('--n', c.querySelectorAll(':scope > .ch').length);
    });
  };

  ER.fixLabels = function () {
    // Written questions: the label ("서답형3.") is wider than the normal hanging indent.
    document.querySelectorAll('#measure .blk.q.written').forEach((b) => {
      const num = b.querySelector('.qnum');
      if (!num) return;
      const w = num.getBoundingClientRect().width;
      const em = parseFloat(getComputedStyle(b).fontSize);
      b.style.setProperty('--qnum-w', (w + 0.4 * em) + 'px');
    });
    // Points that do not fit on the last line go to their own line, right-aligned.
    let changed = 0;
    document.querySelectorAll('#measure .pts:not(.r)').forEach((p) => {
      p.classList.remove('own-line');
    });
    document.querySelectorAll('#measure .pts:not(.r)').forEach((p) => {
      const mark = p.previousElementSibling;
      if (!mark || !mark.classList.contains('pts-mark')) return;
      const a = mark.getBoundingClientRect(), b = p.getClientRects()[0];
      if (b && b.top > a.top + a.height * 0.5) { p.classList.add('own-line'); changed++; }
    });
    return changed;
  };

  ER.geometry = function () {
    const out = {};
    const p1 = document.querySelector('#geo .page.first .col-l');
    const p2 = document.querySelector('#geo .page.rest .col-l');
    out.first_col_h = p1.getBoundingClientRect().height;
    out.col_h = p2.getBoundingClientRect().height;
    out.col_w = p1.getBoundingClientRect().width;
    const probe = document.querySelector('#geo .gap-probe');
    out.q_gap = probe.getBoundingClientRect().height;
    document.getElementById('geo').remove();
    return out;
  };

  ER.measure = function () {
    return [...document.querySelectorAll('#measure .blk')].map((b) => {
      const br = b.getBoundingClientRect();
      const parts = [...b.querySelectorAll(':scope > .part')].map((p) => {
        const r = p.getBoundingClientRect();
        return { top: r.top - br.top, bottom: r.bottom - br.top, keep: p.dataset.keep === '1' };
      });
      return {
        id: b.dataset.id,
        section: b.dataset.section || 'exam',
        height: br.height,
        parts: parts,
        keep_with_next: b.dataset.kwn === '1',
      };
    });
  };

  function makePage(tplId, n, total) {
    const tpl = document.getElementById(tplId);
    const page = tpl.content.firstElementChild.cloneNode(true);
    page.querySelectorAll('.pg-n').forEach((e) => (e.textContent = n));
    page.querySelectorAll('.pg-t').forEach((e) => (e.textContent = total));
    return page;
  }

  ER.applyPlan = function (plan) {
    const blocks = {};
    document.querySelectorAll('#measure .blk').forEach((b) => {
      blocks[b.dataset.id] = { el: b, parts: [...b.querySelectorAll(':scope > .part')] };
    });
    const host = document.getElementById('pages');
    plan.forEach((sec) => {
      sec.pages.forEach((pg, pi) => {
        const page = makePage(pi === 0 ? sec.tpl_first : sec.tpl_rest, pi + 1, sec.total);
        pg.cols.forEach((frags, ci) => {
          const col = page.querySelector(ci === 0 ? '.col-l' : '.col-r');
          frags.forEach((f) => {
            const src = blocks[f.id];
            let el;
            if (f.whole) {
              el = src.el;
            } else {
              el = src.el.cloneNode(false);
              el.classList.add('frag');
              el.dataset.id = f.id + '#' + f.start;
              for (let i = f.start; i <= f.end; i++) el.appendChild(src.parts[i]);
            }
            el.style.top = f.y + 'px';
            if (f.bottom) { el.style.top = 'auto'; el.style.bottom = '0px'; }
            col.appendChild(el);
          });
        });
        host.appendChild(page);
      });
    });
    const m = document.getElementById('measure');
    if (m) m.remove();
    return host.children.length;
  };

  ER.checkOverflow = function () {
    const issues = [];
    document.querySelectorAll('#pages .col').forEach((col, i) => {
      const cr = col.getBoundingClientRect();
      [...col.children].forEach((b) => {
        const r = b.getBoundingClientRect();
        if (r.bottom > cr.bottom + 1.5) issues.push({ col: i, id: b.dataset.id, over: r.bottom - cr.bottom });
      });
    });
    return issues;
  };
})();
