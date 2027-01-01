#pragma once

#include <pongocad/ui/DrawingVersion.hpp>
#include <pongocad/ui/GitChanges.hpp>
#include <pongocad/ui/PastChange.hpp>

#include <QDockWidget>
#include <QThreadPool>

#include <atomic>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

class QAction;
class QCheckBox;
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

/// HISTORY: the commits of the repository that the file at hand lies in, and what
/// they changed in each file; or the versions of that file alone, from git and, of
/// a drawing, saved beside it. Versions are read in the background, only when they
/// are to be seen.
class HistoryPanel final : public QDockWidget {
    Q_OBJECT

public:
    /// What the main window does. `path` is where the file is, or was, and a version names it in the repository.
    struct Actions {
        std::function<void()> save;
        std::function<void(const QString& path, const DrawingVersion&)> compare; ///< with the drawing as it is now
        std::function<void(const DrawingVersion& older, const DrawingVersion& newer)> compareBoth;
        std::function<void(const QString& path, const DrawingVersion&)> open;
        std::function<void(const QString& path)> openFile; ///< as it is now
        std::function<void(const DrawingVersion&)> remove;
        std::function<void(const QString& path, PastChange)> show;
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
    /// The file whose changes are shown.
    struct Subject {
        QString path{};
        ChangedFile file{};
        std::optional<DrawingVersion> older{}; ///< none: it was not there before
        std::optional<DrawingVersion> newer{}; ///< none: it is not there any more
    };

    [[nodiscard]] QWidget* createList();
    [[nodiscard]] QWidget* createFiles();
    [[nodiscard]] QWidget* createDetails();
    void createActions();
    /// Which list of versions the file at hand needs.
    void follow();
    void read();
    void showVersions(VersionList list);
    void filter();
    void showState();
    void showHint();
    /// Indices in list_, the latest first.
    [[nodiscard]] std::vector<std::size_t> chosen() const;
    void choiceChanged();
    [[nodiscard]] std::optional<Subject> subject() const;
    void updateActions();
    void readChosen();
    void readFiles();
    void showFiles(std::expected<std::vector<ChangedFile>, QString> files);
    void readContents();
    void showContents(std::shared_ptr<const Contents> contents);
    /// How the lines of a script have changed: up to the chosen version, or from it until now.
    void readLines(bool untilNow);
    void showLines(const TextContents& contents);
    void compareChosen();

    Actions actions_;
    QString path_{};
    bool isScript_{false};
    QString root_{};         ///< of the repository; empty when there is none
    bool isWhole_{false};    ///< the commits of the whole repository
    QString source_{};       ///< what the list was read from
    std::vector<ChangedFile> files_{}; ///< of the chosen commits
    bool filesRead_{false};
    QString chosenFile_{};   ///< looked for in the next commit too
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
    QCheckBox* onlyFile_{nullptr};
    QLabel* state_{nullptr};
    QTreeWidget* versions_{nullptr};
    QTreeWidget* fileList_{nullptr};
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
