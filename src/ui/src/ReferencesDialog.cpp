#include <pongocad/ui/ReferencesDialog.hpp>

#include "AngleSpinBox.hpp"
#include "Translated.hpp"

#include <pongocad/core/commands/BlockCommands.hpp>
#include <pongocad/core/commands/Images.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/io/dxf/ReferencePath.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/ImageStore.hpp>
#include <pongocad/ui/ReadPdf.hpp>

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QRadioButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <map>
#include <utility>
#include <vector>

namespace pongocad::ui {

namespace model = core::model;

namespace {

enum Column { kName, kState, kInserts, kFile };
constexpr int kImage = Qt::UserRole; ///< of kName: the file of a picture as stored; nothing for drawings

QString text(const std::string& value) {
    return QString::fromStdString(value);
}

/// The file that is read: another one for a .dwg.
QString readFrom(const model::BlockDefinition& block) {
    return toQString(io::dxf::readableDrawing(toPath(text(block.traits.file))));
}

bool isPdf(const core::commands::ImageUse& use) {
    return std::ranges::any_of(use.pages, [](int page) { return page > 0; });
}

QString stateOf(const model::BlockDefinition& block) {
    const auto file = readFrom(block);
    const bool there = QFileInfo::exists(file) && formatForPath(toPath(file));
    if (there && !block.traits.fileMissing && file != text(block.traits.file)) {
        return tl("Loaded from file .%1").arg(QFileInfo{file}.suffix());
    }
    if (block.traits.fileMissing) {
        return there ? tl("Not loaded") : tl("File missing");
    }
    return there ? tl("Loaded") : tl("Loaded, file is gone");
}

} // namespace

ReferencesDialog::ReferencesDialog(const model::Document& document, Load load, Execute execute, QWidget* parent)
    : QDialog{parent}, document_{document}, load_{std::move(load)}, execute_{std::move(execute)} {
    setWindowTitle(tl("External References"));
    resize(860, 420);
    auto* layout = new QVBoxLayout{this};
    auto* row = new QHBoxLayout;
    layout->addLayout(row, 1);

    list_ = new QTreeWidget{this};
    list_->setObjectName(QStringLiteral("references"));
    list_->setRootIsDecorated(false);
    list_->setHeaderLabels({tl("Name"), tl("Status"), tl("Insertions"), tl("File")});
    list_->setTextElideMode(Qt::ElideMiddle);
    row->addWidget(list_, 1);

    auto* column = new QVBoxLayout;
    row->addLayout(column);
    const auto add = [&](const QString& label, const char* name, auto action) {
        auto* button = new QPushButton{label, this};
        button->setObjectName(QString::fromLatin1(name));
        button->setAutoDefault(false);
        connect(button, &QPushButton::clicked, this, action);
        column->addWidget(button);
        return button;
    };
    add(tl("Attach Drawing..."), "attachReference", [this] { leaveFor(Next::Attach); });
    add(tl("Attach Image..."), "attachImage", [this] { leaveFor(Next::AttachImage); });
    add(tl("Attach PDF..."), "attachPdf", [this] { leaveFor(Next::AttachPdf); });
    reload_ = add(tl("Reload"), "reloadReference", [this] { reload(false); });
    reloadAll_ = add(tl("Reload All"), "reloadReferences", [this] { reload(true); });
    change_ = add(tl("Change File..."), "changeReference", [this] { askForFile(); });
    open_ = add(tl("Open File"), "openReference", [this] { leaveFor(Next::Open); });
    clip_ = add(tl("Clip"), "clipReference", [this] { leaveFor(Next::Clip); });
    clip_->setToolTip(tl("Show only a chosen part of the underlay"));
    bind_ = add(tl("Bind"), "bindReference", [this] { bind(); });
    bind_->setToolTip(tl("Makes the underlay a block of this drawing, which no longer needs its file"));
    column->addStretch(1);
    detach_ = add(tl("Detach"), "detachReference", [this] { detach(); });

    status_ = new QLabel{this};
    status_->setObjectName(QStringLiteral("referenceStatus"));
    status_->setTextFormat(Qt::PlainText);
    status_->setWordWrap(true);
    layout->addWidget(status_);

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Close, this};
    buttons->button(QDialogButtonBox::Close)->setText(tl("Close"));
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    connect(list_, &QTreeWidget::currentItemChanged, this, [this] { refresh(); });
    fill({});
}

std::string ReferencesDialog::chosen() const {
    const auto* item = list_->currentItem();
    if (item == nullptr) {
        return {};
    }
    const auto image = item->data(kName, kImage).toString();
    return (image.isEmpty() ? item->text(kName) : image).toStdString();
}

bool ReferencesDialog::isImageChosen() const {
    const auto* item = list_->currentItem();
    return item != nullptr && !item->data(kName, kImage).toString().isEmpty();
}

QString ReferencesDialog::chosenFile() const {
    if (isImageChosen()) {
        return text(chosen());
    }
    const auto block = document_.findBlock(chosen());
    return block ? readFrom(*block) : QString{};
}

void ReferencesDialog::fill(const std::string& chosen) {
    list_->clear();
    for (const auto& block : document_.blocks()) {
        if (!model::isReference(*block)) {
            continue;
        }
        const auto use = core::commands::blockUse(document_, block->name);
        const auto file = QDir::toNativeSeparators(text(block->traits.file));
        auto* item = new QTreeWidgetItem{
            list_, {text(block->name), stateOf(*block), QString::number(use.inserts + use.inBlocks), file}
        };
        item->setToolTip(kFile, file);
        if (block->name == chosen) {
            list_->setCurrentItem(item);
        }
    }
    for (const auto& image : core::commands::imageFiles(document_)) {
        const auto stored = text(image.file);
        const auto file = QDir::toNativeSeparators(stored);
        auto* item = new QTreeWidgetItem{
            list_, {QFileInfo{stored}.fileName(), QFileInfo::exists(stored) ? tl(isPdf(image) ? "PDF" : "Image") : tl("File missing"),
                    QString::number(image.images + image.inBlocks), file}
        };
        item->setData(kName, kImage, stored);
        item->setToolTip(kFile, file);
        if (image.file == chosen) {
            list_->setCurrentItem(item);
        }
    }
    for (const int column : {kName, kState, kInserts}) {
        list_->resizeColumnToContents(column);
    }
    if (list_->currentItem() == nullptr) {
        list_->setCurrentItem(list_->topLevelItem(0));
    }
    status_->setText(
        list_->topLevelItemCount() == 0
            ? tl(
                "No file is attached to this drawing yet. An attached .pongo, .dxf or .dwg drawing or an image is shown as "
                "an underlay, and Reload loads the changes in its file.")
            : QString{}
    );
    refresh();
}

void ReferencesDialog::refresh() {
    const auto name = chosen();
    if (isImageChosen()) {
        const auto files = core::commands::imageFiles(document_);
        const auto use = std::ranges::find(files, name, &core::commands::ImageUse::file);
        const bool onDrawing = use != files.end() && use->images > 0;
        reload_->setEnabled(true);
        reloadAll_->setEnabled(true);
        change_->setEnabled(true);
        open_->setEnabled(false);
        clip_->setEnabled(onDrawing);
        bind_->setEnabled(false);
        detach_->setEnabled(onDrawing);
        detach_->setToolTip(onDrawing ? QString{} : tl("This image is part of a block."));
        return;
    }
    const auto block = document_.findBlock(name);
    const bool nested = block && core::commands::blockUse(document_, name).inBlocks > 0;
    for (auto* button : {reload_, change_}) {
        button->setEnabled(block != nullptr);
    }
    open_->setEnabled(block && QFileInfo::exists(chosenFile()));
    bind_->setEnabled(block && !block->traits.fileMissing);
    clip_->setEnabled(block && core::commands::blockUse(document_, name).inserts > 0);
    reloadAll_->setEnabled(list_->topLevelItemCount() > 0);
    detach_->setEnabled(block && !nested);
    detach_->setToolTip(nested ? tl("This underlay is part of a block.") : QString{});
}

void ReferencesDialog::reload(bool all) {
    const auto name = chosen();
    auto change = std::make_unique<core::commands::CompositeCommand>("Reloading references");
    QStringList trouble;
    int count = 0;
    for (const auto& block : document_.blocks()) {
        if (!model::isReference(*block) || (!all && block->name != name)) {
            continue;
        }
        if (auto source = load_(text(block->traits.file))) {
            change->add(std::make_unique<core::commands::SetReferenceCommand>(block->name, block->traits.file, std::move(*source)));
            ++count;
        } else { // what was read before stays
            trouble.append(QStringLiteral("„%1”: %2").arg(text(block->name), source.error()));
        }
    }
    if (count > 0) {
        execute_(std::move(change));
    }
    for (const auto& image : core::commands::imageFiles(document_)) {
        if (all || image.file == name) {
            if (const auto read = readImage(image.file, text(image.file)); read) {
                ++count;
            } else {
                trouble.append(read.error());
            }
        }
    }
    fill(name);
    if (count > 0) {
        trouble.prepend(tl("Underlays reloaded: %1.").arg(count));
    }
    status_->setText(trouble.join(u'\n'));
}

std::expected<void, QString> ReferencesDialog::readImage(const std::string& image, const QString& file) {
    ImageStore::instance().forget(file);
    std::map<int, core::commands::PictureSize> sizes;
    const auto files = core::commands::imageFiles(document_);
    if (const auto use = std::ranges::find(files, image, &core::commands::ImageUse::file); use != files.end()) {
        for (const int page : use->pages) {
            const auto pixels = pictureSize({file, page});
            if (!pixels) {
                return std::unexpected{pixels.error()};
            }
            sizes.emplace(page, core::commands::PictureSize{pixels->width(), pixels->height()});
        }
    }
    if (auto change = core::commands::setImageFile(document_, image, file.toStdString(), sizes)) {
        execute_(std::move(change));
    }
    return {};
}

void ReferencesDialog::changeFile(const QString& file) {
    const auto name = chosen();
    if (isImageChosen()) {
        if (const auto read = readImage(name, file); !read) {
            status_->setText(read.error());
            return;
        }
        fill(file.toStdString());
        status_->setText(tl("“%2” is now shown in place of “%1”.").arg(QFileInfo{text(name)}.fileName(), QFileInfo{file}.fileName()));
        return;
    }
    auto source = load_(file);
    if (!source) {
        status_->setText(source.error());
        return;
    }
    execute_(std::make_unique<core::commands::SetReferenceCommand>(name, file.toStdString(), std::move(*source)));
    fill(name);
    status_->setText(tl("“%1” now shows file %2.").arg(text(name), QDir::toNativeSeparators(file)));
}

void ReferencesDialog::askForFile() {
    const auto files = core::commands::imageFiles(document_);
    const auto use = std::ranges::find(files, chosen(), &core::commands::ImageUse::file);
    const auto images = use != files.end() && isPdf(*use) ? pdfFilter() : imageFilter();
    const QString file = QFileDialog::getOpenFileName(
        this, tl("Change Underlay File"), chosenFile(), isImageChosen() ? images : tl("Drawings (*.pongo *.mcad *.dxf *.dwg)")
    );
    if (!file.isEmpty()) {
        changeFile(QDir::cleanPath(file));
    }
}

void ReferencesDialog::detach() {
    const bool image = isImageChosen();
    auto change = image ? core::commands::detachImage(document_, chosen()) : core::commands::detachReference(document_, chosen());
    if (change) {
        const auto name = image ? QFileInfo{chosenFile()}.fileName() : text(chosen());
        execute_(std::move(change));
        fill({});
        status_->setText(tl("“%1” detached. The file itself was not changed.").arg(name));
    }
}

void ReferencesDialog::bind() {
    const auto name = chosen();
    if (auto change = core::commands::bindReference(document_, name)) {
        execute_(std::move(change));
        fill({});
        status_->setText(tl("“%1” is now a block of this drawing.").arg(text(name)));
    }
}

void ReferencesDialog::leaveFor(Next next) {
    next_ = next;
    accept();
}

AttachReferenceDialog::AttachReferenceDialog(
    const QString& file, const model::Document& source, const model::DrawingUnits& units, QWidget* parent
)
    : QDialog{parent} {
    setWindowTitle(tl("Attach Reference"));
    auto* layout = new QVBoxLayout{this};
    auto* path = new QLabel{QDir::toNativeSeparators(file), this};
    path->setTextFormat(Qt::PlainText);
    path->setWordWrap(true);
    path->setMinimumWidth(420);
    layout->addWidget(path);

    auto* form = new QFormLayout;
    layout->addLayout(form);
    auto* own = new QRadioButton{tl("By coordinates from the file"), this};
    own->setObjectName(QStringLiteral("referenceOwnPlace"));
    own->setChecked(true);
    pick_ = new QRadioButton{tl("I will pick a point in the drawing"), this};
    pick_->setObjectName(QStringLiteral("referencePick"));
    pick_->setToolTip(tl("Point 0,0 of the attached file goes there"));
    form->addRow(tl("Position:"), own);
    form->addRow(QString{}, pick_);
    scale_ = new QDoubleSpinBox{this};
    scale_->setObjectName(QStringLiteral("referenceScale"));
    scale_->setDecimals(6);
    scale_->setRange(0.000001, 1'000'000.0);
    const double factor = model::insertScale(source.units(), units);
    scale_->setValue(factor);
    form->addRow(tl("Scale:"), scale_);
    if (!core::geometry::isClose(factor, 1.0)) {
        form->addRow(QString{}, new QLabel{tl("The scale converts the units of the file to the units of the drawing."), this});
    }
    rotation_ = new AngleSpinBox{units, AngleSpinBox::Kind::Turn, this};
    rotation_->setObjectName(QStringLiteral("referenceRotation"));
    form->addRow(tl("Rotation:"), rotation_);
    locked_ = new QCheckBox{tl("Lock the underlay so that it is not moved by accident"), this};
    locked_->setObjectName(QStringLiteral("referenceLocked"));
    locked_->setChecked(true);
    locked_->setToolTip(tl("It goes to the locked layer “Podkład”. Snapping to its points still works."));
    layout->addWidget(locked_);

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    buttons->button(QDialogButtonBox::Ok)->setText(tl("Attach"));
    buttons->button(QDialogButtonBox::Cancel)->setText(tl("Cancel"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

core::commands::ReferencePlace AttachReferenceDialog::place() const {
    return {{}, scale_->value(), core::geometry::Angle::fromDegrees(rotation_->value()), locked_->isChecked()};
}

bool AttachReferenceDialog::pickPosition() const {
    return pick_->isChecked();
}

} // namespace pongocad::ui
