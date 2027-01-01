#include <pongocad/ui/DifferencePage.hpp>

#include "CodeColors.hpp"
#include "DifferenceList.hpp"
#include "DrawingSides.hpp"
#include "FileDifference.hpp"
#include "FileGroups.hpp"
#include "LinesSides.hpp"
#include "Translated.hpp"

#include <pongocad/ui/CadIcons.hpp>
#include <pongocad/ui/GitVersions.hpp>

#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QSplitter>
#include <QStackedWidget>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QVBoxLayout>

#include <algorithm>
#include <memory>
#include <type_traits>
#include <utility>

namespace pongocad::ui {

using Kind = ChangedFile::Kind;

namespace {

/// A new file may have been committed in the meantime.
Kind kindNow(const QString& path, Kind kind, const QString& since) { return kind == Kind::New && since.isEmpty() && committedFile(path) ? Kind::Changed : kind; }

} // namespace

DifferencePage::DifferencePage(Actions actions, QWidget* parent) : QWidget{parent}, actions_{std::move(actions)} {
    setObjectName(QStringLiteral("differencePage"));
    pool_.setMaxThreadCount(1);
    auto* layout = new QVBoxLayout{this};
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(createTop());
    auto* sides = new QWidget{this};
    auto* names = new QHBoxLayout{sides};
    names->setContentsMargins(8, 2, 8, 4);
    before_ = new QLabel{sides};
    names->addWidget(before_, 1);
    names->addWidget(new QLabel{tl("Now"), sides}, 1);
    layout->addWidget(sides);
    views_ = new QStackedWidget{this};
    lines_ = new LinesSides{views_};
    drawing_ = createDrawing();
    views_->addWidget(lines_);
    views_->addWidget(drawing_);
    layout->addWidget(views_, 1);
}

DifferencePage::~DifferencePage() {
    asked_ = asked_ + 1;
    pool_.waitForDone();
}

QWidget* DifferencePage::createTop() {
    auto* top = new QWidget{this};
    auto* layout = new QHBoxLayout{top};
    layout->setContentsMargins(8, 4, 8, 4);
    layout->setSpacing(4);
    const auto button = [&](CadIconId icon, const QString& tip, const char* name, auto pressed) {
        auto* out = new QToolButton{top};
        out->setObjectName(QLatin1String{name});
        out->setIcon(CadIcons::icon(icon, 16));
        out->setIconSize({16, 16});
        out->setAutoRaise(true);
        out->setToolTip(tip);
        connect(out, &QToolButton::clicked, this, pressed);
        layout->addWidget(out);
        return out;
    };
    previous_ = button(CadIconId::PreviousChange, tl("Previous change"), "differencePrevious", [this] { step(-1); });
    next_ = button(CadIconId::NextChange, tl("Next change"), "differenceNext", [this] { step(1); });
    open_ = button(CadIconId::OpenFile, tl("Open the file"), "differenceOpen", [this] { actions_.open(path()); });
    const auto label = [&](const char* name) {
        auto* out = new QLabel{top};
        out->setObjectName(QLatin1String{name});
        out->setTextFormat(Qt::PlainText); // names of others
        layout->addWidget(out);
        return out;
    };
    title_ = label("differenceTitle");
    layout->addStretch(1);
    summary_ = label("differenceSummary");
    return top;
}

QWidget* DifferencePage::createDrawing() {
    auto* parts = new QSplitter{Qt::Vertical, views_};
    parts->setChildrenCollapsible(false);
    sides_ = new DrawingSides{parts};
    list_ = new QTreeWidget{parts};
    list_->setObjectName(QStringLiteral("differenceChanges"));
    changes_ = new PastDifferences{*list_, {
        .show = [this](const PastChange& change) { sides_->showChange(change); },
        .hide = [this] { sides_->showAllChanges(); },
    }};
    parts->addWidget(sides_);
    parts->addWidget(list_);
    parts->setStretchFactor(0, 4);
    parts->setStretchFactor(1, 1);
    return parts;
}

QString DifferencePage::path() const { return root_.isEmpty() ? QString{} : QDir{root_}.filePath(file_.name); }

QString DifferencePage::name() const { return file_.name.section(QLatin1Char{'/'}, -1); }

void DifferencePage::showFile(const QString& root, const ChangedFile& file, const QString& since) {
    before_->setText(since.isEmpty() ? tl("In the last commit") : tl("Before the merge"));
    if (root != root_ || file.name != file_.name || since != since_) {
        anew_ = true;
    }
    root_ = root;
    file_ = file;
    since_ = since;
    title_->setText(QDir::toNativeSeparators(file.name));
    read();
}

void DifferencePage::refresh() {
    if (root_.isEmpty()) {
        return;
    }
    const bool there = QFileInfo::exists(path());
    if (file_.kind != Kind::New) {
        file_.kind = there ? Kind::Changed : Kind::Deleted;
    }
    read();
}

void DifferencePage::waitUntilRead() {
    asked_ = asked_ + 1; // what has not begun yet is not worth it
    pool_.waitForDone();
    if (isVisible()) {
        QMetaObject::invokeMethod(this, &DifferencePage::refresh, Qt::QueuedConnection);
    }
}

void DifferencePage::read() {
    asked_ = asked_ + 1;
    const int asked = asked_;
    const auto path = this->path();
    open_->setVisible(file_.kind != Kind::Deleted && (isDrawing(file_) || isScript(file_)));
    if (anew_) {
        showSummary(tl("Reading the changes..."), false);
    }
    const auto start = [&](auto read) {
        pool_.start([this, asked, read = std::move(read)]() mutable {
            if (asked == asked_) {
                showWhenRead(asked, read());
            }
        });
    };
    if (isDrawing(file_)) {
        start([path, kind = file_.kind, since = since_, open = actions_.document(path)]() mutable {
            return differenceOfDrawing(path, kindNow(path, kind, since), std::move(open), since);
        });
    } else {
        start([path, kind = file_.kind, since = since_, open = actions_.text(path)] { return differenceOfLines(path, kindNow(path, kind, since), open, since); });
    }
}

template <typename Difference>
void DifferencePage::showWhenRead(int asked, Difference difference) {
    QMetaObject::invokeMethod(this, [this, asked, read = std::make_shared<Difference>(std::move(difference))] {
        if (asked != asked_) {
            return;
        }
        if constexpr (std::is_same_v<Difference, DrawingDifference>) {
            showDrawing(std::move(*read));
        } else {
            showLines(*read);
        }
        anew_ = false;
    }, Qt::QueuedConnection);
}

void DifferencePage::showDrawing(DrawingDifference read) {
    views_->setCurrentWidget(drawing_);
    const auto difference = std::make_shared<const DrawingDifference>(std::move(read));
    showSummary(summaryOf(*difference), !difference->comparison.changes.empty());
    if (!difference->trouble.isEmpty()) {
        sides_->clear();
        changes_->clear();
        return;
    }
    sides_->fill(difference, anew_);
    changes_->fill({difference, &difference->before}, difference->comparison);
}

void DifferencePage::showLines(const LinesDifference& difference) {
    views_->setCurrentWidget(lines_);
    lines_->fill(difference, isScript(file_) ? std::optional{codeLanguageOf(file_.name)} : std::nullopt);
    showSummary(summaryOf(difference), lines_->changeCount() > 0);
    at_ = anew_ ? -1 : std::min(at_, lines_->changeCount() - 1);
    if (lines_->changeCount() > 0) {
        step(at_ < 0 ? 1 : 0);
    }
}

void DifferencePage::showSummary(const QString& text, bool canStep) {
    summary_->setText(text.section(QLatin1Char{'\n'}, 0, 0));
    summary_->setToolTip(text.toHtmlEscaped().replace(QLatin1Char{'\n'}, QStringLiteral("<br>")));
    previous_->setEnabled(canStep);
    next_->setEnabled(canStep);
}

void DifferencePage::step(int by) {
    if (views_->currentWidget() == lines_) {
        at_ = std::clamp(at_ + by, 0, lines_->changeCount() - 1);
        lines_->showChange(at_);
        return;
    }
    QList<QTreeWidgetItem*> rows;
    for (QTreeWidgetItemIterator at{list_}; *at != nullptr; ++at) {
        if ((*at)->data(0, kChangeRole).isValid()) {
            rows << *at;
        }
    }
    if (rows.isEmpty()) {
        return;
    }
    const auto chosen = list_->selectedItems();
    const auto now = chosen.isEmpty() ? -1 : rows.indexOf(chosen.front());
    const auto wanted = now < 0 ? (by > 0 ? 0 : rows.size() - 1) : std::clamp<qsizetype>(now + by, 0, rows.size() - 1);
    list_->setCurrentItem(rows[wanted]);
}

} // namespace pongocad::ui
