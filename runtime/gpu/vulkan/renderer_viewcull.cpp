// MW2_VIEW_CULL=1: a draw whose every vertex lies beyond one plane of the view
// is not made (gpu/view_cull.h has the arithmetic and why it is exact; this
// is which draws are asked, what is kept from one asking to the next, and the
// count of it).
//
// Asked after the draw's pass is open and before anything of the draw is
// copied: the passes of a frame are what they were, and a draw left out costs
// neither its indices' conversion nor its vertex windows' copy. Off unless the
// switch is set.
//
// Asking every draw afresh -- its indices for the lowest and highest vertex,
// its program's rows, its vertices until one is in view -- is 4 ms a frame of
// a PC's core in a heavy view and five times that on the Switch. So what an
// asking found is kept, by the draw's geometry (where its indices and its
// position's buffer lie) and by its rows:
//
//   the indices' window     while the guest has not written the indices
//                           (gpu::watch, as the kept vertex windows are)
//   the rows                by what they are made from (view_cull::KeyFor);
//                           not made again while the register file's write
//                           stamps of the constants they read stand
//   the verdict             while the vertices are unwritten and the rows are
//                           the same bytes: a held view, and the passes of a
//                           frame that draw one geometry (depth alone, colour,
//                           a light's)
//   a kept draw's vertices  that showed it in view, five at most: they say so
//                           again under other rows while they do, read again
//                           if the buffer was written
//   a left-out draw's box   which says so again under any rows that put the
//                           whole box beyond a plane, while the vertices are
//                           unwritten
//
// and the vertices are gone through only when none of that answers. A buffer
// the title rewrites every frame (its skinned models) is watched where the
// watch is a byte a page (the Switch: gpu::watch::Track) and there it is gone
// through once a frame for the passes that draw it; where the watch is a page
// protection it is left to pace itself (TrackSteady) and such a buffer is
// gone through at each draw. Draws of fewer than 128 triangles are not asked.
//
// MW2_VIEW_CULL_TURN=<frames> has the arms of MW2_VIEW_CULL_ARMS take turns
// every so many world frames (`off,on` unless said: `off`, `all` = every draw
// asked afresh, `128` = the same but for small draws, `on`), each second's
// report line naming the arm and each turn's end a line of what it left out
// and what the asking took: a comparison within one run, on one held view.
// MW2_VIEW_CULL_LEAST=<triangles> (128), MW2_VIEW_CULL_KEEP=0 (nothing kept),
// MW2_VIEW_CULL_WATCH=all|steady (which watch, whatever the platform).
#include "renderer_state.h"
#include "../memory_watch.h"
#include "../view_cull.h"
#include "../../env.h"
#include "../../guest.h"
#include "../../kernel/physical.h"
#include "../../log.h"
#include "../../report.h"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstring>
#include <unordered_map>
#include <vector>

#ifdef MW2_HAVE_VULKAN

namespace vk::renderer::detail
{
    namespace
    {
        namespace vc = gpu::view_cull;

        // A frame's worth, summed over the frames of a turn or of the run.
        struct Tally
        {
            uint64_t frames = 0;
            uint64_t asked = 0;         // draws that came by
            uint64_t small = 0;         // under the least triangles: not looked at
            uint64_t refused = 0;       // whose program's position the cull cannot follow
            uint64_t looked = 0;        // the ones a verdict was sought for
            uint64_t left = 0;          // left out
            uint64_t triangles = 0;     // of the draws left out
            uint64_t windows = 0;       // index windows kept from before
            uint64_t indices = 0;       // read for a window
            uint64_t made = 0;          // rows made
            uint64_t verdicts = 0;      // kept from before
            uint64_t witnessed = 0;     // shown in view by vertices kept
            uint64_t boxed = 0;         // out by their box
            uint64_t scans = 0, vertices = 0;
            uint64_t nanoseconds = 0;   // of one draw in kTimed, times kTimed
            uint64_t cutAsked = 0, cutDraws = 0, cutTriangles = 0;      // MW2_VIEW_CUT
            uint64_t cutLoose = 0, cutLooseTriangles = 0;   // no watch stands over its data
            uint64_t madeTriangles = 0;                     // left out of those, one by one
            uint64_t madeAgain = 0;                         // of the draws, by an earlier pass's answer

            void Add(const Tally& o)
            {
                frames += o.frames; asked += o.asked; small += o.small; refused += o.refused; looked += o.looked;
                left += o.left; triangles += o.triangles; windows += o.windows; indices += o.indices; made += o.made;
                verdicts += o.verdicts; witnessed += o.witnessed; boxed += o.boxed; scans += o.scans;
                vertices += o.vertices; nanoseconds += o.nanoseconds;
                cutAsked += o.cutAsked; cutDraws += o.cutDraws; cutTriangles += o.cutTriangles;
                cutLoose += o.cutLoose; cutLooseTriangles += o.cutLooseTriangles;
                madeTriangles += o.madeTriangles; madeAgain += o.madeAgain;
            }
        };

        // What a turn changes between. `name` is the report's, `brief` the
        // turn's own line's.
        struct Arm
        {
            const char* key;            // in MW2_VIEW_CULL_ARMS
            const char* name;
            const char* brief;
            bool on, keep;
            uint32_t least;             // UINT32_MAX: the setting's
        };
        constexpr Arm kArms[] = {
            { "off", "view cull off", "off", false, false, 0 },
            { "all", "view cull: every draw asked afresh", "every draw asked afresh", true, false, 0 },
            { "128", "view cull: asked afresh, small draws not", "asked afresh but for small draws", true, false,
              UINT32_MAX },
            { "on", "view cull on", "on", true, true, UINT32_MAX },
        };
        constexpr Arm kAfresh = { "", "view cull: asked afresh, small draws not", "asked afresh", true, false,
                                  UINT32_MAX };

        // The rows of one key.
        struct Rows
        {
            uint64_t serial = 0;        // 0: empty; never used twice
            uint64_t hash = 0;          // of the key
            uint64_t frame = 0;         // last asked for
            uint64_t id[2] = {};        // of the rows themselves: the same rows, the same two numbers
            bool numbers = false;
            vc::Key key;
            vc::Map map;
        };
        constexpr uint32_t kRows = 1024, kRowsTried = 4;

        // A vertex program, and where its rows were last found.
        struct Known
        {
            vc::ProgramPtr program;
            uint64_t stamp = 0;         // the register file's, over what the key reads
            uint32_t base = UINT32_MAX; // the constants' window then
            uint32_t rows = 0;          // the place in the table,
            uint64_t serial = 0;        // and what was there
        };

        // A draw's geometry and what was found of it.
        struct Kept
        {
            // Which: where its indices lie and how many (bit 31: 32 bits
            // each; address 0: not indexed), the position's fetch constant
            // and how its element is read. `layout` 0: no entry.
            uint32_t indexAddress = 0, indexCount = 0, vertices = 0, layout = 0;
            uint64_t frame = 0;         // last asked for
            // The indices' window, good while they are unwritten since the stamp.
            uint64_t indexStamp = 0;
            uint32_t lowest = 0, highest = 0;
            bool windowed = false;
            // Of the window's vertices, good while they are unwritten since
            // the stamp: the box of a run left out, the values of the
            // vertices below, the last verdict and the rows it was for.
            bool boxed = false, valued = false, verdictOut = false;
            uint8_t witnessCount = 0;
            uint64_t vertexStamp = 0;
            uint64_t verdict[2] = {};
            vc::Box box{};
            // The vertices that showed it in view, from the window's first:
            // good for as long as the window is.
            uint32_t witness[5] = {};
            float value[5][4] = {};
            // MW2_VIEW_CUT: the boxes of its runs of indices and the box
            // round them all, made while these two stamps stood; then the
            // runs in view under the rows named, the whole list when `cutAll`.
            uint64_t boxedIndices = 0, boxedVertices = 0;
            uint32_t boxings = 0;
            std::vector<vc::Box> runBoxes;
            std::vector<vc::Cone> runCones;
            vc::Box allRuns{};
            uint64_t cutFor[2] = {};
            uint8_t cutSide = 0;        // the side not drawn it was for
            // The corners of a model written every frame, for the frame's
            // other passes over it: under the same rows, and while a few of
            // its vertices are what they were.
            uint64_t madeIn = UINT64_MAX, madeFor[2] = {}, madeOf = 0;
            uint8_t madeSide = 0;
            std::vector<uint32_t> made;
            uint32_t cutCount = 0;
            bool cutAll = false;
            std::vector<IndexRun> cut;
        };
        // Triangles a run: fewer say more of what is out of view and are more
        // boxes to ask.
        constexpr uint32_t kRunIndices = 32 * 3;
        // A draw worth cutting, the indices whose boxes may be made in one
        // frame, and how often a geometry written again gets new ones.
        constexpr uint32_t kCutLeast = kRunIndices * 2, kCutBudget = 48 * 1024, kCutBoxings = 6;
        constexpr uint32_t kKeptBuckets = 1024, kKeptWays = 4;

        struct ViewCull
        {
            bool chosen = false;        // MW2_VIEW_CULL
            bool on = false, keep = true;       // now: the arm's
            bool everyPage = false;     // the watch a page a byte: every range is watched
            bool said = false;
            uint32_t least = 128, leastSet = 128, bigLeast = 512;
            uint32_t clocked = 0;
            uint32_t turn = 0, turned = 0, arm = 0;
            std::vector<const Arm*> arms;
            std::vector<Tally> totals;
            Tally now;
            uint64_t serials = 0;
            std::unordered_map<uint64_t, Known> programs;
            uint64_t lastHash = 0;
            Known* last = nullptr;
            std::vector<Rows> rows;
            std::vector<Kept> kept;
            Kept scratch;               // a draw's, when nothing is kept
            // MW2_VIEW_CUT. What the draw just kept was found from, for Cut.
            bool cuts = false;
            uint32_t cutBudget = 0;
            Kept* asked = nullptr;
            const Rows* askedRows = nullptr;
            const vc::Element* askedElement = nullptr;
            const uint8_t* askedData = nullptr;
            uint32_t askedEndian = 0;
            uint8_t askedSide = 0;      // the area's sign the draw culls: 0 neither, 1 positive, 2 negative
            bool faces = false;         // MW2_VIEW_CUT's second half
            DrawCut cut;
            bool triangles = false;     // MW2_VIEW_CUT=1: models written every frame, by their triangles
            bool big = false;           // the processor is what holds the frames back (ViewCullBig)
            std::vector<vc::Place> places;
        };
        ViewCull g_cull;

        inline uint64_t Mix(uint64_t number, uint64_t value)
        {
            number = (number ^ value) * 0xFF51AFD7ED558CCDull;
            return number ^ (number >> 32);
        }

        Known& KnownOf(const DrawCall& call)
        {
            ViewCull& s = g_cull;
            if (s.last && s.lastHash == call.vertexHash) return *s.last;
            auto found = s.programs.find(call.vertexHash);
            if (found == s.programs.end())
            {
                found = s.programs.try_emplace(call.vertexHash).first;
                found->second.program = vc::Analyse(call.vertexCode, call.vertexWords);
                if constexpr (diag::kOn)
                {
                    const vc::Program& program = *found->second.program;
                    const vc::Element& element = vc::ElementOf(program);
                    uint32_t needed = 0, all = 0;
                    vc::SliceOf(program, needed, all);
                    if (vc::Usable(program))
                        LOGK("view cull: vertex program %016llX: its position is affine in fetch constant %u's element at"
                             " +%u of %u bytes (format %u), by %u of its %u instructions",
                             (unsigned long long)call.vertexHash, element.slot, element.offset * 4, element.stride * 4,
                             element.format, needed, all);
                    else
                        LOGK("view cull: vertex program %016llX is left alone: %s", (unsigned long long)call.vertexHash,
                             vc::Refused(program));
                }
            }
            s.lastHash = call.vertexHash;
            s.last = &found->second;
            return *s.last;
        }

        // The draw's rows: where the program's were last found if the
        // registers they are made from have not been written since, else by
        // their key, else made. `own` holds them when nothing is kept.
        const Rows& RowsFor(Known& known, const gpu::RegisterFile& r, Rows& own)
        {
            ViewCull& s = g_cull;
            const vc::Program& program = *known.program;
            const uint32_t base = std::min(gpu::ConstantWindow{ r[gpu::SQ_VS_CONST] }.Base(), 256u);
            const float* constants = reinterpret_cast<const float*>(&r.values[gpu::kConstantBaseAlu + base * 4]);
            const uint32_t* booleans = &r.values[gpu::kConstantBaseBool];
            const auto make = [&](Rows& into) {
                into.numbers = vc::MapFor(program, constants, booleans, into.map);
                s.now.made++;
            };
            // A value written again as it was stamps nothing (RegisterFile::
            // Write), so a stamp that stands means the values do.
            uint64_t stamp = 1;
            if (s.keep)
            {
                const uint8_t* registers = nullptr;
                const uint32_t read = vc::ConstantsRead(program, registers);
                for (uint32_t i = 0; i < read; i++)
                    stamp = std::max(stamp,
                                     r.stamps[(gpu::kConstantBaseAlu + (base + registers[i]) * 4) >> gpu::kStampShift]);
                if (vc::ReadsBooleans(program)) stamp = std::max(stamp, r.StampOf(gpu::kConstantBaseBool, 8));
                if (known.serial && known.stamp == stamp && known.base == base &&
                    s.rows[known.rows].serial == known.serial)
                {
                    Rows& kept = s.rows[known.rows];
                    kept.frame = g.frames;
                    return kept;
                }
            }
            if (!s.keep || !vc::KeyFor(program, constants, booleans, own.key))
            {
                make(own);
                return own;
            }

            const vc::Key& key = own.key;
            uint64_t hash = Mix(0x9E3779B97F4A7C15ull, key.slice);
            for (uint32_t i = 0; i + 1 < key.count; i += 2)
                hash = Mix(hash, uint64_t(key.words[i]) | uint64_t(key.words[i + 1]) << 32);
            if (key.count & 1) hash = Mix(hash, key.words[key.count - 1]);
            uint32_t place = 0;
            Rows* found = nullptr;
            for (uint32_t tried = 0; tried < kRowsTried; tried++)
            {
                const uint32_t at = uint32_t(hash + tried) & (kRows - 1);
                Rows& slot = s.rows[at];
                if (slot.serial && slot.hash == hash && slot.key.slice == key.slice && slot.key.count == key.count &&
                    std::memcmp(slot.key.words, key.words, key.count * 4) == 0)
                {
                    found = &slot;
                    place = at;
                    break;
                }
                // The one longest unasked takes a new key.
                if (!tried || slot.frame < s.rows[place].frame) place = at;
            }
            if (!found)
            {
                found = &s.rows[place];
                found->serial = ++s.serials;
                found->hash = hash;
                found->key.slice = key.slice;
                found->key.count = key.count;
                std::memcpy(found->key.words, key.words, key.count * 4);
                make(*found);
                // Two numbers for the rows' bytes: a verdict is kept for
                // them, whichever key made them.
                uint64_t words[sizeof(vc::Map) / 8];
                std::memcpy(words, &found->map, sizeof words);
                found->id[0] = 0x243F6A8885A308D3ull;
                found->id[1] = 0x13198A2E03707344ull;
                for (const uint64_t word : words)
                {
                    found->id[0] = Mix(found->id[0], word);
                    found->id[1] = std::rotl(found->id[1] ^ word, 29) * 0x9FB21C651E98DF25ull;
                }
                found->id[0] |= 1;
            }
            found->frame = g.frames;
            known.rows = place;
            known.serial = found->serial;
            known.stamp = stamp;
            known.base = base;
            return *found;
        }

        Kept& KeptFor(uint32_t indexAddress, uint32_t indexCount, uint32_t vertices, uint32_t layout)
        {
            ViewCull& s = g_cull;
            const uint64_t hash = Mix(Mix(0x9E3779B97F4A7C15ull, uint64_t(indexAddress) | uint64_t(vertices) << 32),
                                      uint64_t(indexCount) | uint64_t(layout) << 32);
            Kept* const bucket = &s.kept[size_t(uint32_t(hash) & (kKeptBuckets - 1)) * kKeptWays];
            Kept* oldest = bucket;
            for (uint32_t way = 0; way < kKeptWays; way++)
            {
                Kept& entry = bucket[way];
                if (entry.layout == layout && entry.indexAddress == indexAddress && entry.indexCount == indexCount &&
                    entry.vertices == vertices)
                {
                    entry.frame = g.frames;
                    return entry;
                }
                if (entry.frame < oldest->frame) oldest = &entry;
            }
            *oldest = Kept{};
            oldest->indexAddress = indexAddress;
            oldest->indexCount = indexCount;
            oldest->vertices = vertices;
            oldest->layout = layout;
            oldest->frame = g.frames;
            return *oldest;
        }

        // The range watched from here on, before it is read; 0 when it is
        // not to be had now.
        uint64_t Watch(uint32_t physical, uint32_t bytes)
        {
            return g_cull.everyPage ? gpu::watch::Track(physical, bytes, CompletedSerial, g.frames)
                                    : gpu::watch::TrackSteady(physical, bytes, CompletedSerial, g.frames);
        }

        // The sign of x0 y1 - x1 y0 + ..., over w, of the triangles the draw
        // culls. In the framebuffer the area takes the viewport's two signs
        // with it, and Vulkan's counter-clockwise is the one it is negative for.
        uint8_t SideCulled(const gpu::RegisterFile& r)
        {
            const gpu::ModeCntl mode{ r[gpu::PA_SU_SC_MODE_CNTL] };
            if (mode.CullFront() == mode.CullBack()) return 0;
            const float xScale = std::bit_cast<float>(r[gpu::PA_CL_VPORT_XSCALE]);
            const float yScale = std::bit_cast<float>(r[gpu::PA_CL_VPORT_XSCALE + 2]);
            if (!(xScale * yScale != 0.0f)) return 0;
            const bool frontPositive = mode.FrontIsClockwise() == (xScale * yScale > 0.0f);
            return frontPositive == mode.CullFront() ? 1 : 2;
        }

        bool Outside(const gpu::RegisterFile& r, const DrawCall& call, const VkRect2D& scissor)
        {
            ViewCull& s = g_cull;
            // Clip coordinates through the whole viewport transform, the
            // console's usual: a program that emits window coordinates is
            // not one to ask.
            if ((r[gpu::PA_CL_VTE_CNTL] & 0x73Fu) != 0x43Fu) return false;
            // Nothing drawn outside the viewport may reach a pixel: a chip
            // need not clip to the viewport's sides where the scissor is
            // wider than it.
            const float xScale = std::fabs(std::bit_cast<float>(r[gpu::PA_CL_VPORT_XSCALE]));
            const float xOffset = std::bit_cast<float>(r[gpu::PA_CL_VPORT_XSCALE + 1]);
            const float yScale = std::fabs(std::bit_cast<float>(r[gpu::PA_CL_VPORT_XSCALE + 2]));
            const float yOffset = std::bit_cast<float>(r[gpu::PA_CL_VPORT_XSCALE + 3]);
            if (!(float(scissor.offset.x) >= xOffset - xScale - 0.5f &&
                  float(scissor.offset.x) + float(scissor.extent.width) <= xOffset + xScale + 0.5f &&
                  float(scissor.offset.y) >= yOffset - yScale - 0.5f &&
                  float(scissor.offset.y) + float(scissor.extent.height) <= yOffset + yScale + 0.5f))
                return false;

            Known& known = KnownOf(call);
            const vc::Program& program = *known.program;
            if (!vc::Usable(program))
            {
                s.now.refused++;
                return false;
            }
            s.now.looked++;
            const vc::Element& element = vc::ElementOf(program);
            const uint32_t* fetch = &r.values[gpu::kConstantBaseFetch + element.slot * 2];
            if ((fetch[0] & 3) != 3) return false;
            const uint32_t declared = (fetch[1] >> 2) & 0xFFFFFF;
            const uint32_t physical = fetch[0] & ~3u;
            const uint32_t va = kernel::FromPhysical(physical);
            if (!va || !declared) return false;
            const uint32_t endian = fetch[1] & 3;
            // The watch answers for the physical arena alone.
            const bool watching = s.keep && gpu::watch::Enabled();

            if (!s.keep) s.scratch = Kept{};
            Kept& k = !s.keep ? s.scratch
                              : KeptFor(call.indexed ? call.indexAddress : 0, call.indexCount | uint32_t(call.index32) << 31,
                                        physical,
                                        1u << 31 | element.stride | element.offset << 8 | element.format << 16 |
                                            uint32_t(element.isSigned) << 22 | uint32_t(element.isInteger) << 23 |
                                            endian << 24);

            // ---- the lowest and the highest vertex its indices name ----
            uint32_t lowest = 0, highest = call.indexCount - 1;
            if (call.indexed)
            {
                if (!call.indexAddress) return false;
                const uint32_t bytes = call.indexCount * (call.index32 ? 4 : 2);
                const bool arena = call.indexAddress >= guest::kPhysicalBase && call.indexAddress < guest::kPhysicalEnd;
                const uint32_t at = call.indexAddress - guest::kPhysicalBase;
                if (k.indexStamp && gpu::watch::Unwritten(at, bytes, k.indexStamp)) s.now.windows++;
                else
                {
                    // Watched before they are read: a store while they are
                    // marks a page the stamp then does not cover.
                    k.indexStamp = watching && arena ? Watch(at, bytes) : 0;
                    const bool was = k.windowed;
                    const uint32_t lowestWas = k.lowest, highestWas = k.highest;
                    k.windowed = vc::IndexWindow(guest::Base() + guest::Fold(call.indexAddress), call.indexCount,
                                                 call.index32, k.lowest, k.highest);
                    s.now.indices += call.indexCount;
                    // Another window: nothing is known of its vertices.
                    if (!(was && k.windowed && lowestWas == k.lowest && highestWas == k.highest))
                    {
                        k.vertexStamp = 0;
                        k.boxed = k.valued = false;
                        k.witnessCount = 0;
                        k.verdict[0] = k.verdict[1] = 0;
                    }
                }
                if (!k.windowed) return false;
                lowest = k.lowest;
                highest = k.highest;
            }
            // The whole window inside what the fetch constant declares.
            if (uint64_t(highest) * element.stride + element.offset + element.dwords > declared) return false;

            Rows own;
            const Rows& rows = RowsFor(known, r, own);
            if (!rows.numbers) return false;
            const vc::Map& map = rows.map;

            // ---- its vertices ----
            const uint32_t first = (lowest * element.stride + element.offset) * 4;
            const uint32_t span = ((highest - lowest) * element.stride + element.dwords) * 4;
            const uint8_t* data = guest::Base() + guest::Fold(va) + first;
            const auto verdict = [&](bool outside) {
                // Kept only of vertices that are watched: the next asking
                // knows whether they are what was looked at.
                if (k.vertexStamp)
                {
                    k.verdict[0] = rows.id[0];
                    k.verdict[1] = rows.id[1];
                    k.verdictOut = outside;
                }
                if (outside)
                {
                    s.now.left++;
                    s.now.triangles += call.primitive == 4 ? call.indexCount / 3 : call.indexCount - 2;
                }
                else if (s.cuts)
                {
                    s.asked = &k;
                    s.askedRows = &rows;
                    s.askedElement = &element;
                    s.askedData = data;
                    s.askedEndian = endian;
                    s.askedSide = s.faces ? SideCulled(r) : 0;
                }
                return outside;
            };
            if (k.vertexStamp && gpu::watch::Unwritten(physical + first, span, k.vertexStamp))
            {
                if (rows.id[0] && k.verdict[0] == rows.id[0] && k.verdict[1] == rows.id[1])
                {
                    s.now.verdicts++;
                    return verdict(k.verdictOut);
                }
            }
            else
            {
                // Written, or never looked at: which vertices showed it in
                // view is still a good place to look first.
                k.boxed = k.valued = false;
                k.verdict[0] = k.verdict[1] = 0;
                k.vertexStamp = watching && va == guest::kPhysicalBase + physical ? Watch(physical + first, span) : 0;
            }

            if (k.witnessCount)
            {
                if (!k.valued)
                {
                    for (uint32_t i = 0; i < k.witnessCount; i++)
                        vc::Decode(element, data + size_t(k.witness[i]) * element.stride * 4, endian, k.value[i]);
                    k.valued = k.vertexStamp != 0;
                }
                uint32_t beyond = 31;
                for (uint32_t i = 0; i < k.witnessCount; i++) beyond &= vc::Beyond(map, element.count, k.value[i]);
                if (!beyond)
                {
                    s.now.witnessed++;
                    return verdict(false);
                }
            }
            if (k.boxed && vc::BoxBeyond(map, element.count, k.box))
            {
                s.now.boxed++;
                return verdict(true);
            }

            vc::Found found;
            const bool outside = vc::AllOutside(map, element, data, highest - lowest + 1, endian, found);
            s.now.scans++;
            s.now.vertices += found.scanned;
            k.valued = false;
            if (outside)
            {
                k.boxed = found.boxed && k.vertexStamp != 0;
                k.box = found.box;
                k.witnessCount = 0;
            }
            else
            {
                k.witnessCount = uint8_t(found.witnessCount);
                for (uint32_t i = 0; i < found.witnessCount; i++) k.witness[i] = found.witnesses[i];
            }
            return verdict(outside);
        }

        // Of a draw that is in view, the runs of its indices that may be:
        // true when none is, each being beyond a plane of its own.
        bool Cut(const DrawCall& call)
        {
            ViewCull& s = g_cull;
            if (!s.asked || call.primitive != 4 || !call.indexed || call.indexCount < kCutLeast) return false;
            Kept& k = *s.asked;
            const Rows& rows = *s.askedRows;
            if (!rows.id[0]) return false;
            // Both were found unwritten since their stamps, or stamped, by
            // the asking this follows.
            const uint8_t* indices = guest::Base() + guest::Fold(call.indexAddress);
            if (!k.indexStamp || !k.vertexStamp)
            {
                s.now.cutLoose++;
                s.now.cutLooseTriangles += call.indexCount / 3;
                if (!s.triangles || s.big) return false;
                // Written again every frame: its triangles one by one, from
                // what the draw is about to copy.
                const uint32_t vertices = k.highest - k.lowest + 1;
                uint64_t of = vertices;
                for (uint32_t i = 0; i < 16; i++)
                {
                    uint64_t some;
                    std::memcpy(&some, s.askedData + size_t(uint64_t(vertices - 1) * i / 15) * s.askedElement->stride * 4,
                                sizeof some);
                    of = Mix(of, some);
                }
                if (k.madeIn == g.frames && k.madeFor[0] == rows.id[0] && k.madeFor[1] == rows.id[1] && k.madeOf == of &&
                    k.madeSide == s.askedSide)
                {
                    s.now.madeAgain++;
                    if (k.made.size() == call.indexCount) return false;
                    s.now.madeTriangles += (call.indexCount - k.made.size()) / 3;
                    if (k.made.empty()) return true;
                    s.cut = {};
                    s.cut.corners = k.made.data();
                    s.cut.indices = uint32_t(k.made.size());
                    s.cut.lowest = k.lowest;
                    s.cut.highest = k.highest;
                    return false;
                }
                if (!vc::PlacesOf(rows.map, *s.askedElement, s.askedData, vertices, s.askedEndian, s.places)) return false;
                k.made.resize(call.indexCount);
                const uint32_t kept = vc::TrianglesIn(s.places, k.lowest, indices, call.indexCount, call.index32,
                                                      s.askedSide, k.made.data());
                k.made.resize(kept);
                k.madeIn = g.frames;
                k.madeFor[0] = rows.id[0];
                k.madeFor[1] = rows.id[1];
                k.madeOf = of;
                k.madeSide = s.askedSide;
                if (kept == call.indexCount) return false;
                s.now.madeTriangles += (call.indexCount - kept) / 3;
                if (!kept) return true;
                s.cut = {};
                s.cut.corners = k.made.data();
                s.cut.indices = kept;
                s.cut.lowest = k.lowest;
                s.cut.highest = k.highest;
                return false;
            }
            if (k.runBoxes.empty() || k.boxedIndices != k.indexStamp || k.boxedVertices != k.vertexStamp)
            {
                if (k.boxings >= kCutBoxings || (s.cutBudget < call.indexCount && s.cutBudget != kCutBudget)) return false;
                s.cutBudget -= std::min(s.cutBudget, call.indexCount);
                k.boxings++;
                k.cutFor[0] = k.cutFor[1] = 0;
                if (!vc::RunBoxes(*s.askedElement, s.askedData, k.lowest, s.askedEndian, indices, call.indexCount,
                                  call.index32, kRunIndices, k.runBoxes, s.faces ? &k.runCones : nullptr))
                {
                    k.boxings = kCutBoxings;
                    k.runBoxes.clear();
                    return false;
                }
                k.boxedIndices = k.indexStamp;
                k.boxedVertices = k.vertexStamp;
                k.allRuns = k.runBoxes[0];
                for (const vc::Box& box : k.runBoxes)
                    for (uint32_t c = 0; c < s.askedElement->count; c++)
                    {
                        k.allRuns.low[c] = std::min(k.allRuns.low[c], box.low[c]);
                        k.allRuns.high[c] = std::max(k.allRuns.high[c], box.high[c]);
                    }
            }
            s.now.cutAsked++;
            if (k.cutFor[0] != rows.id[0] || k.cutFor[1] != rows.id[1] || k.cutSide != s.askedSide)
            {
                k.cutSide = s.askedSide;
                k.cutFor[0] = rows.id[0];
                k.cutFor[1] = rows.id[1];
                k.cut.clear();
                vc::Planes planes;
                vc::PlanesFor(rows.map, s.askedElement->count, planes);
                vc::Eye eye;
                const bool facing = s.askedSide && vc::EyeOf(rows.map, s.askedElement->count, eye);
                const bool within = vc::RunInside(planes, k.allRuns);
                k.cutAll = within && !facing;
                k.cutCount = call.indexCount;
                if (!k.cutAll)
                {
                    k.cutCount = 0;
                    for (uint32_t run = 0; run < k.runBoxes.size(); run++)
                    {
                        if (!within && vc::RunBeyond(planes, k.runBoxes[run])) continue;
                        if (facing && vc::RunFaces(eye, s.askedSide == 1, k.runBoxes[run], k.runCones[run])) continue;
                        const uint32_t first = run * kRunIndices;
                        const uint32_t count = std::min(kRunIndices, call.indexCount - first);
                        if (!k.cut.empty() && k.cut.back().first + k.cut.back().count == first) k.cut.back().count += count;
                        else k.cut.push_back({ first, count });
                        k.cutCount += count;
                    }
                    k.cutAll = k.cutCount == call.indexCount;
                }
            }
            if (k.cutAll) return false;
            s.now.cutDraws++;
            s.now.cutTriangles += (call.indexCount - k.cutCount) / 3;
            if (!k.cutCount) return true;
            s.cut = { k.cut.data(), nullptr, uint32_t(k.cut.size()), k.cutCount, k.lowest, k.highest };
            return false;
        }

        void Say(const char* what, const Tally& t)
        {
            if (!t.frames) return;
            const double f = double(t.frames);
            LOGI("view cull: %s, %llu frames: %.1f draws and %.0f triangles a frame left out; of %.1f draws a frame %.1f"
                 " were asked (%.1f are small, %.1f have a program it cannot follow): %.1f by a verdict kept, %.1f by"
                 " vertices kept, %.1f by a box kept, %.1f by going through %.0f vertices; %.1f index windows kept and"
                 " %.0f indices read; rows made %.1f times; %.3f ms a frame asking",
                 what, (unsigned long long)t.frames, double(t.left) / f, double(t.triangles) / f, double(t.asked) / f,
                 double(t.looked) / f, double(t.small) / f, double(t.refused) / f, double(t.verdicts) / f,
                 double(t.witnessed) / f, double(t.boxed) / f, double(t.scans) / f, double(t.vertices) / f,
                 double(t.windows) / f, double(t.indices) / f, double(t.made) / f, double(t.nanoseconds) / 1e6 / f);
            if (g_cull.cuts)
                LOGI("view cut: %s: %.1f draws a frame in view asked by runs, %.1f cut by %.0f triangles; %.1f draws of"
                     " %.0f triangles written too often for that, %.0f left out one by one (%.1f draws by an earlier pass)", what, double(t.cutAsked) / f,
                     double(t.cutDraws) / f, double(t.cutTriangles) / f, double(t.cutLoose) / f,
                     double(t.cutLooseTriangles) / f, double(t.madeTriangles) / f, double(t.madeAgain) / f);
        }

        void Take(const Arm& arm)
        {
            ViewCull& s = g_cull;
            s.on = arm.on;
            s.keep = arm.keep;
            s.least = arm.least == UINT32_MAX ? s.leastSet : arm.least;
        }
    }

    void StartViewCull()
    {
        ViewCull& s = g_cull;
        s.turn = uint32_t(env::Number("MW2_VIEW_CULL_TURN"));
        s.chosen = env::Flag("MW2_VIEW_CULL") || (s.turn && !env::Text("MW2_VIEW_CULL")) || PlayTurnWants(kPlayCull);
        if (!s.chosen) return;
        s.leastSet = uint32_t(env::Number("MW2_VIEW_CULL_LEAST", 128));
        s.bigLeast = uint32_t(env::Number("MW2_VIEW_CULL_BIG", 512));
        // 1: runs out of view, runs that face away, and models by their
        // triangles; `runs`: the first two; `view`: the first alone.
        s.cuts = env::Flag("MW2_VIEW_CUT") || (env::Text("MW2_VIEW_CUT") && !std::strcmp(env::Text("MW2_VIEW_CUT"), "runs")) || (env::Text("MW2_VIEW_CUT") && !std::strcmp(env::Text("MW2_VIEW_CUT"), "view"));
        s.triangles = s.cuts && !(env::Text("MW2_VIEW_CUT") && (!std::strcmp(env::Text("MW2_VIEW_CUT"), "view") ||
                                                                !std::strcmp(env::Text("MW2_VIEW_CUT"), "runs")));
        s.faces = s.cuts && std::strcmp(env::Text("MW2_VIEW_CUT"), "view");
        if (s.cuts)
            LOGI("renderer: MW2_VIEW_CUT: of a draw partly in view, the runs of %u triangles beyond a plane%s are not made",
                 kRunIndices / 3, s.faces ? " or facing away" : "");
        const bool keep = !env::Text("MW2_VIEW_CULL_KEEP") || env::Flag("MW2_VIEW_CULL_KEEP");
#ifdef MW2_SWITCH
        s.everyPage = true;
#endif
        if (const char* watch = env::Text("MW2_VIEW_CULL_WATCH")) s.everyPage = std::strcmp(watch, "all") == 0;
        s.rows.resize(kRows);
        s.kept.resize(size_t(kKeptBuckets) * kKeptWays);

        // The arms of a turn; without one, the last arm alone.
        const char* list = s.turn ? env::Text("MW2_VIEW_CULL_ARMS") : nullptr;
        for (const char* at = list && *list ? list : "off,on"; *at;)
        {
            const char* end = std::strchr(at, ',');
            const size_t length = end ? size_t(end - at) : std::strlen(at);
            for (const Arm& arm : kArms)
                if (std::strlen(arm.key) == length && std::strncmp(arm.key, at, length) == 0) s.arms.push_back(&arm);
            at += length + (end ? 1 : 0);
        }
        if (s.arms.empty()) s.arms = { &kArms[0], &kArms[3] };
        // MW2_VIEW_CULL_KEEP=0 and no turn: every draw asked afresh.
        if (!s.turn) s.arms = { keep ? &kArms[3] : &kAfresh };
        s.totals.resize(s.arms.size());
        s.arm = 0;
        Take(*s.arms[0]);
        LOGI("renderer: MW2_VIEW_CULL: a draw of %u triangles or more whose every vertex is beyond one plane of the view"
             " is not made%s%s", s.leastSet, s.turn ? ", in turns (MW2_VIEW_CULL_TURN)" : "",
             !gpu::watch::Enabled() ? "; guest memory is not watched, so nothing of a draw is kept"
             : s.everyPage ? "; every buffer is watched" : "; a buffer the title keeps writing is not watched");
    }

    bool ViewCulled(const gpu::RegisterFile& r, const DrawCall& call, const VkRect2D& scissor)
    {
        ViewCull& s = g_cull;
        s.cut.runs = nullptr;
        s.cut.corners = nullptr;
        s.asked = nullptr;
        if (!s.on) return false;
        s.now.asked++;
        // Triangles in lists, strips and fans. A rectangle's fourth corner is
        // not one of its vertices, and points and lines have a size.
        if (call.primitive < 4 || call.primitive > 6 || call.indexCount < 3 || !call.vertexCode) return false;
        if ((call.primitive == 4 ? call.indexCount / 3 : call.indexCount - 2) < s.least)
        {
            s.now.small++;
            return false;
        }
        // Its time by one draw in eight, the eight going round the frame's
        // draws: a clock read a draw would be a share of what is measured.
        constexpr uint32_t kTimed = 8;
        if (++s.clocked % kTimed) return Outside(r, call, scissor) || Cut(call);
        const auto from = std::chrono::steady_clock::now();
        const bool outside = Outside(r, call, scissor) || Cut(call);
        s.now.nanoseconds += kTimed * uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now() - from).count());
        return outside;
    }

    const DrawCut* ViewCutOf() { return g_cull.cut.runs || g_cull.cut.corners ? &g_cull.cut : nullptr; }

    void ViewCullFrame(bool world)
    {
        g_cull.cutBudget = kCutBudget;
        // The switches are read at the first frame's end: the frames before
        // the world is drawn have nothing to leave out.
        static const bool started = (StartViewCull(), true);
        (void)started;
        ViewCull& s = g_cull;
        if (!s.chosen || !world) return;
        const Arm& arm = *s.arms[s.arm];
        if (s.turn && !s.said)
        {
            s.said = true;
            report::Variant(arm.name);
        }
        if (s.on) s.now.frames++;
        // Which draws of the next frame are timed: another eighth each frame,
        // in no order, so that a held frame's draws all come to be.
        s.clocked = uint32_t((g.frames * 0x9E3779B97F4A7C15ull) >> 40);
        // A line every so many world frames without a turn, for a run that
        // is not ended by itself and so has no report; with one, at its end.
        constexpr uint64_t kEvery = 600;
        if (s.turn ? ++s.turned < s.turn : s.now.frames < kEvery) return;
        s.turned = 0;
        char what[96];
        std::snprintf(what, sizeof what, "%s%s%sto frame %llu", s.turn ? "a turn of " : "", s.turn ? arm.brief : "",
                      s.turn ? " " : "", (unsigned long long)g.frames);
        if (s.on) Say(what, s.now);
        else LOGI("view cull: %s", what);
        s.totals[s.arm].Add(s.now);
        s.now = Tally{};
        if (!s.turn) return;
        s.arm = (s.arm + 1) % uint32_t(s.arms.size());
        Take(*s.arms[s.arm]);
        report::Variant(s.arms[s.arm]->name);
    }

    void ReportViewCull()
    {
        ViewCull& s = g_cull;
        if (!s.chosen) return;
        s.totals[s.arm].Add(s.now);
        s.now = Tally{};
        for (size_t i = 0; i < s.arms.size(); i++)
        {
            char what[96];
            std::snprintf(what, sizeof what, "in all%s%s", s.arms.size() > 1 ? ", " : "",
                          s.arms.size() > 1 ? s.arms[i]->name : "");
            Say(what, s.totals[i]);
        }
    }

    void ViewCullSet(bool on)
    {
        ViewCull& s = g_cull;
        if (s.chosen) s.on = on;
    }

    void ViewCullBig(bool big)
    {
        ViewCull& s = g_cull;
        if (!s.chosen || s.arms.empty()) return;
        s.big = big;
        const Arm& arm = *s.arms[s.arm];
        s.least = big ? s.bigLeast : arm.least == UINT32_MAX ? s.leastSet : arm.least;
    }
}

#endif  // MW2_HAVE_VULKAN
