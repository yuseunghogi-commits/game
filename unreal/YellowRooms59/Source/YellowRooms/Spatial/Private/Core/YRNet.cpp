#include "YRNet.h"

#include <algorithm>
#include <cmath>
#include <queue>

namespace yr {
namespace kit {

Net::Net(Rng& rng, double w, double d, double angle, double apart, double wide, double margin, std::vector<Poly> held)
    : r(rng), mid{w / 2, d / 2}, turn(angle), step(apart), half(wide / 2), nu(0), nv(0), taken(std::move(held)) {
  const double c = std::fabs(std::cos(angle)), s = std::fabs(std::sin(angle));
  nu = static_cast<int>((w * c + d * s) / step);
  nv = static_cast<int>((w * s + d * c) / step);
  const size_t all = static_cast<size_t>(nu) * static_cast<size_t>(nv);
  open_.assign(all, 0);
  okU_ = okV_ = across_ = along_ = open_;
  dearU_.assign(all, 1);
  dearV_ = dearU_;
  for (int j = 0; j < nv; ++j)
    for (int i = 0; i < nu; ++i) {
      const P2 q = Node(i, j);
      bool ok = q.x > margin && q.z > margin && q.x < w - margin && q.z < d - margin;
      for (const Poly& p : taken) ok = ok && !plan::Inside(p, q, half + .35);
      open_[N(i, j)] = ok;
      dearU_[N(i, j)] = static_cast<float>(r.Range(.25, 4.2));
      dearV_[N(i, j)] = static_cast<float>(r.Range(.25, 4.2));
    }
  for (int j = 0; j < nv; ++j)
    for (int i = 0; i < nu; ++i) {
      if (!open_[N(i, j)]) continue;
      if (i + 1 < nu && open_[N(i + 1, j)]) okU_[N(i, j)] = Through(Node(i, j), Node(i + 1, j));
      if (j + 1 < nv && open_[N(i, j + 1)]) okV_[N(i, j)] = Through(Node(i, j), Node(i, j + 1));
    }
}

P2 Net::Node(double i, double j) const {
  const double a = (i - (nu - 1) / 2.0) * step, b = (j - (nv - 1) / 2.0) * step;
  return mid + P2{std::cos(turn), std::sin(turn)} * a + P2{-std::sin(turn), std::cos(turn)} * b;
}

bool Net::Through(P2 a, P2 b, double grow) const {
  const Poly s = plan::Strip(a, b, 2 * (half + grow), half);
  for (const Poly& p : taken) if (plan::Meet(s, p)) return false;
  return true;
}

int Net::Mouth(P2 from, P2 out, double most) const {
  int best = -1;
  double least = 1e9;
  for (int j = 0; j < nv; ++j)
    for (int i = 0; i < nu; ++i) {
      if (!open_[N(i, j)]) continue;
      const P2 q = Node(i, j), e = q - from;
      const double l = plan::Length(e);
      if (l > most || Dot(e, out) < .2 * l || l >= least || !Through(from, q, .1)) continue;
      least = l;
      best = static_cast<int>(N(i, j));
    }
  return best;
}

bool Net::Link(int from, int to, bool shy) {
  struct At { double cost; int state; bool operator<(const At& o) const { return cost > o.cost || (cost == o.cost && state > o.state); } };
  std::vector<double> cost(open_.size() * 4, 1e18);
  std::vector<int> back(open_.size() * 4, -1);
  std::priority_queue<At> todo;
  for (int d = 0; d < 4; ++d) { cost[static_cast<size_t>(from * 4 + d)] = 0; todo.push({0, from * 4 + d}); }
  int end = -1;
  while (!todo.empty()) {
    const At a = todo.top();
    todo.pop();
    if (a.cost > cost[static_cast<size_t>(a.state)]) continue;
    const int node = a.state / 4, d0 = a.state % 4, i = node % nu, j = node / nu;
    if (node == to) { end = a.state; break; }
    for (int d = 0; d < 4; ++d) {
      const int x = i + (d == 0) - (d == 1), y = j + (d == 2) - (d == 3);
      if (x < 0 || y < 0 || x >= nu || y >= nv) continue;
      const size_t e = N(std::min(i, x), std::min(j, y));
      if (!(d < 2 ? okU_[e] : okV_[e])) continue;
      const bool used = d < 2 ? across_[e] : along_[e];
      const double c = a.cost + (used ? (shy ? 5.0 : .25) : d < 2 ? static_cast<double>(dearU_[e]) : static_cast<double>(dearV_[e])) + (d != d0 ? .25 : 0);
      const size_t s = N(x, y) * 4 + static_cast<size_t>(d);
      if (c < cost[s]) { cost[s] = c; back[s] = a.state; todo.push({c, static_cast<int>(s)}); }
    }
  }
  if (end < 0) return false;
  for (int s = end; back[static_cast<size_t>(s)] >= 0; s = back[static_cast<size_t>(s)]) {
    const int a = s / 4, b = back[static_cast<size_t>(s)] / 4;
    const size_t e = static_cast<size_t>(std::min(a, b));
    if (std::abs(a - b) == 1) { across_[e] = 1; dearU_[e] *= 1.5f; } else { along_[e] = 1; dearV_[e] *= 1.5f; }
  }
  return true;
}

bool Net::JoinAll(const std::vector<int>& mouths) {
  std::vector<int> joined{mouths[0]}, rest(mouths.begin() + 1, mouths.end());
  while (!rest.empty()) {
    double least = 1e18;
    size_t a = 0, b = 0;
    for (size_t p = 0; p < joined.size(); ++p) for (size_t q = 0; q < rest.size(); ++q) {
      const double l = plan::Length(NodeOf(joined[p]) - NodeOf(rest[q]));
      if (l < least) { least = l; a = p; b = q; }
    }
    if (joined[a] != rest[b] && !Link(joined[a], rest[b])) return false;
    joined.push_back(rest[b]);
    rest.erase(rest.begin() + static_cast<std::ptrdiff_t>(b));
  }
  return true;
}

void Net::Rings(const std::vector<int>& mouths, double most) {
  std::vector<std::pair<int, int>> done;
  for (int a : mouths) {
    // the second nearest, or the third: the nearest it has been joined with already
    std::vector<std::pair<double, int>> near;
    for (int b : mouths) { const double l = plan::Length(NodeOf(a) - NodeOf(b)); if (b != a && l < most && l > 2 * step) near.push_back({l, b}); }
    std::sort(near.begin(), near.end());
    near.erase(std::unique(near.begin(), near.end()), near.end());
    if (near.size() < 2) continue;
    const int b = near[near.size() > 2 && r.Chance(.4) ? 2 : 1].second;
    const std::pair<int, int> p{std::min(a, b), std::max(a, b)};
    if (std::find(done.begin(), done.end(), p) != done.end()) continue;
    done.push_back(p);
    Link(a, b, true);
  }
}

int Net::Loops(int count, int longest) {
  std::vector<int> used, depth(open_.size(), 0);
  const auto touched = [&](int x, int y) { return Used(x, y, false) || Used(x, y, true) || Used(x - 1, y, false) || Used(x, y - 1, true); };
  const auto list = [&] { used.clear(); for (int j = 0; j < nv; ++j) for (int i = 0; i < nu; ++i) if (touched(i, j)) used.push_back(static_cast<int>(N(i, j))); };
  list();
  int put = 0;
  for (int k = 0; k < count * 60 && put < count && !used.empty(); ++k) {
    if (k % 60 == 59) list();
    int at = used[static_cast<size_t>(r.Int(static_cast<int>(used.size())))];
    int dir = r.Int(4);
    const int deep = depth[static_cast<size_t>(at)];
    if (deep > 3 || r.Chance(.2 * deep)) continue;
    const int most = 4 + r.Int(longest - 4);
    std::vector<int> path{at};
    bool home = false;
    for (int t = 0; t < most && !home; ++t) {
      if (t && r.Chance(.42)) dir = (dir ^ 2) ^ r.Int(2);
      const int i = at % nu, j = at / nu, x = i + (dir == 0) - (dir == 1), y = j + (dir == 2) - (dir == 3);
      if (x < 0 || y < 0 || x >= nu || y >= nv) break;
      const size_t e = N(std::min(i, x), std::min(j, y));
      if (!(dir < 2 ? okU_[e] : okV_[e]) || (dir < 2 ? across_[e] : along_[e])) break;
      at = static_cast<int>(N(x, y));
      if (std::find(path.begin(), path.end(), at) != path.end()) break;
      path.push_back(at);
      home = touched(x, y);
    }
    if (!home || path.size() < 4) continue;
    for (size_t q = 0; q + 1 < path.size(); ++q) {
      const size_t a = static_cast<size_t>(std::min(path[q], path[q + 1]));
      if (std::abs(path[q] - path[q + 1]) == 1) across_[a] = 1; else along_[a] = 1;
      depth[static_cast<size_t>(path[q])] = std::max(depth[static_cast<size_t>(path[q])], deep + 1);
    }
    ++put;
  }
  return put;
}

std::vector<Net::Run> Net::Runs() const {
  std::vector<Run> out;
  for (int v = 0; v < 2; ++v)
    for (int a = 0; a < (v ? nu : nv); ++a)
      for (int b = 0; b < (v ? nv : nu);) {
        const auto at = [&](int k) { return v ? Used(a, k, true) : Used(k, a, false); };
        if (!at(b)) { ++b; continue; }
        int e = b;
        while (at(e)) ++e;
        const P2 p = v ? Node(a, b) : Node(b, a), q = v ? Node(a, e) : Node(e, a), u = plan::Unit(q - p) * half;
        out.push_back({p - u, q + u});
        b = e;
      }
  return out;
}

void Net::Rooms(double skip, const std::vector<std::pair<int, int>>& sizes, const std::function<void(const Lot&)>& put) {
  std::vector<uint8_t> full(open_.size(), 0);
  std::vector<int> cells;
  for (int j = 0; j + 1 < nv; ++j)
    for (int i = 0; i + 1 < nu; ++i)
      if (Used(i, j, false) || Used(i, j + 1, false) || Used(i, j, true) || Used(i + 1, j, true)) cells.push_back(static_cast<int>(N(i, j)));
  for (size_t k = cells.size(); k > 1; --k) std::swap(cells[k - 1], cells[static_cast<size_t>(r.Int(static_cast<int>(k)))]);
  for (int c : cells) {
    const int i0 = c % nu, j0 = c / nu;
    if (full[static_cast<size_t>(c)] || r.Chance(skip)) continue;
    const int count = static_cast<int>(sizes.size());
    int first = 0;
    while (first < count - 1 && r.Chance(.45)) ++first;
    for (int s = first; s < count; ++s) {
      const int a = sizes[static_cast<size_t>(s)].first, b = sizes[static_cast<size_t>(s)].second;
      bool ok = i0 + a < nu && j0 + b < nv;
      for (int j = j0; ok && j < j0 + b; ++j)
        for (int i = i0; ok && i < i0 + a; ++i) ok = !full[N(i, j)] && !(i > i0 && Used(i, j, true)) && !(j > j0 && Used(i, j, false));
      if (!ok) continue;
      const Lot l = Lot::Round((Node(i0, j0) + Node(i0 + a, j0 + b)) * .5, a * step - 2 * half, b * step - 2 * half, turn);
      const Poly foot = l.Shape();
      for (const Poly& p : taken) ok = ok && !plan::Meet(foot, p);
      for (P2 q : foot) ok = ok && q.x > 1.5 && q.z > 1.5 && q.x < mid.x * 2 - 1.5 && q.z < mid.z * 2 - 1.5;
      if (!ok) continue;
      for (int j = j0; j < j0 + b; ++j) for (int i = i0; i < i0 + a; ++i) full[N(i, j)] = 1;
      put(l);
      break;
    }
  }
}

bool Connect(Kit& K, Net& net, std::vector<Mouth>& mouths, int loops, double wide, int kind, double height, const std::function<void(P2, P2, double)>& way) {
  std::vector<int> some;
  for (Mouth& m : mouths) {
    m.node = -1;
    for (double off : {2.2, 3.6, 5.0, 6.4}) {
      if (m.node >= 0 || (off > 2.3 && !net.Through(m.at + m.out * 2.0, m.at + m.out * off, .1))) continue;
      m.node = net.Mouth(m.at + m.out * off, m.out, 20);
      m.off = off;
    }
    if (m.node >= 0) some.push_back(m.node);
    else if (m.tube) return false; // an opening more or less does not matter; stairs do
  }
  if (some.empty() || !net.JoinAll(some)) return false;
  net.Rings(some, 170);
  net.Loops(loops, 13);
  for (const Net::Run& w : net.Runs()) { K.AddWay(w.a, w.b, wide, kind, 0, height); way(w.a, w.b, wide); }
  for (const Mouth& m : mouths) {
    if (m.node < 0) continue;
    const P2 from = m.at + m.out * m.off, to = net.NodeOf(m.node);
    K.Lay(plan::Strip(m.at - m.out * (m.tube ? .02 : .34), from + m.out * (wide / 2), m.wide), kind, 0, height);
    if (plan::Length(to - from) > .4) { K.AddWay(from, to, wide, kind, 0, height); way(from, to, wide); }
    K.kept.push_back(plan::Strip(m.at, from, m.wide + .8));
  }
  return true;
}

} // namespace kit
} // namespace yr
