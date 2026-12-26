#include "ChatMessageView.hpp"

#include "ChatPictures.hpp"
#include "Translated.hpp"

#include <pongocad/ui/CadIcons.hpp>
#include <pongocad/ui/Theme.hpp>

#include <QAbstractTextDocumentLayout>
#include <QClipboard>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QImage>
#include <QLabel>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextList>
#include <QTextTable>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <cmath>
#include <utility>
#include <vector>

namespace pongocad::ui {

namespace {

constexpr Shade kCodeColor{0xff1e1f22};
constexpr Shade kLineColor{0xff4e5157};
constexpr QSize kPictureRoom{240, 180};
constexpr int kParagraphSpace = 8;
constexpr int kLineSpace = 2;
constexpr int kListIndent = 20;

QString noteFor(assistant::Ending ending) {
    using enum assistant::Ending;
    switch (ending) {
        case Stopped:
            return tl("Stopped.");
        case TooLong:
            return tl("The answer was cut off, as it became too long. Write \"continue\" to get the rest.");
        case Refused:
            return tl("The model did not want to answer this question. It will not be sent again with this chat.");
        case Interrupted:
            return tl("The answer was interrupted.");
        case Complete:
            break;
    }
    return {};
}

bool isCode(const QTextBlock& block) {
    const auto format = block.blockFormat();
    return format.hasProperty(QTextFormat::BlockCodeFence) || format.hasProperty(QTextFormat::BlockCodeLanguage);
}

/// Markdown is read with hardly any space between the paragraphs.
void spaceBlocks(QTextDocument& document) {
    for (auto block = document.begin(); block.isValid(); block = block.next()) {
        QTextCursor cursor{block};
        if (cursor.currentTable() != nullptr) {
            continue;
        }
        QTextBlockFormat format;
        if (isCode(block)) {
            format.setBackground(QColor{kCodeColor});
            format.setNonBreakableLines(false); // the panel is narrow
        }
        const auto next = block.next();
        const bool goesOn = next.isValid() && ((isCode(block) && isCode(next)) || (block.textList() != nullptr && next.textList() != nullptr));
        format.setTopMargin(0);
        format.setBottomMargin(!next.isValid() ? 0 : goesOn ? kLineSpace : kParagraphSpace);
        cursor.mergeBlockFormat(format);
    }
}

void useCodeFont(QTextDocument& document) {
    QTextCharFormat code;
    code.setFontFamilies({QStringLiteral("Consolas"), QStringLiteral("monospace")});
    for (auto block = document.begin(); block.isValid(); block = block.next()) {
        std::vector<std::pair<int, int>> places; // changing them ends the iteration
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            if (const auto fragment = it.fragment(); fragment.charFormat().fontFixedPitch()) {
                places.emplace_back(fragment.position(), fragment.position() + fragment.length());
            }
        }
        for (const auto& [from, to] : places) {
            QTextCursor cursor{&document};
            cursor.setPosition(from);
            cursor.setPosition(to, QTextCursor::KeepAnchor);
            cursor.mergeCharFormat(code);
        }
    }
}

void dimTables(QTextDocument& document) {
    for (auto* frame : document.rootFrame()->childFrames()) {
        if (auto* table = qobject_cast<QTextTable*>(frame)) {
            auto format = table->format();
            format.setBorderBrush(QColor{kLineColor});
            format.setBorderCollapse(true);
            format.setBorder(1);
            format.setCellPadding(4);
            format.setBottomMargin(kParagraphSpace);
            table->setFormat(format);
        }
    }
}

} // namespace

ChatText::ChatText(QWidget* parent) : QTextBrowser{parent} {
    setFrameShape(QFrame::NoFrame);
    setStyleSheet(Theme::css(QStringLiteral("QTextBrowser { background: transparent; border: none; padding: 0; }")));
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    setOpenLinks(false);
    document()->setDocumentMargin(0);
    document()->setIndentWidth(kListIndent);
    connect(this, &QTextBrowser::anchorClicked, this, &ChatText::openLink);
    connect(this, qOverload<const QUrl&>(&QTextBrowser::highlighted), this, [this](const QUrl& url) { setToolTip(url.toDisplayString()); });
    connect(document()->documentLayout(), &QAbstractTextDocumentLayout::documentSizeChanged, this, &ChatText::fitHeight);
}

void ChatText::showMarkdown(const QString& text) {
    document()->setMarkdown(text, QTextDocument::MarkdownFeatures{QTextDocument::MarkdownDialectGitHub} | QTextDocument::MarkdownNoHTML);
    spaceBlocks(*document());
    useCodeFont(*document());
    dimTables(*document());
}

QVariant ChatText::loadResource(int /*type*/, const QUrl& /*name*/) { return {}; }

void ChatText::openLink(const QUrl& url) {
    if (url.scheme() == QStringLiteral("https") || url.scheme() == QStringLiteral("http")) {
        QDesktopServices::openUrl(url);
    }
}

void ChatText::resizeEvent(QResizeEvent* event) {
    QTextBrowser::resizeEvent(event);
    fitHeight();
}

void ChatText::wheelEvent(QWheelEvent* event) { event->ignore(); } // the whole chat is scrolled

void ChatText::fitHeight() {
    const int height = static_cast<int>(std::ceil(document()->size().height())) + 2;
    if (height != this->height()) {
        setFixedHeight(height);
    }
}

ChatMessageView::ChatMessageView(assistant::Author author, QWidget* parent) : QFrame{parent}, author_{author} {
    const bool question = author == assistant::Author::User;
    setObjectName(question ? QStringLiteral("chatQuestion") : QStringLiteral("chatAnswer"));
    auto* layout = new QVBoxLayout{this};
    layout->setSpacing(4);
    if (question) {
        setStyleSheet(Theme::css(QStringLiteral("#chatQuestion { background-color: #393b40; border-radius: 8px; }")));
        layout->setContentsMargins(10, 8, 10, 8);
    } else {
        layout->setContentsMargins(2, 0, 2, 0);
    }
    text_ = new ChatText{this};
    layout->addWidget(text_);
    note_ = new QLabel{this};
    note_->setObjectName(QStringLiteral("chatNote"));
    note_->setTextFormat(Qt::PlainText);
    note_->setWordWrap(true);
    note_->setStyleSheet(Theme::css(QStringLiteral("color: #d6ae58;")));
    note_->hide();
    layout->addWidget(note_);

    foot_ = new QWidget{this};
    auto* row = new QHBoxLayout{foot_};
    row->setContentsMargins(0, 0, 0, 0);
    footText_ = new QLabel{foot_};
    footText_->setObjectName(QStringLiteral("chatFoot"));
    footText_->setTextFormat(Qt::PlainText);
    footText_->setWordWrap(true);
    footText_->setStyleSheet(Theme::css(QStringLiteral("color: #868a91;")));
    copy_ = new QToolButton{foot_};
    copy_->setObjectName(QStringLiteral("chatCopy"));
    copy_->setIcon(CadIcons::icon(CadIconId::CopyClip, 16));
    copy_->setToolTip(tl("Copy the Answer"));
    copy_->setFocusPolicy(Qt::NoFocus);
    copy_->setAutoRaise(true);
    connect(copy_, &QToolButton::clicked, this, [this] { QGuiApplication::clipboard()->setText(shown_); });
    row->addWidget(footText_, 1);
    row->addWidget(copy_, 0, Qt::AlignTop);
    foot_->hide();
    layout->addWidget(foot_);
}

void ChatMessageView::showText(const QString& text) {
    shown_ = text;
    if (author_ == assistant::Author::User) {
        text_->setPlainText(text);
    } else {
        text_->showMarkdown(text);
    }
}

void ChatMessageView::showPictures(const std::vector<assistant::ChatPicture>& pictures) {
    auto* layout = qobject_cast<QVBoxLayout*>(this->layout());
    for (int i = 0; const auto& picture : pictures) {
        const auto image = QImage::fromData(picture.data);
        const double ratio = devicePixelRatioF();
        const auto size = image.size().scaled(kPictureRoom * ratio, Qt::KeepAspectRatio).boundedTo(image.size());
        auto shown = QPixmap::fromImage(image.scaled(size, Qt::KeepAspectRatio, Qt::SmoothTransformation));
        shown.setDevicePixelRatio(ratio);
        auto* button = new ChatPictureButton{picture.data, shown, this};
        button->setObjectName(QStringLiteral("chatPicture"));
        layout->insertWidget(i++, button, 0, Qt::AlignLeft);
    }
}

void ChatMessageView::showSteps(const QString& steps) {
    text_->hide();
    note_->setObjectName(QStringLiteral("chatSteps"));
    note_->setStyleSheet(Theme::css({}));
    note_->setTextFormat(Qt::RichText);
    note_->setText(steps);
    note_->show();
}

void ChatMessageView::showMessage(const assistant::ChatMessage& message, const QString& foot) {
    showText(message.text);
    text_->setVisible(!message.text.isEmpty());
    if (author_ == assistant::Author::User) {
        showPictures(message.pictures);
        return;
    }
    note_->setText(noteFor(message.ending));
    note_->setVisible(!note_->text().isEmpty());
    footText_->setText(foot);
    foot_->setVisible(!message.text.isEmpty() && message.calls.empty()); // otherwise more is coming
}

} // namespace pongocad::ui
