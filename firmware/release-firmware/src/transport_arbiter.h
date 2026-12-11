#pragma once
#include <functional>
#include "types.h"

class TransportArbiter {
 public:
  using ChangeFn = std::function<void(Source)>;

  void onChange(ChangeFn fn) { fn_ = fn; }
  bool request(Source s);
  void release(Source s);
  Source active() const { return active_; }

 private:
  Source active_ = Source::NONE;
  ChangeFn fn_;
};
