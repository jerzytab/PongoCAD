#pragma once

#include <pongocad/core/commands/Compare.hpp>

#include <pongocad/ui/PastChange.hpp>

#include <QObject>
#include <QString>
#include <QStringList>
#include <Qt>

#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <vector>

class QTreeWidget;

namespace pongocad::ui {

/// Two drawings that were compared, as a list for the user.
struct Differences {
    const core::model::Document& here;
    const core::commands::Comparison& comparison;
    bool otherIsNewer{true}; ///< decides what is added and what removed
    bool canTakeOver{true};  ///< objects on locked layers are marked
    std::function<QString(double)> length; ///< as the drawing writes it
    std::function<QString(core::model::SpaceId)> nameOfSpace;
};

/// In a row of a change: its index in Comparison::changes.
constexpr int kChangeRole = Qt::UserRole;
/// In a heading: core::commands::Difference.
constexpr int kDifferenceRole = Qt::UserRole + 1;

/// What it is, and a little of what it says.
[[nodiscard]] QString nameOfObject(const core::model::Entity& entity);
void setUpDifferences(QTreeWidget& list);
void fillDifferences(QTreeWidget& list, const Differences& differences);
/// `here` is the drawing that was compared.
[[nodiscard]] ComparedLook lookOf(
    const core::model::Document& here, const core::commands::Comparison& comparison, std::span<const core::commands::Change> changes, bool otherIsNewer
);
/// What is only named: layers, blocks and layouts.
[[nodiscard]] QStringList otherDifferences(const core::commands::Comparison& comparison);

/// The list of what has changed between a drawing and a later one. The chosen
/// changes are shown over the drawing.
class PastDifferences final : public QObject {
public:
    struct Actions {
        std::function<void(PastChange)> show;
        std::function<void()> hide;
    };

    PastDifferences(QTreeWidget& list, Actions actions);

    /// What was chosen stays so if it is there still.
    void fill(std::shared_ptr<const core::model::Document> before, core::commands::Comparison comparison);
    void clear();
    /// The drawing does not show them any more.
    void forget();
    /// Neither chosen nor shown.
    void drop();

private:
    [[nodiscard]] std::vector<core::commands::Change> chosen() const;
    void choiceChanged();
    void show();
    void hide();

    QTreeWidget& list_;
    Actions actions_;
    std::shared_ptr<const core::model::Document> before_{};
    core::commands::Comparison comparison_{};
    bool shown_{false};
    bool pressed_{false}; ///< the click that ends now has shown it already
};

} // namespace pongocad::ui
