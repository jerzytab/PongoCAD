#pragma once

#include <pongocad/core/model/RasterImage.hpp>
#include <pongocad/core/snap/PageLines.hpp>

#include <QHash>
#include <QImage>
#include <QObject>
#include <QRect>
#include <QSize>
#include <QString>
#include <QThreadPool>

#include <atomic>
#include <cstdint>
#include <expected>
#include <memory>
#include <vector>

namespace pongocad::ui {

/// What a picture is read from.
struct PictureSource {
    QString file;
    int page{0}; ///< of a PDF, from 1; 0 for a file with a picture

    PictureSource() = default;
    PictureSource(const QString& path, int number = 0) : file{path}, page{number} {} // NOLINT: most pictures are only a file
    explicit PictureSource(const core::model::RasterImage& image) : file{QString::fromStdString(image.file)}, page{image.page} {}

    [[nodiscard]] bool operator==(const PictureSource&) const noexcept = default;
    friend size_t qHash(const PictureSource& source, size_t seed = 0) noexcept { return qHashMulti(seed, source.file, source.page); }
};

/// Reads a part of a picture (PNG, JPG, TIFF, BMP, GIF) made smaller to fit
/// `most`; never larger than in the file. From any thread.
[[nodiscard]] std::expected<QImage, QString> readPicture(const PictureSource& source, const QRect& part, const QSize& most);

/// Its size in pixels, for a page RasterImage::kPagePixelsPerInch. Reads only the beginning of the file.
[[nodiscard]] std::expected<QSize, QString> pictureSize(const PictureSource& source);

/// For windows that ask for a file.
[[nodiscard]] QString imageFilter();

/// Pictures for the screen. They are read in the background: first the whole
/// one made smaller, then what is seen of it as sharply as the zoom needs, so
/// that a scan of a map takes little memory. For the thread of the windows.
class ImageStore final : public QObject {
    Q_OBJECT

public:
    /// A part of a picture that is already read.
    struct Piece {
        QImage image;
        QRectF part; ///< which pixels of the file it shows
    };
    enum class State { Loading, Ready, Missing };

    [[nodiscard]] static ImageStore& instance();

    /// The one to draw, at best with `shrink` pixels of the file in one of the
    /// screen; asks for what is still missing. Later ones go over the earlier.
    [[nodiscard]] std::vector<Piece> pieces(const PictureSource& source, const QRect& seen, double shrink);
    [[nodiscard]] State state(const PictureSource& source);
    /// The size the file has now; empty until it is read.
    [[nodiscard]] QSize size(const PictureSource& source) const;
    /// What is drawn on a page of a PDF, read when first asked for; null until then and for pictures.
    [[nodiscard]] std::shared_ptr<const core::snap::PageLines> lines(const PictureSource& source);
    /// Reads it, and all its pages, again when it is next drawn, which loaded() asks for.
    void forget(const QString& file);
    /// Until everything asked for is read.
    void waitForAll();

signals:
    void loaded(const QString& file);

private:
    struct Detail {
        QImage image;
        QRect part;
        int level{0}; ///< 2^level pixels of the file in one
        std::uint64_t used{0};
    };
    struct Picture {
        State state{State::Loading};
        QSize size;
        std::vector<QImage> whole; ///< each half as large as the one before
        std::vector<Detail> details;
        QRect asked; ///< the detail being read
        int askedLevel{0};
        std::shared_ptr<const core::snap::PageLines> lines;
        bool linesAsked{false};
        /// Which of the wishes is the last: while the view moves only that one counts.
        std::shared_ptr<std::atomic<std::uint64_t>> wish{std::make_shared<std::atomic<std::uint64_t>>(0)};
        std::uint64_t reading{0}; ///< tells answers of a forgotten reading
    };

    explicit ImageStore(QObject* parent);
    Picture& pictureOf(const PictureSource& source);
    void ask(const PictureSource& source, Picture& picture, const QRect& seen, int level);
    void dropOld();

    QHash<PictureSource, Picture> pictures_;
    QThreadPool pool_;
    std::uint64_t clock_{0};
};

} // namespace pongocad::ui
