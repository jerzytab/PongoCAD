#pragma once

#include <opencad2d/core/commands/Command.hpp>
#include <opencad2d/core/model/Document.hpp>
#include <opencad2d/ui/DocumentFile.hpp>

#include <QMainWindow>
#include <QPoint>
#include <QString>
#include <QStringList>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

class QCloseEvent;
class QComboBox;
class QDialog;
class QLabel;
class QLineEdit;
class QMenu;
class QStackedWidget;
class QTimer;
class QToolBar;
class QToolButton;

namespace opencad2d::ui {

class CanvasWidget;
class CommandLineDock;

class MainWindow final : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override = default;

    [[nodiscard]] QMenu* createPopupMenu() override;

    /// Opens a .mcad or .dxf drawing (after asking about unsaved changes).
    bool openDrawingFile(const QString& path);
    /// Offers to restore the autosave copy left by a session that did not
    /// close normally. Called by main() once the window is shown.
    void offerAutosaveRecovery();

protected:
    void closeEvent(QCloseEvent* event) override;

public:
    bool eventFilter(QObject* watched, QEvent* event) override;

private slots:
    void onCursorWorldPositionChanged(double worldX, double worldY);
    void onCommandSubmitted(const QString& commandText);
    void showApplicationMenu();
    void showHelpDropdownMenu();
    void showLayoutTabsMenu(const QPoint& globalPos);
    void showCanvasContextMenu(const QPoint& globalPos);
    void showToolbarIconContextMenu(QToolBar* toolbar, const QPoint& localPos);
    void showSnapModeMenu(QWidget* anchor);
    void showPolarTrackingMenu(QWidget* anchor);
    void showIsoDraftMenu(QWidget* anchor);
    void showOsnapMenu(QWidget* anchor);
    void showAnnoScaleMenu(QWidget* anchor);
    void showStatusWorkspaceMenu(QWidget* anchor);
    void showStatusCustomizeMenu(QWidget* anchor);

private:
    void setupMenuBar();
    void setupTopToolbarsRow1();
    void setupTopToolbarsRow2();
    void setupLeftDrawToolbar();
    void setupRightModifyToolbar();
    void setupCentralWorkspace();
    void setupCommandDock();
    void setupStatusBar();

    [[nodiscard]] QWidget* createStartPageWidget(QWidget* parent);
    void switchToStartTab();
    void switchToDrawingTab(int docIndex);
    void switchToLayoutTab(int layoutIndex);
    void showRecentFileContextMenu(QWidget* cardOrRow, int fileIndex, const QPoint& globalPos);
    void showStartFilterPopup(QWidget* funnelAnchor);
    void showDocTabHoverPreview(QWidget* tabAnchor, int docIndex);

    void configureToolbarContextMenu(QToolBar* toolbar);
    void populateAutoCadToolbarsSubmenu(QMenu* autoCadMenu);
    void populateLockPositionSubmenu(QMenu* lockMenu, bool toolbarVariant);
    void applyLockState();
    void recordCommand(const QString& commandName);

    // Keep toolbar controls in step with the document (also after undo/redo).
    void onDocumentChanged();
    void refreshLayerControls();
    void refreshColorControl();
    void applyCurrentLayer(core::model::LayerId layerId);
    void applyCurrentColor(core::model::ColorRgb color);

    /// Maps canonical command names (tools::standardCommands) to actions.
    void registerCommandHandlers();
    void appendHistory(const QString& line);

    // Files (MainWindowFile.cpp)
    void registerFileCommands();
    void newDrawing();
    void openDrawing();
    bool saveDrawing();
    bool saveDrawingAs();
    bool saveDrawingTo(const std::filesystem::path& path);
    /// false when the user cancels; true after saving or discarding.
    [[nodiscard]] bool confirmDiscardChanges();
    /// Puts a new document in place: clears undo, selection and view.
    void replaceDocument(core::model::Document document, std::optional<std::filesystem::path> path);
    [[nodiscard]] bool isDocumentModified() const noexcept;
    [[nodiscard]] QString documentDisplayName() const;
    void updateDocumentTitle();
    void rememberRecentFile(const QString& path);
    void populateRecentFilesMenu(QMenu* menu);
    void autosave();
    [[nodiscard]] static std::filesystem::path autosavePath();
    void discardAutosave();

    void registerToolAction(
        QToolBar* toolbar,
        int iconId,
        const QString& title,
        const QString& summary,
        const QString& details,
        const QString& commandName
    );

    [[nodiscard]] static QString formatRichToolTip(
        const QString& title,
        const QString& summary,
        const QString& details,
        const QString& commandName = {}
    );

    QStackedWidget* centralStack_{nullptr};
    QWidget* startPageWidget_{nullptr};
    QWidget* drawingPageWidget_{nullptr};
    QToolButton* startTabBtn_{nullptr};
    std::vector<QToolButton*> docTabButtons_{};
    QStringList docTabNames_{QStringLiteral("Rysunek1")};
    int activeDocTabIndex_{0};
    int activeLayoutTabIndex_{0};
    std::vector<QToolButton*> layoutTabButtons_{};
    QToolButton* statusModelOrPaperBtn_{nullptr};
    int startFilterDateIndex_{0};
    bool startFilterDwgChecked_{false};
    QDialog* docTabHoverPopup_{nullptr};
    std::vector<QAction*> drawingOnlyMenuActions_{};

    core::model::Document document_{};
    core::commands::UndoStack undoStack_{};
    /// Where the drawing is saved; empty for a new, never saved drawing.
    std::optional<std::filesystem::path> filePath_{};
    std::uint64_t savedRevision_{0};
    std::uint64_t autosavedRevision_{0};
    int untitledNumber_{1};
    RecentFiles recentFiles_{};
    QTimer* autosaveTimer_{nullptr};
    std::unordered_map<std::string, std::function<void()>> commandHandlers_{};
    CanvasWidget* canvasWidget_{nullptr};
    CommandLineDock* commandDock_{nullptr};
    QLabel* coordsLabel_{nullptr};
    QToolButton* appLogoButton_{nullptr};
    QToolButton* helpDropdownButton_{nullptr};
    QLineEdit* searchEdit_{nullptr};
    QToolButton* searchCollapseBtn_{nullptr};

    // Top row 1 toolbars
    QToolBar* standardToolbar_{nullptr};
    QToolBar* stylesToolbar_{nullptr};

    // Top row 2 toolbars
    QToolBar* workspacesToolbar_{nullptr};
    QToolBar* drawOrderToolbar_{nullptr};
    QToolBar* layersToolbar_{nullptr};
    QToolBar* propertiesToolbar_{nullptr};

    // Side toolbars
    QToolBar* drawToolbar_{nullptr};
    QToolBar* modifyToolbar_{nullptr};

    // Lock states
    bool lockFloatingToolbars_{false};
    bool lockDockedToolbars_{false};
    bool lockFloatingWindows_{false};
    bool lockDockedWindows_{false};

    // Recent commands for Canvas right-click menu
    QString lastCommand_{QStringLiteral("HELP")};
    QStringList recentCommands_{
        QStringLiteral("HELP"),
        QStringLiteral("LINIA"),
        QStringLiteral("OKRĄG"),
        QStringLiteral("PLINIA"),
        QStringLiteral("ZOOM")
    };

    // Toolbar combo boxes (acad.cuix)
    QComboBox* textStyleCombo_{nullptr};
    QComboBox* dimStyleCombo_{nullptr};
    QComboBox* tableStyleCombo_{nullptr};
    QComboBox* mleaderStyleCombo_{nullptr};
    QComboBox* workspaceCombo_{nullptr};
    QComboBox* layerCombo_{nullptr};
    QComboBox* colorCombo_{nullptr};
    QComboBox* linetypeCombo_{nullptr};
    QComboBox* lineweightCombo_{nullptr};
    QComboBox* plotStyleCombo_{nullptr};

    // Status bar interactive buttons & popup states
    QToolButton* statusIsoDraftBtn_{nullptr};
    QToolButton* statusAnnoScaleBtn_{nullptr};
    bool polarSnapActive_{false};
    int polarAnglePresetIndex_{0};
    int isoplaneIndex_{0};
    QString currentAnnoScale_{QStringLiteral("1:1")};

    // Status Bar Customization (☰) visibility flags (defaults match Screenshot 1)
    QWidget* statusCoordsGroup_{nullptr};
    QWidget* statusModelGroup_{nullptr};
    QWidget* statusGridGroup_{nullptr};
    QWidget* statusSnapGroup_{nullptr};
    QWidget* statusOrthoGroup_{nullptr};
    QWidget* statusPolarGroup_{nullptr};
    QWidget* statusIsoGroup_{nullptr};
    QWidget* statusOTrackGroup_{nullptr};
    QWidget* statusOSnapGroup_{nullptr};
    QWidget* statusAnnoVisGroup_{nullptr};
    QWidget* statusAutoScaleGroup_{nullptr};
    QWidget* statusAnnoScaleGroup_{nullptr};
    QWidget* statusWorkspaceGroup_{nullptr};
    QWidget* statusAnnoMonitorGroup_{nullptr};
    QWidget* statusIsolateGroup_{nullptr};
    QWidget* statusCleanScreenGroup_{nullptr};

    bool sbShowCoords_{false};
    bool sbShowModelSpace_{true};
    bool sbShowGrid_{true};
    bool sbShowSnap_{true};
    bool sbShowInferConstraints_{false};
    bool sbShowDynamicInput_{false};
    bool sbShowOrtho_{true};
    bool sbShowPolar_{true};
    bool sbShowIsoDraft_{true};
    bool sbShowOTrack_{true};
    bool sbShowOSnap2D_{true};
    bool sbShowLineweight_{false};
    bool sbShowTransparency_{false};
    bool sbShowSelectionCycling_{false};
    bool sbShowOSnap3D_{false};
    bool sbShowDynamicUcs_{false};
    bool sbShowSelectionFiltering_{false};
    bool sbShowGizmo_{false};
    bool sbShowAnnoVis_{true};
    bool sbShowAutoScale_{true};
    bool sbShowAnnoScale_{true};
    bool sbShowWorkspaceSwitching_{true};
    bool sbShowAnnoMonitor_{true};
    bool sbShowUnits_{false};
    bool sbShowQuickProps_{false};
    bool sbShowLockUi_{false};
    bool sbShowIsolateObjects_{true};
    bool sbShowGraphicsPerf_{false};
    bool sbShowCleanScreen_{true};
};

} // namespace opencad2d::ui
