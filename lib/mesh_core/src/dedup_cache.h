// SPDX-License-Identifier: GPL-3.0-or-later
// Deduplikace rámců podle (src_node, msg_id) s časovou platností.
#pragma once
#include <stdint.h>

namespace sn {

template <int N = 64>
class DedupCache {
 public:
  explicit DedupCache(uint32_t hold_ms = 300000UL) : hold_ms_(hold_ms) {}
  // true = rámec už byl viděn (duplikát) → zahodit. Jinak se zaeviduje a vrátí false.
  bool seen_or_insert(uint32_t node, uint16_t msg_id, uint32_t now_ms) {
    for (auto& e : e_) {
      if (e.valid && e.node == node && e.msg_id == msg_id && (now_ms - e.t_ms) < hold_ms_) {
        return true;
      }
    }
    Entry& slot = e_[next_];
    next_ = (next_ + 1) % N;
    slot = {node, msg_id, now_ms, true};
    return false;
  }
  void clear() { for (auto& e : e_) e.valid = false; }

 private:
  struct Entry { uint32_t node; uint16_t msg_id; uint32_t t_ms; bool valid; };
  Entry e_[N] = {};
  int next_ = 0;
  uint32_t hold_ms_;
};

}  // namespace sn
