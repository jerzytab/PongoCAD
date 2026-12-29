#pragma once

#include <pongocad/ui/CadIcons.hpp>

#include <QColor>
#include <QDialog>
#include <QString>
#include <QStringList>

#include <functional>
#include <vector>

class QLineEdit;
class QListWidget;

namespace pongocad::ui {

/// Something that can be found and started.
struct SearchItem {
    CadIconId icon{};
    QColor color{};      ///< shown in place of the icon, when valid
    QString title;
    QString about;
    QStringList names{}; ///< other ones it is found by
    QString keys{};
    std::function<void()> run;
};

/// The places in `items` of those that fit, the best first: by the title or a
/// name, then by a part of them, then by the description.
[[nodiscard]] std::vector<std::size_t> foundItems(const std::vector<SearchItem>& items, const QString& typed);

/// SEARCH: one field for everything in the program, over the middle of it.
class SearchWindow final : public QDialog {
    Q_OBJECT

public:
    /// The first `recent` items are listed before anything is typed.
    SearchWindow(std::vector<SearchItem> items, std::size_t recent, QWidget* parent);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void showFound(const QString& typed);
    void runCurrent();

    std::vector<SearchItem> items_;
    std::size_t recent_;
    QLineEdit* field_{nullptr};
    QListWidget* list_{nullptr};
};

} // namespace pongocad::ui
