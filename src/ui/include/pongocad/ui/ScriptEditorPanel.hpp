#pragma once

#include <pongocad/automation/ScriptRun.hpp>

#include <QDockWidget>
#include <QStringList>

#include <functional>
#include <memory>
#include <optional>
#include <vector>

class QLabel;
class QLineEdit;
class QStackedWidget;
class QTabBar;
class QToolButton;

namespace pongocad::ui {

class CodeEdit;

/// SCRIPTEDITOR: writing programs in AutoLISP and Python, and running them on the open drawing.
class ScriptEditorPanel final : public QDockWidget {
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
        std::function<void()> leave; ///< the keyboard goes back to the drawing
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
    ScriptEditorPanel(Actions actions, QString folder, QWidget* parent = nullptr);
    ~ScriptEditorPanel() override;
    void setQuestions(Questions questions) { questions_ = std::move(questions); }

    void newFile(bool python);
    void openFile(const QString& path);
    /// Asks what to do with what was not saved. False: the user wants to stay.
    [[nodiscard]] bool mayClose();
    void giveKeyboard();

    void showMessage(const QString& text);
    /// A program has ended; `problem` is empty when it went well. Does nothing when the file is not open here.
    void showEnd(const QString& path, const QString& problem, int line);

private:
    struct Page {
        CodeEdit* edit{nullptr};
        QString path{}; ///< for one that was never saved, where it would be
        bool isOwn{false};
        bool saved{false};
        QByteArray onDisk{};
        bool utf8{true}; ///< else in the old encoding of the system
        bool crlf{false};
    };

    [[nodiscard]] QWidget* createTop();
    [[nodiscard]] QWidget* createFind();
    void addPage(Page page, const QString& text);
    [[nodiscard]] Page* current();
    void showPage();
    void nameTab(int index);
    void openChosen();
    bool save(int index, bool elsewhere);
    void closePage(int index);
    void run();
    void install();
    void showFind();
    void find(bool backwards);
    void restoreFiles();
    void rememberFiles() const;

    Actions actions_;
    Questions questions_;
    QString folder_;
    std::vector<Page> pages_{}; ///< in the order of the tabs
    bool restored_{false};
    QTabBar* tabs_{nullptr};
    QStackedWidget* edits_{nullptr};
    QWidget* find_{nullptr};
    QLineEdit* wanted_{nullptr};
    QLabel* state_{nullptr};
};

} // namespace pongocad::ui
