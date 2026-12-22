#include <microcad/ui/AboutDialog.hpp>

#include <microcad/ui/CadIcons.hpp>

#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

namespace microcad::ui {

AboutDialog::AboutDialog(QWidget* parent) : QDialog{parent} {
    setWindowTitle(QStringLiteral("MicroCAD — informacje"));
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
    text->setText(QStringLiteral(
        "<h2>MicroCAD %1</h2>"
        "<p>Edytor CAD 2D.</p>"
        "<p>Copyright © 2026 autorzy MicroCAD-a.<br>"
        "Wolne oprogramowanie na licencji "
        "<a href='https://www.gnu.org/licenses/gpl-3.0.html'>GNU GPL w wersji 3 lub nowszej</a>. "
        "Możesz je rozpowszechniać i zmieniać na jej warunkach. "
        "Program jest udostępniany BEZ ŻADNEJ GWARANCJI.</p>"
        "<p><a href='https://gitea.jerzytab.pl/jerzytab/MicroCAD'>Kod źródłowy</a></p>"
        "<p>Program korzysta z bibliotek Qt %2 (LGPL 3) i libdxfrw (GPL 2 lub nowsza). "
        "Teksty licencji są w folderze programu: plik LICENSE i folder licenses.</p>"
    ).arg(QCoreApplication::applicationVersion(), QString::fromLatin1(qVersion())));
    row->addWidget(text, 1);

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Close, this};
    buttons->button(QDialogButtonBox::Close)->setText(QStringLiteral("Zamknij"));
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    column->addWidget(buttons);
}

} // namespace microcad::ui
