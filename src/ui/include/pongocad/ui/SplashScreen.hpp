#pragma once

#include <QElapsedTimer>
#include <QPixmap>
#include <QString>
#include <QWidget>

namespace pongocad::ui {

/// What is on the screen while the program starts: its name and version on a blueprint.
/// Not a QSplashScreen, which holds the start up for a second when it is shown.
class SplashScreen final : public QWidget {
    Q_OBJECT

public:
    /// `version` as in "1.0.0", shown as "1.0"; `releaseName` may be empty.
    SplashScreen(const QString& version, const QString& releaseName);

    /// What the program does now.
    enum class Step { Window, Arrangement };
    void say(Step step);
    /// The window is ready and can be used. The splash screen stays over it until
    /// it has been seen long enough, a key or a click, or a dialog.
    void leaveOver(QWidget& window);

    /// "1.0" of "1.0.0", and "1.0.2" as it is.
    [[nodiscard]] static QString shortVersion(const QString& version);
    /// The picture without the message, for a screen with `ratio` pixels to a point.
    [[nodiscard]] static QPixmap picture(const QString& version, const QString& releaseName, double ratio);

protected:
    void paintEvent(QPaintEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    /// At once, although no events are handled yet.
    void showNow();

    QPixmap picture_;
    QString message_;
    QElapsedTimer seen_;
};

} // namespace pongocad::ui
