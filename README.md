# PLANETARY GRID

행성 규모 에너지 기업 게임. 두 가지 모드가 있다.

- **간편 모드 (기본)** — 성장형 타이쿤. 지역 칸에 발전소(태양광 → 풍력 → 열발전 → 수력 → 핵분열 → 핵융합)를 짓고 레벨업해 수익을 키운다. 레벨 10·25·50·100…마다 출력 2배, 연구로 배수, 새 지역 열기, 수요 급증·부스트, 꺼 둔 동안의 오프라인 수익, 상장(명성 ★ 하나당 모든 수익 +10%)으로 재시작. 코드: `src/idle/core.ts`(규칙), `src/app/idle/app.ts`(화면).
- **상세 경영 모드** — 사업권·토지·계약·대출·송전망·고장까지 다루는 경영 시뮬레이션. 간편 모드 설정(⚙)이나 타이틀에서 전환한다. 아래 문서 대부분은 이 모드 설명이다.

- 기획 기준: `PLANETARY_GRID_Design_Baseline_1.0.md`, 결정 기록 `PLANETARY_GRID_Decision_Record_S05-S21.md`
- 기술: TypeScript 시뮬레이션 코어 + Three.js 화면, Windows 데스크톱 앱은 Tauri로 패키징

## 실행

### 브라우저 (개발)
```bash
npm install
npm run dev        # http://localhost:5173
npm test           # 시뮬레이션 테스트 (vitest)
npm run build      # 타입 검사 + 배포용 빌드 (dist/)
```
- 주소에 `?dev`를 붙이면 개발용 배속(60×, 600×)과 시작 파라미터가 열린다 (`src/app/main.ts` 참고).

### Windows 앱
- **자동 빌드**: 저장소에 push하면 GitHub Actions의 `Windows build` 워크플로가 설치 파일(NSIS `.exe`, `.msi`)을 만든다. Actions 실행 페이지의 Artifacts에서 내려받는다.
- **직접 빌드 (Windows PC)**: Node.js 22, Rust(stable), WebView2(Windows 10/11 기본 포함)를 설치한 뒤
  ```bash
  npm install
  npm run desktop:build   # src-tauri/target/release/bundle/ 에 설치 파일 생성
  npm run desktop:dev     # 개발 모드 창
  ```
- **주의 (cargo로 직접 빌드할 때)**: `npm run desktop:build`(= `tauri build`)를 쓰지 않고 `cargo build --release`만 하면 화면 파일이 exe에 들어가지 않아 `localhost` 연결 오류가 난다. 반드시 `--features tauri/custom-protocol`을 붙인다.
  ```bash
  npm run build && cd src-tauri && cargo build --release --target x86_64-pc-windows-gnu --features tauri/custom-protocol
  ```

## 조작
| 조작 | 방법 |
|---|---|
| 행성 회전·확대 | 끌기 · 마우스 휠 |
| 지역 선택 | 왼쪽 목록 또는 행성 위 지역 이름 |
| 일시정지 · 배속 | Space · 숫자 1–4 (1× = 실시간 1초당 게임 1분) |
| 화면 | 상단 탭: 지역 · 계약 · 재무 · 연구 · 자동화 · 계획 · 목표 |
| 시설 상세 | 시설 이름 클릭 또는 행성 위 시설 모형 클릭 |
| 지도 표시 | 왼쪽 아래: 기본 · 가격 · 환경 · 내 설비 |
| 빠른 저장 · 도움말 · 닫기 | F5 · F1 · Esc |
| 설정 | 상단 ⚙: 음량, 그래픽 품질, 언어(한국어/English beta), 긴급 자동 일시정지, 자동 저장 간격, 튜토리얼 다시 보기 |

## 첫 플레이 순서
처음 시작하면 **튜토리얼**이 화면 위쪽에 떠서 해당 버튼을 강조하며 안내한다 (지역 → 사업권 → 첫 발전소 → 배속 → 계약 → 첫 수익).
1. **새 게임**: 시나리오(빈손 창업 / 사업권 보유 / 소형 발전소 보유 / 사용자 지정), 난이도, 지도 크기(12·24·48·96개 지역)를 고른다.
2. **지역 선택** → **발전 사업권(소형)** 취득.
3. **소형 태양광(5일)** 또는 **소형 열발전(10일)** 건설. 부지는 자동 임대된다.
4. **계약** 화면에서 공급 여력 안의 **PPA**를 수락하면 수익이 안정된다.
5. 양쪽 지역에 **송전 사업권**을 얻고 이웃과 **송전선**을 이어, 시간대가 다른 지역의 저녁 피크에 판다.
6. 고장 전조(**점검 필요**)가 뜨면 예방 점검, 사업권·임대는 **자동화**로 갱신.

## 게임 시스템 요약
| 영역 | 내용 |
|---|---|
| 시간 | 고정 스텝 1분, 정산 15분, 게임년 120일(계절 30일). 배속은 스텝 수만 바꾼다 → 결정론 |
| 시장 | 가격 수용자(M4): 지역 수요와 기존 전력망 공급으로 가격 결정. 연속 가격 함수 + 부족 가산, 판매 한도 = 지역 수요 |
| 전력망 | 지역 허브 + 지역 간 송전선. 송전단 용량, 길이 비례 손실, 한 방향 흐름, 메리트 오더 배분 |
| 배분 순서 | 핵심 부하 → 계약 → 시장·저장 충전 → 잉여 저장 → 출력 제한 (같은 계층은 이행률 균등) |
| 시설 | 태양광·풍력·열발전·배터리·변전소, 소·중·대. 6단계 건설, 시운전 50% 출력 |
| 권리 | 발전·저장·송전·소매 사업권(120일, 유예 30일), 시설 부지 임대(갱신 +10%) 또는 매입(연 임대료 3배) |
| 계약 | PPA(지역 인도, 판매 한도 포함) · 직접 공급(고객 부하, 소매 사업권, 핵심 부하 가능). 위약금은 시장 전용이 이득이 되지 않게 설계 |
| 재무 | 원장(복식), 대출(원리금 균등), 지급불능 단계(경고 → 연체 → 구조조정 → 회생불능), 구제 옵션 |
| 사건 | 고장 전조 → 고장 → 자동 복구, 연료 가격, 수요 급변, 공급 충격(예고), 규제 변경(60일 전 통지) |
| 연구 | 13개 노드(발전·송전·저장·자동화·환경·건설), 최소 기간 있음. 발전 3단계 「핵분열 발전」이 핵분열 발전소를 해금 |
| 핵분열 발전 (후속 확장) | 기저 전원: 최소 출력 80%, 기동 6시간, 느린 램프, 저연료비, 건설 2배, 복구 2배, 폐기비 30% |
| 모듈 확장 (Q47) | 운영 중 시설에 모듈 최대 2개: 정격 +50%, 비용 55%, 공사 = 본 시설의 30%. 공사 중에도 기존 설비 운영 |
| 접속점 (S-08) | 지역 = 수요 허브(기본 접속점 80 MW) + 변전점(변전소마다). 새 시설은 여유 있는 접속점에 자동 연결. 변전점 고장은 그 변전점 시설만 정지 |
| 계획 건설 (Q32) | 여러 지역의 시설·송전선을 대기열에 담으면 자금·사업권·접속·동시 건설이 허락할 때 순서대로 자동 승인 |
| 긴급 복구 | 고장 난 시설·선로·허브의 남은 복구 기간을 절반으로 (복구비의 60% 추가, 고장당 1회). 핵심 부하 지역은 추천에 올라옴 |
| 긴급 경고 (S-21) | 핵심 부하 정전·대출 연체·사업권 정지·회생불능 → 경보음 + 자동 일시정지 (설정에서 끔) |
| 시설 실적 | 시설별 최근 30일 발전량·손익·가동률·이용률, 누적 순이익·건설비 회수율 |
| 저장 | 수동 3칸 + 자동 3칸(1·3·7일 간격, 가장 오래된 칸부터 덮어씀), 압축 보관, 파일 내보내기·가져오기 |
| 소리 | 외부 파일 없이 합성: 클릭·건설·준공·경고·경보음, 배경 앰비언트 |
| 자동화 | 추천 기본 + 정책별 자동 실행(갱신·점검·저장 조정), 예산·멱등·수동 고정 |
| 목표·기록 | 선택 목표 8개, 표준/사용자 지정 규칙 기록 분리 |

## 구조
| 경로 | 내용 |
|---|---|
| `src/sim/` | 시뮬레이션 코어 (DOM 없음, 헤드리스 테스트). `sim.ts`가 처리 순서, 나머지는 하위 시스템 |
| `src/sim/grid.ts` | 배분 알고리즘 (`Allocator`) |
| `src/world/terrain.ts` | 가상 행성 지형 (시뮬레이션과 화면이 같은 함수 사용) |
| `src/app/` | 화면: Three.js 행성(`globe.ts`), 시설 모형(`models.ts`), 화면 렌더(`views.ts`), 입력·루프(`main.ts`), 세이브 슬롯(`saves.ts`), 설정(`settings.ts`), 소리(`audio.ts`), 튜토리얼(`tutorial.ts`), 영어 표시(`i18n.ts`) |
| `src/sim/ops.ts` | 모듈 확장·긴급 복구·시설 실적 |
| `src-tauri/` | Windows 데스크톱 셸 (Tauri 2) |
| `tests/` | 불변식·결정론·저장·경제 테스트 |
| `assets/source/` | 디자이너 원본 에셋과 검토 기록 |

## 임시 요소와 한계
- 행성 지표·야간 불빛·시설 모형·효과음은 코드로 생성(디자이너 시안 색감 사용). 태양광·핵분열 카드는 임시 아이콘.
- 모든 수치는 [추후 밸런싱] 기준값. 자세한 확장 내용과 밸런스 점검 결과는 `docs/EXTENSIONS_1.1.md`.
- 영어 표시는 화면 문구를 사전으로 바꾸는 방식(beta)이라 일부 문장이 어색할 수 있다.
- AI 경쟁사(시장 M3)는 확정 결정(M4 가격 수용자 시장)과 충돌하므로 넣지 않았다.

## Yellow Rooms (3D interior prototype)

A separate page, independent of the game above: an empty, irregularly partitioned office interior with faded striped wallpaper, damp loop-pile carpet, a suspended acoustic ceiling and old fluorescent troffers. You explore it with a free spectator camera. All of its geometry and textures are generated in code. It is an original liminal space inspired by the general mood of Backrooms Level 0, not a reconstruction of the original. While you explore, the building rearranges itself out of sight (see *Spatial reconstruction* below).

```bash
npm run dev    # open http://localhost:5173/yellowrooms.html
```

| Control | Action |
|---|---|
| Click | Capture the mouse |
| W A S D | Move (fixed eye height; walls block you, `?noclip` to pass through) |
| Mouse | Look around |
| Esc | Release the mouse |

- Code: `src/yellowrooms/`. `layout.ts` has the floor plan, `textures.ts` the procedural textures, `lighting.ts` fixture placement and the light bake, `materials.ts` the shaders, `geometry.ts` the meshes, `camera.ts` the camera, and `main.ts` the renderer.
- URL options: `?view=x,z,yaw,pitch` sets the starting view, `?top` shows the floor plan from above, and `?nobloom` turns off bloom.
- Fixed viewpoints for before/after comparison (`src/yellowrooms/views.ts`): `?shot=main`, `partitions`, `arcade-entrance`, `arcade-center`, `pillars`, `dark`, `reverse`, plus `?top` for the plan. Fixture placement is seeded per room, so editing one area doesn't move the lights in others.
- Lighting: each room has its own brightness and tube age, so some rooms run noticeably dimmer and warmer. Flicker is baked with wall occlusion, so it never lights anything through a wall. Walls get corner and junction shading.
- Fixtures are recessed 6 cm into steel housings behind real openings in the ceiling grid.
- `docs/yellowrooms/before/` holds the same viewpoints as of commit `98e6e6d`, for comparison.
- Screenshots: `docs/yellowrooms/`, one per fixed viewpoint, plus `corner.png` (corner shading close-up), `fixture.png` (recessed fixtures), `floor-hole.png` and `unlit-edge.png`.

### Spatial reconstruction

The map is divided into 8×8 regions of 12.5 m. Each region holds its own walls, arches, pillars, floor holes and fixtures, and changes as a unit. The logical state (`src/yellowrooms/world/`) is kept separate from the meshes (`regions.ts`).

| Module | Role |
|---|---|
| `world/world.ts` | Regions, stable ids (`r{i}-{j}`), versions, persistence, history |
| `world/geom.ts` | Solid rule (walls joined or ≥ 0.9 m apart), occupancy grid, sealed-pocket check |
| `world/visibility.ts` | What the camera can see: rays across the view cone against the occupancy grid |
| `world/zones.ts` | Region connectivity graph, connected zones, zone-exit detection |
| `world/eligibility.ts` | When a region may change: out of sight ≥ 1.2 s, ≥ 2.5 m away, outside the player's zone, unlocked |
| `world/phenomena.ts` | Phenomenon definitions, context-aware selection, composition of overlapping phenomena |
| `world/generate.ts` | Procedural region generators and the repair loop that keeps every change rule-abiding |
| `world/director.ts` | Scheduling, waves, transactions (generate → prepare → commit), warnings |
| `lightfield.ts`, `regions.ts` | Incremental light patch, per-region mesh rebuilds, light cross-fades, wall motion in the shader |

- **Ordinary reconstruction:** a region you have seen and then lost sight of through movement or occlusion may be reshuffled. Coming back does not guarantee the same rooms.
- **Special phenomena:** these happen occasionally and are chosen among the ones that fit the moment:
  - `elongate`, `hollow`, `subdivide`, `colonnade`, `arcade`, `echo` (a copy of a room you've been in), `rewire` (re-cuts the connections between distant regions), and `dim`, all applied instantly while out of sight;
  - `drift` (a wall creeps in view) and `fade` (a slow light change), which are gradual.

  Overlapping phenomena combine: elongate + colonnade becomes a nave, hollow + subdivide becomes islands, and so on.
- **Large restructure:** this is rare. One architectural logic spreads over a large patch in waves, plus independent distant clusters. The player's zone waits until the player has left it entirely.
- **Persistence:** some results are permanent, some are reshuffled once you leave, some can be overwritten by later phenomena.
- **Warnings:** a light sag, a flicker, or an electrical sound that sometimes comes from the wrong side. They are unreliable, and some are false alarms.
- **URL options:**
  - `?seed=N` sets the seed (default 20190513);
  - `?fast=N` speeds up events;
  - `?still` disables spontaneous changes;
  - `?deterministic` does all work in the same frame (used by tests and screenshots);
  - `?debug` shows a region overlay.
- **Console hooks:** `__yr.trigger('hollow', ['r2-3'])`, `__yr.step(dt, n)`, `__yr.events()`, `__yr.topView(true)`.
- **Tests:** `tests/yellowrooms/reconstruction.test.ts`.
- **Screenshots:** `docs/yellowrooms/reconstruction/`.

### Spatial topology (non-Euclidean connections)

Where an opening leads is no longer decided by the geometry around it. Scattered through the map are about 9 (at most 16) **service passages**: short folded corridors with three lanes. The middle lane (B) can only be seen from inside the passage. Halfway along lane B is an invisible seam. Crossing it forward puts you in passage σ(p), and crossing it backward puts you in σ⁻¹(p), at the same local position, heading and velocity. Lane B and the two turns look and are lit identically in every passage (they use a shared light template, `PassageKit`). Because of that, the jump is pixel-identical: the measured difference is 0, and between two different passages at the same pose it is at most 25/255 on ≤ 0.03 % of the pixels, along a baseboard edge. There is no fade, no loading and no portal rendering.

- `world/topology.ts`: the permutation σ over passage ids, with the operations `swap`, `cycle`, `reverse`, `straighten` and `shuffle`. It is always a valid permutation. A passage that disappears is spliced out of its cycle.
- `world/passage.ts`: passage geometry in local coordinates, fitting, the seam test and `carry` (local pose transfer). `world/traverse.ts` handles crossing the seam while moving, and `world/collide.ts` handles collision (a 0.25 m circle).
- `world/setup.ts`: `repairLayout` (the 37 spacing defects of the starting layout → 0) and `seedPassages`, which places them outside the opening view, with a 3-cycle and two 2-cycles.
- Connected zones (`world/zones.ts` `logicalGraph`) include the passage links. Walking through a seam is not leaving the zone. The occupied zone, and every passage whose seam is close, is never relinked.
- A topology change can be applied on its own (`World.applyTopology`, with no geometry rebuild and no light patch) or with a region change. The phenomena are:
  - `relink`, `loop`, `reverse` and `straighten` (pure topology);
  - `bore` (cuts a new passage);
  - `duplicate` (a copy of a room including its passage pose, with a different identity);
  - `expand`/`compress` (a small mouth into a large hall, or the reverse);
  - `tangle` (large: several timed waves of reshuffles and new bores).

  Ordinary reshuffles also relink sometimes.
- Rendering:
  - The light fade is per texel. Every light change starts a fade from what is displayed now, so overlapping changes don't jump.
  - A drifting wall carries its floor shadow with it.
  - Distant regions are hidden after 0.5 s, and their GPU buffers are released after 30 s. Logical state stays. Disable this with `?nocull`. The destinations of the passage you are in are preloaded.
- Hooks: `__yr.passages()`, `__yr.inPassage(id, u, v, yaw, pitch)`, `__yr.toWorld(id, u, v)`, `__yr.move(dx, dz)`, `__yr.crossings()`, `__yr.plan(true, path, marks)` (plan overlay with links), `__yr.trigger('relink', [], ['p0','p3'])`.
- Tests: `tests/yellowrooms/topology.test.ts`. Screenshots: `docs/yellowrooms/topology/`.

### Performance

The target is a mid-range desktop CPU with integrated graphics (no dedicated GPU).

Effect on output:

- **CPU changes:** these change no output. The generated world, the light maps, the vis tables and every mesh attribute hash identically before and after. `tests/yellowrooms/exact.test.ts` checks each shortcut against the original code.
- **Rendering changes:** two of them alter the image slightly.
  - The floor and ceiling are triangulated differently, which changes pixels along their edges.
  - Carpet and ceiling use 8× instead of 16× anisotropic filtering.

  At every fixed viewpoint the mean difference is under 1/255, and at most about 1 % of pixels differ by more than 8/255.

What changed:

- **Rendering:**
  - Opaque geometry is drawn nearest-first, and the floor and ceiling (the costliest shaders) after all walls, so they are shaded only where no wall covers the pixel.
  - The floor and ceiling are single plates with real holes instead of overlapping pieces.
  - Light textures fade only where a change is still fading (`uFadeOn`).
  - Anisotropic filtering is 16× on the wallpaper and 8× on carpet and ceiling (these were 16×).
- **Adaptive resolution** (`quality.ts`): the pixel ratio starts at min(device, 1.5). Each second, the median GPU time (timer query where the browser offers it, else the frame interval of light frames) decides whether to step it down or up by 15 %, to no less than 60 % of the start. `?dpr=N` fixes the ratio and turns adaptation off.
- **Startup:**
  - Shader programs are compiled before the meshes are built.
  - The light's ray casting skips free space using an exact distance field.
  - The visibility test decides most cases without `atan2`/`hypot`, and the tube falloff `pow` is cached by exact arguments.
  - The sealed-pocket check runs on wall runs instead of cells.
- **While exploring:** a region change is spread over frames in small steps under a 7 ms per-frame budget.
  - The steps cover generating the new layout (stage by stage, attempt by attempt), the light patch (rays, floor texels, bounce, distances, even the texels the commit will write) and the meshes (wall by wall, vertex light in slices).
  - The commit then only swaps meshes and copies prepared data.
  - The visibility cell index is updated only under the changed regions.
  - Fading texels are decoded through an exact lookup table.
- **Measuring:**
  - `?prof` records per-frame CPU laps, read with `__yr.prof()`.
  - `__yr.startup` holds the startup phases (ms), and `__yr.programs()` gives the shader program counts.
  - `?steady` disables flicker and supply sag for reproducible frames.
  - `__yr.three` exposes the renderer, scene and camera.
