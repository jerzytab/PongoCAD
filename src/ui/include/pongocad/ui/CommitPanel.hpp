#pragma once

#include <pongocad/core/model/Document.hpp>
#include <pongocad/ui/GitChanges.hpp>
#include <pongocad/ui/PastChange.hpp>

#include <QDockWidget>
#include <QThreadPool>

#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <vector>

class QLabel;
class QPlainTextEdit;
class QPushButton;
class QStackedWidget;
class QTimer;
class QTreeWidget;
class QTreeWidgetItem;

namespace pongocad::ui {

class DifferenceText;
class PastDifferences;
class RepositoryHint;

/// COMMIT: the files that have changed in the repository of the drawing or
/// script at hand, what has changed in each of them, and a commit of the chosen
/// ones. Git works in the background.
class CommitPanel final : public QDockWidget {
    Q_OBJECT

public:
    /// What the main window does. Paths are whole.
    struct Actions {
        /// The drawing as it is in the program; none when it is not open.
        std::function<std::optional<core::model::Document>(const QString& path)> document;
        /// The same for a script.
        std::function<std::optional<QString>(const QString& path)> text;
        std::function<void(const QString& path)> openScript;
        std::function<bool(const QString& root)> isTrusted;
        /// Whether the programs of the repository may run; none: no commit.
        std::function<std::optional<bool>(const RepositoryState&)> allowPrograms;
        /// The same for sending, where there is no way without them.
        std::function<bool(const RepositoryState&)> allowSending;
        /// False when git does not know the author and the user has not told.
        std::function<bool(const QString& root)> askAuthor;
        std::function<bool(const QStringList& paths)> save; ///< those that are open and modified
        std::function<void(const QString& path, PastChange)> show;
        std::function<void()> hide;
        std::function<void()> saveFile; ///< the one at hand, which has no file yet
        std::function<void()> create;   ///< a repository in the folder of the file
        std::function<void()> help;
        std::function<void(const QString& root)> addServer;
        std::function<void()> committed;
        std::function<void(bool any)> waiting; ///< drawings or scripts that could be committed
    };

    explicit CommitPanel(Actions actions, QWidget* parent = nullptr);
    ~CommitPanel() override;

    /// The drawing or script at hand. `path` is empty when it has no file;
    /// `unsaved` are the open ones with changes. Nothing happens when both are as before.
    void setFile(const QString& path, const QStringList& unsaved);
    /// Something may have changed in the files.
    void refresh();
    /// The drawing does not show the chosen change any more.
    void forgetChange();
    /// From the menu; when it cannot be done, the panel says why.
    void sendWaiting();
    void askForServer();
    /// Before something changes that reading a drawing uses.
    void waitUntilRead();

private:
    struct Contents;
    struct TextContents;

    [[nodiscard]] QWidget* createFiles();
    [[nodiscard]] QWidget* createDetails();
    [[nodiscard]] QWidget* createMessage();
    void read();
    void showRepository(RepositoryState state);
    void fillFiles();
    void showState();
    [[nodiscard]] bool isTickedAtFirst(const ChangedFile& file) const;
    [[nodiscard]] QString pathOf(const ChangedFile& file) const;
    [[nodiscard]] const ChangedFile* fileOf(const QTreeWidgetItem* row) const;
    [[nodiscard]] std::vector<ChangedFile> ticked() const;
    void tickChanged(QTreeWidgetItem* row);
    void updateButtons();
    void choiceChanged();
    void readContents();
    void showContents(std::shared_ptr<const Contents> contents);
    void readText(const ChangedFile& file);
    void showText(const TextContents& contents);
    void showResult(const QString& text);
    void commit(bool andSend);
    [[nodiscard]] bool beginCommit(bool andSend);
    void send();
    void sent(const std::expected<void, QString>& done);
    void committed(const std::expected<void, QString>& done, bool andSend);

    Actions actions_;
    QString path_{};
    QStringList unsaved_{};
    RepositoryState state_{};
    QString trouble_{};
    std::map<QString, bool> ticks_{}; ///< by the user
    bool reading_{false};
    bool again_{false}; ///< something has changed while reading
    bool committing_{false}; ///< or sending
    bool sending_{false};
    QString chosen_{}; ///< the name of the file with details
    std::atomic<bool> stop_{false};
    std::atomic<bool> stopSending_{false};
    std::atomic<int> askedContents_{0};
    std::shared_ptr<const Contents> contents_{};
    QTimer* wait_{nullptr};
    QWidget* main_{nullptr};
    QLabel* about_{nullptr};
    RepositoryHint* hint_{nullptr}; ///< in place of all the rest
    QTreeWidget* files_{nullptr};
    QLabel* summary_{nullptr};
    QStackedWidget* details_{nullptr}; ///< of a drawing or of a text
    PastDifferences* changes_{nullptr};
    DifferenceText* lines_{nullptr};
    QPlainTextEdit* message_{nullptr};
    QLabel* result_{nullptr};
    QLabel* branch_{nullptr};
    QPushButton* commit_{nullptr};
    QPushButton* commitAndSend_{nullptr};
    QPushButton* send_{nullptr}; ///< also adds a server and gives up sending
    QThreadPool pool_; ///< the last one: its work uses the others
};

} // namespace pongocad::ui
