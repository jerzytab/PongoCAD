#pragma once

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/geometry/Angle.hpp>
#include <pongocad/core/geometry/Vec2.hpp>
#include <pongocad/core/model/BlockConstraints.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/core/model/Entity.hpp>
#include <pongocad/core/model/Ids.hpp>
#include <pongocad/core/snap/SnapEngine.hpp>
#include <pongocad/core/snap/TouchingLine.hpp>
#include <pongocad/tools/ArrayForm.hpp>
#include <pongocad/tools/Message.hpp>

#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace pongocad::tools {

enum class ToolKind {
    None,
    Line,
    ConstructionLine, ///< XLINE
    Ray,              ///< RAY
    Polyline,
    Rectangle,
    Polygon,
    Circle,
    Arc,
    Point,          ///< one point
    PointMultiple,  ///< points until Enter
    Ellipse,        ///< by the ends of an axis
    EllipseCenter,  ///< by the centre
    EllipseArc,
    Spline,
    RevisionCloud,  ///< REVCLOUD
    Donut,          ///< DONUT
    Multiline,      ///< MLINE
    Wipeout,        ///< WIPEOUT
    TextSingle,
    TextMultiline,
    DefineAttribute, ///< ATTDEF: a text that inserts of the block replace
    Hatch,
    Gradient,       ///< GRADIENT: a hatch of two colours
    Boundary,       ///< BOUNDARY
    MakeRegion,       ///< REGION
    UniteRegions,     ///< UNION
    SubtractRegions,  ///< SUBTRACT
    IntersectRegions, ///< INTERSECT
    InsertBlock,    ///< INSERT
    BlockLength,    ///< BPARAMETER: a length that inserts of the block can have of their own
    BlockTurn,      ///< the same with an angle
    BlockFlip,      ///< the same with a mirror axis
    BlockPlace,     ///< the same with a displacement
    BlockSize,      ///< the same with a width and a height that share a grip
    BlockPolar,     ///< the same with a length that also turns
    BlockAlign,     ///< the same with the line that is laid along other objects
    BlockStretch,   ///< BACTION: what such a length stretches
    BlockMove,      ///< the same for whole objects that move
    BlockArray,     ///< the same for whole objects that are repeated
    BlockScale,     ///< the same for whole objects that grow with it
    Constraint,            ///< GEOMCONSTRAINT: what always holds between objects
    DimensionalConstraint, ///< DIMCONSTRAINT: a dimension they fit themselves to
    AutoConstrain,         ///< AUTOCONSTRAIN
    RemoveConstraints,     ///< DELCONSTRAINT
    BlockListGrip,  ///< BLISTGRIP: where inserts have the grip of a list
    DrawSign,       ///< a line or an outline that looks like InsertSource
    Opening,        ///< a gate that looks like InsertSource, in a fence
    Slope,          ///< SLOPE: strokes between two edges; may look like InsertSource
    Ucs,            ///< UCS
    UcsOrigin,      ///< its options, for the menu
    UcsObject,
    UcsRotate,
    UcsAxisX,
    UcsAxisY,
    UcsView,
    UcsPrevious,
    UcsWorld,
    ObjectSnap,     ///< -OSNAP
    PickDirection,  ///< two points for the zero direction of UNITS
    PickPoint,      ///< a point for a dialog
    PickObjects,    ///< a selection for a dialog
    Distance,         ///< DIST
    Area,             ///< AREA
    MeasureRadius,    ///< MEASURERADIUS
    MeasureAngle,     ///< MEASUREANGLE
    PointCoordinates, ///< ID
    List,             ///< LIST
    MeasureGeometry,  ///< MEASUREGEOM: the measuring ones above together
    DrawOrder,        ///< DRAWORDER
    BringToFront,     ///< BRINGTOFRONT
    SendToBack,       ///< SENDTOBACK
    BringAbove,       ///< BRINGABOVE
    SendBelow,        ///< SENDUNDER
    LayerMakeCurrent, ///< LAYMCUR
    LayerOff,         ///< LAYOFF
    LayerFreeze,      ///< LAYFRZ
    LayerLock,        ///< LAYLCK
    LayerUnlock,      ///< LAYULK
    LayersOn,         ///< LAYON
    LayersThaw,       ///< LAYTHW
    LayerIsolate,     ///< LAYISO
    LayerUnisolate,   ///< LAYUNISO
    ToCurrentLayer,   ///< LAYCUR
    MatchLayer,       ///< LAYMCH
    MergeLayers,      ///< LAYMRG
    DeleteLayers,     ///< LAYDEL
    CopyToLayer,      ///< COPYTOLAYER
    LayerIsolateInView, ///< LAYVPI
    Divide,           ///< DIVIDE: points at even distances, by their number
    Measure,          ///< MEASURE: the same, by the distance
    ClipInsert,       ///< XCLIP: hides a part of an underlay, a block or a picture
    ClipImage,        ///< IMAGECLIP: the same for pictures only
    ClipView,         ///< VPCLIP: another shape of a viewport
    ImageFrames,      ///< IMAGEFRAME
    ReferenceFrames,  ///< XCLIPFRAME
    ImageQuality,
    ImageTransparency,
    AlignImage,       ///< FITIMAGE: fits a picture to two known points
    SheetView,      ///< MVIEW: a window in a layout that shows the model
    Dimension,      ///< kind chosen by the picked object
    DimLinear,
    DimAligned,
    DimRadius,
    DimDiameter,
    DimAngular,
    DimBaseline,
    DimContinue,
    DimArcLength,
    DimOrdinate,
    DimJogged,      ///< radius of an arc whose centre is far away
    QuickDimension, ///< QDIM: a chain along everything selected
    CenterMark,     ///< DIMCENTER
    DimSpace,       ///< equal distances between dimension lines
    DimBreak,       ///< gaps where other objects cross
    DimTextHome,
    DimTextAngle,
    DimTextLeft,
    DimTextCenter,
    DimTextRight,
    DimOblique,     ///< slanted extension lines
    DimUpdate,      ///< to the current style
    DimReassociate, ///< with other points or another circle
    DimDisassociate, ///< follows nothing any more
    Leader,         ///< MLEADER: an arrow with a note
    Table,          ///< TABLE: places ToolSettings::table
    Move,
    Copy,
    Rotate,
    Scale,
    Mirror,
    Offset,
    Erase,
    Trim,
    Extend,
    Lengthen,
    Fillet,
    Chamfer,
    Blend,
    Break,
    BreakAtPoint,
    Join,
    PolylineEdit,
    MultilineEdit,  ///< MLEDIT
    SplineEdit,
    SetByLayer,
    ScaleText,
    JustifyText,
    AlignLeaders,
    AddLeaderLine,
    RemoveLeaderLine,
    CollectLeaders,
    ChangeSpace,
    Group,          ///< GROUP
    Ungroup,        ///< UNGROUP
    AlignObjects,   ///< ALIGN
    AlignTexts,     ///< TEXTALIGN
    HideObjects,    ///< HIDEOBJECTS
    IsolateObjects, ///< ISOLATEOBJECTS
    ShowObjects,    ///< UNISOLATEOBJECTS
    SelectTouching, ///< FS
    Solid,          ///< SOLID
    Stretch,
    MatchProperties,
    Views,         ///< VPORTS: parts of the screen in the model, MVIEW on a sheet
    TwoSheetViews, ///< the same with that number chosen already
    ThreeSheetViews,
    FourSheetViews,
    Array,
    ArrayPreview, ///< of the window of ARRAYCLASSIC
    CopyClip,
    CutClip,
    CopyBase, ///< to the clipboard, with a chosen base point
    Paste,    ///< ToolSettings::pasted
    Script,   ///< a running script; made by the automation module
    LispQuestion ///< of a program in AutoLISP, perhaps while another tool waits for the answer
};

/// Values remembered between tool runs (like AutoCAD's OFFSETDIST).
/// What LAYISO did, for LAYUNISO.
struct LayerIsolation {
    std::vector<core::model::LayerId> hidden{};
    core::model::LayerId active{};       ///< while isolated
    core::model::LayerId activeBefore{};
};

/// A block from outside the drawing, for INSERT and DrawSign.
struct InsertSource {
    /// One insert, on the layer it belongs to; "0" stands for the current one.
    std::shared_ptr<const core::model::Document> drawing;
    double scale{1.0}; ///< on top of ToolSettings::insertScaleX and Y
    double unitMillimetres{0.0}; ///< length of a drawing unit in the terrain, for map signs; 0 otherwise
};

/// How CIRCLE makes one.
enum class CircleWay { CenterRadius, CenterDiameter, TwoPoints, ThreePoints, TwoTangents, ThreeTangents };

/// What ARC asks for, in this order.
enum class ArcWay {
    ThreePoints,
    StartCenterEnd,
    StartCenterAngle,
    StartCenterLength, ///< of the chord
    StartEndAngle,
    StartEndDirection, ///< at the start
    StartEndRadius,
    CenterStartEnd
};

/// What MLEDIT does, in the order of its window.
enum class MultilineEdit {
    ClosedCross,
    ClosedTee,
    Corner,
    CutOne, ///< a gap in one element
    OpenCross,
    OpenTee,
    AddVertex,
    CutAll,
    MergedCross,
    MergedTee,
    DeleteVertex,
    Weld
};

/// How TEXTALIGN spreads texts along the line.
enum class TextSpacing { Kept, Equal, Gap };

struct ToolSettings {
    ArcWay arcWay{ArcWay::ThreePoints};           ///< of the next ARC only
    CircleWay circleWay{CircleWay::CenterRadius}; ///< of the next CIRCLE only
    double circleRadius{0.0};                     ///< of the last one; 0 before the first
    double polylineWidth{0.0};                    ///< of the segments to come
    double joinGap{0.0};                          ///< that PEDIT closes when joining
    double multilineScale{20.0};
    core::model::MultilineAlign multilineAlign{core::model::MultilineAlign::Top};
    MultilineEdit multilineEdit{MultilineEdit::ClosedCross};
    double rectangleRadius{0.0}; ///< of its rounded corners; or
    double rectangleFirst{0.0};  ///< and Second: how much is cut off them
    double rectangleSecond{0.0};
    double rectangleWidth{0.0};  ///< of the line
    double offsetDistance{15.0};
    bool offsetErases{false};         ///< the object it was made from
    bool offsetToCurrentLayer{false}; ///< not to the one of the object
    bool trimAsksForEdges{false};     ///< TRIM and EXTEND: else all objects are edges
    double lengthenDelta{0.0};
    double lengthenPercent{100.0};
    double lengthenTotal{1.0};
    double filletRadius{0.0};
    bool blendSmooth{false}; ///< BLEND keeps the curvature, too
    double chamferFirstDistance{0.0};
    double chamferSecondDistance{0.0};
    double chamferLength{0.0}; ///< along the first object, with chamferAngle
    double chamferAngle{45.0}; ///< degrees, from the first object
    bool chamferByAngle{false};
    bool trimCorners{true};    ///< FILLET and CHAMFER shorten the objects
    double textHeight{2.5};
    TextSpacing textSpacing{TextSpacing::Kept};
    double textGap{5.0};       ///< between the frames
    bool touchingChain{false}; ///< FS goes on from what it found
    std::string hatchPattern{"ANSI31"};
    double hatchScale{1.0};
    double hatchRotation{0.0}; ///< degrees from the X axis of the UCS, as the two below
    core::geometry::HatchGradient gradient{};
    double gradientRotation{0.0}; ///< degrees
    bool boundaryAsRegion{false}; ///< not polylines
    bool boundaryIslands{true};   ///< outlines within the area too
    bool splineByFit{true};    ///< through the points, not pulled by them
    core::geometry::KnotSpacing splineKnots{core::geometry::KnotSpacing::Chord};
    double donutInside{10.0};     ///< diameter
    double donutOutside{20.0};    ///< diameter
    bool wipeoutRectangle{false}; ///< not a polygon
    bool quickBaseline{false};    ///< QDIM: all from one point, not a chain
    double cloudArcLength{0.0}; ///< 0: by the size of the cloud
    bool cloudInward{false};
    int polygonSides{4};
    bool polygonInscribed{true}; ///< in the circle, not around it
    bool cloudPolygon{false};  ///< not a rectangle
    bool cloudFreehand{false}; ///< neither of them
    bool cloudPen{false};      ///< arcs as if drawn with a broad pen
    std::string cloudLayer;    ///< empty: the current one
    std::string insertBlock;   ///< name; empty until one is made or chosen
    std::string insertLook;    ///< of that block; the first one when it has none such
    double insertScaleX{1.0};
    double insertScaleY{1.0};
    double insertRotation{0.0}; ///< degrees
    std::optional<InsertSource> insertSource; ///< in place of insertBlock
    std::string clipReference; ///< name, or file of a picture; the next clipping takes it without asking
    std::optional<double> pickedDirection; ///< by PickDirection; radians
    Message pickPrompt;                    ///< what PickPoint asks
    std::optional<core::geometry::Vec2> pickFrom;    ///< what PickPoint measures from; it ends with it
    std::optional<core::model::RasterImage> pickImage; ///< its frame goes with the cursor of PickPoint; it ends with it
    std::optional<core::geometry::Vec2> pickedPoint; ///< by PickPoint
    bool objectsPicked{false};             ///< PickObjects was not given up
    std::string listing;       ///< what LIST found last
    PromptChoices choices{};   ///< of the last question
    LayerIsolation layerIsolation{};
    int arrayColumns{4};
    int arrayRows{3};
    int arrayCount{6};        ///< with the original
    double arrayAngle{360.0}; ///< degrees
    ArrayForm arrayForm{};    ///< of the window, which offers it the next time
    bool arrayMade{false};    ///< by ArrayPreview
    /// What PASTECLIP places, taken from the clipboard just before.
    std::shared_ptr<const core::model::Document> pasted;
    core::geometry::Vec2 pastedBase{};
    /// What TABLE places; its size and style are offered the next time.
    std::shared_ptr<const core::geometry::Table> table;
};

/// An object of the model pointed at through a sheet view.
struct ViewPick {
    core::model::EntityId view;
    core::model::EntityId object;
};

/// What a tool may do to the outside world. Implemented by the canvas; tests
/// use a fake. Keeps tools free of Qt and of any knowledge of the screen.
class ToolHost {
public:
    virtual ~ToolHost() = default;

    [[nodiscard]] virtual const core::model::Document& document() const = 0;
    [[nodiscard]] virtual std::span<const core::model::EntityId> selection() const = 0;
    /// Executes the command through the undo stack.
    virtual void execute(std::unique_ptr<core::commands::Command> command) = 0;
    /// Takes back the last executed command.
    virtual void undoLast() = 0;
    /// Shows a line on the command line. A question (with ':' at the end) also
    /// tells which choices can be typed now.
    virtual void prompt(const Message& message);
    /// The visible, unlocked entity under a world point, if any.
    [[nodiscard]] virtual std::optional<core::model::EntityId> pickEntity(const core::geometry::Vec2& world) const = 0;
    /// The same, also on locked layers.
    [[nodiscard]] virtual std::optional<core::model::EntityId> pickEntityOnAnyLayer(const core::geometry::Vec2& world) const {
        return pickEntity(world);
    }
    [[nodiscard]] virtual std::optional<ViewPick> pickThroughView(const core::geometry::Vec2& /*sheetPoint*/) const {
        return std::nullopt;
    }
    /// Opens a text on the drawing to be typed; what is typed becomes an object.
    virtual void editText(const core::geometry::Text& text) = 0;
    virtual void clearSelection() = 0;
    /// Selects these instead, without those that cannot be selected.
    virtual void select(std::span<const core::model::EntityId> /*ids*/) {}
    /// Puts them out of sight until showHiddenObjects().
    virtual void hideObjects(std::span<const core::model::EntityId> /*ids*/) {}
    virtual void showHiddenObjects() {}
    /// The direction in the drawing that is level on the screen.
    [[nodiscard]] virtual core::geometry::Angle levelDirection() const { return {}; }
    [[nodiscard]] virtual ToolSettings& settings() = 0;
    [[nodiscard]] virtual core::snap::SnapSettings snapSettings() const { return {}; }
    virtual void setSnapSettings(const core::snap::SnapSettings& /*settings*/) {}
    /// Shows the model in that many parts of the screen.
    virtual void divideModel(std::size_t /*count*/, core::model::ViewArrangement /*arrangement*/) {}
    /// `base` is the point of the objects that PASTECLIP puts under the cursor.
    /// False when the clipboard cannot be written.
    virtual bool copyToClipboard(const core::model::Document& objects, const core::geometry::Vec2& base) = 0;

protected:
    /// `line` is in the language of the program (UTF-8).
    virtual void show(std::string_view line) = 0;
};

enum class TouchUse {
    None,
    LineEnd, ///< of a line, when the user asks for a tangent or a perpendicular
    Objects  ///< nothing but objects to be tangent to
};

/// onNumber() always gets degrees counterclockwise for the last two.
enum class NumberKind {
    Length,    ///< or a count or a factor
    Direction, ///< from the X axis
    Turn
};

enum class PreviewStyle {
    Rubber, ///< the object being drawn
    Ghost,  ///< transformed copies of the selection
    Guide   ///< dashed construction line
};

struct PreviewShape {
    core::model::EntityGeometry geometry;
    PreviewStyle style{PreviewStyle::Rubber};
};

/// A value of the next point that can be typed over the badge showing it.
enum class PreviewField { None, Length, Angle, Width, Height, Turn };

/// A dimension badge drawn at worldToScreen(anchor) + (offsetX, offsetY) px.
struct PreviewLabel {
    core::geometry::Vec2 anchor;
    double offsetX{0.0};
    double offsetY{0.0};
    std::string text;
    bool highlight{true};
    PreviewField field{PreviewField::None}; ///< Length, maybe with Angle; Width and Height; or Turn
};

/// A size shown by MEASUREGEOM, with everything but its points in pixels.
struct PreviewMeasure {
    enum class Kind {
        Distance,  ///< a line from `a` to `b`, across the place pointed at
        Edge,      ///< a dimension of the edge from `a` to `b`, on the side away from `c`
        Radius,    ///< from the centre `a` to `b` on the curve
        Angle,     ///< at `a`, between the directions `b` and `c`
        RightAngle ///< the same, shown as a square without a number
    };
    Kind kind{Kind::Distance};
    core::geometry::Vec2 a{};
    core::geometry::Vec2 b{};
    core::geometry::Vec2 c{};
    std::string text{};
};

/// An object that a click cuts: the rest of it goes away.
struct PreviewLeaving {
    core::model::EntityId id;
    std::vector<core::model::EntityGeometry> stays;
};

struct ToolPreview {
    std::vector<PreviewLeaving> leaving{};
    std::vector<PreviewShape> shapes;
    std::vector<PreviewLabel> labels;
    std::vector<PreviewMeasure> measures{};
    core::geometry::Vec2 fieldBase{}; ///< what the fields are measured from
    double fieldUnit{1.0};            ///< how long 1 in the length field is
};

/// An interactive drawing or editing command as a small state machine.
///
/// The canvas feeds it points (clicks or typed coordinates), numbers and
/// keywords, asks it for a preview, and drops it once isFinished().
class Tool {
public:
    virtual ~Tool() = default;

    [[nodiscard]] virtual ToolKind kind() const noexcept = 0;

    /// Tools that act on the selection wait until objects are selected;
    /// start() is called once a selection exists.
    [[nodiscard]] virtual bool requiresSelection() const noexcept;
    /// True when, after start(), the tool wants another set of objects: the user
    /// selects it like the first one and start() is called again.
    [[nodiscard]] virtual bool wantsMoreObjects() const noexcept;
    /// Enter without a selection is an answer, too.
    [[nodiscard]] virtual bool acceptsNoObjects() const noexcept { return false; }
    /// Whether onMove() is to be called.
    [[nodiscard]] virtual bool followsCursor() const noexcept { return false; }
    virtual void onMove(const core::geometry::Vec2& /*point*/) {}
    /// Whether keywords may be typed while the user selects those objects.
    [[nodiscard]] virtual bool choosesWhileSelecting() const noexcept { return false; }
    virtual void start(ToolHost& host);

    virtual void onPoint(ToolHost& host, const core::geometry::Vec2& point) = 0;
    /// Whether onTouch() may get a curve in place of the next point: where
    /// exactly it is touched is found later.
    [[nodiscard]] virtual TouchUse touchUse() const noexcept { return TouchUse::None; }
    virtual void onTouch(ToolHost& /*host*/, const core::snap::Touch& /*touch*/) {}
    /// Whether dragging with the button held goes to onStroke() now. A click is then taken when the button is let go.
    [[nodiscard]] virtual bool takesStrokes() const noexcept { return false; }
    virtual void onStroke(ToolHost& /*host*/, std::span<const core::geometry::Vec2> /*stroke*/) {}
    /// What it would do.
    [[nodiscard]] virtual ToolPreview strokePreview(
        const core::model::Document& /*document*/, std::span<const core::geometry::Vec2> /*stroke*/
    ) const {
        return {};
    }
    /// A typed number (length, radius, angle, factor, distance). `cursor` is
    /// the current target point, used for direction. Returns false if the
    /// number means nothing to the tool in its current state.
    virtual bool onNumber(ToolHost& host, double value, const core::geometry::Vec2& cursor);
    virtual bool onKeyword(ToolHost& host, std::string_view keyword);

    /// True while the tool takes free text: every printable key belongs to it
    /// (case and spaces kept) and Enter sends the line through onText().
    [[nodiscard]] virtual bool wantsText() const noexcept;
    /// False when the console shows the line being typed instead of the preview.
    [[nodiscard]] virtual bool showsTypedText() const noexcept;
    /// The line typed so far, for the preview.
    virtual void onTextChanged(std::string_view typed);
    /// A finished line (UTF-8); an empty one completes the text.
    virtual void onText(ToolHost& host, std::string_view line);

    /// Enter: completes the command.
    virtual void finish(ToolHost& host);
    /// Esc: abandons the command.
    virtual void cancel(ToolHost& host);

    /// False while the tool expects an object pick rather than a point
    /// (cursor shows the pickbox, snapping is off).
    [[nodiscard]] virtual bool acquiresPoints() const noexcept;
    /// What a typed number means now; decides how the units of the drawing apply.
    [[nodiscard]] virtual NumberKind numberKind() const noexcept;
    /// Typed "x,y" is relative to lastPoint() (as if prefixed with '@').
    [[nodiscard]] virtual bool treatsPairAsRelative() const noexcept;
    /// Base for Ortho and polar tracking.
    [[nodiscard]] virtual std::optional<core::geometry::Vec2> trackingBase() const noexcept;

    /// Rubber-band shapes and dimension labels for the cursor at `target`.
    [[nodiscard]] virtual ToolPreview preview(
        const core::model::Document& document,
        std::span<const core::model::EntityId> selection,
        const core::geometry::Vec2& target
    ) const;

    [[nodiscard]] std::optional<core::geometry::Vec2> lastPoint() const noexcept;
    /// How far from the cursor an object still counts as pointed at; changes with the view.
    void setPickReach(double world) noexcept { pickReach_ = world; }
    /// The object under the cursor that could be picked.
    void setPointedEntity(std::optional<core::model::EntityId> id) noexcept { pointedEntity_ = id; }
    /// What a click would give to onTouch() now; for the preview.
    void setPointedTouch(std::optional<core::snap::Touch> touch) { pointedTouch_ = std::move(touch); }
    [[nodiscard]] bool isFinished() const noexcept;

protected:
    void markFinished() noexcept;
    [[nodiscard]] double pickReach() const noexcept { return pickReach_; }
    [[nodiscard]] std::optional<core::model::EntityId> pointedEntity() const noexcept { return pointedEntity_; }
    [[nodiscard]] const std::optional<core::snap::Touch>& pointedTouch() const noexcept { return pointedTouch_; }

    std::vector<core::geometry::Vec2> points_;

private:
    bool finished_{false};
    double pickReach_{0.0};
    std::optional<core::model::EntityId> pointedEntity_{};
    std::optional<core::snap::Touch> pointedTouch_{};
};

[[nodiscard]] std::unique_ptr<Tool> makeTool(ToolKind kind);
/// GEOMCONSTRAINT and DIMCONSTRAINT; nullopt: ask for the kind.
[[nodiscard]] std::unique_ptr<Tool> makeConstraintTool(std::optional<core::model::ConstraintKind> what);
[[nodiscard]] std::unique_ptr<Tool> makeMeasureTool(std::optional<core::model::MeasureKind> what);
/// Asks for another value or formula of the dimension of that name.
[[nodiscard]] std::unique_ptr<Tool> makeMeasureValueTool(std::string name);

} // namespace pongocad::tools
