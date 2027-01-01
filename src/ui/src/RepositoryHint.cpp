#include "RepositoryHint.hpp"

#include "Translated.hpp"

#include <pongocad/ui/CadIcons.hpp>
#include <pongocad/ui/Theme.hpp>

#include <QDesktopServices>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace pongocad::ui {

RepositoryHint::RepositoryHint(const QString& name, Look look, const Actions& actions, QWidget* parent) : QWidget{parent}, look_{look} {
    auto* outer = new QVBoxLayout{this};
    outer->addStretch(1);
    column_ = new QVBoxLayout;
    column_->setSpacing(4);
    about_ = new QLabel{this};
    about_->setObjectName(name + QStringLiteral("Hint"));
    about_->setTextFormat(Qt::PlainText);
    about_->setWordWrap(true);
    about_->setStyleSheet(Theme::css(QStringLiteral("color: #868a91;")));
    column_->addWidget(about_);
    if (look == Look::Centred) {
        about_->setAlignment(Qt::AlignCenter);
        outer->addLayout(column_);
    } else {
        constexpr int kWidth = 320;
        about_->setMinimumWidth(std::min(kWidth, about_->fontMetrics().averageCharWidth() * 40));
        auto* middle = new QHBoxLayout;
        middle->addStretch(1);
        middle->addLayout(column_);
        middle->addStretch(1);
        outer->addLayout(middle);
    }
    outer->addStretch(2);

    add(Link::Save, name + QStringLiteral("SaveFile"), tl("Save the file..."), actions.save);
    add(Link::Share, name + QStringLiteral("Share"), tl("Share on GitHub, GitLab..."), actions.share);
    add(Link::Create, name + QStringLiteral("Create"), tl("Create a git repository..."), actions.create);
    add(Link::Clone, name + QStringLiteral("Clone"), tl("Get a project from a server..."), actions.clone);
    add(Link::SaveVersion, name + QStringLiteral("SaveVersion"), tl("Save a version without git..."), actions.saveVersion);
    add(Link::Download, name + QStringLiteral("Download"), tl("Git in the internet"), [] { QDesktopServices::openUrl(QUrl{QStringLiteral("https://git-scm.com/downloads")}); });
    add(Link::Help, name + QStringLiteral("AboutGit"), tl("How it works with git"), actions.help);
}

void RepositoryHint::add(Link link, const QString& name, const QString& text, std::function<void()> pressed) {
    auto* row = new QWidget{this};
    auto* layout = new QHBoxLayout{row};
    layout->setContentsMargins(0, link == Link::Help ? 12 : 0, 0, 0);
    layout->setSpacing(4);
    if (look_ == Look::List && link != Link::Help) {
        auto* dash = new QLabel{QStringLiteral("—"), row};
        dash->setStyleSheet(about_->styleSheet());
        layout->addWidget(dash);
    }
    auto* button = new QPushButton{text, row};
    button->setObjectName(name);
    button->setFlat(true);
    button->setCursor(Qt::PointingHandCursor);
    button->setStyleSheet(Theme::css(QStringLiteral(
        "QPushButton { color: #548af7; background: transparent; border: none; padding: 1px; min-height: 0; min-width: 0; }"
        "QPushButton:hover, QPushButton:focus { text-decoration: underline; }"
    )));
    if (link == Link::Help) {
        button->setIcon(CadIcons::icon(CadIconId::HelpQuestion, 16));
    }
    if (link == Link::Share) {
        button->setToolTip(tl("Makes a repository of the folder and asks for its address on any server of git."));
    }
    connect(button, &QPushButton::clicked, this, std::move(pressed));
    layout->addWidget(button);
    if (look_ == Look::List) {
        layout->addStretch(1);
        column_->addWidget(row);
    } else {
        column_->addWidget(row, 0, Qt::AlignHCenter);
    }
    links_.emplace(link, row);
}

void RepositoryHint::ask(const QString& about, std::initializer_list<Link> links) {
    about_->setText(about);
    for (const auto& [link, row] : links_) {
        row->setVisible(std::ranges::find(links, link) != links.end());
    }
}

} // namespace pongocad::ui
