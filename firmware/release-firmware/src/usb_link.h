#pragma once
#include <Arduino.h>
#include <functional>

class UsbLink {
 public:
  using LineFn = std::function<bool(const String&)>;

  void begin();
  void loop();
  void sendLine(const String& s);
  void setAccepting(bool a) { accepting_ = a; }
  bool accepting() const { return accepting_; }
  void setLineFn(LineFn fn) { fn_ = fn; }

 private:
  String buf_;
  bool accepting_ = true;
  LineFn fn_;
};
