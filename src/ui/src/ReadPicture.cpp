// Reading pictures from files. On Windows by its own decoders: they know TIFF,
// which this Qt does not, and read a part of a large file with little memory.

#include <pongocad/ui/ImageStore.hpp>
#include <pongocad/ui/ReadPdf.hpp>

#include "Translated.hpp"

#include <QFileInfo>
#include <QImageReader>

#ifdef Q_OS_WIN
#include <objbase.h>
#include <wincodec.h>
#endif

#include <algorithm>
#include <cmath>
#include <limits>

namespace pongocad::ui {

namespace {

/// `part` made smaller to fit `most`, with its proportions.
QSize fitted(const QSize& part, const QSize& most) {
    const double factor = std::min({1.0, static_cast<double>(most.width()) / part.width(), static_cast<double>(most.height()) / part.height()});
    return {std::max(1, qRound(part.width() * factor)), std::max(1, qRound(part.height() * factor))};
}

std::unexpected<QString> notRead(const QString& file) {
    return std::unexpected{
        QFileInfo::exists(file) ? tl("Image %1 cannot be read.").arg(QFileInfo{file}.fileName())
                                : tl("There is no file %1.").arg(QFileInfo{file}.fileName())
    };
}

std::expected<QImage, QString> readByQt(const QString& file, const QRect& part, const QSize& size) {
    QImageReader reader{file};
    reader.setDecideFormatFromContent(true);
    reader.setClipRect(part);
    reader.setScaledSize(size);
    QImage image = reader.read();
    if (image.isNull()) {
        return notRead(file);
    }
    return image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
}

#ifdef Q_OS_WIN

/// A COM object let go at the end.
template <typename T>
class Held {
public:
    Held() = default;
    Held(const Held&) = delete;
    Held& operator=(const Held&) = delete;
    ~Held() {
        if (object_ != nullptr) {
            object_->Release();
        }
    }
    T** out() noexcept { return &object_; }
    T* operator->() const noexcept { return object_; }
    T* get() const noexcept { return object_; }

private:
    T* object_{nullptr};
};

class ComHere {
public:
    ComHere() : own_{SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))} {}
    ComHere(const ComHere&) = delete;
    ComHere& operator=(const ComHere&) = delete;
    ~ComHere() {
        if (own_) { // else the thread has it already, in another way that does as well
            CoUninitialize();
        }
    }

private:
    bool own_;
};

/// The first page of the file.
bool openFrame(IWICImagingFactory* factory, const QString& file, Held<IWICBitmapFrameDecode>& frame) {
    Held<IWICBitmapDecoder> decoder;
    return SUCCEEDED(factory->CreateDecoderFromFilename(
               reinterpret_cast<const wchar_t*>(file.utf16()), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, decoder.out()
           ))
        && SUCCEEDED(decoder->GetFrame(0, frame.out()));
}

bool makeFactory(Held<IWICImagingFactory>& factory) {
    return SUCCEEDED(CoCreateInstance(
        CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_IWICImagingFactory, reinterpret_cast<void**>(factory.out())
    ));
}

QSize sizeByWindows(const QString& file) {
    const ComHere com;
    Held<IWICImagingFactory> factory;
    Held<IWICBitmapFrameDecode> frame;
    UINT width = 0;
    UINT height = 0;
    if (!makeFactory(factory) || !openFrame(factory.get(), file, frame) || FAILED(frame->GetSize(&width, &height))) {
        return {};
    }
    return {static_cast<int>(width), static_cast<int>(height)};
}

QImage readByWindows(const QString& file, const QRect& part, const QSize& size) {
    const ComHere com;
    Held<IWICImagingFactory> factory;
    Held<IWICBitmapFrameDecode> frame;
    Held<IWICBitmapClipper> clipper;
    Held<IWICFormatConverter> converter;
    Held<IWICBitmapScaler> scaler;
    const WICRect rect{part.x(), part.y(), part.width(), part.height()};
    QImage image{size, QImage::Format_ARGB32_Premultiplied};
    if (image.isNull() || !makeFactory(factory) || !openFrame(factory.get(), file, frame)
        || FAILED(factory->CreateBitmapClipper(clipper.out())) || FAILED(clipper->Initialize(frame.get(), &rect))
        || FAILED(factory->CreateFormatConverter(converter.out()))
        || FAILED(converter->Initialize(
            clipper.get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom
        ))) {
        return {};
    }
    IWICBitmapSource* source = converter.get();
    if (size != part.size()) {
        if (FAILED(factory->CreateBitmapScaler(scaler.out()))
            || FAILED(scaler->Initialize(
                source, static_cast<UINT>(size.width()), static_cast<UINT>(size.height()), WICBitmapInterpolationModeFant
            ))) {
            return {};
        }
        source = scaler.get();
    }
    // In strips: one call takes no more than 4 GB, and none needs so much.
    constexpr int kStrip = 256;
    for (int y = 0; y < size.height(); y += kStrip) {
        const WICRect strip{0, y, size.width(), std::min(kStrip, size.height() - y)};
        const auto bytes = static_cast<UINT>(image.bytesPerLine());
        if (FAILED(source->CopyPixels(&strip, bytes, bytes * static_cast<UINT>(strip.Height), image.scanLine(y)))) {
            return {};
        }
    }
    return image;
}

#endif

} // namespace

std::expected<QImage, QString> readPicture(const PictureSource& source, const QRect& part, const QSize& most) {
    const auto& file = source.file;
    if (part.isEmpty() || most.isEmpty()) {
        return notRead(file);
    }
    const auto size = fitted(part.size(), most);
    if (source.page > 0) {
        const auto whole = pictureSize(source);
        if (!whole) {
            return std::unexpected{whole.error()};
        }
        const double across = static_cast<double>(size.width()) / part.width();
        const double down = static_cast<double>(size.height()) / part.height();
        return readPdfPage(
            file, source.page, {std::max(1, qRound(whole->width() * across)), std::max(1, qRound(whole->height() * down))},
            QRect{QPoint{qRound(part.x() * across), qRound(part.y() * down)}, size}
        );
    }
#ifdef Q_OS_WIN
    if (auto image = readByWindows(file, part, size); !image.isNull()) {
        return image;
    }
#endif
    return readByQt(file, part, size);
}

std::expected<QSize, QString> pictureSize(const PictureSource& source) {
    const auto& file = source.file;
    if (source.page > 0) {
        const auto pages = pdfPages(file);
        if (!pages) {
            return std::unexpected{pages.error()};
        }
        if (static_cast<std::size_t>(source.page) > pages->size()) {
            return std::unexpected{tl("%1 has no page %2.").arg(QFileInfo{file}.fileName()).arg(source.page)};
        }
        const auto& inches = (*pages)[static_cast<std::size_t>(source.page) - 1];
        return QSize{core::model::RasterImage::pagePixels(inches.width()), core::model::RasterImage::pagePixels(inches.height())};
    }
    QSize size;
#ifdef Q_OS_WIN
    size = sizeByWindows(file);
#endif
    if (size.isEmpty()) {
        QImageReader reader{file};
        reader.setDecideFormatFromContent(true);
        size = reader.size();
    }
    if (size.isEmpty()) {
        return notRead(file);
    }
    return size;
}

} // namespace pongocad::ui
