#pragma once
#include <Arduino.h>

// ======================= ЗВУК =======================
// Буззер на D4 (PD4). Звук формируем сами на Timer2, а не через tone():
// tone() задаёт только частоту, а нам нужна ещё и громкость.
// Громкость = ширина импульса: 100 % это меандр (скважность 50 %).
// ВАЖНО: tone() и analogWrite() на D3/D11 в проекте больше использовать нельзя.
// D11: программное управление яркостью RGB через переполнение Timer2.

struct Note {
  uint16_t freq;   // Гц (не ниже 1960), 0 = пауза
  uint16_t ms;     // длительность
  uint8_t  vol;    // громкость 0..100
};

// Резонанс буззера 4000 Гц, поэтому все ноты держим рядом с ним.

// Загрузка: тихо -> громко, ровно 3 секунды (LOAD_MS)
const Note MEL_BOOT[] PROGMEM = {
  {3136, 200,  4}, {0, 40, 0},
  {3520, 200,  6}, {0, 40, 0},
  {3951, 200,  9}, {0, 40, 0},
  {3322, 200, 12}, {0, 40, 0},
  {3729, 200, 16}, {0, 40, 0},
  {4186, 200, 22}, {0, 40, 0},
  {3520, 200, 29}, {0, 40, 0},
  {3951, 200, 38}, {0, 40, 0},
  {4186, 200, 50}, {0, 40, 0},
  {3729, 200, 63}, {0, 40, 0},
  {3951, 200, 80}, {0, 40, 0},
  {4000, 360, 100},
};

// Ожидание: медленная спокойная мелодия по кругу
const Note MEL_CALM[] PROGMEM = {
  {3520,  600, 35}, {3951, 600, 40}, {4186, 1000, 45},
  {3951,  600, 40}, {3520, 600, 35}, {3322, 1000, 35}, {0,  500, 0},
  {3520,  600, 35}, {3951, 600, 40}, {3729,  600, 40},
  {3520, 1400, 35}, {0,   2000, 0},
};

// Короткие сигналы интерфейса
const Note SND_CLICK[] PROGMEM = { {4000, 50, 100} };
const Note SND_OK[]    PROGMEM = { {4000, 60, 100}, {0, 40, 0}, {4000, 90, 100} };
const Note SND_ERROR[] PROGMEM = { {4000, 90, 100}, {0, 60, 0}, {4000, 90, 100}, {0, 260, 0} };

#define NOTES(m) (sizeof(m) / sizeof((m)[0]))

// ---------- Генератор на Timer2 ----------
// Проверка TCNT2: если прерывание опоздало (занят I2C), пропускаем импульс без треска
volatile uint8_t blueDuty = 0;
volatile bool buzzerOn = false;
ISR(TIMER2_OVF_vect) {
  static uint8_t bluePhase = 0;
  uint8_t duty = blueDuty;
  uint8_t next = bluePhase + duty;
  if (duty == 255 || next < bluePhase) PORTB |= _BV(PB3);
  else PORTB &= ~_BV(PB3);
  bluePhase = next;
  if (buzzerOn && TCNT2 < OCR2B) PORTD |= _BV(PD4);
}
ISR(TIMER2_COMPB_vect) { PORTD &= ~_BV(PD4); }

void toneOff() {
  buzzerOn = false;
  TIMSK2 = _BV(TOIE2);
  OCR2A = 124;
  PORTD &= ~_BV(PD4);
}

void toneSet(uint16_t freq, uint8_t vol) {
  if (freq == 0 || vol == 0) { toneOff(); return; }
  uint8_t top = 500000UL / freq - 1;              // тик таймера 2 мкс
  uint8_t width = (uint16_t)(top + 1) * vol / 200;
  if (width < 3) width = 3;
  OCR2A = top;
  OCR2B = width;
  buzzerOn = true;
  TIMSK2 = _BV(TOIE2) | _BV(OCIE2B);
}

// ---------- Проигрыватель (без delay) ----------
const Note* melPtr = nullptr;
uint8_t  melLen = 0, melIdx = 0;
bool     melRepeat = false, melSoft = false;
uint32_t melStart = 0;
Note     melCur;

void soundStop() {
  melPtr = nullptr;
  toneOff();
}

// Вызывать в каждом проходе loop()
void soundTick() {
  if (!melPtr) return;

  uint32_t t = millis() - melStart;
  if (t >= melCur.ms) {
    if (++melIdx >= melLen) {
      if (!melRepeat) { soundStop(); return; }
      melIdx = 0;
    }
    melStart += melCur.ms;
    memcpy_P(&melCur, &melPtr[melIdx], sizeof(Note));
    t = millis() - melStart;
  }

  uint8_t vol = melCur.vol;
  if (melSoft) {                                  // мягкая атака и затухание
    const uint16_t ATTACK = 150, RELEASE = 250;
    if (t < ATTACK) {
      vol = vol * t / ATTACK;
    } else if (t + RELEASE > melCur.ms) {
      uint32_t left = t < melCur.ms ? melCur.ms - t : 0;
      vol = vol * left / RELEASE;
    }
  }
  toneSet(melCur.freq, vol);
}

// repeat - играть по кругу, soft - плавные ноты
void soundPlay(const Note* melody, uint8_t len, bool repeat = false, bool soft = false) {
  melPtr = melody;
  melLen = len;
  melIdx = 0;
  melRepeat = repeat;
  melSoft = soft;
  memcpy_P(&melCur, &melPtr[0], sizeof(Note));
  melStart = millis();
  soundTick();
}

void soundInit() {
  pinMode(4, OUTPUT);
  TCCR2A = _BV(WGM21) | _BV(WGM20);               // Fast PWM, TOP = OCR2A
  TCCR2B = _BV(WGM22) | _BV(CS21) | _BV(CS20);    // делитель 32
  toneOff();
}
