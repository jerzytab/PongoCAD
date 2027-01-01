#include "TextDifference.hpp"

#include "Translated.hpp"

#include <QHash>
#include <QStringDecoder>

#include <algorithm>
#include <cstddef>
#include <utility>

namespace pongocad::ui {

namespace {

struct Pair {
    int before{0};
    int now{0};
};

/// The algorithm of Myers. Lines that stay, in order; `gaveUp` when there would be too much to go through.
std::vector<Pair> sameLines(const std::vector<int>& before, const std::vector<int>& now, bool& gaveUp) {
    constexpr int kMostSteps = 2000;
    const int n = static_cast<int>(before.size());
    const int m = static_cast<int>(now.size());
    const int most = std::min(n + m, kMostSteps);
    const auto at = [most](int diagonal) { return static_cast<std::size_t>(diagonal + most + 1); };
    std::vector<int> furthest(static_cast<std::size_t>(2 * most + 3), 0);
    std::vector<std::vector<int>> steps; // the part of `furthest` in use before each step
    const auto goesDown = [](const auto& reach, int diagonal, int step) {
        return diagonal == -step || (diagonal != step && reach(diagonal - 1) < reach(diagonal + 1));
    };
    for (int step = 0; step <= most; ++step) {
        steps.emplace_back(furthest.begin() + static_cast<std::ptrdiff_t>(at(-step - 1)), furthest.begin() + static_cast<std::ptrdiff_t>(at(step + 1)) + 1);
        const auto reach = [&](int diagonal) { return furthest[at(diagonal)]; };
        for (int diagonal = -step; diagonal <= step; diagonal += 2) {
            int x = goesDown(reach, diagonal, step) ? reach(diagonal + 1) : reach(diagonal - 1) + 1;
            while (x < n && x - diagonal < m && x - diagonal >= 0 && before[static_cast<std::size_t>(x)] == now[static_cast<std::size_t>(x - diagonal)]) {
                ++x;
            }
            furthest[at(diagonal)] = x;
            if (x < n || x - diagonal < m) {
                continue;
            }
            // Back to the beginning by the same way.
            std::vector<Pair> same;
            int toX = n;
            int toY = m;
            for (int back = step; back >= 0; --back) {
                const auto& kept = steps[static_cast<std::size_t>(back)];
                const auto was = [&](int one) { return kept[static_cast<std::size_t>(one + back + 1)]; };
                const int here = toX - toY;
                const int from = goesDown(was, here, back) ? here + 1 : here - 1;
                const int fromX = back == 0 ? 0 : was(from);
                const int fromY = back == 0 ? 0 : fromX - from;
                while (toX > fromX && toY > fromY) {
                    same.push_back({--toX, --toY});
                }
                toX = fromX;
                toY = fromY;
            }
            std::ranges::reverse(same);
            return same;
        }
    }
    gaveUp = true;
    return {};
}

} // namespace

std::vector<LineChange> differentLines(const QStringList& before, const QStringList& now) {
    qsizetype first = 0;
    while (first < before.size() && first < now.size() && before[first] == now[first]) {
        ++first;
    }
    qsizetype last = 0;
    while (last < before.size() - first && last < now.size() - first && before[before.size() - 1 - last] == now[now.size() - 1 - last]) {
        ++last;
    }
    QHash<QString, int> numbers;
    const auto numbered = [&](const QStringList& lines) {
        std::vector<int> out;
        for (qsizetype i = first; i < lines.size() - last; ++i) {
            auto known = numbers.constFind(lines[i]);
            if (known == numbers.constEnd()) {
                known = numbers.insert(lines[i], static_cast<int>(numbers.size()));
            }
            out.push_back(*known);
        }
        return out;
    };
    const auto from = numbered(before);
    const auto to = numbered(now);
    bool gaveUp = false;
    auto same = from.empty() || to.empty() ? std::vector<Pair>{} : sameLines(from, to, gaveUp);
    same.push_back({static_cast<int>(from.size()), static_cast<int>(to.size())}); // the end

    std::vector<LineChange> out;
    const auto skipped = static_cast<int>(first);
    Pair done;
    for (const auto& pair : same) {
        if (pair.before > done.before || pair.now > done.now) {
            out.push_back({done.before + skipped, pair.before - done.before, done.now + skipped, pair.now - done.now});
        }
        done = {pair.before + 1, pair.now + 1};
    }
    return out;
}

DecodedText decodedText(const QByteArray& bytes) {
    QStringDecoder utf8{QStringDecoder::Utf8};
    QString text = utf8.decode(bytes);
    if (!utf8.hasError()) {
        return {std::move(text), true};
    }
    QStringDecoder local{QStringDecoder::System};
    text = local.decode(bytes);
    return local.hasError() ? DecodedText{QString::fromLatin1(bytes), true} : DecodedText{std::move(text), false};
}

QStringList linesOf(QString text) {
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    auto out = text.split(QLatin1Char{'\n'});
    if (out.size() > 1 && out.back().isEmpty()) {
        out.removeLast(); // the end of the last line, and not one more
    } else if (text.isEmpty()) {
        out.clear();
    }
    return out;
}

std::expected<QStringList, QString> shownLines(const QByteArray& bytes) {
    if (bytes.size() > kLargestShown || bytes.contains('\0')) {
        return std::unexpected{tl("The changes of this file cannot be shown: it is not a text, or it is too large.")};
    }
    return linesOf(decodedText(bytes).text);
}

LineCount countLines(const std::vector<LineChange>& changes) {
    LineCount out;
    for (const auto& change : changes) {
        out.added += change.added;
        out.removed += change.removed;
    }
    return out;
}

} // namespace pongocad::ui
