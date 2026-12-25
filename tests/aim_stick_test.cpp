// The on-screen sticks' arithmetic (runtime/aim_stick.h).
#include "../runtime/aim_stick.h"

#include <cstdio>

namespace
{
    int g_checks = 0, g_failed = 0;
    void Check(bool ok, const char* what)
    {
        g_checks++;
        if (!ok) { g_failed++; std::printf("FAILED: %s\n", what); }
    }
    bool Near(float a, float b, float by) { return std::fabs(a - b) <= by; }
}

int main()
{
    using namespace aim_stick;
    const Settings plain;
    float edge = 0;

    // A thumb at rest turns nothing, and just past its wobble turns a little.
    Check(Turn({ 0.03f, -0.02f }, 0, 1, 0.016f, plain, edge).right == 0.0f, "a wobble does not turn the view");
    const Rate small = Turn({ 0.12f, 0 }, 0, 1, 0.016f, plain, edge);
    Check(small.right > 0.0f && small.right < 20.0f, "a small push turns it slowly, where the title's stick does nothing");
    Check(small.up == 0.0f, "sideways is only sideways");

    // It never jumps and never goes down as the push grows.
    float last = 0;
    bool grows = true, smooth = true;
    for (int i = 0; i <= 94; i++)
    {
        edge = 0;
        const float now = Turn({ i / 100.0f, 0 }, 0, 1, 0.016f, plain, edge).right;
        grows = grows && now >= last;
        smooth = smooth && now - last < 8.0f;
        last = now;
    }
    Check(grows, "more push, more turn");
    Check(smooth, "a hundredth of the travel never adds eight degrees a second");

    // A diagonal is as strong both ways, and its direction the thumb's.
    edge = 0;
    const Rate diagonal = Turn({ 0.5f, 0.5f }, 0, 1, 0.016f, plain, edge);
    Check(Near(diagonal.right / kAcross[0], diagonal.up / kUpDown[0], 1e-4f), "a diagonal holds neither axis back");

    // The edge.
    edge = 0;
    Check(Near(Turn({ 1, 0 }, 0, 1, 0.016f, plain, edge).right, kAcross[0], 0.01f), "the edge is full speed at once");
    for (int i = 0; i < 60; i++) Turn({ 1, 0 }, 0, 1, 0.016f, plain, edge);
    Check(Near(Turn({ 1, 0 }, 0, 1, 0.016f, plain, edge).right, kAcross[0] * (1 + kEdgeMore), 0.01f), "held there it grows, to turn round");
    Check(Near(Turn({ 1, 0 }, 1, 1, 0.016f, plain, edge).right, kAcross[1], 0.01f), "and not down the sights");
    Turn({ 0.5f, 0 }, 0, 1, 0.016f, plain, edge);
    Check(edge == 0.0f, "back from the edge it starts again");

    // The settings and the sight's zoom are plain factors.
    edge = 0;
    const float whole = Turn({ 0.6f, 0 }, 1, 1, 0.016f, plain, edge).right;
    Check(Near(Turn({ 0.6f, 0 }, 1, 0.5f, 0.016f, plain, edge).right, whole * 0.5f, 1e-3f), "zoom");
    Check(Near(Turn({ 0.6f, 0 }, 1, 1, 0.016f, { 2, 1, 1.6f }, edge).right, whole * 2, 1e-3f), "speed");
    Check(Near(Turn({ 0.6f, 0 }, 1, 1, 0.016f, { 1, 0.5f, 1.6f }, edge).right, whole * 0.5f, 1e-3f), "aiming");
    Check(Near(Turn({ 0.6f, 0 }, 0, 1, 0.016f, { 1, 0.5f, 1.6f }, edge).right,
               Turn({ 0.6f, 0 }, 0, 1, 0.016f, plain, edge).right, 1e-3f), "aiming is nothing from the hip");

    // What the title is given for a push is past its dead zone, and whole at the edge.
    Check(ForTitle({ 0.02f, 0 }).x == 0.0f, "a wobble is no stick");
    Check(ForTitle({ 0.06f, 0 }).x > 0.2f, "past it the title's dead zone is crossed");
    Check(ForTitle({ 0, -1 }).y <= -0.98f && ForTitle({ 0, -1 }).y >= -1.0f, "the edge is whole");
    const Push slant = ForTitle({ 0.3f, 0.4f });
    Check(Near(slant.x / slant.y, 0.75f, 1e-4f), "in the push's direction");

    std::printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
