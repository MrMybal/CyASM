// A model made by hand, then a note of it: cyasm_play_note [out.wav]
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cyasm/CyASM.h>
#include <fstream>
#include <memory>
#include <vector>
namespace {
// A4: 24 partials that rise in 20 ms, hold as long as the key does, then fall; and some breath.
cydsp::SoundModelZone reed() {
    cydsp::SoundModelZone zone;
    zone.rootNote = 69;
    zone.f0 = 440;
    zone.frames = 120; // Of 10 ms.
    zone.loopStart = 20;
    zone.loopEnd = 80;
    zone.release = 90;
    zone.harmonicCount = 24;
    zone.bandCount = 1;
    zone.noiseEdges = {500, 6000};
    for (int i = 0; i < zone.frames; ++i) {
        const auto rise = std::min(1., i / 2.), fall = std::min(1., (zone.frames - 1 - i) / 29.);
        for (int k = 1; k <= zone.harmonicCount; ++k)
            zone.harmonics.push_back(float(.2 * rise * fall / std::pow(k, k % 2 ? 1.2 : 2.)));
        zone.noise.push_back(float(2e-9 * rise * fall));
        zone.pitchCents.push_back(float(6 * std::sin(i * .35)));
    }
    return zone;
}
void writeWav(const char* path, const std::vector<float>& samples, std::uint32_t rate) {
    std::ofstream file(path, std::ios::binary);
    const auto number = [&](std::uint32_t value, int bytes) {
        for (int i = 0; i < bytes; ++i)
            file.put(char(value >> (8 * i) & 0xff));
    };
    const auto size = std::uint32_t(samples.size() * sizeof(float));
    file << "RIFF";
    number(36 + size, 4);
    file << "WAVEfmt ";
    number(16, 4);
    number(3, 2); // Floats.
    number(2, 2);
    number(rate, 4);
    number(rate * 8, 4);
    number(8, 2);
    number(32, 2);
    file << "data";
    number(size, 4);
    file.write(reinterpret_cast<const char*>(samples.data()), std::streamsize(size));
}
} // namespace
int main(int count, char** arguments) {
    constexpr std::size_t blockFrames = 256, blocks = 300;
    std::shared_ptr<const cydsp::SoundModel> model;
    cyasm::Instrument instrument;
    if (cydsp::SoundModel::create({reed()}, model) != cyasm::Status::ok ||
        instrument.prepare(48000) != cyasm::Status::ok ||
        instrument.setModel(model) != cyasm::Status::ok)
        return 1;
    std::array<float, blockFrames> left{}, right{};
    const std::array<float*, 2> channels{left.data(), right.data()};
    const cyasm::AudioBlock<float> block(channels.data(), 2, blockFrames);
    std::vector<float> heard;
    double sum = 0;
    for (std::size_t i = 0; i < blocks; ++i) {
        std::vector<cyasm::Event> events;
        if (i == 0)
            events.push_back(cyasm::Event::noteOn(0, 1, 69, .8));
        if (i == 200)
            events.push_back(cyasm::Event::noteOff(100, 1));
        if (instrument.process(block, events) != cyasm::Status::ok)
            return 1;
        for (std::size_t frame = 0; frame < blockFrames; ++frame) {
            heard.insert(heard.end(), {left[frame], right[frame]});
            sum += double(left[frame]) * double(left[frame]);
        }
    }
    const auto level = 10 * std::log10(sum / double(blocks * blockFrames) + 1e-30);
    std::printf("%.2f s, %.1f dB, %zu notes left\n", double(blocks * blockFrames) / 48000, level,
                instrument.activeNotes());
    if (count > 1)
        writeWav(arguments[1], heard, 48000);
    return level > -40 && !instrument.activeNotes() ? 0 : 1;
}
