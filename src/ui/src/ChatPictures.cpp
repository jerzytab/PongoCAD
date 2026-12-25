#include "ChatPictures.hpp"

#include "Translated.hpp"

#include <microcad/ui/CadIcons.hpp>
#include <microcad/ui/ImageStore.hpp>
#include <microcad/ui/Theme.hpp>

#include <QBuffer>
#include <QDialog>
#include <QFileInfo>
#include <QGraphicsPixmapItem>
#include <QGraphicsView>
#include <QHBoxLayout>
#include <QImageReader>
#include <QMimeData>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QUrl>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace microcad::ui {

namespace {

constexpr int kLongestSide = 2000; ///< the models see no more, and Claude refuses more when there are many
constexpr qsizetype kMostPngBytes = 1'000'000;
constexpr std::size_t kMostPictures = 5;
constexpr int kThumbnail = 64;
constexpr int kCross = 18;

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

QPixmap thumbnail(const assistant::ChatPicture& picture, qreal ratio) {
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
    painter.end();
    out.setDevicePixelRatio(ratio);
    return out;
}

/// The wheel makes the picture bigger where the mouse is; it is moved by dragging.
class PictureView final : public QGraphicsView {
public:
    PictureView(const QPixmap& picture, QWidget* parent) : QGraphicsView{parent}, scene_{this} {
        scene_.addPixmap(picture)->setTransformationMode(Qt::SmoothTransformation);
        setScene(&scene_);
        setFrameShape(QFrame::NoFrame);
        setDragMode(QGraphicsView::ScrollHandDrag);
        setTransformationAnchor(QGraphicsView::AnchorUnderMouse);
    }

protected:
    void resizeEvent(QResizeEvent* event) override {
        QGraphicsView::resizeEvent(event);
        if (!zoomed_) {
            fitInView(sceneRect(), Qt::KeepAspectRatio);
        }
    }

    void wheelEvent(QWheelEvent* event) override {
        const double factor = std::pow(1.0015, event->angleDelta().y());
        const double scale = transform().m11() * factor;
        if (scale > kSmallestScale && scale < kBiggestScale) {
            zoomed_ = true;
            this->scale(factor, factor);
        }
        event->accept();
    }

private:
    static constexpr double kSmallestScale = 0.05;
    static constexpr double kBiggestScale = 20.0;
    QGraphicsScene scene_;
    bool zoomed_{false};
};

} // namespace

ChatPictureButton::ChatPictureButton(QByteArray picture, const QPixmap& shown, QWidget* parent)
    : QToolButton{parent}, picture_{std::move(picture)} {
    setAutoRaise(true);
    setFocusPolicy(Qt::NoFocus);
    setCursor(Qt::PointingHandCursor);
    setStyleSheet(Theme::css(QStringLiteral("ChatPictureButton, microcad--ui--ChatPictureButton { border: none; padding: 0; background: transparent; }")));
    const auto size = shown.deviceIndependentSize().toSize();
    setIconSize(size);
    setFixedSize(size);
    setIcon(shown);
    setToolTip(tl("Click to enlarge"));
    connect(this, &QToolButton::clicked, this, &ChatPictureButton::enlarge);
}

void ChatPictureButton::enlarge() {
    const auto picture = QPixmap::fromImage(QImage::fromData(picture_));
    auto* dialog = new QDialog{window()};
    dialog->setObjectName(QStringLiteral("chatPictureWindow"));
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(tl("Picture (the wheel zooms, Esc closes)"));
    auto* layout = new QVBoxLayout{dialog};
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(new PictureView{picture, dialog});
    const auto room = screen()->availableSize() * 0.85;
    dialog->resize((picture.width() > room.width() || picture.height() > room.height() ? picture.size().scaled(room, Qt::KeepAspectRatio) : picture.size())
                       .expandedTo({480, 360}));
    dialog->show();
}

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
    for (auto* button : findChildren<ChatPictureButton*>()) {
        button->hide();
        button->deleteLater(); // perhaps the one with the cross being clicked
    }
    for (std::size_t i = 0; i < pictures_.size(); ++i) {
        auto* button = new ChatPictureButton{pictures_[i].data, thumbnail(pictures_[i], devicePixelRatioF()), this};
        auto* cross = new QToolButton{button};
        cross->setObjectName(QStringLiteral("chatPictureRemove"));
        cross->setFocusPolicy(Qt::NoFocus);
        cross->setCursor(Qt::ArrowCursor);
        cross->setIcon(CadIcons::icon(CadIconId::PanelClose, 16));
        cross->setIconSize({12, 12});
        cross->setStyleSheet(Theme::css(QStringLiteral(
            "QToolButton { background-color: #1e1f22; border: 1px solid #6f737a; border-radius: 9px; padding: 0; }"
            "QToolButton:hover { background-color: #c94f4f; border-color: #c94f4f; }"
        )));
        cross->setToolTip(tl("Remove the picture"));
        cross->setGeometry(kThumbnail - kCross - 2, 2, kCross, kCross);
        connect(cross, &QToolButton::clicked, this, [this, i] {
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
