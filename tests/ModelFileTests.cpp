// The .cyasm file: what is written is read back, what is damaged is refused.
#include "TestTools.h"
#include <array>
#include <random>
namespace cyasmtest {
namespace {
using Bytes = std::vector<std::byte>;
const cyasm::ModelInfo info{"Clavecin d'été", "Made in this test", "CC0-1.0"};
bool same(const SoundModelZone& a, const SoundModelZone& b) {
    const auto& s = a.string;
    const auto& t = b.string;
    const bool dips = std::ranges::equal(s.dips, t.dips, [](const auto& x, const auto& y) {
        return x.hz == y.hz && x.q == y.q && x.db == y.db;
    });
    return a.rootNote == b.rootNote && a.f0 == b.f0 && a.velocity == b.velocity &&
           a.gain == b.gain && a.frameSeconds == b.frameSeconds && a.frames == b.frames &&
           a.keyFrames == b.keyFrames && a.inharmonicity == b.inharmonicity &&
           a.ratios == b.ratios && a.onset == b.onset && a.harmonicCount == b.harmonicCount &&
           a.harmonics == b.harmonics && a.bandCount == b.bandCount &&
           a.noiseEdges == b.noiseEdges && a.noise == b.noise && a.pitchCents == b.pitchCents &&
           a.stereoFrames == b.stereoFrames && a.partialLeft == b.partialLeft &&
           a.partialRight == b.partialRight && a.phaseCos == b.phaseCos &&
           a.phaseSin == b.phaseSin && a.noiseLeft == b.noiseLeft && a.noiseRight == b.noiseRight &&
           a.noiseCoherence == b.noiseCoherence && a.headLeft == b.headLeft &&
           a.headRight == b.headRight && a.headPhase == b.headPhase && a.headRate == b.headRate &&
           a.headFade == b.headFade && a.attack == b.attack && a.attackRate == b.attackRate &&
           a.attackGain == b.attackGain && a.loopStart == b.loopStart && a.loopEnd == b.loopEnd &&
           a.release == b.release && s.gain == t.gain && s.pole == t.pole && s.zero == t.zero &&
           s.order == t.order && s.dispersion == t.dispersion && s.stages == t.stages &&
           s.start == t.start && dips && s.excitationDb == t.excitationDb &&
           s.bodyEdges == t.bodyEdges && s.bodyDb == t.bodyDb;
}
bool same(const SoundModel& a, const SoundModel& b) {
    return std::ranges::equal(a.zones(), b.zones(),
                              [](const auto& x, const auto& y) { return same(x, y); });
}
Bytes written(const SoundModel& model, bool rounded = false) {
    Bytes file;
    ok(cyasm::writeModel(info, model, file, {rounded}), "write a model");
    return file;
}
cyasm::Model read(const Bytes& file) {
    cyasm::Model model;
    ok(cyasm::readModel(file, model), "read a model");
    return model;
}
// Written apart from the library's: four bits at a time.
std::uint32_t crc(const Bytes& file) {
    std::array<std::uint32_t, 16> table{};
    for (std::uint32_t i = 0; i < 16; ++i) {
        table[i] = i;
        for (int bit = 0; bit < 4; ++bit)
            table[i] = table[i] & 1 ? 0xedb88320u ^ (table[i] >> 1) : table[i] >> 1;
    }
    auto c = ~0u;
    for (std::size_t i = 0; i < file.size(); ++i) {
        if (i >= 20 && i < 24)
            continue;
        c ^= std::uint32_t(file[i]);
        c = table[c & 15] ^ (c >> 4);
        c = table[c & 15] ^ (c >> 4);
    }
    return ~c;
}
void put(Bytes& file, std::size_t at, std::uint32_t value) {
    for (std::size_t i = 0; i < 4; ++i)
        file[at + i] = std::byte(value >> (8 * i) & 0xff);
}
// Refused with this status, with a sentence, and nothing changed.
void refused(const Bytes& file, Status expected, const std::string& what) {
    static const auto kept = created({heldZone(60, .5f)});
    cyasm::Model model{{"kept", "", ""}, kept};
    const auto status = cyasm::readModel(file, model);
    require(status == expected, what + ": status " + std::to_string(int(status)));
    require(model.sound == kept && model.info.name == "kept", what + " changed the model");
    require(cyasm::readErrorText(status) != "Unknown error", what + " has no sentence");
}
void readBack() {
    const auto model = created(richZones());
    const auto file = written(*model);
    const auto again = read(file);
    require(same(*model, *again.sound), "a model changed in its file");
    require(again.info.name == info.name && again.info.origin == info.origin &&
                again.info.licence == info.licence,
            "the texts changed in the file");
    require(written(*again.sound) == file, "a model read is not written as it was");
    cyasm::Model none;
    ok(cyasm::readModel(written(*created({SoundModelZone{.frames = 1}})), none), "an empty zone");
}
// Rounded once, a model stays the same, and its tables take few bits.
void rounded() {
    const auto model = created(richZones());
    const auto exact = written(*model), small = written(*model, true);
    require(small.size() * 2 < exact.size(),
            "rounding does not make the file smaller: " + std::to_string(exact.size()) + " to " +
                std::to_string(small.size()));
    const auto again = read(small);
    require(written(*again.sound) == small, "a rounded model is not written as it was");
    for (std::size_t i = 0; i < model->zones().size(); ++i) {
        const auto& a = model->zones()[i].harmonics;
        const auto& b = again.sound->zones()[i].harmonics;
        for (std::size_t j = 0; j < a.size(); ++j)
            require(std::abs(a[j] - b[j]) <= a[j] * .0059 + 1.01e-6, "a level moved too much");
    }
}
// Extreme numbers, any count of rows and columns.
void anyTable() {
    std::mt19937 random(5);
    for (int turn = 0; turn < 300; ++turn) {
        SoundModelZone z;
        z.frames = 1 + int(random() % 40);
        z.harmonicCount = int(random() % 9);
        const auto spread = 1 + int(random() % 2400);
        for (int i = 0; i < z.frames * z.harmonicCount; ++i) {
            const auto n = -1200 + int(random() % unsigned(spread));
            z.harmonics.push_back(n == -1200 ? 0.f : float(std::pow(10., n / 200.)));
        }
        for (int i = 0; i < z.frames; ++i)
            z.pitchCents.push_back(float((int(random() % 960001) - 480000) / 100.));
        for (int i = 0; i < int(random() % 50); ++i)
            z.headLeft.push_back(float(int(random() % 65536) - 32768) * .001f);
        const auto model = created({z});
        const auto file = written(*model);
        require(same(*model, *read(file).sound), "a table changed in its file");
    }
}
void damaged() {
    const auto model = created(richZones());
    const auto file = written(*model, true);
    refused({}, Status::unsupported_format, "nothing");
    refused(Bytes(100, std::byte('R')), Status::unsupported_format, "another file");
    for (std::size_t size = 1; size < file.size(); size += size < 200 ? 1 : 37)
        refused({file.begin(), file.begin() + std::ptrdiff_t(size)}, Status::end_of_stream,
                "a file cut at " + std::to_string(size));
    auto longer = file;
    longer.push_back({});
    refused(longer, Status::io_error, "a longer file");
    auto newer = file;
    put(newer, 8, 2);
    put(newer, 20, crc(newer));
    refused(newer, Status::incompatible_version, "a newer version");
    // At random: one bit, a few bytes, a hole, a swap.
    std::mt19937 random(11);
    static const auto kept = created({heldZone(60, .5f)});
    for (int turn = 0; turn < 20000; ++turn) {
        auto bad = file;
        const auto at = random() % bad.size();
        switch (random() % 4) {
        case 0:
            bad[at] ^= std::byte(1u << random() % 8);
            break;
        case 1:
            for (unsigned i = 0; i < 1 + random() % 8; ++i)
                bad[random() % bad.size()] = std::byte(random() & 0xff);
            break;
        case 2:
            std::fill_n(bad.begin() + std::ptrdiff_t(at),
                        std::min<std::size_t>(bad.size() - at, 1 + random() % 64), std::byte{});
            break;
        default:
            bad.erase(bad.begin() + std::ptrdiff_t(at));
        }
        if (bad == file)
            continue;
        cyasm::Model result{{}, kept};
        require(cyasm::readModel(bad, result) != Status::ok, "a damaged file was read");
        require(result.sound == kept, "a damaged file changed the model");
    }
}
// Wrong numbers under a right check: refused, or read as a model that plays.
void forged() {
    const auto file = written(*created(richZones()), true);
    std::mt19937 random(12);
    std::vector<float> left(512), right(512);
    const std::array<float*, 2> out{left.data(), right.data()};
    int read = 0;
    for (int turn = 0; turn < 20000; ++turn) {
        auto bad = file;
        for (unsigned i = 0; i < 1 + random() % 3; ++i)
            bad[24 + random() % (bad.size() - 24)] =
                random() % 3 ? std::byte(random() & 0xff) : std::byte(0xff * (random() & 1));
        put(bad, 20, crc(bad));
        cyasm::Model result;
        if (cyasm::readModel(bad, result) != Status::ok)
            continue;
        if (++read % 40)
            continue;
        cydsp::SoundModelVoice voice;
        ok(voice.prepare(rate), "prepare a voice");
        ok(voice.start(*result.sound, {}, double(30 + random() % 60), .7), "play a forged model");
        for (int block = 0; block < 20; ++block)
            ok(voice.render(AudioBlock<float>(out.data(), 2, 512)), "render a forged model");
    }
    require(read > 100, "no forged file was read: the test tells nothing");
}
} // namespace
void fileTests() {
    readBack();
    rounded();
    anyTable();
}
void damagedFileTests() {
    damaged();
}
void forgedFileTests() {
    forged();
}
} // namespace cyasmtest
