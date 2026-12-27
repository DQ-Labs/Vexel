#pragma once

#include "dsp/LFOEngine.h"
#include "dsp/ModulationMatrix.h"
#include <array>
#include <cmath>
#include <deque>
#include <vector>

namespace vexel {

struct PatchSnapshot {
    std::vector<float> paramNormValues;
    ModulationMatrix::Storage modRoutes{};
    std::array<std::vector<LFONode>, 3> lfoNodes;
    int presetIndex = -1;
    bool patchModified = false;

    bool equals(const PatchSnapshot& other) const noexcept {
        if (paramNormValues.size() != other.paramNormValues.size()) return false;
        for (size_t i = 0; i < paramNormValues.size(); ++i) {
            if (std::abs(paramNormValues[i] - other.paramNormValues[i]) > 1e-4f) return false;
        }
        for (size_t i = 0; i < modRoutes.routes.size(); ++i) {
            const auto& a = modRoutes.routes[i];
            const auto& b = other.modRoutes.routes[i];
            if (a.active != b.active) return false;
            if (a.active) {
                if (a.source != b.source || a.dest != b.dest || std::abs(a.depth - b.depth) > 1e-4f) {
                    return false;
                }
            }
        }
        for (size_t l = 0; l < 3; ++l) {
            if (lfoNodes[l].size() != other.lfoNodes[l].size()) return false;
            for (size_t n = 0; n < lfoNodes[l].size(); ++n) {
                if (std::abs(lfoNodes[l][n].x - other.lfoNodes[l][n].x) > 1e-4f ||
                    std::abs(lfoNodes[l][n].y - other.lfoNodes[l][n].y) > 1e-4f ||
                    std::abs(lfoNodes[l][n].tension - other.lfoNodes[l][n].tension) > 1e-4f) {
                    return false;
                }
            }
        }
        return true;
    }
};

class PatchUndoHistory {
public:
    static constexpr size_t kMaxSteps = 100;

    void reset(PatchSnapshot initial) {
        history_.clear();
        history_.push_back(std::move(initial));
        cursor_ = 0;
    }

    bool commit(PatchSnapshot snapshot) {
        if (history_.empty()) {
            history_.push_back(std::move(snapshot));
            cursor_ = 0;
            return true;
        }
        if (history_[cursor_].equals(snapshot)) {
            return false;
        }
        // Discard any redo tail beyond cursor
        while (history_.size() > cursor_ + 1) {
            history_.pop_back();
        }
        history_.push_back(std::move(snapshot));
        cursor_ = history_.size() - 1;

        // Retain at most kMaxSteps undo steps (kMaxSteps + 1 total snapshots)
        while (history_.size() > kMaxSteps + 1) {
            history_.pop_front();
            if (cursor_ > 0) --cursor_;
        }
        return true;
    }

    bool canUndo() const noexcept {
        return !history_.empty() && cursor_ > 0;
    }

    bool canRedo() const noexcept {
        return !history_.empty() && cursor_ + 1 < history_.size();
    }

    size_t getUndoDepth() const noexcept {
        return history_.empty() ? 0 : cursor_;
    }

    size_t getRedoDepth() const noexcept {
        return history_.empty() ? 0 : (history_.size() - 1 - cursor_);
    }

    const PatchSnapshot* undo() noexcept {
        if (!canUndo()) return nullptr;
        --cursor_;
        return &history_[cursor_];
    }

    const PatchSnapshot* redo() noexcept {
        if (!canRedo()) return nullptr;
        ++cursor_;
        return &history_[cursor_];
    }

    const PatchSnapshot* current() const noexcept {
        if (history_.empty()) return nullptr;
        return &history_[cursor_];
    }

private:
    std::deque<PatchSnapshot> history_;
    size_t cursor_ = 0;
};

} // namespace vexel
