#include <microcad/ui/TextEditor.hpp>

#include "TextFormatBar.hpp"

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
#include <QPainterPath>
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

namespace microcad::ui {

namespace geo = core::geometry;

namespace {

constexpr int kFormatProperty = QTextFormat::UserProperty + 1;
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

QString toEditor(QString letters) {
    return letters.replace(QLatin1Char{'-'}, kHyphen);
}

QString fromEditor(QString letters) {
    return letters.replace(kHyphen, QLatin1Char{'-'});
}

/// Takes and gives only letters, and leaves the wheel to the drawing.
class LettersEdit final : public QTextEdit {
public:
    using QTextEdit::QTextEdit;

protected:
    void insertFromMimeData(const QMimeData* source) override {
        QString letters = source->text();
        letters.replace(QStringLiteral("\r\n"), QStringLiteral("\n")).replace(QLatin1Char{'\t'}, QStringLiteral("    "));
        letters.removeIf([](QChar c) { return !c.isPrint() && c != QLatin1Char{'\n'}; });
        textCursor().insertText(toEditor(letters), currentCharFormat());
    }
    QMimeData* createMimeDataFromSelection() const override {
        auto* out = new QMimeData;
        out->setText(fromEditor(textCursor().selection().toPlainText()));
        return out;
    }
    void keyPressEvent(QKeyEvent* event) override {
        if (event->text() == QStringLiteral("-")) {
            textCursor().insertText(kHyphen, currentCharFormat());
            return;
        }
        QTextEdit::keyPressEvent(event);
    }
    void wheelEvent(QWheelEvent* event) override { event->ignore(); }
};

} // namespace

TextEditor::TextEditor(geo::Text text, std::vector<geo::TextStyle> styles, Look look, QWidget* canvas)
    : QObject{canvas}, text_{std::move(text)}, styles_{std::move(styles)}, look_{std::move(look)}, canvas_{canvas} {
    box_ = new QFrame{canvas};
    box_->setObjectName(QStringLiteral("textBox"));
    box_->setAttribute(Qt::WA_NoMousePropagation);
    box_->setCursor(Qt::IBeamCursor);
    box_->setStyleSheet(QStringLiteral("#textBox { background-color: %1; border: 1px solid #6f737a; }").arg(look_.background.name()));
    edit_ = new LettersEdit{box_};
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
    handle_->setToolTip(QStringLiteral("Szerokość ramki: przeciągnij"));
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
            text_.height = style.fixedHeight;
        }
        refresh();
        focus();
    });
    connect(bar_, &TextFormatBar::placeChosen, this, [this](geo::TextAlignH h, geo::TextAlignV v) {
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
    connect(bar_, &TextFormatBar::undoRequested, edit_, &QTextEdit::undo);
    connect(bar_, &TextFormatBar::redoRequested, edit_, &QTextEdit::redo);
    connect(bar_, &TextFormatBar::accepted, this, &TextEditor::accept);

    load();
    before_ = this->text();
    connect(edit_, &QTextEdit::textChanged, this, &TextEditor::arrange);
    connect(edit_, &QTextEdit::cursorPositionChanged, this, &TextEditor::showState);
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
    out.setProperty(kFormatProperty, QVariant::fromValue(format));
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

geo::TextFormat TextEditor::formatAt(const QTextCharFormat& format) const {
    return format.property(kFormatProperty).value<geo::TextFormat>();
}

void TextEditor::load() {
    QTextCursor cursor{edit_->document()};
    const std::string_view all{text_.content};
    const auto insert = [&](std::size_t from, std::size_t to, const geo::TextFormat& format) {
        const auto letters = all.substr(from, to - from);
        cursor.insertText(
            toEditor(QString::fromUtf8(letters.data(), static_cast<qsizetype>(letters.size()))), shown(format)
        );
    };
    std::size_t at = 0;
    for (const auto& run : text_.runs) {
        insert(at, run.from, {});
        insert(run.from, run.to, run.format);
        at = run.to;
    }
    insert(at, all.size(), {});
    edit_->document()->clearUndoRedoStacks();
    edit_->moveCursor(QTextCursor::End);
    if (all.empty()) {
        edit_->setCurrentCharFormat(shown({}));
    }
}

geo::Text TextEditor::text() const {
    auto out = text_;
    out.content.clear();
    std::vector<geo::TextRun> runs;
    for (auto block = edit_->document()->begin(); block.isValid(); block = block.next()) {
        out.content += block == edit_->document()->begin() ? "" : "\n";
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const auto fragment = it.fragment();
            const auto from = out.content.size();
            out.content += fromEditor(fragment.text()).replace(QChar::LineSeparator, QLatin1Char{'\n'}).toStdString();
            auto format = formatAt(fragment.charFormat());
            // Ends of lines have no format: one that goes on after them did not end.
            if (!runs.empty() && runs.back().format == format
                && out.content.substr(runs.back().to, from - runs.back().to).find_first_not_of('\n') == std::string::npos) {
                runs.back().to = out.content.size();
            } else {
                runs.push_back({from, out.content.size(), std::move(format)});
            }
        }
    }
    out.setRuns(std::move(runs));
    out.adoptCommonFormat();
    return out;
}

bool TextEditor::isChanged() const {
    const auto now = this->text();
    return now.content != before_.content || now.runs != before_.runs || now.style.name != before_.style.name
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
        geo::TextFormat format;
    };
    std::vector<Part> parts;
    for (auto block = edit_->document()->findBlock(from); block.isValid() && block.position() < to; block = block.next()) {
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const auto fragment = it.fragment();
            const int a = std::max(from, fragment.position());
            const int b = std::min(to, fragment.position() + fragment.length());
            if (a < b) {
                parts.push_back({a, b, formatAt(fragment.charFormat())});
            }
        }
    }
    QTextCursor hand{edit_->document()};
    hand.beginEditBlock();
    for (auto& part : parts) {
        change(part.format);
        hand.setPosition(part.from);
        hand.setPosition(part.to, QTextCursor::KeepAnchor);
        hand.setCharFormat(shown(part.format));
    }
    hand.endEditBlock();
    arrange();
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
        std::vector<geo::TextFormat> formats;
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            places.emplace_back(it.fragment().position(), it.fragment().position() + it.fragment().length());
            formats.push_back(formatAt(it.fragment().charFormat()));
        }
        for (std::size_t i = 0; i < places.size(); ++i) {
            hand.setPosition(places[i].first);
            hand.setPosition(places[i].second, QTextCursor::KeepAnchor);
            hand.setCharFormat(shown(formats[i]));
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
    const auto side = text_.alignH == geo::TextAlignH::Left ? Qt::AlignLeft
        : text_.alignH == geo::TextAlignH::Center           ? Qt::AlignHCenter
                                                            : Qt::AlignRight;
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
        wanted.setAlignment(side);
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
    const double letter = now.layout().front().height * scale_;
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

void TextEditor::focus() {
    edit_->setFocus(Qt::OtherFocusReason);
}

void TextEditor::showState() {
    if (busy_ || !bar_) {
        return;
    }
    const auto cursor = edit_->textCursor();
    auto format = formatAt(edit_->currentCharFormat());
    if (cursor.hasSelection()) {
        QTextCursor first{edit_->document()};
        first.setPosition(cursor.selectionStart() + 1); // the format before a cursor is the one it has
        format = formatAt(first.charFormat());
    }
    auto text = text_;
    text.content.clear();
    text.runs.clear();
    bar_->showState({format, std::move(text)});
}

void TextEditor::accept() {
    focus(); // a height being typed in the bar counts
    emit accepted();
}

void TextEditor::cancel() {
    if (isChanged()) {
        const auto answer = QMessageBox::question(
            canvas_, QStringLiteral("Edycja tekstu"), QStringLiteral("Zapisać zmiany w tekście?"),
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
    if (watched == edit_ && key->key() == Qt::Key_Tab) {
        edit_->textCursor().insertText(QStringLiteral("    "), edit_->currentCharFormat());
        return true;
    }
    return false;
}

} // namespace microcad::ui
