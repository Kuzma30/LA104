// The keys of the DS203 between the pins and KEY::GetKey: the debouncing (in
// the 1 ms timer interrupt, interrupt.c) and the repeat of a held key
// (key.cpp). No hardware here: test/test_keys.cpp runs it on the computer.
//
// The contacts bounce for some ms when a key is pressed, longer when it is
// released, and a worn key opens for a moment while it is held. Without the
// filter each of these was a new press: a menu went on by two or three items.
#ifndef KEYFILTER_H
#define KEYFILTER_H

#include <stdint.h>

enum
{
  KeyPressMs = 10,      // closed for this time: pressed
  KeyReleaseMs = 40,    // open for this time: released
  KeyCount = 12,        // bits of EKeyMask (imports.h): F1..F4 0..3, arrows 8..11

  KeyRepeatFirst = 500, // a held key: the first repeat,
  KeyRepeatSlow = 150,  // the next one, each following 10 ms sooner
  KeyRepeatFast = 50,   // down to this
  KeyRepeatLong = 3000, // held longer than this:
  KeyRepeatMax = 20,    // for long ways (values, positions)
};

typedef struct
{
  uint32_t mask;        // the keys down, debounced
  uint8_t count[KeyCount];
} KeyFilter;

// every ms with the pins; returns the keys pressed just now
static inline uint32_t KeyFilterTick(KeyFilter* f, uint32_t raw)
{
  uint32_t pressed = 0;
  int i;
  for (i = 0; i < KeyCount; i++)
  {
    uint32_t bit = 1u << i;
    if (!((raw ^ f->mask) & bit))
    {
      f->count[i] = 0;
      continue;
    }
    if (++f->count[i] < ((f->mask & bit) ? KeyReleaseMs : KeyPressMs))
      continue;
    f->count[i] = 0;
    f->mask ^= bit;
    pressed |= f->mask & bit;
  }
  return pressed;
}

typedef struct
{
  char key;             // the key reported last, while it is held (0: none)
  uint32_t start, last;
  int delay;
} KeyRepeat;

// pressed: a key pressed since the last call (0: none), it is reported
// always, once, also when it was released meanwhile; held: the key down now;
// repeats: this key repeats while it is held. The key to report or 0.
static inline char KeyRepeatGet(KeyRepeat* r, char pressed, char held, int repeats, uint32_t now)
{
  if (pressed)
  {
    r->key = pressed;
    r->start = r->last = now;
    r->delay = KeyRepeatFirst;
    return pressed;
  }
  if (!held || held != r->key)
  {
    r->key = 0;
    return 0;
  }
  if (!repeats || now - r->last < (uint32_t)r->delay)
    return 0;
  r->last = now;
  if (r->delay == KeyRepeatFirst)
    r->delay = KeyRepeatSlow;
  else if (now - r->start > KeyRepeatLong)
    r->delay = KeyRepeatMax;
  else if (r->delay > KeyRepeatFast)
    r->delay -= 10;
  return held;
}

#endif
