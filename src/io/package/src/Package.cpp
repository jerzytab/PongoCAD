#include <microcad/io/package/Package.hpp>

#include <microcad/core/commands/Paste.hpp>
#include <microcad/io/native/NativeSerializer.hpp>

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QString>

#include <algorithm>
#include <array>
#include <cmath>
#include <set>

namespace microcad::io::package {

namespace model = core::model;

namespace {

constexpr std::size_t kLongestId = 64;
constexpr qsizetype kLongestText = 4000;
constexpr qint64 kLargestFile = 64 * 1024 * 1024;
constexpr qsizetype kMostScripts = 100;

std::unexpected<PackageError> fail(const QString& message) {
    return std::unexpected{PackageError{message.toStdString()}};
}

QString text(std::string_view value) {
    return QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size()));
}

/// Windows opens a device in place of a file with such a name.
bool isDeviceName(std::string_view name) noexcept {
    constexpr std::array<std::string_view, 4> kPlain{"con", "prn", "aux", "nul"};
    return std::ranges::contains(kPlain, name)
        || (name.size() == 4 && (name.starts_with("com") || name.starts_with("lpt")) && name[3] >= '0' && name[3] <= '9');
}

bool isValidScriptName(const QString& name) {
    const QString stem = name.chopped(std::min<qsizetype>(3, name.size()));
    return name.endsWith(QStringLiteral(".py")) && !stem.isEmpty() && name.size() <= 100
        && !isDeviceName(stem.toLower().toStdString())
        && std::ranges::all_of(stem, [](QChar c) { return c.isLetterOrNumber() || c == u'_' || c == u'-'; });
}

} // namespace

bool isValidId(std::string_view id) noexcept {
    const auto allowed = [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-'; };
    return !id.empty() && id.size() <= kLongestId && id.front() != '-' && id.back() != '-' && std::ranges::all_of(id, allowed)
        && !isDeviceName(id);
}

std::string idFromName(std::string_view name) {
    std::string out;
    for (const QChar c : text(name).toLower().replace(QChar{u'ł'}, QChar{u'l'}).normalized(QString::NormalizationForm_D)) {
        if ((c >= u'a' && c <= u'z') || (c >= u'0' && c <= u'9')) {
            out += c.toLatin1();
        } else if (!c.isMark() && !out.empty() && out.back() != '-') {
            out += '-';
        }
    }
    out.resize(std::min(out.size(), kLongestId));
    while (out.ends_with('-')) {
        out.pop_back();
    }
    return isDeviceName(out) ? out + "-1" : out;
}

bool isValidVersion(std::string_view version) {
    const auto parts = text(version).split(u'.');
    return parts.size() <= 4 && std::ranges::all_of(parts, [](const QString& part) {
        return !part.isEmpty() && part.size() <= 6 && std::ranges::all_of(part, [](QChar c) { return c >= u'0' && c <= u'9'; });
    });
}

std::vector<const model::Entity*> symbolsOf(const Package& package) {
    std::vector<const model::Entity*> out;
    for (const auto& entity : package.drawing.entities()) {
        const auto* insert = std::get_if<model::Insert>(&entity.geometry);
        if (insert != nullptr && insert->block && entity.space == model::SpaceId::model()) {
            out.push_back(&entity);
        }
    }
    return out;
}

model::Document drawingOfBlocks(const model::Document& source, std::span<const std::string> blocks) {
    auto symbols = source;
    symbols.clearEntities();
    symbols.setCurrentSpace(model::SpaceId::model());
    std::vector<model::EntityId> ids;
    for (const auto& name : blocks) {
        auto block = source.findBlock(name);
        if (!block) {
            continue;
        }
        const auto placed = std::ranges::find_if(source.entities(), [&](const auto& entity) {
            const auto* insert = std::get_if<model::Insert>(&entity.geometry);
            return insert != nullptr && insert->block == block;
        });
        const auto layer = placed != source.entities().end() ? placed->layerId : model::LayerId{1};
        ids.push_back(symbols.addEntity(
            model::Insert{std::move(block), {}, 1.0, 1.0, {}}, layer, model::Entity{}.color, model::Entity{}.linetype,
            model::Lineweight::byLayer()
        ));
    }
    return core::commands::copyOfObjects(symbols, ids);
}

double symbolScale(const Package& package, const model::DrawingUnits& drawing, const Placement& placement) noexcept {
    if (!package.mapSigns) {
        return model::insertScale(package.drawing.units(), drawing);
    }
    const double size = placement.mapScale == package.mapSigns->scale ? 1.0 : package.mapSigns->elsewhere;
    return placement.onSheet ? size : size * placement.mapScale / placement.unitMillimetres;
}

std::string serialize(const Package& package) {
    const auto drawing = native::serialize(package.drawing);
    QJsonObject root{
        {QStringLiteral("format"), text(kFormatName)},
        {QStringLiteral("version"), kFormatVersion},
        {QStringLiteral("id"), text(package.id)},
        {QStringLiteral("name"), text(package.name)},
        {QStringLiteral("packageVersion"), text(package.version)},
        {QStringLiteral("author"), text(package.author)},
        {QStringLiteral("licence"), text(package.licence)},
        {QStringLiteral("description"), text(package.description)},
        {QStringLiteral("drawing"),
         QJsonDocument::fromJson(QByteArray::fromRawData(drawing.data(), static_cast<qsizetype>(drawing.size()))).object()},
    };
    if (package.mapSigns) {
        root.insert(QStringLiteral("mapSigns"), QJsonObject{
            {QStringLiteral("scale"), package.mapSigns->scale},
            {QStringLiteral("elsewhere"), package.mapSigns->elsewhere},
        });
    }
    if (!package.scripts.empty()) {
        QJsonArray scripts;
        for (const auto& script : package.scripts) {
            scripts.append(QJsonObject{{QStringLiteral("name"), text(script.name)}, {QStringLiteral("text"), text(script.text)}});
        }
        root.insert(QStringLiteral("scripts"), scripts);
    }
    return QJsonDocument{root}.toJson(QJsonDocument::Indented).toStdString();
}

std::expected<Package, PackageError> deserialize(std::string_view json) {
    QJsonParseError parse{};
    const auto root =
        QJsonDocument::fromJson(QByteArray::fromRawData(json.data(), static_cast<qsizetype>(json.size())), &parse).object();
    if (parse.error != QJsonParseError::NoError || root.value(QStringLiteral("format")).toString() != text(kFormatName)) {
        return fail(QStringLiteral("To nie jest paczka MicroCAD-a."));
    }
    const int version = root.value(QStringLiteral("version")).toInt();
    if (version > kFormatVersion) {
        return fail(QStringLiteral("Paczka jest z nowszej wersji MicroCAD-a."));
    }
    if (version < 1) {
        return fail(QStringLiteral("Paczka jest uszkodzona: brak wersji formatu."));
    }

    Package out;
    for (const auto& [key, field] : {
             std::pair{QStringLiteral("id"), &out.id}, std::pair{QStringLiteral("name"), &out.name},
             std::pair{QStringLiteral("packageVersion"), &out.version}, std::pair{QStringLiteral("author"), &out.author},
             std::pair{QStringLiteral("licence"), &out.licence}, std::pair{QStringLiteral("description"), &out.description},
         }) {
        const QString value = root.value(key).toString();
        if (value.size() > kLongestText) {
            return fail(QStringLiteral("Paczka jest uszkodzona: za długi opis („%1”).").arg(key));
        }
        *field = value.trimmed().toStdString();
    }
    if (!isValidId(out.id) || out.name.empty() || !isValidVersion(out.version)) {
        return fail(QStringLiteral("Paczka jest uszkodzona: zły identyfikator, nazwa lub wersja."));
    }

    if (const auto signs = root.value(QStringLiteral("mapSigns")); !signs.isUndefined()) {
        const MapSigns read{signs[QStringLiteral("scale")].toInt(), signs[QStringLiteral("elsewhere")].toDouble()};
        if (read.scale < 1 || read.scale > 10'000'000 || !(read.elsewhere >= 0.01 && read.elsewhere <= 100.0)) {
            return fail(QStringLiteral("Paczka jest uszkodzona: zła skala znaków."));
        }
        out.mapSigns = read;
    }

    const auto drawing = QJsonDocument{root.value(QStringLiteral("drawing")).toObject()}.toJson(QJsonDocument::Compact);
    auto read = native::deserialize(std::string_view{drawing.constData(), static_cast<std::size_t>(drawing.size())});
    if (!read) {
        return fail(QStringLiteral("Paczka jest uszkodzona: %1").arg(text(read.error().message)));
    }
    out.drawing = std::move(*read);

    const auto scripts = root.value(QStringLiteral("scripts")).toArray();
    if (scripts.size() > kMostScripts) {
        return fail(QStringLiteral("Paczka jest uszkodzona: za dużo skryptów."));
    }
    std::set<QString> names;
    for (const auto& script : scripts) {
        const QString name = script[QStringLiteral("name")].toString();
        if (!isValidScriptName(name) || !names.insert(name.toLower()).second) {
            return fail(QStringLiteral("Paczka jest uszkodzona: zła nazwa skryptu."));
        }
        out.scripts.push_back({name.toStdString(), script[QStringLiteral("text")].toString().toStdString()});
    }
    if (out.scripts.empty() && symbolsOf(out).empty()) {
        return fail(QStringLiteral("Paczka jest pusta."));
    }
    return out;
}

std::expected<void, PackageError> saveFile(const Package& package, const std::filesystem::path& path) {
    const auto json = serialize(package);
    // What cannot be read back is not worth writing.
    if (auto check = deserialize(json); !check) {
        return std::unexpected{check.error()};
    }
    QSaveFile file{QString::fromStdU16String(path.u16string())};
    if (!file.open(QIODevice::WriteOnly) || file.write(json.data(), static_cast<qint64>(json.size())) < 0 || !file.commit()) {
        return fail(QStringLiteral("Nie można zapisać paczki: %1").arg(file.errorString()));
    }
    return {};
}

std::expected<Package, PackageError> loadFile(const std::filesystem::path& path) {
    QFile file{QString::fromStdU16String(path.u16string())};
    if (!file.open(QIODevice::ReadOnly)) {
        return fail(QStringLiteral("Nie można otworzyć pliku: %1").arg(file.errorString()));
    }
    if (file.size() > kLargestFile) {
        return fail(QStringLiteral("Plik jest za duży na paczkę."));
    }
    const QByteArray content = file.readAll();
    return deserialize(std::string_view{content.constData(), static_cast<std::size_t>(content.size())});
}

} // namespace microcad::io::package
