#pragma once

#include "RecentList.hpp"

#include <microcad/ui/CadIcons.hpp>

#include <QDialog>
#include <QString>

#include <functional>
#include <vector>

class QAbstractButton;
class QLineEdit;
class QScrollArea;
class QTimer;

namespace microcad::ui {

/// The menu under the logo, as in AutoCAD: what can be done with files on the
/// left, and beside it the options of the row under the cursor.
class ApplicationMenu final : public QDialog {
    Q_OBJECT

public:
    struct Option {
        CadIconId icon;
        QString title;
        QString about;
        std::function<void()> run; ///< none: greyed out
    };
    struct Page {
        QString heading;
        QString whenEmpty{};
        std::vector<Option> options{};
    };
    struct Row {
        CadIconId icon;
        QString title;
        std::function<void()> run{}; ///< what a click does; none: only shows the page
        Page page{};                 ///< with no options the recent drawings are shown
        bool startsGroup{false};
    };
    struct Contents {
        std::vector<Row> rows;
        RecentDrawings recent; ///< shown while no row is pointed at
        std::function<Page(const QString& typed)> search;
        std::vector<Option> below; ///< the buttons at the bottom
    };

    explicit ApplicationMenu(Contents contents, QWidget* parent = nullptr);

    /// Shows the options of a row.
    void showRow(int row);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    [[nodiscard]] QWidget* rowColumn();
    void showRecent();
    void showContent(QWidget* content);
    void markRow(int row);
    void showPage(const Page& page);
    void showSearch(const QString& typed);
    /// Closes the menu first: what is run may open a window.
    void run(const std::function<void()>& what);

    Contents contents_;
    std::vector<QAbstractButton*> rows_{};
    QLineEdit* search_{nullptr};
    QScrollArea* page_{nullptr};
    QTimer* wait_{nullptr};
    QTimer* leave_{nullptr};
    int pointedAt_{-1};
};

} // namespace microcad::ui
