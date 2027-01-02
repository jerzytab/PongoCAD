#pragma once

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/geometry/Primitives.hpp>
#include <pongocad/core/geometry/Vec2.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/core/model/SelectionSet.hpp>
#include <pongocad/core/snap/Tracking.hpp>
#include <pongocad/core/snap/SnapEngine.hpp>
#include <pongocad/tools/SnapWords.hpp>
#include <pongocad/tools/Tool.hpp>
#include <pongocad/ui/CanvasPreferences.hpp>
#include <pongocad/ui/CommandPrompt.hpp>
#include <pongocad/ui/EntityPainter.hpp>
#include <pongocad/ui/GlyphPainter.hpp>
#include <pongocad/ui/MouseGestures.hpp>
#include <pongocad/ui/Viewport.hpp>

#include <QColor>
#include <QPen>
#include <QPixmap>
#include <QPointF>
#include <QRectF>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QElapsedTimer>
#include <QWidget>
#include <chrono>
#include <cstdint>
#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

class QKeyEvent;
class QTimer;


namespace pongocad::ui {

class TextEditor;

/// Kept for the UI code; the tools themselves live in the tools module.
using ActiveDrawTool = tools::ToolKind;

/// Changes that wait for the user's decision, seen over the drawing.
struct DraftLook {
    const core::model::Document* drawing{nullptr}; ///< with the changes made; must outlive this
    std::vector<core::model::EntityId> changed{};  ///< new or different there
    std::vector<core::model::EntityId> gone{};     ///< removed there, or how the different ones are now
};

/// How another drawing differs from the one shown (COMPARE).
struct ComparedLook {
    std::shared_ptr<const core::model::Document> other{}; ///< in the layers and units of the one shown
    bool otherIsNewer{true};
    std::vector<core::model::EntityId> onlyHere{};
    std::vector<core::model::EntityId> onlyThere{};
    std::vector<core::model::EntityId> changedHere{};
    std::vector<core::model::EntityId> changedThere{};
    /// Set when neither of the two is the one shown: how a version differs from
    /// the one before. Goes away with Esc or a click in the drawing.
    std::shared_ptr<const core::model::Document> here{};
    core::model::SpaceId spaceOfBoth{};  ///< with `here`: where the objects are in the two
    core::model::SpaceId spaceShown{};   ///< the same place in the drawing shown

    struct Colors {
        QColor there; ///< of what is only in the other drawing
        QColor here;
        QColor changed;
    };
    [[nodiscard]] static Colors colors(bool otherIsNewer);
};

class CanvasWidget final : public QWidget {
    Q_OBJECT

    struct SceneCacheKey {
        std::uintptr_t document{0};
        std::uint64_t documentRevision{0};
        std::uint64_t selectionRevision{0};
        std::uint64_t viewRevision{0};
        QSize size{};
        int dprPercent{100};
        bool gridVisible{true};
        bool gripsShown{false};
        bool lineweightsShown{true};
        bool lockedFaded{true};
        std::uint64_t space{0};
        std::uint64_t activeViewRevision{0};
        std::uint64_t walkRevision{0};
        std::uint64_t editedText{0};
        std::uint32_t shownLook{0};
        bool othersShown{false};
        std::uint64_t hidingRevision{0};
        std::uint64_t look{0};

        bool operator==(const SceneCacheKey&) const = default;
    };
    /// A selected object with its grips, as in the picture.
    struct Marked {
        core::model::EntityId id{};
        core::geometry::BoundingBox area{};
    };
    struct SceneCache {
        QPixmap picture{};
        std::optional<std::vector<Marked>> marked{}; ///< null: too many to follow
        core::geometry::BoundingBox activeView{};    ///< the frame of the sheet view being moved
        Viewport view{}; ///< the one it was drawn in
        std::optional<SceneCacheKey> key{};
        std::chrono::milliseconds cost{0}; ///< how long it took to draw it whole
    };

public:
    /// CONSTRAINTBAR: whether the drawing shows its constraints and the dimensions that set the shape.
    [[nodiscard]] bool constraintsShown() const noexcept { return constraintsShown_; }
    void setConstraintsShown(bool shown) {
        constraintsShown_ = shown;
        update();
    }

    struct DynamicSuggestion {
        QString command;
        QString displayLabel;
        int iconId{0};
        QRectF itemRect{};
    };

    struct GripHandle {
        core::model::EntityId entityId{};
        std::size_t gripIndex{0};
        core::geometry::Vec2 worldPos{};
        /// Set when it changes a parameter of a block, by which it is drawn.
        std::optional<core::model::BlockGrip> block{};
    };

    explicit CanvasWidget(QWidget* parent = nullptr);
    ~CanvasWidget() override = default;

    [[nodiscard]] const Viewport& viewport() const noexcept { return viewport_; }
    /// The same view as before, in the present size of the widget.
    void setViewport(const Viewport& viewport);
    /// How a space, or the model in a view of a sheet, was seen before.
    struct SeenView {
        core::model::SpaceId space{};
        std::optional<core::model::EntityId> view{}; ///< the entered one
        core::model::ViewArea area{}; ///< in the entered view of the model
    };
    /// Of the model, also while a sheet is shown; none when it was not seen yet.
    [[nodiscard]] std::optional<Viewport> modelViewport() const;
    void setModelViewport(const Viewport& viewport);
    /// What is seen of the drawing, kept while another one is shown.
    struct Views {
        Viewport current;
        std::unordered_map<std::uint64_t, Viewport> others; ///< by space
        std::vector<SeenView> seen; ///< for zoomPrevious()
    };
    [[nodiscard]] Views views() const { return {viewport_, otherViews_, seenViews_}; }
    void setViews(Views views);
    /// Whether the middle of the view or its upper left corner stays in place
    /// when the size of the widget changes.
    void setMiddleKept(bool kept) noexcept { middleKept_ = kept; }

    /// The model as seen in a part of the screen beside this widget (ModelPanes).
    struct OtherView {
        Viewport viewport{};
        std::vector<SeenView> seen{};
        SceneCache scene{};
    };
    /// Set while there are such parts.
    void setDivided(bool divided) noexcept { divided_ = divided; }
    /// The drawing with the selection and what the running command shows, as seen there.
    void paintOther(QPainter& painter, OtherView& other);
    void zoomOther(OtherView& other, const QWheelEvent& event);
    void panOther(OtherView& other, const QPointF& delta);
    void zoomOtherToExtents(OtherView& other);
    /// The work moves there; the running command goes on.
    void exchangeView(OtherView& other);

    void setDocumentAndUndoStack(
        core::model::Document* document,
        core::commands::UndoStack* undoStack
    ) noexcept;

    [[nodiscard]] core::geometry::Vec2 screenToWorld(const QPointF& screenPos) const noexcept;
    [[nodiscard]] QPointF worldToScreen(const core::geometry::Vec2& worldPos) const noexcept;

    [[nodiscard]] bool isGridVisible() const noexcept;
    void setGridVisible(bool visible);
    /// LWDISPLAY: draw objects with their lineweights.
    [[nodiscard]] bool areLineweightsShown() const noexcept;
    void setLineweightsShown(bool shown);
    /// The owner shows them.
    void setQuickPropertiesShown(bool shown);
    [[nodiscard]] bool areQuickPropertiesShown() const noexcept { return prefs_.quickProperties; }
    /// Nothing is drawn, dragged or asked for: objects may be selected and that is all.
    [[nodiscard]] bool isResting() const noexcept;
    /// The place of the selected objects on the canvas, in pixels.
    [[nodiscard]] QRect selectedArea() const;
    /// Objects on locked layers are drawn paler.
    [[nodiscard]] bool isLockedFaded() const noexcept { return prefs_.lockedFaded; }
    void setLockedFaded(bool faded);
    [[nodiscard]] const DefaultCanvasColors& defaultColors() const noexcept { return prefs_.colors; }
    void setDefaultColors(const DefaultCanvasColors& colors);
    /// All that the settings change; preferencesChanged() tells about every change.
    [[nodiscard]] CanvasPreferences preferences() const;
    void setPreferences(const CanvasPreferences& preferences);
    /// Of the model, as seen now.
    [[nodiscard]] CanvasColors colors() const;

    [[nodiscard]] bool isOrthoEnabled() const noexcept;
    void setOrthoEnabled(bool enabled);

    [[nodiscard]] bool isPaperSpace() const noexcept;
    /// Shows a layout or the model; each keeps its own zoom.
    void showSpace(core::model::SpaceId space);
    /// After the document changed from outside (undo, removed layout).
    void syncWithDocument();
    /// Lets the wheel and middle button move the model in a sheet view
    /// (double click). leaveSheetView() keeps the result as one undo step.
    bool enterSheetView(core::model::EntityId id);
    void leaveSheetView();
    /// LAYWALK: shows these layers alone, whatever their state; nullopt ends it.
    void walkLayers(std::optional<std::vector<core::model::LayerId>> layers);
    [[nodiscard]] bool isInSheetView() const noexcept { return activeView_.has_value(); }
    /// The entered sheet view, or the only selected object if it is one.
    [[nodiscard]] std::optional<core::model::EntityId> currentSheetView() const;

    [[nodiscard]] ActiveDrawTool activeDrawTool() const noexcept;
    void startDrawTool(ActiveDrawTool tool);
    /// A tool made elsewhere, in place of the active one.
    void startTool(std::unique_ptr<tools::Tool> tool);
    /// Lets the owner of such a tool change what it waits for.
    void updateTool(const std::function<void(tools::Tool&, tools::ToolHost&)>& change);
    /// Commands of scripts, suggested along with the built-in ones.
    struct OwnCommand {
        QString name;
        QString title;
    };
    void setOwnCommands(std::vector<OwnCommand> commands) { ownCommands_ = std::move(commands); }
    /// Offered for what is typed now, the one Enter takes first.
    [[nodiscard]] QStringList suggestedCommands() const;
    /// Tells the shortcut shown next to a suggested command.
    void setCommandKeys(std::function<QString(const QString& command)> keys) { commandKeys_ = std::move(keys); }
    /// Tells what the sides of the gestures are called, asked when they are shown.
    void setGestureTitles(std::function<MouseGestures::Actions()> titles) { gestureTitles_ = std::move(titles); }
    void finishActiveTool();
    void cancelActiveTool();
    /// Undo inside the command that goes on, e.g. of the last point of a line.
    /// False when there is no such thing and the drawing is to be undone.
    bool undoInCommand();
    /// Opens a text on the drawing for editing; false when it is not a text or
    /// its layer is locked.
    bool editText(core::model::EntityId id);
    /// Keeps the text being edited on the drawing, if there is one.
    void finishTextEditing();
    [[nodiscard]] TextEditor* textEditor() const noexcept { return textEditor_; }
    /// The text of TEXT and the like is being typed.
    [[nodiscard]] bool isTypingText() const noexcept;
    /// A word typed while a command waits for objects.
    bool chooseWhileSelecting(const QString& typed);
    enum class PasteMode { AtPoint, AsBlock, InPlace };
    /// PASTECLIP: asks for a point, except InPlace, which keeps the coordinates.
    void pasteFromClipboard(PasteMode mode);

    // For programs that work with commands as the user does.

    /// Puts a question while the running tool, if any, waits; it goes on afterwards.
    void askAside(std::unique_ptr<tools::Tool> question);
    /// The running tool waits for the user to select objects.
    [[nodiscard]] bool isSelectingForTool() const noexcept { return tool_ != nullptr && awaitingToolSelection_; }
    /// The running tool takes whole lines.
    [[nodiscard]] bool takesText() const noexcept { return tool_ != nullptr && !awaitingToolSelection_ && tool_->wantsText(); }
    /// Exactly this point, whatever snapping and the cursor say.
    void givePoint(const core::geometry::Vec2& point);
    /// The object, as if it was pointed at there; without a place, somewhere on it.
    void givePicked(core::model::EntityId id, std::optional<core::geometry::Vec2> at);
    [[nodiscard]] std::optional<core::model::EntityId> objectAt(const core::geometry::Vec2& point) const;
    [[nodiscard]] std::vector<core::model::EntityId> objectsIn(const core::geometry::BoundingBox& window, bool crossing) const;
    void selectAlso(std::span<const core::model::EntityId> ids);

    // Selection & Modify operations (Stage 4)
    [[nodiscard]] std::span<const core::model::EntityId> selectedEntityIds() const noexcept;
    /// Values the tools offer next time: hatch pattern, text height, radius...
    [[nodiscard]] tools::ToolSettings& toolSettings() noexcept { return toolSettings_; }

    /// A picture of the block alone, in the colours it has in this drawing.
    [[nodiscard]] QPixmap blockPreview(const core::model::BlockPtr& block, const QSize& size, qreal devicePixelRatio);
    /// The same of an insert of another drawing.
    [[nodiscard]] QPixmap symbolPreview(
        const core::model::Document& drawing, const core::model::Entity& insert, const QSize& size, qreal devicePixelRatio
    );
    [[nodiscard]] bool isEntitySelected(core::model::EntityId id) const noexcept;
    void clearSelection();
    void selectAll();
    /// Those that can be selected, besides those that are; says whether there were any.
    bool selectToo(std::span<const core::model::EntityId> ids);
    /// Drawings that take that long to draw are shown a little blurred while the wheel turns.
    void setQuickZoomFrom(std::chrono::milliseconds cost) noexcept { quickZoomFrom_ = cost; }
    /// Replaces the selection (QSELECT); objects that no longer exist are skipped.
    void setSelection(std::span<const core::model::EntityId> ids);
    /// Whether selecting an object of a group selects all of it.
    [[nodiscard]] bool selectsWholeGroups() const noexcept { return wholeGroups_; }
    void setSelectsWholeGroups(bool whole) noexcept { wholeGroups_ = whole; }
    void eraseSelection();
    void explodeSelection();
    /// Undoable change of the selected entities' layer/colour, or nullptr when
    /// nothing would change. The caller decides how to push it (e.g. merged
    /// with a change of the current layer into one undo step).
    [[nodiscard]] std::unique_ptr<core::commands::Command> makeSelectionLayerChange(core::model::LayerId layerId);
    [[nodiscard]] std::unique_ptr<core::commands::Command> makeSelectionColorChange(core::model::ColorRgb color);
    [[nodiscard]] std::unique_ptr<core::commands::Command> makeSelectionLinetypeChange(core::model::LinetypeId linetype);
    [[nodiscard]] std::unique_ptr<core::commands::Command> makeSelectionLineweightChange(core::model::Lineweight weight);

    // OSNAP, Grid Snap & Polar Tracking (Stage 6)
    [[nodiscard]] const core::snap::SnapSettings& snapSettings() const noexcept;
    void setSnapSettings(const core::snap::SnapSettings& settings);
    /// For the next point only, whatever is switched on. Clicks that miss such a
    /// point do not count; another choice, or Esc, ends it. Nothing happens when
    /// no point is asked for.
    void snapOnce(tools::SnapFlag flag);
    /// Perpendicular, tangent and parallel need a point to go from, unless the
    /// command can find it later.
    [[nodiscard]] bool canSnapOnce(tools::SnapFlag flag) const;
    [[nodiscard]] bool isOsnapEnabled() const noexcept;
    void setOsnapEnabled(bool enabled);
    [[nodiscard]] bool isGridSnapEnabled() const noexcept;
    void setGridSnapEnabled(bool enabled);
    [[nodiscard]] bool isPolarTrackingEnabled() const noexcept;
    void setPolarTrackingEnabled(bool enabled);
    [[nodiscard]] double polarStepDegrees() const noexcept;
    void setPolarStepDegrees(double degrees);
    /// OTRACK (F11): alignment rays from acquired OSNAP points.
    [[nodiscard]] bool isObjectTrackingEnabled() const noexcept;
    void setObjectTrackingEnabled(bool enabled);
    /// For tests: acquire a point as if the cursor had rested on it.
    void acquireTrackingPoint(const core::geometry::Vec2& point);
    [[nodiscard]] std::span<const core::snap::TrackedPoint> trackingPoints() const noexcept;
    /// For tests: hold a line or arc as if the cursor had rested on it.
    void holdCurve(const core::snap::HeldCurve& curve);

    void panByScreenDelta(double dx, double dy);
    void zoomExtents();
    /// To the very edges, turned as the area is. In an open sheet view it is of the model.
    void showArea(const core::model::ViewArea& area);
    [[nodiscard]] core::model::ViewArea shownArea() const;
    /// A box with a small margin, turned as the view is.
    void showBox(const core::geometry::BoundingBox& box);
    /// So that zoomPrevious() can go back here.
    void rememberView();
    /// False when nothing else was seen.
    bool zoomPrevious();
    /// PAN: the left button moves the view until Esc, Enter or the right button.
    void startPanning();
    [[nodiscard]] bool isPanningByHand() const noexcept { return panHand_; }
    /// Shapes of the model to be seen above it until the next call: an object of a map.
    void setMarked(std::vector<core::model::EntityGeometry> shapes);
    /// REDRAW: everything drawn anew.
    void redraw();
    void zoomTo(const core::geometry::BoundingBox& box);
    /// Of the files of maps that are read and seen.
    [[nodiscard]] core::geometry::BoundingBox mapExtents() const;
    /// Shown until another drawing is set.
    void setDraftLook(std::optional<DraftLook> look);
    /// The same.
    void setComparedLook(std::optional<ComparedLook> look);
    [[nodiscard]] const std::optional<ComparedLook>& comparedLook() const noexcept { return comparedLook_; }
    [[nodiscard]] bool showsComparison() const noexcept { return comparedLook_.has_value(); }
    /// Of two other drawings.
    [[nodiscard]] bool showsPastChange() const noexcept { return comparedLook_ && comparedLook_->here; }
    void rotateView90(int deltaQuarterTurns);
    /// PLAN: makes a direction of the drawing level on the screen. Sheets stay upright.
    void turnView(core::geometry::Angle level);
    /// To how the drawing was left.
    void restoreViewRotation();

    bool handleDynamicKeyPress(QKeyEvent* event);
    /// Command-line text for the running command: coordinates, an option or a
    /// line of text. False when no command can use it.
    bool submitToolInput(const QString& input);
    /// Types for the user, e.g. a result of the calculator; Enter is left to them.
    void typeText(const QString& text);

    /// Points for something beside the running command, which waits meanwhile:
    /// one for every prompt. In an open sheet view they are of the model. `done`
    /// gets none when the user gives up.
    void requestPoints(const QStringList& prompts, std::function<void(const std::vector<core::geometry::Vec2>&)> done);
    /// The same for two corners of a window that is level on the screen; Esc gives
    /// none. A choice typed in place of a corner goes to `chosen` as its English
    /// letter, Enter alone as an empty one.
    void requestWindow(
        const QStringList& prompts, tools::PromptChoices choices, std::function<void(std::optional<core::model::ViewArea>)> done,
        std::function<void(const std::string&)> chosen
    );
    /// One place where the cursor is, without snapping; none when the user gives up.
    void requestPlace(const QString& prompt, std::function<void(std::optional<core::geometry::Vec2>)> done);
    void cancelPointRequest();
    /// The same for one object, also seen through a view of a sheet. A text
    /// being edited is out of the way meanwhile. `done` gets nothing after Esc,
    /// and is not called when something else begins.
    void requestObject(const QString& prompt, std::function<void(std::optional<core::model::EntityId>)> done);

    [[nodiscard]] bool isEditingText() const noexcept { return textEditor_ != nullptr; }
    /// In place of what is selected in the text being edited.
    void insertField(const core::geometry::TextField& field, const std::string& letters);
    /// What the running command asks to choose from; offered while typing.
    /// Letters typed for a command. They are shown beside the cursor unless a
    /// command line shows them; the names they may mean are listed either way.
    void setTypedInput(const QString& text);
    void setTypedInputAtCursor(bool atCursor) { typedAtCursor_ = atCursor; }
    void setPromptOptions(std::vector<PromptOption> options) { promptOptions_ = std::move(options); }

signals:
    /// Another space is shown; its view comes back only after this.
    void spaceShown();
    void repainted();
    /// VPORTS in the model.
    void modelDivisionRequested(std::size_t count, core::model::ViewArrangement arrangement);
    void hiddenObjectsChanged();
    void pastChangeDropped(); ///< by the user
    void preferencesChanged();
    void cursorWorldPositionChanged(double worldX, double worldY);
    void canvasContextMenuRequested(const QPoint& globalPos);
    /// Shift and the right button while a point is asked for.
    void snapMenuRequested(const QPoint& globalPos);
    /// From the label below the view cube or the icon of the axes.
    void ucsMenuRequested(const QPoint& globalPos);
    /// The drawing keeps the new rotation already.
    void viewTurned();
    void dynamicCommandSubmitted(const QString& commandText);
    void consoleMessageRequested(const QString& message);
    /// The right button was drawn to this side of MouseGestures.
    void gestureMade(int side);
    /// G was typed while a command waits for objects.
    void groupRequested();
    /// Just before the running command gets it; empty when it had no use for it.
    void toolInputTyped(const QString& text);
    void typedInputChanged(const QString& text);
    /// Double click on an insert.
    void blockEditRequested(const QString& blockName);
    void tableEditRequested(core::model::EntityId id);
    /// From the editor of texts: a new field, or the one to change.
    void fieldRequested(const core::geometry::TextField& field);
    /// Ctrl and a click on an object that opens something.
    void hyperlinkRequested(core::model::EntityId id);
    void noteRequested(quint64 number);
    /// The running tool is done or was given up.
    void toolEnded(tools::ToolKind kind);
    /// The running tool has got something: a point, a number, a word or Enter.
    void toolStepped();
    /// Esc, or something else that gives up what is under way.
    void givenUp();
    /// The set of selected objects changed (emitted before the next repaint).
    void selectionChanged();

protected:
    void paintEvent(QPaintEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    bool event(QEvent* event) override; ///< Tab is for the fields, not for the focus
    void keyPressEvent(QKeyEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    void drawGrid(QPainter& painter) const;
    /// Those in a part of what is seen, in the coordinates of the drawing.
    void drawEntities(QPainter& painter, const core::geometry::BoundingBox& part) const;
    /// Background, grid and entities from a pixmap, re-rendered only when
    /// the document, selection, view or size changed.
    void drawSceneLayer(QPainter& painter);
    /// The background, the objects and the grips in a part of the canvas.
    void drawScene(QPainter& painter, const QRectF& part) const;
    /// After a pure shift of the view: moves the picture and draws only what came into sight.
    [[nodiscard]] bool shiftScene(const SceneCacheKey& key);
    /// After a change of objects or of the selection only: draws again the part where they are.
    [[nodiscard]] bool patchScene(const SceneCacheKey& key);
    [[nodiscard]] std::optional<std::vector<Marked>> markedNow() const;
    [[nodiscard]] core::geometry::BoundingBox activeViewArea() const;
    /// While the wheel turns and the drawing is slow to draw: the last picture of it, enlarged or reduced.
    [[nodiscard]] bool drawZoomedPicture(QPainter& painter, const SceneCacheKey& key) const;
    void drawHoverHighlight(QPainter& painter) const;
    /// Grip-edit preview and the hovered/active grip (per frame).
    void drawSelectionGrips(QPainter& painter) const;
    /// Plain grips of the visible selected entities (scene cache).
    void drawGrips(QPainter& painter) const;
    void drawGrip(QPainter& painter, const GripHandle& grip, bool hot) const;
    [[nodiscard]] static std::vector<GripHandle> gripsOf(const core::model::Entity& entity);
    /// The parameters of the block being edited, with the frames of their actions.
    void drawBlockParameters(QPainter& painter) const;
    /// The signs of the constraints of the drawing or of the block being edited.
    void drawConstraints(QPainter& painter) const;
    /// A dimension that sets the shape, on the side away from `middle` (on the screen).
    void drawMeasure(QPainter& painter, const core::model::BlockParameter& parameter, const QPointF& middle) const;
    /// The name of such a dimension shown there; empty: none.
    [[nodiscard]] std::string measureAt(const QPointF& screenPos) const;
    void changeGeometry(const core::model::Entity& entity, core::model::EntityGeometry geometry);
    /// The menu of a list of sizes; the chosen row changes the insert.
    void showBlockChoice(const GripHandle& grip, const QPoint& at);
    /// Too many grips would only cover the objects.
    [[nodiscard]] bool hasGrips() const noexcept;
    [[nodiscard]] bool gripsShown() const noexcept;
    void drawSelectionWindow(QPainter& painter) const;
    [[nodiscard]] tools::ToolPreview toolPreview() const;
    void extendStroke(const QPointF& to);
    void finishStroke();
    void drawLeaving(QPainter& painter, const tools::PreviewLeaving& leaving) const;
    void drawActiveToolPreview(QPainter& painter) const;
    void drawDraft(QPainter& painter) const;
    void drawCompared(QPainter& painter);
    void dropPastChange();
    void drawDifferences(QPainter& painter) const;
    void drawPolarTrackingGuide(QPainter& painter) const;
    void drawOsnapMarker(QPainter& painter) const;
    /// A badge being typed into, or with a value that holds.
    void drawFieldBadge(QPainter& painter, const QPointF& screenPos, const QString& text, bool active, bool selected) const;
    [[nodiscard]] static QSizeF dimensionBadgeSize(const QString& text);
    /// The whole view being painted, which may be another than that of this widget.
    [[nodiscard]] QRectF paintedRect() const noexcept { return {QPointF{}, viewport_.screenSize()}; }
    /// `action` works on that view as if it were shown here.
    void inOther(OtherView& other, const std::function<void()>& action);
    [[nodiscard]] double wheelFactor(const QWheelEvent& event) const noexcept;
    /// To the present size of the widget.
    void fitToSize();
    /// Tells where it has put the text.
    QRectF drawDimensionBadge(
        QPainter& painter,
        const QPointF& screenPos,
        const QString& text,
        bool highlightBlue = true
    ) const;

    /// Draws objects as the current space shows them.
    [[nodiscard]] EntityPainter entityPainter() const;
    /// The sheet of the current layout, its margins and shadow.
    void drawSheet(QPainter& painter) const;
    /// The frame and scale of the sheet view whose model is being moved.
    void drawActiveView(QPainter& painter) const;
    void drawPaperSpaceUcsIcon(QPainter& painter) const;
    [[nodiscard]] std::shared_ptr<const core::model::Hyperlink> hyperlinkAt(core::model::EntityId id) const;
    void drawUcsIcon(QPainter& painter) const;
    /// Across and down, of the X axis of the UCS; Y is a quarter turn to the left.
    [[nodiscard]] std::pair<double, double> ucsDirectionOnScreen() const;
    /// Where the icon of the axes stands; in the corner when the origin is not seen.
    [[nodiscard]] QPointF ucsIconPlace() const;
    [[nodiscard]] bool isOnUcsIcon(const QPointF& screen) const;
    [[nodiscard]] QRectF ucsLabelRect() const noexcept;
    [[nodiscard]] QRectF viewCubeFaceRect() const noexcept;
    void drawViewCube(QPainter& painter) const;
    void drawCrosshair(QPainter& painter) const;
    void drawDynamicInput(QPainter& painter);
    void updateDynamicSuggestions();
    void submitDynamicInput();

    /// Where the next point goes: under the cursor, with snapping and typed values.
    [[nodiscard]] core::geometry::Vec2 effectiveTargetWorldPoint() const;
    [[nodiscard]] core::geometry::Vec2 freeTargetWorldPoint() const noexcept;
    /// Length and angle (or width and height) typed over their badges, after Tab.
    bool handleFieldKey(const QKeyEvent& event);
    [[nodiscard]] std::optional<double> fieldValue(std::size_t index) const;
    void dropGrip();
    void placeGrip(const core::geometry::Vec2& at);
    /// The numbers shown while a grip is dragged.
    [[nodiscard]] tools::ToolPreview gripPreview(const core::geometry::Vec2& target) const;
    void drawLabels(QPainter& painter, const std::vector<tools::PreviewLabel>& labels) const;
    void clearFields();
    bool openFields();
    bool handleToolTypedInput(const QString& input);
    /// Keys while the active tool takes free text (TEXT, MTEXT).
    bool handleTextKeyPress(const QKeyEvent& event);
    void setTypedText(const QString& text);
    /// Runs `action` on the active tool and drops the tool once it finishes.
    void withActiveTool(const std::function<void(tools::Tool&, tools::ToolHost&)>& action);
    [[nodiscard]] std::unique_ptr<core::commands::Command> makeSelectionChange(
        const std::function<bool(core::model::Entity&)>& change,
        const char* description
    );

    [[nodiscard]] std::optional<core::model::EntityId> hitTest(
        const core::geometry::Vec2& worldPt, double pickTolWorld, core::model::SpaceId space, bool lockedToo,
        std::span<const core::model::LayerId> hiddenLayers
    ) const;
    /// The object with the grip being dragged at `target`.
    [[nodiscard]] core::model::EntityGeometry withActiveGripAt(const core::model::Entity& entity, const core::geometry::Vec2& target) const;
    /// What is under a point of a sheet, seen through the sheet view there.
    [[nodiscard]] std::optional<tools::ViewPick> pickThroughView(const core::geometry::Vec2& sheetPoint) const;
    [[nodiscard]] std::optional<core::model::EntityId> hitTestEntityAtScreen(
        const QPointF& screenPos, bool lockedToo = false
    ) const;
    /// In the block editor: the place of the list whose grip is there.
    [[nodiscard]] std::optional<core::geometry::Vec2> blockListAt(const QPointF& screenPos) const;
    [[nodiscard]] std::optional<GripHandle> hitTestGripAtScreen(
        const QPointF& screenPos
    ) const;
    void finalizeSelectionWindow(const QPointF& endScreenPos, bool shiftHeld);
    void extendLasso(const QPointF& to);
    void finalizeLasso(bool shiftHeld);
    void selectMatching(
        const core::geometry::BoundingBox& reach, bool isWindow, bool shiftHeld,
        const std::function<bool(const core::model::EntityGeometry&)>& matches
    );
    void pruneInvalidSelections();
    [[nodiscard]] bool canBeSelected(const core::model::Entity& entity) const;
    /// The objects with the rest of their groups, unless that is turned off.
    [[nodiscard]] std::vector<core::model::EntityId> withGroups(std::vector<core::model::EntityId> ids) const;
    [[nodiscard]] bool isPointAcquisitionActive() const noexcept;
    void updateActiveSnap();
    void applySnap(const core::snap::SnapSettings& settings);
    /// How far from the middle of the pick box objects are found, in pixels.
    [[nodiscard]] double pickReach() const noexcept { return prefs_.pickBox / 2.0 + 3.0; }

    [[nodiscard]] QRectF viewCubeHoverZone() const noexcept;
    [[nodiscard]] QRectF rollLeftButtonRect() const noexcept;
    [[nodiscard]] QRectF rollRightButtonRect() const noexcept;

    core::model::Document* document_{nullptr};
    core::commands::UndoStack* undoStack_{nullptr};

    Viewport viewport_{};
    bool middleKept_{false};
    bool divided_{false};
    bool paintsOther_{false};
    CanvasPreferences prefs_{}; ///< but for `snap`, which the snapEngine_ has
    /// After a change of one of them.
    void preferenceSet();
    /// White lines, the cursor and labels are dark: on a sheet or a light background.
    [[nodiscard]] bool isOnLight() const;
    core::model::SpaceId space_{};
    std::unordered_map<std::uint64_t, Viewport> otherViews_{}; ///< of the spaces not shown now
    std::optional<core::model::Entity> activeView_{}; ///< the sheet view with the changes so far
    std::uint64_t activeViewRevision_{0};
    TextEditor* textEditor_{nullptr};
    std::optional<core::model::EntityId> editedText_{}; ///< not drawn meanwhile; none for a new text
    void openTextEditor(const core::geometry::Text& text, std::optional<core::model::EntityId> id);
    void closeTextEditor();
    void keepViewRotation();
    void placeTextEditor();
    std::optional<std::vector<core::model::LayerId>> walkedLayers_{};
    std::uint64_t walkRevision_{0};
    bool isPanning_{false};
    bool cursorInside_{false};
    bool hoveringViewCube_{false};
    QPointF lastMousePos_{};
    QPointF currentMousePos_{};

    class ToolHostAdapter;
    std::unique_ptr<tools::Tool> tool_{};
    tools::ToolSettings toolSettings_{};
    bool awaitingToolSelection_{false};
    /// The tool that waits for the answer to a question asked aside.
    struct Waiting {
        std::unique_ptr<tools::Tool> tool{};
        bool selecting{false};
        tools::PromptChoices choices{};
    };
    std::optional<Waiting> waiting_{};
    std::optional<core::model::EntityId> givenObject_{}; ///< found in place of whatever is under the point
    std::uint64_t reportedSelectionRevision_{0};

    core::model::SelectionSet selection_{};
    bool wholeGroups_{true};

    SceneCache scene_{};
    std::uint64_t sceneLook_{0};
    /// For changes that nothing else in the key tells.
    void drawScenesAnew() noexcept { ++sceneLook_; }
    std::optional<core::model::EntityId> hoveredEntityId_{};
    std::optional<GripHandle> hoveredGrip_{};
    std::optional<GripHandle> activeGrip_{};

    /// What a click of the right button does, once it is known to be one.
    void rightClicked(const QPoint& globalPos, Qt::KeyboardModifiers modifiers);
    [[nodiscard]] bool canBeginGesture(const QMouseEvent& event) const;
    void beginGesture(const QPointF& at);
    void showGesture();
    void endGesture();
    GestureWheel gesture_{};
    std::function<MouseGestures::Actions()> gestureTitles_{};
    MouseGestures::Actions shownTitles_{};
    QTimer* gestureTimer_{nullptr};
    /// Linux asks for the menu at the press of the button, Windows after it is let go.
    std::optional<QPoint> menuWaits_{};
    bool menuUnwanted_{false};

    bool selectionBoxActive_{false};
    QPointF selectionBoxStartScreen_{};
    core::geometry::Vec2 selectionBoxStartWorld_{};
    std::vector<core::geometry::Vec2> lasso_{}; ///< drawn with the button held, in place of the box
    std::vector<core::geometry::Vec2> stroke_{}; ///< across objects, for a tool that takes it; from the press of the button
    std::optional<bool> lassoIsWindow_{};       ///< told by the side it was begun to

    core::snap::SnapEngine snapEngine_{};
    core::snap::SnapResult currentSnap_{};
    std::optional<tools::SnapFlag> onceSnap_{};
    /// The curve given in place of a point.
    std::optional<core::snap::Touch> touch_{};
    [[nodiscard]] bool canTouch(tools::SnapFlag flag) const;
    /// The command wants objects to be tangent to, not points.
    [[nodiscard]] bool asksForTouched() const;
    /// Finds touch_, and shows it as the point under the cursor. False when
    /// other points may be looked for.
    bool updateTouch(const core::geometry::Vec2& rawWorld, double apertureWorld);
    void touchBySettings(const core::geometry::Vec2& rawWorld, double apertureWorld);
    bool snapOnceByWord(const QString& word);
    [[nodiscard]] core::snap::SnapSettings snapNow() const;
    /// True, and says so, when the point under the cursor is not of the kind chosen for it.
    bool missesOnceSnap();
    core::snap::TrackingPoints trackingPoints_{};
    std::optional<core::snap::TrackingHit> trackingHit_{};
    QTimer* acquireTimer_{nullptr};
    std::optional<core::geometry::Vec2> pendingAcquire_{};
    void drawObjectTracking(QPainter& painter) const;
    void updateTracking(const core::geometry::Vec2& rawWorld, double apertureWorld);
    void updateHeldCurves(const core::geometry::Vec2& rawWorld, double apertureWorld);
    /// What the point being set is measured from: the last one, or where the grip was.
    [[nodiscard]] std::optional<core::geometry::Vec2> referencePoint() const;
    std::vector<core::snap::HeldCurve> heldCurves_{};
    std::optional<core::snap::HeldCurve> restingOn_{};
    QTimer* holdTimer_{nullptr};
    /// Runs from the last turn of the wheel until the drawing is drawn sharp.
    QTimer* zoomTimer_{nullptr};
    std::chrono::milliseconds quickZoomFrom_{40};
    mutable bool polarGuideActive_{false};
    mutable double polarGuideAngleDeg_{0.0};
    mutable core::geometry::Vec2 polarGuideBaseWorld_{};

    struct PointRequest {
        QStringList prompts;
        std::vector<core::geometry::Vec2> points; ///< as clicked
        std::function<void(const std::vector<core::geometry::Vec2>&)> done;
        std::function<void(std::optional<core::model::EntityId>)> object{}; ///< in place of points
        std::function<void(const std::string&)> chosen{}; ///< set for the corners of a window
        tools::PromptChoices choices{};
        QString typed{};
    };
    std::optional<PointRequest> request_{};
    void addRequestedPoint();
    void giveUpRequest();
    void showTextEditorAgain();
    [[nodiscard]] bool asksForObject() const noexcept { return request_ && request_->object; }
    /// The corners of a window are where the cursor is: nothing snaps.
    [[nodiscard]] bool asksForWindow() const noexcept { return request_ && request_->chosen; }
    void addWindowCorner();
    /// False when it is none of the choices.
    bool chooseInRequest(const QString& typed);
    bool handleRequestKey(const QKeyEvent& event);
    void drawPointRequest(QPainter& painter) const;

    std::vector<SeenView> seenViews_{}; ///< the newest last
    QElapsedTimer sinceMoved_{};        ///< since the last turn of the wheel or scroll bar
    /// Many small moves one after another count as one.
    void rememberMove();
    bool panHand_{false};
    void endPanning();

    struct PointFields {
        std::array<tools::PreviewField, 2> kinds{}; ///< None: closed
        std::array<QString, 2> texts{};
        core::geometry::Vec2 base{};
        double unit{1.0}; ///< of the length
        std::size_t active{0};
        bool fresh{false}; ///< the next letter replaces the text
    } fields_{};
    bool dynamicInputActive_{false};
    bool typedAtCursor_{true};
    QString dynamicInputText_{};
    QString typedText_{}; ///< the line being typed into a text tool
    mutable GlyphPainter glyphs_{};
    std::optional<DraftLook> draftLook_{};
    std::vector<core::model::EntityGeometry> marked_{};
    void drawMarked(QPainter& painter) const;
    void drawNotes(QPainter& painter) const;
    /// Of those shown now.
    [[nodiscard]] QRectF pinRect(const core::model::Note& note) const;
    /// The number of the note whose pin is there.
    [[nodiscard]] std::optional<std::uint64_t> noteAt(const QPointF& point) const;
    std::optional<ComparedLook> comparedLook_{};
    /// Drawn once for a view: there may be thousands of differences.
    struct ComparedPicture {
        struct Key {
            std::uint64_t document{0};
            std::uint64_t view{0};
            std::uint64_t space{0};
            bool operator==(const Key&) const = default;
        };
        std::optional<Key> key{};
        QPixmap picture{};
    } compared_{};
    int dynamicSelectedIndex_{0};
    std::vector<DynamicSuggestion> dynamicSuggestions_{};
    std::vector<PromptOption> promptOptions_{};
    std::vector<OwnCommand> ownCommands_{};
    std::function<QString(const QString&)> commandKeys_{};
    bool constraintsShown_{true};
    mutable std::vector<std::pair<QRectF, std::string>> measureBadges_{}; ///< as painted last, with their names
};

} // namespace pongocad::ui
