#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace wizard {
inline constexpr int frame_size = 224;
inline constexpr int fps = 30;
inline constexpr int walk_frames = 36;
inline constexpr int turn_frames = 18;
// Root motion derived from Blender's 0.78-unit gait, 67 deg heading and 4.25-unit camera.
inline constexpr double stride_pixels = 0.78 * 0.920504853452 * frame_size / 4.25;
enum class Clip { right, left, turn };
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
        turning_ = false;
    }
    Pose pose() const noexcept {
        if (turning_)
            return {Clip::turn, rightward_ ? phase_ : turn_frames-1-phase_, rightward_ ? right_ : left_};
        const double t = static_cast<double>(phase_) / walk_ticks_;
        return {rightward_ ? Clip::right : Clip::left, phase_ % walk_frames,
                rightward_ ? left_ + (right_-left_)*t : right_ - (right_-left_)*t};
    }
    void advance() noexcept {
        ++phase_;
        if (turning_) {
            if (phase_ == turn_frames) {
                phase_ = 0;
                turning_ = false;
                rightward_ = !rightward_;
            }
        } else if (phase_ == walk_ticks_) {
            turning_ = true;
            phase_ = 0;
        }
    }
    [[nodiscard]] int walk_ticks() const noexcept { return walk_ticks_; }
    [[nodiscard]] double left_boundary() const noexcept { return left_; }
    [[nodiscard]] double right_boundary() const noexcept { return right_; }
private:
    int phase_ = 0, walk_ticks_ = walk_frames;
    bool rightward_ = true, turning_ = false;
    double left_ = 0, right_ = 0;
};
}
