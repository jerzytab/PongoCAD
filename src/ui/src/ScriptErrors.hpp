#pragma once

#include <QString>
#include <QWidget>

#include <functional>
#include <vector>

class QLabel;
class QTreeWidget;

namespace pongocad::ui {

struct ScriptError {
    int script{0}; ///< its tab in the editor
    QString name{};
    QString path{};
    int line{0}; ///< 0 when it is not known
    QString text{};

    bool operator==(const ScriptError&) const = default;
};

/// The list under the scripts of what is wrong in those that are open.
class ScriptErrors final : public QWidget {
    Q_OBJECT

public:
    struct Actions {
        std::function<void(const ScriptError& error)> go;
        std::function<void()> close;
    };
    explicit ScriptErrors(Actions actions, QWidget* parent = nullptr);
    /// False when they are the same as before.
    bool setErrors(std::vector<ScriptError> errors);
    [[nodiscard]] std::size_t count() const noexcept { return errors_.size(); }

private:
    Actions actions_;
    std::vector<ScriptError> errors_{};
    QTreeWidget* list_{nullptr};
    QLabel* none_{nullptr};
};

} // namespace pongocad::ui
