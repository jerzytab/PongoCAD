#include "MergePage.hpp"

#include "FileGroups.hpp"
#include "MainWindowShared.hpp"
#include "MergeSides.hpp"
#include "Translated.hpp"

#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/Theme.hpp>

#include <QDir>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QMenu>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStackedWidget>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace pongocad::ui {

namespace {

constexpr int kQuestionRole = Qt::UserRole;
const QList<int> kListAndRest{300, 1000};

QLabel* plainLabel(const char* name, QWidget* parent) {
    auto* label = new QLabel{parent};
    label->setObjectName(QLatin1String{name});
    label->setTextFormat(Qt::PlainText); // names of others
    label->setWordWrap(true);
    return label;
}

QString shownAnswer(std::optional<Keep> answer) {
    if (!answer) {
        return QStringLiteral("?");
    }
    switch (*answer) {
        case Keep::Mine: return tl("yours");
        case Keep::Theirs: return tl("the other one");
        case Keep::Both: break;
    }
    return tl("both");
}

QString describe(const QString& title, const FileOfSide& side) {
    if (!side.exists()) {
        return QStringLiteral("%1\n%2").arg(title, tl("The file is not there: it was deleted."));
    }
    return QStringLiteral("%1\n%2\n%3").arg(
        title, tl("Changed: %1, %2").arg(programLocale().toString(side.date, QLocale::ShortFormat), side.author),
        tl("Size: %1").arg(programLocale().formattedDataSize(side.contents.size()))
    );
}

} // namespace

MergePage::MergePage(Actions actions, QWidget* parent) : QWidget{parent}, actions_{std::move(actions)} {
    setObjectName(QStringLiteral("mergePage"));
    pool_.setMaxThreadCount(1);
    auto* layout = new QVBoxLayout{this};
    layout->setContentsMargins(0, 0, 0, 0);
    parts_ = new QStackedWidget{this};
    parts_->addWidget(createQuestions());
    parts_->addWidget(createDone());
    layout->addWidget(parts_);
}

MergePage::~MergePage() {
    asked_ = asked_ + 1;
    pool_.waitForDone();
}

QWidget* MergePage::createQuestions() {
    auto* part = new QWidget{this};
    auto* layout = new QVBoxLayout{part};
    layout->setContentsMargins(8, 6, 8, 8);
    layout->setSpacing(6);
    auto* top = new QHBoxLayout;
    title_ = plainLabel("mergeTitle", part);
    top->addWidget(title_, 1);
    progress_ = plainLabel("mergeProgress", part);
    progress_->setWordWrap(false);
    top->addWidget(progress_);
    giveUp_ = new QPushButton{tl("Give Up"), part};
    giveUp_->setObjectName(QStringLiteral("mergeGiveUp"));
    giveUp_->setToolTip(tl("Nothing is merged, and the files stay as they are."));
    connect(giveUp_, &QPushButton::clicked, this, [this] { actions_.giveUp(); });
    top->addWidget(giveUp_);
    finish_ = new QPushButton{tl("Finish Merging"), part};
    finish_->setObjectName(QStringLiteral("mergeFinish"));
    connect(finish_, &QPushButton::clicked, this, &MergePage::finish);
    top->addWidget(finish_);
    layout->addLayout(top);
    trouble_ = plainLabel("mergeTrouble", part);
    layout->addWidget(trouble_);

    auto* sides = new QSplitter{Qt::Horizontal, part};
    sides->setChildrenCollapsible(false);
    list_ = new QTreeWidget{sides};
    list_->setObjectName(QStringLiteral("mergeQuestions"));
    list_->setHeaderHidden(true);
    list_->setColumnCount(2);
    list_->header()->setStretchLastSection(false);
    list_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    list_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    connect(list_, &QTreeWidget::currentItemChanged, this, [this](const QTreeWidgetItem* row) {
        if (row != nullptr && row->data(0, kQuestionRole).isValid()) {
            showQuestion(row->data(0, kQuestionRole).toULongLong());
        }
    });
    auto* right = new QWidget{sides};
    auto* column = new QVBoxLayout{right};
    column->setContentsMargins(0, 0, 0, 0);
    question_ = plainLabel("mergeQuestion", right);
    column->addWidget(question_);
    column->addWidget(createAnswers());
    views_ = new QStackedWidget{right};
    whole_ = plainLabel("mergeWhole", views_);
    whole_->setAlignment(Qt::AlignCenter);
    auto* seen = new QWidget{views_}; // the headings are over both kinds
    auto* rows = new QVBoxLayout{seen};
    rows->setContentsMargins(0, 0, 0, 0);
    auto* names = new QHBoxLayout;
    for (const auto& name : {tl("Your version"), tl("Result"), tl("The other version")}) {
        names->addWidget(new QLabel{name, seen}, 1);
    }
    rows->addLayout(names);
    auto* kinds = new QStackedWidget{seen};
    drawings_ = new MergeDrawings{kinds};
    lines_ = new MergeLines{kinds};
    kinds->addWidget(drawings_);
    kinds->addWidget(lines_);
    rows->addWidget(kinds, 1);
    views_->addWidget(seen);
    views_->addWidget(whole_);
    column->addWidget(views_, 1);
    sides->addWidget(list_);
    sides->addWidget(right);
    sides->setStretchFactor(0, 1);
    sides->setStretchFactor(1, 4);
    sides->setSizes(kListAndRest);
    layout->addWidget(sides, 1);
    return part;
}

QWidget* MergePage::createAnswers() {
    auto* part = new QWidget{this};
    auto* row = new QHBoxLayout{part};
    row->setContentsMargins(0, 0, 0, 0);
    const auto add = [&](const QString& text, const char* name) {
        auto* button = new QPushButton{text, part};
        button->setObjectName(QLatin1String{name});
        row->addWidget(button);
        return button;
    };
    mine_ = add(tl("Keep Mine"), "mergeMine");
    theirs_ = add(tl("Take the Other"), "mergeTheirs");
    both_ = add(tl("Keep Both"), "mergeBoth");
    for (const auto& [button, keep] : {std::pair{mine_, Keep::Mine}, std::pair{theirs_, Keep::Theirs}, std::pair{both_, Keep::Both}}) {
        button->setCheckable(true);
        button->setStyleSheet(Theme::css(QStringLiteral("QPushButton:checked { background-color: #2e436e; border-color: #3574f0; }")));
        connect(button, &QPushButton::clicked, this, [this, keep] { answer(keep); });
    }
    rest_ = new QToolButton{part};
    rest_->setObjectName(QStringLiteral("mergeRest"));
    rest_->setText(tl("All the Rest"));
    rest_->setToolTip(tl("One answer for all the questions that have none yet"));
    rest_->setPopupMode(QToolButton::InstantPopup);
    auto* menu = new QMenu{rest_};
    menu->setStyleSheet(popupMenuStyleSheet());
    connect(menu->addAction(tl("Keep Mine Everywhere")), &QAction::triggered, this, [this] { answerRest(Keep::Mine); });
    connect(menu->addAction(tl("Take the Other Everywhere")), &QAction::triggered, this, [this] { answerRest(Keep::Theirs); });
    rest_->setMenu(menu);
    row->addWidget(rest_);
    row->addStretch(1);
    next_ = add(tl("Next Question"), "mergeNext");
    connect(next_, &QPushButton::clicked, this, &MergePage::goOn);
    return part;
}

QWidget* MergePage::createDone() {
    auto* part = new QWidget{this};
    auto* layout = new QVBoxLayout{part};
    layout->setContentsMargins(8, 6, 8, 8);
    auto* top = new QHBoxLayout;
    told_ = plainLabel("mergeTold", part);
    top->addWidget(told_, 1);
    withdraw_ = new QPushButton{tl("Withdraw the Merge"), part};
    withdraw_->setObjectName(QStringLiteral("mergeWithdraw"));
    withdraw_->setToolTip(tl("The branch and the files will be as before the merge. Possible until you push it."));
    connect(withdraw_, &QPushButton::clicked, this, [this] { actions_.withdraw(); });
    top->addWidget(withdraw_);
    layout->addLayout(top);
    auto* sides = new QSplitter{Qt::Horizontal, part};
    sides->setChildrenCollapsible(false);
    files_ = createFileGroups(QStringLiteral("mergeCame"), sides);
    difference_ = new DifferencePage{actions_.files, sides};
    connect(files_, &QTreeWidget::currentItemChanged, this, [this](const QTreeWidgetItem* row) {
        if (const auto* file = fileOfRow(came_, row)) {
            difference_->showFile(merge_->state.root, *file, merge_->mine);
        }
    });
    sides->addWidget(files_);
    sides->addWidget(difference_);
    sides->setStretchFactor(0, 1);
    sides->setStretchFactor(1, 4);
    sides->setSizes(kListAndRest);
    layout->addWidget(sides, 1);
    return part;
}

void MergePage::ask(std::shared_ptr<const BranchMerge> merge) {
    asked_ = asked_ + 1;
    drawings_->clear();
    drawn_.reset();
    merge_ = std::move(merge);
    done_ = false;
    busy_ = false;
    at_ = 0;
    questions_.clear();
    for (std::size_t file = 0; file < merge_->both.size(); ++file) {
        for (std::size_t i = 0; i < merge_->both[file].questions(); ++i) {
            questions_.push_back({file, i});
        }
    }
    title_->setText(tl("Merging changes from %1 into %2").arg(merge_->other, merge_->state.branch));
    showTrouble({});
    parts_->setCurrentIndex(0);
    fillQuestions();
}

void MergePage::showDone(std::shared_ptr<const BranchMerge> merge) {
    asked_ = asked_ + 1;
    drawings_->clear();
    drawn_.reset();
    questions_.clear();
    merge_ = std::move(merge);
    done_ = true;
    withdraw_->setVisible(!merge_->forward || !merge_->isFromServer()); // else it is on the server already
    busy_ = false;
    came_.clear();
    for (const auto* files : {&merge_->both, &merge_->taken}) {
        for (const auto& file : *files) {
            const bool now = QFileInfo::exists(QDir{merge_->state.root}.filePath(file.name));
            if (now || file.mine.exists()) {
                came_.push_back({file.name, !now ? ChangedFile::Kind::Deleted : file.mine.exists() ? ChangedFile::Kind::Changed : ChangedFile::Kind::New});
            }
        }
    }
    told_->setText(
        tl("Changes from %1 are now in %2. Choose a file to see what has come.").arg(merge_->other, merge_->state.branch) + QLatin1Char{' '}
        + tl("The program does not know whether all of it still makes sense together, so look it through.")
    );
    {
        const QSignalBlocker quiet{files_};
        fillFileGroups(*files_, came_, [](QTreeWidgetItem&, std::size_t) {});
    }
    parts_->setCurrentIndex(1);
    if (files_->topLevelItemCount() > 0) {
        files_->setCurrentItem(files_->topLevelItem(0)->child(0));
    }
}

void MergePage::showTrouble(const QString& trouble) {
    busy_ = false;
    trouble_->setText(trouble);
    trouble_->setVisible(!trouble.isEmpty());
    showAnswers();
}

bool MergePage::isUnfinished() const { return !done_ && std::ranges::any_of(questions_, [](const auto& question) { return question.answer.has_value(); }); }

QString MergePage::other() const { return merge_ ? merge_->other : QString{}; }

QString MergePage::path() const {
    if (!merge_) {
        return {};
    }
    const QDir root{merge_->state.root};
    for (const auto* files : {&merge_->both, &merge_->taken}) {
        for (const auto& file : *files) {
            if (root.exists(file.name)) {
                return root.filePath(file.name);
            }
        }
    }
    return root.filePath(QStringLiteral("-"));
}

void MergePage::refresh() {
    if (done_) {
        difference_->refresh();
    }
}

void MergePage::waitUntilRead() {
    difference_->waitUntilRead();
    asked_ = asked_ + 1;
    pool_.waitForDone();
    if (drawn_ && !done_) {
        QMetaObject::invokeMethod(this, [this] {
            drawn_.reset();
            if (!questions_.empty()) {
                showQuestion(at_);
            }
        }, Qt::QueuedConnection);
    }
}

void MergePage::fillQuestions() {
    const QSignalBlocker quiet{list_};
    list_->clear();
    QTreeWidgetItem* heading = nullptr;
    for (std::size_t i = 0; i < questions_.size(); ++i) {
        const auto& question = questions_[i];
        const auto& file = merge_->both[question.file];
        if (question.index == 0) {
            heading = new QTreeWidgetItem{list_, {QDir::toNativeSeparators(file.name)}};
            heading->setFlags(Qt::ItemIsEnabled);
            heading->setExpanded(true);
        }
        auto* row = new QTreeWidgetItem{heading, {questionOf(file, question.index), shownAnswer({})}};
        row->setData(0, kQuestionRole, static_cast<qulonglong>(i));
        row->setToolTip(0, row->text(0).toHtmlEscaped());
    }
    if (!questions_.empty()) {
        list_->setCurrentItem(list_->topLevelItem(0)->child(0));
        showQuestion(0);
    }
}

std::vector<Keep> MergePage::answersOf(std::size_t file) const {
    std::vector<Keep> out;
    for (const auto& question : questions_) {
        if (question.file == file) {
            out.push_back(question.answer.value_or(Keep::Mine));
        }
    }
    return out;
}

std::size_t MergePage::left() const {
    return static_cast<std::size_t>(std::ranges::count_if(questions_, [](const auto& question) { return !question.answer; }));
}

void MergePage::showQuestion(std::size_t question) {
    at_ = question;
    const auto& now = questions_[question];
    const auto& file = merge_->both[now.file];
    question_->setText(QStringLiteral("%1: %2").arg(QDir::toNativeSeparators(file.name), questionOf(file, now.index)));
    showAnswers();
    switch (file.kind) {
        case FileMerge::Kind::Drawing:
            views_->setCurrentIndex(0);
            
            qobject_cast<QStackedWidget*>(drawings_->parentWidget())->setCurrentWidget(drawings_);
            showDrawing(now.file, true);
            break;
        case FileMerge::Kind::Lines:
            views_->setCurrentIndex(0);
            qobject_cast<QStackedWidget*>(lines_->parentWidget())->setCurrentWidget(lines_);
            lines_->fill(file.lines, answersOf(now.file), isScript({file.name, {}}) ? std::optional{codeLanguageOf(file.name)} : std::nullopt);
            lines_->showClash(now.index);
            break;
        case FileMerge::Kind::Whole:
            views_->setCurrentIndex(1);
            showWhole(file);
            break;
    }
}

void MergePage::showWhole(const FileMerge& file) {
    whole_->setText(describe(tl("Your version"), file.mine) + QStringLiteral("\n\n") + describe(tl("The other version"), file.theirs));
}

void MergePage::showDrawing(std::size_t file, bool go) {
    asked_ = asked_ + 1;
    if (drawn_ != file) {
        drawings_->clear();
        drawn_.reset();
    }
    // The result is counted in the background; the merge stays alive with it.
    pool_.start([this, asked = asked_.load(), merge = merge_, file, go, index = questions_[at_].index, answers = answersOf(file), fresh = drawn_ != file] {
        if (asked != asked_) {
            return;
        }
        const auto& drawing = *merge->both[file].drawing;
        std::shared_ptr<ShownVersions> versions;
        if (fresh) {
            versions = std::make_shared<ShownVersions>(drawing.mine(), drawing.theirs());
            loadReferences(versions->mine);
            loadReferences(versions->theirs);
        }
        std::shared_ptr<core::model::Document> result;
        QString trouble;
        if (auto merged = drawing.result(answers)) {
            result = std::make_shared<core::model::Document>(std::move(*merged));
            loadReferences(*result);
        } else {
            trouble = QString::fromStdString(merged.error().message);
        }
        QMetaObject::invokeMethod(this, [this, asked, merge, file, index, go, versions, result, trouble] {
            if (asked != asked_) {
                return;
            }
            if (versions) {
                drawings_->fill(versions);
                drawn_ = file;
            }
            drawings_->setResult(result);
            drawings_->showConflict(merge->both[file].drawing->conflicts()[index], go || versions != nullptr);
            if (!trouble.isEmpty()) {
                showTrouble(trouble);
            }
        }, Qt::QueuedConnection);
    });
}

void MergePage::showAnswers() {
    if (questions_.empty()) {
        return;
    }
    const auto& now = questions_[at_];
    for (const auto& [button, keep] : {std::pair{mine_, Keep::Mine}, std::pair{theirs_, Keep::Theirs}, std::pair{both_, Keep::Both}}) {
        button->setChecked(now.answer == keep);
        button->setEnabled(!busy_);
    }
    both_->setVisible(merge_->both[now.file].canKeepBoth(now.index));
    const auto unanswered = left();
    progress_->setText(unanswered == 0 ? tl("All is answered.") : tl("Questions left: %1").arg(unanswered));
    next_->setEnabled(!busy_ && (unanswered > 1 || (unanswered == 1 && now.answer)));
    rest_->setEnabled(!busy_ && unanswered > 0);
    giveUp_->setEnabled(!busy_);
    finish_->setEnabled(!busy_ && unanswered == 0);
    finish_->setToolTip(unanswered == 0 ? QString{} : tl("Answer all the questions first."));
}

void MergePage::answer(Keep keep) {
    questions_[at_].answer = keep;
    list_->currentItem()->setText(1, shownAnswer(keep));
    const auto file = questions_[at_].file;
    if (merge_->both[file].kind == FileMerge::Kind::Drawing) {
        showAnswers();
        showDrawing(file, false);
    } else {
        showQuestion(at_);
    }
}

void MergePage::answerRest(Keep keep) {
    for (int i = 0; i < list_->topLevelItemCount(); ++i) {
        for (int j = 0; j < list_->topLevelItem(i)->childCount(); ++j) {
            auto* row = list_->topLevelItem(i)->child(j);
            if (auto& question = questions_[row->data(0, kQuestionRole).toULongLong()]; !question.answer) {
                question.answer = keep;
                row->setText(1, shownAnswer(keep));
            }
        }
    }
    showQuestion(at_);
}

void MergePage::goOn() {
    for (std::size_t i = 1; i <= questions_.size(); ++i) {
        const auto wanted = (at_ + i) % questions_.size();
        if (questions_[wanted].answer) {
            continue;
        }
        for (int j = 0; j < list_->topLevelItemCount(); ++j) {
            for (int k = 0; k < list_->topLevelItem(j)->childCount(); ++k) {
                if (auto* row = list_->topLevelItem(j)->child(k); row->data(0, kQuestionRole).toULongLong() == wanted) {
                    list_->setCurrentItem(row);
                    return;
                }
            }
        }
    }
}

void MergePage::finish() {
    if (busy_ || left() > 0) {
        return;
    }
    MergeAnswers answers;
    for (std::size_t i = 0; i < merge_->both.size(); ++i) {
        answers.push_back(answersOf(i));
    }
    busy_ = true;
    showAnswers();
    actions_.finish(merge_, std::move(answers));
}

} // namespace pongocad::ui
