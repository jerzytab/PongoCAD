#pragma once

#include <QDate>
#include <QString>

#include <optional>

namespace microcad::assistant {

/// What a service has counted for one answer. No token is in two of them.
struct TokenCount {
    qint64 input{0};   ///< read for the full price
    qint64 cached{0};  ///< read again, cheaper
    qint64 written{0}; ///< read and kept to be read again, dearer
    qint64 output{0};  ///< with the thinking
};

/// What answers have taken.
struct ChatUsage {
    qint64 sent{0};
    qint64 received{0};
    /// By the price list of the day of the answer; none: the model is not on it.
    std::optional<double> dollars{};

    bool operator==(const ChatUsage&) const = default;
    ChatUsage& operator+=(const ChatUsage& other);
    [[nodiscard]] qint64 tokens() const noexcept { return sent + received; }
};

[[nodiscard]] ChatUsage usageOf(const QString& model, const TokenCount& count, QDate day = QDate::currentDate());

} // namespace microcad::assistant
