#pragma once

#include "GitMerge.hpp"

#include <pongocad/ui/DifferencePage.hpp>

#include <QString>
#include <QThreadPool>
#include <QWidget>

#include <atomic>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

class QLabel;
class QPushButton;
class QStackedWidget;
class QToolButton;
class QTreeWidget;

namespace pongocad::ui {

class MergeDrawings;
class MergeLines;
struct ShownVersions;

/// A tab for merging a branch: first what to keep where both branches have changed something, and then what has come.
/// No file changes until all is answered.
class MergePage final : public QWidget {
public:
    struct Actions {
        std::function<void(std::shared_ptr<const BranchMerge>, MergeAnswers)> finish;
        std::function<void()> giveUp;
        std::function<void()> withdraw;
        DifferencePage::Actions files;
    };

    explicit MergePage(Actions actions, QWidget* parent = nullptr);
    ~MergePage() override;

    void ask(std::shared_ptr<const BranchMerge> merge);
    void showDone(std::shared_ptr<const BranchMerge> merge);
    /// The answers stay, and the user may try again.
    void showTrouble(const QString& trouble);
    /// There are answers that would be lost.
    [[nodiscard]] bool isUnfinished() const;
    [[nodiscard]] QString other() const; ///< the branch
    [[nodiscard]] QString path() const;  ///< of some file in the repository
    void refresh();
    /// Before something changes that reading a drawing uses.
    void waitUntilRead();

private:
    struct Question {
        std::size_t file{0};
        std::size_t index{0};
        std::optional<Keep> answer{};
    };

    [[nodiscard]] QWidget* createQuestions();
    [[nodiscard]] QWidget* createDone();
    [[nodiscard]] QWidget* createAnswers();
    void fillQuestions();
    void showQuestion(std::size_t question);
    void showWhole(const FileMerge& file);
    void showDrawing(std::size_t file, bool go);
    void showAnswers();
    void answer(Keep keep);
    void answerRest(Keep keep);
    void goOn(); ///< to the next question without an answer
    void finish();
    [[nodiscard]] std::vector<Keep> answersOf(std::size_t file) const;
    [[nodiscard]] std::size_t left() const;

    Actions actions_;
    std::shared_ptr<const BranchMerge> merge_{};
    bool done_{false};
    bool busy_{false};
    std::vector<Question> questions_{};
    std::size_t at_{0};
    std::optional<std::size_t> drawn_{}; ///< the file whose versions are shown
    std::atomic<int> asked_{0};
    std::vector<ChangedFile> came_{};
    QStackedWidget* parts_{nullptr};
    QLabel* title_{nullptr};
    QLabel* progress_{nullptr};
    QLabel* question_{nullptr};
    QLabel* trouble_{nullptr};
    QLabel* whole_{nullptr};
    QTreeWidget* list_{nullptr};
    QStackedWidget* views_{nullptr};
    MergeDrawings* drawings_{nullptr};
    MergeLines* lines_{nullptr};
    QPushButton* mine_{nullptr};
    QPushButton* theirs_{nullptr};
    QPushButton* both_{nullptr};
    QPushButton* next_{nullptr};
    QToolButton* rest_{nullptr};
    QPushButton* giveUp_{nullptr};
    QPushButton* finish_{nullptr};
    QPushButton* withdraw_{nullptr};
    QLabel* told_{nullptr};
    QTreeWidget* files_{nullptr};
    DifferencePage* difference_{nullptr};
    QThreadPool pool_; ///< the last one: its work uses the others
};

} // namespace pongocad::ui
