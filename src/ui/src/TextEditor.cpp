#include <microcad/ui/TextEditor.hpp>

#include "FractionObject.hpp"
#include "TextFormatBar.hpp"
#include "Translated.hpp"

#include <microcad/core/geometry/Tolerance.hpp>

#include <QAbstractTextDocumentLayout>
#include <QApplication>
#include <QFontMetricsF>
#include <QFrame>
#include <QHash>
#include <QKeyEvent>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QRegularExpression>
#include <QScrollBar>
#include <QStringList>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextDocumentFragment>
#include <QTextEdit>
#include <QTextLayout>
#include <QVariant>

#include <algorithm>
#include <cmath>

Q_DECLARE_METATYPE(microcad::core::geometry::TextFormat)
Q_DECLARE_METATYPE(microcad::core::geometry::ParagraphFormat)

namespace microcad::ui {

namespace geo = core::geometry;

namespace {

constexpr int kFormatProperty = QTextFormat::UserProperty + 1;
constexpr int kFractionProperty = QTextFormat::UserProperty + 2;  ///< its letters: "1/2"
constexpr int kParagraphProperty = QTextFormat::UserProperty + 3; ///< of blocks
constexpr int kMargin = 6;       ///< around the letters, pixels
constexpr int kHandleWidth = 7;
constexpr double kLeastPx = 11.0; ///< a capital letter is at least that high
constexpr double kMostPx = 160.0;

QFont fontOf(const std::string& family) {
    QFont font{QStringList{QString::fromStdString(family), QStringLiteral("Arial")}};
    font.setHintingPreference(QFont::PreferNoHinting);
    return font;
}

/// Height of a capital letter per size of the font.
double capHeightOf(const std::string& family) {
    static QHash<QString, double> known;
    const QString key = QString::fromStdString(family);
    if (const auto it = known.constFind(key); it != known.constEnd()) {
        return *it;
    }
    QFont font = fontOf(family);
    font.setPixelSize(1000);
    QPainterPath capital;
    capital.addText(QPointF{0.0, 0.0}, font, QStringLiteral("H"));
    const double height = -capital.boundingRect().top() / 1000.0;
    return *known.insert(key, height > 0.1 ? height : 0.7);
}

/// AutoCAD breaks lines only at spaces, Qt also after a hyphen. In the editor
/// every hyphen is the kind that does not break.
constexpr QChar kHyphen{0x2011};

const QRegularExpression kFractionBars{QStringLiteral("[/#^]")};

QString toEditor(QString letters) {
    return letters.replace(QLatin1Char{'-'}, kHyphen);
}

QString fromEditor(QString letters) {
    return letters.replace(kHyphen, QLatin1Char{'-'});
}

/// The letters between two places, with fractions written out.
QString lettersOf(const QTextDocument* document, int from, int to) {
    QTextCursor hand{const_cast<QTextDocument*>(document)};
    hand.setPosition(from);
    hand.setPosition(to, QTextCursor::KeepAnchor);
    const QString shown = hand.selection().toPlainText();
    if (!shown.contains(QChar::ObjectReplacementCharacter)) {
        return fromEditor(shown);
    }
    QString out;
    for (int i = from; i < to; ++i) {
        const QChar c = document->characterAt(i);
        if (c == QChar::ObjectReplacementCharacter) {
            hand.setPosition(i + 1); // the format before a cursor is the one it has
            out += hand.charFormat().stringProperty(kFractionProperty);
        } else {
            out += c == QChar::ParagraphSeparator || c == QChar::LineSeparator ? QChar{QLatin1Char{'\n'}} : c;
        }
    }
    return fromEditor(out);
}

/// Takes and gives only letters, and leaves the wheel to the drawing. Draws
/// the numbers of lists.
class LettersEdit final : public QTextEdit {
public:
    using QTextEdit::QTextEdit;

    /// What stands before the paragraph, "" for none.
    std::function<QString(const QTextBlock&)> markerOf{};
    std::function<void()> released{}; ///< the mouse, maybe after selecting
    std::function<bool(const QPoint&)> openedAt{}; ///< double click; true when there was something to open

protected:
    void insertFromMimeData(const QMimeData* source) override {
        QString letters = source->text();
        letters.replace(QStringLiteral("\r\n"), QStringLiteral("\n")).replace(QLatin1Char{'\t'}, QStringLiteral("    "));
        letters.removeIf([](QChar c) {
            return (!c.isPrint() && c != QLatin1Char{'\n'}) || c == QChar::ObjectReplacementCharacter;
        });
        textCursor().insertText(toEditor(letters), currentCharFormat());
    }
    QMimeData* createMimeDataFromSelection() const override {
        const auto cursor = textCursor();
        auto* out = new QMimeData;
        out->setText(lettersOf(document(), cursor.selectionStart(), cursor.selectionEnd()));
        return out;
    }
    void keyPressEvent(QKeyEvent* event) override {
        if (event->text() == QStringLiteral("-")) {
            textCursor().insertText(kHyphen, currentCharFormat());
            return;
        }
        QTextEdit::keyPressEvent(event);
    }
    void mouseReleaseEvent(QMouseEvent* event) override {
        QTextEdit::mouseReleaseEvent(event);
        if (released) {
            released();
        }
    }
    void mouseDoubleClickEvent(QMouseEvent* event) override {
        if (!openedAt || !openedAt(event->position().toPoint())) {
            QTextEdit::mouseDoubleClickEvent(event);
        }
    }
    void wheelEvent(QWheelEvent* event) override { event->ignore(); }
    void paintEvent(QPaintEvent* event) override {
        QTextEdit::paintEvent(event);
        QPainter painter{viewport()};
        painter.setRenderHint(QPainter::TextAntialiasing, true);
        for (auto block = document()->begin(); block.isValid(); block = block.next()) {
            const QString marker = markerOf ? markerOf(block) : QString{};
            const auto* lines = block.layout();
            if (marker.isEmpty() || lines == nullptr || lines->lineCount() == 0) {
                continue;
            }
            auto look = block.begin().atEnd() ? block.charFormat() : block.begin().fragment().charFormat();
            if (block.begin().atEnd() && block == textCursor().block()) {
                look = currentCharFormat();
            }
            QFont font = look.font();
            font.setUnderline(false);
            font.setOverline(false);
            font.setStrikeOut(false);
            painter.setFont(font);
            painter.setPen(look.foreground().color());
            const auto line = lines->lineAt(0);
            painter.drawText(
                lines->position() + QPointF{line.naturalTextRect().left() - block.blockFormat().leftMargin(), line.y() + line.ascent()},
                marker
            );
        }
    }
};

} // namespace

TextEditor::TextEditor(geo::Text text, std::vector<geo::TextStyle> styles, Look look, QWidget* canvas)
    : QObject{canvas}, text_{std::move(text)}, styles_{std::move(styles)}, look_{std::move(look)}, canvas_{canvas} {
    box_ = new QFrame{canvas};
    box_->setObjectName(QStringLiteral("textBox"));
    box_->setAttribute(Qt::WA_NoMousePropagation);
    box_->setCursor(Qt::IBeamCursor);
    box_->setStyleSheet(QStringLiteral("#textBox { background-color: %1; border: 1px solid #6f737a; }").arg(look_.background.name()));
    auto* letters = new LettersEdit{box_};
    letters->markerOf = [this](const QTextBlock& block) {
        const auto list = paragraphAt(block).list;
        int number = 1;
        for (auto before = block.previous(); before.isValid() && paragraphAt(before).list == list; before = before.previous()) {
            ++number;
        }
        return QString::fromStdString(geo::listMarker(list, number));
    };
    letters->released = [this] { applyBrush(); };
    letters->openedAt = [this](const QPoint& at) { return openField(at); };
    edit_ = letters;
    const auto drawnAlone = [this](const QTextFormat& format) {
        geo::Text out;
        out.content = format.stringProperty(kFractionProperty).toStdString();
        out.style = text_.style;
        out.widthFactor = text_.shownWidthFactor();
        out.oblique = text_.shownOblique();
        out.height = text_.height * scale_;
        auto look = format.property(kFormatProperty).value<geo::TextFormat>();
        look.color.reset(); // the pen has it
        out.setRuns({{0, out.content.size(), look}});
        return out;
    };
    auto* parts = new FractionObject{drawnAlone, edit_};
    edit_->document()->documentLayout()->registerHandler(FractionObject::kType, parts);
    edit_->document()->documentLayout()->registerHandler(FractionObject::kFieldType, parts);
    edit_->setObjectName(QStringLiteral("textEdit"));
    edit_->setFrameShape(QFrame::NoFrame);
    edit_->setStyleSheet(QStringLiteral(
        "QTextEdit { background-color: transparent; border: none; border-radius: 0px; padding: 0px; color: %1;"
        " selection-background-color: #3574f0; selection-color: white; }"
    ).arg(look_.letters.name()));
    edit_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    edit_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    edit_->setLineWrapMode(QTextEdit::FixedPixelWidth);
    edit_->setWordWrapMode(QTextOption::WordWrap);
    edit_->document()->setDocumentMargin(0.0);
    edit_->setCursorWidth(2);
    edit_->installEventFilter(this);
    handle_ = new QWidget{box_};
    handle_->setObjectName(QStringLiteral("textWidth"));
    handle_->setCursor(Qt::SizeHorCursor);
    handle_->setToolTip(tl("Frame width: drag"));
    handle_->setAttribute(Qt::WA_StyledBackground);
    handle_->setStyleSheet(QStringLiteral("background-color: #6f737a;"));
    handle_->installEventFilter(this);

    bar_ = new TextFormatBar{styles_, canvas};
    bar_->installEventFilter(this);
    for (auto* field : bar_->findChildren<QWidget*>()) {
        field->installEventFilter(this); // Esc and Ctrl+Enter work there too
    }
    connect(bar_, &TextFormatBar::formatChanged, this, [this](const auto& change) {
        changeFormat(change);
        focus();
    });
    connect(bar_, &TextFormatBar::styleChosen, this, [this](const geo::TextStyle& style) {
        text_.style = style;
        text_.widthFactor.reset();
        text_.oblique.reset();
        if (style.fixedHeight > 0.0) {
            text_.height = style.fixedHeight * text_.annotation.unitsPerMm();
        }
        refresh();
        focus();
    });
    connect(bar_, &TextFormatBar::placeChosen, this, &TextEditor::choosePlace);
    connect(bar_, &TextFormatBar::sideChosen, this, &TextEditor::chooseSide);
    connect(bar_, &TextFormatBar::listChosen, this, [this](geo::TextList list) {
        changeParagraphs([list](geo::ParagraphFormat& format) {
            format.indent = list == geo::TextList::None ? 0.0 : format.indent > 0.0 ? format.indent : geo::kListIndent;
            format.list = list;
        });
        focus();
    });
    connect(bar_, &TextFormatBar::fractionRequested, this, [this] {
        toggleFraction();
        showState();
        focus();
    });
    connect(bar_, &TextFormatBar::brushToggled, this, [this](bool on) {
        brush_.reset();
        if (on) {
            brush_ = shownFormat();
        }
        edit_->viewport()->setCursor(on ? Qt::CrossCursor : Qt::IBeamCursor);
        showState();
        focus();
    });
    connect(bar_, &TextFormatBar::spacingChosen, this, [this](double factor) {
        text_.spacingFactor = factor;
        refresh();
        focus();
    });
    connect(bar_, &TextFormatBar::caseChosen, this, &TextEditor::changeCase);
    connect(bar_, &TextFormatBar::symbolChosen, this, [this](const QString& symbol) {
        edit_->textCursor().insertText(symbol, edit_->currentCharFormat());
        focus();
    });
    connect(bar_, &TextFormatBar::fieldRequested, this, &TextEditor::requestField);
    connect(bar_, &TextFormatBar::undoRequested, edit_, &QTextEdit::undo);
    connect(bar_, &TextFormatBar::redoRequested, edit_, &QTextEdit::redo);
    connect(bar_, &TextFormatBar::accepted, this, &TextEditor::accept);

    load();
    before_ = this->text();
    connect(edit_, &QTextEdit::textChanged, this, &TextEditor::arrange);
    connect(edit_, &QTextEdit::cursorPositionChanged, this, [this] {
        leaveFraction();
        showState();
    });
    connect(edit_, &QTextEdit::currentCharFormatChanged, this, &TextEditor::showState);
    connect(edit_, &QTextEdit::selectionChanged, this, &TextEditor::showState);
}

void TextEditor::close() {
    busy_ = true;
    for (QWidget* part : {static_cast<QWidget*>(box_), static_cast<QWidget*>(bar_)}) {
        if (part != nullptr) {
            part->disconnect(this);
            part->hide();
        }
    }
}

TextEditor::~TextEditor() {
    // Deleted later: a click on one of them may be what ends the editing.
    for (QWidget* part : {static_cast<QWidget*>(box_), static_cast<QWidget*>(bar_)}) {
        if (part != nullptr) {
            part->hide();
            part->disconnect();
            part->deleteLater();
        }
    }
    if (edit_ != nullptr && box_) {
        edit_->disconnect();
        edit_->removeEventFilter(this);
    }
}

QWidget* TextEditor::bar() const noexcept {
    return bar_;
}

QTextCharFormat TextEditor::shown(const geo::TextFormat& format) const {
    const auto& family = format.font ? *format.font : text_.style.font;
    QTextCharFormat out;
    auto kept = format;
    kept.field.reset(); // only insertField() makes one
    out.setProperty(kFormatProperty, QVariant::fromValue(kept));
    const QFont font = fontOf(family);
    out.setFontFamilies(font.families());
    const double pixels = text_.height * format.heightFactor * scale_ / capHeightOf(family);
    out.setFontPointSize(std::max(1.0, pixels * 72.0 / edit_->logicalDpiY()));
    out.setFontHintingPreference(QFont::PreferNoHinting);
    out.setFontWeight(format.bold ? QFont::Bold : QFont::Normal);
    // Qt has no slant of any angle: slanted letters are shown in italics.
    const double slant = format.oblique.value_or(text_.shownOblique()).degrees();
    out.setFontItalic(format.italic || std::abs(slant) > 2.0);
    out.setFontUnderline(format.underline);
    out.setFontOverline(format.overline);
    out.setFontStrikeOut(format.strikethrough);
    out.setFontLetterSpacingType(QFont::PercentageSpacing);
    out.setFontLetterSpacing(100.0 * format.tracking);
    out.setFontStretch(std::clamp(qRound(100.0 * format.widthFactor.value_or(text_.shownWidthFactor())), 1, 4000));
    out.setVerticalAlignment(
        format.script == geo::TextScript::Super  ? QTextCharFormat::AlignSuperScript
        : format.script == geo::TextScript::Sub ? QTextCharFormat::AlignSubScript
                                                 : QTextCharFormat::AlignNormal
    );
    out.setForeground(format.color && look_.toColor ? look_.toColor(*format.color) : look_.letters);
    return out;
}

QTextCharFormat TextEditor::shownLike(const QTextCharFormat& old, geo::TextFormat format) const {
    if (old.objectType() == FractionObject::kFieldType) {
        return shownField(old.stringProperty(kFractionProperty), std::move(format), *formatAt(old).field);
    }
    if (old.objectType() != FractionObject::kType) {
        if (format.script == geo::TextScript::Stack) {
            format.script = geo::TextScript::None;
        }
        return shown(format);
    }
    format.script = geo::TextScript::Stack;
    auto out = shown(format);
    out.setObjectType(FractionObject::kType);
    out.setProperty(kFractionProperty, old.property(kFractionProperty));
    return out;
}

QTextCharFormat TextEditor::shownField(const QString& letters, geo::TextFormat format, geo::TextField field) const {
    if (format.script == geo::TextScript::Stack) {
        format.script = geo::TextScript::None;
    }
    auto out = shown(format);
    format.field = std::move(field);
    out.setObjectType(FractionObject::kFieldType);
    out.setProperty(kFractionProperty, letters);
    out.setProperty(kFormatProperty, QVariant::fromValue(format));
    return out;
}

void TextEditor::insertField(const geo::TextField& field, const std::string& letters) {
    auto cursor = edit_->textCursor();
    cursor.insertText(QString{QChar::ObjectReplacementCharacter}, shownField(QString::fromStdString(letters), shownFormat(), field));
    edit_->setTextCursor(cursor);
    leaveFraction();
}

std::optional<geo::TextField> TextEditor::fieldAt(int place) const {
    if (place < 0 || edit_->document()->characterAt(place) != QChar::ObjectReplacementCharacter) {
        return std::nullopt;
    }
    QTextCursor hand{edit_->document()};
    hand.setPosition(place + 1); // the format before a cursor is the one it has
    return formatAt(hand.charFormat()).field;
}

void TextEditor::requestField() {
    const auto cursor = edit_->textCursor();
    const bool one = cursor.selectionEnd() == cursor.selectionStart() + 1;
    emit fieldRequested((one ? fieldAt(cursor.selectionStart()) : std::nullopt).value_or(geo::TextField{geo::TextFieldKind::Object}));
}

bool TextEditor::openField(const QPoint& at) {
    const int near = edit_->cursorForPosition(at).position();
    for (const int place : {near, near - 1}) {
        if (fieldAt(place)) {
            auto cursor = edit_->textCursor();
            cursor.setPosition(place);
            cursor.setPosition(place + 1, QTextCursor::KeepAnchor);
            edit_->setTextCursor(cursor);
            requestField();
            return true;
        }
    }
    return false;
}

geo::ParagraphFormat TextEditor::paragraphAt(const QTextBlock& block) const {
    return block.blockFormat().property(kParagraphProperty).value<geo::ParagraphFormat>();
}

geo::TextFormat TextEditor::formatAt(const QTextCharFormat& format) const {
    return format.property(kFormatProperty).value<geo::TextFormat>();
}

void TextEditor::load() {
    QTextCursor cursor{edit_->document()};
    const std::string_view all{text_.content};
    const auto insert = [&](std::size_t from, std::size_t to, const geo::TextFormat& format) {
        const auto letters = all.substr(from, to - from);
        const auto shownLetters = QString::fromUtf8(letters.data(), static_cast<qsizetype>(letters.size()));
        if (format.field) {
            cursor.insertText(QString{QChar::ObjectReplacementCharacter}, shownField(shownLetters, format, *format.field));
            return;
        }
        if (format.script != geo::TextScript::Stack) {
            cursor.insertText(toEditor(shownLetters), shown(format));
            return;
        }
        const auto parts = shownLetters.split(QLatin1Char{'\n'});
        for (qsizetype i = 0; i < parts.size(); ++i) {
            if (i > 0) {
                cursor.insertText(QStringLiteral("\n"), shown({}));
            }
            insertFraction(cursor, parts[i], format);
        }
    };
    std::size_t at = 0;
    for (const auto& run : text_.runs) {
        insert(at, run.from, {});
        insert(run.from, run.to, run.format);
        at = run.to;
    }
    insert(at, all.size(), {});
    std::size_t index = 0;
    for (auto block = edit_->document()->begin(); block.isValid(); block = block.next()) {
        auto format = block.blockFormat();
        format.setProperty(kParagraphProperty, QVariant::fromValue(text_.paragraph(index++)));
        QTextCursor{block}.setBlockFormat(format);
    }
    edit_->document()->clearUndoRedoStacks();
    edit_->moveCursor(QTextCursor::End);
    if (all.empty()) {
        edit_->setCurrentCharFormat(shown({}));
    }
    leaveFraction();
}

void TextEditor::insertFraction(QTextCursor& cursor, const QString& letters, geo::TextFormat format) const {
    const auto bar = letters.indexOf(kFractionBars);
    if (bar <= 0 || bar + 1 == letters.size()) { // a side is missing
        format.script = geo::TextScript::None;
        cursor.insertText(toEditor(letters), shown(format));
        return;
    }
    QTextCharFormat like;
    like.setObjectType(FractionObject::kType);
    like.setProperty(kFractionProperty, letters);
    cursor.insertText(QString{QChar::ObjectReplacementCharacter}, shownLike(like, std::move(format)));
}

geo::Text TextEditor::text() const {
    auto out = text_;
    out.content.clear();
    std::vector<geo::TextRun> runs;
    std::vector<geo::ParagraphFormat> paragraphs;
    for (auto block = edit_->document()->begin(); block.isValid(); block = block.next()) {
        out.content += block == edit_->document()->begin() ? "" : "\n";
        const auto first = out.content.size();
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const auto fragment = it.fragment();
            const auto from = out.content.size();
            auto format = formatAt(fragment.charFormat());
            if (fragment.charFormat().objectType() == FractionObject::kType) {
                const auto letters = fragment.charFormat().stringProperty(kFractionProperty).toStdString();
                for (int i = 0; i < fragment.length(); ++i) {
                    // Two fractions without anything between would be read as one.
                    if (!runs.empty() && runs.back().to == out.content.size() && runs.back().format.script == geo::TextScript::Stack) {
                        out.content += ' ';
                    }
                    const auto start = out.content.size();
                    out.content += letters;
                    runs.push_back({start, out.content.size(), format});
                }
                continue;
            }
            if (format.field) {
                const auto letters = fragment.charFormat().stringProperty(kFractionProperty).toStdString();
                for (int i = 0; i < fragment.length(); ++i) {
                    runs.push_back({out.content.size(), out.content.size() + letters.size(), format});
                    out.content += letters;
                }
                continue;
            }
            if (format.script == geo::TextScript::Stack) {
                format.script = geo::TextScript::None;
            }
            out.content += fromEditor(fragment.text()).replace(QChar::LineSeparator, QLatin1Char{'\n'}).toStdString();
            // Ends of lines have no format: one that goes on after them did not end.
            if (!runs.empty() && runs.back().format == format
                && out.content.substr(runs.back().to, from - runs.back().to).find_first_not_of('\n') == std::string::npos) {
                runs.back().to = out.content.size();
            } else {
                runs.push_back({from, out.content.size(), std::move(format)});
            }
        }
        auto paragraph = paragraphAt(block);
        paragraphs.push_back(paragraph);
        // Lines divided with Shift+Enter belong to the item, without numbers.
        paragraph.list = geo::TextList::None;
        paragraphs.insert(paragraphs.end(), static_cast<std::size_t>(std::count(out.content.begin() + static_cast<std::ptrdiff_t>(first), out.content.end(), '\n')), paragraph);
    }
    out.setRuns(std::move(runs));
    out.setParagraphs(std::move(paragraphs));
    out.adoptCommonFormat();
    return out;
}

bool TextEditor::isChanged() const {
    const auto now = this->text();
    return now.content != before_.content || now.runs != before_.runs
        || now.paragraphs != before_.paragraphs || now.style.name != before_.style.name
        || now.alignH != before_.alignH || now.alignV != before_.alignV
        || !geo::isClose(now.height, before_.height) || !geo::isClose(now.columnWidth, before_.columnWidth)
        || !geo::isClose(now.spacingFactor, before_.spacingFactor)
        || !geo::isClose(now.shownWidthFactor(), before_.shownWidthFactor())
        || !geo::isClose(now.shownOblique().radians(), before_.shownOblique().radians());
}

void TextEditor::changeFormat(const std::function<void(geo::TextFormat&)>& change) {
    auto cursor = edit_->textCursor();
    if (!cursor.hasSelection()) {
        auto format = formatAt(edit_->currentCharFormat());
        change(format);
        edit_->setCurrentCharFormat(shown(format));
        showState();
        return;
    }
    const int from = cursor.selectionStart();
    const int to = cursor.selectionEnd();
    struct Part {
        int from;
        int to;
        QTextCharFormat old;
    };
    std::vector<Part> parts;
    for (auto block = edit_->document()->findBlock(from); block.isValid() && block.position() < to; block = block.next()) {
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const auto fragment = it.fragment();
            const int a = std::max(from, fragment.position());
            const int b = std::min(to, fragment.position() + fragment.length());
            if (a < b) {
                parts.push_back({a, b, fragment.charFormat()});
            }
        }
    }
    QTextCursor hand{edit_->document()};
    hand.beginEditBlock();
    for (auto& part : parts) {
        auto format = formatAt(part.old);
        change(format);
        hand.setPosition(part.from);
        hand.setPosition(part.to, QTextCursor::KeepAnchor);
        hand.setCharFormat(shownLike(part.old, std::move(format)));
    }
    hand.endEditBlock();
    arrange();
    showState();
}

void TextEditor::changeParagraphs(const std::function<void(geo::ParagraphFormat&)>& change) {
    const auto cursor = edit_->textCursor();
    auto* document = edit_->document();
    QTextCursor hand{document};
    hand.beginEditBlock();
    for (auto block = document->findBlock(cursor.selectionStart());
         block.isValid() && block.position() <= cursor.selectionEnd(); block = block.next()) {
        auto paragraph = paragraphAt(block);
        change(paragraph);
        auto format = block.blockFormat();
        format.setProperty(kParagraphProperty, QVariant::fromValue(paragraph));
        QTextCursor{block}.setBlockFormat(format);
    }
    hand.endEditBlock();
    arrange();
    showState();
}

void TextEditor::chooseSide(geo::TextSide side) {
    const auto cursor = edit_->textCursor();
    const auto* document = edit_->document();
    const bool whole = document->findBlock(cursor.selectionStart()) == document->begin()
        && document->findBlock(cursor.selectionEnd()) == document->lastBlock();
    if (whole && side != geo::TextSide::Justify) {
        // The text itself stands so, not each of its paragraphs.
        changeParagraphs([](geo::ParagraphFormat& format) { format.side.reset(); });
        choosePlace(static_cast<geo::TextAlignH>(side), text_.alignV);
        return;
    }
    changeParagraphs([side](geo::ParagraphFormat& format) { format.side = side; });
    focus();
}

void TextEditor::choosePlace(geo::TextAlignH h, geo::TextAlignV v) {
    // The frame stays where it is; only the point it hangs on moves.
    const auto topLeft = [this] {
        const auto now = this->text();
        return (now.corners()[3] - now.position).rotated(geo::Angle::fromRadians(-now.rotation.radians()));
    };
    const auto before = topLeft();
    const int steps = static_cast<int>(h) - static_cast<int>(text_.alignH);
    text_.alignH = h;
    text_.alignV = v;
    auto shift = before - topLeft();
    if (text_.columnWidth > 0.0) {
        shift.x = 0.5 * steps * text_.columnWidth;
    }
    text_.position += shift.rotated(text_.rotation);
    refresh();
    focus();
}

void TextEditor::toggleFraction() {
    auto cursor = edit_->textCursor();
    const auto* document = edit_->document();
    int from = cursor.selectionStart();
    int to = cursor.selectionEnd();
    if (from == to) { // the word before the cursor
        const int start = document->findBlock(from).position();
        while (from > start && !document->characterAt(from - 1).isSpace()) {
            --from;
            if (document->characterAt(from) == QChar::ObjectReplacementCharacter) {
                from = to == from + 1 ? from : from + 1;
                break;
            }
        }
    }
    while (from < to && document->characterAt(from).isSpace()) {
        ++from;
    }
    while (from < to && document->characterAt(to - 1).isSpace()) {
        --to;
    }
    if (from == to || document->findBlock(from) != document->findBlock(to)) {
        return;
    }
    QTextCursor first{edit_->document()};
    first.setPosition(from + 1);
    const auto look = first.charFormat();
    const QString letters = lettersOf(document, from, to);
    cursor.setPosition(from);
    cursor.setPosition(to, QTextCursor::KeepAnchor);
    auto format = formatAt(look);
    if (to == from + 1 && look.objectType() == FractionObject::kType) {
        format.script = geo::TextScript::None;
        cursor.insertText(toEditor(letters), shown(format));
        cursor.setPosition(from);
        cursor.setPosition(from + static_cast<int>(letters.size()), QTextCursor::KeepAnchor);
        edit_->setTextCursor(cursor);
        return;
    }
    const auto bar = letters.indexOf(kFractionBars);
    if (bar <= 0 || bar + 1 == letters.size() || cursor.selectedText().contains(QChar::ObjectReplacementCharacter)) {
        return;
    }
    format.script = geo::TextScript::Stack;
    insertFraction(cursor, letters, format);
    edit_->setTextCursor(cursor);
    leaveFraction();
}

void TextEditor::leaveFraction() {
    const auto cursor = edit_->textCursor();
    const auto now = edit_->currentCharFormat();
    if (!busy_ && !cursor.hasSelection() && (now.objectType() == FractionObject::kType || now.objectType() == FractionObject::kFieldType)) {
        edit_->setCurrentCharFormat(shownLike({}, formatAt(now)));
    }
}

void TextEditor::applyBrush() {
    if (!brush_) {
        return;
    }
    if (!edit_->textCursor().hasSelection()) {
        auto word = edit_->textCursor();
        word.select(QTextCursor::WordUnderCursor);
        edit_->setTextCursor(word);
    }
    if (edit_->textCursor().hasSelection()) {
        changeFormat([look = *brush_](geo::TextFormat& format) { format = look; });
        brush_.reset();
        edit_->viewport()->setCursor(Qt::IBeamCursor);
    }
    showState();
}

void TextEditor::changeCase(bool upper) {
    auto cursor = edit_->textCursor();
    const int from = cursor.selectionStart();
    const int to = cursor.selectionEnd();
    cursor.beginEditBlock();
    // One by one, so that every letter keeps its format.
    for (int i = from; i < to; ++i) {
        cursor.setPosition(i);
        cursor.setPosition(i + 1, QTextCursor::KeepAnchor);
        const QString letter = cursor.selectedText();
        const QString changed = upper ? letter.toUpper() : letter.toLower();
        if (changed != letter && changed.size() == 1) {
            cursor.insertText(changed, cursor.charFormat());
        }
    }
    cursor.setPosition(from);
    cursor.setPosition(to, QTextCursor::KeepAnchor);
    cursor.endEditBlock();
    edit_->setTextCursor(cursor);
    focus();
}

void TextEditor::refresh() {
    const auto typed = formatAt(edit_->currentCharFormat());
    const auto cursor = edit_->textCursor();
    // Only the look on the screen changes, so there is nothing to undo.
    auto* document = edit_->document();
    const bool bare = document->isEmpty();
    busy_ = true;
    QTextCursor hand{document};
    hand.joinPreviousEditBlock();
    for (auto block = document->begin(); block.isValid(); block = block.next()) {
        std::vector<std::pair<int, int>> places;
        std::vector<QTextCharFormat> formats;
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            places.emplace_back(it.fragment().position(), it.fragment().position() + it.fragment().length());
            formats.push_back(it.fragment().charFormat());
        }
        for (std::size_t i = 0; i < places.size(); ++i) {
            hand.setPosition(places[i].first);
            hand.setPosition(places[i].second, QTextCursor::KeepAnchor);
            hand.setCharFormat(shownLike(formats[i], formatAt(formats[i])));
        }
    }
    hand.endEditBlock();
    if (bare || !cursor.hasSelection()) {
        edit_->setCurrentCharFormat(shown(typed));
    }
    busy_ = false;
    arrange();
    showState();
}

void TextEditor::arrange() {
    if (busy_ || !box_ || !bar_ || !canvas_) {
        return;
    }
    busy_ = true;
    const auto now = this->text();
    // Baselines as far apart as on the drawing.
    auto* document = edit_->document();

    std::size_t index = 0;
    const double typedFactor = formatAt(edit_->currentCharFormat()).heightFactor;
    for (auto block = document->begin(); block.isValid(); block = block.next(), ++index) {
        double factor = block.begin().atEnd() ? typedFactor : 0.0;
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            factor = std::max(factor, formatAt(it.fragment().charFormat()).heightFactor);
        }
        QTextBlockFormat wanted = block.blockFormat();
        wanted.setLineHeight(
            std::round(100.0 * text_.height * factor * scale_ * text_.spacingFactor * 5.0 / 3.0) / 100.0,
            QTextBlockFormat::FixedHeight
        );
        const auto paragraph = paragraphAt(block);
        const auto side = paragraph.side.value_or(static_cast<geo::TextSide>(text_.alignH));
        wanted.setAlignment(
            side == geo::TextSide::Left         ? Qt::AlignLeft
                : side == geo::TextSide::Center ? Qt::AlignHCenter
                : side == geo::TextSide::Right  ? Qt::AlignRight
                                                : Qt::AlignJustify
        );
        wanted.setLeftMargin(std::round(100.0 * paragraph.indent * text_.height * scale_) / 100.0);
        if (wanted != block.blockFormat()) {
            QTextCursor hand{block};
            hand.joinPreviousEditBlock(); // goes with the change that caused it
            hand.setBlockFormat(wanted);
            hand.endEditBlock();
        }
    }

    double column = text_.columnWidth * scale_;
    if (column <= 0.0) {
        double widest = 3.0 * now.height;
        for (const auto& line : now.layout()) {
            widest = std::max(widest, line.width);
        }
        // Room for the next letters and for letters of another font.
        column = 1.15 * widest * scale_ + 24.0;
    }
    const int width = std::max(20, static_cast<int>(std::ceil(column)));
    edit_->setLineWrapColumnOrWidth(width);
    const double height = std::max(document->size().height(), text_.height * scale_ * 5.0 / 3.0);
    edit_->setGeometry(kMargin, kMargin, width + 2, static_cast<int>(std::ceil(height)) + 2);
    box_->resize(width + 2 + 2 * kMargin + kHandleWidth, edit_->height() + 2 * kMargin);
    handle_->setGeometry(box_->width() - kHandleWidth, 0, kHandleWidth, box_->height());

    // The baseline of the first line goes where the drawing has it.
    const auto first = document->begin();
    const auto* lines = first.layout();
    const double letter = now.layout().front().ascent * scale_;
    double baseline = letter;
    if (lines != nullptr && lines->lineCount() > 0) {
        baseline = document->documentLayout()->blockBoundingRect(first).top() + lines->lineAt(0).y() + lines->lineAt(0).ascent();
    }
    const QPointF anchor = look_.toCanvas(text_.position);
    const double inBox = kMargin + baseline;
    const auto layout = now.layout();
    const auto down = [&](const geo::Vec2& p) { // below the place of the text, along its own axes
        return -(p - now.position).rotated(geo::Angle::fromRadians(-now.rotation.radians())).y * scale_;
    };
    const double left = text_.alignH == geo::TextAlignH::Left ? 0.0
        : text_.alignH == geo::TextAlignH::Center              ? 0.5 * width
                                                               : width;
    QPoint corner{qRound(anchor.x() - left) - kMargin, qRound(anchor.y() + down(layout.front().origin) - inBox)};
    const QRect area = canvas_->rect().adjusted(4, 4, -4, -4);
    corner.setX(std::clamp(corner.x(), area.left(), std::max(area.left(), area.right() - box_->width())));
    corner.setY(std::clamp(corner.y(), area.top(), std::max(area.top(), area.bottom() - box_->height())));
    box_->move(corner);

    if (!bar_->isMoved()) {
        bar_->adjustSize();
        constexpr int kGap = 10;
        int y = corner.y() - bar_->height() - kGap;
        if (y < area.top()) {
            y = corner.y() + box_->height() + kGap;
        }
        y = std::clamp(y, area.top(), std::max(area.top(), area.bottom() - bar_->height()));
        bar_->move(std::clamp(corner.x(), area.left(), std::max(area.left(), area.right() - bar_->width())), y);
    }
    busy_ = false;
}

void TextEditor::place(double pixelsPerUnit) {
    const double wanted = std::clamp(text_.height * pixelsPerUnit, kLeastPx, kMostPx) / text_.height;
    if (!geo::isClose(wanted, scale_)) {
        scale_ = wanted;
        refresh();
    } else {
        arrange();
    }
    if (box_ && bar_) {
        box_->show();
        bar_->show();
        box_->raise();
        bar_->raise();
    }
}

void TextEditor::hide() {
    if (box_ && bar_) {
        box_->hide();
        bar_->hide();
    }
}

void TextEditor::focus() {
    edit_->setFocus(Qt::OtherFocusReason);
}

geo::TextFormat TextEditor::shownFormat() const {
    const auto cursor = edit_->textCursor();
    if (cursor.hasSelection()) {
        QTextCursor first{edit_->document()};
        first.setPosition(cursor.selectionStart() + 1); // the format before a cursor is the one it has
        return formatAt(first.charFormat());
    }
    auto format = formatAt(edit_->currentCharFormat());
    // The button takes apart the fraction just before the cursor.
    if (cursor.position() > 0 && edit_->document()->characterAt(cursor.position() - 1) == QChar::ObjectReplacementCharacter
        && !fieldAt(cursor.position() - 1)) {
        format.script = geo::TextScript::Stack;
    }
    return format;
}

void TextEditor::showState() {
    if (busy_ || !bar_) {
        return;
    }
    auto text = text_;
    text.content.clear();
    text.runs.clear();
    text.paragraphs.clear();
    const auto block = edit_->document()->findBlock(edit_->textCursor().selectionStart());
    bar_->showState({shownFormat(), std::move(text), paragraphAt(block), brush_.has_value()});
}

void TextEditor::accept() {
    focus(); // a height being typed in the bar counts
    emit accepted();
}

void TextEditor::cancel() {
    if (isChanged()) {
        const auto answer = QMessageBox::question(
            canvas_, tl("Text Editing"), tl("Save changes to the text?"),
            QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save
        );
        if (answer == QMessageBox::Save) {
            accept();
            return;
        }
        if (answer == QMessageBox::Cancel) {
            focus();
            return;
        }
    }
    emit cancelled();
}

bool TextEditor::handleKey(int key, Qt::KeyboardModifiers modifiers) {
    const bool ctrl = (modifiers & Qt::ControlModifier) != 0 && (modifiers & Qt::AltModifier) == 0;
    if (key == Qt::Key_Escape) {
        if (brush_) {
            brush_.reset();
            edit_->viewport()->setCursor(Qt::IBeamCursor);
            showState();
            return true;
        }
        cancel();
        return true;
    }
    if (ctrl && (key == Qt::Key_Return || key == Qt::Key_Enter)) {
        accept();
        return true;
    }
    return false;
}

bool TextEditor::eventFilter(QObject* watched, QEvent* event) {
    if (watched == handle_) {
        if (event->type() == QEvent::MouseButtonPress) {
            grabbedX_ = static_cast<QMouseEvent*>(event)->globalPosition().toPoint().x();
            grabbedWidth_ = edit_->lineWrapColumnOrWidth() / scale_;
            grabbedPosition_ = text_.position;
            return true;
        }
        if (event->type() == QEvent::MouseMove) {
            // The left side stays, wherever the text hangs.
            const double moved = (static_cast<QMouseEvent*>(event)->globalPosition().toPoint().x() - grabbedX_) / scale_;
            text_.columnWidth = std::max(text_.height, grabbedWidth_ + moved);
            const double shift = 0.5 * static_cast<int>(text_.alignH) * (text_.columnWidth - grabbedWidth_);
            text_.position = grabbedPosition_ + geo::Vec2{shift, 0.0}.rotated(text_.rotation);
            arrange();
            return true;
        }
        return false;
    }
    if (event->type() != QEvent::KeyPress && event->type() != QEvent::ShortcutOverride) {
        return QObject::eventFilter(watched, event);
    }
    const auto* key = static_cast<QKeyEvent*>(event);
    const bool ctrl = (key->modifiers() & Qt::ControlModifier) != 0 && (key->modifiers() & Qt::AltModifier) == 0;
    const bool ends = key->key() == Qt::Key_Escape
        || (ctrl && (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter));
    const bool letter = watched == edit_ && ctrl
        && (key->key() == Qt::Key_B || key->key() == Qt::Key_I || key->key() == Qt::Key_U);
    if (event->type() == QEvent::ShortcutOverride) {
        if (ends || letter) {
            event->accept(); // not a shortcut of the program now
            return true;
        }
        return false;
    }
    if (ends) {
        return handleKey(key->key(), key->modifiers());
    }
    if (letter) {
        const auto member = key->key() == Qt::Key_B ? &geo::TextFormat::bold
            : key->key() == Qt::Key_I               ? &geo::TextFormat::italic
                                                    : &geo::TextFormat::underline;
        const bool on = !(formatAt(edit_->currentCharFormat()).*member);
        changeFormat([member, on](geo::TextFormat& format) { format.*member = on; });
        return true;
    }
    if (watched == edit_ && !edit_->textCursor().hasSelection()) {
        // A list ends at an empty item, a number goes away like a letter.
        const auto cursor = edit_->textCursor();
        const auto block = cursor.block();
        const bool enter = key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter;
        const bool back = key->key() == Qt::Key_Backspace && cursor.atBlockStart();
        if (paragraphAt(block).list != geo::TextList::None && (back || (enter && block.length() <= 1))) {
            changeParagraphs([](geo::ParagraphFormat& format) {
                format.list = geo::TextList::None;
                format.indent = 0.0;
            });
            return true;
        }
    }
    if (watched == edit_ && key->key() == Qt::Key_Tab) {
        edit_->textCursor().insertText(QStringLiteral("    "), edit_->currentCharFormat());
        return true;
    }
    return false;
}

} // namespace microcad::ui
