#pragma once
#include <atomic>
// Fewer effects (light_effects=1, live): leaves out particle batches past a limit per frame, and all
// rain and snow. Purely what is drawn: nothing the game knows about the world changes.
void startEffects();

// How many particle batches a frame may still draw. A batch is one emitter, or all particles of one
// kind. Batches can be handed in from several threads.
class BatchAllowance {
public:
    explicit BatchAllowance(int limit) : limit_(limit) {}
    void newFrame() { used_.store(0, std::memory_order_relaxed); }
    bool take() { return used_.fetch_add(1, std::memory_order_relaxed) < limit_; }
private:
    const int limit_;
    std::atomic<int> used_{ 0 };
};
