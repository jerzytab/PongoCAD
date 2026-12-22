#include <microcad/io/package/Marketplace.hpp>

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>

#include <algorithm>
#include <array>
#include <set>

namespace microcad::io::package {

namespace {

constexpr qsizetype kLongestText = 4000;
constexpr qsizetype kMostPackages = 10'000;
constexpr qsizetype kMostNames = 5'000;

std::unexpected<PackageError> fail(const QString& message) {
    return std::unexpected{PackageError{message.toStdString()}};
}

QString text(std::string_view value) {
    return QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size()));
}

QByteArray bytes(std::string_view value) {
    return QByteArray::fromRawData(value.data(), static_cast<qsizetype>(value.size()));
}

bool isSha256(std::string_view value) {
    return value.size() == 64
        && std::ranges::all_of(value, [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}

bool readNames(const QJsonValue& value, std::vector<std::string>& names) {
    const auto array = value.toArray();
    if (array.size() > kMostNames) {
        return false;
    }
    for (const auto& name : array) {
        if (!name.isString() || name.toString().size() > kLongestText) {
            return false;
        }
        names.push_back(name.toString().toStdString());
    }
    return true;
}

std::optional<MarketEntry> readEntry(const QJsonObject& object) {
    MarketEntry out;
    for (const auto& [key, field] : {
             std::pair{QStringLiteral("id"), &out.id}, std::pair{QStringLiteral("name"), &out.name},
             std::pair{QStringLiteral("version"), &out.version}, std::pair{QStringLiteral("author"), &out.author},
             std::pair{QStringLiteral("licence"), &out.licence}, std::pair{QStringLiteral("description"), &out.description},
             std::pair{QStringLiteral("sha256"), &out.sha256},
         }) {
        const QString value = object.value(key).toString();
        if (value.size() > kLongestText) {
            return std::nullopt;
        }
        *field = value.trimmed().toStdString();
    }
    out.size = object.value(QStringLiteral("size")).toInteger();
    if (!isValidId(out.id) || out.name.empty() || !isValidVersion(out.version) || !isSha256(out.sha256) || out.size <= 0
        || out.size > kLargestFile || !readNames(object.value(QStringLiteral("symbols")), out.symbols)
        || !readNames(object.value(QStringLiteral("scripts")), out.scripts)) {
        return std::nullopt;
    }
    return out;
}

} // namespace

std::string marketPathOf(const MarketEntry& entry) {
    return "packages/" + entry.id + std::string{kFileExtension};
}

std::expected<MarketIndex, PackageError> readMarketIndex(std::string_view json) {
    QJsonParseError parse{};
    const auto root = QJsonDocument::fromJson(bytes(json), &parse).object();
    if (parse.error != QJsonParseError::NoError || root.value(QStringLiteral("format")).toString() != text(kMarketFormatName)) {
        return fail(QStringLiteral("To nie jest spis paczek MicroCAD-a."));
    }
    const int version = root.value(QStringLiteral("version")).toInt();
    if (version > kMarketVersion) {
        return fail(QStringLiteral("Marketplace wymaga nowszej wersji MicroCAD-a."));
    }
    const auto packages = root.value(QStringLiteral("packages")).toArray();
    if (version < 1 || packages.size() > kMostPackages) {
        return fail(QStringLiteral("Spis paczek jest uszkodzony."));
    }
    MarketIndex out;
    std::set<std::string> ids;
    for (const auto& value : packages) {
        auto entry = readEntry(value.toObject());
        if (entry && ids.insert(entry->id).second) {
            out.packages.push_back(std::move(*entry));
        } else {
            ++out.skipped;
        }
    }
    return out;
}

std::expected<Package, PackageError> readMarketPackage(const MarketEntry& entry, std::string_view file) {
    const auto sum = QCryptographicHash::hash(bytes(file), QCryptographicHash::Sha256).toHex();
    if (static_cast<std::int64_t>(file.size()) != entry.size || sum != bytes(entry.sha256)) {
        return fail(QStringLiteral(
            "Pobrany plik nie zgadza się ze spisem. Odśwież spis i spróbuj jeszcze raz. Paczka nie została dodana."
        ));
    }
    auto read = deserialize(file);
    if (read && (read->id != entry.id || compareVersions(read->version, entry.version) != std::strong_ordering::equal)) {
        return fail(QStringLiteral("W pliku jest inna paczka albo inna wersja, niż podaje spis. Paczka nie została dodana."));
    }
    return read;
}

std::strong_ordering compareVersions(std::string_view a, std::string_view b) {
    const auto numbers = [](std::string_view version) {
        std::array<int, 4> out{};
        const auto parts = text(version).split(u'.');
        for (std::size_t i = 0; i < std::min(out.size(), static_cast<std::size_t>(parts.size())); ++i) {
            out[i] = parts[static_cast<qsizetype>(i)].toInt();
        }
        return out;
    };
    return numbers(a) <=> numbers(b);
}

MarketState marketStateOf(const MarketEntry& entry, const Package* installed) {
    if (installed == nullptr) {
        return MarketState::NotInstalled;
    }
    if (installed->author != entry.author) {
        return MarketState::OtherAuthor;
    }
    return compareVersions(installed->version, entry.version) < 0 ? MarketState::Outdated : MarketState::Installed;
}

} // namespace microcad::io::package
