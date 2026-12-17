#include "Core/YRTopology.h"
#include "Core/YRRng.h"

#include <algorithm>
#include <set>
#include <sstream>

namespace yr {

const char* TopoOpName(TopoOpKind k) {
  switch (k) {
    case TopoOpKind::Swap: return "swap";
    case TopoOpKind::Straighten: return "straighten";
    case TopoOpKind::Cycle: return "cycle";
    case TopoOpKind::Reverse: return "reverse";
    case TopoOpKind::Shuffle: return "shuffle";
  }
  return "?";
}

std::vector<std::string> Topology::Ids() const {
  std::vector<std::string> out;
  for (const auto& kv : fwd_) out.push_back(kv.first); // std::map: already sorted
  return out;
}
const std::string& Topology::Next(const std::string& id) const { auto it = fwd_.find(id); return it == fwd_.end() ? id : it->second; }
const std::string& Topology::Prev(const std::string& id) const { auto it = inv_.find(id); return it == inv_.end() ? id : it->second; }

std::vector<std::string> Topology::CycleOf(const std::string& id) const {
  std::vector<std::string> out{id};
  for (std::string c = Next(id); c != id && out.size() < 999; c = Next(c)) out.push_back(c);
  return out;
}

std::vector<std::pair<std::string, std::string>> Topology::Links() const {
  std::vector<std::pair<std::string, std::string>> out;
  for (const auto& kv : fwd_) if (kv.first != kv.second) out.emplace_back(kv.first, kv.second);
  return out;
}

bool Topology::Sync(const std::vector<std::string>& ids) {
  const std::set<std::string> want(ids.begin(), ids.end());
  bool changed = false;
  for (const std::string& p : Ids()) {
    if (want.count(p)) continue;
    const std::string a = Prev(p), b = Next(p);
    fwd_.erase(p); inv_.erase(p);
    if (a != p) Set(a, b == p ? a : b);
    changed = true;
  }
  for (const std::string& p : want) if (!Has(p)) { Set(p, p); changed = true; }
  if (changed) ++version;
  return changed;
}

std::vector<std::string> Topology::Involved(const TopoOp& op) const {
  std::set<std::string> s;
  auto add = [&](const std::string& p) { if (Has(p)) { s.insert(p); s.insert(Next(p)); s.insert(Prev(p)); } };
  switch (op.kind) {
    case TopoOpKind::Swap: add(op.a); add(op.b); break;
    case TopoOpKind::Straighten: add(op.a); break;
    case TopoOpKind::Reverse: if (Has(op.a)) for (const auto& p : CycleOf(op.a)) add(p); break;
    case TopoOpKind::Cycle: case TopoOpKind::Shuffle: for (const auto& p : op.ids) add(p); break;
  }
  return {s.begin(), s.end()};
}

std::vector<TopoLinkChange> Topology::Apply(const TopoOp& op, double t) {
  const std::map<std::string, std::string> before = fwd_;
  auto unique = [&](const std::vector<std::string>& v) {
    std::vector<std::string> out;
    for (const auto& p : v) if (Has(p) && std::find(out.begin(), out.end(), p) == out.end()) out.push_back(p);
    return out;
  };
  switch (op.kind) {
    case TopoOpKind::Swap: {
      if (!Has(op.a) || !Has(op.b) || op.a == op.b) break;
      const std::string na = Next(op.a), nb = Next(op.b);
      Set(op.a, nb); Set(op.b, na);
      break;
    }
    case TopoOpKind::Straighten: {
      if (!Has(op.a)) break;
      const std::string a = Prev(op.a), b = Next(op.a);
      if (a == op.a) break;
      Set(a, b); Set(op.a, op.a);
      break;
    }
    case TopoOpKind::Cycle: {
      const auto ids = unique(op.ids);
      if (ids.size() < 2) break;
      for (const auto& p : ids) { TopoOp s; s.kind = TopoOpKind::Straighten; s.a = p; Apply(s, t); }
      for (size_t k = 0; k < ids.size(); ++k) Set(ids[k], ids[(k + 1) % ids.size()]);
      break;
    }
    case TopoOpKind::Reverse: {
      if (!Has(op.a)) break;
      const auto c = CycleOf(op.a);
      if (c.size() < 3) break;
      for (size_t k = 0; k < c.size(); ++k) Set(c[k], c[(k + c.size() - 1) % c.size()]);
      break;
    }
    case TopoOpKind::Shuffle: {
      const auto ids = unique(op.ids);
      if (ids.size() < 2) break;
      Rng r(op.seed);
      std::vector<std::string> images;
      for (const auto& p : ids) images.push_back(Next(p));
      for (size_t k = images.size() - 1; k > 0; --k) std::swap(images[k], images[static_cast<size_t>(r.Int(static_cast<int>(k + 1)))]);
      for (size_t k = 0; k < ids.size(); ++k) Set(ids[k], images[k]);
      break;
    }
  }
  std::vector<TopoLinkChange> changed;
  for (const auto& kv : fwd_) {
    auto it = before.find(kv.first);
    const std::string was = it == before.end() ? kv.first : it->second;
    if (was != kv.second) changed.push_back({kv.first, was, kv.second});
  }
  if (!changed.empty() && op.kind != TopoOpKind::Straighten) {
    ++version;
    log.push_back({t, op.kind, changed});
    if (log.size() > 200) log.erase(log.begin());
  } else if (!changed.empty()) {
    ++version;
  }
  return changed;
}

bool Topology::Valid() const {
  std::set<std::string> images;
  for (const auto& kv : fwd_) {
    if (!Has(kv.second)) return false;
    if (!images.insert(kv.second).second) return false;
    auto it = inv_.find(kv.second);
    if (it == inv_.end() || it->second != kv.first) return false;
  }
  return inv_.size() == fwd_.size();
}

std::string Topology::Serialize() const {
  std::ostringstream o;
  for (const auto& kv : fwd_) o << kv.first << '>' << kv.second << ';';
  return o.str();
}

bool Topology::Deserialize(const std::string& s) {
  fwd_.clear(); inv_.clear();
  size_t pos = 0;
  while (pos < s.size()) {
    const size_t gt = s.find('>', pos), sc = s.find(';', pos);
    if (gt == std::string::npos || sc == std::string::npos || gt > sc) return false;
    Set(s.substr(pos, gt - pos), s.substr(gt + 1, sc - gt - 1));
    pos = sc + 1;
  }
  ++version;
  return Valid();
}

} // namespace yr
