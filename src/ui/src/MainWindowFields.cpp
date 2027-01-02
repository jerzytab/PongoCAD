// MainWindow: fields in texts and tables.

#include <pongocad/ui/MainWindow.hpp>

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/FieldDialog.hpp>

#include <QDateTime>
#include <QDir>

#include "Translated.hpp"

namespace pongocad::ui {

namespace geo = core::geometry;
namespace model = core::model;

model::FieldFacts MainWindow::fieldFacts(const std::optional<std::filesystem::path>& path) { return fieldFactsOf(path); }

model::FieldFacts fieldFactsOf(const std::optional<std::filesystem::path>& path) {
    const auto now = QDateTime::currentDateTime();
    model::FieldFacts facts;
    if (path) {
        facts.file = QDir::toNativeSeparators(QFileInfo{toQString(*path)}.absoluteFilePath()).toStdString();
    }
    facts.now = {now.date().year(), now.date().month(), now.date().day(), now.time().hour(), now.time().minute()};
    return facts;
}

void fillFields(model::Document& document, const std::filesystem::path& path) {
    const auto facts = fieldFactsOf(path);
    if (auto texts = model::textsWithNewFields(document, &facts); !texts.empty()) {
        core::commands::FollowCommand{document, std::move(texts)}.execute(document);
    }
}

int MainWindow::updateFields(const model::FieldFacts& facts) {
    if (blockEdit_) {
        return 0; // blocks have no fields
    }
    auto texts = model::textsWithNewFields(document_, &facts);
    const int count = static_cast<int>(texts.size());
    if (count > 0) {
        undoStack_.executeAndPush(std::make_unique<core::commands::FollowCommand>(document_, std::move(texts)), document_);
    }
    return count;
}

void MainWindow::insertField(const geo::TextField& draft) {
    if (blockEdit_) {
        appendHistory(tl("FIELD Close the block editor first: texts in a block have no fields."));
        return;
    }
    FieldDialog dialog{document_, fieldFacts(filePath_), draft, this};
    const int result = dialog.exec();
    if (result == FieldDialog::kPickObject) {
        canvasWidget_->requestObject(tl("Select the object"), [this, field = dialog.field()](auto object) mutable {
            field.object = object ? object->value : field.object;
            // Not from within the click on the object.
            QMetaObject::invokeMethod(this, [this, field] { insertField(field); }, Qt::QueuedConnection);
        });
        return;
    }
    if (result != QDialog::Accepted) {
        return;
    }
    if (canvasWidget_->isEditingText()) {
        canvasWidget_->insertField(dialog.field(), dialog.letters());
        return;
    }
    auto& settings = canvasWidget_->toolSettings();
    settings.pickedPoint.reset();
    settings.pickPrompt = "FIELD Specify the place of the text:";
    fieldDraft_ = std::pair{dialog.field(), dialog.letters()};
    canvasWidget_->startDrawTool(tools::ToolKind::PickPoint);
}

void MainWindow::fieldPickEnded(tools::ToolKind kind) {
    if (!fieldDraft_ || kind != tools::ToolKind::PickPoint) {
        return;
    }
    const auto [field, letters] = *std::exchange(fieldDraft_, std::nullopt);
    const auto& settings = canvasWidget_->toolSettings();
    if (!settings.pickedPoint) {
        return;
    }
    const auto& style = document_.currentTextStyle();
    geo::Text text;
    text.position = *settings.pickedPoint;
    text.style = style;
    text.annotation = model::newAnnotation(document_, style.annotative);
    text.height = (style.fixedHeight > 0.0 ? style.fixedHeight : settings.textHeight) * text.annotation.unitsPerMm();
    text.rotation = document_.ucs().angle;
    text.content = letters;
    geo::TextFormat format;
    format.field = field;
    text.setRuns({{0, letters.size(), std::move(format)}});
    // Not from within the click that ended the tool.
    QMetaObject::invokeMethod(this, [this, text = std::move(text)] {
        undoStack_.executeAndPush(std::make_unique<core::commands::AddEntityCommand>(text, "FIELD"), document_);
    }, Qt::QueuedConnection);
}

} // namespace pongocad::ui
