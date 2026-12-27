#include "TestTools.h"
#include <array>
#include <atomic>
#include <cyasm/CyASM.h>
#include <random>
#include <thread>
#include <utility>
namespace cyasmtest {
namespace {
using cyasm::Event;
using cyasm::EventType;
using cyasm::Instrument;
using cyasm::InstrumentConfig;
using cyasm::ModelChange;
using cydsp::SoundModelSettings;
using cydsp::SoundModelVoice;
constexpr std::size_t second = 48000;
struct Setting {
    const char* name;
    float SoundModelSettings::* member;
    float low, high;
};
constexpr std::array settings{
    Setting{"harmonics", &SoundModelSettings::harmonics, 0, 2},
    Setting{"noise", &SoundModelSettings::noise, 0, 2},
    Setting{"attack", &SoundModelSettings::attack, 0, 2},
    Setting{"brightness", &SoundModelSettings::brightness, -12, 6},
    Setting{"formant", &SoundModelSettings::formant, 0, 1},
    Setting{"inharmonicity", &SoundModelSettings::inharmonicity, 0, 4},
    Setting{"pitchCurve", &SoundModelSettings::pitchCurve, 0, 2},
    Setting{"speed", &SoundModelSettings::speed, .25f, 4},
    Setting{"releaseSeconds", &SoundModelSettings::releaseSeconds, .05f, 5},
    Setting{"noisePitch", &SoundModelSettings::noisePitch, 0, 1},
    Setting{"attackPitch", &SoundModelSettings::attackPitch, 0, 1},
    Setting{"velocityDb", &SoundModelSettings::velocityDb, 0, 48},
    Setting{"velocityBrightness", &SoundModelSettings::velocityBrightness, -12, 12}};
// What happens and when, in frames from the start. The calls that are no events cut the blocks.
struct Score {
    struct Call {
        std::size_t at;
        bool audioThread;
        std::function<void(Instrument&)> call;
    };
    std::size_t frames = second;
    std::vector<Event> events = {};
    std::vector<Call> calls = {};
    void call(std::size_t at, std::function<void(Instrument&)> what, bool audioThread = true) {
        calls.push_back({at, audioThread, std::move(what)});
    }
};
using Blocks = std::function<std::size_t()>;
Blocks blocksOf(std::size_t frames) {
    return [frames] { return frames; };
}
Sound play(Instrument& instrument, Score score, const Blocks& blocks = blocksOf(512),
           Allocations* allocations = nullptr, std::size_t channels = 2) {
    std::ranges::stable_sort(score.events, {}, &Event::frame);
    std::ranges::stable_sort(score.calls, {}, &Score::Call::at);
    Sound sound{std::vector<double>(score.frames), std::vector<double>(score.frames)};
    const auto counted = [&](const std::function<void()>& call) {
        if (!allocations)
            return call();
        const auto here = allocationsOf(call);
        allocations->made += here.made;
        allocations->freed += here.freed;
    };
    auto event = score.events.begin();
    auto call = score.calls.begin();
    std::vector<Event> now;
    for (std::size_t done = 0; done < score.frames;) {
        for (; call != score.calls.end() && call->at == done; ++call)
            if (call->audioThread)
                counted([&] { call->call(instrument); });
            else
                call->call(instrument);
        auto count = std::min(blocks(), score.frames - done);
        if (call != score.calls.end())
            count = std::min(count, call->at - done);
        now.clear();
        for (; event != score.events.end() && event->frame < done + count; ++event) {
            now.push_back(*event);
            now.back().frame -= done;
        }
        const std::array<double*, 2> out{sound.left.data() + done, sound.right.data() + done};
        Status status{};
        counted([&] {
            status = instrument.process(AudioBlock<double>(out.data(), channels, count), now);
        });
        ok(status, "process");
        done += count;
    }
    return sound;
}
Instrument prepared(const ModelRef& model, std::size_t voices = 8, double sampleRate = rate) {
    Instrument instrument;
    InstrumentConfig config;
    config.voices = voices;
    ok(instrument.prepare(sampleRate, config), "prepare");
    if (model)
        ok(instrument.setModel(model), "setModel");
    return instrument;
}
ModelRef richModel() {
    static const auto model = created(richZones());
    return model;
}
// Tones under 1.5 kHz: a click stands out over them.
ModelRef lowModel(float level = 1) {
    std::vector<SoundModelZone> zones;
    for (const int root : {40, 52})
        for (const float velocity : {.3f, .9f}) {
            zones.push_back(heldZone(root, velocity, 11, 1500));
            for (auto& value : zones.back().harmonics)
                value *= level;
        }
    return created(zones);
}
// One sine, without a vibrato.
ModelRef sineModel(int root = 69) {
    auto z = heldZone(root, .8f, 1);
    std::ranges::fill(z.pitchCents, 0.f);
    return created({z});
}
double levelAt(std::span<const double> x, double hz, double sampleRate = rate) {
    double real = 0, imaginary = 0, weights = 0;
    for (std::size_t i = 0; i < x.size(); ++i) {
        const auto window =
            .5 - .5 * std::cos(2 * std::numbers::pi * (double(i) + .5) / double(x.size()));
        const auto angle = 2 * std::numbers::pi * hz * double(i) / sampleRate;
        real += window * x[i] * std::cos(angle);
        imaginary += window * x[i] * std::sin(angle);
        weights += window;
    }
    return 2 * std::hypot(real, imaginary) / weights;
}
std::span<const double> part(const std::vector<double>& x, double from, double to) {
    return std::span(x).subspan(std::size_t(from * double(second)),
                                std::size_t((to - from) * double(second)));
}
bool same(const Sound& a, const Sound& b) {
    return a.left == b.left && a.right == b.right;
}
std::string text(auto value) {
    return std::to_string(value);
}

// ---- Notes
void notesAtTheirFrame() {
    // To the bit what the voice of CyDSP plays from that frame, released at the other one.
    for (const std::size_t at : std::initializer_list<std::size_t>{0, 1, 31, 32, 33, 500, 1023})
        for (const double note : {48., 60.5, 72.}) {
            const std::size_t off = at + 20011;
            auto instrument = prepared(richModel());
            const auto sound = play(
                instrument, {.events = {Event::noteOn(at, 7, note, .6), Event::noteOff(off, 7)}});
            SoundModelVoice voice;
            ok(voice.prepare(rate), "voice");
            ok(voice.start(*richModel(), {}, note, .6), "start");
            Sound expected{std::vector<double>(second), std::vector<double>(second)};
            const auto render = [&](std::size_t from, std::size_t to) {
                const std::array<double*, 2> out{expected.left.data() + from,
                                                 expected.right.data() + from};
                ok(voice.render(AudioBlock<double>(out.data(), 2, to - from)), "render");
            };
            render(at, off);
            voice.release();
            render(off, second);
            require(same(sound, expected), "note " + text(note) + " from frame " + text(at));
            require(loudest(sound.left) > .01, "it sounds");
        }
}
void severalNotes() {
    // Two notes together are the sum of both, but for the noise.
    const auto model = lowModel();
    const auto alone = [&](std::vector<Event> events) {
        auto instrument = prepared(model);
        return play(instrument, {.events = std::move(events)});
    };
    const std::vector<Event> first{Event::noteOn(10, 1, 45, .5), Event::noteOff(30000, 1)},
        next{Event::noteOn(5000, 2, 52, .9), Event::noteOff(20000, 2)};
    auto both = first;
    both.insert(both.end(), next.begin(), next.end());
    const auto a = alone(first), b = alone(next), sum = alone(both);
    for (std::size_t i = 0; i < second; ++i)
        require(std::abs(a.left[i] + b.left[i] - sum.left[i]) < 1e-12, "two notes add up");
}
void pedal() {
    const auto model = sineModel();
    const auto endsAt = [&](std::vector<Event> events) {
        auto instrument = prepared(model);
        const auto sound = play(instrument, {.frames = 3 * second, .events = std::move(events)});
        double last = 0;
        for (int tenth = 0; tenth < 30; ++tenth)
            if (rms(part(sound.left, tenth * .1, tenth * .1 + .1)) > .01)
                last = tenth * .1 + .1;
        return last;
    };
    const auto on = Event::noteOn(0, 1, 69, .8), off = Event::noteOff(second / 2, 1);
    const auto freely = endsAt({on, off});
    require(freely > .5 && freely < 1, "a note ends after its noteOff: " + text(freely));
    require(endsAt({on, off, Event::pedal(100, true), Event::pedal(2 * second, false)}) > 2,
            "the pedal holds it");
    require(endsAt({on, off, Event::pedal(100, true)}) >= 3, "until it goes up");
    require(endsAt({on, off, Event::pedal(second / 2 + 1, true)}) == freely,
            "a note released before the pedal goes down ends");
    require(endsAt({on, Event::pedal(100, true), Event::pedal(200, false), off}) == freely,
            "a key still down holds its note when the pedal goes up");
    require(endsAt({on, Event{EventType::allNotesOff, second / 2}}) == freely, "allNotesOff");
    require(endsAt({on, Event::pedal(100, true), Event{EventType::allNotesOff, second / 2}}) >= 3,
            "allNotesOff with the pedal down");
    require(endsAt({on, Event::pedal(100, true), Event{EventType::allSoundOff, second / 2}}) < .65,
            "allSoundOff with the pedal down");
}
void sameKeyAgain() {
    auto instrument = prepared(sineModel());
    (void)play(instrument, {.frames = 100,
                            .events = {Event::pedal(0, true), Event::noteOn(0, 5, 69, .8),
                                       Event::noteOn(50, 5, 69, .8)}});
    require(instrument.activeNotes() == 2, "the former note of a key lasts with the pedal");
    (void)play(instrument, {.frames = 3 * second,
                            .events = {Event::pedal(0, false), Event::noteOff(second, 5)}});
    require(instrument.activeNotes() == 0, "and no note stays behind");
}
void pitch() {
    auto instrument = prepared(sineModel());
    const auto third = std::exp2(4 / 12.);
    const auto sound =
        play(instrument, {.frames = 2 * second,
                          .events = {Event::noteOn(0, 1, 69, .8), Event::noteOn(0, 2, 57, .8),
                                     Event::pitch(second, 1, third)}});
    const auto level = [&](double from, double hz) {
        return levelAt(part(sound.left, from, from + .8), hz);
    };
    const auto before = level(.1, 440);
    require(before > .05 && level(.1, 440 * third) < before / 300, "before the pitch moves");
    require(std::abs(level(1.1, 440 * third) / before - 1) < .02 && level(1.1, 440) < before / 300,
            "the note goes to the new pitch");
    require(std::abs(level(1.1, 220) / level(.1, 220) - 1) < .02, "the other one stays");
    // Continuous: a glide of an octave, a step every 40 frames, is where it should be.
    auto glider = prepared(sineModel(57));
    Score glide{.frames = 2 * second, .events = {Event::noteOn(0, 1, 57, .8)}};
    for (std::size_t at = 0; at < second; at += 40)
        glide.events.push_back(Event::pitch(at, 1, std::exp2(double(at) / double(second))));
    const auto gliding = play(glider, glide);
    double crossings = 0;
    for (std::size_t i = 1; i < second; ++i)
        crossings += gliding.left[i - 1] < 0 && gliding.left[i] >= 0;
    // The integral of 220 * 2^t over one second.
    require(std::abs(crossings - 220 / std::log(2.)) < 3, "a glide: " + text(crossings));
}
void limits() {
    const auto level = [](const Sound& sound, int partial) {
        return levelAt(part(sound.left, .5, .9), partial * 440 * std::exp2((52 - 69) / 12.));
    };
    auto instrument = prepared(lowModel());
    Score score{.events = {Event::noteOn(0, 1, 52, .9)}};
    const auto whole = play(instrument, score);
    instrument.reset();
    instrument.setPartialLimit(2);
    const auto two = play(instrument, score);
    require(level(whole, 3) > .01 && std::abs(level(two, 2) / level(whole, 2) - 1) < .01 &&
                level(two, 3) < level(whole, 3) / 300,
            "two partials only");
    // While it sounds, to and fro.
    instrument.reset();
    instrument.setPartialLimit(1000);
    score.call(second / 10, [](Instrument& i) { i.setPartialLimit(1); });
    const auto fewer = play(instrument, score);
    require(level(fewer, 2) < level(whole, 2) / 300, "fewer partials while a note sounds");
    // Four notes, room for two: the released one goes, then the oldest.
    instrument.reset();
    instrument.setPartialLimit(96);
    const auto keys = [&](std::initializer_list<Event> events) {
        (void)play(instrument, {.frames = second / 10, .events = events});
    };
    keys({Event::noteOn(0, 1, 40, .8), Event::noteOn(1, 2, 45, .8), Event::noteOn(2, 3, 49, .8),
          Event::noteOn(3, 4, 52, .8), Event::noteOff(4, 3)});
    require(instrument.activeNotes() == 4, "four notes");
    instrument.setVoiceLimit(2);
    require(instrument.activeNotes() == 2, "two notes left at once");
    keys({Event::noteOff(0, 1), Event::noteOff(0, 3)});
    require(instrument.activeNotes() == 2, "the released one and the oldest went");
    keys({Event::noteOn(0, 5, 47, .8)});
    require(instrument.activeNotes() == 2, "a new note takes the place of another");
    instrument.setVoiceLimit(0);
    require(instrument.activeNotes() == 1, "one note at least");
    keys({Event::noteOff(0, 4), Event::noteOff(0, 2)});
    keys({});
    const auto last = play(instrument, {});
    require(rms(part(last.left, .5, .9)) > .01, "the last note played is the one that stays");
    instrument.setVoiceLimit(1000);
    for (int i = 0; i < 20; ++i)
        keys({Event::noteOn(0, 100 + i, 40 + i, .5)});
    require(instrument.activeNotes() == 8, "no more notes than prepared");
}
void ratesAndChannels() {
    for (const double sampleRate : {22050., 44100., 96000., 192000.}) {
        auto instrument = prepared(sineModel(), 4, sampleRate);
        const auto frames = std::size_t(sampleRate);
        const auto sound =
            play(instrument, {.frames = frames, .events = {Event::noteOn(0, 1, 69, .8)}});
        const auto level =
            levelAt(std::span(sound.left).subspan(frames / 2, frames / 4), 440, sampleRate);
        require(std::abs(level / .096 - 1) < .15, "at " + text(sampleRate) + ": " + text(level));
    }
    Score score{.events = {Event::noteOn(0, 1, 50, .8), Event::noteOn(900, 2, 62, .5),
                           Event::noteOff(20000, 1)}};
    auto wide = prepared(richModel()), narrow = prepared(richModel());
    const auto two = play(wide, score), one = play(narrow, score, blocksOf(512), nullptr, 1);
    double apart = 0, sides = 0;
    for (std::size_t i = 0; i < second; ++i) {
        apart = std::max(apart, std::abs(one.left[i] - .5 * (two.left[i] + two.right[i])));
        sides = std::max(sides, std::abs(two.left[i] - two.right[i]));
    }
    require(apart < 1e-6 && sides > .01, "one channel is the mean of two: " + text(apart));
    // Single precision is the same sound.
    auto single = prepared(richModel());
    std::vector<float> left(second), right(second);
    const std::array<float*, 2> out{left.data(), right.data()};
    ok(single.process(AudioBlock<float>(out.data(), 2, second), score.events), "float");
    for (std::size_t i = 0; i < second; ++i)
        require(left[i] == float(two.left[i]) && right[i] == float(two.right[i]), "float");
}
void refusals() {
    Instrument none;
    std::array<double, 64> left{}, right{};
    const std::array<double*, 2> out{left.data(), right.data()};
    const AudioBlock<double> block(out.data(), 2, 64);
    require(none.process(block) == Status::not_prepared &&
                none.setModel(richModel()) == Status::not_prepared &&
                none.setSettings({}) == Status::not_prepared && none.activeNotes() == 0 &&
                none.collect() == 0,
            "before prepare");
    none.reset();
    none.setPartialLimit(3);
    none.setVoiceLimit(3);
    for (const std::size_t voices : {0, 129})
        require(none.prepare(rate, {.voices = voices}) == Status::invalid_argument, "voices");
    require(none.prepare(0) != Status::ok &&
                none.prepare(rate, {.maximumPartials = 0}) != Status::ok,
            "prepare");

    auto silent = prepared(nullptr);
    const std::array note{Event::noteOn(0, 1, 60, .8)};
    ok(silent.process(block, note), "a note without a model");
    require(loudest(left) == 0 && silent.activeNotes() == 0, "is silent");
    require(silent.setModel(nullptr) == Status::invalid_argument, "no model");

    // An invalid call writes nothing and changes nothing.
    auto instrument = prepared(richModel()), untouched = prepared(richModel());
    Score score{.frames = second / 2, .events = {Event::noteOn(0, 1, 50, .8)}};
    (void)play(instrument, score);
    (void)play(untouched, score);
    const auto nan = std::numeric_limits<double>::quiet_NaN();
    left.fill(7);
    right.fill(7);
    const std::vector<std::vector<Event>> wrong{
        {Event::noteOff(0, 1), Event::noteOn(64, 2, 60, .8)},
        {Event::noteOff(9, 1), Event::noteOn(8, 2, 60, .8)},
        {Event::noteOff(0, 1), Event::noteOn(0, 2, 127.5, .8)},
        {Event::noteOff(0, 1), Event::noteOn(0, 2, -1, .8)},
        {Event::noteOff(0, 1), Event::noteOn(0, 2, nan, .8)},
        {Event::noteOff(0, 1), Event::noteOn(0, 2, 60, 1.1)},
        {Event::noteOff(0, 1), Event::noteOn(0, 2, 60, nan)},
        {Event::noteOff(0, 1), Event::pitch(0, 1, 0)},
        {Event::noteOff(0, 1), Event::pitch(0, 1, nan)},
        {Event::noteOff(0, 1), Event{EventType::pedal, 0, 0, 0, nan}},
        {Event::noteOff(0, 1), Event{EventType(99), 0}}};
    for (const auto& events : wrong)
        require(instrument.process(block, events) == Status::invalid_argument, "a wrong event");
    const std::array<double*, 3> three{left.data(), right.data(), left.data()};
    require(instrument.process(AudioBlock<double>(three.data(), 3, 64)) ==
                    Status::channel_mismatch &&
                instrument.process(AudioBlock<double>(three.data(), 0, 64)) != Status::ok,
            "three channels, or none");
    SoundModelSettings unknown;
    unknown.speed = 100;
    require(instrument.setSettings(unknown) != Status::ok && instrument.settings().speed == 1,
            "a wrong setting");
    require(std::ranges::all_of(left, [](double x) { return x == 7; }), "nothing written");
    require(same(play(instrument, {}), play(untouched, {})), "nothing changed");
    ok(instrument.process(AudioBlock<double>(out.data(), 2, 0)), "an empty block");
}
// ---- Settings
void everySetting() {
    // The rich zones, so that each setting has something to change.
    const auto model = richModel();
    for (const auto& setting : settings)
        for (const float value : {setting.low, setting.high}) {
            double difference = 0;
            for (const double note : {50., 62.}) {
                SoundModelSettings wanted;
                wanted.*setting.member = value;
                const Score score{
                    .events = {Event::noteOn(0, 1, note, .6), Event::noteOff(24000, 1)}};
                auto changed = prepared(model), plain = prepared(model);
                ok(changed.setSettings(wanted), setting.name);
                require(changed.settings().*setting.member == value, "settings()");
                const auto sound = play(changed, score), usual = play(plain, score);
                SoundModelVoice voice;
                ok(voice.prepare(rate), "voice");
                ok(voice.start(*model, wanted, note, .6), "start");
                std::vector<double> left(second), right(second);
                std::array<double*, 2> out{left.data(), right.data()};
                ok(voice.render(AudioBlock<double>(out.data(), 2, 24000)), "render");
                voice.release();
                out = {left.data() + 24000, right.data() + 24000};
                ok(voice.render(AudioBlock<double>(out.data(), 2, 24000)), "render");
                require(sound.left == left && sound.right == right,
                        std::string(setting.name) + " is what the voice makes of it");
                for (std::size_t i = 0; i < second; ++i)
                    difference = std::max(difference, std::abs(sound.left[i] - usual.left[i]));
            }
            const bool usualValue = value == SoundModelSettings{}.*setting.member;
            require(usualValue || difference > 1e-4, std::string(setting.name) + " is heard");
        }
    // Changed while a note sounds, it ends where it would have been from the start.
    auto instrument = prepared(sineModel());
    Score score{.events = {Event::noteOn(0, 1, 69, .8)}};
    score.call(second / 4, [](Instrument& i) {
        SoundModelSettings half;
        half.harmonics = .5f;
        ok(i.setSettings(half), "setSettings");
    });
    const auto sound = play(instrument, score);
    const auto before = levelAt(part(sound.left, .15, .25), 440),
               after = levelAt(part(sound.left, .3, .5), 440);
    require(std::abs(after / before - .5) < .05, "half the level: " + text(after / before));
}

// ---- Clicks
// The fourth difference of low tones is small; that of a jump is not.
double roughness(std::span<const double> x) {
    double peak = 0;
    for (std::size_t i = 4; i < x.size(); ++i)
        peak =
            std::max(peak, std::abs(x[i] - 4 * x[i - 1] + 6 * x[i - 2] - 4 * x[i - 3] + x[i - 4]));
    return peak;
}
// How much rougher the sound is just after 0.5 s than before and later.
double clickAt(const Sound& sound) {
    const auto around =
        std::max(roughness(part(sound.left, .4, .499)), roughness(part(sound.left, .56, .66)));
    return roughness(part(sound.left, .499, .56)) / around;
}
void clicks() {
    const auto model = lowModel();
    constexpr auto middle = second / 2;
    const auto measured = [&](Score score, std::size_t voices = 2) {
        score.events.push_back(Event::noteOn(0, 1, 45, .8));
        score.events.push_back(Event::noteOn(0, 2, 52, .6));
        auto instrument = prepared(model, voices);
        return clickAt(play(instrument, score));
    };
    // Against notes cut off, which the measure hears well.
    Score cut;
    cut.call(middle, [](Instrument& i) { i.reset(); });
    const auto click = measured(cut);
    std::printf("  notes cut off: %.0f times as rough as the notes\n", click);
    require(click > 3000, "the measure hears a click: " + text(click));
    const auto quiet = [&](const std::string& what, const Score& score, double limit = -36) {
        const auto found = 20 * std::log10(measured(score) / click);
        std::printf("  %s: %.0f dB\n", what.c_str(), found);
        require(found < limit, what + " clicks: " + text(found) + " dB of a note cut off");
    };
    quiet("nothing", {});
    quiet("a new note in place of another", {.events = {Event::noteOn(middle, 3, 48, .7)}});
    quiet("the same key again", {.events = {Event::noteOn(middle, 1, 45, .7)}});
    quiet("a note's end", {.events = {Event::noteOff(middle, 1)}});
    quiet("the pedal", {.events = {Event::pedal(1000, true), Event::noteOff(2000, 1),
                                   Event::pedal(middle, false)}});
    quiet("allSoundOff", {.events = {Event{EventType::allSoundOff, middle}}});
    quiet("a bend", {.events = {Event::pitch(middle, 1, 1.01), Event::pitch(middle + 40, 1, 1.02),
                                Event::pitch(middle + 80, 1, 1.03)}});
    const auto calling = [&](std::function<void(Instrument&)> what, bool audioThread = true) {
        Score score;
        score.call(middle, std::move(what), audioThread);
        return score;
    };
    quiet("fewer notes", calling([](Instrument& i) { i.setVoiceLimit(1); }));
    quiet("fewer partials", calling([](Instrument& i) { i.setPartialLimit(1); }));
    const auto changed = lowModel(.5f);
    quiet(
        "another model for the notes held",
        calling([&](Instrument& i) { ok(i.setModel(changed, ModelChange::heldNotes), "setModel"); },
                false));
    quiet("another model for the next notes",
          calling([&](Instrument& i) { ok(i.setModel(changed), "setModel"); }, false));
    for (const auto& setting : settings)
        for (const bool up : {false, true}) {
            SoundModelSettings from, to;
            from.*setting.member = up ? setting.low : setting.high;
            to.*setting.member = up ? setting.high : setting.low;
            auto score = calling([=](Instrument& i) { ok(i.setSettings(to), "setSettings"); });
            score.call(0, [=](Instrument& i) { ok(i.setSettings(from), "setSettings"); });
            // The voices of CyDSP step to these levels; the instrument makes the steps small.
            const bool stepped = setting.member == &SoundModelSettings::harmonics;
            quiet(std::string(setting.name) + (up ? " up" : " down"), score, stepped ? -26 : -36);
        }
    // The level of an attack, while one a second long plays.
    auto struck = heldZone(45, .8f, 11, 1500);
    for (std::size_t i = 0; i < second; ++i)
        struck.headLeft.push_back(float(.2 * std::sin(double(i) * .031)));
    struck.headFade = 960;
    struck.headPhase.assign(11, 0);
    const auto struckModel = created({struck});
    const auto struckTo = [&](float after, bool cutOff) {
        auto instrument = prepared(struckModel);
        Score score{.events = {Event::noteOn(0, 1, 45, .8)}};
        const auto level = [](float attack) {
            SoundModelSettings wanted;
            wanted.attack = attack;
            return [=](Instrument& i) { ok(i.setSettings(wanted), "setSettings"); };
        };
        score.call(0, level(2));
        score.call(middle, level(after));
        if (cutOff)
            score.call(middle, [](Instrument& i) { i.reset(); });
        return clickAt(play(instrument, score));
    };
    const auto attack = 20 * std::log10(struckTo(0, false) / struckTo(2, true));
    std::printf("  attack down, while it plays: %.0f dB\n", attack);
    require(attack < -26, "the level of the attack clicks: " + text(attack));
    // A model that ends on silence, played to its end.
    auto ending = heldZone(45, .8f, 11, 1500);
    ending.loopStart = ending.loopEnd = ending.release = -1;
    const auto endingModel = created({ending});
    auto instrument = prepared(endingModel);
    const auto sound = play(instrument, {.events = {Event::noteOn(0, 1, 45, .8)}});
    require(instrument.activeNotes() == 0 &&
                roughness(part(sound.left, .8, .95)) < 2 * roughness(part(sound.left, .3, .5)),
            "a model's end clicks");
}

// ---- Performances
// Notes, bends, pedal, settings, limits and models at random.
Score performance(std::uint32_t seed, std::size_t frames, const std::vector<ModelRef>& models,
                  bool everything, int lowest, int highest) {
    std::mt19937 random(seed);
    const auto below = [&](std::size_t end) { return std::size_t(random() % end); };
    const auto chance = [&] { return double(random()) / 4294967296.; };
    Score score{.frames = frames};
    for (std::int32_t id = 0; id < std::int32_t(frames / 2000); ++id) {
        const auto at = below(frames);
        score.events.push_back(
            Event::noteOn(at, id % 20, lowest + chance() * (highest - lowest), chance()));
        if (below(8))
            score.events.push_back(
                Event::noteOff(std::min(frames - 1, at + below(20000)), id % 20));
        for (std::size_t bend = below(6); bend > 0; --bend)
            score.events.push_back(Event::pitch(std::min(frames - 1, at + bend * 40), id % 20,
                                                1 + .002 * double(bend)));
        if (!below(10))
            score.events.push_back(Event::pedal(below(frames), !below(2)));
        if (!below(40))
            score.events.push_back(
                {below(2) ? EventType::allNotesOff : EventType::allSoundOff, below(frames)});
    }
    for (std::size_t i = 0; i < frames / 9600; ++i) {
        const auto at = below(frames);
        const auto partials = 4 + below(60), voices = 3 + below(6);
        const auto model = models[below(models.size())];
        const auto change = below(2) ? ModelChange::heldNotes : ModelChange::nextNotes;
        SoundModelSettings wanted;
        for (const auto& setting : settings) {
            const bool level = setting.high == 2 && setting.low == 0 &&
                               setting.member != &SoundModelSettings::pitchCurve;
            if (everything || !level)
                wanted.*setting.member =
                    everything ? float(setting.low + chance() * (setting.high - setting.low))
                               : std::clamp(float(wanted.*setting.member * (.9 + .2 * chance())),
                                            setting.low, setting.high);
        }
        score.call(at, [=](Instrument& x) { ok(x.setSettings(wanted), "setSettings"); });
        score.call(below(frames), [=](Instrument& x) { x.setPartialLimit(partials); });
        score.call(below(frames), [=](Instrument& x) { x.setVoiceLimit(voices); });
        score.call(
            below(frames),
            [=](Instrument& x) {
                const auto status = x.setModel(model, change);
                require(status == Status::ok || status == Status::update_queue_full, "setModel");
            },
            false);
    }
    return score;
}
std::vector<ModelRef> editedModels() {
    std::vector<ModelRef> models{richModel()};
    for (int edit = 1; edit < 4; ++edit) {
        auto zones = richZones();
        for (auto& z : zones)
            for (auto& value : z.harmonics)
                value *= float(1 - .2 * edit);
        if (edit == 3)
            zones.pop_back(); // The notes held cannot take this one.
        models.push_back(created(zones));
    }
    return models;
}
void sameForAllBlocks() {
    const auto models = editedModels();
    for (const std::uint32_t seed : {1u, 2u, 3u}) {
        const auto score = performance(seed, 2 * second, models, true, 36, 84);
        auto first = prepared(models[0]);
        Allocations allocations;
        const auto expected = play(first, score, blocksOf(512), &allocations);
        require(loudest(expected.left) > .05, "the performance sounds");
        for (const auto value : expected.left)
            require(std::isfinite(value), "finite");
        for (const std::size_t block : {1, 7, 32, 64, 129, 1000, 96000}) {
            auto instrument = prepared(models[0]);
            require(same(play(instrument, score, blocksOf(block), &allocations), expected),
                    "blocks of " + text(block) + " sound as those of 512");
        }
        std::mt19937 random(seed);
        auto instrument = prepared(models[0]);
        require(same(play(
                         instrument, score, [&] { return 1 + random() % 700; }, &allocations),
                     expected),
                "blocks of any length sound as those of 512");
        require(!allocations.made && !allocations.freed,
                "the audio thread allocates or frees: " + text(allocations.made) + ", " +
                    text(allocations.freed));
    }
    // The count is not blind.
    require(allocationsOf([] { std::vector<int> x(9); }).made == 1, "allocations are counted");
}
void randomNotesWithoutClicks() {
    const std::vector models{lowModel(), lowModel(.7f)};
    for (const std::uint32_t seed : {11u, 12u, 13u, 14u}) {
        auto score = performance(seed, 4 * second, models, false, 40, 54);
        auto instrument = prepared(models[0]);
        Allocations allocations;
        const auto sound = play(instrument, score, blocksOf(256), &allocations);
        const auto peak = loudest(sound.left);
        require(peak > .1 && !allocations.made && !allocations.freed,
                "it sounds and allocates nothing");
        // The same one, all its notes cut off now and then.
        for (std::size_t at = second / 5; at < score.frames; at += second / 5)
            score.call(at, [](Instrument& i) { i.reset(); });
        auto other = prepared(models[0]);
        const auto decibels = [&](const Sound& x) {
            return 20 * std::log10(roughness(x.left) / peak);
        };
        const auto found = decibels(sound), cut = decibels(play(other, score, blocksOf(256)));
        std::printf("  a performance: %.0f dB under its peak; cut off: %.0f dB\n", found, cut);
        require(found < -30 && cut > -15, "a performance clicks: " + text(found));
    }
}

// ---- Models
void modelsWhileNotesHold() {
    const auto model = lowModel(), softer = lowModel(.25f);
    const auto replaced = [&](ModelChange change, const ModelRef& next) {
        auto instrument = prepared(model);
        Score score{.events = {Event::noteOn(0, 1, 45, .8)}};
        score.call(
            second / 4, [&](Instrument& i) { ok(i.setModel(next, change), "setModel"); }, false);
        return play(instrument, score);
    };
    auto plain = prepared(model);
    const auto usual = play(plain, {.events = {Event::noteOn(0, 1, 45, .8)}});
    require(same(replaced(ModelChange::nextNotes, softer), usual), "a note stays on its model");
    const auto taken = replaced(ModelChange::heldNotes, softer);
    const auto ratio = rms(part(taken.left, .4, .6)) / rms(part(usual.left, .4, .6));
    require(std::abs(ratio - .25) < .01, "a held note takes the new one: " + text(ratio));
    require(same(replaced(ModelChange::heldNotes, sineModel(45)), usual),
            "or stays when the zones are others");
    // The next note is the new model's.
    auto instrument = prepared(model), direct = prepared(softer);
    ok(instrument.setModel(softer), "setModel");
    const Score score{.events = {Event::noteOn(0, 1, 45, .8)}};
    require(same(play(instrument, score), play(direct, score)), "the next note plays the new one");
    // prepare() keeps the model and stops the notes.
    ok(instrument.prepare(rate), "prepare again");
    require(instrument.activeNotes() == 0, "no note left");
    require(same(play(instrument, score), play(direct = prepared(softer), score)),
            "the model is still there");
}
// A model that says when it is freed.
ModelRef watched(const ModelRef& model, std::atomic<int>& alive) {
    ++alive;
    return {model.get(), [model, &alive](const SoundModel*) { --alive; }};
}
void modelsLetGo() {
    const auto model = lowModel();
    std::atomic<int> alive = 0;
    {
        auto instrument = prepared(watched(model, alive), 32);
        // A note on each of 16 models: the last ones find no room.
        int refused = 0;
        for (int i = 0; i < 20; ++i) {
            (void)play(instrument, {.frames = 64, .events = {Event::noteOn(0, i, 45, .8)}});
            const auto status = instrument.setModel(watched(model, alive));
            require(status == Status::ok || status == Status::update_queue_full, "setModel");
            refused += status != Status::ok;
        }
        require(refused == 5 && alive == 16, "the models that sound are kept: " + text(refused));
        require(instrument.activeNotes() == 20, "every note sounds");
        Allocations allocations;
        (void)play(instrument, {.frames = 1000, .events = {Event{EventType::allSoundOff}}},
                   blocksOf(100), &allocations);
        require(alive == 16 && !allocations.freed, "the audio thread frees none");
        require(instrument.collect() == 1 && alive == 1, "collect() frees the former ones");
        ok(instrument.setModel(watched(model, alive)), "there is room again");
        // Several between two blocks: only the last one is played.
        for (int i = 0; i < 5; ++i)
            ok(instrument.setModel(watched(model, alive)), "setModel");
        (void)play(instrument, {.frames = 64});
        require(instrument.collect() == 1 && alive == 1, "the ones never played too");
        auto moved = std::move(instrument);
        require(moved.collect() == 1, "moved");
    }
    require(alive == 0, "none is left behind");
}
void twoThreads() {
    // Models given as fast as possible while notes play.
    std::vector<ModelRef> models{lowModel(), lowModel(.5f), sineModel(45)};
    std::atomic<int> alive = 0;
    auto instrument = prepared(models[0], 6);
    std::atomic<bool> stop = false;
    std::string failure;
    std::thread audio([&] {
        try {
            const auto score = [&](std::uint32_t seed) {
                auto s = performance(seed, second / 2, models, false, 40, 54);
                s.calls.clear();
                return s;
            };
            Allocations allocations;
            for (std::uint32_t seed = 0; !stop; ++seed)
                for (const auto value :
                     play(instrument, score(seed), blocksOf(64), &allocations).left)
                    require(std::abs(value) < 4, "a value out of range");
            require(!allocations.made && !allocations.freed, "the audio thread allocates or frees");
        } catch (const std::exception& error) {
            failure = error.what();
        }
    });
    int given = 0, full = 0;
    const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(1500);
    while (std::chrono::steady_clock::now() < end) {
        const auto status =
            instrument.setModel(watched(models[std::size_t(given) % 3], alive),
                                given % 2 ? ModelChange::heldNotes : ModelChange::nextNotes);
        ++(status == Status::ok ? given : full);
        if (status != Status::ok)
            std::this_thread::yield();
    }
    stop = true;
    audio.join();
    require(failure.empty(), failure);
    std::printf("  %d models given, %d times no room\n", given, full);
    require(given > 100 && alive <= 16, "models given while playing: " + text(given));
}
} // namespace
void instrumentTests() {
    notesAtTheirFrame();
    severalNotes();
    pedal();
    sameKeyAgain();
    pitch();
    limits();
    ratesAndChannels();
    refusals();
}
void instrumentClickTests() {
    clicks();
    randomNotesWithoutClicks();
}
void instrumentBlockTests() {
    sameForAllBlocks();
}
void instrumentModelTests() {
    everySetting();
    modelsWhileNotesHold();
    modelsLetGo();
    twoThreads();
}
} // namespace cyasmtest
