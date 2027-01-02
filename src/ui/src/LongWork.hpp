#pragma once

#include <QString>

#include <atomic>
#include <functional>
#include <memory>
#include <optional>
#include <utility>

class QWidget;

namespace pongocad::ui {

/// Work in another thread that the user may give up. Shared by the two threads.
class LongWork {
public:
    enum class Step { Converting, Reading, Checking, Writing };

    void begin(Step step) noexcept { step_ = step; }
    [[nodiscard]] Step step() const noexcept { return step_; }

    /// False when it is too late: the result is being written.
    bool cancel() noexcept { return leave(State::Cancelled); }
    [[nodiscard]] bool isCancelled() const noexcept { return state_ == State::Cancelled; }
    /// To be asked right before anything of the user is changed: false when the work was given up. It cannot be from then on.
    [[nodiscard]] bool mayWrite() noexcept {
        begin(Step::Writing);
        return leave(State::Writing);
    }

    void end() noexcept { ended_ = true; }
    [[nodiscard]] bool hasEnded() const noexcept { return ended_; }

private:
    enum class State { Running, Cancelled, Writing };
    bool leave(State next) noexcept {
        auto now = State::Running;
        return state_.compare_exchange_strong(now, next);
    }

    std::atomic<Step> step_{Step::Converting};
    std::atomic<State> state_{State::Running};
    std::atomic<bool> ended_{false};
};

/// Runs `job` and shows that it is under way, with a button to cancel. False when cancelled: the job may then still run for a
/// while, so it must own all that it uses.
[[nodiscard]] bool runWithProgress(QWidget* parent, const QString& title, const std::shared_ptr<LongWork>& work, std::function<void()> job);

/// The same for a job with a result; nothing when cancelled.
template <class Result>
[[nodiscard]] std::optional<Result> inBackground(QWidget* parent, const QString& title, std::function<Result(LongWork& work)> job) {
    const auto work = std::make_shared<LongWork>();
    const auto result = std::make_shared<std::optional<Result>>();
    if (!runWithProgress(parent, title, work, [work, result, job = std::move(job)] { result->emplace(job(*work)); })) {
        return std::nullopt;
    }
    return std::move(*result);
}

} // namespace pongocad::ui
