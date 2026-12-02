#pragma once

#include <stdint.h>

// The 16 hand-drawn stickers from assets/moods, one semantic pose each, plus a
// derived blink frame (the sleepy pose with the detached Zzz removed by
// tools/prep_pet_sprites.py). Keep this list in sync with POSES in that tool.
enum class PetExpression : uint8_t {
  Happy,
  Excited,
  Wink,
  Cool,
  Love,
  Bored,
  Sad,
  KO,
  Peace,
  Starstruck,
  Kiss,
  Shocked,
  Angry,
  Thinking,
  Dizzy,
  Sleepy,
  Blink,
  Count,
};

inline const char* petExpressionName(PetExpression e) {
  switch (e) {
    case PetExpression::Happy:      return "happy";
    case PetExpression::Excited:    return "excited";
    case PetExpression::Wink:       return "wink";
    case PetExpression::Cool:       return "cool";
    case PetExpression::Love:       return "love";
    case PetExpression::Bored:      return "bored";
    case PetExpression::Sad:        return "sad";
    case PetExpression::KO:         return "ko";
    case PetExpression::Peace:      return "peace";
    case PetExpression::Starstruck: return "starstruck";
    case PetExpression::Kiss:       return "kiss";
    case PetExpression::Shocked:    return "shocked";
    case PetExpression::Angry:      return "angry";
    case PetExpression::Thinking:   return "thinking";
    case PetExpression::Dizzy:      return "dizzy";
    case PetExpression::Sleepy:     return "sleepy";
    case PetExpression::Blink:      return "blink";
    default:                        return "happy";
  }
}
