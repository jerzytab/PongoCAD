#include <pongocad/ui/PropertiesPanel.hpp>

#include <pongocad/ui/CadIcons.hpp>
#include <pongocad/ui/Theme.hpp>

#include "DockTitle.hpp"
#include "LineStyleWidgets.hpp"
#include "MainWindowShared.hpp"
#include "Translated.hpp"

#include <pongocad/core/geometry/Angle.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/Ucs.hpp>

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <variant>

namespace pongocad::ui {

namespace {

/// Asked for each time: the language is not known yet when the program loads.
QString varies() {
    return tl("*VARIES*");
}

QString formatNumber(double value) {
    return QString::number(value, 'f', 4);
}

QString shown(const core::model::Document& document, tools::PropertyKind kind, double value) {
    const auto& units = document.units();
    const double radians = value * core::geometry::kPi / 180.0;
    switch (kind) {
        case tools::PropertyKind::Angle: return QString::fromStdString(core::model::formatDirection(document, radians));
        case tools::PropertyKind::Turn: return QString::fromStdString(core::model::formatTurn(document, radians));
        case tools::PropertyKind::Span: return QString::fromStdString(core::model::formatSpan(units, radians));
        case tools::PropertyKind::Number: return QString::fromStdString(core::model::formatLength(units, value));
        case tools::PropertyKind::Count: return QString::number(value, 'f', 0);
        default: return formatNumber(value);
    }
}

void addColorItems(QComboBox* combo) {
    for (const auto& [name, color] : colorItems()) {
        combo->addItem(CadIcons::colorSwatchIcon(color), name);
    }
}

} // namespace

PropertiesPanel::PropertiesPanel(QWidget* parent) : QDockWidget{tl("Properties"), parent} {
    setObjectName(QStringLiteral("PropertiesPanel"));
    setTitleBarWidget(new DockTitle{*this});
    setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);

    auto* body = new QWidget{this};
    auto* layout = new QVBoxLayout{body};
    layout->setContentsMargins(8, 6, 8, 6);
    layout->setSpacing(6);

    titleLabel_ = new QLabel{tl("No selection"), body};
    titleLabel_->setObjectName(QStringLiteral("PropertiesTitle"));
    titleLabel_->setStyleSheet(Theme::css(QStringLiteral("font-weight: 600; padding: 4px 2px;")));
    layout->addWidget(titleLabel_);

    scroll_ = new QScrollArea{body};
    scroll_->setWidgetResizable(true);
    scroll_->setFrameShape(QFrame::NoFrame);
    layout->addWidget(scroll_, 1);

    setWidget(body);
    setMinimumWidth(260);
}

void PropertiesPanel::setEditCallback(EditCallback callback) {
    onEdit_ = std::move(callback);
}

QString PropertiesPanel::title() const {
    return titleLabel_->text();
}

QWidget* PropertiesPanel::editorFor(const std::string& key) const {
    if (auto* content = scroll_->widget()) {
        return content->findChild<QWidget*>(QString::fromStdString("prop:" + key));
    }
    return nullptr;
}

void PropertiesPanel::showSheet(const core::model::Document& document, const tools::PropertySheet& sheet) {
    titleLabel_->setText(QString::fromStdString(sheet.title));

    auto* content = new QWidget;
    auto* form = new QFormLayout{content};
    form->setContentsMargins(2, 0, 2, 0);
    form->setHorizontalSpacing(10);
    form->setVerticalSpacing(4);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

    std::string group;
    for (const auto& row : sheet.rows) {
        if (row.group != group) {
            group = row.group;
            auto* header = new QLabel{tools::isDataRow(row) ? QString::fromStdString(group) : tl(group), content};
            header->setStyleSheet(Theme::css(QStringLiteral("color: %1; font-weight: 600; padding-top: 8px;")
                                      .arg(CadPalette::kTextMuted.name())));
            form->addRow(header);
        }
        const bool isNamedByUser = row.key.starts_with("attribute:") || tools::isDataRow(row);
        auto* label = new QLabel{isNamedByUser ? QString::fromStdString(row.label) : tl(row.label), content};
        form->addRow(label, makePropertyEditor(document, row, content, [this](const std::string& key, const tools::PropertyValue& value) {
            if (onEdit_) {
                onEdit_(key, value);
            }
        }));
    }
    if (sheet.rows.empty()) {
        auto* hint = new QLabel{tl("Select objects to see and change their properties."), content};
        hint->setWordWrap(true);
        hint->setStyleSheet(Theme::css(QStringLiteral("color: %1;").arg(CadPalette::kTextMuted.name())));
        form->addRow(hint);
    }

    // The editor that called back into this method may still be on the stack.
    if (auto* old = scroll_->takeWidget()) {
        old->hide();
        old->deleteLater();
    }
    scroll_->setWidget(content);
}

QWidget* makePropertyEditor(
    const core::model::Document& document, const tools::PropertyRow& row, QWidget* parent, const PropertyEditCallback& onEdit
) {
    const std::string key = row.key;
    const auto name = QString::fromStdString("prop:" + key);
    const auto emitEdit = [onEdit, key](const tools::PropertyValue& value) {
        onEdit(key, value);
    };

    switch (row.kind) {
        case tools::PropertyKind::Layer: {
            auto* combo = new QComboBox{parent};
            combo->setObjectName(name);
            if (!row.value) {
                combo->addItem(varies());
            }
            for (const auto& layer : document.layers()) {
                combo->addItem(
                    CadIcons::colorSwatchIcon(QColor{layer.color.r, layer.color.g, layer.color.b}),
                    QString::fromStdString(layer.name),
                    QVariant::fromValue(layer.id.value)
                );
                if (row.value && std::get<core::model::LayerId>(*row.value) == layer.id) {
                    combo->setCurrentIndex(combo->count() - 1);
                }
            }
            QObject::connect(combo, &QComboBox::activated, combo, [combo, emitEdit](int index) {
                const QVariant data = combo->itemData(index);
                if (data.isValid()) {
                    emitEdit(core::model::LayerId{data.value<decltype(core::model::LayerId::value)>()});
                }
            });
            return combo;
        }
        case tools::PropertyKind::Color: {
            auto* combo = new QComboBox{parent};
            combo->setObjectName(name);
            addColorItems(combo);
            if (row.value) {
                combo->setCurrentIndex(colorComboIndexFor(std::get<core::model::ColorRgb>(*row.value)));
            } else {
                combo->insertItem(0, varies());
                combo->setCurrentIndex(0);
            }
            const bool mixed = !row.value;
            QObject::connect(combo, &QComboBox::activated, combo, [mixed, emitEdit](int index) {
                const int colorIndex = mixed ? index - 1 : index;
                if (colorIndex >= 0) {
                    emitEdit(colorForComboIndex(colorIndex));
                }
            });
            return combo;
        }
        case tools::PropertyKind::Linetype:
        case tools::PropertyKind::Lineweight: {
            const bool isType = row.kind == tools::PropertyKind::Linetype;
            auto* combo = new QComboBox{parent};
            combo->setObjectName(name);
            if (isType) {
                fillLinetypeCombo(combo, document);
            } else {
                fillLineweightCombo(combo);
            }
            if (!row.value) {
                combo->insertItem(0, varies()); // no data: choosing it does nothing
                combo->setCurrentIndex(0);
            } else if (isType) {
                selectLinetype(combo, std::get<core::model::LinetypeId>(*row.value));
            } else {
                selectLineweight(combo, std::get<core::model::Lineweight>(*row.value));
            }
            QObject::connect(combo, &QComboBox::activated, combo, [combo, isType, emitEdit](int index) {
                if (!combo->itemData(index).isValid()) {
                    return;
                }
                if (isType) {
                    emitEdit(linetypeOfItem(combo, index));
                } else {
                    emitEdit(lineweightOfItem(combo, index));
                }
            });
            return combo;
        }
        case tools::PropertyKind::TextStyle:
        case tools::PropertyKind::TableStyle:
        case tools::PropertyKind::LeaderStyle:
        case tools::PropertyKind::MultilineStyle:
        case tools::PropertyKind::DimensionStyle: {
            auto* combo = new QComboBox{parent};
            combo->setObjectName(name);
            const auto addNames = [combo](const auto& styles) {
                for (const auto& style : styles) {
                    combo->addItem(QString::fromStdString(style.name));
                }
            };
            if (row.kind == tools::PropertyKind::TextStyle) {
                addNames(document.textStyles().styles);
            } else if (row.kind == tools::PropertyKind::TableStyle) {
                addNames(document.tableStyles().styles);
            } else if (row.kind == tools::PropertyKind::MultilineStyle) {
                addNames(document.multilineStyles().styles);
            } else if (row.kind == tools::PropertyKind::LeaderStyle) {
                addNames(document.leaderStyles().styles);
            } else {
                addNames(document.dimensionStyles().styles);
            }
            if (row.value) {
                combo->setCurrentText(QString::fromStdString(std::get<std::string>(*row.value)));
            } else {
                combo->setPlaceholderText(varies());
                combo->setCurrentIndex(-1);
            }
            QObject::connect(combo, &QComboBox::textActivated, combo, [emitEdit](const QString& chosen) {
                emitEdit(chosen.toStdString());
            });
            return combo;
        }
        case tools::PropertyKind::Choice: {
            auto* combo = new QComboBox{parent};
            combo->setObjectName(name);
            for (const auto& option : row.options) {
                combo->addItem(QString::fromStdString(option));
            }
            const auto current = row.value ? QString::fromStdString(std::get<std::string>(*row.value)) : varies();
            if (!row.value || (current.isEmpty() && !std::ranges::contains(row.options, std::string{}))) {
                combo->setPlaceholderText(row.value ? tl("Custom") : current);
                combo->setCurrentIndex(-1);
            } else {
                combo->setCurrentText(current);
            }
            QObject::connect(combo, &QComboBox::textActivated, combo, [emitEdit](const QString& chosen) { emitEdit(chosen.toStdString()); });
            return combo;
        }
        case tools::PropertyKind::HatchPattern: {
            auto* combo = new QComboBox{parent};
            combo->setObjectName(name);
            for (const auto& pattern : core::geometry::hatchPatterns()) {
                combo->addItem(QString::fromStdString(pattern.name));
                combo->setItemData(combo->count() - 1, tl(pattern.description), Qt::ToolTipRole);
            }
            if (row.value) {
                const QString current = QString::fromStdString(std::get<std::string>(*row.value));
                if (combo->findText(current) < 0) {
                    combo->insertItem(0, current); // a pattern that came with a DXF file
                }
                combo->setCurrentText(current);
            } else {
                combo->setPlaceholderText(varies());
                combo->setCurrentIndex(-1);
            }
            QObject::connect(combo, &QComboBox::textActivated, combo, [emitEdit](const QString& chosen) {
                emitEdit(chosen.toStdString());
            });
            return combo;
        }
        case tools::PropertyKind::GradientShape: {
            auto* combo = new QComboBox{parent};
            combo->setObjectName(name);
            for (const auto shape : tools::gradientShapeNames()) {
                combo->addItem(tl(shape), QString::fromUtf8(shape.data(), static_cast<qsizetype>(shape.size())));
            }
            if (row.value) {
                combo->setCurrentIndex(combo->findData(QString::fromStdString(std::get<std::string>(*row.value))));
            } else {
                combo->setPlaceholderText(varies());
                combo->setCurrentIndex(-1);
            }
            QObject::connect(combo, &QComboBox::activated, combo, [combo, emitEdit](int index) {
                emitEdit(combo->itemData(index).toString().toStdString());
            });
            return combo;
        }
        case tools::PropertyKind::CustomColor: {
            auto* button = new QPushButton{varies(), parent};
            button->setObjectName(name);
            QColor current{Qt::white};
            if (row.value) {
                const auto& color = std::get<core::model::ColorRgb>(*row.value);
                current = QColor{color.r, color.g, color.b};
                button->setIcon(CadIcons::colorSwatchIcon(current));
                button->setText(QStringLiteral("%1, %2, %3").arg(color.r).arg(color.g).arg(color.b));
            }
            QObject::connect(button, &QPushButton::clicked, button, [button, current, emitEdit] {
                const QColor chosen = QColorDialog::getColor(current, button->window(), tl("Select Color"));
                if (chosen.isValid()) {
                    emitEdit(core::model::ColorRgb{
                        static_cast<std::uint8_t>(chosen.red()), static_cast<std::uint8_t>(chosen.green()),
                        static_cast<std::uint8_t>(chosen.blue())
                    });
                }
            });
            return button;
        }
        case tools::PropertyKind::Flag: {
            auto* box = new QCheckBox{parent};
            box->setObjectName(name);
            if (row.value) {
                box->setChecked(std::get<bool>(*row.value));
            } else {
                box->setTristate(true);
                box->setCheckState(Qt::PartiallyChecked);
            }
            QObject::connect(box, &QCheckBox::clicked, box, [emitEdit](bool checked) { emitEdit(checked); });
            return box;
        }
        case tools::PropertyKind::Number:
        case tools::PropertyKind::Factor:
        case tools::PropertyKind::Count:
        case tools::PropertyKind::Turn:
        case tools::PropertyKind::Span:
        case tools::PropertyKind::Angle: {
            QString text = varies();
            if (row.value) {
                text = shown(document, row.kind, std::get<double>(*row.value));
            }
            if (row.readOnly) {
                auto* label = new QLabel{text, parent};
                label->setObjectName(name);
                label->setTextInteractionFlags(Qt::TextSelectableByMouse);
                label->setStyleSheet(Theme::css(QStringLiteral("color: %1;").arg(CadPalette::kTextMuted.name())));
                return label;
            }
            auto* edit = new QLineEdit{parent};
            edit->setObjectName(name);
            if (row.value) {
                edit->setText(shown(document, row.kind, std::get<double>(*row.value)));
            } else {
                edit->setPlaceholderText(varies());
            }
            QObject::connect(edit, &QLineEdit::editingFinished, edit, [edit, emitEdit, units = document.units(), ucs = document.ucs().angle.degrees(), kind = row.kind] {
                if (!edit->isModified()) {
                    return;
                }
                edit->setModified(false);
                if (const auto value = tools::parseNumber(units, ucs, kind, edit->text().toStdString())) {
                    emitEdit(*value);
                }
            });
            return edit;
        }
        case tools::PropertyKind::Scale: {
            auto* combo = new QComboBox{parent};
            combo->setObjectName(name);
            combo->setEditable(true);
            combo->setInsertPolicy(QComboBox::NoInsert);
            for (const double scale : document.scales()) {
                combo->addItem(QString::fromStdString(core::model::scaleText(scale)));
            }
            if (row.value) {
                combo->setCurrentText(QString::fromStdString(std::get<std::string>(*row.value)));
            } else {
                combo->setCurrentIndex(-1);
                combo->lineEdit()->setPlaceholderText(varies());
            }
            QObject::connect(combo, &QComboBox::textActivated, combo, [emitEdit](const QString& chosen) { emitEdit(chosen.toStdString()); });
            QObject::connect(combo->lineEdit(), &QLineEdit::editingFinished, combo, [combo, emitEdit] {
                if (auto* edit = combo->lineEdit(); edit->isModified()) {
                    edit->setModified(false);
                    emitEdit(edit->text().toStdString());
                }
            });
            return combo;
        }
        case tools::PropertyKind::Pick: {
            auto* combo = new QComboBox{parent};
            combo->setObjectName(name);
            for (const auto& option : row.options) {
                combo->addItem(QString::fromStdString(option), QString::fromStdString(option));
            }
            if (row.key == tools::kAddDataSetKey) {
                combo->addItem(tl("Edit sets..."), QString{});
            }
            combo->setPlaceholderText(tl("Choose..."));
            combo->setCurrentIndex(-1);
            QObject::connect(combo, &QComboBox::activated, combo, [combo, emitEdit](int index) {
                emitEdit(combo->itemData(index).toString().toStdString());
            });
            return combo;
        }
        case tools::PropertyKind::Date:
        case tools::PropertyKind::Content: {
            auto* edit = new QLineEdit{parent};
            edit->setObjectName(name);
            if (row.kind == tools::PropertyKind::Date) {
                edit->setPlaceholderText(tl("year-month-day"));
            }
            if (row.key == "content") {
                edit->setToolTip(tl("New line: \\P"));
            }
            if (row.value) {
                edit->setText(QString::fromStdString(std::get<std::string>(*row.value)));
            } else {
                edit->setPlaceholderText(varies());
            }
            QObject::connect(edit, &QLineEdit::editingFinished, edit, [edit, emitEdit] {
                if (edit->isModified()) {
                    edit->setModified(false);
                    emitEdit(edit->text().toStdString());
                }
            });
            return edit;
        }
        case tools::PropertyKind::Text:
            break;
    }
    QString text = varies();
    if (row.value && std::holds_alternative<std::string>(*row.value)) {
        text = QString::fromStdString(std::get<std::string>(*row.value));
    }
    auto* label = new QLabel{text, parent};
    label->setObjectName(name);
    return label;
}

} // namespace pongocad::ui
