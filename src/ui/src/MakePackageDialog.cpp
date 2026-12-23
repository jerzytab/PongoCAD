#include <microcad/ui/MakePackageDialog.hpp>

#include "Translated.hpp"

#include <microcad/core/model/References.hpp>

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

#include <algorithm>

namespace microcad::ui {

namespace package = io::package;

MakePackageDialog::MakePackageDialog(const core::model::Document& document, const Preview& preview, QWidget* parent)
    : QDialog{parent}, document_{document} {
    setWindowTitle(tl("Package from This Drawing"));
    auto* layout = new QVBoxLayout{this};
    auto* row = new QHBoxLayout;
    layout->addLayout(row, 1);

    auto* left = new QVBoxLayout;
    row->addLayout(left, 1);
    left->addWidget(new QLabel{tl("Blocks in the package:"), this});
    blocks_ = new QListWidget{this};
    blocks_->setObjectName(QStringLiteral("packageBlocks"));
    blocks_->setIconSize(QSize{48, 38});
    blocks_->setMinimumSize(300, 320);
    for (const auto& block : document.blocks()) {
        if (block->name.starts_with('*') || core::model::isReference(*block)) {
            continue;
        }
        auto* item = new QListWidgetItem{
            QIcon{preview(block, QSize{48, 38})}, QString::fromStdString(block->name), blocks_
        };
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(Qt::Checked);
    }
    blocks_->sortItems();
    left->addWidget(blocks_, 1);
    auto* note = new QLabel{
        tl("A symbol goes to the layer its block is inserted on in this drawing. A block that is not in the drawing goes to the current layer."),
        this
    };
    note->setWordWrap(true);
    left->addWidget(note);

    auto* form = new QFormLayout;
    row->addLayout(form, 1);
    const auto field = [&](const QString& label, const char* name, const QString& value = {}) {
        auto* edit = new QLineEdit{value, this};
        edit->setObjectName(QString::fromLatin1(name));
        form->addRow(label, edit);
        connect(edit, &QLineEdit::textChanged, this, &MakePackageDialog::refresh);
        return edit;
    };
    name_ = field(tl("Name:"), "packageName");
    version_ = field(tl("Version:"), "packageVersion", QStringLiteral("0.1.0"));
    author_ = field(tl("Author:"), "packageAuthor");
    licence_ = new QComboBox{this};
    licence_->setObjectName(QStringLiteral("packageLicence"));
    licence_->setEditable(true);
    licence_->addItems({QStringLiteral("CC0-1.0"), QStringLiteral("CC-BY-4.0"), tl("All rights reserved")});
    licence_->setToolTip(tl("CC0: anyone may use it without limits. CC-BY: the author must be named."));
    form->addRow(tl("License:"), licence_);
    description_ = new QPlainTextEdit{this};
    description_->setObjectName(QStringLiteral("packageDescription"));
    description_->setMaximumHeight(90);
    description_->setTabChangesFocus(true);
    form->addRow(tl("Description:"), description_);
    mapSigns_ = new QCheckBox{tl("These are 1:500 map signs, drawn in millimeters"), this};
    mapSigns_->setObjectName(QStringLiteral("packageMapSigns"));
    mapSigns_->setToolTip(tl(
        "1 unit in the block is 1 mm on the printed map. The program converts the size to the map scale and "
        "makes the signs 25% smaller at scales other than 1:500."
    ));
    form->addRow(QString{}, mapSigns_);
    scriptNames_ = new QLabel{this};
    scriptNames_->setTextFormat(Qt::PlainText);
    scriptNames_->setWordWrap(true);
    form->addRow(tl("Scripts:"), scriptNames_);
    auto* addScript = new QPushButton{tl("Add Script..."), this};
    addScript->setAutoDefault(false);
    connect(addScript, &QPushButton::clicked, this, [this] {
        addScripts(QFileDialog::getOpenFileNames(this, tl("Add Script"), {}, tl("Python scripts (*.py)")));
    });
    form->addRow(QString{}, addScript);
    install_ = new QCheckBox{tl("Also add to my library"), this};
    install_->setObjectName(QStringLiteral("packageInstall"));
    install_->setChecked(true);
    form->addRow(QString{}, install_);

    trouble_ = new QLabel{this};
    trouble_->setObjectName(QStringLiteral("packageTrouble"));
    trouble_->setWordWrap(true);
    layout->addWidget(trouble_);
    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Save | QDialogButtonBox::Cancel, this};
    save_ = buttons->button(QDialogButtonBox::Save);
    save_->setText(tl("Save Package..."));
    buttons->button(QDialogButtonBox::Cancel)->setText(tl("Cancel"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(blocks_, &QListWidget::itemChanged, this, &MakePackageDialog::refresh);
    layout->addWidget(buttons);
    name_->setFocus();
    refresh();
}

void MakePackageDialog::addScripts(const QStringList& paths) {
    for (const QString& path : paths) {
        QFile file{path};
        if (!file.open(QIODevice::ReadOnly)) {
            continue;
        }
        const auto name = QFileInfo{path}.fileName().toStdString();
        std::erase_if(scripts_, [&](const auto& script) { return script.name == name; });
        scripts_.push_back({name, file.readAll().toStdString()});
    }
    refresh();
}

package::Package MakePackageDialog::package() const {
    package::Package out;
    out.name = name_->text().trimmed().toStdString();
    out.id = package::idFromName(out.name);
    out.version = version_->text().trimmed().toStdString();
    out.author = author_->text().trimmed().toStdString();
    out.licence = licence_->currentText().trimmed().toStdString();
    out.description = description_->toPlainText().trimmed().toStdString();
    if (mapSigns_->isChecked()) {
        out.mapSigns = package::MapSigns{};
    }
    std::vector<std::string> chosen;
    for (int i = 0; i < blocks_->count(); ++i) {
        if (blocks_->item(i)->checkState() == Qt::Checked) {
            chosen.push_back(blocks_->item(i)->text().toStdString());
        }
    }
    out.drawing = package::drawingOfBlocks(document_, chosen);
    out.scripts = scripts_;
    return out;
}

bool MakePackageDialog::installs() const {
    return install_->isChecked();
}

QString MakePackageDialog::trouble() const {
    bool any = !scripts_.empty();
    for (int i = 0; i < blocks_->count(); ++i) {
        any = any || blocks_->item(i)->checkState() == Qt::Checked;
    }
    if (!any) {
        return blocks_->count() == 0 ? tl("The drawing has no blocks. Create them with BLOCK or add a script.")
                                     : tl("Check at least one block or add a script.");
    }
    if (package::idFromName(name_->text().toStdString()).empty()) {
        return tl("Enter a package name.");
    }
    if (!package::isValidVersion(version_->text().trimmed().toStdString())) {
        return tl("A version is numbers with periods, for example 0.1.0.");
    }
    return {};
}

void MakePackageDialog::refresh() {
    if (save_ == nullptr) {
        return; // still being built
    }
    QStringList names;
    for (const auto& script : scripts_) {
        names.append(QString::fromStdString(script.name));
    }
    scriptNames_->setText(names.isEmpty() ? tl("none") : names.join(QStringLiteral(", ")));
    const QString why = trouble();
    trouble_->setText(why);
    save_->setEnabled(why.isEmpty());
}

} // namespace microcad::ui
