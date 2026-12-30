#include <pongocad/ui/ImageStore.hpp>

#include "Translated.hpp"

#include <pongocad/io/pdf/PageDrawing.hpp>

#include <QCoreApplication>
#include <QFile>
#include <QPointer>

#include <algorithm>
#include <bit>
#include <cmath>
#include <iterator>
#include <utility>

namespace pongocad::ui {

QString imageFilter() {
    return tl("Images (*.png *.jpg *.jpeg *.tif *.tiff *.bmp *.gif)");
}

namespace {

constexpr int kOverview = 2048;            ///< the longer side of a whole picture
constexpr int kTile = 512;                 ///< details begin and end at its multiples
constexpr qsizetype kMostBytes = 192'000'000; ///< of all details

struct Overview {
    QSize size;
    std::vector<QImage> whole;
};

Overview readOverview(const PictureSource& source) {
    Overview out;
    const auto size = pictureSize(source);
    if (!size) {
        return out;
    }
    auto image = readPicture(source, QRect{{}, *size}, QSize{kOverview, kOverview});
    if (!image) {
        return out;
    }
    out.size = *size;
    out.whole.push_back(std::move(*image));
    constexpr int kSmallest = 64;
    while (std::max(out.whole.back().width(), out.whole.back().height()) > kSmallest) {
        const auto half = QSize{(out.whole.back().width() + 1) / 2, (out.whole.back().height() + 1) / 2};
        out.whole.push_back(out.whole.back().scaled(half, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
    }
    return out;
}

std::shared_ptr<const core::snap::PageLines> readLines(const PictureSource& source) {
    constexpr qint64 kLargest = 500'000'000;
    QFile file{source.file};
    if (!file.open(QIODevice::ReadOnly) || file.size() > kLargest) {
        return nullptr;
    }
    const auto content = file.readAll();
    auto page = io::pdf::readPageDrawing({content.constData(), static_cast<std::size_t>(content.size())}, source.page);
    return page ? std::make_shared<const core::snap::PageLines>(page->width, page->height, std::move(page->shapes)) : nullptr;
}

} // namespace

ImageStore::ImageStore(QObject* parent) : QObject{parent} {
    pool_.setMaxThreadCount(2); // a large scan takes its time and memory
}

ImageStore& ImageStore::instance() {
    static QPointer<ImageStore> store;
    if (!store) {
        store = new ImageStore{QCoreApplication::instance()};
    }
    return *store;
}

ImageStore::Picture& ImageStore::pictureOf(const PictureSource& source) {
    if (const auto known = pictures_.find(source); known != pictures_.end()) {
        return *known;
    }
    auto& added = pictures_[source];
    added.reading = ++clock_;
    pool_.start([this, source, reading = added.reading] {
        auto read = readOverview(source);
        QMetaObject::invokeMethod(this, [this, source, reading, read = std::move(read)]() mutable {
            const auto at = pictures_.find(source);
            if (at == pictures_.end() || at->reading != reading) {
                return;
            }
            at->state = read.whole.empty() ? State::Missing : State::Ready;
            at->size = read.size;
            at->whole = std::move(read.whole);
            emit loaded(source.file);
        }, Qt::QueuedConnection);
    });
    return added;
}

ImageStore::State ImageStore::state(const PictureSource& source) {
    return pictureOf(source).state;
}

std::shared_ptr<const core::snap::PageLines> ImageStore::lines(const PictureSource& source) {
    if (source.page < 1) {
        return nullptr;
    }
    auto& picture = pictureOf(source);
    // Nobody can point at the lines of a page that is not shown.
    if (picture.state == State::Ready && !std::exchange(picture.linesAsked, true)) {
        pool_.start([this, source, reading = picture.reading] {
            auto read = readLines(source);
            QMetaObject::invokeMethod(this, [this, source, reading, read = std::move(read)]() mutable {
                if (const auto at = pictures_.find(source); at != pictures_.end() && at->reading == reading) {
                    at->lines = std::move(read);
                }
            }, Qt::QueuedConnection);
        });
    }
    return picture.lines;
}

QSize ImageStore::size(const PictureSource& source) const {
    const auto known = pictures_.constFind(source);
    return known != pictures_.constEnd() ? known->size : QSize{};
}

void ImageStore::forget(const QString& file) {
    if (pictures_.removeIf([&](const auto& picture) { return picture.key().file == file; }) > 0) {
        emit loaded(file); // what is seen of it is no longer right
    }
}

void ImageStore::waitForAll() {
    do {
        pool_.waitForDone();
        QCoreApplication::sendPostedEvents(this);
    } while (pool_.activeThreadCount() > 0);
}

std::vector<ImageStore::Piece> ImageStore::pieces(const PictureSource& source, const QRect& seen, double shrink) {
    std::vector<Piece> out;
    auto& picture = pictureOf(source);
    if (picture.state != State::Ready) {
        return out;
    }
    const QRectF all{QPointF{}, QSizeF{picture.size}};
    const double overview = static_cast<double>(picture.size.width()) / picture.whole.front().width();
    // Between a half and the whole of its sharpness is what is drawn smoothly.
    const auto halves = static_cast<std::size_t>(std::max(0.0, std::floor(std::log2(std::max(shrink / overview, 1.0)))));
    out.push_back({picture.whole[std::min(halves, picture.whole.size() - 1)], all});
    constexpr double kSharpEnough = 0.8;
    if (overview <= 1.0 || shrink >= overview * kSharpEnough) {
        return out;
    }
    const int level = std::max(0, static_cast<int>(std::floor(std::log2(std::max(shrink, 1.0)))));
    bool sharp = false;
    ++clock_;
    // The sharpest last.
    std::ranges::stable_sort(picture.details, std::ranges::greater{}, &Detail::level);
    for (auto& detail : picture.details) {
        if (detail.part.intersects(seen) && detail.level >= level) {
            sharp = sharp || (detail.level == level && detail.part.contains(seen));
            detail.used = clock_;
            out.push_back({detail.image, QRectF{detail.part}});
        }
    }
    if (!sharp) {
        ask(source, picture, seen, level);
    }
    return out;
}

void ImageStore::ask(const PictureSource& source, Picture& picture, const QRect& seen, int level) {
    if (picture.askedLevel == level && picture.asked.contains(seen)) {
        return;
    }
    const int tile = kTile << level;
    const QRect part = QRect{
        QPoint{seen.left() / tile * tile, seen.top() / tile * tile},
        QPoint{(seen.right() / tile + 1) * tile - 1, (seen.bottom() / tile + 1) * tile - 1}
    } & QRect{{}, picture.size};
    picture.asked = part;
    picture.askedLevel = level;
    const int shrink = 1 << level;
    const QSize most{(part.width() + shrink - 1) / shrink, (part.height() + shrink - 1) / shrink};
    pool_.start([this, source, part, level, most, reading = picture.reading, wish = picture.wish, own = ++*picture.wish] {
        if (*wish != own) {
            return;
        }
        auto image = readPicture(source, part, most);
        QMetaObject::invokeMethod(this, [this, source, part, level, reading, image = std::move(image)]() mutable {
            const auto at = pictures_.find(source);
            if (at == pictures_.end() || at->reading != reading || !image) { // the smaller one has to do
                return;
            }
            if (at->asked == part && at->askedLevel == level) {
                at->asked = {};
            }
            at->details.push_back({std::move(*image), part, level, ++clock_});
            dropOld();
            emit loaded(source.file);
        }, Qt::QueuedConnection);
    });
}

void ImageStore::dropOld() {
    while (true) {
        qsizetype bytes = 0;
        std::vector<Detail>* where = nullptr;
        std::size_t oldest = 0;
        for (auto& picture : pictures_) {
            for (std::size_t i = 0; i < picture.details.size(); ++i) {
                bytes += picture.details[i].image.sizeInBytes();
                if (where == nullptr || picture.details[i].used < (*where)[oldest].used) {
                    where = &picture.details;
                    oldest = i;
                }
            }
        }
        if (bytes <= kMostBytes || where == nullptr) {
            return;
        }
        where->erase(where->begin() + static_cast<std::ptrdiff_t>(oldest));
    }
}

} // namespace pongocad::ui
