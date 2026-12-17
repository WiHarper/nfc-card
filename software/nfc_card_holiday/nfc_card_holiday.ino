#include <util/delay_basic.h>


const int powerBypassPin = PIN_PC0;
const int powerLedPin = PIN_PB0;


struct LedMap {
  uint8_t anodeIdx;
  uint8_t cathodeIdx;
};


const LedMap leds[20] = {
  {1, 4}, {4, 1}, {0, 4}, {4, 0}, {0, 1}, {1, 0}, {1, 2}, {2, 1},
  {2, 3}, {3, 2}, {3, 4}, {4, 3}, {0, 2}, {2, 0}, {1, 3}, {3, 1},
  {2, 4}, {4, 2}, {0, 3}, {3, 0}
};


struct LedMasks {
  uint8_t dir_mask;
  uint8_t out_mask;
};
LedMasks ledMasks[20];


uint8_t level[20];
uint8_t master = 255;

unsigned long setupEndTime = 0;


uint16_t rngState = 0xACE1;
uint8_t rand8() {
  rngState ^= rngState << 7;
  rngState ^= rngState >> 9;
  rngState ^= rngState << 8;
  return (uint8_t)rngState;
}

uint8_t randRange(uint8_t lo, uint8_t hi) {
  return lo + rand8() % (uint8_t)(hi - lo + 1);
}


#define MORSE_UNIT 170


struct MorseElement {
  bool pinState;
  uint8_t units;
};

const MorseElement morseSequence[] = {
  {true, 1}, {false, 1}, {true, 1}, {false, 1}, {true, 1}, {false, 1}, {true, 1}, {false, 3},
  {true, 1}, {false, 1}, {true, 3}, {false, 3},
  {true, 1}, {false, 1}, {true, 3}, {false, 1}, {true, 3}, {false, 1}, {true, 1}, {false, 3},
  {true, 1}, {false, 1}, {true, 3}, {false, 1}, {true, 3}, {false, 1}, {true, 1}, {false, 3},
  {true, 3}, {false, 1}, {true, 1}, {false, 1}, {true, 3}, {false, 1}, {true, 3}, {false, 7},
  {true, 1}, {false, 1}, {true, 1}, {false, 1}, {true, 1}, {false, 1}, {true, 1}, {false, 3},
  {true, 3}, {false, 1}, {true, 3}, {false, 1}, {true, 3}, {false, 3},
  {true, 1}, {false, 1}, {true, 3}, {false, 1}, {true, 1}, {false, 1}, {true, 1}, {false, 3},
  {true, 1}, {false, 1}, {true, 1}, {false, 3},
  {true, 3}, {false, 1}, {true, 1}, {false, 1}, {true, 1}, {false, 3},
  {true, 1}, {false, 1}, {true, 3}, {false, 3},
  {true, 3}, {false, 1}, {true, 1}, {false, 1}, {true, 3}, {false, 1}, {true, 3}, {false, 3},
  {true, 1}, {false, 1}, {true, 1}, {false, 1}, {true, 1}, {false, 7}
};


const uint8_t morseLength = sizeof(morseSequence) / sizeof(morseSequence[0]);
uint8_t morseIndex = 0;
unsigned long lastMorseTransition = 0;
bool morseEngineInitialized = false;


uint8_t twinkleShape(uint8_t phase, uint8_t peak) {
  uint8_t tri = (phase < 128) ? phase : 255 - phase;
  uint16_t sq = ((uint16_t)tri * tri) >> 7;
  return ((uint16_t)sq * peak) / 126;
}


uint8_t takeTicks(unsigned long t, unsigned long *last) {
  unsigned long dt = (t - *last) / 10;
  if (dt > 10) {
    *last = t;
    return 1;
  }
  *last += dt * 10;
  return (uint8_t)dt;
}


uint8_t twPhase[20];
uint8_t twSpeed[20];
uint8_t twRest[20];
unsigned long twLastTick = 0;


uint8_t newTwinkleRest() {
  return ((uint16_t)rand8() * 100) >> 8;
}


void initTwinkle() {
  for (uint8_t i = 0; i < 20; i++) {
    twPhase[i] = rand8();
    twSpeed[i] = randRange(2, 6);
    twRest[i] = newTwinkleRest();
  }
}


void effectTwinkle(unsigned long t) {
  uint8_t ticks = takeTicks(t, &twLastTick);

  for (uint8_t i = 0; i < 20; i++) {
    if (twRest[i] > 0) {
      twRest[i] = (twRest[i] > ticks) ? twRest[i] - ticks : 0;
      level[i] = 0;
      continue;
    }
    uint8_t before = twPhase[i];
    twPhase[i] += twSpeed[i] * ticks;
    if (twPhase[i] < before) {
      twPhase[i] = 0;
      twSpeed[i] = randRange(2, 6);
      twRest[i] = newTwinkleRest();
    }
    level[i] = twinkleShape(twPhase[i], 33);
  }
}


void effectFlash(unsigned long t) {
  uint16_t pos = t % 1000;
  bool oddOn = pos < 500;
  if (!oddOn) pos -= 500;

  uint8_t on = 16;
  if (pos < 120) {
    on = ((uint16_t)pos * 16) / 120;
  }
  uint8_t odd = oddOn ? on : 16 - on;

  for (uint8_t i = 0; i < 20; i++) {
    level[i] = (i & 1) ? odd : 16 - odd;
  }
}


void effectChase(unsigned long t) {
  uint8_t step = (t / 120) % 5;
  uint8_t tail = (step + 4) % 5;
  for (uint8_t i = 0; i < 20; i++) {
    uint8_t g = i % 5;
    if (g == step)      level[i] = 33;
    else if (g == tail) level[i] = 8;
    else                level[i] = 0;
  }
}


uint8_t sparkle[20];
unsigned long spLastTick = 0;


void addSparkles(unsigned long t, bool show) {
  uint8_t ticks = takeTicks(t, &spLastTick);

  for (uint8_t k = 0; k < ticks; k++) {
    for (uint8_t i = 0; i < 20; i++) {
      sparkle[i] = (sparkle[i] > 2) ? sparkle[i] - 2 : 0;
    }
    if (rand8() < 15) {
      sparkle[rand8() % 20] = 33;
    }
  }

  if (!show) return;
  for (uint8_t i = 0; i < 20; i++) {
    if (sparkle[i] > level[i]) level[i] = sparkle[i];
  }
}


void updateEffect(unsigned long t) {
  uint8_t mode = (t / 3000) % 3;
  switch (mode) {
    case 0:  effectTwinkle(t); break;
    case 1:  effectFlash(t);   break;
    default: effectChase(t);   break;
  }
  addSparkles(t, mode != 1);
}


uint8_t starPhase = 128;
uint8_t starSpeed = 2;
uint8_t starGlint = 0;
unsigned long starLastTick = 0;


void updateStar(unsigned long t) {
  uint8_t ticks = takeTicks(t, &starLastTick);

  for (uint8_t k = 0; k < ticks; k++) {
    uint8_t before = starPhase;
    starPhase += starSpeed;
    if (starPhase < before) {
      starSpeed = randRange(2, 6);
    }

    starGlint = (starGlint > 12) ? starGlint - 12 : 0;
    if (rand8() < 2) starGlint = 255;
  }

  uint8_t out = 4 + twinkleShape(starPhase, 123);
  if (starGlint > out) out = starGlint;
  analogWrite(powerLedPin, out);
}


void renderFrame() {
  for (uint8_t i = 0; i < 20; i++) {
    uint8_t b = ((uint16_t)level[i] * master) >> 8;
    if (b == 0) continue;

    uint8_t dm = ledMasks[i].dir_mask;

    PORTB.OUTCLR = dm;
    PORTB.OUTSET = ledMasks[i].out_mask;
    PORTB.DIRSET = dm;

    _delay_loop_1(b);

    PORTB.DIRCLR = dm;
  }
}


void setup() {
  // in-rush prevention
  delay(300);


  // enable bypass MOSFET
  pinMode(powerBypassPin, OUTPUT);
  digitalWrite(powerBypassPin, LOW);


  // enable power LED
  pinMode(powerLedPin, OUTPUT);
  analogWrite(powerLedPin, 0);

  // pre-calculate hardware bitmasks
  for (int i = 0; i < 20; i++) {
    uint8_t aMask = (1 << (leds[i].anodeIdx + 1));
    uint8_t cMask = (1 << (leds[i].cathodeIdx + 1));
    ledMasks[i].dir_mask = aMask | cMask;
    ledMasks[i].out_mask = aMask;
  }


  PORTB.DIRCLR = 0x3E;

  initTwinkle();


  uint32_t startupStart = millis();
  twLastTick = 0;
  effectTwinkle(0);


  while (millis() - startupStart < 300) {
    uint32_t elapsed = millis() - startupStart;
    master = (elapsed * 255) / 300;
    renderFrame();
    analogWrite(powerLedPin, (elapsed * 127) / 300);
  }


  master = 255;
  setupEndTime = millis();
  twLastTick = 0;
}


unsigned long lastUpdate = 0;


void loop() {
  unsigned long t = millis() - setupEndTime;


  if (t - lastUpdate >= 10) {
    lastUpdate = t;

    updateEffect(t);

    if (t < 10000) {

      updateStar(t);

    } else {

      // easter egg
      if (!morseEngineInitialized) {
        lastMorseTransition = t;
        morseIndex = 0;
        analogWrite(powerLedPin, morseSequence[morseIndex].pinState ? 127 : 0);
        morseEngineInitialized = true;
      }


      unsigned long requiredDuration = (unsigned long)morseSequence[morseIndex].units * MORSE_UNIT;


      if (t - lastMorseTransition >= requiredDuration) {
        morseIndex = (morseIndex + 1) % morseLength;
        lastMorseTransition = t;

        analogWrite(powerLedPin, morseSequence[morseIndex].pinState ? 127 : 0);
      }
    }
  }

  renderFrame();
}
