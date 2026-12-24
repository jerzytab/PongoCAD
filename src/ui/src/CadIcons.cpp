#include <microcad/ui/CadIcons.hpp>

#include <QFont>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPixmap>
#include <QPolygonF>
#include <QString>
#include <QSvgRenderer>

namespace microcad::ui {

namespace {

constexpr QColor kGeomWhite{0xce, 0xd0, 0xd6};
constexpr QColor kGeomShadow{0xce, 0xd0, 0xd6};
constexpr QColor kPaperFill{0x2b, 0x2d, 0x30};
constexpr QColor kPaperBorder{0xce, 0xd0, 0xd6};
constexpr QColor kAccentCyan{0x54, 0x8a, 0xf7};
constexpr QColor kAccentBlue{0x54, 0x8a, 0xf7};
constexpr QColor kAccentGold{0xf2, 0xc5, 0x5c};
constexpr QColor kAccentRed{0xdb, 0x5c, 0x5c};
constexpr QColor kAccentGreen{0x5f, 0xb8, 0x65};

void drawVertex(QPainter& p, double x, double y, const QColor& fill = kAccentBlue) {
    p.save();
    p.setPen(QPen{QColor{0xce, 0xd0, 0xd6}, 0.7});
    p.setBrush(fill);
    p.drawRect(QRectF{x - 1.8, y - 1.8, 3.6, 3.6});
    p.restore();
}

void drawContrastedLine(
    QPainter& p,
    QPointF a,
    QPointF b,
    const QColor& color = kGeomWhite,
    double width = 1.3
) {
    p.save();
    p.setPen(QPen{color, width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin});
    p.drawLine(a, b);
    p.restore();
}

void drawPaperSheet(QPainter& p, double x, double y, double w, double h) {
    p.save();
    QPolygonF poly;
    poly << QPointF{x, y}
         << QPointF{x + w - 3.5, y}
         << QPointF{x + w, y + 3.5}
         << QPointF{x + w, y + h}
         << QPointF{x, y + h};
    p.setPen(QPen{kPaperBorder, 1.1});
    p.setBrush(kPaperFill);
    p.drawPolygon(poly);
    p.drawLine(QPointF{x + w - 3.5, y}, QPointF{x + w - 3.5, y + 3.5});
    p.drawLine(QPointF{x + w - 3.5, y + 3.5}, QPointF{x + w, y + 3.5});
    p.restore();
}

void drawLayerStackBase(QPainter& p) {
    auto drawPlane = [&](double yOffset, const QColor& fill) {
        p.setPen(QPen{kGeomShadow, 1.0});
        p.setBrush(fill);
        p.drawPolygon(QPolygonF{
            QPointF{2.5, yOffset},
            QPointF{9.5, yOffset - 3.0},
            QPointF{16.5, yOffset},
            QPointF{9.5, yOffset + 3.0}
        });
    };
    drawPlane(12.5, QColor{0x39, 0x3b, 0x40});
    drawPlane(8.0, kPaperFill);
}

void drawFileBadge(QPainter& p, const QString& badgeText, const QColor& badgeColor) {
    drawPaperSheet(p, 4.0, 2.0, 12.0, 15.0);
    p.save();
    p.setPen(QPen{kAccentBlue, 1.5, Qt::SolidLine, Qt::RoundCap});
    p.drawLine(QPointF{2.0, 6.0}, QPointF{8.0, 6.0});
    p.drawLine(QPointF{6.0, 4.0}, QPointF{8.0, 6.0});
    p.drawLine(QPointF{6.0, 8.0}, QPointF{8.0, 6.0});

    QRectF badgeRect{3.0, 11.0, 14.0, 6.5};
    p.setPen(Qt::NoPen);
    p.setBrush(badgeColor);
    p.drawRoundedRect(badgeRect, 1.0, 1.0);

    QFont f = p.font();
    f.setPixelSize(6);
    f.setBold(true);
    p.setFont(f);
    p.setPen(Qt::white);
    p.drawText(badgeRect, Qt::AlignCenter, badgeText);
    p.restore();
}

// Ids drawn as SVG files in icons/cad/ (16 px grid). Others are painted below.
const char* svgIconName(CadIconId id) {
    switch (id) {
        case CadIconId::PropLineweightDefault: return "prop-lineweight";
        case CadIconId::DrawLine: return "draw-line";
        case CadIconId::DrawXLine: return "draw-xline";
        case CadIconId::DrawPolyline: return "draw-polyline";
        case CadIconId::DrawPolygon: return "draw-polygon";
        case CadIconId::DrawRectangle: return "draw-rectangle";
        case CadIconId::DrawArc: return "draw-arc";
        case CadIconId::DrawCircle: return "draw-circle";
        case CadIconId::DrawRevCloud: return "draw-revcloud";
        case CadIconId::DrawSpline: return "draw-spline";
        case CadIconId::DrawEllipse: return "draw-ellipse";
        case CadIconId::DrawEllipseArc: return "draw-ellipse-arc";
        case CadIconId::DrawInsertBlock: return "draw-insert-block";
        case CadIconId::DrawMakeBlock: return "draw-make-block";
        case CadIconId::Library: return "library";
        case CadIconId::NamedUcs: return "ucs-named";
        case CadIconId::UcsNew: return "ucs-new";
        case CadIconId::UcsPlan: return "ucs-plan";
        case CadIconId::UcsWorld: return "ucs-world";
        case CadIconId::UcsPrevious: return "ucs-previous";
        case CadIconId::UcsObject: return "ucs-object";
        case CadIconId::UcsView: return "ucs-view";
        case CadIconId::UcsOrigin: return "ucs-origin";
        case CadIconId::UcsAxisX: return "ucs-axis-x";
        case CadIconId::UcsAxisY: return "ucs-axis-y";
        case CadIconId::UcsAngle: return "ucs-angle";
        case CadIconId::UcsSave: return "ucs-save";
        case CadIconId::Chat: return "chat";
        case CadIconId::ChatNew: return "chat-new";
        case CadIconId::PanelClose: return "panel-close";
        case CadIconId::PanelDock: return "panel-dock";
        case CadIconId::PanelUndock: return "panel-undock";
        case CadIconId::ChatSend: return "chat-send";
        case CadIconId::ChatStop: return "chat-stop";
        case CadIconId::Marketplace: return "marketplace";
        case CadIconId::FileDrawing: return "file-drawing";
        case CadIconId::FileDxf: return "file-dxf";
        case CadIconId::FilePdf: return "file-pdf";
        case CadIconId::FileImport: return "file-import";
        case CadIconId::FileExport: return "file-export";
        case CadIconId::FileSheets: return "file-sheets";
        case CadIconId::FileClose: return "file-close";
        case CadIconId::FilePurge: return "file-purge";
        case CadIconId::FileCloseAll: return "file-close-all";
        case CadIconId::Package: return "package";
        case CadIconId::PackageAll: return "package-all";
        case CadIconId::PackageInstalled: return "package-installed";
        case CadIconId::PackageUpdate: return "package-update";
        case CadIconId::PackageFile: return "package-file";
        case CadIconId::DrawPoint: return "draw-point";
        case CadIconId::DrawSlope: return "draw-slope";
        case CadIconId::DimLinear: return "dim-linear";
        case CadIconId::DimAligned: return "dim-aligned";
        case CadIconId::DimRadius: return "dim-radius";
        case CadIconId::DimDiameter: return "dim-diameter";
        case CadIconId::DimAngular: return "dim-angular";
        case CadIconId::DimBaseline: return "dim-baseline";
        case CadIconId::DimContinue: return "dim-continue";
        case CadIconId::DimStyle: return "dim-style";
        case CadIconId::DrawHatch: return "draw-hatch";
        case CadIconId::DrawGradient: return "draw-gradient";
        case CadIconId::DrawRegion: return "draw-region";
        case CadIconId::DrawTable: return "draw-table";
        case CadIconId::DrawMText: return "draw-mtext";
        case CadIconId::DrawField: return "draw-field";
        case CadIconId::ModErase: return "mod-erase";
        case CadIconId::ModCopy: return "mod-copy";
        case CadIconId::ModMirror: return "mod-mirror";
        case CadIconId::ModOffset: return "mod-offset";
        case CadIconId::ModArray: return "mod-array";
        case CadIconId::ModMove: return "mod-move";
        case CadIconId::ModRotate: return "mod-rotate";
        case CadIconId::ModScale: return "mod-scale";
        case CadIconId::ModStretch: return "mod-stretch";
        case CadIconId::ModTrim: return "mod-trim";
        case CadIconId::ModExtend: return "mod-extend";
        case CadIconId::ModLengthen: return "mod-lengthen";
        case CadIconId::ModBreakAtPoint: return "mod-break-at-point";
        case CadIconId::ModBreak: return "mod-break";
        case CadIconId::ModJoin: return "mod-join";
        case CadIconId::ModPolyline: return "mod-polyline";
        case CadIconId::ModChamfer: return "mod-chamfer";
        case CadIconId::ModFillet: return "mod-fillet";
        case CadIconId::ModBlend: return "mod-blend";
        case CadIconId::ModExplode: return "mod-explode";
        case CadIconId::OsnapEndpoint: return "osnap-endpoint";
        case CadIconId::OsnapMidpoint: return "osnap-midpoint";
        case CadIconId::OsnapCenter: return "osnap-center";
        case CadIconId::OsnapGeometricCenter: return "osnap-geometric-center";
        case CadIconId::OsnapNode: return "osnap-node";
        case CadIconId::OsnapQuadrant: return "osnap-quadrant";
        case CadIconId::OsnapIntersection: return "osnap-intersection";
        case CadIconId::OsnapExtension: return "osnap-extension";
        case CadIconId::OsnapInsertion: return "osnap-insertion";
        case CadIconId::OsnapPerpendicular: return "osnap-perpendicular";
        case CadIconId::OsnapTangent: return "osnap-tangent";
        case CadIconId::OsnapNearest: return "osnap-nearest";
        case CadIconId::OsnapApparentIntersection: return "osnap-apparent-intersection";
        case CadIconId::OsnapParallel: return "osnap-parallel";
        default: return nullptr;
    }
}

// Disabled look: the same drawing at a third of its opacity. Qt's automatic
// grey version is barely different from our light-on-dark icons.
QPixmap dimmed(const QPixmap& source) {
    QPixmap out{source.size()};
    out.setDevicePixelRatio(source.devicePixelRatio());
    out.fill(Qt::transparent);
    QPainter painter{&out};
    painter.setOpacity(0.32);
    painter.drawPixmap(0, 0, source);
    return out;
}

QIcon withDisabledMode(QIcon icon, const QPixmap& pix) {
    icon.addPixmap(dimmed(pix), QIcon::Disabled);
    return icon;
}

// Renders the SVG at 1x and 2x so the icon stays sharp on HiDPI screens.
// Returns a null icon when the resource is missing or invalid.
QIcon svgIcon(const char* name, int size) {
    QSvgRenderer renderer{QStringLiteral(":/icons/cad/%1.svg").arg(QLatin1String{name})};
    if (!renderer.isValid()) {
        return {};
    }
    QIcon result;
    for (const int scale : {1, 2}) {
        QPixmap pix{size * scale, size * scale};
        pix.fill(Qt::transparent);
        QPainter painter{&pix};
        renderer.render(&painter);
        painter.end();
        pix.setDevicePixelRatio(scale);
        result.addPixmap(pix);
        result.addPixmap(dimmed(pix), QIcon::Disabled);
    }
    return result;
}

} // namespace

QIcon CadIcons::icon(CadIconId id, int size) {
    if (id == CadIconId::AppLogoA) {
        QIcon logo;
        for (const int side : {16, 24, 48, 256}) {
            logo.addFile(QStringLiteral(":/icons/logo/microcad_%1.png").arg(side), QSize{side, side});
        }
        return logo;
    }
    if (const char* name = svgIconName(id)) {
        if (QIcon svg = svgIcon(name, size); !svg.isNull()) {
            return svg;
        }
    }

    QPixmap pix{size, size};
    pix.fill(Qt::transparent);

    QPainter p{&pix};
    p.setRenderHint(QPainter::Antialiasing, true);
    p.scale(static_cast<double>(size) / 20.0, static_cast<double>(size) / 20.0);

    const QPen geomPen{kGeomWhite, 1.3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin};
    const QPen shadowPen{QColor{Qt::transparent}, 2.7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin};
    const QPen cyanPen{kAccentCyan, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin};

    switch (id) {
        case CadIconId::NewFile: {
            drawPaperSheet(p, 4.0, 2.5, 12.0, 15.0);
            break;
        }
        case CadIconId::OpenFile: {
            p.setPen(QPen{QColor{0xf2, 0xc5, 0x5c}, 1.1});
            p.setBrush(QColor{0xf2, 0xc5, 0x5c});
            p.drawPolygon(QPolygonF{
                QPointF{2.5, 5.5}, QPointF{7.5, 5.5}, QPointF{9.0, 7.0},
                QPointF{16.5, 7.0}, QPointF{16.5, 16.0}, QPointF{2.5, 16.0}
            });
            p.setBrush(QColor{0xf2, 0xc5, 0x5c});
            p.drawPolygon(QPolygonF{
                QPointF{2.5, 16.0}, QPointF{4.5, 9.5}, QPointF{18.0, 9.5}, QPointF{16.5, 16.0}
            });
            break;
        }
        case CadIconId::SaveFile:
        case CadIconId::SaveAsFile: {
            p.setPen(QPen{QColor{0xce, 0xd0, 0xd6}, 1.1});
            p.setBrush(QColor{0x54, 0x8a, 0xf7});
            p.drawRoundedRect(QRectF{3.0, 3.0, 14.0, 14.0}, 1.5, 1.5);
            p.setBrush(kPaperFill);
            p.drawRect(QRectF{5.5, 3.0, 9.0, 5.5});
            p.drawRect(QRectF{5.0, 11.0, 10.0, 6.0});
            if (id == CadIconId::SaveAsFile) {
                p.setPen(QPen{QColor{0xe0, 0x88, 0x55}, 1.0});
                p.setBrush(kAccentGold);
                p.drawPolygon(QPolygonF{
                    QPointF{11.0, 16.0}, QPointF{16.5, 10.5}, QPointF{18.5, 12.5}, QPointF{13.0, 18.0}
                });
            }
            break;
        }
        case CadIconId::PlotPrint:
        case CadIconId::PlotterMgr: {
            drawPaperSheet(p, 6.0, 2.0, 8.0, 6.0);
            p.setPen(QPen{kPaperBorder, 1.1});
            p.setBrush(QColor{0x43, 0x45, 0x4a});
            p.drawRoundedRect(QRectF{3.0, 7.5, 14.0, 6.5}, 1.5, 1.5);
            p.setBrush(kPaperFill);
            p.drawRect(QRectF{5.5, 12.0, 9.0, 5.5});
            break;
        }
        case CadIconId::PrintPreview: {
            drawPaperSheet(p, 3.5, 2.5, 11.0, 14.0);
            p.setPen(QPen{kAccentBlue, 1.5});
            p.setBrush(QColor{0x54, 0x8a, 0xf7, 160});
            p.drawEllipse(QPointF{12.5, 12.0}, 3.8, 3.8);
            p.setPen(QPen{kGeomShadow, 2.0, Qt::SolidLine, Qt::RoundCap});
            p.drawLine(QPointF{15.2, 14.8}, QPointF{18.0, 17.5});
            break;
        }
        case CadIconId::Publish:
        case CadIconId::PublishDetails:
        case CadIconId::PublishWeb: {
            drawPaperSheet(p, 3.5, 2.5, 11.0, 14.0);
            p.setPen(QPen{kAccentBlue, 1.6, Qt::SolidLine, Qt::RoundCap});
            p.drawLine(QPointF{9.0, 13.0}, QPointF{16.5, 13.0});
            p.drawLine(QPointF{13.5, 10.5}, QPointF{16.5, 13.0});
            p.drawLine(QPointF{13.5, 15.5}, QPointF{16.5, 13.0});
            break;
        }
        case CadIconId::MarkupSet: {
            drawPaperSheet(p, 4.5, 3.0, 11.5, 14.0);
            p.setPen(Qt::NoPen);
            p.setBrush(kAccentGold);
            p.drawRect(QRectF{3.0, 2.5, 5.5, 5.5});
            break;
        }
        case CadIconId::ETransmit:
        case CadIconId::GeoLocation: {
            p.setPen(QPen{kAccentBlue, 1.2});
            p.setBrush(QColor{0x54, 0x8a, 0xf7});
            p.drawEllipse(QPointF{10.0, 10.0}, 6.5, 6.5);
            p.setBrush(kAccentGreen);
            p.drawEllipse(QPointF{8.5, 8.5}, 3.0, 2.2);
            p.drawEllipse(QPointF{12.0, 12.0}, 2.5, 2.0);
            break;
        }
        case CadIconId::ExportFile:
        case CadIconId::ExportLayout: {
            drawPaperSheet(p, 3.5, 2.5, 11.5, 14.5);
            p.setPen(QPen{kAccentBlue, 1.8, Qt::SolidLine, Qt::RoundCap});
            p.drawLine(QPointF{8.0, 12.0}, QPointF{16.5, 12.0});
            p.drawLine(QPointF{13.5, 9.5}, QPointF{16.5, 12.0});
            p.drawLine(QPointF{13.5, 14.5}, QPointF{16.5, 12.0});
            break;
        }
        case CadIconId::PageSetup:
        case CadIconId::PlotStyleMgr:
        case CadIconId::DrawingProps:
        case CadIconId::LayerProps:
        case CadIconId::LayerStateMgr: {
            drawPaperSheet(p, 3.5, 2.5, 12.0, 14.5);
            p.setPen(QPen{kAccentBlue, 1.2});
            p.drawLine(QPointF{6.0, 7.0}, QPointF{13.0, 7.0});
            p.drawLine(QPointF{6.0, 10.0}, QPointF{13.0, 10.0});
            p.drawLine(QPointF{6.0, 13.0}, QPointF{11.0, 13.0});
            break;
        }
        case CadIconId::LayerWalk: {
            drawLayerStackBase(p);
            p.setPen(QPen{kAccentGold, 1.4, Qt::SolidLine, Qt::RoundCap});
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(QPointF{13.5, 13.0}, 3.0, 3.0);
            p.drawLine(QPointF{15.8, 15.3}, QPointF{18.0, 17.5});
            break;
        }
        case CadIconId::LayerCopyObjects: {
            drawLayerStackBase(p);
            p.setPen(QPen{kAccentCyan, 1.2});
            p.setBrush(kGeomShadow);
            p.drawRect(QRectF{11.0, 10.5, 4.5, 4.5});
            p.drawRect(QRectF{13.5, 13.0, 4.5, 4.5});
            break;
        }
        case CadIconId::LayerMerge: {
            drawLayerStackBase(p);
            p.setPen(QPen{kAccentGold, 1.5, Qt::SolidLine, Qt::RoundCap});
            p.drawLine(QPointF{14.5, 10.5}, QPointF{14.5, 17.5});
            p.drawLine(QPointF{12.0, 15.0}, QPointF{14.5, 17.5});
            p.drawLine(QPointF{17.0, 15.0}, QPointF{14.5, 17.5});
            break;
        }
        case CadIconId::LayerMatch:
        case CadIconId::LayerChangeToCurrent:
        case CadIconId::LayerIsolate:
        case CadIconId::LayerUnisolate: {
            drawLayerStackBase(p);
            drawVertex(p, 15.0, 14.0, kAccentGold);
            break;
        }
        case CadIconId::LayerVpFreeze:
        case CadIconId::PlotStyleIcon: {
            p.setPen(QPen{kGeomShadow, 1.2, Qt::DashLine});
            p.setBrush(Qt::NoBrush);
            p.drawRect(QRectF{3.5, 4.5, 13.0, 11.0});
            break;
        }
        case CadIconId::LayerOff:
        case CadIconId::LayerOnAll: {
            drawLayerStackBase(p);
            p.setPen(QPen{kGeomShadow, 0.9});
            p.setBrush(id == CadIconId::LayerOnAll ? kAccentGold : kAccentCyan);
            p.drawEllipse(QPointF{14.5, 14.0}, 3.2, 3.2);
            break;
        }
        case CadIconId::LayerFreeze:
        case CadIconId::LayerThawAll: {
            drawLayerStackBase(p);
            const QColor c = (id == CadIconId::LayerFreeze) ? kAccentCyan : kAccentGold;
            p.setPen(QPen{c, 1.4});
            p.drawLine(QPointF{14.5, 10.5}, QPointF{14.5, 17.5});
            p.drawLine(QPointF{11.0, 14.0}, QPointF{18.0, 14.0});
            break;
        }
        case CadIconId::LayerLock:
        case CadIconId::LayerUnlock: {
            drawLayerStackBase(p);
            p.setPen(QPen{kGeomShadow, 1.1});
            p.setBrush(id == CadIconId::LayerLock ? kAccentCyan : kAccentGold);
            p.drawRect(QRectF{11.5, 13.0, 6.0, 4.5});
            p.setBrush(Qt::NoBrush);
            p.drawArc(QRectF{12.5, 10.0, 4.0, 5.0}, 0, 180 * 16);
            break;
        }
        case CadIconId::LayerDelete: {
            drawLayerStackBase(p);
            p.setPen(QPen{kAccentRed, 1.8, Qt::SolidLine, Qt::RoundCap});
            p.drawLine(QPointF{12.0, 12.0}, QPointF{17.0, 17.0});
            p.drawLine(QPointF{17.0, 12.0}, QPointF{12.0, 17.0});
            break;
        }
        case CadIconId::ColorWheel: {
            p.setPen(QPen{kGeomShadow, 1.0});
            p.setBrush(kAccentRed);
            p.drawPie(QRectF{3.0, 3.0, 14.0, 14.0}, 0 * 16, 120 * 16);
            p.setBrush(kAccentGreen);
            p.drawPie(QRectF{3.0, 3.0, 14.0, 14.0}, 120 * 16, 120 * 16);
            p.setBrush(kAccentBlue);
            p.drawPie(QRectF{3.0, 3.0, 14.0, 14.0}, 240 * 16, 120 * 16);
            break;
        }
        case CadIconId::ScaleList: {
            drawContrastedLine(p, QPointF{6.0, 3.0}, QPointF{3.0, 16.0});
            drawContrastedLine(p, QPointF{6.0, 3.0}, QPointF{11.0, 16.0});
            drawVertex(p, 14.0, 14.0, kAccentGold);
            break;
        }
        case CadIconId::PointStyle: {
            drawContrastedLine(p, QPointF{4.0, 10.0}, QPointF{16.0, 10.0}, kGeomShadow, 1.2);
            drawContrastedLine(p, QPointF{10.0, 4.0}, QPointF{10.0, 16.0}, kGeomShadow, 1.2);
            drawVertex(p, 10.0, 10.0, kAccentBlue);
            break;
        }
        case CadIconId::MLineStyle:
        case CadIconId::DrawMLine: {
            drawContrastedLine(p, QPointF{3.5, 6.0}, QPointF{14.0, 16.5});
            drawContrastedLine(p, QPointF{6.5, 3.5}, QPointF{16.5, 13.5});
            drawVertex(p, 3.5, 6.0);
            drawVertex(p, 14.0, 16.5);
            break;
        }
        case CadIconId::UnitsIcon: {
            p.setPen(QPen{kPaperBorder, 1.1});
            p.setBrush(kPaperFill);
            p.drawRect(QRectF{2.5, 5.5, 15.0, 9.0});
            QFont f = p.font();
            f.setPixelSize(7);
            f.setBold(true);
            p.setFont(f);
            p.setPen(kGeomShadow);
            p.drawText(QRectF{2.5, 5.5, 15.0, 9.0}, Qt::AlignCenter, QStringLiteral("0.0"));
            break;
        }
        case CadIconId::ThicknessIcon: {
            p.setPen(QPen{kGeomShadow, 1.1});
            p.setBrush(kAccentCyan);
            p.drawPolygon(QPolygonF{
                QPointF{3.0, 10.0}, QPointF{10.0, 6.0}, QPointF{17.0, 10.0}, QPointF{10.0, 14.0}
            });
            break;
        }
        case CadIconId::RenameIcon: {
            p.setPen(QPen{kPaperBorder, 1.1});
            p.setBrush(kPaperFill);
            p.drawRect(QRectF{2.5, 6.0, 15.0, 8.0});
            p.fillRect(QRectF{4.0, 7.5, 7.0, 5.0}, kAccentBlue);
            drawContrastedLine(p, QPointF{13.0, 4.0}, QPointF{13.0, 16.0}, kGeomShadow, 1.3);
            break;
        }
        case CadIconId::CommandLineIcon:
        case CadIconId::ScriptRun: {
            p.setPen(QPen{kPaperBorder, 1.1});
            p.setBrush(kPaperFill);
            p.drawRect(QRectF{2.5, 3.5, 15.0, 13.0});
            p.fillRect(QRectF{3.0, 4.0, 14.0, 3.0}, kAccentBlue);
            QFont f = p.font();
            f.setPixelSize(7);
            f.setBold(true);
            p.setFont(f);
            p.setPen(kGeomShadow);
            p.drawText(QRectF{4.0, 7.5, 12.0, 8.0}, Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral(">_"));
            break;
        }
        case CadIconId::SpellCheck:
        case CadIconId::OptionsCheck: {
            if (id == CadIconId::OptionsCheck) {
                p.setPen(QPen{kPaperBorder, 1.1});
                p.setBrush(kPaperFill);
                p.drawRect(QRectF{3.0, 3.0, 14.0, 14.0});
            }
            p.setPen(QPen{kAccentGreen, 2.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin});
            p.drawLine(QPointF{5.0, 11.0}, QPointF{8.5, 14.5});
            p.drawLine(QPointF{8.5, 14.5}, QPointF{15.5, 6.0});
            break;
        }
        case CadIconId::QuickSelect: {
            drawPaperSheet(p, 5.0, 4.0, 11.0, 13.0);
            p.setPen(Qt::NoPen);
            p.setBrush(kAccentGold);
            p.drawPolygon(QPolygonF{
                QPointF{10.0, 2.0}, QPointF{6.5, 9.0}, QPointF{10.0, 9.0},
                QPointF{8.0, 15.0}, QPointF{13.5, 7.5}, QPointF{10.0, 7.5}
            });
            break;
        }
        case CadIconId::UpdateFields:
        case CadIconId::DimUpdate: {
            drawPaperSheet(p, 3.0, 3.0, 14.0, 14.0);
            p.setPen(QPen{kAccentGreen, 1.6, Qt::SolidLine, Qt::RoundCap});
            p.drawArc(QRectF{5.5, 5.5, 9.0, 9.0}, 30 * 16, 280 * 16);
            break;
        }
        case CadIconId::BlockEditor:
        case CadIconId::DataExtraction:
        case CadIconId::LoadApp:
        case CadIconId::NamedUcs: {
            drawPaperSheet(p, 3.0, 3.5, 13.0, 13.0);
            drawVertex(p, 9.5, 10.0, kAccentBlue);
            drawContrastedLine(p, QPointF{9.5, 10.0}, QPointF{15.0, 4.5}, kAccentGold, 1.6);
            break;
        }
        case CadIconId::DrawRay: {
            drawContrastedLine(p, QPointF{4.0, 15.5}, QPointF{16.5, 3.5});
            drawContrastedLine(p, QPointF{16.5, 3.5}, QPointF{12.5, 4.2});
            drawContrastedLine(p, QPointF{16.5, 3.5}, QPointF{15.8, 7.5});
            drawVertex(p, 4.0, 15.5);
            break;
        }
        case CadIconId::Draw3DPoly: {
            p.setPen(QPen{kPaperBorder, 1.0});
            p.drawPolygon(QPolygonF{
                QPointF{2.5, 15.5}, QPointF{11.5, 15.5}, QPointF{15.5, 11.5}, QPointF{6.5, 11.5}
            });
            drawContrastedLine(p, QPointF{7.5, 13.5}, QPointF{7.5, 5.0});
            drawContrastedLine(p, QPointF{7.5, 5.0}, QPointF{14.0, 5.0});
            drawVertex(p, 7.5, 13.5);
            drawVertex(p, 7.5, 5.0);
            drawVertex(p, 14.0, 5.0);
            break;
        }
        case CadIconId::DrawHelix: {
            p.setPen(QPen{kGeomShadow, 1.4});
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(QPointF{10.0, 6.0}, 5.5, 2.2);
            p.drawEllipse(QPointF{10.0, 10.0}, 5.5, 2.2);
            p.drawEllipse(QPointF{10.0, 14.0}, 5.5, 2.2);
            break;
        }
        case CadIconId::DrawDonut: {
            p.setPen(QPen{kGeomShadow, 1.2});
            p.setBrush(QColor{0x39, 0x3b, 0x40});
            p.drawEllipse(QPointF{10.0, 10.0}, 6.8, 6.8);
            p.setBrush(kPaperFill);
            p.drawEllipse(QPointF{10.0, 10.0}, 3.0, 3.0);
            break;
        }
        case CadIconId::DrawBoundary: {
            p.setPen(QPen{kAccentBlue, 1.6});
            p.setBrush(Qt::NoBrush);
            p.drawRect(QRectF{5.0, 5.0, 10.0, 10.0});
            p.setPen(QPen{kGeomShadow, 1.1});
            p.drawLine(QPointF{2.5, 5.0}, QPointF{17.5, 5.0});
            p.drawLine(QPointF{2.5, 15.0}, QPointF{17.5, 15.0});
            break;
        }
        case CadIconId::DrawWipeout: {
            p.setPen(QPen{kGeomShadow, 1.0});
            p.drawRect(QRectF{3.5, 3.5, 13.0, 13.0});
            p.setBrush(kAccentBlue);
            p.drawPolygon(QPolygonF{
                QPointF{5.0, 6.0}, QPointF{12.0, 6.0}, QPointF{14.5, 9.0},
                QPointF{14.5, 14.5}, QPointF{5.0, 14.5}
            });
            break;
        }
        case CadIconId::DimQuick: {
            drawContrastedLine(p, QPointF{4.0, 4.0}, QPointF{4.0, 16.0}, kGeomShadow, 1.2);
            drawContrastedLine(p, QPointF{16.0, 4.0}, QPointF{16.0, 16.0}, kGeomShadow, 1.2);
            p.setPen(Qt::NoPen);
            p.setBrush(kAccentGold);
            p.drawPolygon(QPolygonF{
                QPointF{10.5, 4.0}, QPointF{7.5, 10.0}, QPointF{10.5, 10.0},
                QPointF{9.0, 16.0}, QPointF{13.0, 9.0}, QPointF{10.0, 9.0}
            });
            break;
        }
        case CadIconId::DimLinear:
        case CadIconId::DimBaseline:
        case CadIconId::DimContinue:
        case CadIconId::DimSpace:
        case CadIconId::DimBreak:
        case CadIconId::DimOblique:
        case CadIconId::DimOverride:
        case CadIconId::DimReassociate: {
            drawContrastedLine(p, QPointF{3.5, 4.5}, QPointF{3.5, 15.5}, kGeomShadow, 1.2);
            drawContrastedLine(p, QPointF{16.5, 4.5}, QPointF{16.5, 15.5}, kGeomShadow, 1.2);
            drawContrastedLine(p, QPointF{3.5, 10.0}, QPointF{16.5, 10.0}, kAccentBlue, 1.6);
            if (id == CadIconId::DimBaseline || id == CadIconId::DimContinue) {
                drawContrastedLine(p, QPointF{10.0, 4.5}, QPointF{10.0, 15.5}, kGeomShadow, 1.2);
            }
            break;
        }
        case CadIconId::DimAligned: {
            drawContrastedLine(p, QPointF{4.0, 13.0}, QPointF{13.0, 4.0}, kAccentBlue, 1.6);
            drawContrastedLine(p, QPointF{4.0, 13.0}, QPointF{7.5, 16.5}, kGeomShadow, 1.2);
            drawContrastedLine(p, QPointF{13.0, 4.0}, QPointF{16.5, 7.5}, kGeomShadow, 1.2);
            break;
        }
        case CadIconId::DimArcLength:
        case CadIconId::DimRadius:
        case CadIconId::DimJogged: {
            p.setPen(QPen{kGeomShadow, 1.5});
            p.drawArc(QRectF{3.0, 3.0, 14.0, 14.0}, 20 * 16, 120 * 16);
            drawContrastedLine(p, QPointF{10.0, 12.0}, QPointF{15.0, 5.5}, kAccentBlue, 1.5);
            break;
        }
        case CadIconId::DimDiameter: {
            p.setPen(QPen{kGeomShadow, 1.4});
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(QPointF{10.0, 10.0}, 6.2, 6.2);
            drawContrastedLine(p, QPointF{5.0, 15.0}, QPointF{15.0, 5.0}, kAccentBlue, 1.5);
            break;
        }
        case CadIconId::DimAngular: {
            drawContrastedLine(p, QPointF{3.5, 15.0}, QPointF{16.5, 15.0}, kGeomShadow, 1.4);
            drawContrastedLine(p, QPointF{3.5, 15.0}, QPointF{13.5, 4.5}, kGeomShadow, 1.4);
            p.setPen(QPen{kAccentBlue, 1.5});
            p.drawArc(QRectF{3.5, 6.0, 12.0, 12.0}, 0 * 16, 60 * 16);
            break;
        }
        case CadIconId::DimOrdinate: {
            drawContrastedLine(p, QPointF{4.0, 3.5}, QPointF{4.0, 16.5}, kGeomShadow, 1.2);
            drawContrastedLine(p, QPointF{3.5, 14.0}, QPointF{16.5, 14.0}, kGeomShadow, 1.2);
            drawVertex(p, 9.0, 8.0, kAccentBlue);
            break;
        }
        case CadIconId::DimTolerance: {
            p.setPen(QPen{kGeomShadow, 1.1});
            p.setBrush(kPaperFill);
            p.drawRect(QRectF{2.5, 5.5, 15.0, 9.0});
            p.drawLine(QPointF{9.5, 5.5}, QPointF{9.5, 14.5});
            p.drawEllipse(QPointF{6.0, 10.0}, 2.0, 2.0);
            break;
        }
        case CadIconId::DimCenterMark: {
            p.setPen(QPen{kGeomShadow, 1.2});
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(QPointF{10.0, 10.0}, 6.2, 6.2);
            drawContrastedLine(p, QPointF{7.0, 10.0}, QPointF{13.0, 10.0}, kAccentBlue, 1.4);
            drawContrastedLine(p, QPointF{10.0, 7.0}, QPointF{10.0, 13.0}, kAccentBlue, 1.4);
            break;
        }
        case CadIconId::DimInspection: {
            drawContrastedLine(p, QPointF{3.5, 4.5}, QPointF{3.5, 15.5}, kGeomShadow, 1.2);
            drawContrastedLine(p, QPointF{16.5, 4.5}, QPointF{16.5, 15.5}, kGeomShadow, 1.2);
            p.setPen(QPen{kAccentGreen, 2.0, Qt::SolidLine, Qt::RoundCap});
            p.drawLine(QPointF{6.5, 10.5}, QPointF{9.0, 13.5});
            p.drawLine(QPointF{9.0, 13.5}, QPointF{14.0, 7.0});
            break;
        }
        case CadIconId::DimJoggedLinear: {
            drawContrastedLine(p, QPointF{3.0, 10.0}, QPointF{8.0, 10.0}, kGeomShadow, 1.3);
            drawContrastedLine(p, QPointF{8.0, 10.0}, QPointF{9.5, 6.0}, kAccentBlue, 1.4);
            drawContrastedLine(p, QPointF{9.5, 6.0}, QPointF{11.5, 14.0}, kAccentBlue, 1.4);
            drawContrastedLine(p, QPointF{11.5, 14.0}, QPointF{13.0, 10.0}, kAccentBlue, 1.4);
            drawContrastedLine(p, QPointF{13.0, 10.0}, QPointF{17.0, 10.0}, kGeomShadow, 1.3);
            break;
        }
        case CadIconId::DimTextHome:
        case CadIconId::DimTextAngle:
        case CadIconId::DimTextLeft:
        case CadIconId::DimTextCenter:
        case CadIconId::DimTextRight: {
            drawContrastedLine(p, QPointF{3.0, 6.0}, QPointF{3.0, 15.0}, kGeomShadow, 1.2);
            drawContrastedLine(p, QPointF{17.0, 6.0}, QPointF{17.0, 15.0}, kGeomShadow, 1.2);
            drawContrastedLine(p, QPointF{3.0, 10.5}, QPointF{17.0, 10.5}, kGeomShadow, 1.1);
            double xPos = 10.0;
            if (id == CadIconId::DimTextLeft) {
                xPos = 6.5;
            } else if (id == CadIconId::DimTextRight) {
                xPos = 13.5;
            }
            drawVertex(p, xPos, 10.5, kAccentBlue);
            break;
        }
        case CadIconId::SetByLayer:
        case CadIconId::ChangeSpace: {
            drawPaperSheet(p, 3.0, 3.0, 10.0, 10.0);
            drawLayerStackBase(p);
            break;
        }
        case CadIconId::ModLengthen: {
            drawContrastedLine(p, QPointF{3.5, 16.0}, QPointF{10.5, 9.0}, kGeomShadow, 1.5);
            drawContrastedLine(p, QPointF{10.5, 9.0}, QPointF{16.5, 3.5}, kAccentBlue, 1.7);
            drawVertex(p, 16.5, 3.5, kAccentBlue);
            break;
        }
        case CadIconId::Calculator: {
            p.setPen(QPen{kPaperBorder, 1.1});
            p.setBrush(kPaperFill);
            p.drawRoundedRect(QRectF{4.0, 2.5, 12.0, 15.0}, 1.2, 1.2);
            p.fillRect(QRectF{5.5, 4.0, 9.0, 3.2}, kAccentBlue);
            p.setPen(QPen{kGeomShadow, 1.2});
            for (double y : {9.5, 12.0, 14.5}) {
                for (double x : {6.5, 10.0, 13.5}) {
                    p.drawPoint(QPointF{x, y});
                }
            }
            break;
        }
        case CadIconId::SearchMagnifier: {
            p.setPen(QPen{kGeomWhite, 1.6});
            p.setBrush(QColor{0xce, 0xd0, 0xd6});
            p.drawEllipse(QPointF{8.5, 8.5}, 5.2, 5.2);
            p.setPen(QPen{kAccentGold, 2.0, Qt::SolidLine, Qt::RoundCap});
            p.drawLine(QPointF{12.5, 12.5}, QPointF{17.0, 17.0});
            break;
        }
        case CadIconId::Cut:
        case CadIconId::ModTrim: {
            p.setPen(QPen{kGeomShadow, 1.6});
            p.drawLine(QPointF{6.0, 14.0}, QPointF{15.5, 4.5});
            p.drawLine(QPointF{14.5, 14.0}, QPointF{6.0, 4.5});
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(QPointF{6.0, 15.5}, 2.2, 2.2);
            p.drawEllipse(QPointF{14.5, 15.5}, 2.2, 2.2);
            if (id == CadIconId::ModTrim) {
                drawContrastedLine(p, QPointF{15.5, 3.0}, QPointF{15.5, 17.0}, kAccentBlue, 1.5);
            }
            break;
        }
        case CadIconId::CopyClip:
        case CadIconId::CopyBase:
        case CadIconId::CopyLink: {
            drawPaperSheet(p, 3.0, 2.5, 9.5, 11.5);
            drawPaperSheet(p, 7.0, 5.5, 9.5, 11.5);
            if (id == CadIconId::CopyBase) {
                drawVertex(p, 15.5, 16.0, kAccentBlue);
            }
            break;
        }
        case CadIconId::PasteClip:
        case CadIconId::PasteBlock:
        case CadIconId::PasteSpecial: {
            p.setPen(QPen{QColor{0xf2, 0xc5, 0x5c}, 1.1});
            p.setBrush(QColor{0xe0, 0x88, 0x55});
            p.drawRoundedRect(QRectF{3.0, 3.5, 11.0, 13.5}, 1.5, 1.5);
            p.setBrush(QColor{0x6f, 0x73, 0x7a});
            p.drawRect(QRectF{6.0, 2.0, 5.0, 2.5});
            drawPaperSheet(p, 7.5, 6.5, 9.5, 11.0);
            break;
        }
        case CadIconId::SelectAll: {
            p.setPen(QPen{QColor{0x5f, 0xb8, 0x65}, 1.2});
            p.setBrush(kAccentGreen);
            p.drawRect(QRectF{3.5, 3.5, 11.5, 11.5});
            p.setPen(QPen{kGeomShadow, 1.3});
            p.setBrush(kPaperFill);
            p.drawPolygon(QPolygonF{
                QPointF{11.0, 11.0}, QPointF{11.0, 17.5}, QPointF{13.5, 15.5}, QPointF{16.5, 16.5}
            });
            break;
        }
        case CadIconId::FindText: {
            p.setPen(QPen{kPaperBorder, 1.4});
            p.setBrush(kPaperFill);
            p.drawEllipse(QPointF{8.5, 8.5}, 5.5, 5.5);
            p.drawLine(QPointF{12.5, 12.5}, QPointF{17.0, 17.0});
            QFont f = p.font();
            f.setPixelSize(8);
            f.setBold(true);
            p.setFont(f);
            p.setPen(kGeomShadow);
            p.drawText(QRectF{4.0, 4.0, 9.0, 9.0}, Qt::AlignCenter, QStringLiteral("A"));
            break;
        }
        case CadIconId::MatchProperties: {
            p.setPen(QPen{QColor{0xe0, 0x88, 0x55}, 1.8, Qt::SolidLine, Qt::RoundCap});
            p.drawLine(QPointF{4.0, 16.0}, QPointF{11.0, 9.0});
            p.setPen(Qt::NoPen);
            p.setBrush(kAccentGold);
            p.drawPolygon(QPolygonF{
                QPointF{10.0, 8.0}, QPointF{14.0, 4.0}, QPointF{16.5, 6.5}, QPointF{12.5, 10.5}
            });
            p.setBrush(kAccentCyan);
            p.drawRect(QRectF{12.0, 12.0, 5.0, 5.0});
            break;
        }
        case CadIconId::Undo: {
            p.setPen(QPen{kAccentBlue, 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin});
            p.drawArc(QRectF{4.0, 5.0, 12.0, 10.0}, 0 * 16, 180 * 16);
            p.drawLine(QPointF{4.0, 10.0}, QPointF{8.0, 6.8});
            p.drawLine(QPointF{4.0, 10.0}, QPointF{8.0, 13.2});
            break;
        }
        case CadIconId::Redo: {
            p.setPen(QPen{kAccentBlue, 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin});
            p.drawArc(QRectF{4.0, 5.0, 12.0, 10.0}, 0 * 16, 180 * 16);
            p.drawLine(QPointF{16.0, 10.0}, QPointF{12.0, 6.8});
            p.drawLine(QPointF{16.0, 10.0}, QPointF{12.0, 13.2});
            break;
        }
        case CadIconId::Pan: {
            p.setPen(QPen{kGeomShadow, 1.2});
            p.setBrush(kPaperFill);
            p.drawRoundedRect(QRectF{5.5, 8.0, 9.0, 8.5}, 2.5, 2.5);
            p.drawRoundedRect(QRectF{6.0, 3.5, 2.2, 6.0}, 1.0, 1.0);
            p.drawRoundedRect(QRectF{8.8, 2.5, 2.2, 7.0}, 1.0, 1.0);
            p.drawRoundedRect(QRectF{11.6, 3.5, 2.2, 6.0}, 1.0, 1.0);
            break;
        }
        case CadIconId::ZoomRealtime: {
            p.setPen(QPen{kPaperBorder, 1.4});
            p.setBrush(QColor{0x54, 0x8a, 0xf7, 160});
            p.drawEllipse(QPointF{8.5, 8.5}, 5.0, 5.0);
            p.setPen(QPen{kGeomShadow, 2.0, Qt::SolidLine, Qt::RoundCap});
            p.drawLine(QPointF{12.2, 12.2}, QPointF{16.5, 16.5});
            drawContrastedLine(p, QPointF{15.5, 4.5}, QPointF{18.5, 4.5}, kAccentCyan, 1.4);
            drawContrastedLine(p, QPointF{17.0, 3.0}, QPointF{17.0, 6.0}, kAccentCyan, 1.4);
            break;
        }
        case CadIconId::ZoomWindow: {
            p.setPen(QPen{kAccentCyan, 1.3, Qt::DashLine});
            p.setBrush(Qt::NoBrush);
            p.drawRect(QRectF{2.5, 2.5, 11.0, 9.5});
            p.setPen(QPen{kPaperBorder, 1.4});
            p.setBrush(QColor{0x54, 0x8a, 0xf7, 180});
            p.drawEllipse(QPointF{12.5, 12.5}, 4.0, 4.0);
            p.drawLine(QPointF{15.3, 15.3}, QPointF{18.0, 18.0});
            break;
        }
        case CadIconId::ZoomPrevious: {
            p.setPen(QPen{kPaperBorder, 1.4});
            p.setBrush(QColor{0x54, 0x8a, 0xf7, 180});
            p.drawEllipse(QPointF{8.5, 8.5}, 4.8, 4.8);
            p.drawLine(QPointF{12.0, 12.0}, QPointF{16.0, 16.0});
            drawContrastedLine(p, QPointF{11.0, 8.5}, QPointF{6.5, 8.5}, kAccentGold, 1.5);
            break;
        }
        case CadIconId::PropertiesPalette:
        case CadIconId::DesignCenter:
        case CadIconId::ToolPalettes:
        case CadIconId::ToolbarsConfig: {
            p.setPen(QPen{kPaperBorder, 1.1});
            p.setBrush(kPaperFill);
            p.drawRect(QRectF{3.0, 3.0, 14.0, 14.0});
            p.fillRect(QRectF{3.5, 3.5, 13.0, 3.5}, kAccentBlue);
            p.drawLine(QPointF{9.0, 7.0}, QPointF{9.0, 17.0});
            p.drawLine(QPointF{3.0, 10.5}, QPointF{17.0, 10.5});
            p.drawLine(QPointF{3.0, 13.8}, QPointF{17.0, 13.8});
            break;
        }
        case CadIconId::HelpQuestion: {
            p.setPen(QPen{kPaperBorder, 1.2});
            p.setBrush(kPaperFill);
            p.drawEllipse(QPointF{10.0, 10.0}, 7.2, 7.2);
            QFont f = p.font();
            f.setPixelSize(12);
            f.setBold(true);
            p.setFont(f);
            p.setPen(QColor{0xce, 0xd0, 0xd6});
            p.drawText(QRectF{0.0, 0.0, 20.0, 20.0}, Qt::AlignCenter, QStringLiteral("?"));
            break;
        }
        case CadIconId::WorkspaceGear: {
            p.setPen(QPen{kGeomShadow, 2.6});
            p.drawEllipse(QPointF{10.0, 10.0}, 4.5, 4.5);
            p.setPen(geomPen);
            p.drawEllipse(QPointF{10.0, 10.0}, 4.5, 4.5);
            for (int angle = 0; angle < 360; angle += 45) {
                p.save();
                p.translate(10.0, 10.0);
                p.rotate(angle);
                drawContrastedLine(p, QPointF{0.0, -4.5}, QPointF{0.0, -7.2});
                p.restore();
            }
            break;
        }
        case CadIconId::Redraw:
        case CadIconId::ModErase: {
            p.save();
            p.setPen(QPen{QColor{0xf2, 0xc5, 0x5c}, 1.1});
            p.setBrush(kAccentGold);
            p.drawPolygon(QPolygonF{
                QPointF{5.0, 14.0}, QPointF{12.5, 4.5}, QPointF{16.0, 7.5}, QPointF{8.5, 17.0}
            });
            p.setBrush(kAccentRed);
            p.drawPolygon(QPolygonF{
                QPointF{12.5, 4.5}, QPointF{14.5, 2.5}, QPointF{18.0, 5.5}, QPointF{16.0, 7.5}
            });
            drawContrastedLine(p, QPointF{3.0, 17.5}, QPointF{14.0, 17.5}, kAccentBlue, 1.5);
            p.restore();
            break;
        }
        case CadIconId::SteeringWheels: {
            p.setPen(QPen{kPaperBorder, 1.3});
            p.setBrush(QColor{0x39, 0x3b, 0x40});
            p.drawEllipse(QPointF{10.0, 10.0}, 7.0, 7.0);
            p.setBrush(kAccentBlue);
            p.drawEllipse(QPointF{10.0, 10.0}, 2.8, 2.8);
            break;
        }
        case CadIconId::ShowMotion:
        case CadIconId::MotionPath: {
            drawPaperSheet(p, 3.0, 4.0, 14.0, 12.0);
            p.setPen(Qt::NoPen);
            p.setBrush(kAccentBlue);
            p.drawPolygon(QPolygonF{QPointF{8.0, 7.0}, QPointF{14.0, 10.0}, QPointF{8.0, 13.0}});
            break;
        }
        case CadIconId::NamedViews: {
            drawPaperSheet(p, 3.0, 3.5, 13.0, 13.0);
            p.setPen(QPen{kAccentBlue, 1.4});
            p.drawEllipse(QPointF{9.5, 9.5}, 3.5, 3.5);
            break;
        }
        case CadIconId::CreateCamera: {
            p.setPen(QPen{kPaperBorder, 1.2});
            p.setBrush(QColor{0x39, 0x3b, 0x40});
            p.drawRoundedRect(QRectF{3.0, 6.0, 14.0, 10.0}, 2.0, 2.0);
            p.setBrush(kAccentBlue);
            p.drawEllipse(QPointF{10.0, 11.0}, 3.0, 3.0);
            p.setBrush(kAccentGold);
            p.drawEllipse(QPointF{14.5, 5.0}, 2.0, 2.0);
            break;
        }
        case CadIconId::Hide3D: {
            p.setPen(QPen{kPaperBorder, 1.1});
            p.setBrush(QColor{0x39, 0x3b, 0x40});
            p.drawRect(QRectF{4.5, 7.5, 11.0, 9.0});
            p.setBrush(kAccentCyan);
            p.drawEllipse(QPointF{10.0, 5.5}, 3.0, 2.0);
            break;
        }
        case CadIconId::DwgRef: {
            drawFileBadge(p, QStringLiteral("DWG"), QColor{0x54, 0x8a, 0xf7});
            break;
        }
        case CadIconId::DwfUnderlay: {
            drawFileBadge(p, QStringLiteral("DWF"), QColor{0xdb, 0x5c, 0x5c});
            break;
        }
        case CadIconId::DgnUnderlay: {
            drawFileBadge(p, QStringLiteral("DGN"), QColor{0x5f, 0xb8, 0x65});
            break;
        }
        case CadIconId::Import3ds: {
            drawFileBadge(p, QStringLiteral("3DS"), QColor{0x54, 0x8a, 0xf7});
            break;
        }
        case CadIconId::ImportSat: {
            drawFileBadge(p, QStringLiteral("SAT"), QColor{0x54, 0x8a, 0xf7});
            break;
        }
        case CadIconId::ImportDxb: {
            drawFileBadge(p, QStringLiteral("DXB"), QColor{0xdb, 0x5c, 0x5c});
            break;
        }
        case CadIconId::ImportWmf: {
            drawFileBadge(p, QStringLiteral("WMF"), QColor{0xce, 0xd0, 0xd6});
            break;
        }
        case CadIconId::RasterImage: {
            p.setPen(QPen{kPaperBorder, 1.1});
            p.setBrush(QColor{0x54, 0x8a, 0xf7});
            p.drawRect(QRectF{3.0, 3.5, 14.0, 13.0});
            p.setBrush(kAccentGreen);
            p.drawPolygon(QPolygonF{
                QPointF{3.5, 16.0}, QPointF{8.5, 10.5}, QPointF{13.0, 14.0}, QPointF{16.5, 11.5}, QPointF{16.5, 16.0}
            });
            p.setBrush(kPaperFill);
            p.drawEllipse(QPointF{7.0, 7.0}, 1.8, 1.8);
            break;
        }
        case CadIconId::FieldText: {
            drawPaperSheet(p, 3.0, 3.0, 14.0, 14.0);
            QFont f = p.font();
            f.setPixelSize(8);
            f.setBold(true);
            p.setFont(f);
            p.setPen(kAccentBlue);
            p.drawText(QRectF{4.0, 4.0, 12.0, 12.0}, Qt::AlignCenter, QStringLiteral("ab"));
            break;
        }
        case CadIconId::NewLayout:
        case CadIconId::LayoutFromTemplate: {
            drawPaperSheet(p, 3.0, 3.5, 14.0, 13.0);
            p.setPen(QPen{kGeomShadow, 1.1});
            p.setBrush(QColor{0x43, 0x45, 0x4a});
            p.drawPolygon(QPolygonF{QPointF{5.0, 6.0}, QPointF{5.0, 14.0}, QPointF{13.0, 14.0}});
            break;
        }
        case CadIconId::OleObject: {
            drawPaperSheet(p, 3.0, 3.0, 14.0, 14.0);
            p.fillRect(QRectF{5.0, 5.0, 5.0, 5.0}, kAccentBlue);
            p.fillRect(QRectF{10.0, 10.0, 5.0, 5.0}, kAccentGold);
            break;
        }
        case CadIconId::ExternalRefs: {
            drawPaperSheet(p, 4.0, 3.5, 12.0, 13.5);
            p.fillRect(QRectF{6.5, 2.5, 7.0, 2.5}, kGeomShadow);
            break;
        }
        case CadIconId::Hyperlink: {
            p.setPen(QPen{kAccentBlue, 1.2});
            p.setBrush(QColor{0x54, 0x8a, 0xf7});
            p.drawEllipse(QPointF{10.0, 9.5}, 6.0, 6.0);
            p.drawEllipse(QPointF{10.0, 9.5}, 3.0, 6.0);
            p.drawLine(QPointF{4.0, 9.5}, QPointF{16.0, 9.5});
            p.setPen(QPen{kAccentGold, 1.8, Qt::SolidLine, Qt::RoundCap});
            p.drawLine(QPointF{6.0, 16.0}, QPointF{14.0, 16.0});
            break;
        }
        case CadIconId::TextStyle: {
            QFont f = p.font();
            f.setPixelSize(13);
            f.setBold(true);
            p.setFont(f);
            p.setPen(kGeomShadow);
            p.drawText(QRectF{2.0, 2.0, 13.0, 15.0}, Qt::AlignCenter, QStringLiteral("A"));
            p.setPen(kGeomWhite);
            p.drawText(QRectF{1.0, 1.0, 13.0, 15.0}, Qt::AlignCenter, QStringLiteral("A"));
            drawContrastedLine(p, QPointF{13.0, 15.5}, QPointF{17.5, 10.5}, kAccentGold, 1.6);
            break;
        }
        case CadIconId::DimStyle: {
            drawContrastedLine(p, QPointF{3.0, 5.0}, QPointF{3.0, 15.0}, kGeomShadow, 1.3);
            drawContrastedLine(p, QPointF{17.0, 5.0}, QPointF{17.0, 15.0}, kGeomShadow, 1.3);
            drawContrastedLine(p, QPointF{3.0, 10.0}, QPointF{17.0, 10.0}, kAccentBlue, 1.5);
            break;
        }
        case CadIconId::TableStyle:
        case CadIconId::DrawTable: {
            p.setPen(QPen{kGeomShadow, 1.2});
            p.setBrush(kPaperFill);
            p.drawRect(QRectF{3.0, 3.5, 14.0, 13.0});
            p.fillRect(QRectF{3.5, 4.0, 13.0, 3.5}, kAccentBlue);
            p.drawLine(QPointF{3.0, 7.5}, QPointF{17.0, 7.5});
            p.drawLine(QPointF{3.0, 12.0}, QPointF{17.0, 12.0});
            p.drawLine(QPointF{8.0, 7.5}, QPointF{8.0, 16.5});
            p.drawLine(QPointF{12.5, 7.5}, QPointF{12.5, 16.5});
            break;
        }
        case CadIconId::MLeaderStyle: {
            drawContrastedLine(p, QPointF{4.0, 15.5}, QPointF{10.0, 7.0}, kAccentBlue, 1.5);
            drawContrastedLine(p, QPointF{10.0, 7.0}, QPointF{16.5, 7.0}, kGeomWhite, 1.5);
            drawVertex(p, 4.0, 15.5, kAccentGold);
            break;
        }
        case CadIconId::LayerManager: {
            auto drawSheetLayer = [&](double yOffset, const QColor& fill) {
                p.setPen(QPen{kGeomShadow, 1.1});
                p.setBrush(fill);
                p.drawPolygon(QPolygonF{
                    QPointF{3.0, yOffset},
                    QPointF{10.0, yOffset - 3.2},
                    QPointF{17.0, yOffset},
                    QPointF{10.0, yOffset + 3.2}
                });
            };
            drawSheetLayer(13.5, QColor{0x43, 0x45, 0x4a});
            drawSheetLayer(10.0, QColor{0x39, 0x3b, 0x40});
            drawSheetLayer(6.5, kAccentCyan);
            break;
        }
        case CadIconId::OrderFront:
        case CadIconId::OrderBack:
        case CadIconId::OrderAbove:
        case CadIconId::OrderBelow: {
            // The blue sheet is the one that moves; two grey ones: the whole drawing.
            const bool top = id == CadIconId::OrderFront || id == CadIconId::OrderAbove;
            const bool all = id == CadIconId::OrderFront || id == CadIconId::OrderBack;
            p.setPen(QPen{kGeomShadow, 1.1});
            const auto others = [&] {
                p.setBrush(kPaperFill);
                if (all) {
                    p.drawRect(QRectF{3.0, 3.0, 7.0, 7.0});
                    p.drawRect(QRectF{10.0, 10.0, 7.0, 7.0});
                } else {
                    p.drawRect(QRectF{8.0, 8.0, 9.0, 9.0});
                }
            };
            const auto moved = [&] {
                p.setBrush(kAccentBlue);
                p.drawRect(all ? QRectF{6.0, 6.0, 8.0, 8.0} : QRectF{3.0, 3.0, 9.0, 9.0});
            };
            if (top) {
                others();
                moved();
            } else {
                moved();
                others();
            }
            break;
        }
        case CadIconId::LayerMakeCurrent: {
            p.setPen(QPen{kGeomShadow, 1.1});
            p.setBrush(kAccentCyan);
            p.drawPolygon(QPolygonF{
                QPointF{3.0, 9.5}, QPointF{10.0, 5.5}, QPointF{17.0, 9.5}, QPointF{10.0, 13.5}
            });
            drawContrastedLine(p, QPointF{10.0, 16.5}, QPointF{10.0, 9.5}, kAccentGold, 1.8);
            break;
        }
        case CadIconId::LayerPrevious: {
            p.setPen(QPen{kGeomShadow, 1.1});
            p.setBrush(kPaperFill);
            p.drawPolygon(QPolygonF{
                QPointF{3.5, 12.0}, QPointF{10.0, 8.5}, QPointF{16.5, 12.0}, QPointF{10.0, 15.5}
            });
            drawContrastedLine(p, QPointF{14.5, 5.0}, QPointF{6.0, 5.0}, kAccentBlue, 1.6);
            drawContrastedLine(p, QPointF{6.0, 5.0}, QPointF{9.0, 2.8}, kAccentBlue, 1.6);
            break;
        }
        case CadIconId::DrawLine: {
            drawContrastedLine(p, QPointF{4.0, 15.5}, QPointF{16.0, 4.0});
            drawVertex(p, 4.0, 15.5);
            drawVertex(p, 16.0, 4.0);
            break;
        }
        case CadIconId::DrawXLine: {
            drawContrastedLine(p, QPointF{2.0, 17.5}, QPointF{18.0, 2.5});
            drawVertex(p, 7.0, 12.8, kAccentBlue);
            drawVertex(p, 13.0, 7.2, kAccentBlue);
            break;
        }
        case CadIconId::DrawPolyline: {
            drawContrastedLine(p, QPointF{3.0, 14.5}, QPointF{11.0, 14.5});
            p.setPen(shadowPen);
            p.drawArc(QRectF{7.0, 5.5, 9.0, 9.0}, -90 * 16, 180 * 16);
            p.setPen(geomPen);
            p.drawArc(QRectF{7.0, 5.5, 9.0, 9.0}, -90 * 16, 180 * 16);
            drawVertex(p, 3.0, 14.5);
            drawVertex(p, 11.0, 14.5);
            drawVertex(p, 11.5, 5.5);
            break;
        }
        case CadIconId::DrawPolygon: {
            QPolygonF poly{
                QPointF{10.0, 2.8}, QPointF{16.8, 7.2}, QPointF{14.2, 15.8},
                QPointF{5.8, 15.8}, QPointF{3.2, 7.2}
            };
            p.setPen(shadowPen);
            p.drawPolygon(poly);
            p.setPen(geomPen);
            p.drawPolygon(poly);
            drawVertex(p, 10.0, 10.0);
            drawVertex(p, 14.2, 15.8);
            break;
        }
        case CadIconId::DrawRectangle: {
            p.setPen(shadowPen);
            p.drawRect(QRectF{3.5, 5.0, 13.0, 10.0});
            p.setPen(geomPen);
            p.drawRect(QRectF{3.5, 5.0, 13.0, 10.0});
            drawVertex(p, 3.5, 5.0);
            drawVertex(p, 16.5, 15.0);
            break;
        }
        case CadIconId::DrawArc: {
            p.setPen(shadowPen);
            p.drawArc(QRectF{3.0, 3.5, 14.0, 14.0}, 15 * 16, 135 * 16);
            p.setPen(geomPen);
            p.drawArc(QRectF{3.0, 3.5, 14.0, 14.0}, 15 * 16, 135 * 16);
            drawVertex(p, 16.2, 8.5);
            drawVertex(p, 10.0, 3.5);
            drawVertex(p, 3.8, 9.5);
            break;
        }
        case CadIconId::DrawCircle: {
            p.setPen(shadowPen);
            p.drawEllipse(QPointF{10.0, 10.0}, 6.5, 6.5);
            p.setPen(geomPen);
            p.drawEllipse(QPointF{10.0, 10.0}, 6.5, 6.5);
            drawContrastedLine(p, QPointF{10.0, 10.0}, QPointF{16.2, 10.0}, kAccentBlue, 1.3);
            drawVertex(p, 10.0, 10.0);
            break;
        }
        case CadIconId::DrawRevCloud: {
            p.setPen(shadowPen);
            p.drawArc(QRectF{2.5, 4.5, 6.5, 5.5}, 0, 180 * 16);
            p.drawArc(QRectF{9.0, 4.5, 7.5, 5.5}, 0, 180 * 16);
            p.drawArc(QRectF{9.0, 9.0, 7.5, 6.5}, 0, -180 * 16);
            p.drawArc(QRectF{2.5, 9.0, 6.5, 6.5}, 0, -180 * 16);
            p.setPen(geomPen);
            p.drawArc(QRectF{2.5, 4.5, 6.5, 5.5}, 0, 180 * 16);
            p.drawArc(QRectF{9.0, 4.5, 7.5, 5.5}, 0, 180 * 16);
            p.drawArc(QRectF{9.0, 9.0, 7.5, 6.5}, 0, -180 * 16);
            p.drawArc(QRectF{2.5, 9.0, 6.5, 6.5}, 0, -180 * 16);
            break;
        }
        case CadIconId::DrawSpline: {
            QPainterPath path;
            path.moveTo(3.0, 15.5);
            path.cubicTo(7.0, 1.5, 13.0, 18.5, 17.0, 4.5);
            p.setPen(shadowPen);
            p.drawPath(path);
            p.setPen(geomPen);
            p.drawPath(path);
            drawVertex(p, 3.0, 15.5);
            drawVertex(p, 10.0, 10.0);
            drawVertex(p, 17.0, 4.5);
            break;
        }
        case CadIconId::DrawEllipse: {
            p.save();
            p.translate(10.0, 10.0);
            p.rotate(-25.0);
            p.setPen(shadowPen);
            p.drawEllipse(QPointF{0.0, 0.0}, 7.2, 4.2);
            p.setPen(geomPen);
            p.drawEllipse(QPointF{0.0, 0.0}, 7.2, 4.2);
            p.restore();
            drawVertex(p, 10.0, 10.0);
            break;
        }
        case CadIconId::DrawEllipseArc: {
            p.setPen(shadowPen);
            p.drawArc(QRectF{2.5, 5.5, 15.0, 9.0}, 25 * 16, 230 * 16);
            p.setPen(geomPen);
            p.drawArc(QRectF{2.5, 5.5, 15.0, 9.0}, 25 * 16, 230 * 16);
            drawVertex(p, 16.0, 8.0);
            drawVertex(p, 6.0, 13.8);
            break;
        }
        case CadIconId::DrawInsertBlock: {
            p.setPen(QPen{kGeomShadow, 1.2});
            p.setBrush(QColor{0x54, 0x8a, 0xf7});
            p.drawRect(QRectF{4.5, 8.0, 11.0, 8.5});
            p.setBrush(kAccentGold);
            p.drawPolygon(QPolygonF{QPointF{3.5, 8.0}, QPointF{10.0, 3.0}, QPointF{16.5, 8.0}});
            drawVertex(p, 4.5, 16.5, kAccentRed);
            break;
        }
        case CadIconId::DrawMakeBlock: {
            p.setPen(QPen{kGeomShadow, 1.2});
            p.setBrush(kPaperFill);
            p.drawRect(QRectF{3.5, 6.5, 9.0, 9.5});
            drawContrastedLine(p, QPointF{14.5, 3.5}, QPointF{14.5, 10.5}, kAccentGold, 1.8);
            drawContrastedLine(p, QPointF{11.0, 7.0}, QPointF{18.0, 7.0}, kAccentGold, 1.8);
            break;
        }
        case CadIconId::DrawPoint: {
            drawContrastedLine(p, QPointF{4.5, 10.0}, QPointF{15.5, 10.0}, kAccentBlue, 1.4);
            drawContrastedLine(p, QPointF{10.0, 4.5}, QPointF{10.0, 15.5}, kAccentBlue, 1.4);
            p.setPen(QPen{kGeomWhite, 1.4});
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(QPointF{10.0, 10.0}, 3.2, 3.2);
            break;
        }
        case CadIconId::DrawHatch: {
            p.setPen(shadowPen);
            p.drawRect(QRectF{3.5, 3.5, 13.0, 13.0});
            drawContrastedLine(p, QPointF{4.0, 10.0}, QPointF{10.0, 4.0}, kAccentBlue, 1.3);
            drawContrastedLine(p, QPointF{4.0, 15.5}, QPointF{15.5, 4.0}, kAccentBlue, 1.3);
            drawContrastedLine(p, QPointF{9.5, 16.0}, QPointF{16.0, 9.5}, kAccentBlue, 1.3);
            p.setPen(geomPen);
            p.setBrush(Qt::NoBrush);
            p.drawRect(QRectF{3.5, 3.5, 13.0, 13.0});
            break;
        }
        case CadIconId::DrawGradient: {
            QLinearGradient grad{QPointF{10.0, 3.5}, QPointF{10.0, 16.5}};
            grad.setColorAt(0.0, kAccentBlue);
            grad.setColorAt(1.0, Qt::white);
            p.setPen(QPen{kGeomShadow, 1.2});
            p.setBrush(grad);
            p.drawRect(QRectF{3.5, 3.5, 13.0, 13.0});
            break;
        }
        case CadIconId::DrawRegion: {
            p.setPen(QPen{kGeomShadow, 1.3});
            p.setBrush(kPaperFill);
            p.drawPolygon(QPolygonF{
                QPointF{3.5, 3.5}, QPointF{11.5, 3.5}, QPointF{16.5, 8.5},
                QPointF{16.5, 16.5}, QPointF{3.5, 16.5}
            });
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(QPointF{8.5, 11.0}, 2.5, 2.5);
            break;
        }
        case CadIconId::DrawMText: {
            QFont f = p.font();
            f.setPixelSize(15);
            f.setBold(true);
            p.setFont(f);
            p.setPen(kGeomShadow);
            p.drawText(QRectF{1.0, 1.0, 19.0, 19.0}, Qt::AlignCenter, QStringLiteral("A"));
            p.setPen(kGeomWhite);
            p.drawText(QRectF{0.0, 0.0, 19.0, 19.0}, Qt::AlignCenter, QStringLiteral("A"));
            break;
        }
        case CadIconId::ModCopy: {
            p.setPen(QPen{kGeomShadow, 1.4});
            p.drawEllipse(QPointF{6.0, 6.0}, 3.2, 3.2);
            p.setPen(QPen{kAccentBlue, 1.5});
            p.drawEllipse(QPointF{7.5, 14.0}, 3.2, 3.2);
            p.drawEllipse(QPointF{14.0, 14.0}, 3.2, 3.2);
            break;
        }
        case CadIconId::ModMirror: {
            p.setPen(QPen{kGeomShadow, 1.4});
            p.drawPolygon(QPolygonF{QPointF{2.5, 15.5}, QPointF{8.2, 15.5}, QPointF{8.2, 4.5}});
            p.setPen(QPen{kAccentBlue, 1.5});
            p.drawPolygon(QPolygonF{QPointF{17.5, 15.5}, QPointF{11.8, 15.5}, QPointF{11.8, 4.5}});
            break;
        }
        case CadIconId::ModOffset: {
            p.setPen(QPen{kGeomShadow, 1.4});
            p.drawArc(QRectF{2.5, 4.5, 10.0, 11.0}, 90 * 16, 180 * 16);
            p.drawLine(QPointF{7.5, 4.5}, QPointF{16.5, 4.5});
            p.drawLine(QPointF{7.5, 15.5}, QPointF{16.5, 15.5});
            p.setPen(QPen{kAccentBlue, 1.5});
            p.drawArc(QRectF{5.5, 7.2, 6.0, 5.6}, 90 * 16, 180 * 16);
            p.drawLine(QPointF{8.5, 7.2}, QPointF{16.5, 7.2});
            p.drawLine(QPointF{8.5, 12.8}, QPointF{16.5, 12.8});
            break;
        }
        case CadIconId::ModArray: {
            p.setPen(QPen{kGeomShadow, 1.3});
            p.drawRect(QRectF{3.5, 3.5, 5.2, 5.2});
            p.setPen(QPen{kAccentBlue, 1.4});
            p.drawRect(QRectF{11.3, 3.5, 5.2, 5.2});
            p.drawRect(QRectF{3.5, 11.3, 5.2, 5.2});
            p.drawRect(QRectF{11.3, 11.3, 5.2, 5.2});
            break;
        }
        case CadIconId::ModMove: {
            drawContrastedLine(p, QPointF{10.0, 2.5}, QPointF{10.0, 17.5}, kGeomShadow, 1.8);
            drawContrastedLine(p, QPointF{2.5, 10.0}, QPointF{17.5, 10.0}, kGeomShadow, 1.8);
            p.setPen(Qt::NoPen);
            p.setBrush(kGeomShadow);
            p.drawPolygon(QPolygonF{QPointF{10.0, 2.0}, QPointF{7.2, 5.5}, QPointF{12.8, 5.5}});
            p.drawPolygon(QPolygonF{QPointF{10.0, 18.0}, QPointF{7.2, 14.5}, QPointF{12.8, 14.5}});
            p.drawPolygon(QPolygonF{QPointF{2.0, 10.0}, QPointF{5.5, 7.2}, QPointF{5.5, 12.8}});
            p.drawPolygon(QPolygonF{QPointF{18.0, 10.0}, QPointF{14.5, 7.2}, QPointF{14.5, 12.8}});
            break;
        }
        case CadIconId::ModRotate: {
            p.setPen(QPen{kGeomShadow, 1.6});
            p.drawArc(QRectF{3.5, 3.5, 13.0, 13.0}, 35 * 16, 270 * 16);
            p.drawLine(QPointF{15.5, 6.5}, QPointF{12.5, 6.5});
            p.drawLine(QPointF{15.5, 6.5}, QPointF{15.5, 3.5});
            break;
        }
        case CadIconId::ModScale: {
            p.setPen(QPen{kGeomShadow, 1.3});
            p.drawRect(QRectF{3.5, 10.0, 5.5, 5.5});
            p.setPen(QPen{kAccentBlue, 1.5});
            p.drawRect(QRectF{3.5, 3.5, 13.0, 12.0});
            break;
        }
        case CadIconId::ModStretch: {
            p.setPen(QPen{kGeomShadow, 1.3});
            p.drawRect(QRectF{3.0, 4.0, 6.0, 12.0});
            p.setPen(QPen{kAccentBlue, 1.4});
            p.drawPolygon(QPolygonF{
                QPointF{9.0, 4.0}, QPointF{14.5, 4.0}, QPointF{17.0, 16.0}, QPointF{9.0, 16.0}
            });
            break;
        }
        case CadIconId::ModExtend: {
            drawContrastedLine(p, QPointF{15.5, 3.0}, QPointF{15.5, 17.0}, kAccentBlue, 1.6);
            drawContrastedLine(p, QPointF{3.0, 10.0}, QPointF{15.0, 10.0}, kGeomShadow, 1.5);
            drawContrastedLine(p, QPointF{15.0, 10.0}, QPointF{12.0, 8.0}, kGeomShadow, 1.4);
            drawContrastedLine(p, QPointF{15.0, 10.0}, QPointF{12.0, 12.0}, kGeomShadow, 1.4);
            break;
        }
        case CadIconId::ModBreakAtPoint: {
            drawContrastedLine(p, QPointF{3.0, 14.5}, QPointF{17.0, 5.5});
            drawVertex(p, 10.0, 10.0, kAccentGold);
            break;
        }
        case CadIconId::ModBreak: {
            p.setPen(QPen{kGeomShadow, 1.4});
            p.drawLine(QPointF{3.5, 6.5}, QPointF{3.5, 15.5});
            p.drawLine(QPointF{3.5, 15.5}, QPointF{16.5, 15.5});
            p.drawLine(QPointF{16.5, 15.5}, QPointF{16.5, 6.5});
            p.drawLine(QPointF{3.5, 6.5}, QPointF{7.0, 6.5});
            p.drawLine(QPointF{13.0, 6.5}, QPointF{16.5, 6.5});
            drawVertex(p, 7.0, 6.5, kAccentBlue);
            drawVertex(p, 13.0, 6.5, kAccentBlue);
            break;
        }
        case CadIconId::ModJoin: {
            drawContrastedLine(p, QPointF{2.5, 10.0}, QPointF{8.5, 10.0}, kAccentBlue, 1.6);
            drawContrastedLine(p, QPointF{11.5, 10.0}, QPointF{17.5, 10.0}, kAccentBlue, 1.6);
            p.setPen(Qt::NoPen);
            p.setBrush(kAccentBlue);
            p.drawPolygon(QPolygonF{QPointF{9.5, 10.0}, QPointF{6.5, 7.8}, QPointF{6.5, 12.2}});
            p.drawPolygon(QPolygonF{QPointF{10.5, 10.0}, QPointF{13.5, 7.8}, QPointF{13.5, 12.2}});
            break;
        }
        case CadIconId::ModChamfer: {
            drawContrastedLine(p, QPointF{4.0, 16.5}, QPointF{4.0, 9.5}, kGeomShadow, 1.5);
            drawContrastedLine(p, QPointF{10.5, 4.0}, QPointF{16.5, 4.0}, kGeomShadow, 1.5);
            drawContrastedLine(p, QPointF{4.0, 9.5}, QPointF{10.5, 4.0}, kAccentBlue, 1.7);
            break;
        }
        case CadIconId::ModFillet: {
            drawContrastedLine(p, QPointF{4.0, 16.5}, QPointF{4.0, 10.0}, kGeomShadow, 1.5);
            drawContrastedLine(p, QPointF{10.0, 4.0}, QPointF{16.5, 4.0}, kGeomShadow, 1.5);
            p.setPen(QPen{kAccentBlue, 1.7});
            p.drawArc(QRectF{4.0, 4.0, 12.0, 12.0}, 90 * 16, 90 * 16);
            break;
        }
        case CadIconId::ModBlend: {
            drawContrastedLine(p, QPointF{2.5, 15.0}, QPointF{7.0, 15.0});
            drawContrastedLine(p, QPointF{13.0, 5.0}, QPointF{17.5, 5.0});
            QPainterPath path;
            path.moveTo(7.0, 15.0);
            path.cubicTo(11.0, 15.0, 9.0, 5.0, 13.0, 5.0);
            p.setPen(cyanPen);
            p.drawPath(path);
            break;
        }
        case CadIconId::ModExplode: {
            p.setPen(QPen{kGeomShadow, 1.2});
            p.setBrush(kPaperFill);
            p.drawRect(QRectF{3.5, 7.5, 8.5, 8.5});
            p.setPen(QPen{kAccentBlue, 1.3});
            p.setBrush(QColor{0x54, 0x8a, 0xf7, 120});
            p.drawPolygon(QPolygonF{
                QPointF{4.5, 5.5}, QPointF{8.0, 2.5}, QPointF{16.5, 2.5}, QPointF{13.0, 5.5}
            });
            p.drawPolygon(QPolygonF{
                QPointF{14.0, 6.5}, QPointF{17.0, 4.0}, QPointF{17.0, 12.5}, QPointF{14.0, 15.0}
            });
            break;
        }
        // =====================================================================
        // Status Bar Icons (AutoCAD 2027)
        // =====================================================================
        case CadIconId::StatusGrid: {
            p.setPen(QPen{QColor{0xce, 0xd0, 0xd6}, 1.3});
            for (double v : {5.0, 10.0, 15.0}) {
                p.drawLine(QPointF{3.0, v}, QPointF{17.0, v});
                p.drawLine(QPointF{v, 3.0}, QPointF{v, 17.0});
            }
            break;
        }
        case CadIconId::StatusSnapMode: {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor{0xce, 0xd0, 0xd6});
            for (double y : {5.0, 10.0, 15.0}) {
                for (double x : {5.0, 10.0, 15.0}) {
                    p.drawRect(QRectF{x - 1.2, y - 1.2, 2.4, 2.4});
                }
            }
            break;
        }
        case CadIconId::StatusOrtho: {
            p.setPen(QPen{QColor{0xce, 0xd0, 0xd6}, 1.4});
            p.drawLine(QPointF{4.5, 3.5}, QPointF{4.5, 15.5});
            p.drawLine(QPointF{4.5, 15.5}, QPointF{16.5, 15.5});
            p.setPen(QPen{QColor{0xce, 0xd0, 0xd6}, 1.1});
            p.setBrush(Qt::NoBrush);
            p.drawRect(QRectF{4.5, 11.0, 4.5, 4.5});
            break;
        }
        case CadIconId::StatusPolar: {
            p.setPen(QPen{QColor{0xce, 0xd0, 0xd6}, 1.3});
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(QPointF{9.5, 10.0}, 6.0, 6.0);
            p.drawLine(QPointF{9.5, 10.0}, QPointF{17.0, 10.0});
            p.drawLine(QPointF{9.5, 10.0}, QPointF{14.5, 5.0});
            break;
        }
        case CadIconId::StatusIsoDraft:
        case CadIconId::StatusIsoplaneLeft: {
            p.setPen(QPen{QColor{0x5f, 0xb8, 0x65}, 1.4});
            p.drawLine(QPointF{10.0, 2.5}, QPointF{10.0, 17.5});
            p.setPen(QPen{QColor{0xdb, 0x5c, 0x5c}, 1.4});
            p.drawLine(QPointF{3.5, 4.5}, QPointF{16.5, 15.5});
            p.setPen(QPen{Qt::white, 1.1});
            p.setBrush(QColor{0x39, 0x3b, 0x40});
            p.drawRect(QRectF{8.6, 8.6, 2.8, 2.8});
            break;
        }
        case CadIconId::StatusIsoplaneTop: {
            p.setPen(QPen{QColor{0x5f, 0xb8, 0x65}, 1.4});
            p.drawLine(QPointF{3.0, 13.5}, QPointF{17.0, 6.5});
            p.setPen(QPen{QColor{0xdb, 0x5c, 0x5c}, 1.4});
            p.drawLine(QPointF{3.0, 6.5}, QPointF{17.0, 13.5});
            p.setPen(QPen{Qt::white, 1.1});
            p.setBrush(QColor{0x39, 0x3b, 0x40});
            p.drawRect(QRectF{8.6, 8.6, 2.8, 2.8});
            break;
        }
        case CadIconId::StatusIsoplaneRight: {
            p.setPen(QPen{QColor{0x5f, 0xb8, 0x65}, 1.4});
            p.drawLine(QPointF{10.0, 2.5}, QPointF{10.0, 17.5});
            p.setPen(QPen{QColor{0xdb, 0x5c, 0x5c}, 1.4});
            p.drawLine(QPointF{3.5, 15.5}, QPointF{16.5, 4.5});
            p.setPen(QPen{Qt::white, 1.1});
            p.setBrush(QColor{0x39, 0x3b, 0x40});
            p.drawRect(QRectF{8.6, 8.6, 2.8, 2.8});
            break;
        }
        case CadIconId::StatusOTrack: {
            p.setPen(QPen{QColor{0xce, 0xd0, 0xd6}, 1.3});
            p.drawLine(QPointF{3.5, 15.5}, QPointF{14.5, 4.5});
            p.drawLine(QPointF{3.5, 15.5}, QPointF{16.5, 15.5});
            p.setBrush(kPaperFill);
            p.drawRect(QRectF{7.6, 9.6, 2.6, 2.6});
            break;
        }
        case CadIconId::StatusOSnap: {
            p.setPen(QPen{QColor{0xce, 0xd0, 0xd6}, 1.3});
            p.setBrush(Qt::NoBrush);
            p.drawRect(QRectF{5.0, 5.0, 11.5, 11.5});
            p.setBrush(QColor{0x54, 0x8a, 0xf7});
            p.drawRect(QRectF{3.0, 3.0, 4.2, 4.2});
            break;
        }
        case CadIconId::StatusAnnoVis: {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor{0xce, 0xd0, 0xd6});
            p.drawPolygon(QPolygonF{
                QPointF{9.0, 3.0}, QPointF{14.5, 16.5}, QPointF{9.0, 13.5}, QPointF{3.5, 16.5}
            });
            p.setBrush(QColor{0x54, 0x8a, 0xf7});
            p.drawEllipse(QPointF{9.0, 10.5}, 1.8, 1.8);
            p.setPen(QPen{QColor{0xce, 0xd0, 0xd6}, 1.2});
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(QPointF{15.2, 5.2}, 2.4, 2.4);
            break;
        }
        case CadIconId::StatusAutoScale: {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor{0xce, 0xd0, 0xd6});
            p.drawPolygon(QPolygonF{
                QPointF{8.5, 3.5}, QPointF{14.0, 16.5}, QPointF{8.5, 13.5}, QPointF{3.0, 16.5}
            });
            p.setBrush(QColor{0x39, 0x3b, 0x40});
            p.drawEllipse(QPointF{8.5, 10.8}, 1.7, 1.7);
            p.setPen(QPen{QColor{0xce, 0xd0, 0xd6}, 1.3});
            p.drawLine(QPointF{16.0, 3.0}, QPointF{13.8, 6.8});
            p.drawLine(QPointF{13.8, 6.8}, QPointF{16.5, 6.8});
            p.drawLine(QPointF{16.5, 6.8}, QPointF{14.2, 10.5});
            break;
        }
        case CadIconId::StatusAnnoScale: {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor{0xce, 0xd0, 0xd6});
            p.drawPolygon(QPolygonF{
                QPointF{10.0, 3.5}, QPointF{15.5, 16.5}, QPointF{10.0, 13.5}, QPointF{4.5, 16.5}
            });
            p.setBrush(QColor{0x39, 0x3b, 0x40});
            p.drawEllipse(QPointF{10.0, 10.8}, 1.8, 1.8);
            break;
        }
        case CadIconId::StatusWorkspaceGear: {
            p.setPen(QPen{QColor{0xce, 0xd0, 0xd6}, 2.0});
            p.drawLine(QPointF{10.0, 2.8}, QPointF{10.0, 17.2});
            p.drawLine(QPointF{2.8, 10.0}, QPointF{17.2, 10.0});
            p.drawLine(QPointF{4.8, 4.8}, QPointF{15.2, 15.2});
            p.drawLine(QPointF{15.2, 4.8}, QPointF{4.8, 15.2});
            p.setPen(Qt::NoPen);
            p.setBrush(QColor{0xce, 0xd0, 0xd6});
            p.drawEllipse(QPointF{10.0, 10.0}, 5.0, 5.0);
            p.setBrush(QColor{0x39, 0x3b, 0x40});
            p.drawEllipse(QPointF{10.0, 10.0}, 2.2, 2.2);
            break;
        }
        case CadIconId::StatusAnnoMonitor: {
            p.setPen(QPen{QColor{0xce, 0xd0, 0xd6}, 1.8});
            p.drawLine(QPointF{10.0, 4.0}, QPointF{10.0, 16.0});
            p.drawLine(QPointF{4.0, 10.0}, QPointF{16.0, 10.0});
            break;
        }
        case CadIconId::StatusIsolateObjects: {
            p.setPen(QPen{QColor{0xce, 0xd0, 0xd6}, 1.2});
            p.setBrush(Qt::NoBrush);
            p.drawRect(QRectF{3.0, 3.0, 5.5, 5.5});
            p.drawEllipse(QPointF{14.0, 8.5}, 3.0, 3.0);
            p.drawPolygon(QPolygonF{QPointF{7.5, 11.0}, QPointF{11.0, 16.8}, QPointF{4.0, 16.8}});
            break;
        }
        case CadIconId::StatusCleanScreen: {
            p.setPen(QPen{QColor{0xce, 0xd0, 0xd6}, 1.2});
            p.setBrush(Qt::NoBrush);
            p.drawRect(QRectF{3.0, 4.0, 14.0, 12.0});
            p.drawLine(QPointF{5.0, 6.0}, QPointF{8.0, 6.0});
            p.drawLine(QPointF{5.0, 6.0}, QPointF{5.0, 9.0});
            p.drawLine(QPointF{15.0, 14.0}, QPointF{12.0, 14.0});
            p.drawLine(QPointF{15.0, 14.0}, QPointF{15.0, 11.0});
            break;
        }
        case CadIconId::StatusCustomize: {
            p.setPen(QPen{QColor{0xce, 0xd0, 0xd6}, 1.8});
            p.drawLine(QPointF{3.5, 5.5}, QPointF{16.5, 5.5});
            p.drawLine(QPointF{3.5, 10.0}, QPointF{16.5, 10.0});
            p.drawLine(QPointF{3.5, 14.5}, QPointF{16.5, 14.5});
            break;
        }
        // =====================================================================
        // 2D Object Snap (OSNAP) Popup Menu Icons (Screenshot 5)
        // =====================================================================
        case CadIconId::OsnapEndpoint: {
            p.setPen(QPen{QColor{0xce, 0xd0, 0xd6}, 1.3});
            p.drawLine(QPointF{4.5, 15.5}, QPointF{15.5, 4.5});
            p.setPen(QPen{QColor{0xe0, 0x88, 0x55}, 1.2});
            p.setBrush(Qt::NoBrush);
            p.drawRect(QRectF{2.8, 13.8, 3.6, 3.6});
            p.drawRect(QRectF{13.6, 2.6, 3.6, 3.6});
            break;
        }
        case CadIconId::OsnapMidpoint: {
            p.setPen(QPen{QColor{0xce, 0xd0, 0xd6}, 1.3});
            p.drawLine(QPointF{3.5, 16.5}, QPointF{16.5, 3.5});
            p.setPen(QPen{QColor{0xe0, 0x88, 0x55}, 1.2});
            p.setBrush(Qt::NoBrush);
            p.drawRect(QRectF{8.2, 8.2, 3.6, 3.6});
            break;
        }
        case CadIconId::OsnapCenter: {
            p.setPen(QPen{QColor{0xce, 0xd0, 0xd6}, 1.3});
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(QPointF{10.0, 10.0}, 6.5, 6.5);
            p.setPen(QPen{QColor{0xe0, 0x88, 0x55}, 1.2});
            p.drawRect(QRectF{8.2, 8.2, 3.6, 3.6});
            break;
        }
        case CadIconId::OsnapGeometricCenter: {
            p.setPen(QPen{QColor{0xce, 0xd0, 0xd6}, 1.3});
            p.setBrush(Qt::NoBrush);
            p.drawRect(QRectF{3.5, 3.5, 13.0, 13.0});
            p.setPen(QPen{QColor{0xe0, 0x88, 0x55}, 1.2});
            p.drawRect(QRectF{8.2, 8.2, 3.6, 3.6});
            break;
        }
        case CadIconId::OsnapNode: {
            p.setPen(QPen{QColor{0xe0, 0x88, 0x55}, 1.3});
            p.setBrush(Qt::NoBrush);
            p.drawRect(QRectF{8.0, 8.0, 4.0, 4.0});
            break;
        }
        case CadIconId::OsnapQuadrant: {
            p.setPen(QPen{QColor{0xce, 0xd0, 0xd6}, 1.2});
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(QPointF{10.0, 10.0}, 6.0, 6.0);
            p.setPen(QPen{QColor{0xe0, 0x88, 0x55}, 1.2});
            p.drawRect(QRectF{8.4, 2.4, 3.2, 3.2});
            p.drawRect(QRectF{8.4, 14.4, 3.2, 3.2});
            p.drawRect(QRectF{2.4, 8.4, 3.2, 3.2});
            p.drawRect(QRectF{14.4, 8.4, 3.2, 3.2});
            break;
        }
        case CadIconId::OsnapIntersection: {
            p.setPen(QPen{QColor{0xce, 0xd0, 0xd6}, 1.3});
            p.drawLine(QPointF{3.5, 3.5}, QPointF{16.5, 16.5});
            p.drawLine(QPointF{16.5, 3.5}, QPointF{3.5, 16.5});
            p.setPen(QPen{QColor{0xe0, 0x88, 0x55}, 1.2});
            p.setBrush(Qt::NoBrush);
            p.drawRect(QRectF{8.2, 8.2, 3.6, 3.6});
            break;
        }
        case CadIconId::OsnapExtension: {
            p.setPen(QPen{QColor{0xce, 0xd0, 0xd6}, 1.4});
            p.drawLine(QPointF{2.5, 10.0}, QPointF{10.5, 10.0});
            p.drawPoint(QPointF{12.8, 10.0});
            p.drawPoint(QPointF{15.0, 10.0});
            p.drawPoint(QPointF{17.2, 10.0});
            break;
        }
        case CadIconId::OsnapInsertion: {
            p.setPen(QPen{QColor{0xce, 0xd0, 0xd6}, 1.2});
            p.setBrush(Qt::NoBrush);
            p.drawRect(QRectF{4.0, 4.5, 8.0, 7.5});
            p.drawEllipse(QPointF{13.0, 11.5}, 3.5, 3.5);
            p.setPen(QPen{QColor{0xe0, 0x88, 0x55}, 1.2});
            p.drawRect(QRectF{2.8, 10.5, 3.4, 3.4});
            break;
        }
        case CadIconId::OsnapPerpendicular: {
            p.setPen(QPen{QColor{0xce, 0xd0, 0xd6}, 1.3});
            p.drawLine(QPointF{3.5, 14.5}, QPointF{16.5, 14.5});
            p.drawLine(QPointF{10.0, 4.0}, QPointF{10.0, 14.5});
            p.setPen(QPen{QColor{0xe0, 0x88, 0x55}, 1.2});
            p.setBrush(Qt::NoBrush);
            p.drawRect(QRectF{8.2, 12.7, 3.6, 3.6});
            break;
        }
        case CadIconId::OsnapTangent: {
            p.setPen(QPen{QColor{0xce, 0xd0, 0xd6}, 1.3});
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(QPointF{10.5, 11.5}, 5.0, 5.0);
            p.drawLine(QPointF{3.5, 4.5}, QPointF{16.0, 8.5});
            p.setPen(QPen{QColor{0xe0, 0x88, 0x55}, 1.2});
            p.drawRect(QRectF{6.8, 4.8, 3.4, 3.4});
            break;
        }
        case CadIconId::OsnapNearest: {
            p.setPen(QPen{QColor{0xce, 0xd0, 0xd6}, 1.3});
            p.drawLine(QPointF{3.5, 16.5}, QPointF{16.5, 3.5});
            p.setPen(QPen{QColor{0xe0, 0x88, 0x55}, 1.2});
            p.setBrush(Qt::NoBrush);
            p.drawRect(QRectF{8.2, 8.2, 3.4, 3.4});
            p.setPen(QPen{QColor{0xce, 0xd0, 0xd6}, 1.2});
            p.drawRect(QRectF{12.5, 12.5, 3.2, 3.2});
            break;
        }
        case CadIconId::OsnapApparentIntersection: {
            QPen dashed{QColor{0x43, 0x45, 0x4a}, 1.3, Qt::DashLine};
            p.setPen(dashed);
            p.drawLine(QPointF{3.5, 3.5}, QPointF{16.5, 16.5});
            p.drawLine(QPointF{16.5, 3.5}, QPointF{3.5, 16.5});
            p.setPen(QPen{QColor{0xe0, 0x88, 0x55}, 1.2});
            p.setBrush(Qt::NoBrush);
            p.drawRect(QRectF{8.2, 8.2, 3.6, 3.6});
            break;
        }
        case CadIconId::OsnapParallel: {
            p.setPen(QPen{QColor{0xce, 0xd0, 0xd6}, 1.3});
            p.drawLine(QPointF{3.5, 14.5}, QPointF{14.5, 3.5});
            p.drawLine(QPointF{6.0, 17.0}, QPointF{17.0, 6.0});
            break;
        }
        default: {
            drawPaperSheet(p, 4.0, 3.0, 12.0, 14.0);
            break;
        }
    }

    return withDisabledMode(QIcon{pix}, pix);
}


QIcon CadIcons::colorSwatchIcon(const QColor& color) {
    QPixmap pix{14, 14};
    pix.fill(Qt::transparent);

    QPainter p{&pix};
    p.setPen(QPen{QColor{0xce, 0xd0, 0xd6}, 1.0});
    p.setBrush(color);
    p.drawRect(1, 1, 11, 11);
    return QIcon{pix};
}

} // namespace microcad::ui
