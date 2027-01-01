#pragma once

#include <pongocad/ui/DrawingVersion.hpp>
#include <pongocad/ui/PastChange.hpp>

#include <QDockWidget>
#include <QThreadPool>

#include <atomic>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

class QAction;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QSplitter;
class QStackedWidget;
class QTimer;
class QTreeWidget;
class QTreeWidgetItem;

namespace pongocad::ui {

class DifferenceText;
class PastDifferences;
class RepositoryHint;

/// HISTORY: the versions of the drawing, from git and saved beside it, or the
/// commits of the script at hand, and what each of them changed. Versions are read in the background, only when they
/// are to be seen.
class HistoryPanel final : public QDockWidget {
    Q_OBJECT

public:
    /// What the main window does.
    struct Actions {
        std::function<void()> save;
        std::function<void(const DrawingVersion&)> compare; ///< with the open drawing
        std::function<void(const DrawingVersion& older, const DrawingVersion& newer)> compareBoth;
        std::function<void(const DrawingVersion&)> open;
        std::function<void(const DrawingVersion&)> remove;
        std::function<void(PastChange)> show;
        std::function<void()> hide;
        std::function<std::optional<QString>(const QString& path)> text; ///< a script as it is in the editor
        std::function<void()> saveFile; ///< the one at hand, which has no file yet
        std::function<void()> create;   ///< a repository in the folder of the file
        std::function<void()> share;
        std::function<void()> help;
    };

    explicit HistoryPanel(Actions actions, QWidget* parent = nullptr);
    ~HistoryPanel() override;

    /// The drawing or script at hand. Empty for one without a file.
    void setFile(const QString& path);
    /// There may be new versions.
    void refresh();
    /// The drawing does not show the chosen change any more.
    void forgetChange();
    /// Before something changes that reading a drawing uses.
    void waitUntilRead();

signals:
    void changeShown();

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    struct Contents;
    struct TextContents;

    [[nodiscard]] QWidget* createList();
    [[nodiscard]] QWidget* createDetails();
    void createActions();
    void read();
    void showVersions(VersionList list);
    void filter();
    void showState();
    void showHint();
    /// Indices in list_, the latest first.
    [[nodiscard]] std::vector<std::size_t> chosen() const;
    void choiceChanged();
    void readContents();
    void showContents(std::shared_ptr<const Contents> contents);
    /// How the lines of a script have changed: up to the chosen version, or from it until now.
    void readLines(bool untilNow);
    void showLines(const TextContents& contents);
    void compareChosen();

    Actions actions_;
    QString path_{};
    bool isScript_{false};
    VersionList list_{};
    bool stale_{true};
    bool reading_{false};
    int asked_{0}; ///< the number of the last reading of the list
    std::atomic<int> askedContents_{0};
    std::shared_ptr<const Contents> contents_{};
    QTimer* wait_{nullptr};
    RepositoryHint* hint_{nullptr}; ///< in place of all the rest
    QSplitter* splitter_{nullptr};
    QLineEdit* search_{nullptr};
    QLabel* state_{nullptr};
    QTreeWidget* versions_{nullptr};
    QPlainTextEdit* description_{nullptr};
    QLabel* summary_{nullptr};
    QStackedWidget* details_{nullptr}; ///< of a drawing or of a script
    PastDifferences* changes_{nullptr};
    DifferenceText* lines_{nullptr};
    QAction* save_{nullptr};
    QAction* compare_{nullptr};
    QAction* open_{nullptr};
    QAction* remove_{nullptr};
    QThreadPool pool_; ///< the last one: its work uses the others
};

} // namespace pongocad::ui
