#include "MergeDialog.hpp"

#include "GitMerge.hpp"
#include "Translated.hpp"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QThreadPool>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <atomic>
#include <expected>
#include <utility>

namespace pongocad::ui {

namespace {

using Plan = std::expected<BranchMerge, QString>;

QString fateOf(const FileMerge& file) {
    if (file.kind == FileMerge::Kind::Whole) {
        return tl("a version to choose");
    }
    const auto questions = file.questions();
    return questions == 0 ? tl("will be joined") : tl("will be joined, questions: %1").arg(questions);
}

class MergeDialog final : public QDialog {
public:
    MergeDialog(const RepositoryState& state, bool trusted, const QString& other, QWidget* parent) : QDialog{parent}, state_{state}, trusted_{trusted} {
        setObjectName(QStringLiteral("mergeBranches"));
        setWindowTitle(tl("Merge Changes"));
        pool_.setMaxThreadCount(1);
        auto* layout = new QVBoxLayout{this};
        const auto label = [&](const QString& text, const char* name) {
            auto* out = new QLabel{text, this};
            out->setObjectName(QLatin1String{name});
            out->setTextFormat(Qt::PlainText); // names of others
            out->setWordWrap(true);
            layout->addWidget(out);
            return out;
        };
        label(
            other.isEmpty() ? tl("You are on the branch %1. It will get the changes from the branch:").arg(state.branch)
                            : tl("The server has commits that are not on this computer yet. They will be added to your branch %1.").arg(state.branch),
            "mergeInto"
        );
        from_ = new QComboBox{this};
        from_->setObjectName(QStringLiteral("mergeFrom"));
        auto names = state.branches;
        names.removeAll(state.branch);
        from_->addItems(other.isEmpty() ? names + state.serverBranches : QStringList{other});
        from_->setCurrentIndex(std::max(0, from_->findText(QStringLiteral("main"))));
        from_->setVisible(other.isEmpty());
        layout->addWidget(from_);
        about_ = label({}, "mergeAbout");
        files_ = new QTreeWidget{this};
        files_->setObjectName(QStringLiteral("mergeFiles"));
        files_->setHeaderHidden(true);
        files_->setColumnCount(2);
        files_->setRootIsDecorated(false);
        files_->header()->setStretchLastSection(false);
        files_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
        files_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
        layout->addWidget(files_, 1);
        label(
            other.isEmpty() ? tl("The other branch stays as it is. You can withdraw the merge until you push it.") : tl("Nothing is pushed yet. Your commits stay, and you can push them afterwards."),
            "mergeSafe"
        );
        auto* buttons = new QDialogButtonBox{this};
        merge_ = buttons->addButton(tl("Merge"), QDialogButtonBox::AcceptRole);
        merge_->setObjectName(QStringLiteral("mergeStart"));
        buttons->addButton(tl("Cancel"), QDialogButtonBox::RejectRole);
        layout->addWidget(buttons);
        connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        connect(from_, &QComboBox::currentTextChanged, this, [this] { read(); });
        constexpr QSize kSize{560, 420};
        resize(kSize);
        read();
    }
    ~MergeDialog() override {
        stop_ = true;
        pool_.waitForDone();
    }

    [[nodiscard]] std::shared_ptr<const BranchMerge> plan() const { return plan_; }

private:
    void read() {
        stop_ = true; // the one before
        pool_.waitForDone();
        stop_ = false;
        plan_.reset();
        files_->clear();
        merge_->setEnabled(false);
        about_->setText(tl("Comparing the branches..."));
        pool_.start([this, asked = ++asked_, other = from_->currentText()] {
            auto plan = std::make_shared<Plan>(planMerge(state_, other, trusted_, &stop_));
            QMetaObject::invokeMethod(this, [this, asked, plan] {
                if (asked == asked_) {
                    show(*plan);
                }
            }, Qt::QueuedConnection);
        });
    }

    void show(Plan& plan) {
        if (!plan) {
            about_->setText(plan.error());
            return;
        }
        if (plan->commits == 0) {
            about_->setText(tl("There is nothing to merge: %1 has all the changes from %2 already.").arg(state_.branch, plan->other));
            return;
        }
        if (!plan->inTheWay.isEmpty()) {
            about_->setText(tl("The merge would write over files with changes that you have not committed. Commit them or roll them back first: %1").arg(plan->inTheWay.join(QStringLiteral(", "))));
            return;
        }
        const auto add = [this](const FileMerge& file, const QString& fate) {
            auto* row = new QTreeWidgetItem{files_, {QDir::toNativeSeparators(file.name), fate}};
            row->setToolTip(0, row->text(0).toHtmlEscaped());
        };
        for (const auto& file : plan->both) {
            add(file, fateOf(file));
        }
        for (const auto& file : plan->taken) {
            add(file, !file.theirs.exists() ? tl("will be deleted") : file.mine.exists() ? tl("will be replaced with the newer one") : tl("new file"));
        }
        const auto questions = plan->questions();
        about_->setText(
            (plan->unrelated ? tl("These branches began separately, as if they were two projects. That is fine when the server made a file such as README by itself; otherwise check the address of the server.") + QLatin1Char{' '} : QString{})
            + tl("Commits to come: %1. Files: %2.").arg(plan->commits).arg(plan->both.size() + plan->taken.size()) + QLatin1Char{' '}
            + (questions == 0 ? tl("The changes do not clash, so there will be no questions.")
                              : tl("Some things were changed in both branches. Questions to answer: %1. No file changes before you answer them.").arg(questions))
        );
        merge_->setText(questions == 0 ? tl("Merge") : tl("Go to the Questions"));
        merge_->setEnabled(true);
        merge_->setDefault(true);
        plan_ = std::make_shared<const BranchMerge>(std::move(*plan));
    }

    RepositoryState state_;
    bool trusted_;
    std::shared_ptr<const BranchMerge> plan_{};
    QComboBox* from_{nullptr};
    QLabel* about_{nullptr};
    QTreeWidget* files_{nullptr};
    QPushButton* merge_{nullptr};
    int asked_{0};
    std::atomic<bool> stop_{false};
    QThreadPool pool_; ///< the last one: its work uses the others
};

} // namespace

std::shared_ptr<const BranchMerge> askForMerge(const RepositoryState& state, bool trusted, const QString& other, QWidget* parent) {
    MergeDialog dialog{state, trusted, other, parent};
    return dialog.exec() == QDialog::Accepted ? dialog.plan() : nullptr;
}

} // namespace pongocad::ui
