// The library at work on files, for the Python tests and the measurements:
//   cyasm_tool check MODEL...            one line a model, an error for those refused
//   cyasm_tool digest MODEL              the CRC-32 of the values of each zone
//   cyasm_tool rewrite MODEL OUT [rounded]
//   cyasm_tool render MODEL OUT.wav [note=60] [velocity=0.8] [seconds=2] [held=1] [rate=48000]
//              [channels=2] [block=512] [pitch=1] [partials=1024] and any setting: noise=0...
//   cyasm_tool measure MODEL [note=60] [velocity=0.8] [voices=1] [seconds=10] [partials=1024]
#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cyasm/CyASM.h>
#include <filesystem>
#include <fstream>
#include <map>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>
namespace {
using cyasm::Status;
using Bytes = std::vector<std::byte>;
using Values = std::map<std::string, double>;
[[noreturn]] void fail(const std::string& message) {
    throw std::runtime_error(message);
}
void ok(Status status, const char* what) {
    if (status != Status::ok)
        fail(std::string(what) + ": status " + std::to_string(int(status)));
}
std::filesystem::path pathOf(const std::string& utf8) {
    return std::filesystem::path(std::u8string(utf8.begin(), utf8.end()));
}
Bytes bytesOf(const std::string& path) {
    std::ifstream file(pathOf(path), std::ios::binary | std::ios::ate);
    if (!file)
        fail("cannot open " + path);
    Bytes bytes(std::size_t(file.tellg()));
    file.seekg(0);
    file.read(reinterpret_cast<char*>(bytes.data()), std::streamsize(bytes.size()));
    return bytes;
}
void save(const std::string& path, std::span<const std::byte> bytes) {
    std::ofstream file(pathOf(path), std::ios::binary);
    file.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
    if (!file)
        fail("cannot write " + path);
}
cyasm::Model modelOf(const std::string& path) {
    cyasm::Model model;
    if (const auto status = cyasm::readModel(bytesOf(path), model); status != Status::ok)
        fail(std::string(cyasm::readErrorText(status)) + ": " + path);
    return model;
}
class Digest {
  public:
    void add(std::uint32_t value) {
        for (int i = 0; i < 4; ++i, value >>= 8) {
            crc_ ^= value & 0xff;
            for (int bit = 0; bit < 8; ++bit)
                crc_ = crc_ & 1 ? 0xedb88320u ^ (crc_ >> 1) : crc_ >> 1;
        }
    }
    void add(int value) {
        add(std::uint32_t(value));
    }
    void add(float value) {
        add(std::bit_cast<std::uint32_t>(value));
    }
    template <class T> void add(const std::vector<T>& values) {
        add(std::uint32_t(values.size()));
        for (const auto value : values)
            add(value);
    }
    [[nodiscard]] std::uint32_t value() const {
        return ~crc_;
    }

  private:
    std::uint32_t crc_ = ~0u;
};
// python/cyasm/model_file.py makes the same one: every field, in this order.
std::uint32_t digestOf(const cydsp::SoundModelZone& z) {
    Digest d;
    for (const auto value : {z.rootNote, z.frames, z.harmonicCount, z.bandCount, z.loopStart,
                             z.loopEnd, z.release, z.headFade})
        d.add(value);
    for (const auto value : {z.f0, z.velocity, z.gain, z.frameSeconds, z.inharmonicity, z.onset,
                             z.headRate, z.attackRate, z.attackGain})
        d.add(value);
    d.add(z.keyFrames);
    d.add(z.stereoFrames);
    for (const auto* values :
         {&z.ratios, &z.harmonics, &z.noiseEdges, &z.noise, &z.pitchCents, &z.partialLeft,
          &z.partialRight, &z.phaseCos, &z.phaseSin, &z.noiseLeft, &z.noiseRight, &z.noiseCoherence,
          &z.headLeft, &z.headRight, &z.headPhase, &z.attack})
        d.add(*values);
    const auto& s = z.string;
    d.add(s.excitationDb);
    if (!s.excitationDb.empty()) {
        for (const auto value : {s.gain, s.pole, s.zero, s.dispersion})
            d.add(value);
        for (const auto value : {s.order, s.stages, s.start})
            d.add(value);
        for (const auto& dip : s.dips)
            for (const auto value : {dip.hz, dip.q, dip.db})
                d.add(value);
        d.add(s.bodyEdges);
        d.add(s.bodyDb);
    }
    return d.value();
}
void saveWav(const std::string& path, const std::vector<float>& samples, int channels, int rate) {
    const auto size = std::uint32_t(samples.size() * sizeof(float));
    std::vector<unsigned char> head;
    const auto text = [&](const char* s) { head.insert(head.end(), s, s + 4); };
    const auto number = [&](std::uint32_t value, int bytes) {
        for (int i = 0; i < bytes; ++i)
            head.push_back(static_cast<unsigned char>(value >> (8 * i) & 0xff));
    };
    text("RIFF");
    number(36 + size, 4);
    text("WAVE");
    text("fmt ");
    number(16, 4);
    number(3, 2);
    number(std::uint32_t(channels), 2);
    number(std::uint32_t(rate), 4);
    number(std::uint32_t(rate * channels * 4), 4);
    number(std::uint32_t(channels * 4), 2);
    number(32, 2);
    text("data");
    number(size, 4);
    Bytes bytes;
    for (const auto c : head)
        bytes.push_back(std::byte(c));
    const auto data = std::as_bytes(std::span(samples));
    bytes.insert(bytes.end(), data.begin(), data.end());
    save(path, bytes);
}
Values valuesOf(std::span<const std::string> arguments, Values values) {
    for (const auto& argument : arguments) {
        const auto equal = argument.find('=');
        if (equal == std::string::npos || !values.contains(argument.substr(0, equal)))
            fail("unknown argument " + argument);
        values[argument.substr(0, equal)] = std::stod(argument.substr(equal + 1));
    }
    return values;
}
const std::vector<std::pair<const char*, float cydsp::SoundModelSettings::*>> settingNames{
    {"harmonics", &cydsp::SoundModelSettings::harmonics},
    {"noise", &cydsp::SoundModelSettings::noise},
    {"attack", &cydsp::SoundModelSettings::attack},
    {"brightness", &cydsp::SoundModelSettings::brightness},
    {"formant", &cydsp::SoundModelSettings::formant},
    {"inharmonicity", &cydsp::SoundModelSettings::inharmonicity},
    {"pitchCurve", &cydsp::SoundModelSettings::pitchCurve},
    {"speed", &cydsp::SoundModelSettings::speed},
    {"releaseSeconds", &cydsp::SoundModelSettings::releaseSeconds},
    {"noisePitch", &cydsp::SoundModelSettings::noisePitch},
    {"attackPitch", &cydsp::SoundModelSettings::attackPitch},
    {"velocityDb", &cydsp::SoundModelSettings::velocityDb},
    {"velocityBrightness", &cydsp::SoundModelSettings::velocityBrightness}};
void render(const std::string& from, const std::string& to, std::span<const std::string> rest) {
    Values v{{"note", 60},    {"velocity", .8}, {"seconds", 2}, {"held", 1},       {"rate", 48000},
             {"channels", 2}, {"block", 512},   {"pitch", 1},   {"partials", 1024}};
    for (const auto& [name, member] : settingNames)
        v[name] = double(cydsp::SoundModelSettings{}.*member);
    v = valuesOf(rest, v);
    cydsp::SoundModelSettings settings;
    for (const auto& [name, member] : settingNames)
        settings.*member = float(v[name]);
    const auto model = modelOf(from);
    cyasm::Instrument instrument;
    cyasm::InstrumentConfig config;
    config.voices = 1;
    config.maximumPartials = std::clamp<std::size_t>(
        std::min(model.sound->partials(), std::size_t(v["partials"])), 1, 1024);
    ok(instrument.prepare(v["rate"], config), "prepare");
    ok(instrument.setModel(model.sound), "model");
    ok(instrument.setSettings(settings), "settings");
    const auto frames = std::size_t(std::llround(v["seconds"] * v["rate"])),
               held = std::size_t(std::llround(v["held"] * v["rate"])),
               blockFrames = std::size_t(v["block"]), channels = std::size_t(v["channels"]);
    if (!blockFrames || !channels || channels > 2)
        fail("block or channels");
    std::array<std::vector<float>, 2> one{std::vector<float>(blockFrames),
                                          std::vector<float>(blockFrames)};
    const std::array<float*, 2> out{one[0].data(), one[1].data()};
    std::vector<float> all;
    for (std::size_t done = 0; done < frames;) {
        const auto count = std::min(blockFrames, frames - done);
        std::vector<cyasm::Event> events;
        if (!done) {
            events.push_back(cyasm::Event::noteOn(0, 0, v["note"], v["velocity"]));
            events.push_back(cyasm::Event::pitch(0, 0, v["pitch"]));
        }
        if (held >= done && held < done + count)
            events.push_back(cyasm::Event::noteOff(held - done, 0));
        ok(instrument.process(cyasm::AudioBlock<float>(out.data(), channels, count), events),
           "process");
        for (std::size_t i = 0; i < count; ++i)
            for (std::size_t ch = 0; ch < channels; ++ch)
                all.push_back(one[ch][i]);
        done += count;
    }
    saveWav(to, all, int(channels), int(v["rate"]));
}
// The time that blocks of 512 take, in percent of the time that they last, notes held. Those where
// the notes start, all at once, are counted apart: at first, then each time that one has ended.
void measure(const std::string& from, std::span<const std::string> rest) {
    auto v = valuesOf(
        rest, {{"note", 60}, {"velocity", .8}, {"voices", 1}, {"seconds", 10}, {"partials", 1024}});
    constexpr double rate = 48000;
    constexpr std::size_t blockFrames = 512;
    const auto model = modelOf(from);
    const auto voices = std::size_t(v["voices"]);
    cyasm::Instrument instrument;
    cyasm::InstrumentConfig config;
    config.voices = voices;
    config.maximumPartials = std::clamp<std::size_t>(model.sound->partials(), 1, 1024);
    ok(instrument.prepare(rate, config), "prepare");
    ok(instrument.setModel(model.sound), "model");
    instrument.setPartialLimit(std::size_t(v["partials"]));
    std::array<float, blockFrames> left{}, right{};
    const std::array<float*, 2> out{left.data(), right.data()};
    std::vector<cyasm::Event> events;
    for (std::size_t i = 0; i < voices; ++i)
        events.push_back(cyasm::Event::noteOn(0, int(i), std::min(127., v["note"] + double(i % 12)),
                                              v["velocity"]));
    std::vector<double> times, starts;
    for (int i = 0; i < int(v["seconds"] * rate / double(blockFrames)); ++i) {
        const bool start = instrument.activeNotes() < voices;
        const auto before = std::chrono::steady_clock::now();
        ok(instrument.process(cyasm::AudioBlock<float>(out.data(), 2, blockFrames),
                              start ? std::span<const cyasm::Event>(events)
                                    : std::span<const cyasm::Event>()),
           "process");
        const std::chrono::duration<double> taken = std::chrono::steady_clock::now() - before;
        (start ? starts : times).push_back(taken.count() * rate / double(blockFrames) * 100);
    }
    ok(times.empty() ? Status::invalid_argument : Status::ok, "a longer measure");
    std::ranges::sort(times);
    std::ranges::sort(starts);
    std::printf("{\"voices\": %zu, \"partials\": %zu, \"medianPercent\": %.4f, "
                "\"p99Percent\": %.4f, \"maxPercent\": %.4f, \"startPercent\": %.4f, "
                "\"starts\": %zu, \"blocks\": %zu}\n",
                voices, model.sound->partials(), times[times.size() / 2],
                times[times.size() * 99 / 100], times.back(), starts[starts.size() / 2],
                starts.size(), times.size());
}
int run(std::span<const std::string> a) {
    const auto command = a.empty() ? std::string() : a[0];
    if (command == "check" && a.size() > 1) {
        int refused = 0;
        for (const auto& path : a.subspan(1)) {
            const auto file = bytesOf(path);
            cyasm::Model model;
            const auto status = cyasm::readModel(file, model);
            if (status == Status::ok)
                std::printf("ok %zu zones, %zu partials, %zu bytes: %s\n",
                            model.sound->zones().size(), model.sound->partials(), file.size(),
                            model.info.name.c_str());
            else
                std::printf("refused, %s\n", std::string(cyasm::readErrorText(status)).c_str());
            refused += status != Status::ok;
        }
        return refused ? 1 : 0;
    }
    if (command == "digest" && a.size() == 2) {
        const auto model = modelOf(a[1]);
        for (const auto& zone : model.sound->zones())
            std::printf("%08x\n", digestOf(zone));
        return 0;
    }
    if (command == "rewrite" && (a.size() == 3 || (a.size() == 4 && a[3] == "rounded"))) {
        const auto model = modelOf(a[1]);
        Bytes file;
        ok(cyasm::writeModel(model.info, *model.sound, file, {a.size() == 4}), "write");
        save(a[2], file);
        return 0;
    }
    if (command == "render" && a.size() >= 3) {
        render(a[1], a[2], a.subspan(3));
        return 0;
    }
    if (command == "measure" && a.size() >= 2) {
        measure(a[1], a.subspan(2));
        return 0;
    }
    std::fprintf(stderr, "cyasm_tool check | digest | rewrite | render | measure\n");
    return 2;
}
} // namespace
#if defined(_WIN32)
// Paths in any alphabet.
int wmain(int count, wchar_t** arguments) {
    std::vector<std::string> a;
    for (int i = 1; i < count; ++i) {
        const auto utf8 = std::filesystem::path(arguments[i]).u8string();
        a.emplace_back(utf8.begin(), utf8.end());
    }
#else
int main(int count, char** arguments) {
    const std::vector<std::string> a(arguments + 1, arguments + count);
#endif
    try {
        return run(a);
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
