#include <pongocad/ui/VersionsDialog.hpp>

#include "Translated.hpp"

#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <utility>

namespace pongocad::ui {

VersionsDialog::VersionsDialog(Versions versions, QWidget* parent) : QDialog{parent}, versions_{std::move(versions)} {
    setObjectName(QStringLiteral("versionsDialog"));
    setWindowTitle(tl("Compare Drawings"));
    resize(640, 420);
    auto* layout = new QVBoxLayout{this};
    auto* about = new QLabel{versions_ ? tl("Versions of this drawing in the git repository:") : versions_.error(), this};
    about->setObjectName(QStringLiteral("versionsAbout"));
    about->setTextFormat(Qt::PlainText);
    about->setWordWrap(true);
    layout->addWidget(about);

    list_ = new QTreeWidget{this};
    list_->setObjectName(QStringLiteral("versions"));
    list_->setHeaderLabels({tl("Date"), tl("Author"), tl("Description")});
    list_->setRootIsDecorated(false);
    list_->setUniformRowHeights(true);
    if (versions_) {
        for (const auto& version : *versions_) {
            auto* row = new QTreeWidgetItem{list_, {QLocale{}.toString(version.date, QLocale::ShortFormat), version.author, version.description}};
            row->setToolTip(2, version.description.toHtmlEscaped());
        }
    }
    list_->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    list_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    layout->addWidget(list_, 1);

    auto* buttons = new QHBoxLayout;
    auto* file = new QPushButton{tl("Choose File..."), this};
    file->setObjectName(QStringLiteral("versionsFile"));
    file->setAutoDefault(false);
    auto* compare = new QPushButton{tl("Compare"), this};
    compare->setObjectName(QStringLiteral("versionsCompare"));
    compare->setDefault(true);
    auto* cancel = new QPushButton{tl("Cancel"), this};
    cancel->setAutoDefault(false);
    buttons->addWidget(file);
    buttons->addStretch(1);
    buttons->addWidget(compare);
    buttons->addWidget(cancel);
    layout->addLayout(buttons);

    connect(file, &QPushButton::clicked, this, [this] {
        wantsFile_ = true;
        accept();
    });
    connect(compare, &QPushButton::clicked, this, &QDialog::accept);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(list_, &QTreeWidget::itemDoubleClicked, this, &QDialog::accept);
    connect(list_, &QTreeWidget::currentItemChanged, compare, [compare](const QTreeWidgetItem* row) { compare->setEnabled(row != nullptr); });
    list_->setCurrentItem(list_->topLevelItem(0));
    compare->setEnabled(list_->currentItem() != nullptr);
}

std::optional<DrawingVersion> VersionsDialog::chosen() const {
    const int at = list_->indexOfTopLevelItem(list_->currentItem());
    return wantsFile_ || at < 0 ? std::nullopt : std::optional{(*versions_)[static_cast<std::size_t>(at)]};
}

} // namespace pongocad::ui
