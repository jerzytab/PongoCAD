#pragma once

#include <pongocad/core/model/Document.hpp>
#include <pongocad/ui/GitChanges.hpp>

#include <QString>
#include <QThreadPool>
#include <QWidget>

#include <atomic>
#include <functional>
#include <optional>

class QLabel;
class QStackedWidget;
class QToolButton;
class QTreeWidget;

namespace pongocad::ui {

class DrawingSides;
class LinesSides;
class PastDifferences;
struct DrawingDifference;
struct LinesDifference;

/// A tab with a file as it was in the last commit beside what it is now. Only to be looked at.
class DifferencePage final : public QWidget {
    Q_OBJECT

public:
    struct Actions {
        /// The drawing as it is in the program; none when it is not open. The paths are whole.
        std::function<std::optional<core::model::Document>(const QString& path)> document;
        std::function<std::optional<QString>(const QString& path)> text; ///< the same for a script
        std::function<void(const QString& path)> open;
    };

    explicit DifferencePage(Actions actions, QWidget* parent = nullptr);
    ~DifferencePage() override;

    /// `since`: the commit from before a merge, in place of the last one.
    void showFile(const QString& root, const ChangedFile& file, const QString& since = {});
    /// The file may have changed.
    void refresh();
    /// Before something changes that reading a drawing uses.
    void waitUntilRead();
    [[nodiscard]] QString path() const; ///< whole; empty before the first file
    [[nodiscard]] QString name() const; ///< without folders

private:
    [[nodiscard]] QWidget* createTop();
    [[nodiscard]] QWidget* createDrawing();
    void read();
    template <typename Difference>
    void showWhenRead(int asked, Difference difference);
    void showDrawing(DrawingDifference difference);
    void showLines(const LinesDifference& difference);
    void showSummary(const QString& text, bool canStep);
    void step(int by);

    Actions actions_;
    QString root_{};
    ChangedFile file_{};
    QString since_{};
    QLabel* before_{nullptr};
    bool anew_{true}; ///< not shown yet
    int at_{-1};      ///< the change of a text last gone to
    std::atomic<int> asked_{0};
    QLabel* title_{nullptr};
    QLabel* summary_{nullptr};
    QToolButton* previous_{nullptr};
    QToolButton* next_{nullptr};
    QToolButton* open_{nullptr};
    QStackedWidget* views_{nullptr};
    LinesSides* lines_{nullptr};
    QWidget* drawing_{nullptr};
    DrawingSides* sides_{nullptr};
    QTreeWidget* list_{nullptr};
    PastDifferences* changes_{nullptr};
    QThreadPool pool_; ///< the last one: its work uses the others
};

} // namespace pongocad::ui
