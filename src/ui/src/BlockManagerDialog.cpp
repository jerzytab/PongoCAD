#include <microcad/ui/BlockManagerDialog.hpp>

#include <microcad/core/model/References.hpp>

#include <microcad/core/commands/BlockCommands.hpp>

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QIcon>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>

#include <utility>

namespace microcad::ui {

BlockManagerDialog::BlockManagerDialog(
    const core::model::Document& document, Preview preview, Execute execute, QWidget* parent
)
    : QDialog{parent}, document_{document}, preview_{std::move(preview)}, execute_{std::move(execute)} {
    setWindowTitle(QStringLiteral("Bloki"));
    auto* layout = new QVBoxLayout{this};
    auto* row = new QHBoxLayout;
    layout->addLayout(row, 1);

    blocks_ = new QListWidget{this};
    blocks_->setObjectName(QStringLiteral("managedBlocks"));
    blocks_->setViewMode(QListView::IconMode);
    blocks_->setMovement(QListView::Static);
    blocks_->setResizeMode(QListView::Adjust);
    blocks_->setIconSize(QSize{128, 96});
    blocks_->setGridSize(QSize{148, 130});
    blocks_->setMinimumSize(480, 290);
    row->addWidget(blocks_, 1);

    auto* column = new QVBoxLayout;
    row->addLayout(column);
    const auto add = [&](const QString& text, const char* name, auto action) {
        auto* button = new QPushButton{text, this};
        button->setObjectName(QString::fromLatin1(name));
        button->setAutoDefault(false);
        connect(button, &QPushButton::clicked, this, action);
        column->addWidget(button);
        return button;
    };
    edit_ = add(QStringLiteral("Edytuj zawartość"), "editBlock", [this] { leaveFor(Next::Edit); });
    insert_ = add(QStringLiteral("Wstaw..."), "insertBlock", [this] { leaveFor(Next::Insert); });
    rename_ = add(QStringLiteral("Zmień nazwę..."), "renameBlock", [this] { askForName(); });
    remove_ = add(QStringLiteral("Usuń"), "removeBlock", [this] { removeChosen(); });
    column->addStretch(1);
    removeUnused_ = add(QStringLiteral("Usuń nieużywane"), "removeUnusedBlocks", [this] { removeUnused(); });

    details_ = new QLabel{this};
    details_->setObjectName(QStringLiteral("blockDetails"));
    layout->addWidget(details_);

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Close, this};
    buttons->button(QDialogButtonBox::Close)->setText(QStringLiteral("Zamknij"));
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    connect(blocks_, &QListWidget::currentItemChanged, this, [this] { refresh(); });
    connect(blocks_, &QListWidget::itemDoubleClicked, this, [this] { leaveFor(Next::Edit); });
    fill({});
}

std::string BlockManagerDialog::chosenBlock() const {
    const auto* item = blocks_->currentItem();
    return item != nullptr ? item->data(Qt::UserRole).toString().toStdString() : std::string{};
}

void BlockManagerDialog::fill(const std::string& chosen) {
    blocks_->clear();
    for (const auto& block : document_.blocks()) {
        if (core::model::isReference(*block)) {
            continue; // those are in ODNOŚNIKI
        }
        const auto name = QString::fromStdString(block->name);
        auto* item = new QListWidgetItem{QIcon{preview_(block, blocks_->iconSize())}, name, blocks_};
        item->setData(Qt::UserRole, name);
        item->setToolTip(name);
    }
    blocks_->sortItems();
    blocks_->setCurrentRow(0);
    for (int i = 0; i < blocks_->count(); ++i) {
        if (blocks_->item(i)->data(Qt::UserRole).toString().toStdString() == chosen) {
            blocks_->setCurrentRow(i);
        }
    }
    refresh();
}

void BlockManagerDialog::refresh() {
    const auto block = document_.findBlock(chosenBlock());
    const auto use = block ? core::commands::blockUse(document_, block->name) : core::commands::BlockUse{};
    edit_->setEnabled(block != nullptr);
    insert_->setEnabled(block != nullptr);
    rename_->setEnabled(block != nullptr);
    const bool used = use.inserts + use.inBlocks > 0;
    remove_->setEnabled(block && !used);
    remove_->setToolTip(used ? QStringLiteral("Najpierw wymaż wszystkie wstawienia tego bloku.") : QString{});
    removeUnused_->setEnabled(!core::commands::unusedBlocks(document_).empty());
    if (!block) {
        details_->setText(QStringLiteral("Rysunek nie ma bloków. Utwórz blok poleceniem BLOK."));
        return;
    }
    details_->setText(QStringLiteral("Obiektów: %1   ·   Wstawień w rysunku: %2   ·   W innych blokach: %3")
                          .arg(block->entities.size())
                          .arg(use.inserts)
                          .arg(use.inBlocks));
}

QString BlockManagerDialog::renameChosen(const QString& newName) {
    const auto old = chosenBlock();
    const auto name = newName.trimmed().toStdString();
    if (!core::model::isValidBlockName(name)) {
        return QStringLiteral("Nazwa nie może być pusta ani zawierać znaków < > / \\ \" : ; ? * | , = `");
    }
    if (name == old) {
        return {};
    }
    if (const auto other = document_.findBlock(name); other && other != document_.findBlock(old)) {
        return QStringLiteral("Blok „%1” już istnieje.").arg(newName.trimmed());
    }
    execute_(std::make_unique<core::commands::RenameBlockCommand>(old, name));
    fill(name);
    return {};
}

void BlockManagerDialog::removeChosen() {
    if (auto change = core::commands::removeBlocks(document_, {chosenBlock()})) {
        execute_(std::move(change));
    }
    fill({});
}

void BlockManagerDialog::removeUnused() {
    if (auto change = core::commands::removeBlocks(document_, core::commands::unusedBlocks(document_))) {
        execute_(std::move(change));
    }
    fill(chosenBlock());
}

void BlockManagerDialog::askForName() {
    QString name = QString::fromStdString(chosenBlock());
    for (;;) {
        bool accepted = false;
        name = QInputDialog::getText(
            this, QStringLiteral("Zmień nazwę bloku"), QStringLiteral("Nowa nazwa:"), QLineEdit::Normal, name, &accepted
        );
        if (!accepted) {
            return;
        }
        const QString error = renameChosen(name);
        if (error.isEmpty()) {
            return;
        }
        QMessageBox::warning(this, windowTitle(), error);
    }
}

void BlockManagerDialog::leaveFor(Next next) {
    if (!chosenBlock().empty()) {
        next_ = next;
        accept();
    }
}

} // namespace microcad::ui
