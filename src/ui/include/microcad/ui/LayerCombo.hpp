#pragma once

#include <microcad/core/model/Document.hpp>

#include <QComboBox>
#include <optional>
#include <vector>

namespace microcad::ui {

/// The list of layers in the toolbar. In the open list the bulb, the sun and
/// the padlock of any layer can be clicked, as many as needed; the changes are
/// given out together when the list closes.
class LayerCombo final : public QComboBox {
    Q_OBJECT

public:
    enum class Cell { On, Freeze, Lock, Color };

    explicit LayerCombo(QWidget* parent = nullptr);

    /// Fills the list from the drawing; changes not given out are dropped.
    void setLayers(std::vector<core::model::Layer> layers, core::model::LayerId active);
    [[nodiscard]] const std::vector<core::model::Layer>& layers() const noexcept { return layers_; }
    /// The layers with the clicked changes, once; nullopt without any.
    [[nodiscard]] std::optional<std::vector<core::model::Layer>> takeChanges();
    /// Where a cell of the open list is, on its viewport.
    [[nodiscard]] QRect cellRect(int row, Cell cell) const;
    void showPopup() override;

signals:
    /// The list was closed after clicking; take them with takeChanges().
    void changesReady();
    void colorRequested(qulonglong layerId);
    void messageRequested(const QString& text);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    struct Hit {
        int row;
        Cell cell;
        friend bool operator==(const Hit&, const Hit&) = default;
    };
    [[nodiscard]] std::optional<Hit> hitAt(const QPoint& position) const;
    void click(const Hit& hit);
    void refreshIcon(int row);

    std::vector<core::model::Layer> layers_{};
    core::model::LayerId active_{};
    std::vector<core::model::Layer> given_{}; ///< as the drawing has them
    std::optional<Hit> pressed_{};
};

} // namespace microcad::ui
