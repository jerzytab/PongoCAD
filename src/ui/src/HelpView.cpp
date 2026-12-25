#include <microcad/ui/HelpView.hpp>
#include <microcad/ui/Theme.hpp>

#include "Translated.hpp"

#include <microcad/tools/CommandHelp.hpp>

#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLineEdit>
#include <QRegularExpression>
#include <QScrollBar>
#include <QTextBrowser>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>

namespace microcad::ui {

namespace {

const QString kScheme = QStringLiteral("help:");
const QString kContents = QStringLiteral("contents");
constexpr int kIconSize = 24;

/// Makes the pages when they are asked for, so that going back is left to the browser.
class Pages final : public QTextBrowser {
public:
    using Make = std::function<QVariant(int type, const QString& address)>;

    Pages(Make make, QWidget* parent) : QTextBrowser{parent}, make_{std::move(make)} {}

protected:
    QVariant loadResource(int type, const QUrl& url) override { return make_(type, url.path()); }

private:
    Make make_;
};

QString latin(std::string_view text) {
    return QString::fromLatin1(text.data(), static_cast<qsizetype>(text.size()));
}

QString shownName(const QString& command) {
    return shownCommand(command);
}

QString link(const QString& address, const QString& text) {
    return QStringLiteral("<a href='%1%2'>%3</a>").arg(kScheme, address, text.toHtmlEscaped());
}

QString commandLink(const QString& command) {
    return link(QStringLiteral("cmd/") + command, shownName(command));
}

/// `text` of the help in the language of the program; "{TRIM}" becomes `name("TRIM")`.
template <typename Name>
QString withNames(const QString& text, Name name) {
    static const QRegularExpression kName{QStringLiteral("\\{(-?[A-Z0-9]+)\\}")};
    QString out;
    qsizetype at = 0;
    for (const auto& match : kName.globalMatch(text)) {
        out += text.sliced(at, match.capturedStart() - at).toHtmlEscaped() + name(match.captured(1));
        at = match.capturedEnd();
    }
    return out + text.sliced(at).toHtmlEscaped();
}

QString shownText(std::string_view english) {
    return withNames(tl(english), commandLink);
}

QString heading(const QString& text) {
    return QStringLiteral("<h3>%1</h3>").arg(text.toHtmlEscaped());
}

QString paragraph(const QString& html) {
    return QStringLiteral("<p>%1</p>").arg(html);
}

/// As a key to press.
QString typed(const QString& html) {
    return Theme::css(QStringLiteral("<span style='background-color: #3c3f41; font-family: Consolas, monospace;'>&nbsp;%1&nbsp;</span>")).arg(html);
}

/// "OBRÓĆ" and "obroc" are the same to a user in a hurry.
QString folded(const QString& text) {
    QString out;
    for (const QChar c : text.toLower().normalized(QString::NormalizationForm_D)) {
        if (c == QChar{0x0142}) {
            out += QLatin1Char{'l'};
        } else if (c.category() != QChar::Mark_NonSpacing) {
            out += c;
        }
    }
    return out;
}

/// Those of the other language too, as users of AutoCAD know them.
QStringList namesOf(const tools::CommandInfo& info) {
    QStringList out;
    const auto add = [&](std::string_view name) {
        if (!name.empty()) {
            out.append(QString::fromUtf8(name.data(), static_cast<qsizetype>(name.size())).remove(QLatin1Char{'_'}));
        }
    };
    for (const auto name : {info.name, info.shortName, info.polishName, info.polishShort}) {
        add(name);
    }
    std::ranges::for_each(info.extraAliases, add);
    return out;
}

const tools::CommandInfo* infoOf(const QString& command) {
    return tools::findCommand(tools::standardCommands(), command.toStdString());
}

QString titleOf(const QString& command) {
    const auto* info = infoOf(command);
    return info != nullptr ? QString::fromStdString(tools::shownTitle(*info)) : command;
}

QString listed(const tools::CommandHelp& help) {
    return paragraph(QStringLiteral("<b>%1</b><br>%2").arg(link(QStringLiteral("cmd/") + latin(help.command), titleOf(latin(help.command))), shownText(help.about)));
}

QString steps(std::string_view english) {
    const auto parts = tl(english).split(QLatin1Char{'|'});
    if (parts.size() == 1) {
        return paragraph(shownText(english));
    }
    QString out;
    for (const auto& part : parts) {
        out += QStringLiteral("<li>%1</li>").arg(withNames(part, commandLink));
    }
    return QStringLiteral("<ol>%1</ol>").arg(out);
}

QString example(std::string_view english) {
    const QString text = tl(english);
    const auto end = text.indexOf(QStringLiteral(" = "));
    QStringList keys;
    for (const auto& part : text.first(end).split(QStringLiteral(" > "))) {
        keys.append(typed(withNames(part, shownName)));
    }
    return paragraph(keys.join(QLatin1Char{' '}) + QStringLiteral("<br>") + text.sliced(end + 3).toHtmlEscaped());
}

QToolButton* button(const QString& text, const QString& toolTip, QWidget* parent) {
    auto* out = new QToolButton{parent};
    out->setText(text);
    out->setToolTip(toolTip);
    out->setFocusPolicy(Qt::NoFocus);
    return out;
}

} // namespace

HelpView::HelpView(Source source, QWidget* parent) : QWidget{parent}, source_{std::move(source)} {
    auto* layout = new QVBoxLayout{this};
    layout->setContentsMargins(8, 6, 8, 8);
    layout->setSpacing(6);
    auto* row = new QHBoxLayout;
    row->setSpacing(4);
    layout->addLayout(row);

    auto* back = button(QStringLiteral("←"), tl("Previous Page"), this);
    back->setObjectName(QStringLiteral("helpBack"));
    back->setEnabled(false);
    auto* contents = button(tl("Table of Contents"), {}, this);
    contents->setObjectName(QStringLiteral("helpContents"));
    search_ = new QLineEdit{this};
    search_->setObjectName(QStringLiteral("helpSearch"));
    search_->setPlaceholderText(tl("Search in Help"));
    search_->setClearButtonEnabled(true);
    search_->installEventFilter(this);
    row->addWidget(back);
    row->addWidget(contents);
    row->addWidget(search_, 1);

    pages_ = new Pages{[this](int type, const QString& address) -> QVariant {
        if (type == QTextDocument::ImageResource) {
            return source_.place(address.section(QLatin1Char{'/'}, 1)).icon.pixmap(kIconSize);
        }
        return pageOf(address);
    }, this};
    pages_->setObjectName(QStringLiteral("helpPages"));
    pages_->setFrameShape(QFrame::NoFrame);
    pages_->document()->setDefaultStyleSheet(Theme::css(QStringLiteral("a { color: #6b9bfa; text-decoration: none; } h2 { font-size: 17px; } h3 { font-size: 13px; }")));
    layout->addWidget(pages_, 1);

    connect(back, &QToolButton::clicked, pages_, &QTextBrowser::backward);
    connect(pages_, &QTextBrowser::backwardAvailable, back, &QWidget::setEnabled);
    connect(contents, &QToolButton::clicked, this, &HelpView::showContents);
    connect(search_, &QLineEdit::textChanged, this, [this] {
        if (pages_->source().path() == kContents) {
            pages_->reload();
            pages_->verticalScrollBar()->setValue(0);
        } else {
            pages_->setSource(QUrl{kScheme + kContents});
        }
    });
    showContents();
}

void HelpView::showContents() {
    search_->clear();
    pages_->setSource(QUrl{kScheme + kContents});
}

void HelpView::showCommand(const QString& command) {
    pages_->setSource(QUrl{kScheme + QStringLiteral("cmd/") + command});
}

void HelpView::search(const QString& text) {
    showContents();
    search_->setText(text);
}

QString HelpView::command() const {
    const QString address = pages_->source().path();
    return address.startsWith(QLatin1String{"cmd/"}) ? address.section(QLatin1Char{'/'}, 1) : QString{};
}

void HelpView::focusSearch() {
    search_->setFocus();
    search_->selectAll();
}

bool HelpView::eventFilter(QObject* watched, QEvent* event) {
    if (watched == search_ && event->type() == QEvent::KeyPress) {
        const int key = static_cast<QKeyEvent*>(event)->key();
        if (key == Qt::Key_Escape) {
            if (search_->text().isEmpty()) {
                emit leftWithEscape();
            }
            search_->clear();
            return true;
        }
        if (key == Qt::Key_Return || key == Qt::Key_Enter) {
            return true; // found while typing; in a dialog it would press OK
        }
    }
    return QWidget::eventFilter(watched, event);
}

QString HelpView::pageOf(const QString& address) const {
    const QString kind = address.section(QLatin1Char{'/'}, 0, 0);
    const QString what = address.section(QLatin1Char{'/'}, 1);
    if (kind == QLatin1String{"cmd"}) {
        return commandPage(what);
    }
    if (kind == QLatin1String{"group"}) {
        return groupPage(what);
    }
    if (kind == QLatin1String{"topic"}) {
        return topicPage(what);
    }
    if (kind == QLatin1String{"shortcuts"}) {
        return shortcutsPage();
    }
    const QString text = search_->text().trimmed();
    return text.isEmpty() ? contentsPage() : foundPage(text);
}

QString HelpView::contentsPage() const {
    QString out = heading(tl("Basics"));
    for (const auto& topic : tools::helpTopics()) {
        out += paragraph(link(QStringLiteral("topic/") + latin(topic.id), tl(topic.title)));
    }
    out += paragraph(link(QStringLiteral("shortcuts"), tl("Keyboard Shortcuts"))) + heading(tl("Commands"));
    std::string_view group;
    for (const auto& help : tools::commandHelp()) {
        if (help.group != group) {
            group = help.group;
            out += paragraph(link(QStringLiteral("group/") + latin(help.command), tl(group)));
        }
    }
    return out;
}

QString HelpView::foundPage(const QString& text) const {
    const auto words = folded(text).split(QLatin1Char{' '}, Qt::SkipEmptyParts);
    QString byName;
    QString byText;
    for (const auto& help : tools::commandHelp()) {
        const auto* info = infoOf(latin(help.command));
        const QStringList names = info != nullptr ? namesOf(*info) : QStringList{};
        const QString inNames = folded(names.join(QLatin1Char{' '}));
        const QString everywhere = inNames + QLatin1Char{' '} + folded(tl(help.about));
        const auto in = [&](const QString& where) { return std::ranges::all_of(words, [&](const QString& word) { return where.contains(word); }); };
        if (in(inNames)) {
            byName += listed(help);
        } else if (in(everywhere)) {
            byText += listed(help);
        }
    }
    const QString found = byName + byText;
    return found.isEmpty() ? paragraph(tl("Nothing was found. Try another word.").toHtmlEscaped()) : found;
}

QString HelpView::groupPage(const QString& first) const {
    const auto* one = tools::findHelp(first.toStdString());
    if (one == nullptr) {
        return contentsPage();
    }
    QString out = QStringLiteral("<h2>%1</h2>").arg(tl(one->group).toHtmlEscaped());
    for (const auto& help : tools::commandHelp()) {
        if (help.group == one->group) {
            out += listed(help);
        }
    }
    return out;
}

QString HelpView::topicPage(const QString& id) const {
    const auto topics = tools::helpTopics();
    const auto topic = std::ranges::find(topics, id.toStdString(), &tools::HelpTopic::id);
    if (topic == topics.end()) {
        return contentsPage();
    }
    QString out = QStringLiteral("<h2>%1</h2>").arg(tl(topic->title).toHtmlEscaped()) + paragraph(shownText(topic->about));
    for (const auto& item : tl(topic->items).split(QLatin1Char{'|'})) {
        const auto at = item.indexOf(QStringLiteral(" - "));
        out += paragraph(QStringLiteral("<b>%1</b><br>%2").arg(withNames(item.first(at), commandLink), withNames(item.sliced(at + 3), commandLink)));
    }
    return out;
}

QString HelpView::shortcutsPage() const {
    QString rows;
    for (const auto& [keys, title] : source_.shortcuts()) {
        rows += QStringLiteral("<tr><td style='padding-right: 14px;'><b>%1</b></td><td>%2</td></tr>").arg(keys.toHtmlEscaped(), title.toHtmlEscaped());
    }
    return QStringLiteral("<h2>%1</h2>").arg(tl("Keyboard Shortcuts").toHtmlEscaped()) + paragraph(tl("They can be changed in the settings.").toHtmlEscaped())
        + QStringLiteral("<table cellspacing='4'>%1</table>").arg(rows);
}

QString HelpView::commandPage(const QString& command) const {
    const auto* help = tools::findHelp(command.toStdString());
    const auto* info = infoOf(command);
    if (help == nullptr || info == nullptr) {
        return contentsPage();
    }
    const auto place = source_.place(command);
    const QString icon = place.icon.isNull() ? QString{} : QStringLiteral("<img src='%1icon/%2'>&nbsp; ").arg(kScheme, command);
    QString out = QStringLiteral("<h2>%1%2</h2>").arg(icon, titleOf(command).toHtmlEscaped());
    out += paragraph(shownText(help->about)) + heading(tl("What to do")) + steps(help->steps);
    if (!help->example.empty()) {
        out += heading(tl("Example")) + example(help->example);
    }

    QStringList facts;
    if (!place.menu.isEmpty()) {
        facts.append(tl("In the menu: %1").arg(place.menu).toHtmlEscaped());
    }
    if (!place.keys.isEmpty()) {
        facts.append(tl("Shortcut: %1").arg(place.keys).toHtmlEscaped());
    }
    QStringList others;
    const bool english = tools::shownName(*info) == info->name;
    for (const auto alias : info->extraAliases) {
        if (!alias.empty() && alias.starts_with('_') == english) {
            others.append(QString::fromUtf8(alias.data(), static_cast<qsizetype>(alias.size())).remove(QLatin1Char{'_'}));
        }
    }
    if (!english && info->name != info->polishName) {
        others.append(QLatin1Char{'_'} + command);
    }
    if (!others.isEmpty()) {
        facts.append(tl("Other names: %1").arg(others.join(QStringLiteral(", "))).toHtmlEscaped());
    }
    QString first;
    for (const auto& each : tools::commandHelp()) {
        if (each.group == help->group) {
            first = latin(each.command);
            break;
        }
    }
    facts.append(tl("More: %1").toHtmlEscaped().arg(link(QStringLiteral("group/") + first, tl(help->group))));
    return out + QStringLiteral("<br>") + paragraph(facts.join(QStringLiteral("<br>")));
}

} // namespace microcad::ui
