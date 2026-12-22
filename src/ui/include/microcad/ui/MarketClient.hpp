#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QUrl>

#include <expected>
#include <functional>

class QNetworkAccessManager;
class QNetworkReply;

namespace microcad::ui {

/// Downloads files of the Marketplace. Sends nothing but the request itself:
/// no cookies, no sign-in, no data about the user or the computer.
class MarketClient final : public QObject {
    Q_OBJECT

public:
    using Done = std::function<void(std::expected<QByteArray, QString> file)>;
    using Progress = std::function<void(qint64 received)>;

    explicit MarketClient(QUrl root, QObject* parent = nullptr);

    /// The Marketplace of MicroCAD, or another one from the settings.
    [[nodiscard]] static QUrl address();
    /// Only encrypted, or on this very computer.
    [[nodiscard]] static bool isAllowed(const QUrl& url);

    /// Gets a file by its path under the root; one longer than `most` bytes is
    /// given up. `done` is called once, later, unless the client is gone.
    void get(const QString& path, qint64 most, Done done, Progress progress = {});

private:
    [[nodiscard]] static QString explain(const QNetworkReply& reply);

    QUrl root_;
    QNetworkAccessManager* network_{nullptr};
};

} // namespace microcad::ui
