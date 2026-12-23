#pragma once

#include <microcad/core/model/Document.hpp>
#include <microcad/io/package/Package.hpp>

#include <QDialog>
#include <QPixmap>
#include <QStringList>

#include <functional>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;

namespace microcad::ui {

/// PACKAGE: which blocks of the drawing and which scripts go into a package,
/// and how it is described.
class MakePackageDialog final : public QDialog {
    Q_OBJECT

public:
    using Preview = std::function<QPixmap(const core::model::BlockPtr& block, const QSize& size)>;

    MakePackageDialog(const core::model::Document& document, const Preview& preview, QWidget* parent = nullptr);

    void addScripts(const QStringList& paths);
    /// What was asked for, once the dialog is accepted.
    [[nodiscard]] io::package::Package package() const;
    /// Whether to put it into the library as well.
    [[nodiscard]] bool installs() const;

private:
    [[nodiscard]] QString trouble() const; ///< why it cannot be made yet
    void refresh();

    const core::model::Document& document_;
    std::vector<io::package::PackageScript> scripts_{};
    QLineEdit* name_{nullptr};
    QLineEdit* version_{nullptr};
    QLineEdit* author_{nullptr};
    QComboBox* licence_{nullptr};
    QPlainTextEdit* description_{nullptr};
    QListWidget* blocks_{nullptr};
    QLabel* scriptNames_{nullptr};
    QCheckBox* mapSigns_{nullptr};
    QCheckBox* install_{nullptr};
    QLabel* trouble_{nullptr};
    QPushButton* save_{nullptr};
};

} // namespace microcad::ui
