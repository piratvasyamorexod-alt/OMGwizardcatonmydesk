#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace wizard {
inline constexpr int frame_size = 224;
inline constexpr int fps = 30;
inline constexpr int walk_frames = 36;
// Astra InkCat v2: 52 px per 36 frames on the 440 px master canvas.
inline constexpr double stride_pixels = 52.0 * frame_size / 440.0;
enum class Clip { right, left };
struct Pose { Clip clip; int frame; double x; };

class Patrol {
public:
    void reset(double left, double right) noexcept {
        const double width = std::max(0.0, right - left);
        const int cycles = std::max(1, static_cast<int>(width / stride_pixels));
        const double span = std::min(width, cycles * stride_pixels);
        left_ = left + (width-span)*0.5;
        right_ = left_ + span;
        walk_ticks_ = cycles * walk_frames;
        phase_ = 0;
        rightward_ = true;
    }
    Pose pose() const noexcept {
        const double t = static_cast<double>(phase_) / walk_ticks_;
        return {rightward_ ? Clip::right : Clip::left, phase_ % walk_frames,
                rightward_ ? left_ + (right_-left_)*t : right_ - (right_-left_)*t};
    }
    void advance() noexcept {
        ++phase_;
        if (phase_ == walk_ticks_) {
            phase_ = 0;
            rightward_ = !rightward_;
        }
    }
    [[nodiscard]] int walk_ticks() const noexcept { return walk_ticks_; }
    [[nodiscard]] double left_boundary() const noexcept { return left_; }
    [[nodiscard]] double right_boundary() const noexcept { return right_; }
private:
    int phase_ = 0, walk_ticks_ = walk_frames;
    bool rightward_ = true;
    double left_ = 0, right_ = 0;
};
}
