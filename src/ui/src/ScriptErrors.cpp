#include "ScriptErrors.hpp"

#include "Translated.hpp"

#include <pongocad/ui/CadIcons.hpp>

#include <QDir>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <utility>

namespace pongocad::ui {

ScriptErrors::ScriptErrors(Actions actions, QWidget* parent) : QWidget{parent}, actions_{std::move(actions)} {
    setObjectName(QStringLiteral("scriptErrors"));
    auto* layout = new QVBoxLayout{this};
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    auto* top = new QHBoxLayout;
    top->setContentsMargins(8, 2, 6, 2);
    top->addWidget(new QLabel{tl("Errors"), this});
    top->addStretch();
    auto* close = new QToolButton{this};
    close->setObjectName(QStringLiteral("errorsClose"));
    close->setToolTip(tl("Hide the errors"));
    close->setText(QStringLiteral("×"));
    close->setAutoRaise(true);
    close->setFocusPolicy(Qt::NoFocus);
    connect(close, &QToolButton::clicked, this, [this] { actions_.close(); });
    top->addWidget(close);
    layout->addLayout(top);

    none_ = new QLabel{tl("No errors were found in the open scripts."), this};
    none_->setContentsMargins(8, 6, 8, 6);
    none_->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    layout->addWidget(none_, 1);
    list_ = new QTreeWidget{this};
    list_->setObjectName(QStringLiteral("scriptErrorList"));
    list_->setRootIsDecorated(false);
    list_->setHeaderHidden(true);
    list_->setColumnCount(2);
    list_->header()->setStretchLastSection(false);
    list_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    list_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    list_->hide();
    layout->addWidget(list_, 1);
    setFocusProxy(list_);
    const auto go = [this](QTreeWidgetItem* row) {
        const auto at = static_cast<std::size_t>(list_->indexOfTopLevelItem(row));
        if (at < errors_.size()) {
            actions_.go(ScriptError{errors_[at]}); // a copy: going there may change the list
        }
    };
    connect(list_, &QTreeWidget::itemClicked, this, go);
    connect(list_, &QTreeWidget::itemActivated, this, go);
}

bool ScriptErrors::setErrors(std::vector<ScriptError> errors) {
    if (errors == errors_) {
        return false;
    }
    errors_ = std::move(errors);
    list_->clear();
    for (const auto& error : errors_) {
        const auto place = error.line > 0 ? QStringLiteral("%1:%2").arg(error.name).arg(error.line) : error.name;
        auto* row = new QTreeWidgetItem{list_, {error.text.section(QLatin1Char{'\n'}, 0, 0), place}};
        row->setIcon(0, CadIcons::icon(CadIconId::Errors, 16));
        row->setToolTip(0, error.text);
        row->setToolTip(1, QDir::toNativeSeparators(error.path));
    }
    list_->setVisible(!errors_.empty());
    none_->setVisible(errors_.empty());
    return true;
}

} // namespace pongocad::ui
