#pragma once
#include <Arduino.h>

struct CustomCommand {
  char type = 0;
  long a = 0;
  long b = 0;
  bool hasB = false;
  String arg;
};

bool parseCustom(const String& line, CustomCommand& cmd);
String capsLine(float maxSpm, float minSpm, uint32_t rampMs);
String capsShortLine(float maxSpm, float minSpm, uint32_t rampMs);
String infoLine(const String& ip, const String& mac);
