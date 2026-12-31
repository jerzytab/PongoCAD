#pragma once

#include <pongocad/core/model/Document.hpp>
#include <pongocad/io/geo/MapService.hpp>

#include <QCache>
#include <QImage>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QThreadPool>

#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <vector>

class QNetworkAccessManager;
class QNetworkReply;
class QTimer;

namespace pongocad::ui {

/// What the pictures of a service look like in a drawing depends on all of these.
struct ServiceSource {
    core::model::MapLayer::Source kind{core::model::MapLayer::Source::Wms};
    std::string address{};
    std::string layer{};
    std::string style{};
    std::string to{}; ///< the system of the drawing
    double metresPerUnit{1.0};

    ServiceSource() = default;
    ServiceSource(const core::model::Document& document, const core::model::MapLayer& layer);
    [[nodiscard]] bool operator==(const ServiceSource& other) const noexcept;
};

/// A piece of a map, upright in the drawing.
struct ServicePicture {
    QImage image{};
    core::geometry::BoundingBox box{};
    bool opaque{false};
};

/// Pictures of maps from the internet (ADR 0153). Nothing is connected to but the servers that the user has allowed. Sends no
/// cookies, no sign-in and nothing about the user. For the thread of the windows.
class MapServiceStore final : public QObject {
    Q_OBJECT

public:
    using PicturePtr = std::shared_ptr<const ServicePicture>;
    using ServicePtr = std::shared_ptr<const io::geo::MapService>;
    using Described = std::function<void(std::expected<ServicePtr, QString> service)>;

    struct State {
        enum class Kind { NotAllowed, Loading, Ready, Trouble };
        Kind kind{Kind::Loading};
        QString trouble{};
        ServicePtr service{}; ///< once it has told about itself
    };

    [[nodiscard]] static MapServiceStore& instance();

    /// Empty when the address can be used; else why not.
    [[nodiscard]] static QString troubleOf(const QString& address);
    /// "mapy.geoportal.gov.pl", as permissions are given.
    [[nodiscard]] static QString serverOf(const QString& address);
    [[nodiscard]] static bool isAllowed(const QString& address);
    void allow(const QString& address);

    /// Asks an address that the user has typed what it has; the kind is found out. `done` is called once, later.
    void describe(const QString& address, QObject* context, Described done);

    [[nodiscard]] State state(const ServiceSource& source);
    /// The best there is for this part of the drawing, or null. A better one is asked for once the view rests, and loaded()
    /// says when it is here.
    [[nodiscard]] PicturePtr picture(const ServiceSource& source, const core::geometry::BoundingBox& seen, double pixelsPerUnit);
    /// Until it is here, for printing. What did not come is told by takePrintTroubles().
    [[nodiscard]] PicturePtr pictureNow(const ServiceSource& source, const core::geometry::BoundingBox& seen, double pixelsPerUnit);
    [[nodiscard]] QStringList takePrintTroubles();
    /// Asks the server again when it is next needed.
    void forget(const std::string& address);

signals:
    void loaded(const QString& address);

private:
    using Body = std::expected<QByteArray, QString>;

    struct Wish {
        ServiceSource source{};
        core::geometry::BoundingBox seen{};
        double pixelsPerUnit{0.0};
    };
    struct Service {
        std::string address{};
        core::model::MapLayer::Source kind{core::model::MapLayer::Source::Wms};
        ServicePtr service{};
        QString trouble{};
    };
    struct Answer {
        Wish wish{};
        PicturePtr picture{}; ///< null when the map has nothing there, or with a trouble
        QString trouble{};
        std::uint64_t used{0};
    };
    struct Job {
        std::uint64_t number{0};
        Wish wish{};
        bool forPrinting{false};
        std::vector<QPointer<QNetworkReply>> replies{};
        std::vector<Body> bodies{};
        std::size_t missing{0};
        std::function<std::expected<PicturePtr, QString>(const std::vector<Body>&)> make{};
    };

    explicit MapServiceStore(QObject* parent);
    [[nodiscard]] static bool isEnough(const Wish& has, const Wish& wish) noexcept;
    /// null: it is being asked, or cannot be; see state().
    [[nodiscard]] Service& serviceOf(const ServiceSource& source);
    void ask(const QString& address, core::model::MapLayer::Source kind, QObject* context, Described done);
    /// `done` is called later, never from within.
    QNetworkReply* fetch(const QString& address, qint64 most, QObject* context, std::function<void(Body body)> done);
    [[nodiscard]] Answer* answerTo(const Wish& wish);
    void start(const Wish& wish, bool forPrinting);
    void pieceCame(std::uint64_t number, std::size_t piece, Body body);
    void answered(const Wish& wish, std::expected<PicturePtr, QString> made);
    void stop(const std::function<bool(const Job& job)>& which);
    void startWishes();
    void dropOld();

    QNetworkAccessManager* network_{nullptr};
    QTimer* rest_{nullptr};
    QThreadPool pool_;
    QCache<QString, QByteArray> pieces_;
    std::vector<Service> services_{};
    std::vector<Wish> wishes_{}; ///< of the last drawing of the view
    bool collecting_{false};
    std::vector<Job> jobs_{};
    std::vector<Answer> answers_{};
    QStringList printTroubles_{};
    std::uint64_t clock_{0};
};

} // namespace pongocad::ui
