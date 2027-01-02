#pragma once

#include <pongocad/core/commands/Repeats.hpp>

#include <QDialog>
#include <QPixmap>

#include <cstdint>
#include <functional>
#include <span>
#include <utility>
#include <vector>

class QLabel;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

namespace pongocad::ui {

/// REPEATS: shapes drawn many times, to be turned into blocks. Stays open beside the drawing, which may change or be
/// another one in the meantime.
class RepeatsDialog final : public QDialog {
    Q_OBJECT

public:
    using Repeat = core::commands::Repeat;
    using NamedRepeat = core::commands::NamedRepeat;

    /// The drawing that is open now.
    struct Drawing {
        std::function<std::vector<Repeat>()> find;
        std::function<void(const Repeat&)> show;
        std::function<QPixmap(const Repeat&, const QSize&)> picture;
        std::function<bool(const QString&)> isNameFree;
        std::function<QString(std::span<const NamedRepeat>)> replace; ///< what is wrong, or nothing
        /// Which one it is and its revision.
        std::function<std::pair<int, std::uint64_t>()> state;
    };

    explicit RepeatsDialog(Drawing drawing, QWidget* parent = nullptr);

    /// Looks again, as the drawing may be another one.
    void refresh();

protected:
    void changeEvent(QEvent* event) override;

private:
    void fill();
    void replaceTicked();
    void updateSummary();

    Drawing drawing_;
    std::vector<Repeat> repeats_{};
    std::pair<int, std::uint64_t> seen_{-1, 0};
    bool filling_{false};
    QTreeWidget* list_{nullptr};
    QLabel* summary_{nullptr};
    QPushButton* replace_{nullptr};
};

} // namespace pongocad::ui
