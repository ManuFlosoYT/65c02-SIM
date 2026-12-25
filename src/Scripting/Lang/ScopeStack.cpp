#include "ScopeStack.h"

namespace System::Hardware::Scripting::Lang {

ScopeStack::Guard::Guard(ScopeStack* stack, Environment* previous, std::unique_ptr<Environment> owned) noexcept
    : stack_(stack), previous_(previous), owned_(std::move(owned)) {}

ScopeStack::Guard::~Guard() {
    if (stack_ == nullptr) {
        return;
    }
    stack_->current_ = previous_;
    if (owned_ != nullptr) {
        owned_->reset(nullptr);
        if (stack_->pool_.size() < stack_->pool_.capacity()) {
            stack_->pool_.push_back(std::move(owned_));
        }
    }
}

ScopeStack::ScopeStack() : current_(&globals_) {}

ScopeStack::Guard ScopeStack::enterScope() {
    if (pool_.capacity() == 0) {
        pool_.reserve(16);
    }
    Environment* previous = current_;
    std::unique_ptr<Environment> pooled;
    if (!pool_.empty()) {
        pooled = std::move(pool_.back());
        pool_.pop_back();
        pooled->reset(previous);
    } else {
        pooled = std::make_unique<Environment>(previous);
    }
    current_ = pooled.get();
    return Guard{this, previous, std::move(pooled)};
}

} // namespace System::Hardware::Scripting::Lang
