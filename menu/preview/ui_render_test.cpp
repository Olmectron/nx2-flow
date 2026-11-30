// SPDX-License-Identifier: GPL-2.0-or-later

#include <cstdio>
#include <limits>

#include "ui_views.h"

namespace {

namespace Ui = SwitchFrontend::Ui;

constexpr auto Black = Ui::MakeColor(0, 0, 0);
constexpr auto White = Ui::MakeColor(255, 255, 255);

int checks = 0;
int failures = 0;

void Check(bool condition, const char* message) {
    ++checks;
    if (!condition) {
        ++failures;
        std::fprintf(stderr, "FAILED: %s\n", message);
    }
}

Ui::u32 Pixel(Ui::Canvas& canvas, int x, int y) {
    return canvas.Data()[y * canvas.Width() + x];
}

void TestRoundRect() {
    Ui::Canvas canvas;
    canvas.Clear(Black);
    canvas.FillRoundRect(3, 3, 8, 8, 4, White);
    const auto edge = Pixel(canvas, 4, 4);
    Check(edge != Black && edge != White, "rounded corner blends the edge pixel");
    Check(Pixel(canvas, 4, 4) == Pixel(canvas, 9, 9), "opposite corners match");
    Check(Pixel(canvas, 6, 6) == White, "rounded rectangle keeps an opaque center");
    Check(Pixel(canvas, 3, 3) == Black, "outside of the corner remains untouched");
}

void TestCoverSampling() {
    const Ui::Image cover{2, 1, {Black, White}};
    const Ui::Image transparent{1, 1, {Ui::MakeColor(70, 80, 90, 0)}};
    Check(Ui::SampleImage(cover, 0.5f, 0) == Ui::MakeColor(128, 128, 128),
          "bilinear sampling of neighboring texels");
    Check(Ui::SampleImage(cover, 3, -1) == White, "sampling clamps to image bounds");
    Check(Ui::SampleImage(transparent, 0.5f, -0.5f) == transparent.px.front(),
          "sampling a one-pixel cover preserves its alpha");
}

void TestCoverEdge() {
    Ui::Canvas canvas;
    canvas.Clear(Black);
    const Ui::Image cover{1, 1, {White}};
    const Ui::Quad quad{2.5f, 6.5f, 1, 4, 1, 4};
    Ui::BlitQuad(canvas, cover, quad, 0, 1, 0, Black, false, true);
    constexpr auto half = Ui::MakeColor(127, 127, 127);
    Check(Pixel(canvas, 2, 2) == half, "half-covered left edge blends with the background");
    Check(Pixel(canvas, 6, 2) == half, "half-covered right edge blends with the background");
    Check(Pixel(canvas, 3, 2) == White, "cover interior keeps its full color");
    Check(Pixel(canvas, 7, 2) == Black, "pixels outside the cover remain untouched");
}

void TestCaseTriangleEdge() {
    Ui::Canvas canvas;
    canvas.Resize(32, 32);
    canvas.Clear(Black);
    Ui::FillBoxTriangle(canvas, nullptr, White, {}, {4.5f, 4, 1, 0.5f, 0.5f},
                        {14.5f, 4, 1, 0.5f, 0.5f}, {4.5f, 14, 1, 0.5f, 0.5f},
                        0, Black, false, -1, 0, 2);
    Check(Pixel(canvas, 4, 7) == Ui::MakeColor(127, 127, 127),
          "half-covered 3D case silhouette blends a triangle edge");
}

void TestJoinedCoverEdges() {
    Ui::Canvas canvas;
    canvas.Resize(32, 48);
    const Ui::Image cover{1, 1, {White}};
    for (const float joint : {7.25f, 7.5f, 7.75f}) {
        const Ui::Quad left{2.25f, joint, 4, 20, 4, 20};
        const Ui::Quad right{joint, 13.75f, 4, 20, 4, 20};
        for (const bool spine_left : {false, true}) {
            canvas.Clear(Black);
            const Ui::QuadJoins joins{.left = !spine_left, .right = spine_left};
            Ui::BlitQuad(canvas, cover, spine_left ? left : right, 0, 1, 0, Black, false, false, 0, joins);
            Ui::BlitQuad(canvas, cover, spine_left ? right : left, 0, 1, 0, Black, false, true);
            Check(Pixel(canvas, 7, 10) == White,
                  "opaque faces fill the fractional joint on either side of the cover");
        }

        canvas.Clear(Black);
        Ui::BlitQuad(canvas, cover, left, 0, 1, 0, Black, true, false, 0, {.right = true});
        Ui::BlitQuad(canvas, cover, right, 0, 1, 0, Black, true, false, 0, {.left = true});
        Check(Pixel(canvas, 7, 24) == Pixel(canvas, 6, 24) &&
              Pixel(canvas, 7, 24) == Pixel(canvas, 8, 24) && Pixel(canvas, 7, 24) != Black,
              "joined reflections fade exactly once on the split column");
    }
}

void TestClippedDrawing() {
    Ui::Canvas canvas;
    canvas.Resize(32, 32);
    canvas.Clear(Black);
    const Ui::Image cover{1, 1, {White}};
    canvas.FillRoundRect(std::numeric_limits<int>::max() - 2, 4, 8, 8, 4, White);
    Ui::BlitQuad(canvas, cover, {3.0e9f, 3.1e9f, 4, 8, 4, 8}, 0, 1, 0, Black, false, true);
    Ui::BlitQuad(canvas, cover, {2, 14, 3.0e9f, 8, 3.0e9f, 8}, 0, 1, 0, Black, false, true);
    Check(std::all_of(canvas.Data(), canvas.Data() + 32 * 32,
                      [](Ui::u32 pixel) { return pixel == Black; }),
          "fully clipped shapes leave the canvas untouched");

    canvas.FillRoundRect(-3, 3, 8, 8, 3, White);
    Check(Pixel(canvas, 0, 6) == White && Pixel(canvas, 5, 6) == Black,
          "clipping a rounded rectangle preserves its visible interior");

    canvas.Clear(Black);
    const float far_left = static_cast<float>(std::numeric_limits<int>::min());
    Ui::FillBoxTriangle(canvas, nullptr, White, {}, {far_left, 4, 1, 0.5f, 0.5f},
                        {12, 4, 1, 0.5f, 0.5f}, {12, 20, 1, 0.5f, 0.5f},
                        0, Black, false, -1, 0, 7);
    Check(Pixel(canvas, 10, 10) == White && Pixel(canvas, 13, 10) == Black,
          "clipping a triangle with a distant vertex retains its visible pixels");
}

void TestOpacity() {
    Ui::Canvas canvas;
    canvas.Resize(32, 64);
    canvas.Clear(Black);
    const auto translucent = Ui::MakeColor(255, 255, 255, 128);
    canvas.FillRoundRect(3, 3, 10, 10, 4, translucent);
    const auto half = Ui::MakeColor(128, 128, 128);
    Check(Pixel(canvas, 4, 5) == half && Pixel(canvas, 7, 7) == half,
          "opaque coverage applies source alpha once in the corner and interior");

    canvas.Clear(Black);
    const Ui::Image cover{1, 1, {White}};
    Ui::BlitQuad(canvas, cover, {2, 14, -33.5f, 52.5f, -33.5f, 52.5f}, 0, 1, 0,
                 Black, true, false);
    Check(Pixel(canvas, 10, 20) == Ui::MakeColor(54, 54, 54),
          "interior reflection truncates opacity as on main");
}

} // namespace

int main() {
    TestRoundRect();
    TestCoverSampling();
    TestCoverEdge();
    TestCaseTriangleEdge();
    TestJoinedCoverEdges();
    TestClippedDrawing();
    TestOpacity();
    std::printf("%d rendering checks, %d failed\n", checks, failures);
    return failures != 0;
}
