#pragma once
#include "hal/pn532_wrapper.h"

// Observer interface for card events.
class ICardListener {
 public:
  virtual ~ICardListener() = default;
  virtual void OnCardPresent(const TagInfo& info) = 0;
  virtual void OnCardRemoved() {}
};
