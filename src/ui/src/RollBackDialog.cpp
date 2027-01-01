#include "RollBackDialog.hpp"

#include "FileGroups.hpp"
#include "Translated.hpp"

#include <QDialog>
#include <QDialogButtonBox>
#include <QLabel>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace pongocad::ui {

std::vector<ChangedFile> askForRollBack(const std::vector<ChangedFile>& files, const QString& chosen, QWidget* parent) {
    QDialog dialog{parent};
    dialog.setObjectName(QStringLiteral("rollBack"));
    dialog.setWindowTitle(tl("Roll Back Changes"));
    auto* layout = new QVBoxLayout{&dialog};
    auto* about = new QLabel{tl("The ticked files will be as in the last commit. Their changes will be lost, and this cannot be undone."), &dialog};
    about->setWordWrap(true);
    layout->addWidget(about);
    auto* list = createFileGroups(QStringLiteral("rollBackFiles"), &dialog);
    layout->addWidget(list, 1);
    fillFileGroups(*list, files, [&](QTreeWidgetItem& row, std::size_t i) { row.setCheckState(0, files[i].name == chosen ? Qt::Checked : Qt::Unchecked); });
    list->expandAll();
    auto* buttons = new QDialogButtonBox{&dialog};
    auto* rollBack = buttons->addButton(tl("Roll Back"), QDialogButtonBox::AcceptRole);
    buttons->addButton(tl("Cancel"), QDialogButtonBox::RejectRole)->setDefault(true);
    layout->addWidget(buttons);
    const auto ticked = [&] {
        std::vector<ChangedFile> out;
        for (int i = 0; i < list->topLevelItemCount(); ++i) {
            for (int j = 0; j < list->topLevelItem(i)->childCount(); ++j) {
                if (const auto* row = list->topLevelItem(i)->child(j); row->checkState(0) == Qt::Checked) {
                    out.push_back(*fileOfRow(files, row));
                }
            }
        }
        return out;
    };
    const auto update = [&] { rollBack->setEnabled(!ticked().empty()); };
    QObject::connect(list, &QTreeWidget::itemChanged, &dialog, update);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    update();
    constexpr QSize kSize{520, 360};
    dialog.resize(kSize);
    return dialog.exec() == QDialog::Accepted ? ticked() : std::vector<ChangedFile>{};
}

} // namespace pongocad::ui
