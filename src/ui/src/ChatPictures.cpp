#include "ChatPictures.hpp"

#include "Translated.hpp"

#include <microcad/ui/ImageStore.hpp>

#include <QBuffer>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QImageReader>
#include <QMimeData>
#include <QPainter>
#include <QPainterPath>
#include <QToolButton>
#include <QUrl>

#include <algorithm>
#include <array>
#include <utility>

namespace microcad::ui {

namespace {

constexpr int kLongestSide = 2000; ///< the models see no more, and Claude refuses more when there are many
constexpr qsizetype kMostPngBytes = 1'000'000;
constexpr std::size_t kMostPictures = 5;
constexpr int kThumbnail = 52;

QByteArray encoded(const QImage& image, const char* format, int quality) {
    QByteArray out;
    QBuffer file{&out};
    file.open(QIODevice::WriteOnly);
    image.save(&file, format, quality);
    return out;
}

bool isPictureFile(const QString& path) {
    static const std::array kEndings{
        QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("tif"),
        QStringLiteral("tiff"), QStringLiteral("bmp"), QStringLiteral("gif")
    };
    return std::ranges::contains(kEndings, QFileInfo{path}.suffix().toLower());
}

QStringList pictureFiles(const QMimeData& data) {
    QStringList out;
    for (const auto& url : data.urls()) {
        if (url.isLocalFile() && isPictureFile(url.toLocalFile())) {
            out.append(url.toLocalFile());
        }
    }
    return out;
}

QIcon thumbnail(const assistant::ChatPicture& picture, qreal ratio) {
    const int side = qRound(kThumbnail * ratio);
    const auto whole = QImage::fromData(picture.data).scaled(side, side, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    QPixmap out{side, side};
    out.fill(Qt::transparent);
    QPainter painter{&out};
    painter.setRenderHint(QPainter::Antialiasing);
    QPainterPath frame;
    frame.addRoundedRect(QRectF{0.0, 0.0, 1.0 * side, 1.0 * side}, 6.0 * ratio, 6.0 * ratio);
    painter.setClipPath(frame);
    painter.drawImage((side - whole.width()) / 2, (side - whole.height()) / 2, whole);
    // A cross in the corner tells what a click does.
    painter.scale(ratio, ratio);
    const QRectF corner{kThumbnail - 18.0, 3.0, 15.0, 15.0};
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor{0x1e, 0x1f, 0x22, 210});
    painter.drawEllipse(corner);
    painter.setPen(QPen{Qt::white, 1.4});
    const auto cross = corner.adjusted(4.5, 4.5, -4.5, -4.5);
    painter.drawLine(cross.topLeft(), cross.bottomRight());
    painter.drawLine(cross.topRight(), cross.bottomLeft());
    painter.end();
    out.setDevicePixelRatio(ratio);
    return out;
}

} // namespace

assistant::ChatPicture chatPicture(const QImage& image) {
    const auto size = image.size().scaled(kLongestSide, kLongestSide, Qt::KeepAspectRatio);
    const auto smaller = size.width() < image.width() ? image.scaled(size, Qt::KeepAspectRatio, Qt::SmoothTransformation) : image;
    QImage out{smaller.size(), QImage::Format_RGB32};
    out.fill(Qt::white);
    QPainter painter{&out};
    painter.drawImage(QRect{{}, out.size()}, smaller);
    painter.end();
    if (auto exact = encoded(out, "PNG", -1); exact.size() <= kMostPngBytes) {
        return {std::move(exact), QStringLiteral("image/png")};
    }
    return {encoded(out, "JPG", 88), QStringLiteral("image/jpeg")};
}

std::expected<assistant::ChatPicture, QString> chatPictureFrom(const QString& file) {
    QImageReader reader{file};
    reader.setDecideFormatFromContent(true);
    reader.setAutoTransform(true); // phones save photos lying on their side
    if (const auto size = reader.size(); std::max(size.width(), size.height()) > 2 * kLongestSide) {
        reader.setScaledSize(size.scaled(2 * kLongestSide, 2 * kLongestSide, Qt::KeepAspectRatio));
    }
    if (const auto image = reader.read(); !image.isNull()) {
        return chatPicture(image);
    }
    return pictureSize(file)
        .and_then([&](const QSize& size) { return readPicture(file, QRect{{}, size}, QSize{kLongestSide, kLongestSide}); })
        .transform(&chatPicture);
}

bool hasPictures(const QMimeData& data) { return data.hasImage() || !pictureFiles(data).isEmpty(); }

ChatPictureStrip::ChatPictureStrip(QWidget* parent) : QWidget{parent} {
    setObjectName(QStringLiteral("chatPictures"));
    row_ = new QHBoxLayout{this};
    row_->setContentsMargins(0, 0, 0, 2);
    row_->setSpacing(6);
    row_->addStretch();
    hide();
}

QString ChatPictureStrip::add(const QMimeData& data) {
    if (const auto files = pictureFiles(data); !files.isEmpty()) {
        return add(files);
    }
    const auto image = qvariant_cast<QImage>(data.imageData());
    return image.isNull() ? tl("This picture cannot be read.") : add(chatPicture(image));
}

QString ChatPictureStrip::add(const QStringList& files) {
    for (const auto& file : files) {
        auto picture = chatPictureFrom(file);
        if (!picture) {
            return picture.error();
        }
        if (auto problem = add(std::move(*picture)); !problem.isEmpty()) {
            return problem;
        }
    }
    return {};
}

QString ChatPictureStrip::add(assistant::ChatPicture picture) {
    if (std::ranges::contains(pictures_, picture)) {
        return {};
    }
    if (pictures_.size() >= kMostPictures) {
        return tl("One question can have at most %1 pictures.").arg(kMostPictures);
    }
    pictures_.push_back(std::move(picture));
    showPictures();
    return {};
}

std::vector<assistant::ChatPicture> ChatPictureStrip::take() {
    auto out = std::exchange(pictures_, {});
    showPictures();
    return out;
}

void ChatPictureStrip::showPictures() {
    for (auto* button : findChildren<QToolButton*>()) {
        button->hide();
        button->deleteLater(); // perhaps the one being clicked
    }
    for (std::size_t i = 0; i < pictures_.size(); ++i) {
        auto* button = new QToolButton{this};
        button->setAutoRaise(true);
        button->setFocusPolicy(Qt::NoFocus);
        button->setStyleSheet(QStringLiteral("QToolButton { border: none; padding: 0; background: transparent; }"));
        button->setIconSize({kThumbnail, kThumbnail});
        button->setIcon(thumbnail(pictures_[i], devicePixelRatioF()));
        button->setToolTip(tl("Click to take the picture away"));
        connect(button, &QToolButton::clicked, this, [this, i] {
            pictures_.erase(pictures_.begin() + static_cast<std::ptrdiff_t>(i));
            showPictures();
        });
        row_->insertWidget(row_->count() - 1, button);
        button->show();
    }
    setVisible(!pictures_.empty());
    emit changed();
}

} // namespace microcad::ui
