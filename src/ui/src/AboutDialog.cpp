#include <microcad/ui/AboutDialog.hpp>

#include "Translated.hpp"

#include <microcad/ui/CadIcons.hpp>

#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

namespace microcad::ui {

AboutDialog::AboutDialog(QWidget* parent) : QDialog{parent} {
    setWindowTitle(tl("About MicroCAD"));
    auto* column = new QVBoxLayout{this};
    auto* row = new QHBoxLayout;
    column->addLayout(row);
    auto* logo = new QLabel{this};
    logo->setPixmap(CadIcons::icon(CadIconId::AppLogoA, 64).pixmap(QSize{64, 64}));
    row->addWidget(logo, 0, Qt::AlignTop);

    auto* text = new QLabel{this};
    text->setObjectName(QStringLiteral("aboutText"));
    text->setTextFormat(Qt::RichText);
    text->setWordWrap(true);
    text->setMinimumWidth(440);
    text->setOpenExternalLinks(true);
    text->setText(tl(
        "<h2>MicroCAD %1</h2><p>A 2D CAD editor.</p><p>Copyright © 2026 the MicroCAD authors.<br>Free "
        "software under the <a href='https://www.gnu.org/licenses/gpl-3.0.html'>GNU GPL version 3 or "
        "later</a>. You may redistribute and change it under its terms. The program comes with ABSOLUTELY NO "
        "WARRANTY.</p><p><a href='https://gitea.jerzytab.pl/jerzytab/MicroCAD'>Source code</a></p><p>The "
        "program uses the libraries Qt %2 (LGPL 3) and libdxfrw (GPL 2 or later). The license texts are in "
        "the program folder: the file LICENSE and the folder licenses.</p>"
    ).arg(QCoreApplication::applicationVersion(), QString::fromLatin1(qVersion())));
    row->addWidget(text, 1);

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Close, this};
    buttons->button(QDialogButtonBox::Close)->setText(tl("Close"));
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    column->addWidget(buttons);
}

} // namespace microcad::ui
