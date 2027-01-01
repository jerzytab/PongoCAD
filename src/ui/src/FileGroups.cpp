#include "FileGroups.hpp"

#include "CodeColors.hpp"
#include "Translated.hpp"

#include <pongocad/ui/CadIcons.hpp>
#include <pongocad/ui/DocumentFile.hpp>

#include <QDir>
#include <QHeaderView>

#include <optional>

namespace pongocad::ui {

namespace {

using Kind = ChangedFile::Kind;

constexpr int kFileRole = Qt::UserRole; ///< the index of the file

QString shownKind(const ChangedFile& file) {
    switch (file.kind) {
        case Kind::New: return tl("new file");
        case Kind::Changed: return file.before.isEmpty() ? tl("changed file") : tl("renamed file");
        case Kind::Deleted: return tl("deleted file");
        case Kind::Unsaved: return tl("not saved yet");
    }
    return {};
}

QString tipOf(const ChangedFile& file) {
    const auto name = QDir::toNativeSeparators(file.name);
    return (file.before.isEmpty() ? name : tl("%1, before: %2").arg(name, QDir::toNativeSeparators(file.before))).toHtmlEscaped();
}

} // namespace

bool isDrawing(const ChangedFile& file) { return formatForPath(toPath(file.name)).has_value(); }

bool isScript(const ChangedFile& file) { return isScriptFile(file.name); }

QTreeWidget* createFileGroups(const QString& name, QWidget* parent) {
    auto* list = new QTreeWidget{parent};
    list->setObjectName(name);
    list->setHeaderHidden(true);
    list->setColumnCount(2);
    list->setUniformRowHeights(true);
    list->header()->setStretchLastSection(false);
    list->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    list->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    list->setTextElideMode(Qt::ElideMiddle);
    return list;
}

void fillFileGroups(QTreeWidget& list, const std::vector<ChangedFile>& files, const std::function<void(QTreeWidgetItem&, std::size_t)>& each) {
    const bool othersOpen = list.topLevelItemCount() > 0 && list.topLevelItem(list.topLevelItemCount() - 1)->isExpanded();
    list.clear();
    const auto addGroup = [&](const QString& title, auto belongs, std::optional<CadIconId> icon) {
        QList<QTreeWidgetItem*> rows;
        for (std::size_t i = 0; i < files.size(); ++i) {
            const auto& file = files[i];
            if (!belongs(file)) {
                continue;
            }
            auto* row = new QTreeWidgetItem{{QDir::toNativeSeparators(file.name), shownKind(file)}};
            row->setData(0, kFileRole, static_cast<int>(i));
            row->setToolTip(0, tipOf(file));
            if (icon) {
                row->setIcon(0, CadIcons::icon(*icon, 16));
            }
            each(*row, i);
            rows << row;
        }
        if (rows.isEmpty()) {
            return;
        }
        auto* heading = new QTreeWidgetItem{&list, {title.arg(rows.size())}};
        heading->setFlags(Qt::ItemIsEnabled);
        heading->addChildren(rows);
        heading->setExpanded(icon || othersOpen);
        heading->setFirstColumnSpanned(true);
    };
    addGroup(tl("Drawings: %1"), isDrawing, CadIconId::FileDrawing);
    addGroup(tl("Scripts: %1"), isScript, CadIconId::ScriptEditor);
    addGroup(tl("Other files: %1"), [](const auto& file) { return !isDrawing(file) && !isScript(file); }, std::nullopt);
}

const ChangedFile* fileOfRow(const std::vector<ChangedFile>& files, const QTreeWidgetItem* row) {
    const auto at = row != nullptr ? row->data(0, kFileRole) : QVariant{};
    return at.isValid() ? &files[static_cast<std::size_t>(at.toInt())] : nullptr;
}

} // namespace pongocad::ui
