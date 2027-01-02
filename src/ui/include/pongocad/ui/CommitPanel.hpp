#pragma once

#include <pongocad/core/model/Document.hpp>
#include <pongocad/ui/GitChanges.hpp>
#include <pongocad/ui/PastChange.hpp>

#include <pongocad/io/native/DrawingMerge.hpp>

#include <QDockWidget>
#include <QElapsedTimer>
#include <QThreadPool>

#include <atomic>
#include <expected>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <vector>

class QCheckBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QStackedWidget;
class QTimer;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;

namespace pongocad::ui {

class DifferenceText;
class PastDifferences;
class RepositoryHint;
struct BranchMerge;
struct DrawingDifference;
struct LinesDifference;

/// COMMIT: the files that have changed in the repository of the drawing or
/// script at hand, what has changed in each of them, and a commit of the chosen
/// ones; also the branches. Git works in the background.
class CommitPanel final : public QDockWidget {
    Q_OBJECT

public:
    /// What the main window does. Paths are whole.
    enum class LargeFiles { Commit, LeaveOut, Cancel };
    struct Actions {
        /// The drawing as it is in the program; none when it is not open.
        std::function<std::optional<core::model::Document>(const QString& path)> document;
        /// The same for a script.
        std::function<std::optional<QString>(const QString& path)> text;
        /// Beside the one in the last commit.
        std::function<void(const QString& root, const ChangedFile& file)> showDifference;
        std::function<bool(const QString& root)> isTrusted;
        /// Whether the programs of the repository may run; none: nothing is done. Not
        /// every work can do without them.
        std::function<std::optional<bool>(const RepositoryState&, bool canDoWithout)> allowPrograms;
        /// The same for talking to the server, where there is no way without them.
        std::function<bool(const RepositoryState&)> allowServer;
        /// False when git does not know the author and the user has not told.
        std::function<bool(const QString& root)> askAuthor;
        /// What to do with files that servers refuse.
        std::function<LargeFiles(const std::vector<ChangedFile>& files)> askAboutLarge;
        std::function<bool(const QStringList& paths)> save; ///< those that are open and modified
        std::function<void(const QString& path, PastChange)> show;
        std::function<void()> hide;
        std::function<void()> saveFile; ///< the one at hand, which has no file yet
        std::function<void()> create;   ///< a repository in the folder of the file
        std::function<void()> clone;    ///< a whole one from a server
        std::function<void()> help;
        std::function<bool(const QString& root)> addServer; ///< asks; false: there is none
        std::function<std::optional<QString>(const RepositoryState&)> nameBranch; ///< a new one
        /// Which of the changed files to roll back; `chosen` is the one at hand.
        std::function<std::vector<ChangedFile>(const std::vector<ChangedFile>& files, const QString& chosen)> chooseForRollBack;
        /// Saves the open files of the repository, once the user agrees.
        std::function<bool(const QString& root)> saveAll;
        /// Which branch to take changes from, unless it is given; null: none.
        std::function<std::shared_ptr<const BranchMerge>(const RepositoryState&, bool trusted, const QString& other)> chooseMerge;
        /// The server has refused the commits, as it has others that are not here.
        std::function<bool()> mayGetCommits;
        /// There are questions to the user; then finishMerge() is called.
        std::function<void(std::shared_ptr<const BranchMerge>)> askAboutMerge;
        std::function<void(std::shared_ptr<const BranchMerge>)> merged;
        /// What was asked about is not merged. The trouble is empty when the user has given up.
        std::function<void(const QString& trouble)> notMerged;
        std::function<bool()> mayWithdrawMerge;
        std::function<void()> mergeWithdrawn;
        std::function<void()> filesMayChange; ///< git is about to write
        /// It has written. The `given` ones are read again even when they have changes that are not saved.
        std::function<void(const QStringList& given)> filesChanged;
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
    /// Those on the server, and then offers to merge them.
    void getCommits();
    void askForServer();
    void mergeBranches();
    void withdrawMerge();
    /// With an answer to each question.
    void finishMerge(std::shared_ptr<const BranchMerge> merge, std::vector<std::vector<io::native::Keep>> answers);
    /// Before something changes that reading a drawing uses.
    void waitUntilRead();

private:
    [[nodiscard]] QWidget* createTools();
    [[nodiscard]] QWidget* createNews();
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
    void showDrawing(std::shared_ptr<const DrawingDifference> contents);
    void readText(const ChangedFile& file);
    void showText(const LinesDifference& contents);
    void showDifference();
    void fillBranches();
    void showResult(const QString& text);
    /// The questions let other events in, so the panel is busy already while
    /// `work` asks. False from it: nothing was begun.
    void begin(const std::function<bool()>& work);
    void setSignsOff(bool on);
    void commit(bool andSend);
    [[nodiscard]] bool beginCommit(bool andSend);
    void rollBack();
    void switchTo(const QString& branch);
    void addBranch();
    using Work = std::function<std::expected<void, QString>(const RepositoryState& state, bool trusted)>;
    struct Said {
        QString done;
        QStringList given{}; ///< files to be read again whatever they are now
        std::function<void(const std::expected<void, QString>&)> then{};
    };
    void changeFiles(const RepositoryState& state, bool trusted, Work work, Said said);
    [[nodiscard]] bool beginMerge(std::shared_ptr<const BranchMerge> merge, std::vector<std::vector<io::native::Keep>> answers);
    [[nodiscard]] std::optional<bool> askForPrograms(bool canDoWithout);
    /// Asks for a server; then the repository is read again and `next` done.
    void addServerAnd(std::function<void()> next);
    void send();
    void sent(const std::expected<void, SendingTrouble>& done);
    void got(const std::expected<void, QString>& done);
    void mergeFrom(const QString& other);
    enum class Talk { None, Sending, Getting };
    /// False when the user does not want what it would run.
    [[nodiscard]] bool beginTalk(Talk talk, const QString& text);
    void endTalk(const QString& text);
    void committed(const std::expected<void, QString>& done, bool andSend);

    Actions actions_;
    QString path_{};
    QStringList unsaved_{};
    RepositoryState state_{};
    QString trouble_{};
    std::map<QString, bool> ticks_{}; ///< by the user
    QElapsedTimer ticked_{}; ///< since the last tick
    bool reading_{false};
    bool again_{false}; ///< something has changed while reading
    bool committing_{false}; ///< or doing something else with git
    std::function<void()> next_{}; ///< once the repository is read again
    Talk talk_{Talk::None}; ///< with the server
    QString chosen_{}; ///< the name of the file with details
    std::atomic<bool> stop_{false};
    std::atomic<bool> stopTalking_{false};
    std::atomic<int> askedContents_{0};
    std::shared_ptr<const DrawingDifference> contents_{};
    QTimer* wait_{nullptr};
    QWidget* tools_{nullptr};
    QWidget* main_{nullptr};
    QLabel* about_{nullptr};
    QWidget* news_{nullptr}; ///< there is something on the server
    QLabel* newsText_{nullptr};
    QPushButton* getNews_{nullptr};
    RepositoryHint* hint_{nullptr}; ///< in place of all the rest
    QTreeWidget* files_{nullptr};
    QLabel* summary_{nullptr};
    QStackedWidget* details_{nullptr}; ///< of a drawing or of a text
    PastDifferences* changes_{nullptr};
    DifferenceText* lines_{nullptr};
    QPlainTextEdit* message_{nullptr};
    QCheckBox* signOff_{nullptr};
    QLabel* result_{nullptr};
    QToolButton* rollBack_{nullptr};
    QToolButton* difference_{nullptr};
    QToolButton* merge_{nullptr};
    QToolButton* branch_{nullptr};
    QPushButton* commit_{nullptr};
    QPushButton* commitAndSend_{nullptr};
    QToolButton* send_{nullptr}; ///< also gives up sending
    QToolButton* get_{nullptr};  ///< the same for getting
    QThreadPool pool_; ///< the last one: its work uses the others
};

} // namespace pongocad::ui
