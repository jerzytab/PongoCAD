#pragma once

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

namespace microcad::ui {

/// Reads a part of a picture (PNG, JPG, TIFF, BMP, GIF) made smaller to fit
/// `most`; never larger than in the file. From any thread.
[[nodiscard]] std::expected<QImage, QString> readPicture(const QString& file, const QRect& part, const QSize& most);

/// Its size in pixels. Reads only the beginning of the file.
[[nodiscard]] std::expected<QSize, QString> pictureSize(const QString& file);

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
    [[nodiscard]] std::vector<Piece> pieces(const QString& file, const QRect& seen, double shrink);
    [[nodiscard]] State state(const QString& file);
    /// The size the file has now; empty until it is read.
    [[nodiscard]] QSize size(const QString& file) const;
    /// Reads it again when it is next drawn, which loaded() asks for.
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
        /// Which of the wishes is the last: while the view moves only that one counts.
        std::shared_ptr<std::atomic<std::uint64_t>> wish{std::make_shared<std::atomic<std::uint64_t>>(0)};
        std::uint64_t reading{0}; ///< tells answers of a forgotten reading
    };

    explicit ImageStore(QObject* parent);
    Picture& pictureOf(const QString& file);
    void ask(const QString& file, Picture& picture, const QRect& seen, int level);
    void dropOld();

    QHash<QString, Picture> pictures_;
    QThreadPool pool_;
    std::uint64_t clock_{0};
};

} // namespace microcad::ui
