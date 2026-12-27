#include "cyasm/Instrument.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cydsp/core/SpscQueue.h>
#include <numbers>
#include <utility>
#include <vector>
namespace cyasm {
namespace {
using cydsp::SoundModel;
using cydsp::SoundModelSettings;
using cydsp::SoundModelVoice;
constexpr std::size_t maximumVoices = 128, slotCount = 16;
constexpr std::size_t none = std::size_t(-1);
// Settings move at the pace the voices read them.
constexpr std::size_t stepFrames = SoundModelVoice::controlFrames, chunkFrames = 128;
constexpr std::array ramped{
    &SoundModelSettings::harmonics,  &SoundModelSettings::noise,
    &SoundModelSettings::attack,     &SoundModelSettings::brightness,
    &SoundModelSettings::formant,    &SoundModelSettings::inharmonicity,
    &SoundModelSettings::pitchCurve, &SoundModelSettings::speed,
    &SoundModelSettings::noisePitch, &SoundModelSettings::attackPitch,
    &SoundModelSettings::velocityDb, &SoundModelSettings::velocityBrightness};
// Outside of State: the queue asks for a complete type.
struct Message {
    std::size_t slot = 0;
    ModelChange change = ModelChange::nextNotes;
};
bool validEvent(const Event& event) noexcept {
    switch (event.type) {
    case EventType::noteOn:
        return event.note >= 0 && event.note <= 127 && event.value >= 0 && event.value <= 1;
    case EventType::pitch:
        return event.value >= 1. / 16 && event.value <= 16;
    case EventType::pedal:
        return cydsp::isFinite(event.value);
    case EventType::noteOff:
    case EventType::allNotesOff:
    case EventType::allSoundOff:
        return true;
    }
    return false;
}
// A note may go on from one to the other where it is.
bool sameZones(const SoundModel& a, const SoundModel& b) noexcept {
    return std::equal(a.zones().begin(), a.zones().end(), b.zones().begin(), b.zones().end(),
                      [](const auto& x, const auto& y) {
                          return x.rootNote == y.rootNote && x.velocity == y.velocity;
                      });
}
} // namespace
struct Instrument::State {
    // In the order in which they give way to a new note.
    enum class Key : std::uint8_t { released, sustained, held };
    struct Voice {
        SoundModelVoice voice;
        Key key = Key::released;
        std::int32_t id = 0;
        std::uint64_t started = 0;
        std::size_t slot = none; // Of its model; none when it is free.
        std::size_t fade = 0;    // Frames left before silence. 0: it does not fade.
    };
    // A model from setModel() until the audio thread is done with it.
    struct Slot {
        std::shared_ptr<const SoundModel> model;
        std::atomic<bool> taken{false};
    };

    // ---- Control thread
    std::array<Slot, slotCount> slots;
    std::shared_ptr<const SoundModel> last;
    cydsp::SpscQueue<Message> messages;

    // ---- Audio thread
    std::vector<Voice> voices; // Twice as many as the notes.
    std::vector<double> fadeOut;
    std::array<std::size_t, slotCount> users{};
    std::size_t current = none;
    std::uint64_t count = 0;
    bool pedal = false;
    SoundModelSettings from, now, target;
    std::size_t rampSteps = 1, stepsLeft = 0, untilStep = 0;
    std::size_t partialFrom = 0, partialNow = 0, partialTarget = 0, maximumPartials = 0;
    std::size_t voiceLimit = 0;
    std::array<std::array<double, chunkFrames>, 2> one{}, sum{};

    [[nodiscard]] static bool plays(const Voice& v) noexcept {
        return v.slot != none && !v.fade;
    }
    [[nodiscard]] std::size_t playing() const noexcept {
        return std::size_t(std::ranges::count_if(voices, plays));
    }
    [[nodiscard]] bool silent() const noexcept {
        return std::ranges::all_of(voices, [](const Voice& v) { return v.slot == none; });
    }

    // ---- Models
    void dropIfUnused(std::size_t slot) noexcept {
        if (slot != current && !users[slot])
            slots[slot].taken.store(false, std::memory_order_release);
    }
    void take(Voice& v, std::size_t slot) noexcept {
        const auto former = std::exchange(v.slot, slot);
        if (slot != none)
            ++users[slot];
        if (former != none) {
            --users[former];
            dropIfUnused(former);
        }
    }
    void takeModels() noexcept {
        Message message;
        while (messages.pop(message)) {
            const auto former = std::exchange(current, message.slot);
            const auto& model = *slots[current].model;
            if (message.change == ModelChange::heldNotes)
                for (auto& v : voices)
                    if (plays(v) && sameZones(*slots[v.slot].model, model)) {
                        v.voice.setModel(model);
                        take(v, current);
                    }
            if (former != none)
                dropIfUnused(former);
        }
    }

    // ---- Notes
    void silence(Voice& v) noexcept {
        v.voice.reset();
        v.fade = 0;
        take(v, none);
    }
    void fadeAway(Voice& v) noexcept {
        v.fade = fadeOut.size();
    }
    void makeRoom(std::size_t limit) noexcept {
        for (auto sounding = playing(); sounding > limit; --sounding) {
            Voice* chosen = nullptr;
            for (auto& v : voices)
                if (plays(v) && (!chosen || v.key < chosen->key ||
                                 (v.key == chosen->key && v.started < chosen->started)))
                    chosen = &v;
            fadeAway(*chosen);
        }
    }
    void keyUp(Voice& v) noexcept {
        if (pedal)
            v.key = Key::sustained;
        else {
            v.key = Key::released;
            v.voice.release();
        }
    }
    void noteOff(std::int32_t id) noexcept {
        for (auto& v : voices)
            if (plays(v) && v.key == Key::held && v.id == id)
                keyUp(v);
    }
    void noteOn(const Event& event) noexcept {
        if (current == none)
            return;
        noteOff(event.id); // The same key again.
        makeRoom(voiceLimit - 1);
        // A free voice, or the nearest one to silence when too many notes fade at once.
        Voice* chosen = nullptr;
        for (auto& v : voices) {
            if (v.slot == none) {
                chosen = &v;
                break;
            }
            if (v.fade && (!chosen || v.fade < chosen->fade))
                chosen = &v;
        }
        auto& v = *chosen;
        if (v.slot != none)
            silence(v);
        if (v.voice.start(*slots[current].model, now, event.note, event.value) != Status::ok)
            return;
        take(v, current);
        v.key = Key::held;
        v.id = event.id;
        v.started = ++count;
    }
    void setPitch(std::int32_t id, double ratio) noexcept {
        Voice* newest = nullptr;
        for (auto& v : voices)
            if (plays(v) && v.id == id && (!newest || v.started > newest->started))
                newest = &v;
        if (newest)
            (void)newest->voice.setPitchRatio(ratio);
    }
    void setPedal(bool down) noexcept {
        pedal = down;
        if (down)
            return;
        for (auto& v : voices)
            if (plays(v) && v.key == Key::sustained)
                keyUp(v);
    }
    void handle(const Event& event) noexcept {
        switch (event.type) {
        case EventType::noteOn:
            return noteOn(event);
        case EventType::noteOff:
            return noteOff(event.id);
        case EventType::pitch:
            return setPitch(event.id, event.value);
        case EventType::pedal:
            return setPedal(event.value >= .5);
        case EventType::allNotesOff:
            for (auto& v : voices)
                if (plays(v) && v.key == Key::held)
                    keyUp(v);
            return;
        case EventType::allSoundOff:
            return makeRoom(0);
        }
    }

    // ---- Settings
    void applySettings() noexcept {
        for (auto& v : voices)
            if (v.slot != none)
                (void)v.voice.setSettings(now);
    }
    void applyPartials() noexcept {
        for (auto& v : voices)
            v.voice.setPartialLimit(partialNow);
    }
    void startRamp() noexcept {
        from = now;
        partialFrom = partialNow;
        // Read when the key goes up: nothing to go through.
        now.releaseSeconds = target.releaseSeconds;
        stepsLeft = silent() ? 1 : rampSteps;
        untilStep = 0;
    }
    void step() noexcept {
        --stepsLeft;
        untilStep = stepFrames;
        const auto left = double(stepsLeft) / double(rampSteps);
        for (const auto member : ramped)
            now.*member = stepsLeft ? float(double(target.*member) +
                                            (double(from.*member) - double(target.*member)) * left)
                                    : target.*member;
        applySettings();
        const auto distance = double(partialFrom) - double(partialTarget);
        partialNow = std::size_t(std::llround(double(partialTarget) + distance * left));
        applyPartials();
    }

    // ---- Sound
    void render(std::size_t channels, std::size_t frames) noexcept {
        for (std::size_t ch = 0; ch < channels; ++ch)
            std::fill_n(sum[ch].begin(), frames, 0.);
        const std::array<double*, 2> into{one[0].data(), one[1].data()};
        for (auto& v : voices) {
            if (v.slot == none)
                continue;
            const auto wanted = v.fade ? std::min(frames, v.fade) : frames;
            (void)v.voice.render(AudioBlock<double>(into.data(), channels, wanted));
            const auto* gain = v.fade ? fadeOut.data() + (fadeOut.size() - v.fade) : nullptr;
            for (std::size_t ch = 0; ch < channels; ++ch)
                for (std::size_t i = 0; i < wanted; ++i)
                    sum[ch][i] += gain ? one[ch][i] * gain[i] : one[ch][i];
            if (gain && !(v.fade -= wanted))
                silence(v);
            else if (!v.voice.active()) {
                v.fade = 0;
                take(v, none);
            }
        }
    }
};
Instrument::Instrument() = default;
Instrument::~Instrument() = default;
Instrument::Instrument(Instrument&&) noexcept = default;
Instrument& Instrument::operator=(Instrument&&) noexcept = default;
Status Instrument::prepare(double sampleRate, const InstrumentConfig& config,
                           cydsp::CpuBackend backend) noexcept {
    if (!config.voices || config.voices > maximumVoices)
        return Status::invalid_argument;
    try {
        auto next = std::make_unique<State>();
        auto& s = *next;
        s.voices.resize(2 * config.voices);
        for (std::size_t i = 0; i < s.voices.size(); ++i) {
            cydsp::SoundModelVoiceConfig voice;
            voice.maximumPartials = config.maximumPartials;
            voice.seed = config.seed * 0x9e3779b1u + std::uint32_t(i);
            if (const auto status = s.voices[i].voice.prepare(sampleRate, voice, backend);
                status != Status::ok)
                return status;
        }
        if (const auto status = s.messages.prepare(slotCount); status != Status::ok)
            return status;
        const auto fade = std::max(1., std::round(fadeSeconds * sampleRate));
        for (double i = 0; i < fade; ++i)
            s.fadeOut.push_back(.5 + .5 * std::cos(std::numbers::pi * (i + 1) / (fade + 1)));
        s.rampSteps =
            std::size_t(std::max(1., std::round(rampSeconds * sampleRate / double(stepFrames))));
        s.maximumPartials = s.partialFrom = s.partialNow = s.partialTarget = config.maximumPartials;
        s.voiceLimit = config.voices;
        if (state_ && state_->last) {
            s.last = s.slots[0].model = state_->last;
            s.slots[0].taken = true;
            s.current = 0;
        }
        state_ = std::move(next);
        return Status::ok;
    } catch (...) {
        return Status::allocation_failed;
    }
}
std::size_t Instrument::collect() noexcept {
    if (!state_)
        return 0;
    std::size_t kept = 0;
    for (auto& slot : state_->slots)
        if (slot.taken.load(std::memory_order_acquire))
            ++kept;
        else
            slot.model.reset();
    return kept;
}
Status Instrument::setModel(std::shared_ptr<const SoundModel> model, ModelChange change) noexcept {
    if (!state_)
        return Status::not_prepared;
    if (!model)
        return Status::invalid_argument;
    auto& s = *state_;
    collect();
    for (std::size_t i = 0; i < slotCount; ++i) {
        auto& slot = s.slots[i];
        if (slot.taken.load(std::memory_order_acquire))
            continue;
        s.last = model;
        slot.model = std::move(model);
        slot.taken.store(true, std::memory_order_relaxed);
        // There is a message at most for each slot taken: the queue has room.
        (void)s.messages.push({i, change});
        return Status::ok;
    }
    return Status::update_queue_full;
}
Status Instrument::setSettings(const SoundModelSettings& settings) noexcept {
    if (!state_)
        return Status::not_prepared;
    auto& s = *state_;
    // CyDSP knows what is valid: a voice tells, then goes back to its own.
    auto& voice = s.voices.front().voice;
    if (const auto status = voice.setSettings(settings); status != Status::ok)
        return status;
    (void)voice.setSettings(s.now);
    s.target = settings;
    s.startRamp();
    return Status::ok;
}
const SoundModelSettings& Instrument::settings() const noexcept {
    static constexpr SoundModelSettings initial;
    return state_ ? state_->target : initial;
}
void Instrument::setPartialLimit(std::size_t limit) noexcept {
    if (!state_)
        return;
    state_->partialTarget = std::min(limit, state_->maximumPartials);
    state_->startRamp();
}
void Instrument::setVoiceLimit(std::size_t limit) noexcept {
    if (!state_)
        return;
    state_->voiceLimit = std::clamp<std::size_t>(limit, 1, state_->voices.size() / 2);
    state_->makeRoom(state_->voiceLimit);
}
std::size_t Instrument::activeNotes() const noexcept {
    return state_ ? state_->playing() : 0;
}
void Instrument::reset() noexcept {
    if (!state_)
        return;
    auto& s = *state_;
    for (auto& v : s.voices)
        if (v.slot != none)
            s.silence(v);
    s.pedal = false;
    s.now = s.target;
    s.partialNow = s.partialTarget;
    s.stepsLeft = 0;
    s.applyPartials();
}
template <cydsp::Sample T>
    requires(!std::is_const_v<T>)
Status Instrument::process(AudioBlock<T> output, std::span<const Event> events) noexcept {
    if (!state_)
        return Status::not_prepared;
    if (!output.isValid())
        return Status::invalid_argument;
    if (!output.channels() || output.channels() > 2)
        return Status::channel_mismatch;
    std::size_t earliest = 0;
    for (const auto& event : events) {
        if (event.frame < earliest || event.frame >= output.frames() || !validEvent(event))
            return Status::invalid_argument;
        earliest = event.frame;
    }
    auto& s = *state_;
    s.takeModels();
    auto next = events.begin();
    for (std::size_t done = 0; done < output.frames();) {
        if (s.stepsLeft && !s.untilStep)
            s.step();
        for (; next != events.end() && next->frame == done; ++next)
            s.handle(*next);
        auto count = std::min(output.frames() - done, chunkFrames);
        if (next != events.end())
            count = std::min(count, next->frame - done);
        if (s.stepsLeft)
            count = std::min(count, s.untilStep);
        s.render(output.channels(), count);
        for (std::size_t ch = 0; ch < output.channels(); ++ch) {
            const auto to = output.channel(ch).subspan(done, count);
            std::ranges::transform(std::span(s.sum[ch]).first(count), to.begin(),
                                   [](double x) { return T(x); });
        }
        if (s.stepsLeft)
            s.untilStep -= count;
        done += count;
    }
    return Status::ok;
}
template Status Instrument::process(AudioBlock<float>, std::span<const Event>) noexcept;
template Status Instrument::process(AudioBlock<double>, std::span<const Event>) noexcept;
} // namespace cyasm
