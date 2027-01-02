#include <pongocad/ui/MapServiceStore.hpp>

#include "PictureLook.hpp"
#include "NetworkTrouble.hpp"
#include "Translated.hpp"

#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/geodesy/CoordinateSystems.hpp>

#include <QBuffer>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QImageReader>
#include <QNetworkAccessManager>
#include <QNetworkDiskCache>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPainter>
#include <QSettings>
#include <QStandardPaths>
#include <QRegion>
#include <QThread>
#include <QTimer>
#include <QUrl>

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <memory>
#include <ranges>
#include <utility>

namespace pongocad::ui {

namespace {

namespace geo = core::geometry;
namespace model = core::model;
using Source = model::MapLayer::Source;

constexpr double kMostPixels = 16'000'000.0; ///< of one picture: 64 MB
constexpr qint64 kLargestPiece = 40'000'000;
constexpr qint64 kLargestDescription = 30'000'000; // the national ones list thousands of layers
constexpr int kPatienceMs = 30'000;                // without a single new byte
constexpr int kPrintPatienceMs = 90'000;
constexpr int kRestMs = 250;

QString allowedKey() {
    return QStringLiteral("map/allowedServers");
}

/// Straight as the drawing is, out of a picture that lies on another map.
QImage turned(const QImage& from, const geo::BoundingBox& fromBox, const geo::BoundingBox& box, const QSize& size, const geodesy::Conversion& way) {
    constexpr int kStep = 16; // between them the change is as good as even
    const int columns = size.width() / kStep + 2;
    const int rows = size.height() / kStep + 2;
    const QPointF nowhere{-1e9, -1e9};
    std::vector<QPointF> knots(static_cast<std::size_t>(columns) * static_cast<std::size_t>(rows), nowhere);
    const auto knot = [&](int column, int row) -> QPointF& { return knots[static_cast<std::size_t>(row) * static_cast<std::size_t>(columns) + static_cast<std::size_t>(column)]; };
    for (int row = 0; row < rows; ++row) {
        for (int column = 0; column < columns; ++column) {
            const geo::Vec2 at{box.min.x + box.width() * column * kStep / size.width(), box.max.y - box.height() * row * kStep / size.height()};
            if (const auto there = way.back(at)) {
                knot(column, row) = {(there->x - fromBox.min.x) / fromBox.width() * from.width(), (fromBox.max.y - there->y) / fromBox.height() * from.height()};
            }
        }
    }
    QImage out{size, QImage::Format_ARGB32_Premultiplied};
    out.fill(Qt::transparent);
    const auto pixel = [&](int x, int y) -> QRgb {
        const int nearX = std::clamp(x, 0, from.width() - 1);
        const int nearY = std::clamp(y, 0, from.height() - 1);
        return reinterpret_cast<const QRgb*>(from.constScanLine(nearY))[nearX];
    };
    const auto mixed = [](QRgb a, QRgb b, double part) {
        const auto one = [&](int first, int second) { return qRound(first + (second - first) * part); };
        return qRgba(one(qRed(a), qRed(b)), one(qGreen(a), qGreen(b)), one(qBlue(a), qBlue(b)), one(qAlpha(a), qAlpha(b)));
    };
    for (int y = 0; y < size.height(); ++y) {
        auto* line = reinterpret_cast<QRgb*>(out.scanLine(y));
        const int row = y / kStep;
        const double down = (y % kStep + 0.5) / kStep;
        for (int x = 0; x < size.width(); ++x) {
            const int column = x / kStep;
            const double along = (x % kStep + 0.5) / kStep;
            const auto upper = knot(column, row) * (1.0 - along) + knot(column + 1, row) * along;
            const auto lower = knot(column, row + 1) * (1.0 - along) + knot(column + 1, row + 1) * along;
            const auto at = upper * (1.0 - down) + lower * down;
            if (at.x() < 0.0 || at.y() < 0.0 || at.x() >= from.width() || at.y() >= from.height()) {
                continue;
            }
            const int left = static_cast<int>(std::floor(at.x() - 0.5));
            const int top = static_cast<int>(std::floor(at.y() - 0.5));
            const double partX = at.x() - 0.5 - left;
            const double partY = at.y() - 0.5 - top;
            line[x] = mixed(mixed(pixel(left, top), pixel(left + 1, top), partX), mixed(pixel(left, top + 1), pixel(left + 1, top + 1), partX), partY);
        }
    }
    return out;
}

/// Only kinds of pictures that maps come in: others have readers that do far more.
QImage pictureIn(const QByteArray& body) {
    QBuffer buffer;
    buffer.setData(body);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader{&buffer};
    const auto format = reader.format();
    constexpr std::array<const char*, 4> kKnown{"png", "jpeg", "webp", "gif"};
    const auto size = reader.size();
    const bool sensible = size.isValid() && static_cast<double>(size.width()) * size.height() <= kMostPixels;
    return sensible && std::ranges::any_of(kKnown, [&](const char* one) { return format == one; }) ? reader.read() : QImage{};
}

/// How to get from a layer of a service to the picture that is wanted.
struct Way {
    io::geo::PicturePlan plan{};
    std::string system{};
    bool straight{false}; ///< the map of the service is that of the drawing
    geo::BoundingBox box{}; ///< in the drawing
    QSize size{};
};

QSize sizeOf(const geo::BoundingBox& seen, double pixelsPerUnit) {
    const double wanted = seen.width() * seen.height() * pixelsPerUnit * pixelsPerUnit;
    const double sharp = pixelsPerUnit * std::min(1.0, std::sqrt(kMostPixels / std::max(1.0, wanted)));
    const auto side = [](double pixels) { return static_cast<int>(std::clamp(std::ceil(pixels), 1.0, 16'000.0)); };
    return {side(seen.width() * sharp), side(seen.height() * sharp)};
}

std::expected<Way, QString> wayTo(const io::geo::MapService& service, const io::geo::ServiceLayer& layer, const ServiceSource& source, const geo::BoundingBox& seen, const QSize& size) {
    Way out;
    out.box = seen;
    out.size = size;

    std::vector<std::pair<std::string, const io::geo::LayerTiles*>> systems;
    if (service.source == Source::Wms) {
        std::ranges::transform(layer.systems, std::back_inserter(systems), [](const std::string& one) { return std::pair{one, static_cast<const io::geo::LayerTiles*>(nullptr)}; });
    } else {
        for (const auto& tiles : layer.tiles) {
            if (const auto set = std::ranges::find(service.sets, tiles.set, &io::geo::TileSet::name); set != service.sets.end()) {
                systems.emplace_back(set->system, &tiles);
            }
        }
    }
    // The one of the drawing needs no turning; the next ones are exact and known to most servers.
    const auto rank = [&](const auto& one) {
        const std::array<std::string_view, 5> best{source.to, "EPSG:2180", "EPSG:3857", "EPSG:4326", "OGC:CRS84"};
        return std::ranges::find(best, std::string_view{one.first}) - best.begin();
    };
    std::ranges::stable_sort(systems, {}, rank);
    constexpr std::size_t kTries = 12;
    for (const auto& [system, tiles] : systems | std::views::take(kTries)) {
        const auto conversion = geodesy::Conversion::fromFile(system, source.to, source.metresPerUnit);
        const auto needed = conversion ? neededOfMap(seen, *conversion) : geo::BoundingBox{};
        if (!needed.isValid() || needed.width() <= 0.0 || needed.height() <= 0.0) {
            continue;
        }
        out.system = system;
        out.straight = system == source.to;
        out.plan = tiles == nullptr
            ? io::geo::planOfPicture(service, layer, source.style, system, geodesy::hasNorthFirst(system), needed, out.size.width(), out.size.height())
            : io::geo::planOfTiles(service, layer, source.style, *tiles, needed, needed.width() / out.size.width(), kMostPixels);
        return out;
    }
    return std::unexpected{tl("There is no known way from the coordinate systems of the service to that of the drawing.")};
}

/// The outline of a piece as it lies in the drawing; empty when a corner cannot be reached.
std::vector<geo::Vec2> outlineOf(const io::geo::PicturePiece& piece, const io::geo::PicturePlan& plan, const geodesy::Conversion& way) {
    std::vector<geo::Vec2> out;
    for (const auto& [x, y] : {std::pair{0, 0}, std::pair{piece.width, 0}, std::pair{piece.width, piece.height}, std::pair{0, piece.height}}) {
        const auto there = way({plan.box.min.x + plan.box.width() * (piece.x + x) / plan.width, plan.box.max.y - plan.box.height() * (piece.y + y) / plan.height});
        if (!there) {
            return {};
        }
        out.push_back(*there);
    }
    return out;
}

} // namespace

struct MapServiceStore::Recipe {
    struct Part {
        Way way{};
        QRect place{}; ///< in the picture; unused when it is the only part
    };
    std::vector<Part> parts{}; ///< their pieces follow one another
    ServiceSource source{};
    bool opaque{false};
    PicturePtr known{}; ///< a photo that is a part of the picture already
    QPoint knownAt{};
    geo::BoundingBox box{};
    QSize size{};
};

geo::BoundingBox neededOfMap(const geo::BoundingBox& box, const geodesy::Conversion& way) {
    geo::BoundingBox out;
    constexpr int kSteps = 8;
    for (int i = 0; i <= kSteps; ++i) {
        for (int k = 0; k <= kSteps; ++k) {
            if (const auto there = way.back({box.min.x + box.width() * i / kSteps, box.min.y + box.height() * k / kSteps})) {
                out.expandToInclude(*there);
            }
        }
    }
    return out;
}

ServiceSource::ServiceSource(const model::Document& document, const model::MapLayer& one)
    : kind{one.source}, address{one.file}, layer{one.table}, style{one.style}, to{document.coordinateSystem().code} {
    const double metres = model::insertUnits()[static_cast<std::size_t>(document.units().insertUnit)].millimetres / 1000.0;
    metresPerUnit = metres > 0.0 ? metres : 1.0;
}

bool ServiceSource::operator==(const ServiceSource& other) const noexcept {
    return kind == other.kind && address == other.address && layer == other.layer && style == other.style && to == other.to
        && geo::isClose(metresPerUnit, other.metresPerUnit, 0.0);
}

MapServiceStore::MapServiceStore(QObject* parent) : QObject{parent}, network_{new QNetworkAccessManager{this}}, rest_{new QTimer{this}}, progress_{new QTimer{this}} {
    pool_.setMaxThreadCount(2);
    constexpr qsizetype kKept = 64'000'000; // about 250 tiles
    tiles_.setMaxCost(kKept);
    // Servers say how long a picture stays good, and those of OpenStreetMap require that it is kept so long.
    auto* cache = new QNetworkDiskCache{this};
    cache->setCacheDirectory(QDir{QStandardPaths::writableLocation(QStandardPaths::CacheLocation)}.filePath(QStringLiteral("maps")));
    constexpr qint64 kOnDisk = 200'000'000;
    cache->setMaximumCacheSize(kOnDisk);
    network_->setCache(cache);
    rest_->setSingleShot(true);
    rest_->setInterval(kRestMs);
    connect(rest_, &QTimer::timeout, this, &MapServiceStore::startWishes);
    constexpr int kProgressMs = 200; // every step draws the view again
    progress_->setSingleShot(true);
    progress_->setInterval(kProgressMs);
    connect(progress_, &QTimer::timeout, this, &MapServiceStore::showProgress);
}

MapServiceStore& MapServiceStore::instance() {
    static QPointer<MapServiceStore> store;
    if (!store) {
        store = new MapServiceStore{QCoreApplication::instance()};
    }
    return *store;
}

QString MapServiceStore::troubleOf(const QString& address) {
    const QUrl url{address};
    if (!url.isValid() || url.host().isEmpty() || (url.scheme() != QLatin1String{"https"} && url.scheme() != QLatin1String{"http"})) {
        return tl("The address of a service starts with https:// or http://.");
    }
    if (!url.userInfo().isEmpty()) {
        return tl("This address has a password in it, which everybody who gets the drawing would see. Such services cannot be used.");
    }
    return {};
}

QString MapServiceStore::serverOf(const QString& address) {
    const QUrl url{address};
    return url.port() < 0 ? url.host().toLower() : QStringLiteral("%1:%2").arg(url.host().toLower()).arg(url.port());
}

bool MapServiceStore::isAllowed(const QString& address) {
    return troubleOf(address).isEmpty() && QSettings{}.value(allowedKey()).toStringList().contains(serverOf(address));
}

void MapServiceStore::allow(const QString& address) {
    if (!troubleOf(address).isEmpty() || isAllowed(address)) {
        return;
    }
    QSettings settings;
    settings.setValue(allowedKey(), settings.value(allowedKey()).toStringList() << serverOf(address));
    emit loaded(address);
}

QNetworkReply* MapServiceStore::fetch(const QString& address, qint64 most, QObject* context, std::function<void(Body body)> done) {
    if (const auto trouble = troubleOf(address); !trouble.isEmpty()) {
        QMetaObject::invokeMethod(context, [done = std::move(done), trouble] { done(std::unexpected{trouble}); }, Qt::QueuedConnection);
        return nullptr;
    }
    QNetworkRequest request{QUrl{address}};
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("PongoCAD/%1").arg(QCoreApplication::applicationVersion()));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::PreferNetwork);
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::AuthenticationReuseAttribute, QNetworkRequest::Manual);
    request.setTransferTimeout(kPatienceMs);
    auto* reply = network_->get(request);
    const auto tooLong = std::make_shared<bool>(false);
    connect(reply, &QNetworkReply::downloadProgress, reply, [=](qint64 received, qint64 total) {
        if (received > most || total > most) {
            *tooLong = true;
            reply->abort();
        }
    });
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, context, [=, done = std::move(done)] {
        if (*tooLong) {
            done(std::unexpected{tl("The answer of the server is too large.")});
        } else if (reply->error() == QNetworkReply::NoError) {
            done(reply->readAll());
        } else {
            // Many servers tell in words what is wrong, along with the number of the error.
            const auto body = reply->isOpen() ? reply->readAll() : QByteArray{};
            const auto told = QString::fromStdString(io::geo::troubleToldBy({body.constData(), static_cast<std::size_t>(body.size())}));
            done(std::unexpected{told.isEmpty() ? networkTrouble(*reply) : told});
        }
    });
    return reply;
}

void MapServiceStore::ask(const QString& address, Source kind, QObject* context, Described done) {
    if (kind == Source::Tiles) {
        QMetaObject::invokeMethod(context, [address, done = std::move(done)] {
            done(std::make_shared<const io::geo::MapService>(io::geo::tileService(address.toStdString())));
        }, Qt::QueuedConnection);
        return;
    }
    const auto asked = io::geo::capabilitiesAddress(address.toStdString(), kind);
    const QPointer<QObject> waiting{context};
    fetch(QString::fromStdString(asked), kLargestDescription, this, [this, asked, waiting, done = std::move(done)](Body body) {
        pool_.start([this, asked, waiting, done, body = std::move(body)] {
            std::expected<ServicePtr, QString> out;
            if (!body) {
                out = std::unexpected{body.error()};
            } else {
                const std::string_view text{body->constData(), static_cast<std::size_t>(body->size())};
                auto read = io::geo::readMapService(text, asked, geodesy::hasNorthFirst);
                if (read) {
                    out = std::make_shared<const io::geo::MapService>(std::move(*read));
                } else {
                    const auto told = QString::fromStdString(io::geo::troubleToldBy(text));
                    out = std::unexpected{told.isEmpty() ? tl(read.error().c_str()) : told};
                }
            }
            QMetaObject::invokeMethod(this, [waiting, done, out = std::move(out)] {
                if (waiting) {
                    done(out);
                }
            }, Qt::QueuedConnection);
        });
    });
}

void MapServiceStore::describe(const QString& address, QObject* context, Described done) {
    if (address.contains(QLatin1String{"{x}"}) && address.contains(QLatin1String{"{z}"})) {
        ask(address, Source::Tiles, context, std::move(done));
        return;
    }
    std::vector<Source> kinds{Source::Wms, Source::Wmts, Source::Wfs};
    const auto rank = [&](Source kind) { return !address.contains(kind == Source::Wfs ? QLatin1String{"wfs"} : kind == Source::Wmts ? QLatin1String{"wmts"} : QLatin1String{"wms"}, Qt::CaseInsensitive); };
    std::ranges::stable_sort(kinds, {}, rank);
    askAny(address, std::move(kinds), {}, context, std::move(done));
}

void MapServiceStore::askAny(const QString& address, std::vector<Source> kinds, const QString& trouble, QObject* context, Described done) {
    const auto kind = kinds.front();
    kinds.erase(kinds.begin());
    ask(address, kind, context, [this, address, kinds = std::move(kinds), trouble, context, done = std::move(done)](std::expected<ServicePtr, QString> service) {
        const auto first = service || !trouble.isEmpty() ? trouble : service.error();
        if (service) {
            done(std::move(service));
        } else if (kinds.empty()) {
            done(std::unexpected{first});
        } else {
            askAny(address, kinds, first, context, done);
        }
    });
}

MapServiceStore::Service& MapServiceStore::serviceOf(const ServiceSource& source) {
    const auto same = [address = source.address, kind = source.kind](const Service& one) { return one.kind == kind && one.address == address; };
    if (const auto known = std::ranges::find_if(services_, same); known != services_.end()) {
        return *known;
    }
    const auto address = QString::fromStdString(source.address);
    ask(address, source.kind, this, [this, same, address](std::expected<ServicePtr, QString> service) {
        if (const auto at = std::ranges::find_if(services_, same); at != services_.end()) {
            at->service = service ? *service : nullptr;
            at->trouble = service ? QString{} : service.error();
            emit loaded(address);
        }
    });
    return services_.emplace_back(source.address, source.kind);
}

MapServiceStore::State MapServiceStore::state(const ServiceSource& source) {
    const auto address = QString::fromStdString(source.address);
    if (const auto trouble = troubleOf(address); !trouble.isEmpty()) {
        return {State::Kind::Trouble, trouble, {}};
    }
    if (!isAllowed(address)) {
        return {State::Kind::NotAllowed, {}, {}};
    }
    const auto& service = serviceOf(source);
    if (!service.service) {
        return {service.trouble.isEmpty() ? State::Kind::Loading : State::Kind::Trouble, service.trouble, {}};
    }
    if (service.service->find(source.layer) == nullptr) {
        return {State::Kind::Trouble, tl("The service no longer has this layer."), service.service};
    }
    if (source.to.empty()) {
        return {State::Kind::Trouble, tl("Choose the coordinate system of the drawing first."), service.service};
    }
    if (std::ranges::contains(jobs_, source, [](const Job& job) -> const ServiceSource& { return job.wish.source; })) {
        return {State::Kind::Loading, {}, service.service};
    }
    const Answer* last = nullptr;
    for (const auto& answer : answers_) {
        if (answer.wish.source == source && (last == nullptr || answer.used > last->used)) {
            last = &answer;
        }
    }
    const auto trouble = last != nullptr ? last->trouble : QString{};
    return {trouble.isEmpty() ? State::Kind::Ready : State::Kind::Trouble, trouble, service.service};
}

bool MapServiceStore::isPhoto(const ServiceSource& source) {
    const auto service = state(source).service;
    const auto* layer = service ? service->find(source.layer) : nullptr;
    return layer != nullptr && (layer->opaque || std::ranges::contains(photos_, source));
}

bool MapServiceStore::isEnough(const Wish& has, const Wish& wish) noexcept {
    constexpr double kNear = 1.1;
    const double zoom = has.pixelsPerUnit / wish.pixelsPerUnit;
    const double slack = 1e-6 * (wish.seen.width() + wish.seen.height());
    const auto room = has.seen.inflated(slack);
    return has.source == wish.source && zoom < kNear && zoom > 1.0 / kNear && room.min.x <= wish.seen.min.x && room.min.y <= wish.seen.min.y && room.max.x >= wish.seen.max.x
        && room.max.y >= wish.seen.max.y;
}

MapServiceStore::Answer* MapServiceStore::answerTo(const Wish& wish) {
    const auto found = std::ranges::find_if(answers_, [&](const Answer& answer) { return isEnough(answer.wish, wish); });
    return found != answers_.end() ? &*found : nullptr;
}

MapServiceStore::PicturePtr MapServiceStore::picture(const ServiceSource& source, const geo::BoundingBox& seen, double pixelsPerUnit) {
    if (!seen.isValid() || !(pixelsPerUnit > 0.0) || source.to.empty() || !isAllowed(QString::fromStdString(source.address))) {
        return nullptr;
    }
    const auto service = serviceOf(source).service;
    if (!service || service->find(source.layer) == nullptr) {
        return nullptr;
    }
    const Wish wish{source, seen, pixelsPerUnit};
    if (auto* answer = answerTo(wish)) {
        answer->used = ++clock_;
        return answer->picture;
    }
    // Drawn again without being moved, it does not wait longer.
    const bool known = std::ranges::any_of(wishes_, [&](const Wish& one) { return isEnough(one, wish) && isEnough(wish, one); });
    if (!collecting_) { // all that is asked for until the next event is of one drawing of the view
        collecting_ = true;
        wishes_.clear();
        QMetaObject::invokeMethod(this, [this] { collecting_ = false; }, Qt::QueuedConnection);
    }
    wishes_.push_back(wish);
    if (!known || !rest_->isActive()) {
        rest_->start();
    }

    // Until then the one that covers the most.
    Answer* best = nullptr;
    double most = 0.0;
    for (auto& answer : answers_) {
        if (answer.picture && answer.wish.source == source && answer.picture->box.intersects(seen)) {
            const auto& box = answer.picture->box;
            const double covered = (std::min(box.max.x, seen.max.x) - std::max(box.min.x, seen.min.x)) * (std::min(box.max.y, seen.max.y) - std::max(box.min.y, seen.min.y));
            if (covered > most * (1.0 + geo::kDefaultEps) || (best != nullptr && covered > most * (1.0 - 1e-6) && answer.used > best->used)) {
                most = std::max(most, covered);
                best = &answer;
            }
        }
    }
    return best != nullptr ? best->picture : nullptr;
}

MapServiceStore::PicturePtr MapServiceStore::soFar(const ServiceSource& source, const geo::BoundingBox& seen, double pixelsPerUnit) {
    if (answerTo({source, seen, pixelsPerUnit}) != nullptr) {
        return nullptr;
    }
    const auto job = std::ranges::find_if(jobs_, [&](const Job& one) { return one.wish.source == source && one.soFar && one.soFar->box.intersects(seen); });
    return job != jobs_.end() ? job->soFar : nullptr;
}

void MapServiceStore::startWishes() {
    const auto isWished = [this](const Job& job) { return std::ranges::any_of(wishes_, [&](const Wish& wish) { return isEnough(job.wish, wish); }); };
    stop([&](const Job& job) { return !job.forPrinting && !isWished(job); });
    for (const auto& wish : std::exchange(wishes_, {})) {
        const bool coming = std::ranges::any_of(jobs_, [&](const Job& job) { return isEnough(job.wish, wish); });
        if (!coming && answerTo(wish) == nullptr) {
            auto wider = wish; // so that a small move needs nothing new
            constexpr double kRoom = 0.05;
            wider.seen = wish.seen.inflated(kRoom * std::min(wish.seen.width(), wish.seen.height()));
            start(wider, false);
        }
    }
}

void MapServiceStore::start(const Wish& wish, bool forPrinting) {
    const auto service = serviceOf(wish.source).service;
    const auto* layer = service ? service->find(wish.source.layer) : nullptr;
    if (layer == nullptr) {
        return;
    }
    auto recipe = forPrinting ? std::nullopt : besideKnown(wish, *service, *layer);
    if (!recipe) {
        auto way = wayTo(*service, *layer, wish.source, wish.seen, sizeOf(wish.seen, wish.pixelsPerUnit));
        if (!way || way->plan.pieces.empty()) {
            QMetaObject::invokeMethod(this, [this, wish, trouble = way ? QString{} : way.error()] {
                answered(wish, trouble.isEmpty() ? std::expected<PicturePtr, QString>{} : std::unexpected{trouble});
            }, Qt::QueuedConnection);
            return;
        }
        recipe.emplace();
        recipe->parts.push_back({std::move(*way), {}});
    }
    recipe->source = wish.source;
    recipe->opaque = layer->opaque;
    std::vector<QString> addresses;
    for (const auto& part : recipe->parts) {
        std::ranges::transform(part.way.plan.pieces, std::back_inserter(addresses), [](const auto& piece) { return QString::fromStdString(piece.address); });
    }
    Job job{.number = ++clock_, .wish = wish, .forPrinting = forPrinting};
    job.pieces.resize(addresses.size());
    job.missing = addresses.size();
    job.recipe = std::make_shared<const Recipe>(std::move(*recipe));
    const auto number = job.number;
    jobs_.push_back(std::move(job));
    const bool isTiled = wish.source.kind != Source::Wms; // a picture of WMS hardly ever fits another view
    for (std::size_t i = 0; i < addresses.size(); ++i) {
        const auto& address = addresses[i];
        QNetworkReply* reply = nullptr;
        if (const auto* known = tiles_.object(address)) {
            QMetaObject::invokeMethod(this, [this, number, i, image = *known] { pieceCame(number, i, {true, image, {}}); }, Qt::QueuedConnection);
        } else {
            reply = fetch(address, kLargestPiece, this, [this, number, i, address, isTiled](Body body) {
                if (!body) {
                    pieceCame(number, i, {true, {}, body.error()});
                    return;
                }
                pool_.start([this, number, i, address, isTiled, body = std::move(*body)] {
                    Piece piece{true, pictureIn(body), {}};
                    if (piece.image.isNull()) {
                        const auto told = QString::fromStdString(io::geo::troubleToldBy({body.constData(), static_cast<std::size_t>(body.size())}));
                        piece.trouble = told.isEmpty() ? tl("The server has not sent a picture.") : told;
                    }
                    QMetaObject::invokeMethod(this, [this, number, i, address, isTiled, piece = std::move(piece)] {
                        if (isTiled && !piece.image.isNull()) {
                            tiles_.insert(address, new QImage{piece.image}, piece.image.sizeInBytes() + 1); // the cache owns it
                        }
                        pieceCame(number, i, piece);
                    }, Qt::QueuedConnection);
                });
            });
        }
        if (const auto at = std::ranges::find(jobs_, number, &Job::number); at != jobs_.end()) {
            at->replies.emplace_back(reply);
        }
    }
}

std::optional<MapServiceStore::Recipe> MapServiceStore::besideKnown(const Wish& wish, const io::geo::MapService& service, const io::geo::ServiceLayer& layer) const {
    // Tiles are kept one by one anyway. A drawn map has signs and numbers, which would be cut where two pictures meet.
    if (wish.source.kind != Source::Wms || !(layer.opaque || std::ranges::contains(photos_, wish.source))) {
        return std::nullopt;
    }
    const Answer* best = nullptr;
    double most = 0.3 * wish.seen.width() * wish.seen.height(); // less is not worth several questions
    for (const auto& answer : answers_) {
        constexpr double kSame = 1e-6;
        if (!answer.picture || !answer.picture->whole || answer.picture->image.isNull() || answer.wish.source != wish.source
            || std::abs(answer.wish.pixelsPerUnit / wish.pixelsPerUnit - 1.0) > kSame || !answer.picture->box.intersects(wish.seen)) {
            continue;
        }
        const auto& box = answer.picture->box;
        const double covered = (std::min(box.max.x, wish.seen.max.x) - std::max(box.min.x, wish.seen.min.x)) * (std::min(box.max.y, wish.seen.max.y) - std::max(box.min.y, wish.seen.min.y));
        if (covered > most) {
            most = covered;
            best = &answer;
        }
    }
    if (best == nullptr) {
        return std::nullopt;
    }
    // On the pixels of the known one, so that it stays as sharp as it is.
    const auto& known = *best->picture;
    const double across = known.box.width() / known.image.width();
    const double up = known.box.height() / known.image.height();
    const auto cell = [](double at) { return static_cast<int>(at); };
    const int left = cell(std::floor((wish.seen.min.x - known.box.min.x) / across));
    const int right = cell(std::ceil((wish.seen.max.x - known.box.min.x) / across));
    const int top = cell(std::floor((known.box.max.y - wish.seen.max.y) / up));
    const int bottom = cell(std::ceil((known.box.max.y - wish.seen.min.y) / up));
    Recipe out;
    out.known = best->picture;
    out.knownAt = {-left, -top};
    out.size = {right - left, bottom - top};
    if (static_cast<double>(out.size.width()) * out.size.height() > 1.2 * kMostPixels) { // the window has grown
        return std::nullopt;
    }
    const auto boxOf = [&](const QRect& part) {
        const geo::Vec2 corner{known.box.min.x + (left + part.x()) * across, known.box.max.y - (top + part.y()) * up};
        return geo::BoundingBox{{corner.x, corner.y - part.height() * up}, {corner.x + part.width() * across, corner.y}};
    };
    const QRect all{QPoint{}, out.size};
    out.box = boxOf(all);
    for (const auto& gap : QRegion{all} - QRegion{QRect{out.knownAt, known.image.size()}}) {
        constexpr int kUnder = 3; // a turned picture may lack its outermost pixels
        const auto place = gap.adjusted(-kUnder, -kUnder, kUnder, kUnder);
        auto way = wayTo(service, layer, wish.source, boxOf(place), place.size());
        if (!way || way->plan.pieces.empty()) {
            return std::nullopt;
        }
        out.parts.push_back({std::move(*way), place});
    }
    return out.parts.empty() ? std::nullopt : std::optional{std::move(out)};
}

std::expected<MapServiceStore::PicturePtr, QString> MapServiceStore::make(const Recipe& recipe, const std::vector<Piece>& pieces) {
    auto out = std::make_shared<ServicePicture>();
    out->photo = recipe.opaque || recipe.known != nullptr;
    const bool isComing = !std::ranges::all_of(pieces, &Piece::came);
    QString trouble;
    bool any = false;
    std::size_t next = 0;
    if (recipe.known) {
        out->box = recipe.box;
        out->image = QImage{recipe.size, QImage::Format_ARGB32_Premultiplied};
        out->image.fill(Qt::transparent);
    }
    for (const auto& [way, place] : recipe.parts) {
        QImage whole{way.plan.width, way.plan.height, QImage::Format_ARGB32_Premultiplied};
        whole.fill(Qt::transparent);
        const auto conversion = geodesy::Conversion::fromFile(way.system, recipe.source.to, recipe.source.metresPerUnit);
        if (!conversion) {
            return std::unexpected{tl("There is no known way from the coordinate systems of the service to that of the drawing.")};
        }
        QPainter painter{&whole};
        for (const auto& spot : way.plan.pieces) {
            const auto& piece = pieces[next++];
            if (!piece.image.isNull()) {
                painter.drawImage(QRect{spot.x, spot.y, spot.width, spot.height}, piece.image);
                any = true;
                if (isComing) {
                    out->photo = out->photo || isLikePhoto(piece.image); // of the whole there is too little to judge by
                    out->came.push_back(outlineOf(spot, way.plan, *conversion));
                }
            } else {
                out->whole = false;
                trouble = trouble.isEmpty() ? piece.trouble : trouble;
            }
        }
        painter.end();
        if (!recipe.known && !isComing) {
            out->photo = out->photo || isLikePhoto(whole);
        }
        const auto low = way.straight ? (*conversion)(way.plan.box.min) : std::nullopt;
        const auto high = way.straight ? (*conversion)(way.plan.box.max) : std::nullopt;
        const bool isStraight = low && high;
        auto upright = isStraight ? std::move(whole) : turned(whole, way.plan.box, way.box, way.size, *conversion);
        if (recipe.known) {
            QPainter{&out->image}.drawImage(place, upright);
        } else {
            out->box = isStraight ? geo::BoundingBox{*low, *high} : way.box;
            out->image = std::move(upright);
        }
    }
    if (!any) {
        return std::unexpected{trouble};
    }
    if (recipe.known) {
        QPainter{&out->image}.drawImage(recipe.knownAt, recipe.known->image);
    }
    return out;
}

void MapServiceStore::pieceCame(std::uint64_t number, std::size_t place, Piece piece) {
    const auto at = std::ranges::find(jobs_, number, &Job::number);
    if (at == jobs_.end()) {
        return; // it was stopped
    }
    at->pieces[place] = std::move(piece);
    at->isShown = false;
    if (--at->missing > 0) {
        if (!progress_->isActive()) {
            progress_->start();
        }
        return;
    }
    pool_.start([this, number, recipe = at->recipe, pieces = std::move(at->pieces)] {
        QMetaObject::invokeMethod(this, [this, number, made = make(*recipe, pieces)] {
            if (const auto job = std::ranges::find(jobs_, number, &Job::number); job != jobs_.end()) {
                const auto wish = job->wish;
                jobs_.erase(job);
                answered(wish, made);
            }
        }, Qt::QueuedConnection);
    });
}

void MapServiceStore::showProgress() {
    for (auto& job : jobs_) {
        if (job.forPrinting || job.isShown || job.isMaking || job.missing == 0) {
            continue;
        }
        job.isShown = true;
        job.isMaking = true;
        pool_.start([this, number = job.number, recipe = job.recipe, pieces = job.pieces] {
            QMetaObject::invokeMethod(this, [this, number, made = make(*recipe, pieces)] {
                const auto at = std::ranges::find(jobs_, number, &Job::number);
                if (at == jobs_.end()) {
                    return;
                }
                at->isMaking = false;
                if (!at->isShown && at->missing > 0) {
                    progress_->start();
                }
                if (made) {
                    at->soFar = *made;
                    emit progressed();
                }
            }, Qt::QueuedConnection);
        });
    }
}

void MapServiceStore::answered(const Wish& wish, std::expected<PicturePtr, QString> made) {
    std::erase_if(answers_, [&](const Answer& answer) { return isEnough(answer.wish, wish) || (!answer.picture && answer.wish.source == wish.source); });
    if (made && *made && (*made)->photo && !std::ranges::contains(photos_, wish.source)) {
        photos_.push_back(wish.source);
    }
    answers_.push_back({wish, made ? *made : nullptr, made ? QString{} : made.error(), ++clock_});
    dropOld();
    emit loaded(QString::fromStdString(wish.source.address));
}

void MapServiceStore::dropOld() {
    constexpr qsizetype kMostBytes = 160'000'000;
    const auto bytes = [this] {
        qsizetype all = 0;
        std::ranges::for_each(answers_, [&](const Answer& answer) { all += answer.picture ? answer.picture->image.sizeInBytes() : 0; });
        return all;
    };
    while (answers_.size() > 1 && bytes() > kMostBytes) {
        answers_.erase(std::ranges::min_element(answers_, {}, &Answer::used));
    }
}

void MapServiceStore::stop(const std::function<bool(const Job& job)>& which) {
    std::vector<QPointer<QNetworkReply>> replies;
    std::erase_if(jobs_, [&](const Job& job) {
        const bool gone = which(job);
        if (gone) {
            replies.insert(replies.end(), job.replies.begin(), job.replies.end());
        }
        return gone;
    });
    for (const auto& reply : replies) { // it ends at once, and the job must be gone by then
        if (reply) {
            reply->abort();
        }
    }
}

bool MapServiceStore::waitFor(const std::function<bool()>& until) {
    QElapsedTimer clock;
    clock.start();
    QEventLoop loop;
    QTimer look;
    connect(&look, &QTimer::timeout, &loop, &QEventLoop::quit);
    constexpr int kLookMs = 20;
    look.start(kLookMs);
    while (!until() && clock.elapsed() < kPrintPatienceMs) {
        loop.exec(QEventLoop::ExcludeUserInputEvents);
    }
    return until();
}

QString MapServiceStore::troubleNow(const ServiceSource& source) {
    const auto isKnown = [&] {
        const auto now = state(source);
        return now.service != nullptr || now.kind == State::Kind::Trouble || now.kind == State::Kind::NotAllowed;
    };
    if (!waitFor(isKnown)) {
        return tl("The server takes too long to answer.");
    }
    const auto now = state(source);
    if (now.kind == State::Kind::NotAllowed) {
        return tl("You have not allowed connecting to this server.");
    }
    return !now.service || now.service->find(source.layer) == nullptr || source.to.empty() ? now.trouble : QString{};
}

MapServiceStore::PicturePtr MapServiceStore::pictureNow(const ServiceSource& source, const geo::BoundingBox& seen, double pixelsPerUnit) {
    if (QThread::currentThread() != thread() || !seen.isValid() || !(pixelsPerUnit > 0.0)) {
        return nullptr;
    }
    const auto name = QString::fromStdString(source.layer);
    const auto missed = [&](const QString& why) {
        printTroubles_.append(QStringLiteral("%1: %2").arg(name, why));
        return nullptr;
    };
    const Wish wish{source, seen, pixelsPerUnit};
    if (const auto trouble = troubleNow(source); !trouble.isEmpty()) {
        return missed(trouble);
    }
    if (const auto* answer = answerTo(wish); answer != nullptr && !answer->trouble.isEmpty()) {
        std::erase_if(answers_, [&](const Answer& one) { return !one.trouble.isEmpty() && one.wish.source == source; }); // it may work now
    }
    if (answerTo(wish) == nullptr) {
        start(wish, true);
    }
    if (!waitFor([&] { return answerTo(wish) != nullptr; })) {
        stop([&](const Job& job) { return job.forPrinting; });
        return missed(tl("The server takes too long to answer."));
    }
    auto* answer = answerTo(wish);
    answer->used = ++clock_;
    return answer->trouble.isEmpty() ? answer->picture : missed(answer->trouble);
}

QStringList MapServiceStore::takePrintTroubles() {
    auto out = std::exchange(printTroubles_, {});
    out.removeDuplicates();
    return out;
}

void MapServiceStore::forget(const std::string& address) {
    std::erase_if(services_, [&](const Service& one) { return one.address == address; });
    std::erase_if(answers_, [&](const Answer& one) { return one.wish.source.address == address; });
    stop([&](const Job& job) { return job.wish.source.address == address; });
    tiles_.clear();
    emit loaded(QString::fromStdString(address));
}

} // namespace pongocad::ui
