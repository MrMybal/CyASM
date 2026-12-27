#pragma once
// Made-up models and small measures, for every test.
#include <algorithm>
#include <cmath>
#include <cyasm/CyASM.h>
#include <functional>
#include <numbers>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>
namespace cyasmtest {
using cydsp::AudioBlock;
using cydsp::SoundModel;
using cydsp::SoundModelZone;
using cydsp::Status;
using ModelRef = std::shared_ptr<const SoundModel>;
inline constexpr double rate = 48000;
inline void require(bool value, const std::string& message) {
    if (!value)
        throw std::runtime_error(message);
}
inline void ok(Status status, const std::string& message) {
    if (status != Status::ok) // No text made otherwise: this runs where allocations are counted.
        require(false, message + ": status " + std::to_string(int(status)));
}
// What `call` allocates and frees on this thread.
struct Allocations {
    std::size_t made = 0, freed = 0;
};
Allocations allocationsOf(const std::function<void()>& call);

inline ModelRef created(std::vector<SoundModelZone> zones) {
    ModelRef model;
    ok(SoundModel::create(std::move(zones), model), "create a model");
    return model;
}
// A held note: a slow attack over two frames, a loop, a release that goes down to silence. No
// partial above `highest` Hz, so that any click stands out over them.
inline SoundModelZone heldZone(int root, float velocity, int partials = 12, double highest = 1e9) {
    SoundModelZone z;
    z.rootNote = root;
    z.f0 = float(440 * std::exp2((root - 69) / 12.));
    z.velocity = velocity;
    z.frames = 90;
    z.loopStart = 20;
    z.loopEnd = 50;
    z.release = 60;
    z.harmonicCount = partials;
    for (int i = 0; i < z.frames; ++i) {
        const auto rise = std::min(1., i / 4.);
        const auto fall = std::clamp((z.frames - 1 - i) / 28., 0., 1.);
        for (int k = 1; k <= partials; ++k)
            z.harmonics.push_back(
                k * double(z.f0) > highest
                    ? 0.f
                    : float(.12 * velocity / k * rise * fall * (1 + .1 * std::sin(i * .5 + k))));
        z.pitchCents.push_back(float(8 * std::sin(i * .4)));
    }
    return z;
}
inline void addNoise(SoundModelZone& z) {
    z.bandCount = 3;
    z.noiseEdges = {150, 900, 4000, 12000};
    for (int i = 0; i < z.frames; ++i)
        for (int band = 0; band < 3; ++band)
            z.noise.push_back(float(3e-8 / (1 + band) * std::exp(-i * .01)));
}
inline void addSides(SoundModelZone& z) {
    z.stereoFrames = {0, z.frames / 2, z.frames - 1};
    for (int row = 0; row < 3; ++row) {
        for (int k = 0; k < z.harmonicCount; ++k) {
            const auto left = float(1 + .3 * std::cos(k + row));
            z.partialLeft.push_back(left);
            z.partialRight.push_back(std::sqrt(2 - left * left));
        }
        for (int band = 0; band < z.bandCount; ++band) {
            z.noiseLeft.push_back(float(1 + .2 * band - .1 * row));
            z.noiseRight.push_back(2 - z.noiseLeft.back());
        }
    }
    for (int k = 0; k < z.harmonicCount; ++k) {
        z.phaseCos.push_back(float(std::cos(.4 * k)));
        z.phaseSin.push_back(float(std::sin(.4 * k)));
    }
    if (z.bandCount)
        z.noiseCoherence = {.9f, .5f, .2f};
}
inline void addHead(SoundModelZone& z, bool stereo = true) {
    for (int i = 0; i < 4800; ++i) {
        const auto now = std::min(1., i / 400.) * std::exp(-i / 9000.);
        z.headLeft.push_back(float(.1 * now * std::sin(i * .031)));
        if (stereo)
            z.headRight.push_back(float(.08 * now * std::sin(i * .031 + .3)));
    }
    z.headFade = 960;
    for (int k = 0; k < z.harmonicCount; ++k)
        z.headPhase.push_back(float(.35 * k));
}
inline void addString(SoundModelZone& z) {
    auto& s = z.string;
    s.gain = .997f;
    s.pole = .3f;
    s.zero = .1f;
    s.order = 2;
    s.dispersion = -.4f;
    s.stages = 2;
    s.dips = {{420, 2, -1}, {1900, 3, -.5f}};
    for (int k = 1; k <= 30; ++k)
        s.excitationDb.push_back(float(-22 - 20 * std::log10(double(k))));
    s.bodyEdges = {80, 300, 900, 3000, 12000};
    s.bodyDb = {2, -1, 0, -4};
}
// Every table of a zone is used: noise, sides, a head, an attack, free ratios, key frames.
inline std::vector<SoundModelZone> richZones() {
    std::vector<SoundModelZone> zones;
    zones.push_back(heldZone(48, .4f));
    addNoise(zones.back());
    zones.push_back(heldZone(48, .9f, 20));
    addNoise(zones.back());
    addSides(zones.back());
    addHead(zones.back());
    zones.back().onset = .01f;
    // A bell, with an attack, without a loop; one row in three.
    auto bell = heldZone(60, .7f, 10);
    addNoise(bell);
    bell.loopStart = bell.loopEnd = bell.release = -1;
    for (int k = 1; k <= 10; ++k)
        bell.ratios.push_back(float(k * (1 + .04 * k)));
    for (int i = 0; i < 400; ++i)
        bell.attack.push_back(float(.05 * std::sin(i * .4) * std::exp(-i / 60.)));
    auto kept = bell;
    kept.harmonics.clear();
    kept.noise.clear();
    kept.pitchCents.clear();
    for (int frame = 0; frame < bell.frames; ++frame) {
        if (frame % 3 && frame != bell.frames - 1)
            continue;
        kept.keyFrames.push_back(frame);
        const auto row = std::ptrdiff_t(frame);
        kept.harmonics.insert(kept.harmonics.end(), bell.harmonics.begin() + row * 10,
                              bell.harmonics.begin() + (row + 1) * 10);
        kept.noise.insert(kept.noise.end(), bell.noise.begin() + row * 3,
                          bell.noise.begin() + (row + 1) * 3);
        kept.pitchCents.push_back(bell.pitchCents[std::size_t(frame)]);
    }
    zones.push_back(kept);
    // A plucked string.
    zones.push_back(heldZone(72, .7f, 16));
    zones.back().loopStart = zones.back().loopEnd = zones.back().release = -1;
    addString(zones.back());
    return zones;
}
struct Sound {
    std::vector<double> left, right;
};
inline double loudest(std::span<const double> x) {
    double peak = 0;
    for (const auto value : x)
        peak = std::max(peak, std::abs(value));
    return peak;
}
inline double rms(std::span<const double> x) {
    double sum = 0;
    for (const auto value : x)
        sum += value * value;
    return x.empty() ? 0 : std::sqrt(sum / double(x.size()));
}
// The groups of Main.cpp, each a test of its own: they run at the same time.
void fileTests();
void damagedFileTests();
void forgedFileTests();
void instrumentTests();
void instrumentClickTests();
void instrumentBlockTests();
void instrumentModelTests();
} // namespace cyasmtest
