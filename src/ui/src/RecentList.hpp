#pragma once

#include <microcad/ui/CadIcons.hpp>

#include <QAbstractButton>
#include <QString>

#include <functional>
#include <vector>

class QMenu;
class QVBoxLayout;

namespace microcad::ui {

struct RecentDrawing {
    QString path;
    bool pinned{false};
};

/// What lists of recent drawings show and do.
struct RecentDrawings {
    std::function<std::vector<RecentDrawing>()> items; ///< pinned ones first, then from the latest
    std::function<void(const QString& path)> open;
    std::function<void(const QString& path)> unpin;
    std::function<void(QMenu&, const QString& path)> fillMenu; ///< of the three dots
};

/// A drawing with a pin, when it is pinned, and three dots that open its menu.
/// A click on a drawing whose file is gone opens the menu too.
class RecentRow final : public QAbstractButton {
    Q_OBJECT

public:
    /// With no `details` it is a row of small icons.
    RecentRow(const RecentDrawing& drawing, const QString& details, const RecentDrawings& source, QWidget* parent);

    [[nodiscard]] QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    void showMenu();

    QString path_;
    QString details_;
    RecentDrawings source_;
    bool exists_;
    int iconSide_;
    QWidget* dots_{nullptr};
    QWidget* pin_{nullptr};
};

/// The recent drawings in the application menu, as in AutoCAD: in a chosen
/// order, with small or large icons. Both choices are remembered.
class RecentList final : public QWidget {
    Q_OBJECT

public:
    enum class Order { AsListed, ByName, ByDate, BySize, ByType };

    explicit RecentList(RecentDrawings source, QWidget* parent = nullptr);

    void fill();
    [[nodiscard]] static std::vector<RecentDrawing> ordered(std::vector<RecentDrawing> drawings, Order order);

private:
    [[nodiscard]] QWidget* choices();

    RecentDrawings source_;
    Order order_{Order::AsListed};
    bool large_{false};
    QVBoxLayout* rows_{nullptr};
    std::vector<QWidget*> shown_{};
};

/// The icon of a drawing, by the ending of its name.
[[nodiscard]] CadIconId drawingIcon(const QString& path);

} // namespace microcad::ui
