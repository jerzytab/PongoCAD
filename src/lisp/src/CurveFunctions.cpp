// (vlax-curve-...): the part of Visual LISP that is only geometry.

#include "Machine.hpp"

#include <array>

namespace pongocad::lisp {

namespace {

using What = CurveQuestion::What;

Value answered(Machine& m, CurveQuestion question) {
    CurveAnswer answer;
    m.host().withDrawing([&](Drawing& drawing) { answer = drawing.curve(question); });
    if (const auto* number = std::get_if<double>(&answer)) {
        return *number;
    }
    if (const auto* point = std::get_if<Point>(&answer)) {
        return m.fromPoint(*point);
    }
    const auto* yes = std::get_if<bool>(&answer);
    return m.truth(yes != nullptr && *yes);
}

ObjectName objectIn(Machine& m, const Value& value) {
    const auto* name = std::get_if<ObjectName>(&value);
    if (name == nullptr) {
        m.badType("VLA-OBJECT", value);
    }
    return *name;
}

template <What what>
Value ofCurve(Machine& m, Arguments a) { return answered(m, {.object = objectIn(m, a[0]), .what = what}); }
template <What what>
Value atNumber(Machine& m, Arguments a) {
    return isNil(a[1]) ? Value{} : answered(m, {.object = objectIn(m, a[0]), .what = what, .number = m.number(a[1])});
}
template <What what>
Value atPoint(Machine& m, Arguments a) {
    return isNil(a[1]) ? Value{} : answered(m, {.object = objectIn(m, a[0]), .what = what, .point = m.point(a[1])});
}
/// Programs turn names into objects of ActiveX only to ask about curves, and names do for that.
Value same(Machine& m, Arguments a) { return objectIn(m, a[0]); }

constexpr std::array kFunctions{
    Builtin{"VLAX-CURVE-GETSTARTPARAM", 1, 1, ofCurve<What::StartParam>},
    Builtin{"VLAX-CURVE-GETENDPARAM", 1, 1, ofCurve<What::EndParam>},
    Builtin{"VLAX-CURVE-GETSTARTPOINT", 1, 1, ofCurve<What::StartPoint>},
    Builtin{"VLAX-CURVE-GETENDPOINT", 1, 1, ofCurve<What::EndPoint>},
    Builtin{"VLAX-CURVE-GETAREA", 1, 1, ofCurve<What::Area>},
    Builtin{"VLAX-CURVE-ISCLOSED", 1, 1, ofCurve<What::IsClosed>},
    Builtin{"VLAX-CURVE-GETPOINTATPARAM", 2, 2, atNumber<What::PointAtParam>},
    Builtin{"VLAX-CURVE-GETPOINTATDIST", 2, 2, atNumber<What::PointAtDistance>},
    Builtin{"VLAX-CURVE-GETPARAMATDIST", 2, 2, atNumber<What::ParamAtDistance>},
    Builtin{"VLAX-CURVE-GETDISTATPARAM", 2, 2, atNumber<What::DistanceAtParam>},
    Builtin{"VLAX-CURVE-GETFIRSTDERIV", 2, 2, atNumber<What::FirstDerivative>},
    Builtin{"VLAX-CURVE-GETPARAMATPOINT", 2, 2, atPoint<What::ParamAtPoint>},
    Builtin{"VLAX-CURVE-GETDISTATPOINT", 2, 2, atPoint<What::DistanceAtPoint>},
    Builtin{"VLAX-CURVE-GETCLOSESTPOINTTO", 2, 3, atPoint<What::ClosestPoint>},
    Builtin{"VLAX-ENAME->VLA-OBJECT", 1, 1, same},
    Builtin{"VLAX-VLA-OBJECT->ENAME", 1, 1, same},
};

} // namespace

std::span<const Builtin> curveFunctions() { return kFunctions; }

} // namespace pongocad::lisp
