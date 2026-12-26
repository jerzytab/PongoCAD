#include "Clipboard.hpp"

#include <pongocad/io/native/NativeSerializer.hpp>
#include <pongocad/ui/DocumentFile.hpp>

#include <QByteArray>
#include <QClipboard>
#include <QGuiApplication>
#include <QList>
#include <QMimeData>
#include <QString>

#include <cmath>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

namespace pongocad::ui {

namespace {

const QString kObjectsType = QStringLiteral("application/x-pongocad-objects");
const QString kBaseType = QStringLiteral("application/x-pongocad-base");

} // namespace

bool writeClipboard(const core::model::Document& objects, const core::geometry::Vec2& base) {
    const std::string json = io::native::serialize(objects);
    auto data = std::make_unique<QMimeData>();
    data->setData(kObjectsType, QByteArray{json.data(), static_cast<qsizetype>(json.size())});
    data->setData(kBaseType, QByteArray::number(base.x, 'g', 17) + ' ' + QByteArray::number(base.y, 'g', 17));
    auto* clipboard = QGuiApplication::clipboard();
    clipboard->setMimeData(data.release()); // the clipboard owns it
    const auto* written = clipboard->mimeData();
    return written != nullptr && written->hasFormat(kObjectsType);
}

std::optional<ClipboardObjects> readClipboard() {
    const auto* data = QGuiApplication::clipboard()->mimeData();
    if (data == nullptr || !data->hasFormat(kObjectsType)) {
        return std::nullopt;
    }
    const QByteArray json = data->data(kObjectsType);
    auto objects = io::native::deserialize(std::string_view{json.data(), static_cast<std::size_t>(json.size())});
    if (!objects) {
        return std::nullopt;
    }
    loadReferences(*objects);
    ClipboardObjects result{std::make_shared<const core::model::Document>(std::move(*objects)), {}};
    const auto numbers = data->data(kBaseType).split(' ');
    if (numbers.size() == 2) {
        const core::geometry::Vec2 base{numbers[0].toDouble(), numbers[1].toDouble()};
        if (std::isfinite(base.x) && std::isfinite(base.y)) {
            result.base = base;
        }
    }
    return result;
}

} // namespace pongocad::ui
