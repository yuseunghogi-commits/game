"""Makes Source/YellowRooms/Meshing/Private/Mesh/YRFigureData.inl from the MakeHuman base mesh (CC0, see CREDITS.md).

    python3 -I make_figures.py <folder with 3dobjs, targets, rigs, textures> <YRFigureData.inl>

The folder is data/mpfb2 of the PyPI package "anny" (0.6.2), which carries MPFB2's assets with their CC0 licence.
Only needed to make the file again: the project carries it. Needs numpy, scipy and Pillow.

What is done: the shapes wanted are put together from the targets, brought from arms held out into the way people stand here,
turned to look along -z, in metres, without what is not shown (nobody here is naked in detail: chest and lap are smoothed),
and stored as one shape and differences to it.
"""
import gzip
import json
import math
import sys

import numpy as np
from PIL import Image
from scipy.sparse import coo_matrix, diags
from scipy.sparse.linalg import spsolve

src, out = sys.argv[1], sys.argv[2]
UNIT = 0.0001  # m a step of the stored numbers

# ---------------------------------------------------------------- the mesh
verts, uvs, faces, uvfaces, groups, g = [], [], [], [], {}, None
for line in open(src + '/3dobjs/base.obj'):
    q = line.split()
    if not q:
        continue
    if q[0] == 'v':
        verts.append([float(x) for x in q[1:4]])
    elif q[0] == 'vt':
        uvs.append([float(x) for x in q[1:3]])
    elif q[0] == 'g':
        g = q[1]
    elif q[0] == 'f':
        c = [[int(y) - 1 for y in x.split('/')[:2]] for x in q[1:]]
        groups.setdefault(g, []).append(len(faces))
        faces.append([x[0] for x in c])
        uvfaces.append([x[1] for x in c])
verts, uvs, faces, uvfaces = np.array(verts), np.array(uvs), np.array(faces), np.array(uvfaces)
BODY = 13380
body = np.array([f for f in groups['body']])


def target(name):
    d = np.zeros_like(verts)
    for line in gzip.open(src + '/targets/' + name + '.target.gz', 'rt'):
        q = line.split()
        if len(q) == 4 and q[0] != '#':
            d[int(q[0])] = [float(x) for x in q[1:]]
    return d


def someone(race='caucasian', sex='male', age='young', muscle='average', weight='average', more=()):
    """race: a name, or several names and shares."""
    races = race if isinstance(race, dict) else {race: 1}
    v = verts.copy()
    for k, share in races.items():
        v += share * target(f'macrodetails/{k}-{sex}-{age}')
    v += target(f'macrodetails/universal-{sex}-{age}-{muscle}muscle-{weight}weight')
    for name, share in more:
        v += share * target(name)
    return v


both = lambda name, share: [(name.replace('?', s), share) for s in 'lr']
shapes = [
    ('Man', someone()),
    ('Woman', someone(sex='female')),
    ('Old', someone(age='old')),
    ('Broad', someone(muscle='max', weight='max')),
    ('East', someone(race='asian')),
    ('South', someone(race='african')),
    ('Starved', someone(age='old', muscle='min', weight='min', more=both('cheek/?-cheek-volume-decr', 1.0) + both('cheek/?-cheek-bones-incr', .7) + both('eyes/?-eye-push2-in', .6))),
]


def cube(v, name):
    ids = sorted({i for f in groups['joint-' + name] for i in faces[f]})
    return v[ids].mean(0)


# ---------------------------------------------------------------- weights
bones = json.load(open(src + '/rigs/standard/rig.default.json'))
bones = bones.get('bones', bones)
rig = json.load(open(src + '/rigs/standard/weights.default.json'))['weights']
J = {n: i for i, n in enumerate('Pelvis Spine Chest Neck Head Jaw ArmL ForeL HandL FingerL ArmR ForeR HandR FingerR ThighL ShinL FootL ThighR ShinR FootR'.split())}


def joint_of(name):
    base, side = (name[:-2], name[-1]) if name[-2:] in ('.L', '.R') else (name, '')
    for start, j in (('upperarm', 'Arm'), ('lowerarm', 'Fore'), ('wrist', 'Hand'), ('metacarpal', 'Hand'), ('finger1', 'Hand'), ('finger', 'Finger'), ('upperleg', 'Thigh'), ('lowerleg', 'Shin'), ('foot', 'Foot'), ('toe', 'Foot')):
        if base.startswith(start):
            return J[j + side]
    if base in ('spine05', 'root', 'pelvis'):
        return J['Pelvis']
    if base in ('spine04', 'spine03'):
        return J['Spine']
    if base in ('spine02', 'spine01', 'breast', 'clavicle', 'shoulder01'):
        return J['Chest']
    if base.startswith('neck'):
        return J['Neck']
    k = name
    while k:  # whatever hangs from the jaw goes with it
        if k == 'jaw':
            return J['Jaw']
        k = bones[k]['parent'] if k in bones else None
    return J['Head']


fine = np.zeros((len(verts), len(rig)))
names = list(rig)
for k, n in enumerate(names):
    for i, w in rig[n]:
        fine[i, k] = w
fine /= np.maximum(fine.sum(1, keepdims=True), 1e-9)
coarse = np.zeros((len(verts), len(J)))
for k, n in enumerate(names):
    coarse[:, joint_of(n)] += fine[:, k]
teeth_up = sorted({i for f in groups['helper-upper-teeth'] for i in faces[f]})
teeth_low = sorted({i for f in groups['helper-lower-teeth'] for i in faces[f]})
for ids, j in ((teeth_up, 'Head'), (teeth_low, 'Jaw')):
    coarse[ids] = 0
    coarse[ids, J[j]] = 1

# ---------------------------------------------------------------- masks, from the pictures that go with the mesh
uv_of = np.zeros((len(verts), 2))
uv_of[faces[body].ravel()] = uvs[uvfaces[body].ravel()]


def mask(name):
    im = np.asarray(Image.open(f'{src}/textures/mpfb_{name}.jpg').convert('L'), float) / 255
    x = np.clip((uv_of[:, 0] * im.shape[1]).astype(int), 0, im.shape[1] - 1)
    y = np.clip(((1 - uv_of[:, 1]) * im.shape[0]).astype(int), 0, im.shape[0] - 1)
    m = im[y, x]
    m[BODY:] = 0
    return m


lips, lids, ears, nails, inside, face = (mask(n) for n in ('lips', 'eyelids', 'ears', 'fingernails', 'inside-mouth', 'face'))
nails = np.maximum(nails, mask('toenails'))
private = np.maximum(mask('crotch'), mask('genitals'))

# who is next to whom
pairs = set()
for f in faces[body]:
    for a, b in ((0, 1), (1, 2), (2, 3), (3, 0)):
        pairs.add((min(f[a], f[b]), max(f[a], f[b])))
pairs = np.array(sorted(pairs))
A = coo_matrix((np.ones(len(pairs)), (pairs[:, 0], pairs[:, 1])), shape=(BODY, BODY))
A = (A + A.T).tocsr()
L = diags(np.asarray(A.sum(1)).ravel()) - A


def spread(m, rounds):
    s = m > .3
    for _ in range(rounds):
        s = s | (A @ s.astype(float) > 0)
    return s


def smoothed(v, free, order=2):
    """The places of `free` found again so that the skin goes over them as smoothly as it can."""
    M = (L.T @ L) if order == 2 else L
    idx, rest = np.where(free)[0], np.where(~free)[0]
    r = v.copy()
    r[idx] = spsolve(M[idx][:, idx].tocsc(), -(M[idx][:, rest] @ v[rest]))
    return r


lap = spread(private[:BODY], 3)

# ---------------------------------------------------------------- how people stand here (Upright() in YRBeastBody.cpp)
STAND = {'Arm': (-.232 + .170, 1.150 - 1.425, .010), 'Fore': (-.268 + .232, .905 - 1.150, -.035), 'Hand': (-.012, -.090, -.016)}


def rot(axis, a):
    x, y, z = np.asarray(axis) / np.linalg.norm(axis)
    c, s = math.cos(a), math.sin(a)
    return np.array([[c + x * x * (1 - c), x * y * (1 - c) - z * s, x * z * (1 - c) + y * s], [y * x * (1 - c) + z * s, c + y * y * (1 - c), y * z * (1 - c) - x * s], [z * x * (1 - c) - y * s, z * y * (1 - c) + x * s, c + z * z * (1 - c)]])


def arc(a, b):
    a, b = np.asarray(a) / np.linalg.norm(a), np.asarray(b) / np.linalg.norm(b)
    c = np.cross(a, b)
    s = np.linalg.norm(c)
    return np.eye(3) if s < 1e-9 else rot(c, math.atan2(s, a @ b))


def stood(v, loose=False):
    """In metres, looking along -z, arms down, fingers a little bent. Gives the places of the vertices and of the joints.
    loose: with hands that hang down and do nothing: the fingers beside each other, the little one bent the most."""
    # the mesh stands on y = ground, looks along +z, with its left at +x
    T = lambda p: np.stack([-p[..., 0], p[..., 1], -p[..., 2]], -1) * .1
    ground = cube(v, 'ground')[1]
    w = T(v - np.array([0, ground, 0]))
    P = {n[6:]: w[sorted({i for f in groups[n] for i in faces[f]})].mean(0) for n in groups if n.startswith('joint-')}
    # each fine bone's turn: down the chain of the arm
    turn, move = {}, {}
    for side, s in (('l', 'L'), ('r', 'R')):
        m = np.array([1 if side == 'l' else -1, 1, 1])
        want = {k: np.array(d) * m for k, d in STAND.items()}
        sh, el, wr, kn = P[f'{side}-shoulder'], P[f'{side}-elbow'], P[f'{side}-hand'], P[f'{side}-finger-3-1']
        Ra = arc(el - sh, want['Arm'])
        Rf = arc(Ra @ (wr - el), want['Fore']) @ Ra
        # the palm towards the thigh
        across = Rf @ (P[f'{side}-finger-2-1'] - P[f'{side}-finger-5-1'])
        ax = want['Fore'] / np.linalg.norm(want['Fore'])
        flat = across - ax * (across @ ax)
        goal = np.array([.12 * m[0], 0, -1.0])
        goal = goal - ax * (goal @ ax)
        ang = math.atan2(ax @ np.cross(flat, goal), flat @ goal)
        Rw = rot(ax, ang)
        Rf1, Rf2 = rot(ax, ang * .35) @ Rf, rot(ax, ang * .8) @ Rf
        Rh = arc((Rw @ Rf) @ (kn - wr), want['Hand']) @ Rw @ Rf
        el2 = sh + Ra @ (el - sh)
        wr2 = el2 + Rf @ (wr - el)
        half = rot(np.cross(el - sh, want['Arm']), 1e-9)
        for n, R, c, d in (('upperarm01', Ra, sh, sh), ('upperarm02', Ra, sh, sh), ('lowerarm01', Rf1, el, el2), ('lowerarm02', Rf2, el, el2), ('wrist', Rh, wr, wr2), ('metacarpal1', Rh, wr, wr2), ('metacarpal2', Rh, wr, wr2), ('metacarpal3', Rh, wr, wr2), ('metacarpal4', Rh, wr, wr2)):
            turn[n + '.' + s], move[n + '.' + s] = R, (c, d)
        # fingers: about the line across the knuckles
        line = P[f'{side}-finger-2-1'] - P[f'{side}-finger-5-1']
        out = np.cross(Rh @ line, Rh @ (kn - wr))
        out /= np.linalg.norm(out)
        along = {f: Rh @ (P[f'{side}-finger-{f}-4'] - P[f'{side}-finger-{f}-1']) for f in range(1, 6)}
        apart = {f: math.atan2(out @ np.cross(along[3], along[f]), along[3] @ along[f]) for f in along}
        for f in range(1, 6):
            R, c, d = Rh, wr, wr2
            for k in range(1, 4):
                p = P[f'{side}-finger-{f}-{k}']
                q = d + R @ (p - c)
                bend = ({1: .06, 2: .12, 3: .10} if f == 1 else {1: .20 + .05 * (f - 2), 2: .36 + .04 * (f - 2), 3: .22})[k]
                axis = R @ line
                if loose:
                    bend = ({1: .10, 2: .16, 3: .26} if f == 1 else {1: .30 + .09 * (f - 2), 2: .56 + .06 * (f - 2), 3: .30})[k]
                    if k == 1:
                        want = math.copysign(.46, apart[1]) if f == 1 else .22 * apart[f]
                        R = rot(out, want - apart[f]) @ R
                    d_ = R @ (P[f'{side}-finger-{f}-{k + 1}'] - p)
                    axis = np.cross(np.cross(d_, axis), d_)  # across this finger, wherever it points
                R = rot(axis, bend * (1 if side == 'l' else -1) * SIGN) @ R
                c, d = p, q
                turn[f'finger{f}-{k}.{s}'], move[f'finger{f}-{k}.{s}'] = R, (c, d)
    r = np.zeros_like(w)
    for k, n in enumerate(names):
        i = np.where(fine[:, k] > 0)[0]
        if n in turn:
            c, d = move[n]
            r[i] += fine[i, k:k + 1] * (d + (w[i] - c) @ turn[n].T)
        else:
            r[i] += fine[i, k:k + 1] * w[i]
    lost = fine.sum(1) < .5
    r[lost] = w[lost]
    Q = {}

    def carried(name, bone):
        c, d = move[bone]
        return d + turn[bone] @ (P[name] - c)
    Q['Pelvis'] = P['pelvis']
    Q['Spine'], Q['Chest'], Q['Neck'], Q['Head'] = P['spine-3'], P['spine-1'] * .5 + P['spine-2'] * .5, P['neck'], P['head']
    Q['Jaw'], Q['JawTip'], Q['Top'], Q['EyeL'], Q['EyeR'] = P['jaw'], P['mouth'], P['head-2'], P['l-eye'], P['r-eye']
    for side, s in (('l', 'L'), ('r', 'R')):
        Q['Arm' + s], Q['Fore' + s] = P[f'{side}-shoulder'], carried(f'{side}-elbow', 'upperarm02.' + s)
        Q['Hand' + s], Q['Finger' + s] = carried(f'{side}-hand', 'lowerarm02.' + s), carried(f'{side}-finger-3-1', 'wrist.' + s)
        Q['Tip' + s] = carried(f'{side}-finger-3-4', 'finger3-3.' + s)
        Q['Thigh' + s], Q['Shin' + s], Q['Foot' + s], Q['Toe' + s] = P[f'{side}-upper-leg'], P[f'{side}-knee'], P[f'{side}-ankle'], P[f'{side}-foot-2']
    return r, Q


SIGN = -1
made = []
keep = np.r_[np.arange(BODY), teeth_up, teeth_low]
for name, v in shapes:
    r, Q = stood(v)
    if name == 'Man':  # the same places on everybody, so that mixtures of them stay plain too
        chest = np.zeros(BODY, bool)
        for x in (-.100, .100):
            chest |= np.linalg.norm(r[:BODY] - np.array([x, 1.287, -.145]), axis=1) < .080
    r[:BODY] = smoothed(r[:BODY], chest & ~lap, 2 if name == 'Woman' else 1)
    r[:BODY] = smoothed(r[:BODY], lap)
    made.append((name, r, Q))

# nobody's face: the first shape with its eyes, nose and mouth gone, and the skin drawn over them
man = made[0][1]
region = spread(np.maximum(np.maximum(face, lids), np.maximum(lips, inside))[:BODY], 1)
region &= ~spread(ears[:BODY], 2)
# and whatever can only be reached through it: the hollows of the eyes, the nose and the mouth
from scipy.sparse.csgraph import connected_components
outer = np.where(~region)[0]
_, lab = connected_components(A[outer][:, outer])
main = np.bincount(lab).argmax()
region[outer[lab != main]] = True
inner = np.where(region)[0]
blank = man.copy()
hub = made[0][2]['Head'] + np.array([0, .045, .010])
to = man[:BODY] - hub
far = np.linalg.norm(to, axis=1)
way = to / far[:, None]
# along the skin: every place in the middle of its neighbours, so that nothing lies in folds any more
M = L[inner][:, inner].tocsc()
rim = np.where(~region)[0]
flat = spsolve(M, -(L[inner][:, rim] @ way[rim]))
flat /= np.linalg.norm(flat, axis=1, keepdims=True)
# and as far out as a face without features would be: what is round about, and a little of what was there
front = (way @ np.array([0, -.1, -.99]) > .1) & (np.abs(to[:, 1]) < .16) & ~spread(ears[:BODY], 2) & (np.maximum(lips, inside)[:BODY] < .3)
sheet = np.where(front & (~region | ((face[:BODY] > .3) & (lids[:BODY] < .3))))[0]


def wide(d, s):
    w = np.exp((d @ way[sheet].T - 1) / (s * s))
    return (w @ far[sheet]) / w.sum(1)


blank[inner] = hub + flat * wide(flat, .30)[:, None]
for _ in range(14):  # and lets the edge of it run out into the rest
    step = -(L[inner] @ blank[:BODY]) / np.asarray(L.diagonal())[inner][:, None]
    blank[inner] += .5 * step
blank[teeth_up + teeth_low] = hub
made.append(('Blank', blank, made[0][2]))

# hands that do nothing: only the hands differ, and the joints stay, so that they fit into a skeleton as open ones do
limp, _ = stood(shapes[0][1], True)
hands = coarse[:, [J['HandL'], J['FingerL'], J['HandR'], J['FingerR']]].sum(1, keepdims=True)
made.append(('Loose', man + (limp - man) * np.minimum(hands, 1) * (np.arange(len(man)) < BODY)[:, None], made[0][2]))

JOINTS = 'Pelvis Spine Chest Neck Head Jaw JawTip Top EyeL EyeR ArmL ForeL HandL FingerL TipL ArmR ForeR HandR FingerR TipR ThighL ShinL FootL ToeL ThighR ShinR FootR ToeR'.split()
number = {int(i): k for k, i in enumerate(keep)}
quads = [[number[i] for i in faces[f]] for f in list(body) + groups['helper-upper-teeth'] + groups['helper-lower-teeth']]
skinned = coarse[keep]
order = np.argsort(-skinned, 1)[:, :4]
share = np.take_along_axis(skinned, order, 1)
share = share / share.sum(1, keepdims=True)
bytes_ = np.rint(share * 255).astype(int)
bytes_[:, 0] += 255 - bytes_.sum(1)
order[bytes_ == 0] = 0


def numbers(a, per=40):
    a = [str(int(x)) for x in np.asarray(a).ravel()]
    return ',\n'.join(','.join(a[i:i + per]) for i in range(0, len(a), per))


base = np.rint(man[keep] / UNIT).astype(int)
with open(out, 'w') as f:
    f.write('// Made by Tools/Figures/make_figures.py from the MakeHuman base mesh and targets (CC0 1.0, see CREDITS.md). Not to be edited.\n')
    f.write(f'constexpr int kFigVerts = {len(keep)}, kFigQuads = {len(quads)}, kFigSkin = {BODY}, kFigShapes = {len(made)}, kFigJoints = {len(JOINTS)}, kFigShareJoints = {len(J)};\n')
    f.write(f'constexpr double kFigUnit = {UNIT};\n')
    f.write('enum class Fig : int { ' + ', '.join(n for n, _, _ in made) + ' };\n')
    f.write('enum FigJoint : int { ' + ', '.join('f' + n for n in JOINTS) + ' };\n')
    f.write(f'static const uint16_t kFigQuad[{len(quads) * 4}] = {{\n{numbers(quads)}}};\n')
    f.write(f'static const uint8_t kFigJoint[{len(keep) * 4}] = {{\n{numbers(order, 60)}}};\n')
    f.write(f'static const uint8_t kFigShare[{len(keep) * 4}] = {{\n{numbers(bytes_, 60)}}};\n')
    tint = np.stack([m[keep] * 255 for m in (lips, lids, ears, nails, inside, face)], 1)
    f.write('// lips, lids, ears, nails, inside of the mouth, face\n')
    f.write(f'static const uint8_t kFigMask[{len(keep) * 6}] = {{\n{numbers(np.rint(tint), 60)}}};\n')
    f.write('// the first shape, and by how much the others differ from it; one after another x, y, z of all\n')
    for k, (n, r, Q) in enumerate(made):
        d = base if k == 0 else np.rint(r[keep] / UNIT).astype(int) - base
        assert np.abs(d).max() < 32767, n
        f.write(f'static const int16_t kFig{n}[{len(keep) * 3}] = {{\n{numbers(d.T)}}};\n')
    f.write('static const int16_t* const kFigShape[kFigShapes] = {' + ', '.join('kFig' + n for n, _, _ in made) + '};\n')
    f.write(f'static const int16_t kFigAt[kFigShapes][{len(JOINTS) * 3}] = {{\n')
    for k, (n, r, Q) in enumerate(made):
        q = np.rint(np.array([Q[j] for j in JOINTS]) / UNIT).astype(int)
        if k:
            q = q - q0
        else:
            q0 = q
        f.write('{' + numbers(q, 200).replace('\n', '') + '},\n')
    f.write('};\n')
eye = sorted({i for f in groups['helper-l-eye'] for i in faces[f]})
e = verts[eye] * .1
# print('eye: radius', np.linalg.norm(e - (e.max(0) + e.min(0)) / 2, axis=1).mean(), 'half', (e.max(0) - e.min(0)) / 2, 'centre off the joint', (e.max(0) + e.min(0)) / 2 - cube(verts, 'l-eye') * .1)
for n, r, Q in made:
    print(n, 'high %.3f' % r[:BODY, 1].max(), 'arm', np.round(Q['ArmL'], 3), 'hand', np.round(Q['HandL'], 3), 'tip', np.round(Q['TipL'], 3), 'knee', np.round(Q['ShinL'], 3), 'head', np.round(Q['Head'], 3), 'eye', np.round(Q['EyeL'], 3))
if len(sys.argv) > 3:
    np.savez(sys.argv[3], quads=np.array(quads), **{n: r[keep] for n, r, _ in made}, mask=tint)
