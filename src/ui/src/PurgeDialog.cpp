#include <pongocad/ui/PurgeDialog.hpp>

#include "Translated.hpp"

#include <QDialogButtonBox>
#include <QLabel>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <type_traits>
#include <utility>

namespace pongocad::ui {

namespace {

QString nameOf(const core::model::Document&, const std::string& name) {
    return QString::fromStdString(name);
}
QString nameOf(const core::model::Document& document, core::model::LayerId id) {
    return QString::fromStdString(document.findLayer(id)->name);
}
QString nameOf(const core::model::Document& document, core::model::LinetypeId id) {
    return QString::fromStdString(document.findLinetype(id)->name);
}

/// Calls visit(title, items) for every kind, in the order of the list.
template <typename Items, typename Visit>
void forEachKind(Items& items, Visit visit) {
    visit("Blocks", items.blocks);
    visit("Layers", items.layers);
    visit("Linetypes", items.linetypes);
    visit("Text Styles", items.textStyles);
    visit("Dimension Styles", items.dimensionStyles);
    visit("Multileader Styles", items.leaderStyles);
    visit("Multiline Styles", items.multilineStyles);
    visit("Table Styles", items.tableStyles);
}

} // namespace

PurgeDialog::PurgeDialog(const core::model::Document& document, QWidget* parent)
    : QDialog{parent}, document_{document}, unused_{core::commands::unusedItems(document)} {
    setWindowTitle(tl("Purge the Drawing"));
    resize(420, 480);
    auto* layout = new QVBoxLayout{this};
    auto* about = new QLabel{tl("Nothing in the drawing uses these. Clear the box of what should stay."), this};
    about->setWordWrap(true);
    layout->addWidget(about);

    tree_ = new QTreeWidget{this};
    tree_->setObjectName(QStringLiteral("unusedItems"));
    tree_->setHeaderHidden(true);
    layout->addWidget(tree_, 1);

    summary_ = new QLabel{this};
    summary_->setObjectName(QStringLiteral("purgeSummary"));
    summary_->setWordWrap(true);
    layout->addWidget(summary_);

    auto* buttons = new QDialogButtonBox{this};
    remove_ = buttons->addButton(tl("Delete Checked"), QDialogButtonBox::AcceptRole);
    remove_->setObjectName(QStringLiteral("purge"));
    buttons->addButton(tl("Cancel"), QDialogButtonBox::RejectRole);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    fill();
    // A box of a kind changes those below it: one refresh after all of them.
    connect(tree_, &QTreeWidget::itemChanged, this, [this] {
        QMetaObject::invokeMethod(this, &PurgeDialog::refresh, Qt::QueuedConnection);
    });
    refresh();
}

void PurgeDialog::fill() {
    forEachKind(unused_, [&](const char* title, const auto& items) {
        if (items.empty()) {
            return;
        }
        auto* kind = new QTreeWidgetItem{tree_, {QStringLiteral("%1 (%2)").arg(tl(title)).arg(items.size())}};
        kind->setFlags(kind->flags() | Qt::ItemIsUserCheckable | Qt::ItemIsAutoTristate);
        for (const auto& item : items) {
            auto* row = new QTreeWidgetItem{kind, {nameOf(document_, item)}};
            row->setFlags(row->flags() | Qt::ItemIsUserCheckable);
            row->setCheckState(0, Qt::Checked);
        }
        kind->setExpanded(true);
    });
}

core::commands::TableItems PurgeDialog::chosen() const {
    core::commands::TableItems out = unused_;
    int next = 0;
    forEachKind(out, [&](const char*, auto& items) {
        if (items.empty()) {
            return;
        }
        const auto* kind = tree_->topLevelItem(next++);
        std::remove_reference_t<decltype(items)> checked;
        for (std::size_t i = 0; i < items.size(); ++i) {
            if (kind->child(static_cast<int>(i))->checkState(0) == Qt::Checked) {
                checked.push_back(items[i]);
            }
        }
        items = std::move(checked);
    });
    return out;
}

void PurgeDialog::refresh() {
    if (unused_.count() == 0) {
        summary_->setText(tl("The drawing has nothing unused."));
        remove_->setEnabled(false);
        return;
    }
    const auto wanted = chosen();
    const auto going = core::commands::removableItems(document_, wanted).count();
    QString text = tl("To delete: %1").arg(going);
    if (going < wanted.count()) {
        text += QStringLiteral("\n") + tl("Checked, but used by something that stays: %1").arg(wanted.count() - going);
    }
    summary_->setText(text);
    remove_->setEnabled(going > 0);
}

} // namespace pongocad::ui
