#pragma once

#include <QIcon>
#include <QString>
#include <QWidget>

#include <functional>
#include <utility>
#include <vector>

class QLineEdit;
class QTextBrowser;

namespace pongocad::ui {

/// HELP: pages about commands, the table of contents and searching in them.
class HelpView final : public QWidget {
    Q_OBJECT

public:
    /// What only the main window knows about a command.
    struct Place {
        QString menu; ///< e.g. "Draw › Line"; empty when it is in no menu
        QString keys;
        QIcon icon;
    };
    struct Source {
        std::function<Place(const QString& command)> place;
        std::function<std::vector<std::pair<QString, QString>>()> shortcuts; ///< keys and what they do
    };

    explicit HelpView(Source source, QWidget* parent = nullptr);

    void showContents();
    /// By its English name.
    void showCommand(const QString& command);
    void search(const QString& text);
    /// The one described now; empty on other pages.
    [[nodiscard]] QString command() const;
    void focusSearch();

signals:
    /// Esc with nothing to search for.
    void leftWithEscape();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    [[nodiscard]] QString pageOf(const QString& address) const;
    [[nodiscard]] QString contentsPage() const;
    [[nodiscard]] QString foundPage(const QString& text) const;
    [[nodiscard]] QString groupPage(const QString& group) const;
    [[nodiscard]] QString topicPage(const QString& id) const;
    [[nodiscard]] QString shortcutsPage() const;
    [[nodiscard]] QString commandPage(const QString& command) const;

    Source source_;
    QLineEdit* search_{nullptr};
    QTextBrowser* pages_{nullptr};
};

} // namespace pongocad::ui
