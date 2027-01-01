#include "Arduino.h"
#include "RotaryDial2.h"

#define MS_DEBOUNCE 25
#define MS_DIGITEND 600

int RotaryDial2::interruptPin = 3;
volatile int RotaryDial2::last = 0;
volatile unsigned long RotaryDial2::lastHigh = 0;
volatile int RotaryDial2::pulseCount = 0;
int RotaryDial2::maxDialNumbers = 0;

void RotaryDial2::setup(int pulsePin, int maxNumbers) {
  interruptPin = pulsePin;
  maxDialNumbers = maxNumbers;
  pinMode(interruptPin, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(interruptPin), RotaryDial2::change, CHANGE);
}

void RotaryDial2::change() {

  //Ignore interrupts that do not change state
  int state = digitalRead(interruptPin);
  if (state == last) return;
  last = state;

  //Ignore interrupts if there's unread digit
  if (available()) return;

  //Process signal edges
  if (state) {  //RISING

    lastHigh = millis();
    return;

  } else {  //FALLING

    unsigned long highLen = millis() - lastHigh;
    if (highLen > MS_DEBOUNCE) {
      pulseCount++;
    }
  }

  return;
}

int RotaryDial2::available() {
  return (pulseCount > 0 && millis() - lastHigh > MS_DIGITEND);
}

/* Des impulsions ont été reçues, mais le chiffre n'a pas encore été lu */
bool RotaryDial2::isDialing() {
  return pulseCount > 0;
}

int RotaryDial2::readPulses() {
  /* Lecture et remise à zéro sans interruption entre les deux, pour ne pas perdre une impulsion */
  int ret = -1;
  noInterrupts();
  if (available()) {
    ret = pulseCount;
    pulseCount = 0;
  }
  interrupts();
  return ret;
}

int RotaryDial2::read() {
  int ret = readPulses();
  if (ret == 0 && maxDialNumbers == 1) return 10;
  if (ret == 10 && maxDialNumbers > 1) return 0;
  return ret;
}

/* Efface les impulsions en attente, même si le chiffre n'est pas encore terminé (utilisé au raccroché) */
void RotaryDial2::reset() {
  noInterrupts();
  pulseCount = 0;
  interrupts();
}
