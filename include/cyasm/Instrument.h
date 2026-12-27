#pragma once
#include <cstddef>
#include <cstdint>
#include <cydsp/core/AudioBlock.h>
#include <cydsp/core/Cpu.h>
#include <cydsp/synthesis/SoundModel.h>
#include <memory>
#include <span>
namespace cyasm {
using cydsp::AudioBlock;
using cydsp::Status;
struct InstrumentConfig {
    // Notes at once, 1 to 128. As many voices again end the notes that others replace.
    std::size_t voices = 16;
    std::size_t maximumPartials = 96; // Of a note, 1 to 1024. Those above are not played.
    std::uint32_t seed = 0;           // Instruments with other seeds have other noises.
};
enum class EventType : std::uint8_t {
    noteOn,
    noteOff,
    pitch,       // Of one note, as often as wanted.
    pedal,       // While it is down, notes last after their noteOff.
    allNotesOff, // As the noteOff of each: they last if the pedal is down.
    allSoundOff  // Silence after a short fade.
};
struct Event {
    EventType type = EventType::noteOn;
    std::size_t frame = 0; // In the block.
    std::int32_t id = 0;   // Names the note, for its noteOff and its pitch.
    double note = 60;      // noteOn: MIDI, fractions allowed, 0 to 127.
    double value = 0; // noteOn: velocity, 0 to 1. pitch: ratio, 1/16 to 16. pedal: down from 0.5.
    [[nodiscard]] static constexpr Event noteOn(std::size_t frame, std::int32_t id, double note,
                                                double velocity) noexcept {
        return {EventType::noteOn, frame, id, note, velocity};
    }
    [[nodiscard]] static constexpr Event noteOff(std::size_t frame, std::int32_t id) noexcept {
        return {EventType::noteOff, frame, id};
    }
    [[nodiscard]] static constexpr Event pitch(std::size_t frame, std::int32_t id,
                                               double ratio) noexcept {
        return {EventType::pitch, frame, id, 0, ratio};
    }
    [[nodiscard]] static constexpr Event pedal(std::size_t frame, bool down) noexcept {
        return {EventType::pedal, frame, 0, 0, down ? 1. : 0.};
    }
};
// Who takes a new model.
enum class ModelChange : std::uint8_t {
    nextNotes, // The notes under way end on the model they started with.
    // They take it too, where they are: for a model being edited. A note whose zones are not at
    // the same places in it (count, notes, velocities) ends on the former one.
    heldNotes
};
// A sound model played on several notes. Two threads: the control thread calls prepare(),
// setModel() and collect(), the audio thread all the rest. Neither waits for the other, and only
// the control thread allocates and frees. prepare(), moves and destruction need both idle.
class Instrument {
  public:
    // A replaced note fades out over this time; settings and quality reach their values over the
    // other one.
    static constexpr double fadeSeconds = .005, rampSeconds = .05;
    Instrument();
    ~Instrument();
    Instrument(Instrument&&) noexcept;
    Instrument& operator=(Instrument&&) noexcept;

    // ---- Control thread
    // Keeps the last model given. Settings, limits and notes start anew.
    [[nodiscard]] Status prepare(double sampleRate, const InstrumentConfig& = {},
                                 cydsp::CpuBackend = cydsp::CpuBackend::automatic) noexcept;
    // Heard from the next process(). update_queue_full when too many former models still sound:
    // try again later.
    [[nodiscard]] Status setModel(std::shared_ptr<const cydsp::SoundModel>,
                                  ModelChange = ModelChange::nextNotes) noexcept;
    // Lets go of the models that no note plays any more, as setModel() does first. Returns how
    // many are still held, the current one included.
    std::size_t collect() noexcept;

    // ---- Audio thread
    // Writes one or two channels, of any length. Events in the order of their frames. An invalid
    // one refuses the whole call: nothing is written, nothing changes.
    template <cydsp::Sample T>
        requires(!std::is_const_v<T>)
    [[nodiscard]] Status process(AudioBlock<T> output, std::span<const Event> events = {}) noexcept;
    // For every note, from the next process().
    [[nodiscard]] Status setSettings(const cydsp::SoundModelSettings&) noexcept;
    [[nodiscard]] const cydsp::SoundModelSettings& settings() const noexcept; // The last given.
    // Quality: up to what was prepared. Fewer notes: the ones to replace first fade out.
    void setPartialLimit(std::size_t) noexcept;
    void setVoiceLimit(std::size_t) noexcept;
    // Those that sound, without the ones that fade out.
    [[nodiscard]] std::size_t activeNotes() const noexcept;
    // Silence at once, the pedal up. The settings, the limits and the model stay.
    void reset() noexcept;

  private:
    struct State;
    std::unique_ptr<State> state_;
};
extern template Status Instrument::process(AudioBlock<float>, std::span<const Event>) noexcept;
extern template Status Instrument::process(AudioBlock<double>, std::span<const Event>) noexcept;
} // namespace cyasm
