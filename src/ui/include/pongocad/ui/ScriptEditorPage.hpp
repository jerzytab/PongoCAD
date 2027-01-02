#pragma once

#include <pongocad/automation/ScriptRun.hpp>

#include <QLatin1StringView>
#include <QStringList>
#include <QThreadPool>
#include <QWidget>

#include <functional>
#include <memory>
#include <optional>
#include <vector>

class QLabel;
class QLineEdit;
class QSplitter;
class QStackedWidget;
class QTimer;

namespace pongocad::ui {

class CodeEdit;
class ScriptErrors;
class TerminalPanel;

/// SCRIPTEDITOR: writing programs in AutoLISP and Python, and running them on the open drawing. One script is shown at a
/// time; the window has a tab for each, beside those of the drawings.
class ScriptEditorPage final : public QWidget {
    Q_OBJECT

public:
    /// What the main window does.
    struct Actions {
        /// What is in the editor, saved or not. The end comes by showEnd().
        /// `isOwn`: begun in the editor, not opened from a file.
        std::function<void(const automation::ScriptSource& source, bool isOwn)> run;
        std::function<void()> stop;
        /// Makes the commands of the file stay.
        std::function<void(const QString& path)> install;
        std::function<void()> leave; ///< back to the drawing
        std::function<void()> show;  ///< the script at hand has to be seen
        /// Looks for errors without running anything; `then` gets a text, empty when there are none, and its line or 0.
        std::function<void(const automation::ScriptSource& source, std::function<void(const QString& error, int line)> then)> check;
        /// Another panel under the scripts gives its place away; its height, 0 when there was none.
        std::function<int()> takeBottom;
        std::function<void()> bottomChanged; ///< what is under the script, or whether there are errors
        std::function<void(int index)> closed;
        /// The number of scripts, their names, or which one is at hand.
        std::function<void()> changed;
        std::function<QString()> newCopy{}; ///< a file for an automatic copy; empty when the user wants none
    };
    enum class Unsaved { Save, Discard, Cancel };
    /// In place of windows, for tests.
    struct Questions {
        std::function<QStringList()> open;
        std::function<QString(const QString& proposed)> save; ///< empty: given up
        std::function<Unsaved(const QString& name)> unsaved;
        std::function<bool(const QString& name)> overwrite; ///< a file that another program has changed
        std::function<void(const QString& text)> tell;
    };

    /// New programs are proposed to be saved in `folder`.
    ScriptEditorPage(Actions actions, QString folder, QWidget* parent = nullptr);
    ~ScriptEditorPage() override;
    void setQuestions(Questions questions) { questions_ = std::move(questions); }

    [[nodiscard]] int count() const noexcept { return static_cast<int>(pages_.size()); }
    [[nodiscard]] int current() const noexcept { return current_; } ///< -1 when there is none
    void setCurrent(int index);
    [[nodiscard]] QString name(int index) const;
    [[nodiscard]] bool isModified(int index) const;
    [[nodiscard]] QString tip(int index) const;
    [[nodiscard]] QString path(int index) const; ///< empty when it was never saved
    [[nodiscard]] QString text(int index) const;
    [[nodiscard]] int find(const QString& path) const; ///< -1 when it is not open
    /// There may be a new commit.
    void readCommitted();

    /// Brings back what was open the last time, or begins a new script; so that there is something to show.
    void prepare();
    void newFile(bool python);
    void openFile(const QString& path);
    /// A script that is not in a file yet; `path` is where it would be.
    void openCopy(const QString& path, const QByteArray& bytes);
    bool save(int index, bool elsewhere);
    /// The file has changed on the disk. What was not saved is lost, but can be undone.
    void reload(int index);
    void closeFile(int index);
    void moveFile(int from, int to);
    void undo();
    void redo();
    /// Asks what to do with what was not saved. False: the user wants to stay.
    [[nodiscard]] bool mayClose();
    void giveKeyboard();

    /// The buttons for the script at hand, to be put over the tabs.
    [[nodiscard]] QWidget* tools() const noexcept { return tools_; }
    /// What the script does, or the place of the cursor; to be put at the bottom of the window, below every panel.
    [[nodiscard]] QWidget* state() const noexcept;

    /// What is under the script, one at a time.
    enum class Bottom { None, Terminal, Errors };
    void showBottom(Bottom wanted);
    /// Shows it, or hides it when it is there.
    void toggleBottom(Bottom wanted);
    [[nodiscard]] Bottom bottom() const noexcept { return bottom_; }
    [[nodiscard]] int bottomHeight() const;
    [[nodiscard]] bool hasErrors() const;

    /// The suffix of automatic copies of scripts, which hold also where the script belongs.
    static constexpr QLatin1StringView kCopySuffix{"script"};
    /// Opens the script of a copy that was left after a failure. The copy is then one of this window.
    bool restoreCopy(const QString& file);
    /// When the program is closed and the user did not want to save.
    void dropCopies();

    void showMessage(const QString& text);
    void run();
    enum class End { Done, Failed, Stopped };
    /// A program has ended. Does nothing when the file is not open here. After a failure its `line` is marked.
    void showEnd(const QString& path, End end, const QString& problem = {}, int line = 0);

private:
    struct Page {
        CodeEdit* edit{nullptr};
        QString path{}; ///< for one that was never saved, where it would be
        bool isOwn{false};
        bool saved{false};
        QByteArray onDisk{};
        bool utf8{true}; ///< else in the old encoding of the system
        bool crlf{false};
        QString copy{};  ///< the automatic one; empty when there is none
        int copied{-1};  ///< the revision of the text in it
        int checked{-1}; ///< the revision of the text that was last looked into
        int ran{-1};     ///< and that was last run to its end or to an error
        QString error{};
        int errorLine{0};
    };

    [[nodiscard]] QWidget* createTools();
    [[nodiscard]] QWidget* createFind();
    void addPage(Page page, const QString& text);
    [[nodiscard]] Page* page();
    void showPage();
    void readCommitted(const Page& page);
    void openChosen();
    void install();
    void showFind();
    void putBottom(Bottom wanted);
    void checkScripts();
    void listErrors();
    void find(bool backwards);
    void restoreFiles();
    void rememberFiles() const;
    void keepCopies();
    static void dropCopy(Page& page);

    Actions actions_;
    Questions questions_;
    QString folder_;
    std::vector<Page> pages_{}; ///< in the order of the tabs
    int current_{-1};
    bool restored_{false};
    QTimer* copying_{nullptr};
    QTimer* checking_{nullptr};
    QSplitter* parts_{nullptr}; ///< the script over what is at the bottom
    QWidget* tools_{nullptr};
    QStackedWidget* under_{nullptr};
    TerminalPanel* terminal_{nullptr};
    ScriptErrors* errors_{nullptr};
    Bottom bottom_{Bottom::None};
    QStackedWidget* edits_{nullptr};
    QWidget* find_{nullptr};
    QLineEdit* wanted_{nullptr};
    QLabel* state_{nullptr};
    QThreadPool pool_; ///< the last one: its work uses the others
};

} // namespace pongocad::ui
