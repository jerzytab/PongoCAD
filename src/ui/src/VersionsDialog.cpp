#include <pongocad/ui/VersionsDialog.hpp>

#include "Translated.hpp"

#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <utility>

namespace pongocad::ui {

VersionsDialog::VersionsDialog(Versions versions, const QString& trouble, Remove remove, QWidget* parent)
    : QDialog{parent}, versions_{std::move(versions)}, remove_{std::move(remove)} {
    setObjectName(QStringLiteral("versionsDialog"));
    setWindowTitle(tl("Compare Drawings"));
    resize(640, 420);
    auto* layout = new QVBoxLayout{this};
    auto* about = new QLabel{trouble.isEmpty() ? tl("Versions of this drawing:") : trouble, this};
    about->setObjectName(QStringLiteral("versionsAbout"));
    about->setTextFormat(Qt::PlainText);
    about->setWordWrap(true);
    layout->addWidget(about);

    list_ = new QTreeWidget{this};
    list_->setObjectName(QStringLiteral("versions"));
    list_->setHeaderLabels({tl("Date"), tl("Author"), tl("Description")});
    list_->setRootIsDecorated(false);
    list_->setUniformRowHeights(true);
    for (const auto& version : versions_) {
        const QString author = version.commit.isEmpty() ? tl("saved here") : version.author;
        auto* row = new QTreeWidgetItem{list_, {QLocale{}.toString(version.date, QLocale::ShortFormat), author, version.description}};
        row->setToolTip(2, version.description.toHtmlEscaped());
    }
    list_->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    list_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    layout->addWidget(list_, 1);

    auto* buttons = new QHBoxLayout;
    auto* file = new QPushButton{tl("Choose File..."), this};
    file->setObjectName(QStringLiteral("versionsFile"));
    file->setAutoDefault(false);
    removeButton_ = new QPushButton{tl("Delete Version..."), this};
    removeButton_->setObjectName(QStringLiteral("versionsRemove"));
    removeButton_->setToolTip(tl("Only versions saved here can be deleted, not those in git."));
    removeButton_->setAutoDefault(false);
    compare_ = new QPushButton{tl("Compare"), this};
    compare_->setObjectName(QStringLiteral("versionsCompare"));
    compare_->setDefault(true);
    auto* cancel = new QPushButton{tl("Cancel"), this};
    cancel->setAutoDefault(false);
    buttons->addWidget(file);
    buttons->addWidget(removeButton_);
    buttons->addStretch(1);
    buttons->addWidget(compare_);
    buttons->addWidget(cancel);
    layout->addLayout(buttons);

    connect(file, &QPushButton::clicked, this, [this] {
        wantsFile_ = true;
        accept();
    });
    connect(removeButton_, &QPushButton::clicked, this, &VersionsDialog::removeCurrent);
    connect(compare_, &QPushButton::clicked, this, &QDialog::accept);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(list_, &QTreeWidget::itemDoubleClicked, this, &QDialog::accept);
    connect(list_, &QTreeWidget::currentItemChanged, this, &VersionsDialog::updateButtons);
    list_->setCurrentItem(list_->topLevelItem(0));
    updateButtons();
}

const DrawingVersion* VersionsDialog::current() const {
    const int at = list_->indexOfTopLevelItem(list_->currentItem());
    return at < 0 ? nullptr : &versions_[static_cast<std::size_t>(at)];
}

std::optional<DrawingVersion> VersionsDialog::chosen() const {
    const auto* version = current();
    return wantsFile_ || version == nullptr ? std::nullopt : std::optional{*version};
}

void VersionsDialog::removeCurrent() {
    const auto* version = current();
    if (version == nullptr || !remove_(*version)) {
        return;
    }
    versions_.erase(versions_.begin() + (version - versions_.data()));
    const QSignalBlocker quiet{list_}; // the rows and the versions go together
    delete list_->currentItem();
    updateButtons();
}

void VersionsDialog::updateButtons() {
    const auto* version = current();
    compare_->setEnabled(version != nullptr);
    removeButton_->setEnabled(version != nullptr && !version->saved.isEmpty());
}

} // namespace pongocad::ui
