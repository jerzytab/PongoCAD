#pragma once

#include "FileDifference.hpp"

#include <pongocad/ui/PastChange.hpp>

#include <QWidget>

#include <memory>
#include <vector>

namespace pongocad::ui {

class DrawingView;

/// Two drawings beside each other, the one before on the left, seen from the same place: what moves one of them moves
/// the other. What has changed is in colours over the rest, which is paler.
class DrawingSides final : public QWidget {
public:
    explicit DrawingSides(QWidget* parent = nullptr);
    void clear();
    /// `anew`: of another file, so the whole drawing is shown; else the view stays.
    void fill(std::shared_ptr<const DrawingDifference> difference, bool anew);
    /// Only the chosen changes are in colours, and both sides go to them.
    void showChange(const PastChange& change);
    void showAllChanges();

private:
    void showWhole();
    /// The other side goes after this one.
    void follow(const DrawingView& moved);

    std::shared_ptr<const DrawingDifference> difference_{};
    DrawingView* before_;
    DrawingView* now_;
    core::model::SpaceId space_{};
    bool whole_{true}; ///< nobody has moved it yet, so all is shown in whatever size
};

} // namespace pongocad::ui
