#pragma once

#include <pongocad/ui/MapServiceStore.hpp>
#include <pongocad/ui/MapStore.hpp>

#include <QByteArray>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QThreadPool>

#include <cstdint>
#include <functional>
#include <vector>

class QNetworkReply;
class QTimer;

namespace pongocad::ui {

/// What the objects of a service look like in a drawing depends on all of these.
struct ObjectSource {
    ServiceSource service{};
    io::geo::Area area{}; ///< the project area

    ObjectSource() = default;
    ObjectSource(const core::model::Document& document, const core::model::MapLayer& layer);
    [[nodiscard]] bool operator==(const ObjectSource& other) const noexcept;
};

/// Objects of maps from the internet (WFS, ADR 0154): those of the places that are looked at. For the thread of the windows.
class MapObjectStore final : public QObject {
    Q_OBJECT

public:
    struct Reading {
        MapPtr map{};          ///< null until something is here
        QString trouble{};     ///< why it is not
        bool isLoading{false};
        bool isPart{false};    ///< there are too many in this place, and only some are here
    };

    [[nodiscard]] static MapObjectStore& instance();

    /// For a part of the drawing that is seen: the best there is. What is missing is asked for once the view rests.
    [[nodiscard]] Reading show(const ObjectSource& source, const core::geometry::BoundingBox& seen);
    /// Until they are here, for printing. Troubles go to MapServiceStore::takePrintTroubles().
    [[nodiscard]] MapPtr showNow(const ObjectSource& source, const core::geometry::BoundingBox& seen);
    /// Only of what is here already.
    [[nodiscard]] Reading at(const ObjectSource& source, const core::geometry::BoundingBox& place) const;
    /// As it was last shown.
    [[nodiscard]] Reading last(const ObjectSource& source) const;
    void forget(const std::string& address);

signals:
    void loaded(const QString& address);

private:
    struct Wish {
        ObjectSource source{};
        core::geometry::BoundingBox seen{};
    };
    struct Answer {
        Wish wish{};
        core::geometry::BoundingBox covered{}; ///< somewhat more than was seen
        Reading reading{};
        std::uint64_t used{0};
    };
    struct Job {
        std::uint64_t number{0};
        Wish wish{};
        core::geometry::BoundingBox covered{};
        bool forPrinting{false};
        std::function<QString(std::size_t skipped, std::size_t count)> address{};
        std::string system{}; ///< of the answers
        std::size_t page{0};  ///< objects in an answer
        bool pages{false};
        bool counting{false}; ///< the answer that comes only tells whether there are too many
        std::vector<QByteArray> answers{};
        QPointer<QNetworkReply> reply{};
    };

    explicit MapObjectStore(QObject* parent);
    [[nodiscard]] static bool isEnough(const Answer& answer, const Wish& wish) noexcept;
    [[nodiscard]] Answer* answerTo(const Wish& wish);
    void startWishes();
    void start(const Wish& wish, bool forPrinting);
    void askNext(Job& job, std::size_t skipped, std::size_t count);
    void came(std::uint64_t number, std::expected<QByteArray, QString> body);
    void read(Job job, bool isPart);
    void answered(const Wish& wish, const core::geometry::BoundingBox& covered, Reading reading);
    void stop(const std::function<bool(const Job& job)>& which);
    void dropOld();

    QTimer* rest_{nullptr};
    QThreadPool pool_;
    std::vector<Wish> wishes_{}; ///< of the last drawing of the view
    bool collecting_{false};
    std::vector<Job> jobs_{};
    std::vector<Answer> answers_{};
    std::uint64_t clock_{0};
};

/// Objects of a layer near a place, whether it is a file or a service; none of a hidden one or of pictures.
[[nodiscard]] MapPtr objectsAt(const core::model::Document& document, const core::model::MapLayer& layer, const core::geometry::BoundingBox& place);

} // namespace pongocad::ui
