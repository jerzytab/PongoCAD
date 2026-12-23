#pragma once

#include <microcad/assistant/Conversation.hpp>

#include <QImage>
#include <QString>
#include <QWidget>

#include <expected>
#include <vector>

class QHBoxLayout;
class QMimeData;

namespace microcad::ui {

/// Not too big to be sent, on white, and with nothing but the picture: a photo
/// also tells where and when it was taken.
[[nodiscard]] assistant::ChatPicture chatPicture(const QImage& image);
[[nodiscard]] std::expected<assistant::ChatPicture, QString> chatPictureFrom(const QString& file);

/// Files with pictures or, when there are none, a picture itself.
[[nodiscard]] bool hasPictures(const QMimeData& data);

/// The pictures that go with the next question; a click takes one away.
class ChatPictureStrip final : public QWidget {
    Q_OBJECT

public:
    explicit ChatPictureStrip(QWidget* parent = nullptr);

    /// What could not be added, as a text for the user; empty: all is well.
    [[nodiscard]] QString add(const QMimeData& data);
    [[nodiscard]] QString add(const QStringList& files);
    [[nodiscard]] bool isEmpty() const noexcept { return pictures_.empty(); }
    [[nodiscard]] std::vector<assistant::ChatPicture> take();

signals:
    void changed();

private:
    [[nodiscard]] QString add(assistant::ChatPicture picture);
    void showPictures();

    std::vector<assistant::ChatPicture> pictures_;
    QHBoxLayout* row_{nullptr};
};

} // namespace microcad::ui
