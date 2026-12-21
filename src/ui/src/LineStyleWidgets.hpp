#pragma once

// Lists of linetypes and lineweights with a drawn sample, shared by the
// toolbar, the palette and the dialogs. Internal to the ui module.

#include <opencad2d/core/model/Document.hpp>

#include <QIcon>
#include <QString>

#include <functional>

class QComboBox;
class QMenu;
class QSize;

namespace opencad2d::ui {

[[nodiscard]] QIcon linetypeIcon(const core::model::Linetype& linetype);
[[nodiscard]] QIcon lineweightIcon(core::model::Lineweight weight);
/// "JakWarstwa", "Domyślna" or "0.35 mm".
[[nodiscard]] QString lineweightName(core::model::Lineweight weight);
/// "JakWarstwa" or the linetype's own name.
[[nodiscard]] QString linetypeName(const core::model::Document& document, core::model::LinetypeId id);

/// Item data is the LinetypeId value / the lineweight in hundredths of a mm.
void fillLinetypeCombo(QComboBox* combo, const core::model::Document& document);
void fillLineweightCombo(QComboBox* combo);
[[nodiscard]] core::model::LinetypeId linetypeOfItem(const QComboBox* combo, int index);
[[nodiscard]] core::model::Lineweight lineweightOfItem(const QComboBox* combo, int index);
void selectLinetype(QComboBox* combo, core::model::LinetypeId id);
void selectLineweight(QComboBox* combo, core::model::Lineweight weight);

/// Menus for a layer: no "JakWarstwa".
void addLinetypeActions(
    QMenu& menu,
    const core::model::Document& document,
    const std::function<void(core::model::LinetypeId)>& chosen
);
void addLineweightActions(QMenu& menu, const std::function<void(core::model::Lineweight)>& chosen);

} // namespace opencad2d::ui
