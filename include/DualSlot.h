#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

// Caller supplies synchronization. Fixed storage, FIFO reliable + latest high rate.
class DualSlot {
 public:
  struct Item { char json[256]{}; uint32_t received=0; };
  bool push(const char* json, uint32_t now, bool reliable) {
    if (!json || (reliable && count_ == 8)) return false;
    const size_t length = std::strlen(json);
    if (length >= sizeof(fast_.json)) return false;
    Item& slot = reliable ? queue_[(head_ + count_) % 8] : fast_;
    std::memcpy(slot.json, json, length + 1);
    slot.received = now;
    if (reliable) ++count_;
    else fastPending_ = true;
    return true;
  }
  bool pop(Item& item) {
    if (count_ && (!fastPending_ || preferReliable_)) {
      item=queue_[head_]; head_=(head_+1)%8; --count_; preferReliable_=false; return true;
    }
    if (fastPending_) { item=fast_; fastPending_=false; preferReliable_=true; return true; }
    return false;
  }
  void clear() { head_=count_=0; fastPending_=false; preferReliable_=true; }
 private:
  Item fast_,queue_[8]; size_t head_=0,count_=0;
  bool fastPending_=false,preferReliable_=true;
};
