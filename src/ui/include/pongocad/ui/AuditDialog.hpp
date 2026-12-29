#pragma once

#include <pongocad/core/commands/Audit.hpp>

#include <QDialog>

#include <cstdint>
#include <functional>
#include <span>
#include <utility>
#include <vector>

class QDoubleSpinBox;
class QLabel;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

namespace pongocad::ui {

/// AUDIT: the faults of the drawing, to be looked at and repaired. Stays open
/// beside the drawing, which may change or be another one in the meantime.
class AuditDialog final : public QDialog {
    Q_OBJECT

public:
    using Problem = core::commands::Problem;
    using Fault = core::commands::Fault;

    /// The drawing that is open now; every one of them may be called without any.
    struct Drawing {
        std::function<std::vector<Problem>(double gap)> find;
        std::function<void(const Problem&)> show;
        std::function<void(double gap, std::span<const Problem> chosen, std::span<const Fault> whole)> repair;
        std::function<double()> usualGap;
        std::function<QString(double)> length;        ///< as the drawing writes it
        std::function<QString(const Problem&)> layer; ///< of its first object
        std::function<QString(core::model::SpaceId)> nameOfSpace;
        std::function<QString()> missingFiles; ///< empty when there are all
        /// Which one it is and its revision.
        std::function<std::pair<int, std::uint64_t>()> state;
    };

    explicit AuditDialog(Drawing drawing, QWidget* parent = nullptr);

    /// Looks again, as the drawing may be another one.
    void refresh();

protected:
    void changeEvent(QEvent* event) override;

private:
    void fill();
    void addKind(Fault fault);
    [[nodiscard]] const Problem* problemOf(const QTreeWidgetItem* row) const;
    void repairSelected();
    void repairAll();
    void repair(std::span<const Problem> chosen, std::span<const Fault> whole);
    void updateButtons();

    Drawing drawing_;
    std::vector<Problem> problems_{};
    std::pair<int, std::uint64_t> seen_{-1, 0};
    bool filling_{false};
    QDoubleSpinBox* gap_{nullptr};
    QTreeWidget* list_{nullptr};
    QLabel* summary_{nullptr};
    QPushButton* repair_{nullptr};
    QPushButton* repairAll_{nullptr};
};

} // namespace pongocad::ui
