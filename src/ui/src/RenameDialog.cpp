#include <pongocad/ui/RenameDialog.hpp>

#include "Translated.hpp"

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

#include <array>
#include <utility>

namespace pongocad::ui {

using core::commands::NamedKind;
using core::commands::NameProblem;

namespace {

constexpr std::array kKinds{
    std::pair{NamedKind::Blocks, "Blocks"},
    std::pair{NamedKind::Layers, "Layers"},
    std::pair{NamedKind::LayerStates, "Layer States"},
    std::pair{NamedKind::TextStyles, "Text Styles"},
    std::pair{NamedKind::DimensionStyles, "Dimension Styles"},
    std::pair{NamedKind::LeaderStyles, "Multileader Styles"},
    std::pair{NamedKind::MultilineStyles, "Multiline Styles"},
    std::pair{NamedKind::TableStyles, "Table Styles"},
    std::pair{NamedKind::Ucs, "Coordinate Systems"},
    std::pair{NamedKind::Views, "Named Views"},
    std::pair{NamedKind::ScreenParts, "Named Viewports"},
    std::pair{NamedKind::Layouts, "Layouts"},
};

} // namespace

RenameDialog::RenameDialog(const core::model::Document& document, Execute execute, QWidget* parent)
    : QDialog{parent}, document_{document}, execute_{std::move(execute)} {
    setWindowTitle(tl("Rename"));
    resize(520, 380);
    auto* layout = new QVBoxLayout{this};
    auto* lists = new QHBoxLayout;
    kinds_ = new QListWidget{this};
    kinds_->setObjectName(QStringLiteral("renameKinds"));
    for (const auto& [kind, title] : kKinds) {
        kinds_->addItem(tl(title));
    }
    names_ = new QListWidget{this};
    names_->setObjectName(QStringLiteral("renameNames"));
    lists->addWidget(kinds_, 2);
    lists->addWidget(names_, 3);
    layout->addLayout(lists, 1);

    auto* row = new QHBoxLayout;
    row->addWidget(new QLabel{tl("New name:"), this});
    newName_ = new QLineEdit{this};
    newName_->setObjectName(QStringLiteral("renameNew"));
    row->addWidget(newName_, 1);
    rename_ = new QPushButton{tl("Change Name"), this};
    rename_->setObjectName(QStringLiteral("renameApply"));
    rename_->setDefault(true);
    row->addWidget(rename_);
    layout->addLayout(row);
    message_ = new QLabel{this};
    message_->setObjectName(QStringLiteral("renameMessage"));
    message_->setWordWrap(true);
    layout->addWidget(message_);

    auto* buttons = new QDialogButtonBox{this};
    auto* close = buttons->addButton(tl("Close"), QDialogButtonBox::RejectRole);
    close->setAutoDefault(false);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    connect(kinds_, &QListWidget::currentRowChanged, this, [this] { showNames(); });
    connect(names_, &QListWidget::currentRowChanged, this, &RenameDialog::onNameChosen);
    connect(names_, &QListWidget::itemDoubleClicked, newName_, [this] { newName_->setFocus(); });
    connect(rename_, &QPushButton::clicked, this, &RenameDialog::rename);
    kinds_->setCurrentRow(0);
}

NamedKind RenameDialog::kind() const {
    return kKinds[static_cast<std::size_t>(kinds_->currentRow())].first;
}

void RenameDialog::showNames(const QString& selected) {
    names_->clear();
    for (const auto& name : core::commands::renamableNames(document_, kind())) {
        names_->addItem(QString::fromStdString(name));
    }
    names_->sortItems();
    message_->clear();
    const auto found = names_->findItems(selected, Qt::MatchExactly | Qt::MatchCaseSensitive);
    names_->setCurrentRow(found.isEmpty() ? 0 : names_->row(found.front()));
    onNameChosen();
    if (names_->count() == 0) {
        message_->setText(tl("The drawing has nothing of this kind that could be renamed."));
    }
}

void RenameDialog::onNameChosen() {
    const auto* item = names_->currentItem();
    newName_->setText(item != nullptr ? item->text() : QString{});
    newName_->setEnabled(item != nullptr);
    newName_->selectAll();
    rename_->setEnabled(item != nullptr);
}

void RenameDialog::rename() {
    const auto* item = names_->currentItem();
    if (item == nullptr) {
        return;
    }
    const auto old = item->text();
    const auto wanted = newName_->text().trimmed();
    auto change = core::commands::rename(document_, kind(), old.toStdString(), wanted.toStdString());
    if (!change) {
        message_->setText(
            change.error() == NameProblem::Taken ? tl("The name “%1” is already used.").arg(wanted)
                                                 : tl("The name cannot be empty or contain the characters < > / \\ \" : ; ? * | , = `")
        );
        return;
    }
    if (*change) {
        execute_(std::move(*change));
        showNames(wanted);
        message_->setText(tl("“%1” is now “%2”.").arg(old, wanted));
    }
}

} // namespace pongocad::ui
