#include "protocol.h"
#include "config.h"

namespace {

bool parseInt(const String& s, long& out) {
  if (s.length() == 0) return false;
  int i = 0;
  if (s[0] == '+' || s[0] == '-') i = 1;
  if (i >= (int)s.length()) return false;
  for (int k = i; k < (int)s.length(); k++) {
    if (!isDigit(s[k])) return false;
  }
  out = s.toInt();
  return true;
}

}  // namespace

bool parseCustom(const String& raw, CustomCommand& cmd) {
  String s = raw;
  s.trim();
  if (s.length() == 0) return false;

  cmd.type = (char)toupper(s[0]);
  cmd.a = 0;
  cmd.b = 0;
  cmd.hasB = false;
  cmd.arg = "";

  String rest = s.substring(1);
  rest.trim();
  long v = 0;

  switch (cmd.type) {
    case 'R': {
      int comma = rest.indexOf(',');
      String aa = (comma >= 0) ? rest.substring(0, comma) : rest;
      if (!parseInt(aa, v)) return false;
      cmd.a = v;
      if (comma >= 0) {
        if (!parseInt(rest.substring(comma + 1), v)) return false;
        cmd.b = v;
        cmd.hasB = true;
      }
      return true;
    }
    case 'T': {
      int comma = rest.indexOf(',');
      String aa = (comma >= 0) ? rest.substring(0, comma) : rest;
      if (!parseInt(aa, v)) return false;
      cmd.a = v;
      if (comma >= 0) {
        if (!parseInt(rest.substring(comma + 1), v)) return false;
        cmd.b = v;
        cmd.hasB = true;
      }
      return true;
    }
    case 'N':
    case 'A':
    case 'D':
    case 'Z': {
      if (!parseInt(rest, v)) return false;
      cmd.a = v;
      return true;
    }
    case 'W':
    case 'U': {
      cmd.arg = rest;
      return true;
    }
    case 'K':
    case 'M': {
      if (cmd.type == 'M' && rest.length() == 0) return false;
      if (rest.length()) cmd.arg = rest;
      return true;
    }
    case 'S':
    case 'H':
    case 'P':
    case 'C':
    case 'I':
    case 'E':
    case 'X':
    case '?':
      return true;
    default:
      return false;
  }
}

String capsLine(float maxSpm, float minSpm, uint32_t rampMs) {
  String s = "CAPS ";
  s += String(maxSpm, 0);
  s += ",";
  s += String(minSpm, 0);
  s += ",";
  s += String(rampMs);
  s += ",";
  s += FW_VERSION;
  s += ",custom+lovense";
  return s;
}

String capsShortLine(float maxSpm, float minSpm, uint32_t rampMs) {
  String s = "CAPS ";
  s += String(maxSpm, 0);
  s += ",";
  s += String(minSpm, 0);
  s += ",";
  s += String(rampMs);
  s += ",";
  s += FW_VERSION;
  return s;
}

String infoLine(const String& ip, const String& mac) {
  String s = "INFO ";
  s += DEVICE_PREFIX;
  s += " ";
  s += FW_VERSION;
  s += " ";
  s += ip;
  s += " ";
  s += mac;
  return s;
}
