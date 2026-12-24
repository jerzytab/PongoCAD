#include <microcad/ui/AttributeDialogs.hpp>

#include <microcad/core/model/Block.hpp>
#include <microcad/core/model/References.hpp>

#include "Translated.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace microcad::ui {

namespace model = core::model;
namespace commands = core::commands;

namespace {

QString shown(const std::string& text) {
    return QString::fromStdString(text);
}

QTableWidgetItem* cell(const std::string& text, bool editable = true) {
    auto* item = new QTableWidgetItem{shown(text)};
    if (!editable) {
        item->setFlags(item->flags() & ~Qt::ItemIsEditable);
    }
    return item;
}

QDialogButtonBox* okAndCancel(QDialog& dialog) {
    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog};
    buttons->button(QDialogButtonBox::Cancel)->setText(tl("Cancel"));
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    return buttons;
}

QTableWidget* makeTable(const char* name, const QStringList& columns, QWidget& parent) {
    auto* table = new QTableWidget{0, static_cast<int>(columns.size()), &parent};
    table->setObjectName(QLatin1String{name});
    table->setHorizontalHeaderLabels(columns);
    table->verticalHeader()->hide();
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    return table;
}

enum AttributeColumn { kTag, kPrompt, kDefault, kHidden };

} // namespace

std::vector<model::BlockPtr> ownBlocks(const model::Document& document) {
    auto out = document.blocks();
    std::erase_if(out, [](const auto& block) { return block->name.starts_with('*') || model::isReference(*block); });
    std::ranges::sort(out, [](const auto& a, const auto& b) { return shown(a->name).localeAwareCompare(shown(b->name)) < 0; });
    return out;
}

AttributeValuesDialog::AttributeValuesDialog(const model::Insert& insert, QWidget* parent) : QDialog{parent}, insert_{insert} {
    setWindowTitle(tl("Attributes of Block “%1”").arg(shown(insert.blockName())));
    resize(520, 320);
    auto* layout = new QVBoxLayout{this};
    table_ = makeTable("attributeValues", {tl("Tag"), tl("Prompt"), tl("Value")}, *this);
    for (const auto* definition : model::attributesOf(*insert.block)) {
        const int row = table_->rowCount();
        table_->insertRow(row);
        table_->setItem(row, 0, cell(definition->content, false));
        table_->setItem(row, 1, cell(definition->attribute->prompt, false));
        table_->setItem(row, 2, cell(model::attributeValue(insert, *definition)));
    }
    table_->setEditTriggers(QAbstractItemView::AllEditTriggers);
    table_->setCurrentCell(0, 2);
    layout->addWidget(table_);
    layout->addWidget(okAndCancel(*this));
}

model::Insert AttributeValuesDialog::insert() const {
    auto out = insert_;
    for (int row = 0; row < table_->rowCount(); ++row) {
        const auto tag = table_->item(row, 0)->text().toStdString();
        auto value = table_->item(row, 2)->text().toStdString();
        const auto definitions = model::attributesOf(*insert_.block);
        const auto definition = std::ranges::find(definitions, tag, [](const auto* text) { return text->content; });
        if (definition != definitions.end() && model::attributeValue(insert_, **definition) != value) {
            model::setAttributeValue(out, tag, std::move(value));
        }
    }
    return out;
}

ReplaceAttributesDialog::ReplaceAttributesDialog(
    const model::Document& document, std::vector<model::EntityId> selected, QWidget* parent
)
    : QDialog{parent}, document_{document}, selected_{std::move(selected)} {
    setWindowTitle(tl("Change Attribute Values"));
    auto* layout = new QVBoxLayout{this};
    auto* form = new QFormLayout;
    layout->addLayout(form);
    block_ = new QComboBox{this};
    block_->setObjectName(QStringLiteral("attributeBlock"));
    block_->addItem(tl("All blocks"));
    for (const auto& block : ownBlocks(document)) {
        if (!commands::attributeRows(*block).empty()) {
            block_->addItem(shown(block->name), shown(block->name));
        }
    }
    form->addRow(tl("Block:"), block_);
    tag_ = new QComboBox{this};
    tag_->setObjectName(QStringLiteral("attributeTag"));
    form->addRow(tl("Attribute:"), tag_);
    find_ = new QLineEdit{this};
    find_->setObjectName(QStringLiteral("attributeFind"));
    find_->setPlaceholderText(tl("empty: the whole value"));
    form->addRow(tl("Text to change:"), find_);
    with_ = new QLineEdit{this};
    with_->setObjectName(QStringLiteral("attributeWith"));
    form->addRow(tl("New text:"), with_);
    onlySelected_ = new QCheckBox{tl("Only in the selected blocks"), this};
    onlySelected_->setObjectName(QStringLiteral("attributeSelected"));
    onlySelected_->setEnabled(!selected_.empty());
    onlySelected_->setChecked(!selected_.empty());
    form->addRow(QString{}, onlySelected_);
    count_ = new QLabel{this};
    count_->setObjectName(QStringLiteral("attributeCount"));
    layout->addWidget(count_);
    auto* buttons = okAndCancel(*this);
    ok_ = buttons->button(QDialogButtonBox::Ok);
    ok_->setText(tl("Change"));
    layout->addWidget(buttons);

    connect(block_, &QComboBox::currentIndexChanged, this, [this] { fillTags(); });
    connect(tag_, &QComboBox::currentIndexChanged, this, [this] { count(); });
    connect(find_, &QLineEdit::textChanged, this, [this] { count(); });
    connect(with_, &QLineEdit::textChanged, this, [this] { count(); });
    connect(onlySelected_, &QCheckBox::toggled, this, [this] { count(); });
    fillTags();
}

void ReplaceAttributesDialog::fillTags() {
    const auto name = block_->currentData().toString().toStdString();
    QStringList tags;
    for (const auto& block : ownBlocks(document_)) {
        if (name.empty() || block->name == name) {
            for (const auto& row : commands::attributeRows(*block)) {
                tags << shown(row.tag);
            }
        }
    }
    tags.removeDuplicates();
    tags.sort();
    tag_->clear();
    tag_->addItem(tl("All attributes"));
    for (const auto& tag : tags) {
        tag_->addItem(tag, tag);
    }
    count();
}

commands::AttributeReplacement ReplaceAttributesDialog::replacement() const {
    commands::AttributeReplacement out{
        block_->currentData().toString().toStdString(), tag_->currentData().toString().toStdString(),
        find_->text().toStdString(), with_->text().toStdString()
    };
    if (onlySelected_->isChecked()) {
        out.among = selected_;
    }
    return out;
}

void ReplaceAttributesDialog::count() {
    // Without both texts it would clear all the values.
    const bool given = !find_->text().isEmpty() || !with_->text().isEmpty();
    const auto values = given ? commands::replaceAttributes(document_, replacement()).values : 0;
    count_->setText(tl("Values to change: %1").arg(values));
    ok_->setEnabled(values > 0);
}

BlockAttributesDialog::BlockAttributesDialog(
    model::Document& document, Execute execute, const std::string& block, QWidget* parent
)
    : QDialog{parent}, document_{document}, execute_{std::move(execute)} {
    setWindowTitle(tl("Block Attribute Manager"));
    resize(680, 400);
    auto* layout = new QVBoxLayout{this};
    auto* form = new QFormLayout;
    layout->addLayout(form);
    block_ = new QComboBox{this};
    block_->setObjectName(QStringLiteral("managedBlock"));
    for (const auto& own : ownBlocks(document)) {
        if (!commands::attributeRows(*own).empty()) {
            block_->addItem(shown(own->name));
        }
    }
    form->addRow(tl("Block:"), block_);

    auto* row = new QHBoxLayout;
    layout->addLayout(row, 1);
    table_ = makeTable("blockAttributes", {tl("Tag"), tl("Prompt"), tl("Default value"), tl("Invisible")}, *this);
    table_->horizontalHeader()->setSectionResizeMode(kHidden, QHeaderView::ResizeToContents);
    row->addWidget(table_, 1);
    auto* side = new QVBoxLayout;
    row->addLayout(side);
    const auto add = [&](const char* name, const QString& text, auto action) {
        auto* button = new QPushButton{text, this};
        button->setObjectName(QLatin1String{name});
        button->setAutoDefault(false);
        connect(button, &QPushButton::clicked, this, action);
        side->addWidget(button);
        return button;
    };
    up_ = add("attributeUp", tl("Move Up"), [this] { move(-1); });
    down_ = add("attributeDown", tl("Move Down"), [this] { move(1); });
    remove_ = add("attributeRemove", tl("Delete"), [this] { table_->removeRow(table_->currentRow()); refresh(); });
    side->addStretch();

    status_ = new QLabel{this};
    status_->setObjectName(QStringLiteral("attributeStatus"));
    status_->setWordWrap(true);
    layout->addWidget(status_);
    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Apply | QDialogButtonBox::Close, this};
    apply_ = buttons->button(QDialogButtonBox::Apply);
    apply_->setObjectName(QStringLiteral("attributeApply"));
    apply_->setText(tl("Apply"));
    buttons->button(QDialogButtonBox::Close)->setText(tl("Close"));
    connect(apply_, &QPushButton::clicked, this, &BlockAttributesDialog::apply);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    connect(table_, &QTableWidget::currentCellChanged, this, [this] { refresh(); });
    if (const int at = block_->findText(shown(block)); at >= 0) {
        block_->setCurrentIndex(at);
    }
    connect(block_, &QComboBox::currentIndexChanged, this, [this] { fill(); });
    fill();
}

void BlockAttributesDialog::fill() {
    shown_ = block_->currentText().toStdString();
    table_->setRowCount(0);
    if (const auto block = document_.findBlock(shown_)) {
        for (const auto& attribute : commands::attributeRows(*block)) {
            const int row = table_->rowCount();
            table_->insertRow(row);
            table_->setItem(row, kTag, cell(attribute.tag));
            table_->item(row, kTag)->setData(Qt::UserRole, QVariant::fromValue<qulonglong>(attribute.text.value));
            table_->setItem(row, kPrompt, cell(attribute.definition.prompt));
            table_->setItem(row, kDefault, cell(attribute.definition.defaultValue));
            auto* hidden = cell({}, false);
            hidden->setCheckState(attribute.definition.hidden ? Qt::Checked : Qt::Unchecked);
            table_->setItem(row, kHidden, hidden);
        }
    }
    status_->setText(block_->count() == 0 ? tl("No block of this drawing has attributes. ATTDEF defines them.") : QString{});
    refresh();
}

void BlockAttributesDialog::refresh() {
    const int row = table_->currentRow();
    up_->setEnabled(row > 0);
    down_->setEnabled(row >= 0 && row + 1 < table_->rowCount());
    remove_->setEnabled(row >= 0);
    apply_->setEnabled(block_->count() > 0);
}

void BlockAttributesDialog::move(int by) {
    const int from = table_->currentRow();
    const int to = from + by;
    if (from < 0 || to < 0 || to >= table_->rowCount()) {
        return;
    }
    for (int column = 0; column < table_->columnCount(); ++column) {
        auto* moved = table_->takeItem(from, column);
        table_->setItem(from, column, table_->takeItem(to, column));
        table_->setItem(to, column, moved);
    }
    table_->setCurrentCell(to, table_->currentColumn());
}

void BlockAttributesDialog::apply() {
    std::vector<commands::AttributeRow> rows;
    for (int row = 0; row < table_->rowCount(); ++row) {
        const auto text = [&](int column) { return table_->item(row, column)->text().toStdString(); };
        rows.push_back({
            model::EntityId{table_->item(row, kTag)->data(Qt::UserRole).toULongLong()}, text(kTag),
            {text(kPrompt), text(kDefault), table_->item(row, kHidden)->checkState() == Qt::Checked}
        });
    }
    auto change = commands::changeAttributes(document_, shown_, rows);
    if (!change) {
        status_->setText(shown(change.error()));
        return;
    }
    execute_(std::move(*change));
    fill(); // the texts have other numbers now
    status_->setText(tl("Block “%1” changed.").arg(shown(shown_)));
}

BlockDescriptionDialog::BlockDescriptionDialog(const model::Document& document, const std::string& block, QWidget* parent)
    : QDialog{parent}, document_{document} {
    setWindowTitle(tl("Block Description"));
    resize(420, 280);
    auto* layout = new QVBoxLayout{this};
    auto* form = new QFormLayout;
    layout->addLayout(form);
    block_ = new QComboBox{this};
    block_->setObjectName(QStringLiteral("describedBlock"));
    for (const auto& own : ownBlocks(document)) {
        block_->addItem(shown(own->name));
    }
    form->addRow(tl("Block:"), block_);
    text_ = new QPlainTextEdit{this};
    text_->setObjectName(QStringLiteral("blockDescriptionText"));
    text_->setTabChangesFocus(true);
    layout->addWidget(text_, 1);
    layout->addWidget(okAndCancel(*this));
    if (const int at = block_->findText(shown(block)); at >= 0) {
        block_->setCurrentIndex(at);
    }
    const auto show = [this] {
        const auto known = document_.findBlock(this->block());
        text_->setPlainText(known ? shown(known->traits.description) : QString{});
    };
    connect(block_, &QComboBox::currentIndexChanged, this, show);
    show();
    text_->setFocus();
}

std::string BlockDescriptionDialog::block() const {
    return block_->currentText().toStdString();
}

std::string BlockDescriptionDialog::description() const {
    return text_->toPlainText().trimmed().toStdString();
}

} // namespace microcad::ui
