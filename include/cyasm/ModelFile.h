#pragma once
#include <cstddef>
#include <cstdint>
#include <cydsp/synthesis/SoundModel.h>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>
namespace cyasm {
using cydsp::Status;
// What a model is and where it comes from, in UTF-8.
struct ModelInfo {
    std::string name;
    std::string origin;  // The recordings it was made from.
    std::string licence; // The sound's, not the library's: an SPDX name when it has one.
};
struct Model {
    ModelInfo info;
    std::shared_ptr<const cydsp::SoundModel> sound;
};
// The one version that this library writes and reads. docs/Format.fr.md describes it.
inline constexpr std::uint32_t modelFileVersion = 1;
// A .cyasm file already in memory. On any error `result` is untouched, and readErrorText() says
// why. It allocates: not for the audio thread.
[[nodiscard]] Status readModel(std::span<const std::byte> file, Model& result) noexcept;
[[nodiscard]] std::string_view readErrorText(Status) noexcept;
struct ModelWriteOptions {
    // Levels to a tenth of a decibel, pitch to a hundredth of a cent, sounds to 16 bits: a file
    // several times smaller. Without it, only tables that lose nothing are packed so: those of
    // an analysis are.
    bool rounded = false;
};
// The bytes of a .cyasm file. On any error `result` is untouched.
[[nodiscard]] Status writeModel(const ModelInfo&, const cydsp::SoundModel&,
                                std::vector<std::byte>& result,
                                const ModelWriteOptions& = {}) noexcept;
} // namespace cyasm
