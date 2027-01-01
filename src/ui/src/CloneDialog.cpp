#include "CloneDialog.hpp"

#include "FileGroups.hpp"
#include "Translated.hpp"

#include <pongocad/ui/GitChanges.hpp>

#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDirIterator>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QProgressBar>
#include <QPushButton>
#include <QStackedWidget>
#include <QThreadPool>
#include <QVBoxLayout>

#include <atomic>
#include <expected>

namespace pongocad::ui {

namespace {

/// Drawings first, by their names from `folder`.
QStringList filesToOpen(const QString& folder) {
    QStringList drawings;
    QStringList scripts;
    const QDir root{folder};
    QDirIterator files{folder, QDir::Files | QDir::NoSymLinks, QDirIterator::Subdirectories}; // without hidden ones, as those of git
    while (files.hasNext()) {
        const ChangedFile file{.name = root.relativeFilePath(files.next())};
        if (isDrawing(file)) {
            drawings << file.name;
        } else if (isScript(file)) {
            scripts << file.name;
        }
    }
    drawings.sort(Qt::CaseInsensitive);
    scripts.sort(Qt::CaseInsensitive);
    return drawings + scripts;
}

class CloneDialog final : public QDialog {
public:
    CloneDialog(const QString& folder, QWidget* parent) : QDialog{parent} {
        setObjectName(QStringLiteral("cloneRepository"));
        setWindowTitle(tl("Get a Project from a Server"));
        pages_ = new QStackedWidget{this};
        pages_->addWidget(createQuestion(folder));
        pages_->addWidget(createFiles());
        auto* buttons = new QDialogButtonBox{this};
        go_ = buttons->addButton(tl("Get"), QDialogButtonBox::AcceptRole);
        go_->setObjectName(QStringLiteral("cloneGo"));
        leave_ = buttons->addButton(tl("Cancel"), QDialogButtonBox::RejectRole);
        connect(buttons, &QDialogButtonBox::accepted, this, [this] { isDone() ? accept() : begin(); });
        connect(buttons, &QDialogButtonBox::rejected, this, &CloneDialog::reject);
        auto* layout = new QVBoxLayout{this};
        layout->addWidget(pages_, 1);
        layout->addWidget(buttons);
        constexpr QSize kSize{560, 320};
        resize(kSize);
        update();
    }
    ~CloneDialog() override {
        stop_ = true;
        pool_.waitForDone();
    }

    void reject() override {
        if (working_) {
            stop_ = true; // closes once git has ended
            return;
        }
        QDialog::reject();
    }
    [[nodiscard]] bool isDone() const { return !target_.isEmpty(); }
    [[nodiscard]] QStringList chosen() const {
        QStringList out;
        for (const auto* item : files_->selectedItems()) {
            out << QDir{target_}.filePath(QDir::fromNativeSeparators(item->text()));
        }
        return out;
    }

private:
    QWidget* createQuestion(const QString& folder) {
        auto* page = new QWidget{this};
        auto* form = new QFormLayout{page};
        auto* about = new QLabel{tl("Makes a copy of a whole repository on this computer, with its history. On GitHub its address is under the button Code."), page};
        about->setWordWrap(true);
        form->addRow(about);
        address_ = new QLineEdit{page};
        address_->setObjectName(QStringLiteral("cloneAddress"));
        address_->setPlaceholderText(QStringLiteral("https://github.com/name/drawings.git"));
        form->addRow(tl("Address:"), address_);
        folder_ = new QLineEdit{QDir::toNativeSeparators(folder), page};
        folder_->setObjectName(QStringLiteral("cloneFolder"));
        auto* browse = new QPushButton{tl("Browse..."), page};
        auto* row = new QHBoxLayout;
        row->addWidget(folder_, 1);
        row->addWidget(browse);
        form->addRow(tl("Put it in:"), row);
        name_ = new QLineEdit{page};
        name_->setObjectName(QStringLiteral("cloneName"));
        form->addRow(tl("New folder:"), name_);
        told_ = new QLabel{page};
        told_->setObjectName(QStringLiteral("cloneTold"));
        told_->setTextFormat(Qt::PlainText); // messages of servers
        told_->setWordWrap(true);
        told_->setTextInteractionFlags(Qt::TextSelectableByMouse);
        form->addRow(told_);
        progress_ = new QProgressBar{page};
        progress_->setRange(0, 0);
        form->addRow(progress_);
        connect(address_, &QLineEdit::textChanged, this, [this](const QString& text) {
            if (!name_->isModified()) {
                name_->setText(folderForAddress(text.trimmed()));
            }
            told_->clear();
            update();
        });
        connect(folder_, &QLineEdit::textChanged, this, [this] { update(); });
        connect(name_, &QLineEdit::textChanged, this, [this] { update(); });
        connect(browse, &QPushButton::clicked, this, [this] {
            if (const auto chosen = QFileDialog::getExistingDirectory(this, tl("Put it in:"), folder_->text()); !chosen.isEmpty()) {
                folder_->setText(QDir::toNativeSeparators(chosen));
            }
        });
        question_ = {address_, folder_, browse, name_};
        return page;
    }

    QWidget* createFiles() {
        auto* page = new QWidget{this};
        auto* layout = new QVBoxLayout{page};
        got_ = new QLabel{page};
        got_->setObjectName(QStringLiteral("cloneGot"));
        got_->setTextFormat(Qt::PlainText);
        got_->setWordWrap(true);
        layout->addWidget(got_);
        files_ = new QListWidget{page};
        files_->setObjectName(QStringLiteral("cloneFiles"));
        files_->setSelectionMode(QAbstractItemView::ExtendedSelection);
        layout->addWidget(files_, 1);
        connect(files_, &QListWidget::itemSelectionChanged, this, [this] { update(); });
        connect(files_, &QListWidget::itemDoubleClicked, this, [this] { accept(); });
        return page;
    }

    void update() {
        progress_->setVisible(working_);
        for (auto* field : question_) {
            field->setEnabled(!working_);
        }
        const bool told = !address_->text().trimmed().isEmpty() && !folder_->text().trimmed().isEmpty() && !name_->text().trimmed().isEmpty();
        go_->setEnabled(isDone() ? !files_->selectedItems().isEmpty() : told && !working_);
        go_->setDefault(true);
    }

    void begin() {
        const auto address = address_->text().trimmed();
        const QDir parent{QDir::fromNativeSeparators(folder_->text().trimmed())};
        const auto name = name_->text().trimmed();
        if (const auto trouble = troubleWithAddress(address); !trouble.isEmpty()) {
            told_->setText(trouble);
            return;
        }
        if (!parent.isAbsolute() || name.contains(QLatin1Char{'/'}) || name.contains(QLatin1Char{'\\'}) || name.startsWith(QLatin1Char{'.'})) {
            told_->setText(tl("This cannot be the name of a new folder."));
            return;
        }
        working_ = true;
        stop_ = false;
        told_->setText(tl("Getting the project. A window for logging in may open..."));
        update();
        pool_.start([this, address, target = parent.filePath(name)] {
            QMetaObject::invokeMethod(this, [this, target, done = cloneRepository(address, target, &stop_)] { end(target, done); }, Qt::QueuedConnection);
        });
    }

    void end(const QString& target, const std::expected<void, QString>& done) {
        working_ = false;
        if (!done) {
            told_->setText(done.error().isEmpty() ? tl("Stopped. Nothing was left on the disk.") : done.error());
            update();
            return;
        }
        target_ = target;
        files_->clear();
        for (const auto& name : filesToOpen(target)) {
            files_->addItem(QDir::toNativeSeparators(name));
        }
        files_->setCurrentRow(0);
        got_->setText(
            tl("The project is in the folder %1.").arg(QDir::toNativeSeparators(target)) + QLatin1Char{' '}
            + (files_->count() > 0 ? tl("Choose what to open.") : tl("There are no drawings nor scripts in it yet. Save one there, and COMMIT will see it."))
        );
        pages_->setCurrentIndex(1);
        go_->setText(tl("Open"));
        leave_->setText(tl("Close"));
        update();
    }

    QStackedWidget* pages_{nullptr};
    QLineEdit* address_{nullptr};
    QLineEdit* folder_{nullptr};
    QLineEdit* name_{nullptr};
    QLabel* told_{nullptr};
    QProgressBar* progress_{nullptr};
    QList<QWidget*> question_{};
    QLabel* got_{nullptr};
    QListWidget* files_{nullptr};
    QPushButton* go_{nullptr};
    QPushButton* leave_{nullptr};
    QString target_{};
    bool working_{false};
    std::atomic<bool> stop_{false};
    QThreadPool pool_; ///< the last one: its work uses the others
};

} // namespace

std::optional<QStringList> askForClone(const QString& folder, QWidget* parent) {
    CloneDialog dialog{folder, parent};
    return dialog.exec() == QDialog::Accepted ? std::optional{dialog.chosen()} : std::nullopt;
}

} // namespace pongocad::ui
