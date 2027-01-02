#include "LongWork.hpp"

#include "Translated.hpp"

#include <QEventLoop>
#include <QProgressDialog>
#include <QThreadPool>
#include <QTimer>

namespace pongocad::ui {

namespace {

QString shownStep(LongWork::Step step) {
    switch (step) {
        case LongWork::Step::Converting: return tl("Converting the DWG file...");
        case LongWork::Step::Reading: return tl("Reading the drawing...");
        case LongWork::Step::Checking: return tl("Checking what was written...");
        case LongWork::Step::Writing: return tl("Writing the file...");
    }
    return {};
}

} // namespace

bool runWithProgress(QWidget* parent, const QString& title, const std::shared_ptr<LongWork>& work, std::function<void()> job) {
    QThreadPool::globalInstance()->start([work, job = std::move(job)] {
        job();
        work->end();
    });
    constexpr int kShownAfterMs = 400; // most files are ready before
    constexpr int kLookMs = 30;
    QProgressDialog dialog{shownStep(work->step()), tl("Cancel"), 0, 0, parent};
    dialog.setObjectName(QStringLiteral("longWork"));
    dialog.setWindowTitle(title);
    dialog.setWindowModality(Qt::ApplicationModal);
    dialog.setMinimumDuration(kShownAfterMs);
    QEventLoop loop;
    QTimer look;
    QObject::connect(&look, &QTimer::timeout, &loop, &QEventLoop::quit);
    look.start(kLookMs);
    while (!work->hasEnded()) {
        loop.exec(dialog.isVisible() ? QEventLoop::AllEvents : QEventLoop::ExcludeUserInputEvents);
        if (dialog.wasCanceled() && work->cancel()) {
            return false;
        }
        dialog.setLabelText(shownStep(work->step()));
    }
    return true;
}

} // namespace pongocad::ui
