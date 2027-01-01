#include "Arduino.h"

#pragma once

class RotaryDial2 {
public:
  static void setup(int PulsePin, int MaxDialNumbers);
  static int available();
  static bool isDialing();
  static int readPulses();
  static int read();
  static void reset();
private:
  /* Modifiées dans l'interruption change() : volatile pour que loop() lise toujours la vraie valeur */
  static volatile unsigned long lastHigh;
  static volatile int pulseCount;
  static int interruptPin;
  static int maxDialNumbers;
  static void change();
  static volatile int last;
};