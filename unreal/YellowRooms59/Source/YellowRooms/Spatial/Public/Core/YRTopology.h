// Logical connectivity of passage seams: a permutation sigma over passage ids. Crossing passage p's
// seam towards +u continues in sigma(p)'s lane B; towards -u in sigma^-1(p). sigma(p) == p is an
// ordinary corridor. Changing sigma never touches geometry, so links can change while every room
// stays exactly as it is.
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace yr {

enum class TopoOpKind : uint8_t { Swap, Straighten, Cycle, Reverse, Shuffle };

struct TopoOp {
  TopoOpKind kind = TopoOpKind::Swap;
  std::string a, b;               // swap: a, b; straighten / reverse: a
  std::vector<std::string> ids;   // cycle / shuffle
  uint32_t seed = 0;              // shuffle
};

struct TopoLinkChange { std::string p, from, to; };
struct TopoChange { double t; TopoOpKind op; std::vector<TopoLinkChange> changed; };

const char* TopoOpName(TopoOpKind k);

class Topology {
public:
  std::vector<std::string> Ids() const;
  bool Has(const std::string& id) const { return fwd_.count(id) != 0; }
  const std::string& Next(const std::string& id) const;
  const std::string& Prev(const std::string& id) const;
  const std::string& Through(const std::string& id, int dir) const { return dir > 0 ? Next(id) : Prev(id); }
  std::vector<std::string> CycleOf(const std::string& id) const;
  std::vector<std::pair<std::string, std::string>> Links() const;

  /** Keep sigma a permutation over exactly `ids` (vanished passages are spliced out of their cycle). */
  bool Sync(const std::vector<std::string>& ids);
  /** Passages whose crossing behaviour `op` would change. */
  std::vector<std::string> Involved(const TopoOp& op) const;
  /** Apply; invalid parts are skipped. Returns the changed links. */
  std::vector<TopoLinkChange> Apply(const TopoOp& op, double t = 0);
  /** True when sigma is a bijection over its key set (invariant check for tests). */
  bool Valid() const;

  uint32_t version = 0;
  std::vector<TopoChange> log;

  // serialisation: "p>q;" pairs in id order
  std::string Serialize() const;
  bool Deserialize(const std::string& s);

private:
  void Set(const std::string& a, const std::string& b) { fwd_[a] = b; inv_[b] = a; }
  std::map<std::string, std::string> fwd_, inv_;
};

} // namespace yr
