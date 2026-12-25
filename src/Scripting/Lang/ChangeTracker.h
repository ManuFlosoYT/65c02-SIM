#pragma once

#include "Value.h"
#include <unordered_map>
#include <utility>

namespace System::Hardware::Scripting::Lang {

struct ChangedExpr;

class ChangeTracker {
public:
    [[nodiscard]] inline bool checkAndUpdate(const ChangedExpr* expr, Value current) {
        auto it = prevValues_.find(expr);
        if (it == prevValues_.end()) {
            prevValues_.emplace(expr, std::move(current));
            return false;
        }

        const bool changed = !isEqual(current, it->second);
        it->second = std::move(current);
        return changed;
    }

    inline void clear() noexcept {
        prevValues_.clear();
    }

private:
    std::unordered_map<const ChangedExpr*, Value> prevValues_;
};

} // namespace System::Hardware::Scripting::Lang
