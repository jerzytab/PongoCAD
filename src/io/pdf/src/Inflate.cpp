// The method of RFC 1951. Own code, as the ready ones either are one more
// library to deliver or cannot be told how much memory they may take.

#include <pongocad/io/pdf/Inflate.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>

namespace pongocad::io::pdf {

namespace {

constexpr int kMostBits = 15;
constexpr std::size_t kLiterals = 288;
constexpr std::size_t kDistances = 30;

/// Codes sorted by their lengths, which is all that is needed to read them.
struct Codes {
    std::array<std::uint16_t, kMostBits + 1> count{};
    std::array<std::uint16_t, kLiterals> symbol{};

    explicit Codes(std::span<const std::uint8_t> lengths) {
        for (const auto length : lengths) {
            ++count[length];
        }
        std::array<std::uint16_t, kMostBits + 2> start{};
        for (std::size_t i = 1; i <= kMostBits; ++i) {
            start[i + 1] = static_cast<std::uint16_t>(start[i] + count[i]);
        }
        for (std::size_t i = 0; i < lengths.size(); ++i) {
            if (lengths[i] != 0) {
                symbol[start[lengths[i]]++] = static_cast<std::uint16_t>(i);
            }
        }
    }
};

class Unpacker {
public:
    Unpacker(std::string_view in, std::size_t most) : in_{in}, most_{most} {}

    std::string run() {
        bool last = false;
        while (!last && !failed_) {
            last = bits(1) != 0;
            switch (bits(2)) {
                case 0: stored(); break;
                case 1: fixed(); break;
                case 2: dynamic(); break;
                default: failed_ = true;
            }
        }
        return std::move(out_);
    }

private:
    unsigned bits(unsigned count) {
        while (held_ < count) {
            if (at_ == in_.size()) {
                failed_ = true;
                return 0;
            }
            buffer_ |= static_cast<std::uint32_t>(static_cast<unsigned char>(in_[at_++])) << held_;
            held_ += 8;
        }
        const auto out = buffer_ & ((1U << count) - 1U);
        buffer_ >>= count;
        held_ -= count;
        return out;
    }

    /// kLiterals when there is no such code.
    std::size_t symbol(const Codes& codes) {
        int code = 0;
        int first = 0;
        int index = 0;
        for (std::size_t length = 1; length <= kMostBits && !failed_; ++length) {
            code |= static_cast<int>(bits(1));
            const int count = codes.count[length];
            if (code - first < count) {
                return codes.symbol[static_cast<std::size_t>(index + code - first)];
            }
            index += count;
            first = (first + count) << 1;
            code <<= 1;
        }
        failed_ = true;
        return kLiterals;
    }

    void stored() {
        buffer_ = 0;
        held_ = 0;
        const auto length = bits(16);
        static_cast<void>(bits(16)); // the same once more, inverted
        const auto part = in_.substr(at_, std::min<std::size_t>(length, most_ - out_.size()));
        out_ += part;
        at_ += part.size();
        failed_ = failed_ || part.size() < length;
    }

    void fixed() {
        std::array<std::uint8_t, kLiterals> lengths{};
        std::ranges::fill(std::span{lengths}.subspan(0, 144), std::uint8_t{8});
        std::ranges::fill(std::span{lengths}.subspan(144, 112), std::uint8_t{9});
        std::ranges::fill(std::span{lengths}.subspan(256, 24), std::uint8_t{7});
        std::ranges::fill(std::span{lengths}.subspan(280), std::uint8_t{8});
        std::array<std::uint8_t, kDistances> distances{};
        distances.fill(5);
        coded(Codes{lengths}, Codes{distances});
    }

    void dynamic() {
        const std::size_t literals = bits(5) + 257;
        const std::size_t distances = bits(5) + 1;
        const std::size_t given = bits(4) + 4;
        if (failed_ || literals > 286 || distances > kDistances) {
            failed_ = true;
            return;
        }
        static constexpr std::array<std::uint8_t, 19> kOrder{16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
        std::array<std::uint8_t, 19> ofLengths{};
        for (std::size_t i = 0; i < given; ++i) {
            ofLengths[kOrder[i]] = static_cast<std::uint8_t>(bits(3));
        }
        const Codes lengthCodes{ofLengths};
        std::array<std::uint8_t, 286 + kDistances> lengths{};
        for (std::size_t i = 0; i < literals + distances;) {
            const auto code = symbol(lengthCodes);
            if (failed_) {
                return;
            }
            if (code < 16) {
                lengths[i++] = static_cast<std::uint8_t>(code);
                continue;
            }
            const std::uint8_t repeated = code == 16 && i > 0 ? lengths[i - 1] : std::uint8_t{0};
            const std::size_t times = code == 16 ? 3 + bits(2) : code == 17 ? 3 + bits(3) : 11 + bits(7);
            if (i + times > literals + distances) {
                failed_ = true;
                return;
            }
            std::ranges::fill(std::span{lengths}.subspan(i, times), repeated);
            i += times;
        }
        const std::span all{lengths};
        coded(Codes{all.subspan(0, literals)}, Codes{all.subspan(literals, distances)});
    }

    void coded(const Codes& literals, const Codes& distances) {
        static constexpr std::array<std::uint16_t, 29> kLength{3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
        static constexpr std::array<std::uint8_t, 29> kLengthBits{0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
        static constexpr std::array<std::uint16_t, kDistances> kDistance{1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
        while (!failed_) {
            const auto literal = symbol(literals);
            if (failed_ || literal == 256) {
                return;
            }
            if (literal < 256) {
                if (out_.size() == most_) {
                    failed_ = true;
                    return;
                }
                out_ += static_cast<char>(literal);
                continue;
            }
            const auto kind = literal - 257;
            if (kind >= kLength.size()) {
                failed_ = true;
                return;
            }
            const std::size_t length = kLength[kind] + bits(kLengthBits[kind]);
            const auto far = symbol(distances);
            if (failed_ || far >= kDistances) {
                failed_ = true;
                return;
            }
            const std::size_t back = kDistance[far] + bits(far < 4 ? 0U : static_cast<unsigned>(far / 2 - 1));
            if (failed_ || back > out_.size() || length > most_ - out_.size()) {
                failed_ = true;
                return;
            }
            for (std::size_t i = 0; i < length; ++i) {
                out_ += out_[out_.size() - back];
            }
        }
    }

    std::string_view in_;
    std::size_t most_;
    std::size_t at_{0};
    std::uint32_t buffer_{0};
    unsigned held_{0};
    bool failed_{false};
    std::string out_;
};

} // namespace

std::string inflated(std::string_view packed, std::size_t most) {
    constexpr std::size_t kHeader = 2;
    if (packed.size() <= kHeader) {
        return {};
    }
    return Unpacker{packed.substr(kHeader), most}.run();
}

} // namespace pongocad::io::pdf
