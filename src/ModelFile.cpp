// docs/Format.fr.md describes the file. python/cyasm/model_file.py writes the same bytes.
#include "cyasm/ModelFile.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <limits>
#include <optional>
#include <type_traits>
#include <utility>
namespace cyasm {
namespace {
using cydsp::SoundModel;
using cydsp::SoundModelZone;
using Bytes = std::vector<std::byte>;
using Floats = std::vector<float>;
constexpr std::array<unsigned char, 8> signature{0x89, 'C', 'y', 'A', 'S', 'M', '\r', '\n'};
constexpr std::size_t versionAt = 8, sizeAt = 12, checkAt = 20, headerBytes = 24;
constexpr std::size_t blockRows = 8, highestOrder = 3;

// ---- Tables of floats kept as whole numbers
// What the number of a cell stands for. The values are those of the file.
enum class Unit : std::uint8_t {
    raw,       // No number: the floats themselves.
    amplitude, // Tenths of a decibel, 10^(n/200). -1200 and under: 0.
    power,     // Tenths of a decibel, 10^(n/100). -2000 and under: 0.
    hundredth, // n/100.
    tenth,     // n/10.
    sides,     // Tenths of a decibel of the right side over the left one.
    scaled     // n times one factor for the table.
};
constexpr int silentAmplitude = -1200, silentPower = -2000;
constexpr int loudestAmplitude = 1200, loudestPower = 600, widestSides = 1200;
struct Range {
    int low = 0, high = 0;
};
constexpr Range rangeOf(Unit unit) noexcept {
    switch (unit) {
    case Unit::amplitude:
        return {silentAmplitude, loudestAmplitude};
    case Unit::power:
        return {silentPower, loudestPower};
    case Unit::sides:
        return {-widestSides, widestSides};
    default:
        return {-(1 << 24), 1 << 24}; // Whole floats.
    }
}
float valueOf(Unit unit, int n) noexcept {
    switch (unit) {
    case Unit::amplitude:
        return n <= silentAmplitude ? 0.f : float(std::pow(10., n / 200.));
    case Unit::power:
        return n <= silentPower ? 0.f : float(std::pow(10., n / 100.));
    case Unit::hundredth:
        return float(n / 100.);
    default:
        return float(n / 10.);
    }
}
double numberOf(Unit unit, float value) noexcept {
    switch (unit) {
    case Unit::amplitude:
        return value > 0 ? 200 * std::log10(double(value)) : silentAmplitude;
    case Unit::power:
        return value > 0 ? 100 * std::log10(double(value)) : silentPower;
    case Unit::hundredth:
        return double(value) * 100;
    default:
        return double(value) * 10;
    }
}
// The gains of both sides: of amplitudes whose mean square is 1, or of powers whose mean is 1.
std::pair<float, float> sidesOf(int n, bool powers) noexcept {
    const auto ratio = std::pow(10., n / (powers ? 100. : 200.));
    const auto left = powers ? 2 / (1 + ratio) : std::sqrt(2 / (1 + ratio * ratio));
    return {float(left), float(left * ratio)};
}
// Every value of a unit whose range is short, computed once a file.
class Values {
  public:
    explicit Values(Unit unit) : low_(rangeOf(unit).low) {
        for (int n = low_; n <= rangeOf(unit).high; ++n)
            values_.push_back(valueOf(unit, n));
    }
    [[nodiscard]] float operator[](int n) const noexcept {
        return values_[std::size_t(n - low_)];
    }

  private:
    int low_;
    Floats values_;
};
struct Units {
    Values amplitude{Unit::amplitude}, power{Unit::power};
    [[nodiscard]] float operator()(Unit unit, int n) const noexcept {
        return unit == Unit::amplitude ? amplitude[n]
               : unit == Unit::power   ? power[n]
                                       : valueOf(unit, n);
    }
};

// ---- Whole numbers in few bits
// Each column is predicted from its former rows by `order` differences. What is left, its sign in
// the lowest bit, is written by blocks of rows, each column of a block in as many bits as its
// largest number needs. A width takes 5 bits: 31 stands for 32.
constexpr std::uint32_t folded(std::uint32_t difference) noexcept {
    return (difference << 1) ^ (difference >> 31 ? ~0u : 0u);
}
constexpr std::uint32_t unfolded(std::uint32_t n) noexcept {
    return (n >> 1) ^ (n & 1 ? ~0u : 0u);
}
constexpr unsigned writtenWidth(unsigned bits) noexcept {
    return bits < 31 ? bits : 31;
}
constexpr unsigned bitsOf(unsigned width) noexcept {
    return width < 31 ? width : 32;
}
std::size_t blocksOf(std::size_t rows) noexcept {
    return (rows + blockRows - 1) / blockRows;
}
void difference(std::vector<std::uint32_t>& cells, std::size_t columns) noexcept {
    for (auto i = cells.size(); i-- > columns;)
        cells[i] -= cells[i - columns];
}
void accumulate(std::vector<std::uint32_t>& cells, std::size_t columns) noexcept {
    for (auto i = columns; i < cells.size(); ++i)
        cells[i] += cells[i - columns];
}
std::vector<std::uint8_t> widthsOf(const std::vector<std::uint32_t>& cells, std::size_t columns) {
    const auto rows = cells.size() / columns;
    std::vector<std::uint8_t> widths(blocksOf(rows) * columns);
    for (std::size_t i = 0; i < cells.size(); ++i) {
        auto& width = widths[i / columns / blockRows * columns + i % columns];
        width =
            std::max(width, std::uint8_t(writtenWidth(unsigned(std::bit_width(folded(cells[i]))))));
    }
    return widths;
}
std::size_t rowsOfBlock(std::size_t block, std::size_t rows) noexcept {
    return std::min(blockRows, rows - block * blockRows);
}
std::uint64_t bitCount(const std::vector<std::uint8_t>& widths, std::size_t rows,
                       std::size_t columns) noexcept {
    std::uint64_t bits = 0;
    for (std::size_t i = 0; i < widths.size(); ++i)
        bits += std::uint64_t(bitsOf(widths[i])) * rowsOfBlock(i / columns, rows);
    return bits;
}

// ---- Bytes, little-endian on any machine
std::uint32_t checkOf(std::span<const std::byte> file) noexcept {
    static constexpr auto table = [] {
        std::array<std::uint32_t, 256> made{};
        for (std::uint32_t i = 0; i < 256; ++i) {
            auto c = i;
            for (int bit = 0; bit < 8; ++bit)
                c = c & 1 ? 0xedb88320u ^ (c >> 1) : c >> 1;
            made[i] = c;
        }
        return made;
    }();
    auto c = ~0u;
    const auto add = [&](std::span<const std::byte> bytes) {
        for (const auto b : bytes)
            c = table[(c ^ std::uint32_t(b)) & 0xff] ^ (c >> 8);
    };
    add(file.first(checkAt));
    add(file.subspan(headerBytes));
    return ~c;
}
template <class T> void store(std::byte* at, T value) noexcept {
    for (std::size_t i = 0; i < sizeof(T); ++i)
        at[i] = std::byte(value >> (8 * i) & 0xff);
}
template <class T> T load(const std::byte* at) noexcept {
    T value = 0;
    for (std::size_t i = 0; i < sizeof(T); ++i)
        value |= T(T(at[i]) << (8 * i));
    return value;
}
class Writer {
  public:
    explicit Writer(bool rounded) : rounded_(rounded) {}
    Bytes bytes;
    template <class T> void number(T value) {
        if constexpr (std::is_floating_point_v<T>)
            number(std::bit_cast<std::uint32_t>(float(value)));
        else {
            const auto at = bytes.size();
            bytes.resize(at + sizeof(T));
            store(bytes.data() + at, std::make_unsigned_t<T>(value));
        }
    }
    void size(std::size_t count) {
        if (count > std::numeric_limits<std::uint32_t>::max())
            throw std::bad_alloc();
        number(std::uint32_t(count));
    }
    void text(const std::string& s) {
        size(s.size());
        const auto from = std::as_bytes(std::span(s));
        bytes.insert(bytes.end(), from.begin(), from.end());
    }
    void floats(const Floats& values) {
        for (const auto value : values)
            number(value);
    }
    void list(const Floats& values) {
        size(values.size());
        floats(values);
    }
    void packed(std::vector<std::uint32_t> cells, std::size_t columns) {
        if (cells.empty())
            return;
        const auto rows = cells.size() / columns;
        // The order that takes the fewest bits.
        auto best = cells;
        std::size_t order = 0;
        auto widths = widthsOf(cells, columns);
        auto bits = bitCount(widths, rows, columns);
        for (std::size_t tried = 1; tried <= highestOrder; ++tried) {
            difference(cells, columns);
            auto its = widthsOf(cells, columns);
            if (const auto count = bitCount(its, rows, columns); count < bits) {
                bits = count;
                order = tried;
                best = cells;
                widths = std::move(its);
            }
        }
        number(std::uint8_t(order));
        for (const auto width : widths)
            put(width, 5);
        flush();
        for (std::size_t block = 0; block < blocksOf(rows); ++block)
            for (std::size_t column = 0; column < columns; ++column)
                for (std::size_t row = 0; row < rowsOfBlock(block, rows); ++row)
                    put(folded(best[(block * blockRows + row) * columns + column]),
                        bitsOf(widths[block * columns + column]));
        flush();
    }
    void frames(const std::vector<int>& values) {
        size(values.size());
        packed({values.begin(), values.end()}, 1);
    }
    void unit(Unit u) {
        number(std::uint8_t(u));
    }
    // As numbers when nothing is lost, or when it does not matter; else as they are.
    void table(const Floats& values, std::size_t columns, Unit wanted) {
        const auto range = rangeOf(wanted);
        std::vector<std::uint32_t> cells;
        cells.reserve(values.size());
        for (const auto value : values) {
            const auto n = int(std::lround(
                std::clamp(numberOf(wanted, value), double(range.low), double(range.high))));
            if (!rounded_ && units_(wanted, n) != value) {
                unit(Unit::raw);
                return floats(values);
            }
            cells.push_back(std::uint32_t(n));
        }
        unit(wanted);
        packed(std::move(cells), columns);
    }
    void sides(const Floats& left, const Floats& right, std::size_t columns, bool powers) {
        std::vector<std::uint32_t> cells;
        cells.reserve(left.size());
        for (std::size_t i = 0; i < left.size(); ++i) {
            const auto ratio =
                std::log10(std::max(1e-30, double(right[i])) / std::max(1e-30, double(left[i])));
            const auto n = int(std::lround(std::clamp(ratio * (powers ? 100 : 200),
                                                      -double(widestSides), double(widestSides))));
            // Rounding keeps the balance, not a level that is not in these gains: never then.
            const auto gains = sidesOf(n, powers);
            const auto near = [&](float a, float b) {
                return rounded_ ? std::abs(a - b) <= .02f : a == b;
            };
            if (!near(gains.first, left[i]) || !near(gains.second, right[i])) {
                unit(Unit::raw);
                floats(left);
                return floats(right);
            }
            cells.push_back(std::uint32_t(n));
        }
        unit(Unit::sides);
        packed(std::move(cells), columns);
    }
    // Sound, from 16-bit samples when it comes from there.
    void sound(const Floats& left, const Floats& right) {
        const std::size_t channels = right.empty() ? 1 : 2;
        float peak = 0;
        for (const auto* side : {&left, &right})
            for (const auto value : *side)
                peak = std::max(peak, std::abs(value));
        const auto guess = peak / 32767;
        std::vector<std::uint32_t> cells(left.size() * channels);
        const auto fits = [&](float factor) {
            for (std::size_t i = 0; i < cells.size(); ++i) {
                const auto value = (i % channels ? right : left)[i / channels];
                const auto n = int(std::lround(double(value) / double(factor)));
                if (!rounded_ && float(n) * factor != value)
                    return false;
                cells[i] = std::uint32_t(n);
            }
            return true;
        };
        if (guess >= std::numeric_limits<float>::min())
            for (const auto factor : {guess, std::nextafter(guess, 0.f),
                                      std::nextafter(guess, std::numeric_limits<float>::max())})
                if (fits(factor)) {
                    unit(Unit::scaled);
                    number(factor);
                    return packed(std::move(cells), channels);
                }
        unit(Unit::raw);
        floats(left);
        floats(right);
    }

  private:
    void put(std::uint32_t value, unsigned count) {
        waiting_ |= std::uint64_t(value) << held_;
        for (held_ += count; held_ >= 8; held_ -= 8, waiting_ >>= 8)
            bytes.push_back(std::byte(waiting_ & 0xff));
    }
    void flush() {
        if (held_)
            bytes.push_back(std::byte(waiting_ & 0xff));
        waiting_ = held_ = 0;
    }
    Units units_;
    std::uint64_t waiting_ = 0;
    unsigned held_ = 0;
    bool rounded_;
};
void write(Writer& w, const SoundModelZone& z) {
    w.number(std::int32_t(z.rootNote));
    for (const auto value : {z.f0, z.velocity, z.gain, z.frameSeconds, z.inharmonicity, z.onset})
        w.number(value);
    for (const auto value :
         {z.frames, z.loopStart, z.loopEnd, z.release, z.harmonicCount, z.bandCount})
        w.number(std::int32_t(value));
    const auto partials = std::size_t(z.harmonicCount), bands = std::size_t(z.bandCount);
    w.frames(z.keyFrames);
    w.list(z.ratios);
    w.list(z.noiseEdges);
    w.table(z.harmonics, partials, Unit::amplitude);
    w.table(z.noise, bands, Unit::power);
    w.size(z.pitchCents.size());
    w.table(z.pitchCents, 1, Unit::hundredth);
    // The sides.
    w.frames(z.stereoFrames);
    w.number(std::uint8_t(!z.partialLeft.empty()));
    if (!z.partialLeft.empty()) {
        w.sides(z.partialLeft, z.partialRight, partials, false);
        w.floats(z.phaseCos);
        w.floats(z.phaseSin);
    }
    w.number(std::uint8_t(!z.noiseLeft.empty()));
    if (!z.noiseLeft.empty()) {
        w.sides(z.noiseLeft, z.noiseRight, bands, true);
        w.floats(z.noiseCoherence);
    }
    // The first moments.
    w.size(z.headLeft.size());
    if (!z.headLeft.empty()) {
        w.number(std::uint8_t(z.headRight.empty() ? 1 : 2));
        w.number(z.headRate);
        w.number(std::int32_t(z.headFade));
        w.list(z.headPhase);
        w.sound(z.headLeft, z.headRight);
    }
    w.size(z.attack.size());
    if (!z.attack.empty()) {
        w.number(z.attackRate);
        w.number(z.attackGain);
        w.sound(z.attack, {});
    }
    // The string.
    const auto& s = z.string;
    w.size(s.excitationDb.size());
    if (s.excitationDb.empty())
        return;
    for (const auto value : {s.gain, s.pole, s.zero, s.dispersion})
        w.number(value);
    for (const auto value : {s.order, s.stages, s.start})
        w.number(std::int32_t(value));
    w.size(s.dips.size());
    for (const auto& dip : s.dips)
        for (const auto value : {dip.hz, dip.q, dip.db})
            w.number(value);
    w.table(s.excitationDb, 1, Unit::tenth);
    w.list(s.bodyEdges);
    w.size(s.bodyDb.size());
    w.table(s.bodyDb, 1, Unit::tenth);
}

// ---- Reading
// Thrown and caught here: what a file holds is not a model.
struct Refused {};
class Reader {
  public:
    explicit Reader(std::span<const std::byte> bytes) : left_(bytes) {}
    [[nodiscard]] bool finished() const noexcept {
        return left_.empty();
    }
    std::span<const std::byte> take(std::uint64_t count) {
        if (count > left_.size())
            throw Refused{};
        const auto taken = left_.first(std::size_t(count));
        left_ = left_.subspan(std::size_t(count));
        return taken;
    }
    template <class T> T number() {
        if constexpr (std::is_floating_point_v<T>)
            return std::bit_cast<float>(number<std::uint32_t>());
        else
            return T(load<std::make_unsigned_t<T>>(take(sizeof(T)).data()));
    }
    // Of things that take a byte at least each: no more than what is left.
    std::size_t size() {
        const auto count = number<std::uint32_t>();
        if (count > left_.size())
            throw Refused{};
        return count;
    }
    std::size_t upTo(std::uint32_t most) {
        const auto count = number<std::uint32_t>();
        if (count > most)
            throw Refused{};
        return count;
    }
    bool flag() {
        const auto value = number<std::uint8_t>();
        if (value > 1)
            throw Refused{};
        return value != 0;
    }
    std::string text() {
        const auto from = take(number<std::uint32_t>());
        std::string s(from.size(), '\0');
        std::ranges::transform(from, s.begin(), [](std::byte b) { return char(b); });
        return s;
    }
    Floats floats(std::uint64_t count) {
        const auto from = take(count * sizeof(float));
        Floats values(from.size() / sizeof(float));
        for (std::size_t i = 0; i < values.size(); ++i)
            values[i] = std::bit_cast<float>(load<std::uint32_t>(from.data() + i * sizeof(float)));
        return values;
    }
    Floats list() {
        return floats(number<std::uint32_t>());
    }
    // rows x columns numbers. Both are under 2^32: their product fits.
    std::vector<std::uint32_t> packed(std::size_t rows, std::size_t columns) {
        if (!rows || !columns)
            return {};
        const auto order = number<std::uint8_t>();
        if (order > highestOrder)
            throw Refused{};
        const auto fields = std::uint64_t(blocksOf(rows)) * columns;
        Bits narrow(take((fields * 5 + 7) / 8));
        std::vector<std::uint8_t> widths(static_cast<std::size_t>(fields));
        for (auto& width : widths)
            width = std::uint8_t(narrow.next(5));
        Bits bits(take((bitCount(widths, rows, columns) + 7) / 8));
        std::vector<std::uint32_t> cells(rows * columns);
        for (std::size_t block = 0; block < blocksOf(rows); ++block)
            for (std::size_t column = 0; column < columns; ++column) {
                const auto width = bitsOf(widths[block * columns + column]);
                for (std::size_t row = 0; row < rowsOfBlock(block, rows); ++row)
                    cells[(block * blockRows + row) * columns + column] =
                        unfolded(bits.next(width));
            }
        for (std::size_t i = 0; i < order; ++i)
            accumulate(cells, columns);
        return cells;
    }
    std::vector<int> frames(std::uint32_t most) {
        const auto cells = packed(upTo(most), 1);
        std::vector<int> values(cells.size());
        std::ranges::transform(cells, values.begin(), [](std::uint32_t n) { return int(n); });
        return values;
    }
    Unit unit(Unit other) {
        const auto value = number<std::uint8_t>();
        if (value != std::uint8_t(Unit::raw) && value != std::uint8_t(other))
            throw Refused{};
        return Unit(value);
    }
    Floats table(std::size_t rows, std::size_t columns, Unit wanted) {
        if (unit(wanted) == Unit::raw)
            return floats(std::uint64_t(rows) * columns);
        const auto cells = packed(rows, columns);
        const auto range = rangeOf(wanted);
        Floats values(cells.size());
        for (std::size_t i = 0; i < cells.size(); ++i)
            values[i] = units_(wanted, within(int(cells[i]), range));
        return values;
    }
    void sides(std::size_t rows, std::size_t columns, bool powers, Floats& left, Floats& right) {
        if (unit(Unit::sides) == Unit::raw) {
            left = floats(std::uint64_t(rows) * columns);
            right = floats(std::uint64_t(rows) * columns);
            return;
        }
        for (const auto cell : packed(rows, columns)) {
            const auto gains = sidesOf(within(int(cell), rangeOf(Unit::sides)), powers);
            left.push_back(gains.first);
            right.push_back(gains.second);
        }
    }
    void sound(std::size_t frames, std::size_t channels, Floats& left, Floats& right) {
        if (unit(Unit::scaled) == Unit::raw) {
            left = floats(frames);
            if (channels == 2)
                right = floats(frames);
            return;
        }
        const auto factor = number<float>();
        const auto cells = packed(frames, channels);
        for (std::size_t i = 0; i < cells.size(); ++i)
            (i % channels ? right : left)
                .push_back(float(within(int(cells[i]), rangeOf(Unit::scaled))) * factor);
    }

  private:
    class Bits {
      public:
        explicit Bits(std::span<const std::byte> from) noexcept : from_(from) {}
        std::uint32_t next(unsigned count) noexcept {
            while (held_ < count) {
                waiting_ |= std::uint64_t(from_[at_++]) << held_;
                held_ += 8;
            }
            const auto value = std::uint32_t(waiting_ & ((std::uint64_t(1) << count) - 1));
            waiting_ >>= count;
            held_ -= count;
            return value;
        }

      private:
        std::span<const std::byte> from_;
        std::size_t at_ = 0;
        std::uint64_t waiting_ = 0;
        unsigned held_ = 0;
    };
    static int within(int n, Range range) {
        if (n < range.low || n > range.high)
            throw Refused{};
        return n;
    }
    std::span<const std::byte> left_;
    Units units_;
};
// The counts, before the tables they give a size to. SoundModel::create() checks the rest.
constexpr std::uint32_t mostFrames = 1 << 26, mostPartials = 1024, mostBands = 4096;
SoundModelZone readZone(Reader& r) {
    SoundModelZone z;
    z.rootNote = r.number<std::int32_t>();
    for (auto* value : {&z.f0, &z.velocity, &z.gain, &z.frameSeconds, &z.inharmonicity, &z.onset})
        *value = r.number<float>();
    z.frames = int(r.upTo(mostFrames));
    for (auto* value : {&z.loopStart, &z.loopEnd, &z.release})
        *value = r.number<std::int32_t>();
    const auto partials = r.upTo(mostPartials), bands = r.upTo(mostBands);
    z.harmonicCount = int(partials);
    z.bandCount = int(bands);
    z.keyFrames = r.frames(mostFrames);
    const auto rows = z.keyFrames.empty() ? std::size_t(z.frames) : z.keyFrames.size();
    z.ratios = r.list();
    z.noiseEdges = r.list();
    z.harmonics = r.table(rows, partials, Unit::amplitude);
    z.noise = r.table(rows, bands, Unit::power);
    z.pitchCents = r.table(r.upTo(mostFrames), 1, Unit::hundredth);
    z.stereoFrames = r.frames(mostFrames);
    const auto sides = z.stereoFrames.size();
    if (r.flag()) {
        r.sides(sides, partials, false, z.partialLeft, z.partialRight);
        z.phaseCos = r.floats(partials);
        z.phaseSin = r.floats(partials);
    }
    if (r.flag()) {
        r.sides(sides, bands, true, z.noiseLeft, z.noiseRight);
        z.noiseCoherence = r.floats(bands);
    }
    if (const auto length = r.upTo(mostFrames)) {
        const auto channels = r.number<std::uint8_t>();
        if (channels != 1 && channels != 2)
            throw Refused{};
        z.headRate = r.number<float>();
        z.headFade = r.number<std::int32_t>();
        z.headPhase = r.list();
        r.sound(length, channels, z.headLeft, z.headRight);
    }
    if (const auto length = r.upTo(mostFrames)) {
        z.attackRate = r.number<float>();
        z.attackGain = r.number<float>();
        Floats other;
        r.sound(length, 1, z.attack, other);
    }
    if (const auto excited = r.upTo(mostPartials)) {
        auto& s = z.string;
        for (auto* value : {&s.gain, &s.pole, &s.zero, &s.dispersion})
            *value = r.number<float>();
        for (auto* value : {&s.order, &s.stages, &s.start})
            *value = r.number<std::int32_t>();
        s.dips.resize(r.size());
        for (auto& dip : s.dips)
            for (auto* value : {&dip.hz, &dip.q, &dip.db})
                *value = r.number<float>();
        s.excitationDb = r.table(excited, 1, Unit::tenth);
        s.bodyEdges = r.list();
        s.bodyDb = r.table(r.upTo(mostBands), 1, Unit::tenth);
    }
    return z;
}
} // namespace
std::string_view readErrorText(Status status) noexcept {
    switch (status) {
    case Status::ok:
        return "No error";
    case Status::unsupported_format:
        return "This is not a .cyasm sound model";
    case Status::incompatible_version:
        return "This sound model has a version that this CyASM does not know";
    case Status::end_of_stream:
        return "This sound model is cut short";
    case Status::io_error:
        return "This sound model is damaged";
    case Status::invalid_argument:
        return "This sound model holds values that cannot be played";
    case Status::allocation_failed:
        return "There is not enough memory for this sound model";
    default:
        return "Unknown error";
    }
}
Status readModel(std::span<const std::byte> file, Model& result) noexcept {
    const auto known = std::min(file.size(), signature.size());
    if (!known || !std::equal(file.begin(), file.begin() + std::ptrdiff_t(known), signature.begin(),
                              [](std::byte a, unsigned char b) { return a == std::byte(b); }))
        return Status::unsupported_format;
    // The version first: another one may have another header.
    if (file.size() < sizeAt)
        return Status::end_of_stream;
    if (load<std::uint32_t>(file.data() + versionAt) != modelFileVersion)
        return Status::incompatible_version;
    if (file.size() < headerBytes || file.size() < load<std::uint64_t>(file.data() + sizeAt))
        return Status::end_of_stream;
    if (file.size() != load<std::uint64_t>(file.data() + sizeAt) ||
        load<std::uint32_t>(file.data() + checkAt) != checkOf(file))
        return Status::io_error;
    try {
        Reader r(file.subspan(headerBytes));
        Model next;
        next.info.name = r.text();
        next.info.origin = r.text();
        next.info.licence = r.text();
        std::vector<SoundModelZone> zones;
        for (auto count = r.size(); count; --count)
            zones.push_back(readZone(r));
        if (!r.finished())
            return Status::invalid_argument;
        if (const auto status = SoundModel::create(std::move(zones), next.sound);
            status != Status::ok)
            return status;
        result = std::move(next);
        return Status::ok;
    } catch (const Refused&) {
        return Status::invalid_argument;
    } catch (...) {
        return Status::allocation_failed;
    }
}
Status writeModel(const ModelInfo& info, const SoundModel& model, std::vector<std::byte>& result,
                  const ModelWriteOptions& options) noexcept {
    try {
        Writer w(options.rounded);
        for (const auto c : signature)
            w.number(c);
        w.number(modelFileVersion);
        w.bytes.resize(headerBytes); // The size and the check, once they are known.
        for (const auto* text : {&info.name, &info.origin, &info.licence})
            w.text(*text);
        w.size(model.zones().size());
        for (const auto& zone : model.zones())
            write(w, zone);
        store(w.bytes.data() + sizeAt, std::uint64_t(w.bytes.size()));
        store(w.bytes.data() + checkAt, checkOf(w.bytes));
        result = std::move(w.bytes);
        return Status::ok;
    } catch (...) {
        return Status::allocation_failed;
    }
}
} // namespace cyasm
