#pragma once
#include <cmath>

namespace gameplay {
// Consume both fingers until release. A changed pair must establish a new span.
class ExitPinch {
    unsigned pair_ = 0;
    double initial_ = 0;
    bool consuming_ = false;
public:
    bool consuming() const { return consuming_; }
    bool update(unsigned mask, int dx, int dy) {
        if (!mask) consuming_ = false;
        unsigned rest = mask & (mask - 1);
        if (rest) consuming_ = true;
        if (!rest || (rest & (rest - 1))) {
            pair_ = 0;
            return false;
        }
        double span = std::hypot(double(dx), double(dy));
        if (pair_ != mask) {
            pair_ = mask;
            initial_ = span;
            return false;
        }
        return initial_ - span >= 64 && span <= initial_ * 0.70;
    }
};
} // namespace gameplay
