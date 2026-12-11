#include "usb_link.h"

void UsbLink::begin() {
  Serial.begin(115200);
}

void UsbLink::loop() {
  while (Serial.available() > 0) {
    char c = (char)Serial.read();
    if (c == '\r') continue;
    if (c == '\n') {
      if (buf_.length() == 0) continue;
      String line = buf_;
      buf_ = "";
      line.trim();
      if (line.length() == 0) continue;
      bool ok = fn_ ? fn_(line) : false;
      if (!ok) sendLine("BUSY");
    } else if (buf_.length() < 200) {
      buf_ += c;
    }
  }
}

void UsbLink::sendLine(const String& s) {
  Serial.println(s);
}
