#include "transport_arbiter.h"

bool TransportArbiter::request(Source s) {
  if (active_ == Source::NONE || active_ == s) {
    active_ = s;
    if (fn_) fn_(active_);
    return true;
  }
  return false;
}

void TransportArbiter::release(Source s) {
  if (active_ == s) {
    active_ = Source::NONE;
    if (fn_) fn_(active_);
  }
}
