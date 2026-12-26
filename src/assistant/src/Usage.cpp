#include <pongocad/assistant/Usage.hpp>

#include <array>

namespace pongocad::assistant {

namespace {

constexpr double kMillion = 1e6;
constexpr double kWriting = 1.25; ///< of the price of the input, with every provider that charges for it
constexpr qint64 kNever = 0;

/// In US dollars for a million tokens.
struct Price {
    const char* model;
    double input;
    double cached;
    double output;
    qint64 longFrom{kNever}; ///< with more tokens sent than this everything is dearer
    double longInput{1.0};   ///< so many times
    double longOutput{1.0};
};

// Read on 2026-12-23 from the price lists of the providers.
constexpr std::array kPrices{
    Price{"claude-fable-5-2", 8.0, 0.20, 40.0},
    Price{"claude-opus-5-6", 4.0, 0.20, 20.0},
    Price{"claude-sonnet-5-6", 2.0, 0.10, 10.0},
    Price{"claude-haiku-5-5", 0.10, 0.01, 0.50, 100'000, 5.0, 5.0},
    // These answer when one of the above has refused.
    Price{"claude-opus-5-5", 4.0, 0.20, 20.0},
    Price{"claude-opus-5", 5.0, 0.50, 25.0},
    Price{"claude-opus-4-8", 5.0, 0.50, 25.0},
    Price{"claude-sonnet-5-5", 2.0, 0.10, 10.0},
    Price{"claude-sonnet-5", 2.0, 0.20, 10.0},
    Price{"gemini-helium", 1.50, 0.075, 7.50},
    Price{"gemini-4-hydrogen", 1.50, 0.075, 7.50},
    Price{"gemini-4-neon", 3.0, 0.15, 15.0},
    Price{"gemini-4-carbon", 4.0, 0.20, 20.0},
    Price{"gemini-3.8-flash", 0.75, 0.075, 3.75},
    Price{"gemini-3.5-flash-lite", 0.30, 0.03, 2.50},
    Price{"gpt-6.3-astra", 8.0, 0.40, 40.0, 272'000, 2.0, 1.5},
    Price{"gpt-6.2-sol", 2.0, 0.10, 10.0, 272'000, 2.0, 1.5},
    Price{"gpt-6.1-terra", 1.0, 0.05, 5.0, 272'000, 2.0, 1.5},
    Price{"gpt-6-luna", 0.10, 0.01, 0.50, 272'000, 2.0, 1.5},
};

/// Also of a model named with its date; "claude-opus-5" is not "claude-opus-5-5".
const Price* find(const QString& model) {
    const Price* best = nullptr;
    for (const auto& price : kPrices) {
        const QLatin1String name{price.model};
        const bool same = model == name || (model.startsWith(name) && model.at(name.size()) == QLatin1Char{'-'});
        if (same && (best == nullptr || name.size() > QLatin1String{best->model}.size())) {
            best = &price;
        }
    }
    return best;
}

/// The changes that Google has announced.
Price onDay(Price price, QDate day) {
    const QLatin1String model{price.model};
    if (model == QLatin1String{"gemini-3.8-flash"} && day >= QDate{2027, 1, 1}) {
        price.input *= 2.0;
        price.cached *= 2.0;
        price.output *= 2.0;
    } else if (model.startsWith(QLatin1String{"gemini-4-"}) && day >= QDate{2027, 1, 12}) {
        price.input *= kWriting; // what is new is written, and Google does not say how much
    }
    return price;
}

} // namespace

ChatUsage& ChatUsage::operator+=(const ChatUsage& other) {
    sent += other.sent;
    received += other.received;
    if (other.dollars) {
        dollars = dollars.value_or(0.0) + *other.dollars;
    }
    return *this;
}

ChatUsage usageOf(const QString& model, const TokenCount& count, QDate day) {
    ChatUsage out{count.input + count.cached + count.written, count.output, {}};
    if (const auto* listed = find(model); listed != nullptr && out.tokens() > 0) {
        const auto price = onDay(*listed, day);
        const bool isLong = price.longFrom != kNever && out.sent > price.longFrom;
        const double read = static_cast<double>(count.input) * price.input + static_cast<double>(count.cached) * price.cached
            + static_cast<double>(count.written) * price.input * kWriting;
        const double written = static_cast<double>(count.output) * price.output;
        out.dollars = (read * (isLong ? price.longInput : 1.0) + written * (isLong ? price.longOutput : 1.0)) / kMillion;
    }
    return out;
}

} // namespace pongocad::assistant
