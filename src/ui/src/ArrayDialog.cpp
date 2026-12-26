#include <pongocad/ui/ArrayDialog.hpp>

#include "AngleSpinBox.hpp"
#include "Translated.hpp"

#include <pongocad/core/geometry/BoundingBox.hpp>
#include <pongocad/ui/CadIcons.hpp>
#include <pongocad/ui/Theme.hpp>

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QRadioButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStackedWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <utility>

namespace pongocad::ui {

namespace geo = core::geometry;
using tools::ArrayForm;
using tools::ArrayPick;

namespace {

/// The array of a small rectangle, whatever the objects are.
class ArrayPicture final : public QWidget {
public:
    ArrayPicture(const ArrayForm& form, QWidget* parent) : QWidget{parent}, form_{form} {
        setObjectName(QStringLiteral("arrayPicture"));
        setFixedSize(190, 190);
    }

protected:
    void paintEvent(QPaintEvent* /*event*/) override {
        constexpr int kMostShown = 12; // rows or columns
        auto form = form_.completed();
        geo::Polyline item;
        geo::Vec2 middle;
        geo::BoundingBox world;
        if (form.polar) {
            form.centre = {};
            form.base.reset();
            form.method = ArrayForm::Method::CountAndStep;
            form.count = std::clamp(form.count, 1, 72);
            middle = {-1.0, 0.0};
            const double size = std::clamp(std::abs(form.step) / 180.0, 0.06, 0.24);
            item = geo::Polyline::makeRectangle({-1.0 - size, -size * 0.45}, {-1.0 + size, size * 0.45});
            world = {{-1.3, -1.3}, {1.3, 1.3}};
        } else {
            form.rows = std::clamp(form.rows, 1, kMostShown);
            form.columns = std::clamp(form.columns, 1, kMostShown);
            const auto shown = [](double spacing, int copies, double other) {
                const double size = std::abs(copies > 1 ? spacing : other);
                return size > 0.0 ? size : 1.0;
            };
            const geo::Vec2 cell{
                shown(form.columnSpacing, form.columns, form.rowSpacing), shown(form.rowSpacing, form.rows, form.columnSpacing)
            };
            item = geo::Polyline::makeRectangle({0.0, 0.0}, {cell.x * 0.6, cell.y * 0.4});
            world = item.boundingBox();
        }
        std::vector<geo::Polyline> copies;
        for (const auto& placement : form.placements({}, middle)) {
            copies.push_back(std::get<geo::Polyline>(placement.of(item)));
            world.expandToInclude(copies.back().boundingBox());
        }

        QPainter painter{this};
        painter.setRenderHint(QPainter::Antialiasing);
        painter.fillRect(rect(), QColor{CadPalette::kCanvasBg});
        painter.setPen(QColor{CadPalette::kGray5});
        painter.drawRect(QRectF{rect()}.adjusted(0.5, 0.5, -0.5, -0.5));
        constexpr double kMargin = 18.0;
        const double fit = std::min((width() - 2 * kMargin) / std::max(world.width(), 1e-9), (height() - 2 * kMargin) / std::max(world.height(), 1e-9));
        const auto at = [&](const geo::Vec2& p) {
            return QRectF{rect()}.center() + QPointF{(p.x - world.center().x) * fit, (world.center().y - p.y) * fit};
        };
        const auto draw = [&](const geo::Polyline& shape) {
            QPolygonF polygon;
            for (const auto& vertex : shape.vertices) {
                polygon << at(vertex.position);
            }
            painter.drawPolygon(polygon);
        };
        const auto origin = at({});
        painter.setPen(QPen{QColor{CadPalette::kGray5}, 1.0, Qt::DashLine});
        if (form.polar) {
            painter.drawEllipse(origin, fit, fit);
            painter.setPen(QColor{CadPalette::kTextPrimary});
            painter.drawLine(origin - QPointF{4, 0}, origin + QPointF{4, 0});
            painter.drawLine(origin - QPointF{0, 4}, origin + QPointF{0, 4});
        } else {
            painter.drawLine(QPointF{1, origin.y()}, QPointF{width() - 1.0, origin.y()});
            painter.drawLine(QPointF{origin.x(), 1}, QPointF{origin.x(), height() - 1.0});
        }
        painter.setPen(QColor{CadPalette::kTextMuted});
        std::ranges::for_each(copies, draw);
        painter.setPen(QPen{QColor{CadPalette::kBlueLight}, 2.0});
        draw(item);
    }

private:
    const ArrayForm& form_;
};

QLabel* tipLabel(const QString& text, QWidget* parent) {
    auto* tip = new QLabel{text, parent};
    tip->setWordWrap(true);
    tip->setStyleSheet(Theme::css(QStringLiteral("color: %1;").arg(CadPalette::kTextMuted.name())));
    return tip;
}

QLabel* labelOf(const QString& text, QWidget* field) {
    auto* label = new QLabel{text};
    label->setBuddy(field);
    return label;
}

} // namespace

ArrayDialog::ArrayDialog(
    const core::model::DrawingUnits& units, const core::model::Ucs& ucs, ArrayForm form, std::size_t objects, const geo::Vec2& middle,
    QWidget* parent
)
    : QDialog{parent}, units_{units}, ucs_{ucs}, form_{std::move(form)}, objects_{objects}, middle_{middle} {
    setWindowTitle(tl("Array"));
    auto* layout = new QHBoxLayout{this};
    auto* left = new QVBoxLayout;
    auto* kinds = new QHBoxLayout;
    rectangular_ = new QRadioButton{tl("&Rectangular Array"), this};
    rectangular_->setObjectName(QStringLiteral("arrayRectangular"));
    polar_ = new QRadioButton{tl("&Polar Array"), this};
    polar_->setObjectName(QStringLiteral("arrayPolar"));
    kinds->addWidget(rectangular_);
    kinds->addWidget(polar_);
    left->addLayout(kinds);
    pages_ = new QStackedWidget{this};
    pages_->addWidget(rectangularPage());
    pages_->addWidget(polarPage());
    left->addWidget(pages_, 1);
    problem_ = new QLabel{this};
    problem_->setObjectName(QStringLiteral("arrayProblem"));
    problem_->setWordWrap(true);
    left->addWidget(problem_);
    layout->addLayout(left, 1);
    layout->addWidget(sideColumn());

    (form_.polar ? polar_ : rectangular_)->setChecked(true);
    pages_->setCurrentIndex(form_.polar ? 1 : 0);
    connect(polar_, &QRadioButton::toggled, this, [this](bool on) {
        form_.polar = on;
        pages_->setCurrentIndex(on ? 1 : 0);
        refresh();
    });
    refresh();
}

QPushButton* ArrayDialog::pickButton(ArrayPick pick, const char* name, const QString& tip) {
    auto* button = new QPushButton{this};
    button->setObjectName(QString::fromLatin1(name));
    button->setIcon(CadIcons::icon(pick == ArrayPick::Objects ? CadIconId::SelectAll : CadIconId::PointStyle));
    button->setToolTip(tip);
    button->setAccessibleName(tip);
    button->setAutoDefault(false);
    connect(button, &QPushButton::clicked, this, [this, pick] { leaveFor(pick); });
    return button;
}

void ArrayDialog::leaveFor(ArrayPick pick) {
    pick_ = pick;
    done(kPick);
}

QSpinBox* ArrayDialog::countBox(const char* name, int& value) {
    auto* box = new QSpinBox{this};
    box->setObjectName(QString::fromLatin1(name));
    box->setRange(1, static_cast<int>(tools::kMostArrayed));
    box->setValue(value);
    connect(box, &QSpinBox::valueChanged, this, [this, &value](int v) {
        value = v;
        refresh();
    });
    return box;
}

QDoubleSpinBox* ArrayDialog::lengthBox(const char* name, double& value) {
    auto* box = new QDoubleSpinBox{this};
    box->setObjectName(QString::fromLatin1(name));
    box->setDecimals(4);
    box->setRange(-1e12, 1e12);
    box->setMinimumWidth(120);
    box->setValue(value);
    // A distance from the drawing keeps the digits that the field does not show.
    connect(box, &QDoubleSpinBox::valueChanged, this, [this, &value](double v) {
        value = v;
        refresh();
    });
    return box;
}

QDoubleSpinBox* ArrayDialog::angleBox(const char* name, double& value) {
    auto* box = new AngleSpinBox{units_, AngleSpinBox::Kind::Span, this};
    box->setObjectName(QString::fromLatin1(name));
    box->setValue(value);
    connect(box, &QDoubleSpinBox::valueChanged, this, [this, &value](double v) {
        value = v;
        refresh();
    });
    return box;
}

QWidget* ArrayDialog::rectangularPage() {
    auto* page = new QWidget{this};
    auto* column = new QVBoxLayout{page};
    column->setContentsMargins(0, 0, 0, 0);
    auto* counts = new QHBoxLayout;
    auto* rows = countBox("arrayRows", form_.rows);
    auto* columns = countBox("arrayColumns", form_.columns);
    counts->addWidget(labelOf(tl("Ro&ws:"), rows));
    counts->addWidget(rows, 1);
    counts->addSpacing(12);
    counts->addWidget(labelOf(tl("Col&umns:"), columns));
    counts->addWidget(columns, 1);
    column->addLayout(counts);

    auto* group = new QGroupBox{tl("Offset distance and direction"), page};
    auto* grid = new QGridLayout{group};
    auto* between = lengthBox("arrayRowSpacing", form_.rowSpacing);
    auto* across = lengthBox("arrayColumnSpacing", form_.columnSpacing);
    auto* angle = angleBox("arrayAngle", form_.angle);
    grid->addWidget(labelOf(tl("Row o&ffset:"), between), 0, 0);
    grid->addWidget(between, 0, 1);
    auto* both = pickButton(ArrayPick::Spacings, "arrayPickSpacings", tl("Pick both offsets: two opposite corners of one cell"));
    both->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
    grid->addWidget(both, 0, 2, 2, 1);
    grid->addWidget(pickButton(ArrayPick::RowSpacing, "arrayPickRowSpacing", tl("Pick the row offset")), 0, 3);
    grid->addWidget(labelOf(tl("Colu&mn offset:"), across), 1, 0);
    grid->addWidget(across, 1, 1);
    grid->addWidget(pickButton(ArrayPick::ColumnSpacing, "arrayPickColumnSpacing", tl("Pick the column offset")), 1, 3);
    grid->addWidget(labelOf(tl("&Angle of array:"), angle), 2, 0);
    grid->addWidget(angle, 2, 1);
    grid->addWidget(pickButton(ArrayPick::Angle, "arrayPickAngle", tl("Pick the angle of the array")), 2, 2);
    grid->addWidget(
        tipLabel(tl("If the row offset is negative, rows are added downward. If the column offset is negative, columns are added to the left."), group),
        3, 0, 1, 4
    );
    grid->setColumnStretch(1, 1);
    column->addWidget(group);
    column->addStretch(1);
    return page;
}

QWidget* ArrayDialog::polarPage() {
    auto* page = new QWidget{this};
    auto* column = new QVBoxLayout{page};
    column->setContentsMargins(0, 0, 0, 0);
    double unused = 0.0;
    const auto pointBox = [&](const char* name, geo::Vec2& point, QDoubleSpinBox*& x, QDoubleSpinBox*& y) {
        auto* box = lengthBox(name, unused);
        box->disconnect(this); // read together with the other one
        connect(box, &QDoubleSpinBox::valueChanged, this, [this, &point, &x, &y] {
            readPoint(*x, *y, point);
            refresh();
        });
        return box;
    };
    auto* centre = new QHBoxLayout;
    centreX_ = pointBox("arrayCentreX", form_.centre, centreX_, centreY_);
    centreY_ = pointBox("arrayCentreY", form_.centre, centreX_, centreY_);
    showPoint(*centreX_, *centreY_, form_.centre);
    centre->addWidget(new QLabel{tl("Center point:"), page});
    centre->addWidget(labelOf(QStringLiteral("&X:"), centreX_));
    centre->addWidget(centreX_, 1);
    centre->addWidget(labelOf(QStringLiteral("&Y:"), centreY_));
    centre->addWidget(centreY_, 1);
    centre->addWidget(pickButton(ArrayPick::Centre, "arrayPickCentre", tl("Pick the center point")));
    column->addLayout(centre);

    auto* group = new QGroupBox{tl("Method and values"), page};
    auto* grid = new QGridLayout{group};
    method_ = new QComboBox{group};
    method_->setObjectName(QStringLiteral("arrayMethod"));
    method_->addItems({
        tl("Total number of items & Angle to fill"), tl("Total number of items & Angle between items"),
        tl("Angle to fill & Angle between items")
    });
    method_->setCurrentIndex(static_cast<int>(form_.method));
    grid->addWidget(labelOf(tl("Metho&d:"), method_), 0, 0, 1, 3);
    grid->addWidget(method_, 1, 0, 1, 3);
    count_ = countBox("arrayCount", form_.count);
    count_->setMaximum(static_cast<int>(tools::kMostArrayed) + 2); // room for what is worked out
    fill_ = angleBox("arrayFill", form_.fill);
    step_ = angleBox("arrayStep", form_.step);
    grid->addWidget(labelOf(tl("Total number of &items:"), count_), 2, 0);
    grid->addWidget(count_, 2, 1);
    grid->addWidget(labelOf(tl("Angle to fi&ll:"), fill_), 3, 0);
    grid->addWidget(fill_, 3, 1);
    pickFill_ = pickButton(ArrayPick::Fill, "arrayPickFill", tl("Pick the angle to fill"));
    grid->addWidget(pickFill_, 3, 2);
    grid->addWidget(labelOf(tl("Angle &between items:"), step_), 4, 0);
    grid->addWidget(step_, 4, 1);
    pickStep_ = pickButton(ArrayPick::Step, "arrayPickStep", tl("Pick the angle between items"));
    grid->addWidget(pickStep_, 4, 2);
    grid->addWidget(
        tipLabel(
            units_.clockwise ? tl("A positive angle to fill goes clockwise, a negative one counterclockwise.")
                             : tl("A positive angle to fill goes counterclockwise, a negative one clockwise."), group
        ), 5, 0, 1, 3
    );
    grid->setColumnStretch(1, 1);
    column->addWidget(group);

    auto* last = new QHBoxLayout;
    turnItems_ = new QCheckBox{tl("Ro&tate items as copied"), page};
    turnItems_->setObjectName(QStringLiteral("arrayTurnItems"));
    turnItems_->setChecked(form_.turnItems);
    more_ = new QPushButton{page};
    more_->setObjectName(QStringLiteral("arrayMore"));
    more_->setAutoDefault(false);
    last->addWidget(turnItems_, 1);
    last->addWidget(more_);
    column->addLayout(last);
    column->addWidget(basePart());
    column->addStretch(1);

    connect(method_, &QComboBox::activated, this, &ArrayDialog::methodChosen);
    connect(turnItems_, &QCheckBox::toggled, this, [this](bool on) {
        form_.turnItems = on;
        refresh();
    });
    const auto expand = [this](bool shown) {
        base_->setVisible(shown);
        more_->setText(shown ? tl("L&ess") : tl("Mor&e"));
    };
    connect(more_, &QPushButton::clicked, this, [this, expand] { expand(base_->isHidden()); });
    expand(form_.base.has_value());
    return page;
}

QWidget* ArrayDialog::basePart() {
    base_ = new QGroupBox{tl("Base point of the objects"), this};
    auto* column = new QVBoxLayout{base_};
    baseInMiddle_ = new QCheckBox{tl("In the middle of the objects"), base_};
    baseInMiddle_->setObjectName(QStringLiteral("arrayBaseInMiddle"));
    baseInMiddle_->setChecked(!form_.base);
    column->addWidget(baseInMiddle_);
    auto* row = new QHBoxLayout;
    double unused = 0.0;
    const auto box = [&](const char* name) {
        auto* made = lengthBox(name, unused);
        made->disconnect(this); // read together with the other one
        connect(made, &QDoubleSpinBox::valueChanged, this, [this] {
            geo::Vec2 point;
            readPoint(*baseX_, *baseY_, point);
            form_.base = point;
            refresh();
        });
        return made;
    };
    baseX_ = box("arrayBaseX");
    baseY_ = box("arrayBaseY");
    showPoint(*baseX_, *baseY_, form_.base.value_or(middle_));
    row->addWidget(new QLabel{QStringLiteral("X:"), base_});
    row->addWidget(baseX_, 1);
    row->addWidget(new QLabel{QStringLiteral("Y:"), base_});
    row->addWidget(baseY_, 1);
    pickBase_ = pickButton(ArrayPick::Base, "arrayPickBase", tl("Pick the base point"));
    row->addWidget(pickBase_);
    column->addLayout(row);
    column->addWidget(tipLabel(tl("This point goes around the center when the items are not rotated."), base_));
    connect(baseInMiddle_, &QCheckBox::toggled, this, [this](bool middle) {
        if (middle) {
            showPoint(*baseX_, *baseY_, middle_);
            form_.base.reset();
        } else {
            form_.base = middle_;
        }
        refresh();
    });
    return base_;
}

QWidget* ArrayDialog::sideColumn() {
    auto* side = new QWidget{this};
    auto* column = new QVBoxLayout{side};
    column->setContentsMargins(0, 0, 0, 0);
    auto* choose = pickButton(ArrayPick::Objects, "arrayObjects", tl("Select the objects in the drawing"));
    choose->setText(tl("&Select Objects"));
    column->addWidget(choose);
    auto* count = new QLabel{objects_ == 0 ? tl("No objects selected") : tl("Objects selected: %1").arg(objects_), side};
    count->setObjectName(QStringLiteral("arrayObjectCount"));
    column->addWidget(count);
    picture_ = new ArrayPicture{form_, side};
    column->addWidget(picture_);
    column->addStretch(1);
    const auto add = [&](const QString& text, const char* name) {
        auto* button = new QPushButton{text, side};
        button->setObjectName(QString::fromLatin1(name));
        button->setAutoDefault(false);
        column->addWidget(button);
        return button;
    };
    ok_ = add(QStringLiteral("OK"), "arrayOk");
    ok_->setDefault(true);
    connect(ok_, &QPushButton::clicked, this, &QDialog::accept);
    connect(add(tl("Cancel"), "arrayCancel"), &QPushButton::clicked, this, &QDialog::reject);
    preview_ = add(tl("Pre&view <"), "arrayPreview");
    preview_->setToolTip(tl("Shows the array in the drawing"));
    connect(preview_, &QPushButton::clicked, this, [this] { leaveFor(ArrayPick::Preview); });
    connect(add(tl("&Help"), "arrayHelp"), &QPushButton::clicked, this, &ArrayDialog::helpRequested);
    return side;
}

void ArrayDialog::methodChosen(int index) {
    form_ = form_.completed(); // so that the values stay when another one is to be worked out
    form_.method = static_cast<ArrayForm::Method>(index);
    refresh();
}

void ArrayDialog::readPoint(const QDoubleSpinBox& x, const QDoubleSpinBox& y, geo::Vec2& point) const {
    point = ucs_.toWorld({x.value(), y.value()});
}

void ArrayDialog::showPoint(QDoubleSpinBox& x, QDoubleSpinBox& y, const geo::Vec2& point) const {
    const QSignalBlocker quietX{&x};
    const QSignalBlocker quietY{&y};
    const auto shown = ucs_.fromWorld(point);
    x.setValue(shown.x);
    y.setValue(shown.y);
}

void ArrayDialog::refresh() {
    if (ok_ == nullptr) {
        return; // still being made
    }
    using enum ArrayForm::Method;
    const auto whole = form_.completed();
    const auto show = [](auto* box, auto value, bool given) {
        box->setEnabled(given);
        if (!given) {
            const QSignalBlocker quiet{box};
            box->setValue(value);
        }
    };
    show(count_, whole.count, form_.method != FillAndStep);
    show(fill_, whole.fill, form_.method != CountAndStep);
    show(step_, whole.step, form_.method != CountAndFill);
    pickFill_->setEnabled(fill_->isEnabled());
    pickStep_->setEnabled(step_->isEnabled());
    // Turned objects go around the center whole, so no point of them matters more.
    baseInMiddle_->setEnabled(!form_.turnItems);
    for (QWidget* field : std::initializer_list<QWidget*>{baseX_, baseY_, pickBase_}) {
        field->setEnabled(!form_.turnItems && !baseInMiddle_->isChecked());
    }
    const char* problem = form_.problem(objects_);
    problem_->setText(problem != nullptr ? tl(problem) : QString{});
    ok_->setEnabled(problem == nullptr);
    preview_->setEnabled(problem == nullptr);
    picture_->update();
}

} // namespace pongocad::ui
