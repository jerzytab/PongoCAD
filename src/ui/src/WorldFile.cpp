#include <pongocad/ui/WorldFile.hpp>

#include "Translated.hpp"

#include <QByteArray>
#include <QFile>
#include <QFileInfo>
#include <QStringList>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <vector>

namespace pongocad::ui {

namespace {

using core::geometry::Vec2;

/// A pixel p, q (its rows go down, whole numbers are corners) lies at
/// origin + right * p + down * q.
std::optional<PicturePlace> placed(const Vec2& origin, const Vec2& right, const Vec2& down, const QSize& pixels, const QString& source) {
    const double area = std::abs(right.cross(down));
    if (!std::isfinite(origin.x) || !std::isfinite(origin.y) || !std::isfinite(area) || area <= 1e-12 * right.length() * down.length()) {
        return std::nullopt;
    }
    const auto side = down * static_cast<double>(pixels.height());
    return PicturePlace{origin + side, right * static_cast<double>(pixels.width()), side * -1.0, source};
}

QStringList worldFilesOf(const QString& file) {
    const QFileInfo info{file};
    const QString base = info.path() + u'/' + info.completeBaseName() + u'.';
    const QString suffix = info.suffix().toLower();
    QStringList out;
    if (suffix.size() >= 3) {
        out.append(base + suffix.front() + suffix.back() + u'w'); // .tif: .tfw
    }
    if (suffix == QStringLiteral("jpeg")) {
        out.append(base + QStringLiteral("jgw"));
    } else if (suffix == QStringLiteral("tiff")) {
        out.append(base + QStringLiteral("tfw"));
    }
    out.append(base + suffix + u'w');
    out.append(base + QStringLiteral("wld"));
    return out;
}

/// Six numbers, one in a line; the last two are the middle of the first pixel.
std::optional<PicturePlace> fromWorldFile(const QString& file, const QSize& pixels) {
    QFile in{file};
    if (!in.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return std::nullopt;
    }
    std::vector<double> n;
    for (const auto& word : in.read(4096).simplified().split(' ')) {
        bool ok = false;
        n.push_back(QByteArray{word}.replace(',', '.').toDouble(&ok));
        if (!ok) {
            return std::nullopt;
        }
    }
    if (n.size() < 6) {
        return std::nullopt;
    }
    const Vec2 right{n[0], n[1]};
    const Vec2 down{n[2], n[3]};
    return placed(Vec2{n[4], n[5]} - right * 0.5 - down * 0.5, right, down, pixels, QFileInfo{file}.fileName());
}

/// The numbers under a tag of the first page of a TIFF.
class Tiff {
public:
    explicit Tiff(const QString& file) : in_{file} {
        const QByteArray head = in_.open(QIODevice::ReadOnly) ? in_.read(8) : QByteArray{};
        little_ = head.startsWith("II");
        if ((!little_ && !head.startsWith("MM")) || number<std::uint16_t>(head, 2) != 42) {
            return;
        }
        const auto page = number<std::uint32_t>(head, 4);
        in_.seek(page);
        const auto count = number<std::uint16_t>(in_.read(2), 0);
        entries_ = in_.read(count * kEntry);
    }

    [[nodiscard]] std::vector<double> doubles(int tag) { return read<std::uint64_t>(tag, 12, [](auto bits) { return std::bit_cast<double>(bits); }); }
    [[nodiscard]] std::vector<double> shorts(int tag) { return read<std::uint16_t>(tag, 3, [](auto value) { return static_cast<double>(value); }); }

private:
    static constexpr int kEntry = 12;

    template <typename T>
    [[nodiscard]] T number(const QByteArray& bytes, qsizetype at) const {
        if (at < 0 || at + static_cast<qsizetype>(sizeof(T)) > bytes.size()) {
            return 0;
        }
        constexpr auto kSize = static_cast<qsizetype>(sizeof(T));
        T value = 0;
        for (qsizetype i = 0; i < kSize; ++i) { // from the most significant byte
            const auto byte = static_cast<unsigned char>(bytes.at(at + (little_ ? kSize - 1 - i : i)));
            value = static_cast<T>((value << 8) | byte);
        }
        return value;
    }

    template <typename T, typename Convert>
    std::vector<double> read(int tag, int type, Convert convert) {
        std::vector<double> out;
        for (qsizetype at = 0; at + kEntry <= entries_.size(); at += kEntry) {
            if (number<std::uint16_t>(entries_, at) != tag || number<std::uint16_t>(entries_, at + 2) != type) {
                continue;
            }
            const auto count = std::min(number<std::uint32_t>(entries_, at + 4), 4096U);
            const auto bytes = static_cast<qint64>(count * sizeof(T));
            QByteArray data;
            if (bytes <= 4) {
                data = entries_.mid(at + 8, bytes);
            } else {
                in_.seek(number<std::uint32_t>(entries_, at + 8));
                data = in_.read(bytes);
            }
            for (std::uint32_t i = 0; i < count; ++i) {
                out.push_back(convert(number<T>(data, static_cast<qsizetype>(i * sizeof(T)))));
            }
        }
        return out;
    }

    QFile in_;
    bool little_{true};
    QByteArray entries_;
};

std::optional<PicturePlace> fromGeoTiff(const QString& file, const QSize& pixels) {
    Tiff tiff{file};
    // Whether coordinates belong to corners of pixels, as they do by default, or to their middles.
    double middle = 0.0;
    const auto keys = tiff.shorts(34735);
    for (std::size_t i = 4; i + 3 < keys.size(); i += 4) {
        constexpr double kRasterType = 1025.0;
        constexpr double kPoint = 2.0;
        if (keys[i] == kRasterType && keys[i + 3] == kPoint) {
            middle = 0.5;
        }
    }
    const QString source = tl("stored in the image");
    if (const auto m = tiff.doubles(34264); m.size() == 16) {
        const Vec2 right{m[0], m[4]};
        const Vec2 down{m[1], m[5]};
        return placed(Vec2{m[3], m[7]} - (right + down) * middle, right, down, pixels, source);
    }
    const auto size = tiff.doubles(33550);
    const auto tie = tiff.doubles(33922);
    if (size.size() < 2 || tie.size() < 6) {
        return std::nullopt;
    }
    const Vec2 right{size[0], 0.0};
    const Vec2 down{0.0, -size[1]};
    return placed(Vec2{tie[3], tie[4]} - right * (tie[0] + middle) - down * (tie[1] + middle), right, down, pixels, source);
}

} // namespace

std::optional<PicturePlace> placeOfPicture(const QString& file, const QSize& pixels) {
    for (const auto& world : worldFilesOf(file)) {
        if (auto place = fromWorldFile(world, pixels)) {
            return place;
        }
    }
    return QFileInfo{file}.suffix().startsWith(QStringLiteral("tif"), Qt::CaseInsensitive) ? fromGeoTiff(file, pixels) : std::nullopt;
}

} // namespace pongocad::ui
