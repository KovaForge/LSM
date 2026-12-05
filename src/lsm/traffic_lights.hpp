#pragma once
#include "streamer.hpp"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

// The traffic lights of an independent window as one antialiased image (ARGB, straight alpha),
// in render pixels: the pill that covers macOS's sharing badge, the three buttons and, while the
// pointer is over them, their glyphs. Coverage comes from exact distances to each shape's edge.
namespace lsm::lnx {
struct LightsImage {
    int ox = 0, oy = 0, W = 0, H = 0;
    std::vector<uint32_t> px;
};

inline LightsImage render_lights(const std::vector<GuestWindow::Button>& b, const SDL_FRect& dst, float sx, float sy,
                                 const uint8_t (&chrome_bg)[3], bool active, bool hot) {
    LightsImage img;
    struct P { float x, y; };
    // Signed distances in render pixels; coverage = clamp(0.5 - d), which antialiases exactly.
    auto circle_d = [](P p, P c, float r) { return std::hypot(p.x - c.x, p.y - c.y) - r; };
    auto segment_d = [](P p, P a, P b2) {
        const float dx = b2.x - a.x, dy = b2.y - a.y, l2 = std::max(1e-6f, dx * dx + dy * dy);
        const float t = std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / l2, 0.0f, 1.0f);
        return std::hypot(p.x - a.x - t * dx, p.y - a.y - t * dy);
    };
    auto triangle_d = [&](P p, P a, P b2, P c) {
        const float d = std::min({segment_d(p, a, b2), segment_d(p, b2, c), segment_d(p, c, a)});
        auto side = [](P p0, P p1, P q) { return (p1.x - p0.x) * (q.y - p0.y) - (p1.y - p0.y) * (q.x - p0.x); };
        const bool neg = side(a, b2, p) < 0 || side(b2, c, p) < 0 || side(c, a, p) < 0;
        const bool pos = side(a, b2, p) > 0 || side(b2, c, p) > 0 || side(c, a, p) > 0;
        return (neg && pos) ? d : -d;
    };

    const float cy = (b[0].y + b[0].h / 2.0f), half = 11;
    const float x0 = b[0].x - 10, x1 = b[2].x + b[2].w + 10;
    const float pr = half * sy;
    const float pl = dst.x + x0 * sx, pw = (x1 - x0) * sx, pt = dst.y + (cy - half) * sy;
    const int ox = int(std::floor(pl)) - 2, oy = int(std::floor(pt)) - 2;
    const int W = int(std::ceil(pw)) + 6, H = int(std::ceil(2 * pr)) + 6;
    if (W < 1 || H < 1) return img;

    struct Shape { int kind; P a, b, c; float r; float rgb[3]; };   // 0 pill, 1 circle, 2 line, 3 triangle
    std::vector<Shape> shapes;
    Shape pill{0, {pl + pr, pt + pr}, {pl + pw - pr, pt + pr}, {}, pr, {chrome_bg[2] / 255.f, chrome_bg[1] / 255.f, chrome_bg[0] / 255.f}};
    shapes.push_back(pill);
    static constexpr float kColour[3][3] = {{255, 95, 87}, {254, 188, 46}, {40, 200, 64}};
    static constexpr float kGlyph[3][3] = {{76, 0, 0}, {100, 60, 0}, {0, 70, 0}};
    for (int i = 0; i < 3; ++i) {
        const float d = std::min(b[i].w, b[i].h) * 0.88f;
        const float bx = dst.x + (b[i].x + b[i].w / 2.0f) * sx, by = dst.y + (b[i].y + b[i].h / 2.0f) * sy;
        const bool lit = (active || hot) && b[i].enabled;
        Shape circ{1, {bx, by}, {}, {}, d / 2 * sx, {}};
        for (int k = 0; k < 3; ++k) circ.rgb[k] = (lit ? kColour[i][k] : 208.0f) / 255.f;
        shapes.push_back(circ);
        if (!hot || !lit) continue;
        // The glyphs macOS shows while the pointer is over the group: x, minus, two arrows.
        const float u = d * sx / 14.0f, w = 1.3f * u;
        float g[3]; for (int k = 0; k < 3; ++k) g[k] = kGlyph[i][k] / 255.f;
        auto add = [&](Shape s) { std::copy(g, g + 3, s.rgb); shapes.push_back(s); };
        if (i == 0) {
            add({2, {bx - 2.6f * u, by - 2.6f * u}, {bx + 2.6f * u, by + 2.6f * u}, {}, w / 2, {}});
            add({2, {bx - 2.6f * u, by + 2.6f * u}, {bx + 2.6f * u, by - 2.6f * u}, {}, w / 2, {}});
        } else if (i == 1) {
            add({2, {bx - 3.3f * u, by}, {bx + 3.3f * u, by}, {}, w / 2, {}});
        } else {
            add({3, {bx + 3.4f * u, by - 3.4f * u}, {bx - 0.6f * u, by - 3.4f * u}, {bx + 3.4f * u, by + 0.6f * u}, 0, {}});
            add({3, {bx - 3.4f * u, by + 3.4f * u}, {bx + 0.6f * u, by + 3.4f * u}, {bx - 3.4f * u, by - 0.6f * u}, 0, {}});
        }
    }

    img.ox = ox; img.oy = oy; img.W = W; img.H = H;
    std::vector<uint32_t>& px = img.px;
    px.assign(size_t(W) * H, 0);
    for (int j = 0; j < H; ++j) {
        for (int i = 0; i < W; ++i) {
            const P p{ox + i + 0.5f, oy + j + 0.5f};
            float rgb[3] = {0, 0, 0}, alpha = 0;   // premultiplied, painted back to front
            for (const Shape& sh : shapes) {
                float d;
                switch (sh.kind) {
                    case 0: d = segment_d(p, sh.a, sh.b) - sh.r; break;
                    case 1: d = circle_d(p, sh.a, sh.r); break;
                    case 2: d = segment_d(p, sh.a, sh.b) - sh.r; break;
                    default: d = triangle_d(p, sh.a, sh.b, sh.c); break;
                }
                const float cov = std::clamp(0.5f - d, 0.0f, 1.0f);
                if (cov <= 0) continue;
                for (int k = 0; k < 3; ++k) rgb[k] = sh.rgb[k] * cov + rgb[k] * (1 - cov);
                alpha = cov + alpha * (1 - cov);
            }
            auto q = [&](float v) { return uint32_t(std::clamp(alpha > 0 ? v / alpha : 0.0f, 0.0f, 1.0f) * 255 + 0.5f); };
            px[size_t(j) * W + i] = (uint32_t(std::clamp(alpha, 0.0f, 1.0f) * 255 + 0.5f) << 24) | (q(rgb[0]) << 16) | (q(rgb[1]) << 8) | q(rgb[2]);
        }
    }
    return img;
}
}
