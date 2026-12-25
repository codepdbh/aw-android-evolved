#pragma once

// The arithmetic of the on-screen sticks, apart from the title and the app so
// that it can be tested on a PC (tests/aim_stick_test.cpp).
//
// A thumb on glass is not a thumb on a controller. A title's stick has a dead
// zone of a fifth of its travel, because a worn spring does not come back to
// the middle; glass has no spring, and the fifth is only a part of the pad
// that does nothing. Its response holds the weaker axis back by as much as
// the stronger one leads, so a diagonal is not the diagonal the thumb drew.
// And its turn climbs to speed over a fraction of a second. On a controller
// the three are what makes a stick steady; under a finger they are what makes
// it slow to answer and then sudden.

#include <algorithm>
#include <cmath>

namespace aim_stick
{
    struct Push { float x = 0, y = 0; };        // to the right and upwards, 1 at the edge

    // What a thumb wobbles by without meaning to, of the stick's travel.
    constexpr float kStill = 0.05f;
    // The title's own dead zone at the middle and at the edge
    // (gpad_stick_deadzone_min and _max), and a hair more than the first.
    constexpr float kTitleStill = 0.205f, kTitleEdge = 0.01f;

    // How far a push goes past the wobble, 0 to 1, in the push's direction.
    inline Push Beyond(Push push)
    {
        const float length = std::hypot(push.x, push.y);
        if (!(length > kStill)) return {};
        const float beyond = std::min((length - kStill) / (1.0f - kStill), 1.0f);
        return { push.x / length * beyond, push.y / length * beyond };
    }

    // The stick a title is given for a thumb's push: past its dead zone as
    // soon as the thumb is past its own wobble, and whole at the edge.
    inline Push ForTitle(Push push)
    {
        const Push beyond = Beyond(push);
        const float length = std::hypot(beyond.x, beyond.y);
        if (length == 0.0f) return {};
        const float given = (kTitleStill + (1.0f - kTitleStill - kTitleEdge) * length) / length;
        return { std::clamp(beyond.x * given, -1.0f, 1.0f), std::clamp(beyond.y * given, -1.0f, 1.0f) };
    }

    struct Settings
    {
        float speed = 1.0f;         // of the rates below
        float aiming = 1.0f;        // of that, down the sights
        float curve = 1.6f;         // the push's power: 1 is a straight line, more is finer near the middle
    };

    // Degrees a second at the edge, from the hip and down the sights, before
    // the sight's own zoom. Advanced Warfare's are 260 and 90 sideways, 90
    // and 55 up and down.
    constexpr float kAcross[2] = { 300.0f, 150.0f };
    constexpr float kUpDown[2] = { 170.0f, 95.0f };
    // Held at the edge from the hip, the turn goes on growing, to turn round.
    constexpr float kEdge = 0.95f, kEdgeWait = 0.12f, kEdgeClimb = 0.30f, kEdgeMore = 0.6f;

    struct Rate { float right = 0, up = 0; };   // degrees a second

    // `edge` is how long the push has been at the edge, which this keeps;
    // `sights` how far they are up, 0 to 1; `zoom` the title's factor for the
    // view's width, 1 from the hip.
    inline Rate Turn(Push push, float sights, float zoom, float seconds, const Settings& settings, float& edge)
    {
        const Push beyond = Beyond(push);
        const float length = std::hypot(beyond.x, beyond.y);
        if (length == 0.0f)
        {
            edge = 0.0f;
            return {};
        }
        sights = std::clamp(sights, 0.0f, 1.0f);
        edge = length >= kEdge ? edge + seconds : 0.0f;
        const float more = 1.0f + kEdgeMore * (1.0f - sights) *
                                      std::clamp((edge - kEdgeWait) / kEdgeClimb, 0.0f, 1.0f);
        const float shaped = std::pow(length, settings.curve) / length * zoom * settings.speed *
                             (1.0f + (settings.aiming - 1.0f) * sights);
        const float across = kAcross[0] + (kAcross[1] - kAcross[0]) * sights;
        const float upDown = kUpDown[0] + (kUpDown[1] - kUpDown[0]) * sights;
        return { beyond.x * shaped * across * more, beyond.y * shaped * upDown };
    }
}
