#include "StyleBar.hpp"

#include <QComboBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>

#include <utility>

namespace microcad::ui {

StyleBar::StyleBar(const QString& listName, const QString& kind, Actions actions, QWidget* parent)
    : QWidget{parent}
    , actions_{std::move(actions)} {
    auto* row = new QHBoxLayout{this};
    row->setContentsMargins(0, 0, 0, 0);
    list_ = new QComboBox{this};
    list_->setObjectName(listName);
    list_->setMinimumWidth(140);
    connect(list_, &QComboBox::currentIndexChanged, this, [this](int index) {
        if (index >= 0) {
            actions_.show(index);
        }
    });
    row->addWidget(new QLabel{QStringLiteral("Styl:"), this});
    row->addWidget(list_, 1);

    const auto addButton = [&](const QString& label, const char* name, std::function<void()> run) {
        auto* button = new QPushButton{label, this};
        button->setObjectName(QLatin1String{name});
        button->setAutoDefault(false);
        connect(button, &QPushButton::clicked, this, std::move(run));
        row->addWidget(button);
        return button;
    };
    addButton(QStringLiteral("Nowy..."), "addStyle", [this, kind] {
        ask(QStringLiteral("Nowy styl %1").arg(kind), QStringLiteral("Nazwa (kopia stylu „%1”):").arg(list_->currentText()),
            {}, actions_.add);
    });
    rename_ = addButton(QStringLiteral("Zmień nazwę..."), "renameStyle", [this, kind] {
        ask(QStringLiteral("Zmień nazwę stylu %1").arg(kind), QStringLiteral("Nowa nazwa:"), list_->currentText(),
            actions_.rename);
    });
    remove_ = addButton(QStringLiteral("Usuń"), "removeStyle", [this] { actions_.remove(); });
}

void StyleBar::setStyles(const QStringList& names, int current) {
    const QSignalBlocker quiet{list_};
    list_->clear();
    list_->addItems(names);
    list_->setCurrentIndex(current);
}

void StyleBar::setObstacles(const QString& toRenaming, const QString& toRemoving) {
    rename_->setEnabled(toRenaming.isEmpty());
    rename_->setToolTip(toRenaming);
    remove_->setEnabled(toRemoving.isEmpty());
    remove_->setToolTip(toRemoving);
}

void StyleBar::ask(
    const QString& title, const QString& label, const QString& text, const std::function<bool(const QString&)>& store
) {
    bool accepted = false;
    const QString name = QInputDialog::getText(this, title, label, QLineEdit::Normal, text, &accepted);
    if (accepted && !store(name)) {
        QMessageBox::warning(
            this, window()->windowTitle(), QStringLiteral("Nazwa stylu nie może być pusta ani powtarzać istniejącej.")
        );
    }
}

} // namespace microcad::ui
