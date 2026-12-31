#include "PictureLook.hpp"

#include <pongocad/core/model/RasterImage.hpp>

#include <QColor>
#include <QPainter>

#include <algorithm>
#include <array>

namespace pongocad::ui {

namespace {

constexpr int kNormal = core::model::RasterImage::kNormal;

/// What each level of a colour becomes.
std::array<int, 256> levels(int brightness, int contrast) {
    const double steepness = contrast <= kNormal ? contrast / 50.0 : 50.0 / std::max(1, 100 - contrast);
    const double light = (brightness - kNormal) / 50.0;
    std::array<int, 256> out{};
    for (int i = 0; i < 256; ++i) {
        const double level = std::clamp((i - 127.5) * steepness + 127.5, 0.0, 255.0);
        out[static_cast<std::size_t>(i)] = qRound(light > 0.0 ? level + (255.0 - level) * light : level * (1.0 + light));
    }
    return out;
}

} // namespace

QImage withLook(const QImage& picture, int brightness, int contrast) {
    if (brightness == kNormal && contrast == kNormal) {
        return picture;
    }
    const auto table = levels(brightness, contrast);
    const auto at = [&](int level) { return table[static_cast<std::size_t>(level)]; };
    auto out = picture.convertToFormat(picture.hasAlphaChannel() ? QImage::Format_ARGB32 : QImage::Format_RGB32);
    for (int y = 0; y < out.height(); ++y) {
        auto* line = reinterpret_cast<QRgb*>(out.scanLine(y));
        std::for_each(line, line + out.width(), [&](QRgb& p) {
            p = qRgba(at(qRed(p)), at(qGreen(p)), at(qBlue(p)), qAlpha(p));
        });
    }
    return out;
}

QImage forDark(const QImage& picture) {
    auto out = picture.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < out.height(); ++y) {
        auto* line = reinterpret_cast<QRgb*>(out.scanLine(y));
        std::for_each(line, line + out.width(), [](QRgb& p) {
            const auto [least, most] = std::minmax({qRed(p), qGreen(p), qBlue(p)});
            const int by = qAlpha(p) - least - most;
            p = qRgba(qRed(p) + by, qGreen(p) + by, qBlue(p) + by, qAlpha(p));
        });
    }
    return out;
}

QImage onWhite(const QImage& picture) {
    QImage out{picture.size(), QImage::Format_RGB32};
    out.setDevicePixelRatio(picture.devicePixelRatio());
    out.fill(Qt::white);
    QPainter{&out}.drawImage(0, 0, picture);
    return out;
}

QImage withoutWhite(const QImage& picture) {
    auto out = picture.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < out.height(); ++y) {
        auto* line = reinterpret_cast<QRgb*>(out.scanLine(y));
        std::for_each(line, line + out.width(), [](QRgb& p) {
            const int least = std::min({qRed(p), qGreen(p), qBlue(p)});
            p = qRgba(qRed(p) - least, qGreen(p) - least, qBlue(p) - least, qAlpha(p) - least);
        });
    }
    return out;
}

QImage withoutBlack(const QImage& picture) {
    auto out = picture.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < out.height(); ++y) {
        auto* line = reinterpret_cast<QRgb*>(out.scanLine(y));
        std::for_each(line, line + out.width(), [](QRgb& p) { p = qRgba(qRed(p), qGreen(p), qBlue(p), std::max({qRed(p), qGreen(p), qBlue(p)})); });
    }
    return out;
}

} // namespace pongocad::ui
