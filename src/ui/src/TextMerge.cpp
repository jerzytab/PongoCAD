#include "TextMerge.hpp"

#include "TextDifference.hpp"

#include <QStringEncoder>

#include <algorithm>
#include <cstddef>

namespace pongocad::ui {

namespace {

/// Goes through the changes of one side.
class Side {
public:
    Side(const QStringList& base, const QStringList& now) : now_{now}, changes_{differentLines(base, now)} {}

    [[nodiscard]] bool isDone() const { return at_ == changes_.size(); }
    [[nodiscard]] int next() const { return changes_[at_].before; }

    /// Takes the next change into the piece when it begins at `end` or before; `end` goes along.
    bool take(int& end) {
        if (isDone() || next() > end) {
            return false;
        }
        const auto& change = changes_[at_++];
        end = std::max(end, change.before + change.removed);
        shift_ = change.now + change.added - change.before - change.removed;
        return true;
    }
    /// What the lines of the base became, when no change is cut by either end.
    [[nodiscard]] QStringList lines(int from, int end, int shiftBefore) const { return now_.mid(from + shiftBefore, end + shift_ - from - shiftBefore); }
    [[nodiscard]] int shift() const { return shift_; }

private:
    const QStringList& now_;
    std::vector<LineChange> changes_;
    std::size_t at_{0};
    int shift_{0}; ///< how much further a line of the base is, after the changes taken so far
};

} // namespace

std::vector<TextPiece> mergedLines(const QStringList& base, const QStringList& mine, const QStringList& theirs) {
    Side here{base, mine};
    Side there{base, theirs};
    std::vector<TextPiece> out;
    const auto add = [&out](const QStringList& lines) {
        if (lines.isEmpty()) {
            return;
        }
        if (out.empty() || out.back().clash) {
            out.emplace_back();
        }
        out.back().mine += lines;
    };
    int done = 0;
    while (!here.isDone() || !there.isDone()) {
        const int from = here.isDone() ? there.next() : there.isDone() ? here.next() : std::min(here.next(), there.next());
        add(base.mid(done, from - done));
        const int shiftHere = here.shift();
        const int shiftThere = there.shift();
        int end = from;
        bool byMe = false;
        bool byThem = false;
        for (bool more = true; more;) {
            const bool mineToo = here.take(end);
            const bool theirsToo = there.take(end);
            byMe = byMe || mineToo;
            byThem = byThem || theirsToo;
            more = mineToo || theirsToo;
        }
        const auto its = here.lines(from, end, shiftHere);
        const auto other = there.lines(from, end, shiftThere);
        if (byMe && byThem && its != other) {
            out.push_back({true, its, base.mid(from, end - from), other});
        } else {
            add(byMe ? its : other);
        }
        done = end;
    }
    add(base.mid(done));
    return out;
}

QStringList linesOf(const std::vector<TextPiece>& pieces, std::span<const KeepLines> answers) {
    QStringList out;
    std::size_t clash = 0;
    for (const auto& piece : pieces) {
        const auto keep = piece.clash && clash < answers.size() ? answers[clash] : KeepLines::Mine;
        clash += piece.clash ? 1 : 0;
        if (keep != KeepLines::Theirs) {
            out += piece.mine;
        }
        if (keep != KeepLines::Mine) {
            out += piece.theirs;
        }
    }
    return out;
}

QByteArray writtenLike(const QStringList& lines, const QByteArray& like) {
    const bool windows = like.count("\r\n") * 2 > like.count('\n');
    auto text = lines.join(windows ? QStringLiteral("\r\n") : QStringLiteral("\n"));
    if (!lines.isEmpty() && (like.isEmpty() || like.endsWith('\n'))) {
        text += windows ? QStringLiteral("\r\n") : QStringLiteral("\n");
    }
    if (!decodedText(like).utf8) {
        QStringEncoder local{QStringEncoder::System};
        const QByteArray bytes = local.encode(text);
        if (!local.hasError()) {
            return bytes;
        }
    }
    const QByteArray mark{like.startsWith("\xEF\xBB\xBF") ? "\xEF\xBB\xBF" : ""};
    return mark + text.toUtf8();
}

} // namespace pongocad::ui
