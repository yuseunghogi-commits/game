// The rules and actions of app/rules.py and app/services.py for one browser, without a server.
// tests/test_solo.py replays the same random numbers through both and compares every answer.
import { won } from "./fmt.js";

const DAY = 86400, KST = 9 * 3600, FEED_PAGE = 150, FEED_KEEP = 200, RECENT = 12;
const CHAT_MAX = 300, CHAT_BURST = 8, CHAT_WINDOW = 10;
const STAGES = [0, 5, 10, 15, 19], STORY = [[1, 5], [5, 10], [10, 15], [15, 19], [19, 21]];
const stageOf = lv => STAGES.filter(s => lv >= s).length - 1;
export const kstDay = t => new Date((t + KST) * 1000).toISOString().slice(0, 10);
const nextReset = t => (Math.floor((t + KST) / DAY) + 1) * DAY - KST;
// Python rounds halves to the even neighbour.
const round = x => { const f = Math.floor(x), d = x - f; return d > 0.5 || (d === 0.5 && f % 2) ? f + 1 : f; };
const steps = (value, list, prefix) => list.filter(s => value >= s).map(s => `${prefix}_${s}`);

export class GameError extends Error {
  constructor(code, details = {}) { super(code); this.code = code; this.details = details; }
}

// random() gives numbers in [0, 1). state is plain JSON and is changed in place; load() swaps it.
export function createGame({ constants: C, messages, families, weapons, lines }, random, state) {
  const byId = new Map(families.map(f => [f.id, f])), monthly = new Map(weapons.map(w => [w.id, w]));
  const isHidden = id => !!(byId.get(id) || {}).hidden;
  const nameOf = (id, lv) => monthly.has(id) ? monthly.get(id).name : lv ? byId.get(id).names[lv - 1] : byId.get(id).base_name;
  let now = 0, me = null, ids = [], fresh = [];

  const say = { NOT_ENOUGH_GOLD: d => `골드가 ${won(d.required - d.owned)} 모자라요. 검을 팔거나 출석 골드를 받아 보세요.`,
    NOT_ENOUGH_SHARDS: d => `별조각이 ${won(d.required - d.owned)}개 모자라요. 매일 선물을 받으면 채워져요.`,
    BAD_MESSAGE: d => `메시지는 1자부터 ${d.max}자까지 보낼 수 있어요.` };
  const errorBody = e => ({ code: e.code, message: say[e.code] ? say[e.code](e.details) : messages[e.code], details: e.details });
  const stop = (code, details) => { throw new GameError(code, details); };

  // --- rules ---
  const uniform = spread => 1 - spread + 2 * spread * random();
  const jitter = (base, spread) => Math.max(1, round(base * uniform(spread)));
  function pick(items, weights = items.map(() => 1)) {
    let r = random() * weights.reduce((a, b) => a + b, 0);
    for (let i = 0; i < items.length; i++) { r -= weights[i]; if (r < 0) return items[i]; }
    return items[items.length - 1];
  }
  function odds(lv, fever) {
    const [base, , destroy] = C.BASE_ODDS[lv], tidy = x => Number(x.toFixed(6));
    const success = Math.min(base * C.SUCCESS_MULT * (fever ? C.FEVER_MULT : 1), 100 - destroy);
    return { success: tidy(success), keep: tidy(100 - destroy - success), destroy };
  }
  const basePrice = (lv, hidden) => lv < 1 ? 0 : !hidden ? C.SELL_NORMAL[lv] : C.SELL_HIDDEN[lv] || round(C.SELL_NORMAL[lv] * C.HIDDEN_SELL_MULT);
  function advancedTable(lv) {
    const levels = []; for (let t = lv + 1; t <= C.ADVANCED_MAX_LEVEL; t++) levels.push(t);
    const w = levels.map((_, i) => C.ADVANCED_WEIGHT_RATIO ** i), total = w.reduce((a, b) => a + b, 0);
    return levels.map((t, i) => [t, w[i] / total * 100]);
  }
  function winRate(mine, theirs) {
    if (mine === 21 || theirs === 21) return mine === theirs ? 0.5 : mine === 21 ? 1 : 0;
    const d = theirs - mine;
    return d >= 0 ? 0.5 ** (d + 1) : 1 - 0.5 ** (1 - d);
  }

  // --- reading the state ---
  const player = id => state.players.find(p => p.id === id);
  const active = (p = me) => p.swords[p.active_slot], stored = (p = me) => p.swords[3 - p.active_slot] || null;
  const fever = () => state.fever_until > now, day = () => kstDay(now);
  const daily = (p = me) => p.daily.day === day() ? p.daily : (p.daily = { day: day(), attended: 0, gifted: 0, battles: 0, break_shards: 0 });
  const cells = p => Object.entries(p.codex).reduce((n, [id, got]) => n + (byId.has(id) ? got.length : 0), 0);
  const lastEvent = () => state.next_event - 1;
  function sword(id, lv, at = null) {
    const w = monthly.get(id), f = w || byId.get(id);
    return { family: id, level: lv, name: nameOf(id, lv), title: f.title, group: f.group, hidden: isHidden(id), month: w ? w.month : null, story: w ? w.story : f.story[stageOf(lv)], art: f.art, level_at: at };
  }
  const full = s => s && sword(s.family_id, s.level, s.level_at);
  const card = (id, lv) => { const { family, level, name, hidden, month, art } = sword(id, lv); return { family, level, name, hidden, month, art }; };

  // --- changing the state ---
  const pay = (gold, shards, p = me) => { p.gold += gold; p.shards += shards; };
  function feed(kind, payload = {}, p = me) {
    const id = state.next_event++;
    state.events.push({ id, player_id: p.id, kind, at: now, payload });
    if (state.events.length > FEED_KEEP) state.events.splice(0, state.events.length - FEED_KEEP);
    ids.push(id);
  }
  const feedSword = (kind, family, level, more) => feed(kind, { family, level, sword: nameOf(family, level), ...more });
  function award(badge, p = me) {
    if (p.badges.some(b => b.badge === badge)) return;
    p.badges.push({ badge, at: now });
    feed("badge", { badge }, p);
    if (p === me) fresh.push(badge);
  }
  function issue(slot) {
    const hidden = random() < C.HIDDEN_RATE, live = families.filter(f => (f.start_at == null || now >= f.start_at) && (f.end_at == null || now < f.end_at));
    let pool = live.filter(f => !!f.hidden === hidden); if (!pool.length) pool = live;
    const f = pick(pool, pool.map(x => x.weight));
    me.swords[slot] = { family_id: f.id, level: 0, level_at: now };
    if (f.hidden) award("first_hidden");
    return sword(f.id, 0, now);
  }
  function reach(s, level, family = s.family_id) {
    const from = s.level;
    Object.assign(s, { level, family_id: family, level_at: now });
    if (me.best_level < level) { me.best_level = level; me.best_family = family; }
    const got = me.codex[family] || (me.codex[family] = []);
    if (!got.includes(level)) got.push(level);
    steps(level, [10, 15, 20, 21], "level").forEach(b => award(b));
    steps(cells(me), [10, 100, 300, 600, 1200], "codex").forEach(b => award(b));
    if (level <= 20 && byId.has(family) && got.length === 20) award("family_complete");
    if (isHidden(family) && from < 5 && level >= 5 && level < 10) feedSword("hidden", family, level);
  }
  // A host line, never one of the last five.
  function line(category) {
    const pool = lines[category], seen = me.recent.slice(0, 5).map(r => r.line), left = pool.filter(l => !seen.includes(l));
    return pick(left.length ? left : pool);
  }
  function need(gold, shards) {
    if (me.gold < gold) stop("NOT_ENOUGH_GOLD", { required: gold, owned: me.gold });
    if (me.shards < shards) stop("NOT_ENOUGH_SHARDS", { required: shards, owned: me.shards });
  }

  // --- actions ---
  const ACTIONS = {
    enhance() {
      const s = active(), level = s.level;
      if (level >= 20) stop("MAX_LEVEL");
      const cost = C.ENHANCE_COST[level]; need(cost, 0); pay(-cost, 0);
      const hot = fever(), o = odds(level, hot), r = random() * 100, outcome = r < o.success ? "success" : r < o.success + o.keep ? "keep" : "destroy";
      const result = { type: "enhance", outcome, from: level, to: level, cost, shards_gained: 0, fever_started: false, fever_applied: hot };
      if (outcome === "success") {
        reach(s, level + 1); result.to = level + 1;
        if (level + 1 >= 10) feedSword("success", s.family_id, level + 1);
        result.line = line(`success_${stageOf(level + 1)}`);
      } else if (outcome === "keep") {
        const tries = me.recent.filter(x => x.type === "enhance"), end = tries.findIndex(x => x.outcome !== "keep");
        result.line = line((end < 0 ? tries.length : end) >= 3 ? "keep_streak" : "keep");
      } else destroy(s, result);
      return result;
    },
    sell() {
      const { level, family_id: fam } = active();
      if (level < 1) stop("CANNOT_SELL_ZERO");
      const price = jitter(basePrice(level, isHidden(fam)), C.SELL_JITTER), old_sword = sword(fam, level);
      pay(price, 0);
      if (price > 1000000) feedSword("sell", fam, level, { price });
      const new_sword = issue(me.active_slot);
      return { type: "sell", outcome: "sold", from: level, to: 0, price, old_sword, new_sword, line: line(new_sword.hidden ? "new_hidden" : level >= 10 ? "sell_high" : "sell_low") };
    },
    advanced() {
      const s = active(), from = s.level;
      if (from >= C.ADVANCED_MAX_LEVEL) stop("ADVANCED_LEVEL_TOO_HIGH");
      const cost = C.ADVANCED_COST[from]; need(0, cost); pay(0, -cost);
      const table = advancedTable(from), to = pick(table.map(x => x[0]), table.map(x => x[1]));
      reach(s, to);
      if (to >= 10) feedSword("success", s.family_id, to, { advanced: true });
      return { type: "advanced", outcome: "success", from, to, shard_cost: cost, line: line(`success_${stageOf(to)}`) };
    },
    swap() {
      const from = active().level, other = stored(), slot = 3 - me.active_slot, issued = other ? null : issue(slot);
      me.active_slot = slot;
      return { type: "swap", outcome: issued ? "issued" : "swapped", from, to: issued ? 0 : other.level, new_sword: issued, line: line(issued && issued.hidden ? "new_hidden" : "swap") };
    },
    fusion() {
      const a = active(), m = stored();
      checkFusion(); need(C.SYNTH_GOLD, C.SYNTH_SHARDS); pay(-C.SYNTH_GOLD, -C.SYNTH_SHARDS);
      const material = sword(m.family_id, m.level), old_sword = sword(a.family_id, a.level);
      delete me.swords[3 - me.active_slot];
      const ok = random() * 100 < C.SYNTH_RATE[m.level];
      if (ok) { const w = pick(weapons.map(x => x.id)); reach(a, 21, w); feedSword("fusion_success", w, 21); }
      else feedSword("fusion_fail", a.family_id, 20, { material: m.level });
      return { type: "fusion", outcome: ok ? "success" : "fail", from: 20, to: ok ? 21 : 20, cost: C.SYNTH_GOLD, shard_cost: C.SYNTH_SHARDS, old_sword, material, line: line(ok ? "fusion_success" : "fusion_fail") };
    },
    battle({ mode, opponent_id: wanted } = {}) {
      if (mode !== "choose" && mode !== "auto") stop("BAD_REQUEST");
      checkBattle();
      if (state.fought.day !== day()) state.fought = { day: day(), n: {} };
      const mine = active(), my_level = mine.level, times = p => state.fought.n[`${me.id}:${p.id}`] || 0;
      if (mode === "auto") {
        const pool = state.players.filter(p => p !== me && active(p).level >= 1);
        if (!pool.length) stop("NO_OPPONENT");
        wanted = pick(pool.map(p => p.id), pool.map(p => 0.5 ** Math.abs(active(p).level - my_level) * 0.5 ** times(p)));
      }
      const foe = player(wanted);
      if (!foe || foe === me) stop("BAD_OPPONENT");
      const theirs = active(foe), foe_level = theirs.level;
      if (foe_level < 1) stop("OPPONENT_ZERO");
      daily().battles++;
      const rate = winRate(my_level, foe_level), won = random() < rate, winner = won ? me : foe, lost = won ? foe_level : my_level;
      const reward = jitter(C.BATTLE_REWARD[lost], C.REWARD_JITTER), upset = lost - (won ? my_level : foe_level) >= 3;
      pay(reward, 0, winner); winner.wins++; (won ? foe : me).losses++;
      state.fought.n[`${me.id}:${foe.id}`] = times(foe) + 1;
      if (!foe.bot) state.notices = [{ id: state.next_battle, defender: foe.id, challenger: me.id, won: !won, reward, my_level: foe_level, foe_level: my_level, at: now }, ...state.notices].slice(0, 200);
      state.next_battle++;
      feed("battle", { opponent: foe.name, won, my_level, foe_level, my_family: mine.family_id, foe_family: theirs.family_id, reward, upset });
      steps(winner.wins, [10, 50, 100], "wins").forEach(b => award(b, winner));
      if (upset) award("upset", winner);
      return { type: "battle", outcome: won ? "win" : "loss", mode, opponent: { id: foe.id, name: foe.name, sword: sword(theirs.family_id, foe_level) }, my_sword: sword(mine.family_id, my_level),
        win_rate: rate * 100, reward: won ? reward : 0, foe_reward: won ? 0 : reward, upset, line: line(won && upset ? "upset" : won ? "battle_win" : "battle_loss") };
    },
    attend: () => claim("attended", C.ATTENDANCE_GOLD, 0, "attend"),
    gift: () => claim("gifted", 0, C.DAILY_GIFT_SHARDS, "gift"),
    chat({ text } = {}) {
      text = typeof text === "string" ? text.replace(/\r\n/g, "\n").replace(/[^\n\P{C}]/gu, "").trim() : "";
      if (!text || [...text].length > CHAT_MAX) stop("BAD_MESSAGE", { max: CHAT_MAX });
      const mine = state.events.filter(e => e.player_id === me.id && e.kind === "chat").slice(-CHAT_BURST);
      if (mine.length === CHAT_BURST && mine[0].at > now - CHAT_WINDOW) stop("TOO_FAST");
      feed("chat", { text });
      return { type: "chat", outcome: "sent" };
    },
  };
  function destroy(s, result) {
    const { level, family_id: fam } = s;
    result.to = 0; result.old_sword = sword(fam, level);
    if (level >= 7) feedSword("destroy", fam, level);
    if (level >= 15) award("broke_15");
    const got = random() >= C.BREAK_SHARD_CHANCE ? 0 : Math.min(level * C.BREAK_SHARD_PER_LEVEL, Math.max(0, C.BREAK_SHARD_DAILY_CAP - daily().break_shards));
    pay(0, got); daily().break_shards += got; result.shards_gained = got;
    if (level >= C.FEVER_MIN_BREAK_LEVEL && !fever() && random() < C.FEVER_CHANCE) {
      state.fever_until = now + C.FEVER_SECONDS;
      if (++me.fever_triggers >= 5) award("fever_5");
      feed("fever", { minutes: Math.floor(C.FEVER_SECONDS / 60) });
      result.fever_started = true;
    }
    result.new_sword = issue(me.active_slot);
    result.line = line(result.fever_started ? "fever" : result.new_sword.hidden ? "new_hidden" : `destroy_${stageOf(level)}`);
  }
  function claim(column, gold, shards, type) {
    if (daily()[column]) stop("ALREADY_CLAIMED", { next_reset: nextReset(now) });
    daily()[column] = 1; pay(gold, shards);
    return { type, outcome: "claimed", gold, shards_gained: shards, line: line("attendance") };
  }
  function checkFusion() {
    if (active().level !== 20) stop("FUSION_NEEDS_20");
    if (!stored() || stored().level < C.SYNTH_MIN_MATERIAL) stop("FUSION_NEEDS_MATERIAL");
  }
  function checkBattle() {
    if (daily().battles >= C.BATTLES_PER_DAY) stop("BATTLE_LIMIT", { next_reset: nextReset(now) });
    if (active().level < 1) stop("MY_SWORD_ZERO");
  }

  // --- views ---
  function snapshot() {
    const a = active(), m = stored(), lv = a.level, hidden = isHidden(a.family_id), d = daily(), up = lv < 20, adv = lv < C.ADVANCED_MAX_LEVEL, base = basePrice(lv, hidden);
    const edge = k => base ? Math.max(1, round(base * k)) : 0;
    const why = f => { try { f(); return null; } catch (e) { const { code, message } = errorBody(e); return { code, message }; } };
    const blocked = {
      enhance: why(() => up ? need(C.ENHANCE_COST[lv], 0) : stop("MAX_LEVEL")), sell: why(() => lv < 1 && stop("CANNOT_SELL_ZERO")),
      advanced: why(() => adv ? need(0, C.ADVANCED_COST[lv]) : stop("ADVANCED_LEVEL_TOO_HIGH")), swap: null,
      fusion: why(() => { checkFusion(); need(C.SYNTH_GOLD, C.SYNTH_SHARDS); }), battle: why(checkBattle),
      attend: why(() => d.attended && stop("ALREADY_CLAIMED")), gift: why(() => d.gifted && stop("ALREADY_CLAIMED")),
    };
    if (blocked.enhance && blocked.enhance.code === "NOT_ENOUGH_GOLD") blocked.enhance.line = lines.no_gold[Math.floor(now / 60) % lines.no_gold.length];
    return {
      id: me.id, name: me.name, is_admin: false, gold: me.gold, shards: me.shards, wins: me.wins, losses: me.losses, best_level: me.best_level, active: full(a), stored: full(m),
      daily: { attended: !!d.attended, gifted: !!d.gifted, battles_left: C.BATTLES_PER_DAY - d.battles, battles_max: C.BATTLES_PER_DAY, break_shards: d.break_shards, break_shards_cap: C.BREAK_SHARD_DAILY_CAP, attend_gold: C.ATTENDANCE_GOLD, gift_shards: C.DAILY_GIFT_SHARDS, next_reset: nextReset(now) },
      season: state.season, fever_until: state.fever_until,
      next: { odds: up ? odds(lv, fever()) : null, cost: up ? C.ENHANCE_COST[lv] : null, sell_min: edge(1 - C.SELL_JITTER), sell_max: edge(1 + C.SELL_JITTER), confirm_sell: lv >= 15 || (hidden && lv >= 10),
        advanced_cost: adv ? C.ADVANCED_COST[lv] : null, advanced_table: adv ? advancedTable(lv).map(([level, w]) => ({ level, percent: Number(w.toFixed(2)) })) : [],
        fusion: { gold: C.SYNTH_GOLD, shards: C.SYNTH_SHARDS, min_material: C.SYNTH_MIN_MATERIAL, rate: m ? C.SYNTH_RATE[m.level] || 0 : 0 }, blocked },
    };
  }
  function events(after = 0) {
    return state.events.filter(e => e.id > after).slice(-FEED_PAGE).map(({ id, player_id, kind, at, payload }) => {
      const e = { id, player_id, name: player(player_id).name, kind, at, ...payload };
      for (const [key, level] of [["family", "level"], ["my_family", "my_level"], ["foe_family", "foe_level"]]) if (key in e) { e[key.replace("family", "card")] = card(e[key], e[level]); delete e[key]; }
      return e;
    });
  }
  const everything = after => ({ ok: true, me: snapshot(), events: events(after), fever_until: state.fever_until, server_now: now, last_event_id: lastEvent(),
    notices: state.notices.filter(n => n.defender === me.id).slice(0, 30).map(({ defender, ...n }) => ({ ...n, challenger: player(n.challenger).name })),
    members: state.players.map(p => ({ id: p.id, name: p.name, read: p.read_id, sword: card(active(p).family_id, active(p).level) })) });
  const VIEWS = {
    me: () => everything(),
    sync({ after = 0, read = 0, seen = 0 }) {
      if (seen) state.notices = state.notices.filter(n => n.defender !== me.id || n.id > seen);
      me.read_id = Math.max(me.read_id, Math.min(read, lastEvent()));
      return everything(after);
    },
    players: () => ({ ok: true, players: state.players.map(p => ({ id: p.id, name: p.name, is_me: p === me, is_admin: false, sword: full(active(p)), wins: p.wins, losses: p.losses,
      ...(p === me ? {} : { can_battle: active(p).level >= 1 && active().level >= 1, win_rate: winRate(active().level, active(p).level) * 100, reward: C.BATTLE_REWARD[active(p).level] || 0 }) })) }),
    player({ id }) {
      const p = player(id) || stop("NOT_FOUND");
      return { ok: true, player: { id: p.id, name: p.name, is_me: p === me, is_admin: false, active: full(active(p)), stored: full(stored(p)), best: p.best_family ? sword(p.best_family, p.best_level) : null,
        wins: p.wins, losses: p.losses, codex_cells: cells(p), badges: p.badges.map(b => ({ ...b })), ...(p === me ? { gold: p.gold, shards: p.shards } : {}) } };
    },
    ranking: () => ({ ok: true,
      enhance: [...state.players].sort((a, b) => active(b).level - active(a).level || active(a).level_at - active(b).level_at || a.id - b.id).map(p => ({ id: p.id, name: p.name, is_me: p === me, sword: full(active(p)) })),
      battle: state.players.filter(p => p.wins + p.losses).sort((a, b) => b.wins - a.wins || a.losses - b.losses || a.id - b.id).map(p => ({ id: p.id, name: p.name, is_me: p === me, wins: p.wins, losses: p.losses })) }),
    codex() {
      const list = families.map(f => {
        const have = me.codex[f.id] || [];
        return { id: f.id, title: have.length || !f.hidden ? f.title : "???", group: f.group, hidden: f.hidden, art: f.art, count: have.length, names: f.names.map((n, i) => have.includes(i + 1) ? n : null),
          story: f.story.map((s, i) => have.some(n => n >= STORY[i][0] && n < STORY[i][1]) ? s : null) };
      });
      const months = weapons.map(w => ({ id: w.id, month: w.month, art: w.art, name: me.codex[w.id] ? w.name : null, story: me.codex[w.id] ? w.story : null }));
      return { ok: true, families: list, weapons: months, count: list.reduce((n, f) => n + f.count, 0), total: list.length * 20, weapon_count: months.filter(w => w.name).length };
    },
    odds: () => ({ ok: true, fever: fever(), level: active().level, hidden: isHidden(active().family_id), sell_21: C.SELL_NORMAL[21], fusion: Object.entries(C.SYNTH_RATE).map(([k, v]) => ({ material: Number(k), percent: v })),
      table: C.BASE_ODDS.map((_, n) => ({ from: n, to: n + 1, cost: C.ENHANCE_COST[n], live: odds(n, false), fever: odds(n, true), sell: basePrice(n + 1, false), sell_hidden: basePrice(n + 1, true) })) }),
    hall: () => ({ ok: true, hall: [] }),
  };

  // --- the outside ---
  function enter(id, at) { me = player(id); now = at; ids = []; fresh = []; }
  return {
    get state() { return state; },
    load(next) { state = next; },
    errorBody,
    view(id, at, name, args = {}) { enter(id, at); return (VIEWS[name] || (() => stop("NOT_FOUND")))(args); },
    // Every check runs before the first change, so a refused action leaves the state as it was.
    act(id, at, name, args) {
      enter(id, at);
      const result = (ACTIONS[name] || (() => stop("NOT_FOUND")))(args);
      result.new_badges = fresh;
      if (result.type !== "chat") me.recent = [{ type: result.type, outcome: result.outcome, line: result.line }, ...me.recent].slice(0, RECENT);
      return { ok: true, result, me: snapshot(), server_now: now, last_event_id: lastEvent(), event_ids: ids };
    },
    join(name, at, extra = {}) {
      const p = { id: state.players.length + 1, name, gold: 0, shards: 0, active_slot: 1, best_level: 0, best_family: null, wins: 0, losses: 0, fever_triggers: 0, read_id: 0, swords: {}, daily: { day: "" }, codex: {}, badges: [], recent: [], ...extra };
      state.players.push(p); enter(p.id, at);
      pay(C.START_GOLD, 0); issue(1); feed("join");
      return p;
    },
  };
}
export const emptyState = () => ({ v: 1, rev: 0, season: 1, fever_until: 0, next_event: 1, next_battle: 1, players: [], events: [], notices: [], fought: { day: "", n: {} }, bots_at: 0 });
