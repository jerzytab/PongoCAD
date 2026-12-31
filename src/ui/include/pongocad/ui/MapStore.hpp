#pragma once

#include <pongocad/core/model/Document.hpp>
#include <pongocad/io/geo/PlacedMap.hpp>

#include <QObject>
#include <QString>
#include <QThreadPool>

#include <chrono>
#include <cstdint>
#include <expected>
#include <memory>
#include <vector>

namespace pongocad::ui {

/// What a file of a map looks like in a drawing depends on all of these.
struct MapSource {
    QString file{};
    std::string system{}; ///< told by the user; empty: the one the file says
    std::string to{};     ///< of the drawing; empty: the file lies as it is
    double metresPerUnit{1.0};
    io::geo::Area area{}; ///< in coordinates of the drawing

    MapSource() = default;
    MapSource(const core::model::Document& document, const core::model::MapLayer& layer);
    [[nodiscard]] bool operator==(const MapSource& other) const noexcept;
};

using MapPtr = std::shared_ptr<const io::geo::PlacedMap>;

/// Whether the program reads such a file, by its name.
[[nodiscard]] bool isMapFile(const QString& file);
/// For windows that ask for files.
[[nodiscard]] QString mapFilter();
/// All that belongs to a file of a map and is there; a shapefile is several files.
[[nodiscard]] QStringList mapFileParts(const QString& file);

/// The coordinate system that the file tells, as geodesy::describeSystem() takes it; empty when it does not.
[[nodiscard]] std::expected<std::string, QString> systemOfMap(const QString& file);
/// Only what lies in the area of the source. From any thread.
[[nodiscard]] std::expected<MapPtr, QString> readMap(const MapSource& source);

/// Files of maps, read in the background when they are first asked for. For the thread of the windows.
class MapStore final : public QObject {
    Q_OBJECT

public:
    struct Reading {
        MapPtr map{};      ///< null until it is read
        QString trouble{}; ///< why it cannot be
        [[nodiscard]] bool isDone() const noexcept { return map != nullptr || !trouble.isEmpty(); }
    };

    [[nodiscard]] static MapStore& instance();

    [[nodiscard]] Reading map(const MapSource& source);
    /// Until it is read, for printing.
    [[nodiscard]] Reading mapNow(const MapSource& source);
    /// Reads it again when it is next asked for, which loaded() makes happen.
    void forget(const QString& file);
    void waitForAll();

signals:
    void loaded(const QString& file);

private:
    struct Entry {
        MapSource source;
        Reading reading{};
        std::uint64_t number{0}; ///< tells answers of a forgotten reading
        std::chrono::steady_clock::time_point used{};
    };

    explicit MapStore(QObject* parent);
    void dropOld();

    std::vector<Entry> entries_{};
    std::uint64_t next_{0};
    QThreadPool pool_;
};

} // namespace pongocad::ui
