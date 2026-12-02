#pragma once

#include <Arduino.h>

#include "PetExpressions.h"

// How the body should move this frame.  Expression selection stays with the
// gameplay code; the animation manager only decides *how* the selected face is
// presented (breathing, bounce, wobble, blink).
enum class PetMotion : uint8_t { Idle, Sleep, Happy, Shake, Eat };

struct MotionOffset {
  int dx;
  int dy;
};

class AnimationManager {
 public:
  void begin(uint32_t now);

  // Returns `base`, or Blink for a short eyelid frame when one is due.
  // `allowBlink` is false during one-shot reactions so a blink can't stomp on
  // the pet's expression.
  PetExpression expression(uint32_t now, PetExpression base, bool allowBlink);

  MotionOffset motion(uint32_t now, PetMotion kind);

  bool blinking(uint32_t now) const { return now < blinkUntil_; }

 private:
  uint32_t nextBlink_ = 0;
  uint32_t blinkUntil_ = 0;
};
