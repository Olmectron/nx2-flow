// SPDX-License-Identifier: GPL-2.0-or-later

#include <cstdio>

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

} // namespace

int main() {
    TestRoundRect();
    TestCoverSampling();
    TestCoverEdge();
    std::printf("%d rendering checks, %d failed\n", checks, failures);
    return failures != 0;
}
