#include "AnimationManager.h"

#include <math.h>

void AnimationManager::begin(uint32_t now) {
  // Blinking costs one PNG decode when it starts and another when the base
  // expression returns, so keep it occasional rather than constant.
  nextBlink_ = now + random(4500, 8000);
  blinkUntil_ = 0;
}

PetExpression AnimationManager::expression(uint32_t now, PetExpression base,
                                           bool allowBlink) {
  if (!allowBlink) {
    blinkUntil_ = 0;
    if (nextBlink_ < now) nextBlink_ = now + random(3000, 6000);
    return base;
  }

  if (now >= nextBlink_) {
    blinkUntil_ = now + 120;
    nextBlink_ = now + random(4500, 8000);
  }
  return blinking(now) ? PetExpression::Blink : base;
}

MotionOffset AnimationManager::motion(uint32_t now, PetMotion kind) {
  MotionOffset out{0, 0};
  switch (kind) {
    case PetMotion::Idle:
      // Slow breathing with a tiny horizontal sway (an original idle loop).
      out.dy = (int)lroundf(sinf(now * 0.0022f) * 2.0f);
      out.dx = (int)lroundf(sinf(now * 0.0009f) * 2.0f);
      break;

    case PetMotion::Sleep:
      out.dy = (int)lroundf(sinf(now * 0.0011f) * 1.5f);
      break;

    case PetMotion::Happy:
      // Small hop: always upward from rest, never below the contact shadow.
      out.dy = -(int)lroundf(fabsf(sinf(now * 0.0105f)) * 5.0f);
      out.dx = (int)lroundf(sinf(now * 0.0080f) * 1.5f);
      break;

    case PetMotion::Shake:
      out.dx = random(-4, 5);
      out.dy = random(-2, 3);
      break;

    case PetMotion::Eat:
      out.dy = (int)lroundf(sinf(now * 0.0140f) * 1.0f);
      break;
  }
  return out;
}
