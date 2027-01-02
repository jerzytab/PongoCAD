#pragma once

#include <pongocad/automation/Macro.hpp>
#include <pongocad/automation/ScriptLibrary.hpp>
#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/commands/FindText.hpp>
#include <pongocad/core/commands/References.hpp>
#include <pongocad/core/model/Fields.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/core/model/LayerHistory.hpp>
#include <pongocad/io/package/PackageLibrary.hpp>
#include <pongocad/tools/EntityProperties.hpp>
#include <pongocad/tools/Tool.hpp>
#include <pongocad/ui/AuditDialog.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/CommitPanel.hpp>
#include <pongocad/ui/CompareDialog.hpp>
#include <pongocad/ui/DifferencePage.hpp>
#include <pongocad/ui/PastChange.hpp>
#include <pongocad/ui/DrawingVersion.hpp>
#include <pongocad/ui/ModelDivision.hpp>
#include <pongocad/ui/ProgramSettings.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/MakeBlockDialog.hpp>
#include <pongocad/ui/Viewport.hpp>

#include <QDateTime>
#include <QList>
#include <QMainWindow>
#include <QPoint>
#include <QString>
#include <QStringList>
#include <cstdint>
#include <expected>
#include <deque>
#include <filesystem>
#include <optional>
#include <functional>
#include <map>
#include <memory>
#include <utility>
#include <string>
#include <unordered_map>
#include <vector>

namespace pongocad::io::geo {
struct FeatureSet;
}

namespace pongocad::lisp {
struct FileQuestion;
}

class QAbstractButton;
class QAction;
class QCloseEvent;
class QDragEnterEvent;
class QDropEvent;
class QComboBox;
class QDialog;
class QFrame;
class QHBoxLayout;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QLockFile;
class QMenu;
class QMenuBar;
class QSplitter;
class QStackedWidget;
class QShortcut;
class QTabBar;
class QTimer;
class QToolBar;
class QToolButton;

namespace pongocad::ui {

struct RecentDrawings;

enum class CadIconId;

class LayerCombo;
class CommandLineDock;
class CalculatorPanel;
class ChatPanel;
class DrawingDraft;
class DrawingPane;
class ModelPanes;
struct DraftState;
struct ChatServices;
class CommitPanel;
class MapPanel;
struct FoundFeature;
class MergePage;
struct BranchMerge;
struct ChangedFile;
struct RepositoryState;
class HistoryPanel;
class ScriptEditorPage;
class LibraryPanel;
class LispDesk;
class PropertiesPanel;
class QuickPropertiesPanel;
class SuggestionBar;
struct SearchItem;
class SettingsPage;
struct KeyActionRow;
class HelpView;
class HatchDialog;
class TitleBar;

class MainWindow final : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

    [[nodiscard]] QMenu* createPopupMenu() override;

    /// Opens a .pongo or .dxf drawing in a tab, or shows the tab where it is.
    bool openDrawingFile(const QString& path);
    /// Plots found by their numbers: added to the drawing with their data, or only the place of them is shown.
    void showPlots(io::geo::FeatureSet plots, bool draws);
    /// Adds the objects of a .pongo or .dxf file to the current space, where
    /// they are in the file, in the units of this drawing.
    bool importFile(const QString& path);
    /// Shows how a .pongo or .dxf file differs from the drawing.
    bool compareWith(const QString& path);
    /// Keeps the drawing as it is now in its history, beside its file.
    bool saveVersion(const QString& description);
    /// The same with a version of this drawing, from git or its history.
    bool compareWithVersion(const DrawingVersion& version);
    /// Opens the newer one as a copy, to show the differences on it.
    bool compareVersions(const DrawingVersion& older, const DrawingVersion& newer);
    /// In a new tab, without a file.
    bool openVersion(const DrawingVersion& version);
    /// Adds layouts of another drawing, with everything on them; asks which when there are several.
    bool addLayoutsOf(const QString& path);
    /// Asks first when it is not a page or a drawing of this computer.
    void openHyperlink(const core::model::Hyperlink& link);
    /// Saves a copy; the drawing stays with its own file.
    bool exportDxf(const QString& path);
    /// The same as DWG. Tells what the copy lacks.
    bool exportDwg(const QString& path);
    /// Every layout as a page of one PDF.
    bool publishLayouts(const QString& path);
    /// Offers to restore the autosave copy left by a session that did not
    /// close normally. Called by main() once the window is shown.
    void offerAutosaveRecovery();
    /// The window, toolbars and panels as they were left when it was closed
    /// last time. Called by main() before the window is shown.
    void restoreArrangement();

    /// True when the command (any name or alias from tools::standardCommands)
    /// does something in PongoCAD. Everything else is shown greyed out.
    [[nodiscard]] bool isCommandAvailable(const QString& commandName) const;

    /// Loads dropped or chosen scripts: a file with commands makes them work, one
    /// without runs at once. Asks first, unless the file is the user's own.
    /// `reason` is told along with the question.
    void loadScripts(const QStringList& paths, const QString& reason = {});
    /// Puts packages into the library. Their scripts need consent like any other.
    void addPackages(const QStringList& paths);
    /// Shows the drawing from the file under the open one. False with a message when it cannot be read.
    bool attachReference(const QString& file, const core::commands::ReferencePlace& place);
    enum class ScriptConsent { Cancel, Once, Install };
    using AskScriptConsent = std::function<ScriptConsent(const automation::ScriptFile&, const QString& reason)>;
    /// In place of the question on the screen.
    void setScriptConsent(AskScriptConsent ask) { askScriptConsent_ = std::move(ask); }
    /// Chooses paths in place of the file dialogs a script opens; none: given up.
    using AskScriptPaths = std::function<QStringList(const QString& kind)>;
    void setScriptPaths(AskScriptPaths ask) { askScriptPaths_ = std::move(ask); }
    /// In place of the window of (alert).
    void setLispAlert(std::function<void(const QString&)> tell) { tellFromLisp_ = std::move(tell); }

    /// Tooltip for features that are not there yet.
    [[nodiscard]] static QString comingSoonToolTip(const QString& title);

    /// What the AI chat is told when a chat begins, with what the user has added.
    [[nodiscard]] static QString chatRules(const ProgramSettings& program);

protected:
    void closeEvent(QCloseEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    bool nativeEvent(const QByteArray& type, void* message, qintptr* result) override;

public:
    bool eventFilter(QObject* watched, QEvent* event) override;

private slots:
    /// The selected ones, or the current one.
    void removeLayouts();
    void onCursorWorldPositionChanged(double worldX, double worldY);
    void onCommandSubmitted(const QString& commandText);
    void showApplicationMenu();
    void showHelpDropdownMenu();
    void showLayoutTabsMenu(const QPoint& globalPos, const QWidget* button = nullptr);
    void moveDrawing(int from, int to);
    void showCanvasContextMenu(const QPoint& globalPos);
    void addDrawOrderActions(QMenu* menu);
    void showToolbarIconContextMenu(QToolBar* toolbar, const QPoint& localPos);
    void showPolarTrackingMenu(QWidget* anchor);
    void showIsoDraftMenu(QWidget* anchor);
    void showOsnapMenu(QWidget* anchor);
    void openObjectSnap();
    void showSnapOnceMenu(const QPoint& globalPos);
    void showAnnoScaleMenu(QWidget* anchor);
    void showStatusCustomizeMenu(QWidget* anchor);

private:
    void setupMenuBar();
    void setupTopToolbarsRow1();
    void setupTopToolbarsRow2();
    void setupLeftDrawToolbar();
    void setupRightModifyToolbar();
    void setupCentralWorkspace();
    void setupCommandDock();
    void setupPropertiesPanel();
    void setupStatusBar();

    [[nodiscard]] QWidget* createStartPageWidget(QWidget* parent);
    void switchToStartTab();
    void switchToDrawingTab(int docIndex);
    void showDrawingControls(bool shown);
    /// Hides or brings back toolbars and panels when the page or the clean screen changes.
    void showParts();
    void arrangeParts(const QByteArray& arrangement);
    void saveArrangement() const;
    void restoreDefaultArrangement();
    // The settings (MainWindowSettings.cpp)
    void setupSettings();
    void connectPreferences();
    /// Brings the status bar and the tab in step with savedPreferences_.
    void showPreferences();
    /// `action` is the id of its KeyAction; `title` starts the tooltip.
    void addStatusToggle(
        QToolButton* button, const QString& action, const QString& title, std::function<bool(const CanvasPreferences&)> isOn
    );
    void openSettings();
    /// Made when first needed.
    SettingsPage& settingsPage();
    void openShortcuts();
    void closeSettings();
    void switchToSettingsTab();
    [[nodiscard]] bool isSettingsShown() const;
    void applyProgramSettings(const ProgramSettings& program);
    void startAutosave();
    // Linetypes and hatch patterns from files (MainWindowPatterns.cpp)
    /// Puts chosen linetypes into the drawing; the name of the first one, or
    /// nothing when none was loaded.
    std::string loadLinetypes(QWidget* parent);
    /// The same for hatch patterns, which stay with the program.
    std::string loadHatchPatterns(QWidget* parent);
    void removeHatchPattern(const QString& name, QWidget* parent);
    void readOwnHatchPatterns();
    // Shortcuts (MainWindowShortcuts.cpp)
    void setupShortcuts();
    /// Brings the keys, the menus and the tooltips in step with program_.shortcuts.
    void applyShortcuts();
    void runShortcut(const QString& action);
    [[nodiscard]] bool canRunNow(const QString& action) const;
    [[nodiscard]] bool isDrawingShown() const;
    // Search (MainWindowSearch.cpp)
    void openSearch();
    [[nodiscard]] std::vector<SearchItem> searchableCommands();
    void addSearchableLayers(std::vector<SearchItem>& items);
    void addSearchableSettings(std::vector<SearchItem>& items);
    void addSearchableDrawings(std::vector<SearchItem>& items);
    /// Calls `show` with the keys of `action`, again whenever they change.
    void followKeys(const QString& action, std::function<void(const QString& keys)> show);
    /// In a menu, next to the text.
    void showKeys(QAction* action);
    /// What can be given a shortcut now.
    [[nodiscard]] std::vector<KeyActionRow> keyActionRows() const;
    /// Short, for the picture beside the cursor.
    [[nodiscard]] MouseGestures::Actions gestureTitles() const;
    /// Where a command is in the menus; nullptr when it is not there.
    [[nodiscard]] const QAction* menuActionOf(const QString& command) const;
    void toggleCleanScreen();
    void togglePalettes();
    // Help (MainWindowHelp.cpp)
    void setupHelp();
    HelpView* createHelpView(QWidget* parent);
    /// About the running or typed command, otherwise the contents. Hides the
    /// panel when it shows that already.
    void toggleHelp();
    void searchHelp(const QString& text);
    void showHelpPanel();
    /// The same in a window of its own, as `dialog` blocks the panel.
    /// About `command`, or else about the running one.
    void toggleHelpOver(QWidget& dialog, QString command = {});
    [[nodiscard]] QString commandForHelp() const;
    // Drawings open at once (MainWindowDrawings.cpp)
    QWidget* createDrawingTabs(QWidget* parent);
    void refreshDrawingTabs();
    void showDrawingTabMenu(int docIndex, const QPoint& globalPos);
    void fillDrawingList(QMenu* menu);
    void switchToNextTab(int step);
    /// Puts the shown drawing aside. Another one, or none, has to follow.
    void parkDrawing();
    void unparkDrawing(int docIndex);
    /// Shows a document in a tab of its own.
    void addDrawing(core::model::Document document, std::optional<std::filesystem::path> path, const QString& name = {});
    /// Asks about changes; false when the user cancels.
    bool closeDrawing(int docIndex);
    /// All but one, or all with -1. Stops when the user cancels.
    bool closeDrawingsExcept(int docIndex);
    // Two drawings seen at once (MainWindowTiles.cpp)
    QWidget* createDrawingPanes(QWidget* parent);
    /// The same way again shows one drawing.
    void toggleTiling(Qt::Orientation way);
    void tileDrawings(std::optional<Qt::Orientation> way);
    /// Again after the list of drawings has changed; ends the tiling when only one is left.
    void showSideDrawing();
    /// Keeps the view of the side drawing. Needed before drawings_ changes.
    void detachSideDrawing();
    void swapPanes();
    void showPaneTitles();
    [[nodiscard]] bool isDrawingModified(int docIndex) const noexcept;
    [[nodiscard]] QString drawingName(int docIndex) const;
    [[nodiscard]] const std::optional<std::filesystem::path>& drawingPath(int docIndex) const;
    /// The tab with this file; -1 when it is not open.
    [[nodiscard]] int findOpenDrawing(const std::filesystem::path& path) const;
    /// Most commands are greyed out while no drawing is open.
    void refreshCommandsNeedingDrawing();
    [[nodiscard]] bool isCommandUsable(const QString& commandName) const;
    // Layouts and printing (MainWindowLayouts.cpp)
    void registerLayoutCommands();
    void registerAnnotationCommands();
    /// False with a message in the block editor.
    bool annotationWorksHere();
    void applyAnnotation(const core::model::AnnotationSettings& next);
    void setAnnotationScale(double scale);
    void refreshAnnotation();
    void openObjectScales();
    [[nodiscard]] std::vector<core::model::Entity> selectedAnnotative() const;
    /// Gives the selected objects the current annotation scale, or takes it away.
    void changeCurrentScale(bool add);
    /// 0 is the model, then the layouts in order.
    void switchToLayoutTab(int layoutIndex);
    /// Makes the tabs match the layouts of the document.
    void refreshLayoutTabs();
    /// The button of the status bar that is there while objects are hidden.
    void refreshHiddenObjects();
    /// Shows where the dragged tab would go; far from the row it stays.
    void dragLayoutTab(int index, const QPoint& globalPos);
    void dropLayoutTab(int index, bool dropped);
    /// nullptr in the model.
    [[nodiscard]] const core::model::Layout* currentLayout() const;
    void addLayout();
    void openPageSetup();
    void applyPageSetup(const std::vector<core::model::Layout>& changed);
    /// Selected tabs, in the order of the tabs.
    [[nodiscard]] std::vector<core::model::Layout> selectedLayouts() const;
    void selectAllLayouts();
    void clickLayoutTab(int index, Qt::KeyboardModifiers keys);
    /// The print dialog, with a PDF file or the default printer chosen first.
    void plot(bool toPdf);
    void showRecentFileContextMenu(const QString& path, const QPoint& globalPos);
    /// Rebuilds the recent drawings list on the start page.
    void refreshStartPage();

    void configureToolbarContextMenu(QToolBar* toolbar);
    void populateAutoCadToolbarsSubmenu(QMenu* autoCadMenu);
    void populateLockPositionSubmenu(QMenu* lockMenu, bool toolbarVariant);
    void applyLockState();
    void recordCommand(const QString& commandName);
    /// By any of its names; what the user types has its own rules.
    void runCommand(const QString& upper);

    // Keep toolbar controls in step with the document (also after undo/redo).
    void onDocumentChanged();
    void refreshLayerControls();
    void restorePreviousLayers();
    void applyLayerListChanges();
    /// The layers and those frozen in the current sheet view, as changed in the list.
    void addLayerListChanges(core::commands::CompositeCommand& change);
    /// Of the current sheet view; nullopt without one.
    [[nodiscard]] std::optional<std::vector<core::model::LayerId>> layersFrozenInView() const;
    /// The sheet view open or selected; nullptr if there is none.
    [[nodiscard]] const core::model::SheetView* currentSheetView() const;
    /// Adds a change of what layers look like in the current sheet view.
    void addViewLayers(core::commands::CompositeCommand& change, const core::model::SheetView& edited) const;
    void chooseLayerColor(core::model::LayerId layerId);
    void refreshColorControl();
    void applyCurrentLayer(core::model::LayerId layerId);
    void applyCurrentColor(core::model::ColorRgb color);
    void refreshLineControls();
    void applyCurrentLinetype(core::model::LinetypeId linetype);
    void applyCurrentLineweight(core::model::Lineweight weight);
    /// LINETYPE, or LTSCALE with the scale ready to type.
    void openLinetypeDialog(bool editScale);
    /// UNITS; `draft` has the choices made before a direction was picked.
    /// The findings of LIST in a window of their own: the command line is short.
    void showListing(const QString& text);
    void openProjectDialog();
    void openUnitsDialog(const std::optional<core::model::DrawingUnits>& draft = std::nullopt);
    void refreshTextStyles();
    void applyTextStyle(const QString& name);
    void openTextStyleDialog();
    void refreshDimensionStyles();
    /// Makes a style current and gives it to the selected dimensions.
    void applyDimensionStyle(const QString& name);
    void openDimensionStyleDialog();
    void refreshTableStyles();
    void applyTableStyle(const QString& name);
    void openTableStyleDialog();
    void startHatching();
    void startGradient();
    void startInsertingBlock();
    void startInsertingTable();
    void editTable(core::model::EntityId id);
    /// A new table without `id`; `draft` is a field whose object has been picked.
    void openTableDialog(
        core::geometry::Table table, std::optional<core::model::EntityId> id,
        const std::optional<core::geometry::CellField>& draft = std::nullopt
    );
    /// FIELD: into the text being edited, or as a new text.
    void insertField(const core::geometry::TextField& draft);
    void fieldPickEnded(tools::ToolKind kind);
    [[nodiscard]] static core::model::FieldFacts fieldFacts(const std::optional<std::filesystem::path>& path);
    /// How many texts and tables have changed.
    int updateFields(const core::model::FieldFacts& facts);
    void editSelectedTable();
    void editSelectedText();

    // External references (MainWindowReferences.cpp)
    void registerReferenceCommands();
    void openReferences();
    void askForReference();
    void referencePickEnded(tools::ToolKind kind);
    void showMissingReferences(const QStringList& missing);

    // Pictures under the drawing (MainWindowImages.cpp)
    void registerImageCommands();
    void askForImage();
    void askForPdf();
    void pickImagePlace(const core::model::RasterImage& image, bool locked);
    void imagePickEnded(tools::ToolKind kind);
    void attachImage(const core::model::RasterImage& image, bool locked);

    // Blocks (MainWindowBlocks.cpp)
    void registerBlockCommands();
    /// A tool for each kind of constraint.
    void addConstraintKinds(QMenu& menu);
    QWidget* createBlockEditBar(QWidget* parent);
    /// Shown while a block is edited.
    void showBlockEditBar();
    void openBlockManager();
    void purgeDrawing();
    void registerUtilityCommands();
    void askForTransmit();
    void registerNoteCommands();
    /// Needs the canvas, which is made after the commands.
    void followNotes();
    /// About the selected objects, or one to be clicked.
    void askForNote();
    void addNoteTo(const std::vector<core::model::EntityId>& ids);
    void openNotes(std::optional<std::uint64_t> number = std::nullopt);
    void askForNotesReport(const std::vector<core::model::Note>& notes);
    void auditDrawing();
    /// Of the selected objects, or any.
    void findRepeatedShapes();
    std::vector<core::model::EntityId> repeatedSample_{};
    [[nodiscard]] AuditDialog::Drawing auditedDrawing();
    void askForVersion();
    void removeVersion(const DrawingVersion& version);
    [[nodiscard]] std::expected<LoadedDrawing, QString> loadedVersion(const QString& path, const DrawingVersion& version) const;
    void addVersion(LoadedDrawing loaded, const QString& path, const DrawingVersion& version);
    /// Of any drawing, whether it is open or not.
    bool openVersionOf(const QString& path, const DrawingVersion& version);
    /// Opens the drawing when it is not open yet.
    bool showDrawingFile(const QString& path);
    void showChangeOf(const QString& path, PastChange change);
    void askForComparison();
    void setupHistory();
    void toggleHistory();
    /// A change chosen in one of the panels, in colours over the drawing.
    void showPastChange(PastChange change);
    void hidePastChange();
    /// It is not chosen in the panels any more.
    void forgetPastChange();

    // Commits (MainWindowCommit.cpp)
    void setupCommit();
    void toggleCommit();
    /// Tells the panel which drawings are open and changed.
    void followRepository();
    [[nodiscard]] QStringList unsavedFiles() const;
    [[nodiscard]] std::optional<bool> allowPrograms(const RepositoryState& state, bool canDoWithout);
    [[nodiscard]] bool allowServer(const RepositoryState& state);
    [[nodiscard]] bool mayGetCommits();
    bool askForServer(const QString& root);
    [[nodiscard]] std::optional<QString> askForBranch(const RepositoryState& state);
    [[nodiscard]] bool saveFilesOf(const QString& root);

    // The tab with differences, and files that git writes (MainWindowDifference.cpp)
    void showDifferenceOf(const QString& root, const ChangedFile& file);
    [[nodiscard]] DifferencePage::Actions filesForDifferences();
    void switchToDifference();
    [[nodiscard]] bool isDifferenceShown() const;
    void closeDifference();
    /// Made when first needed.
    [[nodiscard]] MergePage& mergePage();
    void askAboutMerge(std::shared_ptr<const BranchMerge> merge);
    void showMerged(std::shared_ptr<const BranchMerge> merge);
    void switchToMerge();
    [[nodiscard]] bool isMergeShown() const;
    /// False when the user wants to go on merging.
    [[nodiscard]] bool mayDropMerge();
    bool closeMerge();
    [[nodiscard]] bool mayWithdrawMerge();
    /// A page of git, which has neither the drawing nor its tools.
    void showGitPage(QWidget* page);
    void leaveGitPage();
    /// The one shown, if any.
    void refreshGitPage();
    /// As they are in the program; none when the file is not open.
    [[nodiscard]] std::optional<core::model::Document> openDocument(const QString& path) const;
    [[nodiscard]] std::optional<QString> openText(const QString& path) const;
    /// What to do to see again what is seen now.
    [[nodiscard]] std::function<void()> wayBack();
    /// Remembers the open files as they are on the disk.
    void noteOpenFiles();
    /// Reads again those that are not the same since then. The `given` ones also when they have unsaved changes.
    void readChangedFiles(const QStringList& given);
    void reloadDrawing(int docIndex);
    [[nodiscard]] bool askAuthor(const QString& root);
    [[nodiscard]] CommitPanel::LargeFiles askAboutLarge(const std::vector<ChangedFile>& files);
    [[nodiscard]] bool saveOpenFiles(const QStringList& paths);
    void compareWithCommitted();
    void addGitMenu(QMenu* menu);
    bool createRepositoryHere();
    /// A whole one from a server.
    void cloneRepositoryHere();
    void shareRepositoryHere();
    void saveFileInView();
    void helpWithGit();
    bool openScriptVersion(const QString& path, const DrawingVersion& version);

    /// Of drawings: `name` is what the user knows the other one by.
    bool showComparison(std::expected<LoadedDrawing, QString> loaded, const QString& name, bool newer);
    [[nodiscard]] CompareDialog& compareDialog();
    void openFind();
    void showFound(const core::commands::TextMatch& match);
    /// Turns to the space, zooms to the area and selects the objects.
    void showObjects(core::model::SpaceId space, const core::geometry::BoundingBox& area, std::vector<core::model::EntityId> ids);
    /// The same without objects.
    void showArea(core::model::SpaceId space, const core::geometry::BoundingBox& area);
    /// Of the drawing area, where a window covers the least.
    void placeInCorner(QWidget& window) const;
    /// The selected insert, or a choice from the manager.
    void editSelectedBlock();
    /// Opens the contents of a block in place of the drawing.
    void editBlock(std::string name);
    /// BLOCK. A draft brings the dialog back after picking in the drawing.
    void openMakeBlockDialog(const std::optional<BlockForm>& draft = std::nullopt);
    /// Asks in the drawing for what the form leaves to it, then makes the block.
    void makeBlock(BlockForm form);
    void pickForBlock(tools::ToolKind kind, BlockForm form, bool accepted);
    void blockPickEnded(tools::ToolKind kind);
    // ARRAYCLASSIC (MainWindowArray.cpp)
    struct ArrayDraft {
        tools::ArrayForm form;
        std::vector<core::model::EntityId> objects;
        tools::ArrayPick pick{};
        std::vector<core::geometry::Vec2> points; ///< picked so far
    };
    void openArrayDialog();
    void showArrayDialog(ArrayDraft draft);
    void pickForArray(ArrayDraft draft);
    void arrayPickEnded(tools::ToolKind kind);
    void arrayMade(std::size_t objects);
    [[nodiscard]] bool isBlockEditModified() const noexcept;
    /// Puts the contents into the drawing and stays in the editor.
    bool applyBlockEdit();
    /// Back to the drawing; changes not applied are lost.
    void leaveBlockEditor();
    void editBlockParameters();
    /// PARAMETERS: the dimensions and variables of the drawing, or of the block being edited.
    void editParameters();
    void editBlockChoice();
    // Its looks (MainWindowBlockLooks.cpp)
    void addBlockLookControls(QHBoxLayout& row);
    void refreshBlockLooks();
    void showBlockLook(std::uint32_t bit);
    void editBlockLooks();
    void showSelectedInLook(bool shown);
    void toggleOtherLooks();
    void setBlockBehavior(const core::model::BlockBehavior& behavior, const char* command);
    /// Asks about changes; false when the user cancels. True without an editor.
    [[nodiscard]] bool closeBlockEditor();
    /// The drawing itself, also while a block is edited.
    [[nodiscard]] const core::model::Document& drawing() const noexcept { return blockEdit_ ? blockEdit_->drawing : document_; }

    // Macros (MainWindowMacros.cpp)
    void showMacros();
    [[nodiscard]] QString macroPath(const QString& name) const;
    [[nodiscard]] std::vector<automation::Macro> macros() const;
    /// Gives why it could not be saved, or nothing.
    [[nodiscard]] QString saveMacro(const automation::Macro& macro, const QString& before, const QKeySequence& keys);
    void forgetMacro(const QString& name);
    void useShortcuts(Shortcuts shortcuts);

    // Script editor (MainWindowScriptEditor.cpp)
    void setupScriptEditor();
    void removeScriptBars();
    /// The buttons at the left edge beside the scripts: COMMIT, and at the bottom what is shown under the script.
    void setupScriptStrip();
    void markScriptStrip();
    /// Beside scripts the strip is there, and COMMIT stands next to it.
    void arrangeScriptPanels();
    void rememberScriptCommit();
    void moveCommitPanel(Qt::DockWidgetArea area);
    /// HISTORY gives its place under the scripts away; its height, 0 when it was not there.
    int takeBottom();
    /// Opens it, or goes back to the drawing.
    void toggleScriptEditor();
    void switchToScript(int index);
    void leaveScripts();
    void openScript(const QString& path);
    /// Of the script or drawing in view; empty when it was never saved.
    [[nodiscard]] QString fileInView() const;
    [[nodiscard]] bool isScriptShown() const;
    /// The tabs have changed; when no script is left, the drawing is shown.
    void followScripts();
    enum class TabKind { Drawing, Script, Settings, Difference, Merge };
    /// What a tab is of, and which one of its kind. Not for the start page.
    struct TabOf {
        TabKind kind{};
        int index{0};
    };
    [[nodiscard]] TabOf tabOf(int tab) const;
    /// -1 when there is no such tab.
    [[nodiscard]] int tabFor(TabKind kind, int index = 0) const;
    [[nodiscard]] QString tabText(int tab) const;
    [[nodiscard]] QString tabTip(int tab) const;
    void showTab(int tab);
    void closeTab(int tab);
    void tabDragged(int from, int to);
    /// A tab for each drawing and script that has none yet, beside others of its kind.
    void addMissingTabs();
    /// Of a script that was run, by its file.
    void endScript(const QString& path, const QString& problem, int line, bool stopped = false);
    /// `isOwn`: begun in the editor, so nobody has to be asked whether to trust it.
    void runFromEditor(const automation::ScriptSource& source, bool isOwn);
    [[nodiscard]] bool mayRun(const automation::ScriptFile& file);
    /// One of those that the file adds; none when given up.
    [[nodiscard]] std::optional<QString> chosenCommand(const automation::ScriptFile& file);

    // Scripts (MainWindowScripts.cpp)
    void setupScripts();
    [[nodiscard]] ScriptConsent scriptConsent(const automation::ScriptFile& file, const QString& reason);
    /// False when no script has such a command.
    bool runScriptCommand(const QString& name);
    /// Asks for the file of (getfiled).
    [[nodiscard]] std::optional<QString> fileForLisp(const lisp::FileQuestion& question);
    /// What begins with a bracket is AutoLISP; false when it does not.
    bool runLisp(const QString& typed);
    /// Ends its program, unless that is what gives the command.
    void leaveLisp();
    /// `command` is empty for a file run as a whole.
    void runScript(const automation::ScriptSource& source, const QString& command);
    void finishScript(automation::ScriptRun& run, std::uint64_t revision);
    [[nodiscard]] automation::ScriptFiles scriptFiles();
    /// The answer to "folder", "files" or "save"; none when given up.
    [[nodiscard]] QStringList scriptPaths(const QJsonObject& question);

    // Calculator (MainWindowCalculator.cpp)
    void setupCalculator();
    void toggleCalculator();
    /// Not hidden, but nobody sees it.
    void arrangePanels();
    /// As the tab in front, with the usual width when it is the first one there.
    void showPanel(QDockWidget& panel);
    /// A panel above the command line comes and goes at the cost of the drawing.
    void keepCommandHeight(int height);
    [[nodiscard]] bool isBehindTab(QDockWidget* panel) const;
    /// QUICKCALC or AICHAT typed or pressed while another command runs must not end it.
    bool runBesideTool(const QString& name);
    /// `what`: CalculatorPanel::FromDrawing.
    void getForCalculator(int what);

    // AI chat (MainWindowChat.cpp)
    void setupChat();
    void toggleChat();

    // Packages (MainWindowLibrary.cpp)
    void setupLibrary();
    void toggleLibrary();
    void showLibrary();
    void refreshLibrary();
    void insertSymbol(const io::package::Package& from, core::model::EntityId symbol);
    void makePackage();
    void openMarketplace();
    void loadLibrary(); ///< unless done already
    /// Tells in one line what was done. Its scripts are offered at once.
    [[nodiscard]] std::expected<QString, io::package::PackageError> installPackage(io::package::Package package);
    /// Shows the package added last and tells about all of them.
    void showAdded(QStringList lines, const std::string& last);

    /// Maps canonical command names (tools::standardCommands) to actions.
    void registerCommandHandlers();
    void appendHistory(const QString& line);
    void giveKeyboardToDrawing();

    /// Connects a menu item or button to a command and greys it out (with a
    /// "coming soon" tooltip) when the command is not implemented. Every control
    /// that runs a command goes through here.
    void bindCommand(QAction* action, const QString& commandName);
    void bindCommand(QAbstractButton* button, const QString& commandName);
    void openLayerManager();
    void openLayerWalk();
    void openLayerStates();
    void openDataSets();
    void setupUcsToolbar();
    void refreshUcsControls();
    /// With the saved systems and their commands when `all`; else only ways to make a new one.
    void fillUcsMenu(QMenu* menu, bool all);
    void useUcs(const core::model::Ucs& ucs);
    /// False, said on the console, when a sheet is open.
    bool canChangeUcs();
    void saveUcs();
    /// PLAN: turns the view until a direction is level.
    void showPlan(core::geometry::Angle level);
    void openNamedUcs();
    void registerViewCommands();
    /// Of ZOOM and the like, while a tool goes on. False for other commands.
    bool runViewBesideTool(std::string_view command);
    /// On the console, unless a tool asks for something there.
    void tellBeside(const QString& text);
    void zoomByPrompt();
    void zoomToWindow(bool withChoices);
    void zoomToObjects();
    /// Of the tab; empty for a removed layout.
    [[nodiscard]] QString nameOfSpace(core::model::SpaceId space) const;
    void openNamedViews();
    void askForNamedView();
    /// The selected viewport of the sheet, or the last one.
    void openSheetView();
    void closeSheetView();
    void showNamedView(const core::model::NamedView& view);
    void fillNamedViewsMenu(QMenu* menu);
    /// Puts how the model is seen now in the drawing.
    void keepScreenParts();
    void showScreenParts(const std::vector<core::model::ScreenPart>& parts);
    void openNamedScreenParts();
    void fillScreenPartsMenu(QMenu* menu);
    QMenu* addViewMenu(QMenuBar* bar);
    void registerToolsCommands();
    void extractDrawingData();
    void saveList(const std::string& csv);
    QMenu* addToolsMenu(QMenuBar* bar);
    void registerModifyCommands();
    QMenu* addModifyMenu(QMenuBar* bar);
    void addObjectMenu(QMenu& modify);
    /// Runs it at once, or after the user has selected something.
    void withSelected(std::function<void()> action);
    void selectionPicked(tools::ToolKind kind);
    /// Runs it after the user has pointed at a place.
    void withPoint(tools::Message prompt, std::function<void(const core::geometry::Vec2&)> action);
    void pointPicked(tools::ToolKind kind);
    void openWriteBlock();
    /// Asks for the file. `base` becomes its origin.
    void writeObjects(
        const core::model::Document& from, std::span<const core::model::EntityId> ids, const core::geometry::Vec2& base, const QString& name
    );
    /// The selected objects of that kind; says so when there are none.
    template <typename Geometry>
    [[nodiscard]] std::vector<core::model::Entity> selectedOf(const QString& whenNone);
    void editHatches();
    void applyHatchChange(
        std::vector<core::model::Entity> before, const tools::ToolSettings& was, const tools::ToolSettings& now
    );
    /// Its buttons that load and remove patterns.
    void connectPatternFiles(HatchDialog& dialog);
    void adjustImages();
    void editAttributeValues();
    void chooseMultilineEdit();
    void replaceAttributeValues();
    void manageBlockAttributes();
    void describeBlock();
    void bindReferences();
    /// The name of the block of the first selected insert; empty: none.
    [[nodiscard]] std::string selectedBlock() const;
    void registerFormatCommands();
    void openCurrentColor();
    void openPointStyle();
    void openScaleList();
    void openRename();
    /// Says so when only a block is open.
    [[nodiscard]] bool isWholeDrawingShown();

    // The map (MainWindowMap.cpp)
    void registerMapCommands();
    QMenu* addMapMenu(QMenuBar* bar);
    void chooseCoordinateSystem();
    void convertToOtherMap();
    [[nodiscard]] std::unique_ptr<core::commands::Command> systemChange(const core::model::CoordinateSystem& system, int unit) const;
    /// For the first map of a drawing; null when the user gives up.
    [[nodiscard]] std::unique_ptr<core::commands::Command> systemForMaps(const std::string& proposed);
    void setupMap();
    void toggleMap();
    void askForMaps();
    void askForMapService();
    void askForPlot();
    /// Before the maps from the internet of a drawing from somebody else are shown.
    Q_INVOKABLE void askAboutServers();
    /// After printing: which maps are not there.
    void tellMissingMaps();
    Q_INVOKABLE void addMaps(const QStringList& files);
    void putMaps(core::model::MapContents contents, const std::vector<core::model::MapLayer>& added, const std::string& proposed);
    void zoomToMap();
    void showMapToZoom();
    void askForMapArea();
    void identifyOnMap();
    void takeFromMap();
    void takeIntoDrawing(const std::vector<FoundFeature>& features);
    /// Says so when the drawing is not in the model.
    [[nodiscard]] bool isInModel();
    void takeFieldsOfMap();
    void askForMapExport();
    [[nodiscard]] std::vector<const core::model::Entity*> objectsForMap() const;
    /// The selected objects, or all that are seen in the model.
    Q_INVOKABLE void exportMap(const QString& file);
    /// When another program has changed the files.
    Q_INVOKABLE void askForChangedMaps();
    void changeMaps(core::model::MapContents contents, std::string_view name);
    /// Tells it when not.
    [[nodiscard]] bool isModelWithMaps();
    void convertTo(const core::model::CoordinateSystem& system);
    /// Of what it shows; nullopt when it is empty.
    [[nodiscard]] std::optional<core::geometry::Vec2> middleOfModel() const;

    void refreshLeaderStyles();
    /// Makes a style current and gives it to the selected leaders.
    void applyLeaderStyle(const QString& name);
    void openLeaderStyleDialog();
    void openMultilineStyleDialog();
    QMenu* addFormatMenu(QMenuBar* bar);
    void registerInsertCommands();
    void askForLayoutTemplate();
    void askForHyperlink();
    void editHyperlink(const std::vector<core::model::EntityId>& ids);
    /// Goes to a named view or a layout of this drawing.
    void showPlace(const QString& name);
    /// Empty when the drawing has not been saved.
    [[nodiscard]] QString drawingFolder() const;
    QMenu* addInsertMenu(QMenuBar* bar);
    QAction* addMenuItem(QMenu* menu, const QString& text, const QString& command, std::optional<CadIconId> icon = std::nullopt);
    void openQuickSelect();
    void openObjectFilter();
    void openGroups();
    /// For the command that waits for objects.
    void chooseGroup();
    void togglePropertiesPanel();
    /// Shows the current selection in PROPERTIES on the next event-loop turn
    /// (one rebuild for a burst of changes; never inside an editor callback).
    void refreshPropertiesPanel();
    void changeProperty(const std::string& key, const tools::PropertyValue& value);
    void setupQuickProperties();
    [[nodiscard]] bool wantsQuickProperties() const;
    void refreshQuickProperties();

    // Files (MainWindowFile.cpp)
    void registerFileCommands();
    void newDrawing();
    void openDrawing();
    bool saveDrawing();
    /// `only`: offers just this format.
    bool saveDrawingAs(std::optional<FileFormat> only = std::nullopt);
    void askForImport();
    void askForDxfExport();
    void askForDwgExport();
    /// Finishes what is being edited, so that a copy can be saved; false when the user does not want that.
    bool prepareForExport();
    void askForExport();
    /// DRAWINGRECOVERY: unlike the question at the start, "No" keeps the copies.
    void recoverDrawings();
    /// In the folder of automatic copies, marked as one of this window.
    [[nodiscard]] std::filesystem::path newCopyFile(const QString& suffix);
    /// Automatic copies that belong to no open window.
    [[nodiscard]] std::vector<std::filesystem::path> forsakenCopies() const;
    void restoreCopies(const std::vector<std::filesystem::path>& copies);
    void restoreScript(const std::filesystem::path& copy);
    void askForPublishing();
    /// Says in the console what a file of AutoCAD, "DXF" or "DWG", does not keep of this drawing.
    void tellWhatIsLost(const QString& format);
    bool saveDrawingTo(const std::filesystem::path& path);
    /// loadDrawing() or loadUnderlay(), in the background when it may take long. The error is null when the user has cancelled.
    [[nodiscard]] std::expected<LoadedDrawing, QString> readPatiently(const std::filesystem::path& path, bool asUnderlay);
    /// Tells of everything but success.
    [[nodiscard]] std::optional<SavedDwg> writeDwg(const std::filesystem::path& path, const QString& title);
    void tellAboutDwg(const SavedDwg& saved, const QString& title);
    /// false when the user cancels; true after saving or discarding.
    [[nodiscard]] bool confirmDiscardChanges();
    /// Puts a new document in place: clears undo, selection and view.
    void replaceDocument(core::model::Document document, std::optional<std::filesystem::path> path, const QString& name);
    [[nodiscard]] bool isDocumentModified() const noexcept;
    [[nodiscard]] QString documentDisplayName() const;
    void updateDocumentTitle();
    void rememberRecentFile(const QString& path);
    void forgetRecentFile(const QString& path);
    void pinRecentFile(const QString& path, bool pinned);
    void recentFilesChanged();
    void fillRecentFileMenu(QMenu& menu, const QString& path);
    [[nodiscard]] RecentDrawings recentDrawings();
    void populateRecentFilesMenu(QMenu* menu);
    void autosave();
    [[nodiscard]] static std::filesystem::path autosaveFolder();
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
    SettingsPage* settingsPage_{nullptr}; ///< made when first needed
    bool settingsOpen_{false}; ///< has a tab
    DifferencePage* differencePage_{nullptr}; ///< made when first needed
    bool differenceOpen_{false}; ///< has a tab
    MergePage* mergePage_{nullptr};
    bool mergeOpen_{false};
    bool scriptBehind_{false};   ///< the tab with differences was opened from a script, not from a drawing
    struct FileOnDisk {
        QString path;
        bool exists;
        qint64 size;
        QDateTime written;
    };
    std::vector<FileOnDisk> notedFiles_{}; ///< before git writes
    CanvasPreferences savedPreferences_{};
    ProgramSettings program_{ProgramSettings::load()};
    struct StatusToggle {
        QToolButton* button;
        std::function<bool(const CanvasPreferences&)> isOn;
    };
    std::vector<StatusToggle> statusToggles_{};
    std::map<QString, std::function<void()>> keyHandlers_{}; ///< by the id of a KeyAction
    std::vector<std::pair<QString, std::function<void(const QString&)>>> keyFollowers_{};
    QList<QShortcut*> shortcuts_{};
    bool cleanScreen_{false};
    bool consoleTall_{false};
    enum class Parts { All, CleanScreen, Script, NoDrawing };
    Parts parts_{Parts::All};
    /// Whether the panels COMMIT and HISTORY were open beside the last drawing or script: they belong to the repository of both.
    std::optional<std::pair<bool, bool>> gitPanels_{};
    bool drawingShown_{true};
    QByteArray arrangement_{};        ///< of all the parts, while some are hidden
    QByteArray defaultArrangement_{};
    QList<QWidget*> hiddenPalettes_{};
    QTabBar* drawingTabs_{nullptr}; ///< the start page, then tabOrder_
    /// Drawings and scripts stand here in the same order as in drawings_ and in the editor, whatever is between them.
    std::vector<TabKind> tabOrder_{};
    int activeDocTabIndex_{-1}; ///< -1 with no drawing open
    int activeLayoutTabIndex_{0};
    std::vector<QToolButton*> layoutTabButtons_{};
    std::vector<core::model::SpaceId> selectedLayouts_{}; ///< printed and deleted together
    QHBoxLayout* layoutTabsRow_{nullptr};
    QFrame* layoutDropMark_{nullptr};
    /// Between which layouts the dragged one would go: before this one.
    std::optional<std::size_t> layoutDropAt_{};
    core::model::Layout modelSheet_{}; ///< the paper last used to print the model
    QToolButton* statusModelOrPaperBtn_{nullptr};
    QWidget* startRecentList_{nullptr};
    QLineEdit* startSearchEdit_{nullptr};
    QLabel* startEmptyLabel_{nullptr};
    std::vector<QAction*> drawingOnlyMenuActions_{};
    QList<QAction*> windowListActions_{}; ///< the drawings listed in Okno

    core::model::Document document_{};
    core::commands::UndoStack undoStack_{};
    core::model::LayerHistory layerHistory_{};
    /// While set, document_ and undoStack_ belong to the block editor.
    struct BlockEdit {
        std::string name;
        core::model::Document drawing;
        core::commands::UndoStack undo;
        std::uint64_t savedRevision{0};
        Viewport viewport;
        ModelDivision division{};
        tools::LayerIsolation layerIsolation{}; ///< of the drawing
        std::shared_ptr<DraftState> chatDraft{};
    };
    std::optional<BlockEdit> blockEdit_{};
    QFrame* blockEditBar_{nullptr};
    QLabel* blockEditLabel_{nullptr};
    QComboBox* blockLook_{nullptr};
    /// Where the drawing is saved; empty for a new, never saved drawing.
    std::optional<std::filesystem::path> filePath_{};
    QString toldOfDwg_{}; ///< how the last DWG differed from its drawing: not told again with every saving
    std::uint64_t savedRevision_{0};
    std::uint64_t autosavedRevision_{0};
    bool isWaiting_{false}; ///< for work in the background
    std::filesystem::path autosaveFile_{}; ///< empty until the first copy
    QString autosaveSession_{};
    std::unique_ptr<QLockFile> autosaveLock_; ///< held from the first copy on
    QString untitledName_{}; ///< shown without a file
    int lastUntitled_{0};
    int lastRecovered_{0};
    /// A drawing behind another tab; the one shown is in the members above.
    struct ParkedDrawing {
        core::model::Document document{};
        core::commands::UndoStack undo{};
        core::model::LayerHistory layerHistory{};
        std::optional<BlockEdit> blockEdit{};
        std::optional<std::filesystem::path> filePath{};
        std::uint64_t savedRevision{0};
        std::uint64_t autosavedRevision{0};
        std::filesystem::path autosaveFile{};
        QString untitledName{};
        core::model::Layout modelSheet{};
        tools::LayerIsolation layerIsolation{};
        std::string insertBlock{};
        CanvasWidget::Views views{};
        ModelDivision division{};
        std::shared_ptr<DraftState> chatDraft{};
    };
    std::deque<ParkedDrawing> drawings_{}; ///< by tab; the entry of the shown one is empty
    RecentFiles recentFiles_{};
    QTimer* autosaveTimer_{nullptr};
    std::unordered_map<std::string, std::function<void()>> commandHandlers_{};
    CanvasWidget* canvasWidget_{nullptr};
    QSplitter* panes_{nullptr};
    ModelPanes* modelPanes_{nullptr};  ///< around canvasWidget_
    DrawingPane* pane_{nullptr};       ///< with canvasWidget_
    DrawingPane* sidePane_{nullptr};   ///< made when first needed
    CanvasWidget* sideCanvas_{nullptr};
    std::optional<Qt::Orientation> tiling_{}; ///< how the panes lie; none: one drawing is seen
    int sideDrawing_{-1};
    bool sideAttached_{false};         ///< sideCanvas_ shows that drawing
    CommandLineDock* commandDock_{nullptr};
    PropertiesPanel* propertiesPanel_{nullptr};
    void setupSuggestions();
    void refreshSuggestions();
    SuggestionBar* suggestions_{nullptr};
    std::pair<QRect, std::uint64_t> suggestedFor_{}; ///< where the objects are on the screen, and the revision
    QuickPropertiesPanel* quickProperties_{nullptr};
    bool quickPropertiesClosed_{false}; ///< for this selection
    std::unique_ptr<io::package::PackageLibrary> library_{};
    LibraryPanel* libraryPanel_{nullptr};
    CalculatorPanel* calculatorPanel_{nullptr};
    HistoryPanel* historyPanel_{nullptr};
    ScriptEditorPage* scriptEditor_{nullptr};
    QString editorRun_{};          ///< the file that runs because of the editor
    QStringList trustedScripts_{}; ///< files that may be run from the editor until the program closes
    CommitPanel* commitPanel_{nullptr};
    MapPanel* mapPanel_{nullptr};
    QStringList refusedServers_{}; ///< of maps, already asked about
    std::optional<std::pair<std::string, std::string>> mapToZoom_{}; ///< the file and its layer to be seen when they are read
    std::uint64_t pastChangeRevision_{0}; ///< of the drawing it is shown over
    QAction* commitAction_{nullptr}; ///< in the toolbar; tells that something waits
    QToolBar* scriptStrip_{nullptr};
    QToolBar* scriptState_{nullptr}; ///< at the very bottom, like the status bar of drawings
    QToolBar* scriptTools_{nullptr}; ///< over the tabs, like the toolbars of drawings
    QToolButton* stripCommit_{nullptr};
    QToolButton* stripTerminal_{nullptr};
    QToolButton* stripErrors_{nullptr};
    QToolButton* stripHistory_{nullptr};
    bool commitWithScripts_{false}; ///< the panel COMMIT stands as beside scripts
    Qt::DockWidgetArea scriptCommitArea_{Qt::LeftDockWidgetArea};
    int scriptCommitWidth_{360};
    Qt::DockWidgetArea commitArea_{Qt::RightDockWidgetArea}; ///< beside drawings
    int historyHeight_{260}; ///< below the drawing; Qt forgets it when the panel is closed
    QDockWidget* helpPanel_{nullptr};
    HelpView* helpView_{nullptr};
    Qt::DockWidgetAreas sizedPanelAreas_{};
    QString startingCommand_{}; ///< the one whose handler works now, e.g. in its window
    QString toolCommand_{};     ///< the one that started the active tool
    std::unique_ptr<ChatServices> chatServices_{};
    std::shared_ptr<DrawingDraft> chatDraft_{}; ///< what the model has drawn
    ChatPanel* chatPanel_{nullptr};
    bool libraryLoaded_{false}; ///< read when first needed
    bool libraryWaits_{false};  ///< to be shown with the next drawing
    automation::ScriptLibrary* scripts_{nullptr};
    LispDesk* lisp_{nullptr};
    std::function<void(const QString&)> tellFromLisp_{};
    AskScriptConsent askScriptConsent_{};
    AskScriptPaths askScriptPaths_{};
    bool propertiesRefreshQueued_{false};
    QLabel* coordsLabel_{nullptr};
    QDialog* listingWindow_{nullptr};
    core::geometry::Vec2 cursorWorld_{};
    std::optional<core::model::DrawingUnits> unitsDraft_{}; ///< while a direction is picked for it
    struct BlockDraft {
        BlockForm form;
        bool accepted{false}; ///< OK was pressed: no dialog after the picking
    };
    std::optional<BlockDraft> blockDraft_{};
    std::optional<ArrayDraft> arrayDraft_{}; ///< while something is picked for it
    struct ReferenceDraft {
        QString file;
        core::commands::ReferencePlace place;
    };
    std::optional<ReferenceDraft> referenceDraft_{}; ///< while its place is picked
    struct ImageDraft {
        core::model::RasterImage image;
        bool locked{true};
    };
    std::optional<ImageDraft> imageDraft_{}; ///< the same
    std::function<void(const core::geometry::Vec2&)> pointAction_{}; ///< waits for the user to point at a place
    std::function<void()> selectionAction_{}; ///< waits for the user to select objects
    std::optional<std::pair<core::geometry::TextField, std::string>> fieldDraft_{}; ///< while the place of its text is picked
    TitleBar* titleBar_{nullptr};
    QToolButton* appLogoButton_{nullptr};
    QToolButton* helpDropdownButton_{nullptr};
    QLineEdit* searchEdit_{nullptr};
    QToolButton* searchCollapseBtn_{nullptr};

    // Top row 1 toolbars
    QToolBar* standardToolbar_{nullptr};
    QToolBar* stylesToolbar_{nullptr};
    QToolBar* ucsToolbar_{nullptr};
    QComboBox* ucsCombo_{nullptr};

    // Top row 2 toolbars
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
    QString lastCommand_{};
    QStringList recentCommands_{
        QStringLiteral("LINE"),
        QStringLiteral("CIRCLE"),
        QStringLiteral("PLINE"),
        QStringLiteral("ZOOM")
    };

    // Toolbar combo boxes (acad.cuix)
    QComboBox* textStyleCombo_{nullptr};
    QComboBox* dimStyleCombo_{nullptr};
    QComboBox* tableStyleCombo_{nullptr};
    QComboBox* mleaderStyleCombo_{nullptr};
    LayerCombo* layerCombo_{nullptr};
    QComboBox* colorCombo_{nullptr};
    QComboBox* linetypeCombo_{nullptr};
    QComboBox* lineweightCombo_{nullptr};

    // Status bar interactive buttons & popup states
    QToolButton* statusIsoDraftBtn_{nullptr};
    QToolButton* statusAnnoScaleBtn_{nullptr};
    int isoplaneIndex_{0};
    QToolButton* annoVisButton_{nullptr};
    QToolButton* autoScaleButton_{nullptr};

    // Status Bar Customization (☰) visibility flags (defaults match Screenshot 1)
    QWidget* statusCoordsGroup_{nullptr};
    QWidget* statusModelGroup_{nullptr};
    QWidget* statusGridGroup_{nullptr};
    QWidget* statusSnapGroup_{nullptr};
    QWidget* statusOrthoGroup_{nullptr};
    QWidget* statusPolarGroup_{nullptr};
    QWidget* statusIsoGroup_{nullptr};
    QWidget* statusOTrackGroup_{nullptr};
    QWidget* statusLineweightGroup_{nullptr};
    QWidget* statusQuickPropsGroup_{nullptr};
    QToolButton* lineweightButton_{nullptr};
    QWidget* statusOSnapGroup_{nullptr};
    QWidget* statusAnnoVisGroup_{nullptr};
    QWidget* statusAutoScaleGroup_{nullptr};
    QWidget* statusAnnoScaleGroup_{nullptr};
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
    bool sbShowIsoDraft_{false}; // not implemented yet
    bool sbShowOTrack_{true};
    bool sbShowOSnap2D_{true};
    bool sbShowLineweight_{true};
    bool sbShowTransparency_{false};
    bool sbShowSelectionCycling_{false};
    bool sbShowOSnap3D_{false};
    bool sbShowDynamicUcs_{false};
    bool sbShowSelectionFiltering_{false};
    bool sbShowGizmo_{false};
    bool sbShowAnnoVis_{true};
    bool sbShowAutoScale_{true};
    bool sbShowAnnoScale_{true};
    bool sbShowAnnoMonitor_{false}; // not implemented yet
    bool sbShowUnits_{false};
    bool sbShowQuickProps_{true};
    bool sbShowLockUi_{false};
    bool sbShowGraphicsPerf_{false};
    bool sbShowCleanScreen_{false}; // not implemented yet
};

} // namespace pongocad::ui
