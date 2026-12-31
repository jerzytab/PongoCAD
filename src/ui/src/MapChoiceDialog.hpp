#pragma once

#include <QDialog>
#include <QStringList>

#include <cstddef>
#include <vector>

class QListWidget;

namespace pongocad::ui {

/// Which layers of a file with many of them go under the drawing.
class MapChoiceDialog final : public QDialog {
    Q_OBJECT

public:
    MapChoiceDialog(const QString& file, const QStringList& layers, QWidget* parent = nullptr);

    [[nodiscard]] std::vector<std::size_t> chosen() const;

private:
    void checkAll(Qt::CheckState state);

    QListWidget* list_{nullptr};
};

} // namespace pongocad::ui
