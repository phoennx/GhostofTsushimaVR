#pragma once
#include <cmath>
#include <cwchar>

// render_lens_fit: size the eye image for the angles the lens shows. The runtime's angles arrive after the game
// has allocated its images, so the shape is a pair of factors of render_size, saved for the next start.
namespace lens_fit {
struct Shape { float w = 0, h = 0; };       // 0 = unknown
struct Size { int width = 0, height = 0; }; // 0 = keep the square

inline bool valid(Shape s) { return s.w >= .4f && s.w <= 1 && s.h >= .4f && s.h <= 1; }

// Angles in radians: left, right, up, down (left and down negative). margin = what the square image adds on every
// side. Its horizontal pixel density is kept on both axes; no side ever exceeds the square's.
inline Shape shape(const float (&lens)[2][4], bool bothEyes, float margin) {
    float side[2][4];
    for (int e = 0; e < 2; e++) for (int k = 0; k < 4; k++) {
        side[e][k] = k == 0 || k == 3 ? -lens[e][k] : lens[e][k];
        if (!(side[e][k] > .2f && side[e][k] + margin < 1.45f)) return {};
    }
    if (bothEyes) for (int k = 0; k < 4; k++) side[0][k] = side[1][k] = std::fmax(side[0][k], side[1][k]);
    float width = 0, height = 0, square = 0;
    for (const auto &s : side) {
        width = std::fmax(width, std::tan(s[0]) + std::tan(s[1]));
        height = std::fmax(height, std::tan(s[2]) + std::tan(s[3]));
        square = std::fmax(square, std::tan(s[0] + margin) + std::tan(s[1] + margin));
    }
    const Shape out{width / square, std::fmin(height / square, 1.f)};
    return valid(out) ? out : Shape{};
}
inline Shape parse(const wchar_t *text) {
    Shape s;
    wchar_t extra = 0;
    return std::swscanf(text, L"%fx%f%lc", &s.w, &s.h, &extra) == 2 && valid(s) ? s : Shape{};
}
// The engine aligns its final color, DLSS output and UI to 8.
inline Size size(Shape s, int side) {
    if (!valid(s)) return {};
    const Size out{int(side * s.w / 8 + .5f) * 8, int(side * s.h / 8 + .5f) * 8};
    return out.width >= 512 && out.height >= 512 ? out : Size{};
}
}
