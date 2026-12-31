#include <pongocad/ui/MapObjectStore.hpp>

#include "Translated.hpp"

#include <pongocad/geodesy/CoordinateSystems.hpp>
#include <pongocad/io/geo/Gml.hpp>

#include <QCoreApplication>
#include <QNetworkReply>
#include <QThread>
#include <QTimer>

#include <algorithm>
#include <expected>
#include <iterator>
#include <memory>
#include <utility>

namespace pongocad::ui {

namespace {

namespace geo = core::geometry;
using ServiceState = MapServiceStore::State;

constexpr std::size_t kPage = 1000;
constexpr std::size_t kMost = 5000; ///< objects of a layer in one place
constexpr qint64 kLargestAnswer = 60'000'000;
constexpr int kRestMs = 300;

std::string_view viewOf(const QByteArray& bytes) {
    return {bytes.constData(), static_cast<std::size_t>(bytes.size())};
}

bool covers(const geo::BoundingBox& box, const geo::BoundingBox& part) noexcept {
    const auto room = box.inflated(1e-6 * (part.width() + part.height()));
    return room.min.x <= part.min.x && room.min.y <= part.min.y && room.max.x >= part.max.x && room.max.y >= part.max.y;
}

std::expected<MapPtr, QString> placed(const std::vector<QByteArray>& answers, const std::string& asked, const ServiceSource& source) {
    std::vector<std::string_view> views;
    std::ranges::transform(answers, std::back_inserter(views), viewOf);
    const auto northFirst = [](const std::string& system, bool byStandard, const geo::Vec2& first) { return geodesy::isNorthFirst(system, byStandard, first); };
    auto read = io::geo::readGml(io::geo::joinedAnswers(views, asked), {}, northFirst);
    if (!read) {
        return std::unexpected{tl(read.error().c_str())};
    }
    const auto way = geodesy::Conversion::fromFile(read->system.empty() ? asked : read->system, source.to, source.metresPerUnit);
    if (!way) {
        return std::unexpected{tl("There is no known way from the coordinate systems of the service to that of the drawing.")};
    }
    return std::make_shared<const io::geo::PlacedMap>(std::move(*read), [&](const geo::Vec2& p) { return (*way)(p); });
}

} // namespace

ObjectSource::ObjectSource(const core::model::Document& document, const core::model::MapLayer& layer) : service{document, layer}, area{document.mapContents().area} {}

bool ObjectSource::operator==(const ObjectSource& other) const noexcept {
    return service == other.service && area.has_value() == other.area.has_value()
        && (!area || (area->min.distanceTo(other.area->min) <= 0.0 && area->max.distanceTo(other.area->max) <= 0.0));
}

MapObjectStore::MapObjectStore(QObject* parent) : QObject{parent}, rest_{new QTimer{this}} {
    pool_.setMaxThreadCount(2);
    rest_->setSingleShot(true);
    rest_->setInterval(kRestMs);
    connect(rest_, &QTimer::timeout, this, &MapObjectStore::startWishes);
}

MapObjectStore& MapObjectStore::instance() {
    static QPointer<MapObjectStore> store;
    if (!store) {
        store = new MapObjectStore{QCoreApplication::instance()};
    }
    return *store;
}

bool MapObjectStore::isEnough(const Answer& answer, const Wish& wish) noexcept {
    if (!(answer.wish.source == wish.source) || !covers(answer.covered, wish.seen)) {
        return false;
    }
    constexpr double kNear = 0.9; // of a place with too many objects a smaller part may be whole
    return !answer.reading.isPart || (wish.seen.width() >= kNear * answer.wish.seen.width() && wish.seen.height() >= kNear * answer.wish.seen.height());
}

MapObjectStore::Answer* MapObjectStore::answerTo(const Wish& wish) {
    // The newest: a whole one may have come after a part.
    Answer* best = nullptr;
    for (auto& answer : answers_) {
        if (isEnough(answer, wish) && (best == nullptr || (best->reading.isPart && !answer.reading.isPart))) {
            best = &answer;
        }
    }
    return best;
}

MapObjectStore::Reading MapObjectStore::show(const ObjectSource& source, const geo::BoundingBox& seen) {
    if (!seen.isValid() || seen.width() <= 0.0 || seen.height() <= 0.0 || (source.area && !source.area->intersects(seen))) {
        return {};
    }
    const auto state = MapServiceStore::instance().state(source.service);
    if (state.kind != ServiceState::Kind::Ready) {
        return {.trouble = state.trouble, .isLoading = state.kind == ServiceState::Kind::Loading};
    }
    const Wish wish{source, seen};
    if (auto* answer = answerTo(wish)) {
        answer->used = ++clock_;
        return answer->reading;
    }
    const auto isSame = [&](const Wish& one) { return one.source == source && covers(one.seen, seen) && covers(seen, one.seen); };
    const bool known = std::ranges::any_of(wishes_, isSame);
    if (!collecting_) { // all that is asked for until the next event is of one drawing of the view
        collecting_ = true;
        wishes_.clear();
        QMetaObject::invokeMethod(this, [this] { collecting_ = false; }, Qt::QueuedConnection);
    }
    wishes_.push_back(wish);
    if (!known || !rest_->isActive()) {
        rest_->start();
    }
    auto out = at(source, seen);
    out.isLoading = true;
    return out;
}

MapObjectStore::Reading MapObjectStore::at(const ObjectSource& source, const geo::BoundingBox& place) const {
    const Answer* best = nullptr;
    const auto rank = [&](const Answer& answer) { return std::pair{covers(answer.covered, place), answer.used}; };
    for (const auto& answer : answers_) {
        if (answer.wish.source == source && answer.reading.map && answer.covered.intersects(place) && (best == nullptr || rank(answer) > rank(*best))) {
            best = &answer;
        }
    }
    return best != nullptr ? best->reading : Reading{};
}

MapObjectStore::Reading MapObjectStore::last(const ObjectSource& source) const {
    const Answer* newest = nullptr;
    for (const auto& answer : answers_) {
        if (answer.wish.source == source && (newest == nullptr || answer.used > newest->used)) {
            newest = &answer;
        }
    }
    auto out = newest != nullptr ? newest->reading : Reading{};
    out.isLoading = std::ranges::any_of(jobs_, [&](const Job& job) { return job.wish.source == source; });
    return out;
}

void MapObjectStore::startWishes() {
    stop([this](const Job& job) {
        return !job.forPrinting && std::ranges::none_of(wishes_, [&](const Wish& wish) { return job.wish.source == wish.source && covers(job.covered, wish.seen); });
    });
    for (const auto& wish : std::exchange(wishes_, {})) {
        const bool coming = std::ranges::any_of(jobs_, [&](const Job& job) { return job.wish.source == wish.source && covers(job.covered, wish.seen); });
        if (!coming && answerTo(wish) == nullptr) {
            start(wish, false);
        }
    }
}

void MapObjectStore::start(const Wish& wish, bool forPrinting) {
    const auto service = MapServiceStore::instance().state(wish.source.service).service;
    const auto* layer = service ? service->find(wish.source.service.layer) : nullptr;
    if (layer == nullptr) {
        return;
    }
    Job job{.number = ++clock_, .wish = wish, .forPrinting = forPrinting};
    constexpr double kRoom = 0.2; // so that a small move needs nothing new
    job.covered = wish.seen.inflated(forPrinting ? 0.0 : kRoom * std::min(wish.seen.width(), wish.seen.height()));
    auto place = job.covered;
    if (const auto& area = wish.source.area) {
        place = {{std::max(place.min.x, area->min.x), std::max(place.min.y, area->min.y)}, {std::min(place.max.x, area->max.x), std::min(place.max.y, area->max.y)}};
    }
    geo::BoundingBox box;
    for (const auto& system : layer->systems) { // that of the data is the first
        const auto way = geodesy::Conversion::fromFile(system, wish.source.service.to, wish.source.service.metresPerUnit);
        if (way) {
            box = neededOfMap(place, *way);
            job.system = system;
            break;
        }
    }
    if (!box.isValid()) {
        const auto trouble = job.system.empty() ? tl("There is no known way from the coordinate systems of the service to that of the drawing.") : QString{};
        QMetaObject::invokeMethod(this, [this, wish, covered = job.covered, trouble] { answered(wish, covered, {.trouble = trouble}); }, Qt::QueuedConnection);
        return;
    }
    job.pages = service->pages;
    job.page = service->pages ? kPage : kMost;
    job.page = service->mostObjects > 0 ? std::min(job.page, service->mostObjects) : job.page;
    job.address = [service, name = layer->name, system = job.system, box](std::size_t skipped, std::size_t count) {
        return QString::fromStdString(io::geo::addressOfObjects(*service, *service->find(name), system, geodesy::hasNorthFirst, box, skipped, count));
    };
    auto& added = jobs_.emplace_back(std::move(job));
    askNext(added, 0, added.page);
}

void MapObjectStore::askNext(Job& job, std::size_t skipped, std::size_t count) {
    job.reply = MapServiceStore::instance().fetch(job.address(skipped, count), kLargestAnswer, this,
                                                  [this, number = job.number](std::expected<QByteArray, QString> body) { came(number, std::move(body)); });
}

void MapObjectStore::came(std::uint64_t number, std::expected<QByteArray, QString> body) {
    const auto job = std::ranges::find(jobs_, number, &Job::number);
    if (job == jobs_.end()) {
        return; // it was stopped
    }
    const auto count = body ? io::geo::objectsIn(viewOf(*body)) : std::nullopt;
    if (!count) {
        const auto told = body ? QString::fromStdString(io::geo::troubleToldBy(viewOf(*body))) : body.error();
        const auto wish = job->wish;
        const auto covered = job->covered;
        jobs_.erase(job);
        answered(wish, covered, {.trouble = told.isEmpty() ? tl("The server has not sent objects of a map.") : told});
        return;
    }
    const auto readAll = [&](bool isPart) {
        auto done = std::move(*job);
        jobs_.erase(job);
        read(std::move(done), isPart);
    };
    if (std::exchange(job->counting, false)) {
        if (*count > 0) { // the rest would not fit either, so it is not asked for
            readAll(true);
        } else {
            askNext(*job, job->page, job->page);
        }
        return;
    }
    job->answers.push_back(std::move(*body));
    const auto here = job->answers.size() * job->page;
    if (*count < job->page) {
        readAll(false);
    } else if (!job->pages || here >= kMost) {
        readAll(true);
    } else if (job->answers.size() == 1) {
        job->counting = true;
        askNext(*job, kMost, 1);
    } else {
        askNext(*job, here, job->page);
    }
}

void MapObjectStore::read(Job job, bool isPart) {
    auto kept = std::make_shared<Job>(std::move(job));
    jobs_.push_back({.number = kept->number, .wish = kept->wish, .covered = kept->covered, .forPrinting = kept->forPrinting}); // it is still coming
    pool_.start([this, kept, isPart] {
        QMetaObject::invokeMethod(this, [this, kept, isPart, made = placed(kept->answers, kept->system, kept->wish.source.service)] {
            if (std::erase_if(jobs_, [&](const Job& one) { return one.number == kept->number; }) > 0) {
                answered(kept->wish, kept->covered, made ? Reading{.map = *made, .isPart = isPart} : Reading{.trouble = made.error()});
            }
        }, Qt::QueuedConnection);
    });
}

void MapObjectStore::answered(const Wish& wish, const geo::BoundingBox& covered, Reading reading) {
    std::erase_if(answers_, [&](const Answer& answer) {
        return answer.wish.source == wish.source && (!answer.reading.map || (covers(covered, answer.covered) && (!reading.isPart || answer.reading.isPart) && reading.map));
    });
    answers_.push_back({wish, covered, std::move(reading), ++clock_});
    dropOld();
    emit loaded(QString::fromStdString(wish.source.service.address));
}

void MapObjectStore::dropOld() {
    constexpr std::size_t kKept = 40; // more than places seen at once on a sheet
    while (answers_.size() > kKept) {
        answers_.erase(std::ranges::min_element(answers_, {}, &Answer::used));
    }
}

void MapObjectStore::stop(const std::function<bool(const Job& job)>& which) {
    std::vector<QPointer<QNetworkReply>> replies;
    std::erase_if(jobs_, [&](const Job& job) {
        const bool gone = which(job);
        if (gone) {
            replies.push_back(job.reply);
        }
        return gone;
    });
    for (const auto& reply : replies) { // it ends at once, and the job must be gone by then
        if (reply) {
            reply->abort();
        }
    }
}

MapPtr MapObjectStore::showNow(const ObjectSource& source, const geo::BoundingBox& seen) {
    if (QThread::currentThread() != thread() || !seen.isValid() || (source.area && !source.area->intersects(seen))) {
        return nullptr;
    }
    auto& services = MapServiceStore::instance();
    const auto missed = [&](const QString& why) { services.addPrintTrouble(QStringLiteral("%1: %2").arg(QString::fromStdString(source.service.layer), why)); };
    if (const auto trouble = services.troubleNow(source.service); !trouble.isEmpty()) {
        missed(trouble);
        return nullptr;
    }
    const Wish wish{source, seen};
    std::erase_if(answers_, [&](const Answer& answer) { return answer.wish.source == source && !answer.reading.trouble.isEmpty(); }); // it may work now
    if (answerTo(wish) == nullptr) {
        start(wish, true);
    }
    if (!MapServiceStore::waitFor([&] { return answerTo(wish) != nullptr; })) {
        stop([](const Job& job) { return job.forPrinting; });
        missed(tl("The server takes too long to answer."));
        return nullptr;
    }
    auto* answer = answerTo(wish);
    answer->used = ++clock_;
    if (!answer->reading.trouble.isEmpty()) {
        missed(answer->reading.trouble);
    } else if (answer->reading.isPart) {
        missed(tl("There are too many objects in this place, so only some of them are shown."));
    }
    return answer->reading.map;
}

void MapObjectStore::forget(const std::string& address) {
    std::erase_if(answers_, [&](const Answer& one) { return one.wish.source.service.address == address; });
    stop([&](const Job& job) { return job.wish.source.service.address == address; });
    emit loaded(QString::fromStdString(address));
}

MapPtr objectsAt(const core::model::Document& document, const core::model::MapLayer& layer, const geo::BoundingBox& place) {
    if (!layer.visible || !layer.hasObjects()) {
        return nullptr;
    }
    return layer.isFile() ? MapStore::instance().map({document, layer}).map : MapObjectStore::instance().at({document, layer}, place).map;
}

} // namespace pongocad::ui
