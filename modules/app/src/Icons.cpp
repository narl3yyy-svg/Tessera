#include "Icons.h"

#include <QAbstractButton>
#include <QAction>
#include <QHash>

#include <array>
#include <cmath>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>

namespace tsr::app {

namespace {

// All command icons are drawn here from simple geometry, so the project
// ships no third-party artwork. 64x64 logical canvas.
QColor kLine(40, 52, 68);
QColor kTop(170, 205, 240);
QColor kLeft(110, 160, 215);
QColor kRight(70, 125, 190);
QColor kAccent(246, 116, 0);
// Filled shapes get a dark outline in either theme, as the familiar icons
// have; open strokes (sketch curves) use the theme's line colour, bold.
QColor kOutline(28, 38, 50);
QColor kPoint(34, 128, 238);
// Fixed greys (not the theme's line colour, which is light on dark themes).
const QColor kGreyTop(206, 211, 218), kGreyLeft(160, 167, 178), kGreyRight(128, 136, 148);
const QColor kCavity(52, 62, 76);   // inside a hole or a hollow, in shadow
bool gDark = false;
QHash<QString, QIcon>& cache() {
  static QHash<QString, QIcon> c;
  return c;
}

void face(QPainter& p, const QPolygonF& poly, const QColor& c) {
  p.setBrush(c);
  p.drawPolygon(poly);
}

void box(QPainter& p) {
  const QPointF t(32, 8), l(8, 20), r(56, 20), c(32, 32), bl(8, 46), br(56, 46), b(32, 58);
  face(p, {t, r, c, l}, kTop);
  face(p, {l, c, b, bl}, kLeft);
  face(p, {c, r, br, b}, kRight);
}

void cylinder(QPainter& p, double topW = 22) {
  QPainterPath body;
  body.moveTo(32 - 22, 16);
  body.lineTo(32 - 22, 48);
  body.arcTo(QRectF(10, 40, 44, 16), 180, 180);
  body.lineTo(32 + 22, 16);
  body.closeSubpath();
  QLinearGradient g(10, 0, 54, 0);
  g.setColorAt(0, kLeft);
  g.setColorAt(1, kRight);
  p.setBrush(g);
  p.drawPath(body);
  p.setBrush(kTop);
  p.drawEllipse(QRectF(32 - topW, 8, 2 * topW, 16));
}

void cone(QPainter& p) {
  QPainterPath body;
  body.moveTo(32, 6);
  body.lineTo(10, 48);
  body.arcTo(QRectF(10, 40, 44, 16), 180, 180);
  body.closeSubpath();
  QLinearGradient g(10, 0, 54, 0);
  g.setColorAt(0, kLeft);
  g.setColorAt(1, kRight);
  p.setBrush(g);
  p.drawPath(body);
}

void sphere(QPainter& p) {
  QRadialGradient g(QPointF(24, 22), 34);
  g.setColorAt(0, QColor(225, 238, 252));
  g.setColorAt(0.5, kLeft);
  g.setColorAt(1, kRight.darker(120));
  p.setBrush(g);
  p.drawEllipse(QRectF(8, 8, 48, 48));
  p.setBrush(Qt::NoBrush);
  p.setPen(QPen(kLine, 1.2, Qt::DotLine));
  p.drawEllipse(QRectF(8, 26, 48, 12));
}

void torus(QPainter& p) {
  QPainterPath ring;
  ring.addEllipse(QRectF(4, 16, 56, 32));
  ring.addEllipse(QRectF(20, 26, 24, 12));
  ring.setFillRule(Qt::OddEvenFill);
  QLinearGradient g(0, 16, 0, 48);
  g.setColorAt(0, kTop);
  g.setColorAt(1, kRight);
  p.setBrush(g);
  p.drawPath(ring);
}

void parameters(QPainter& p) {
  p.setBrush(QColor(250, 250, 252));
  p.drawRoundedRect(QRectF(8, 8, 48, 48), 4, 4);
  QFont f = p.font();
  f.setPixelSize(30);
  f.setItalic(true);
  f.setBold(true);
  p.setFont(f);
  p.setPen(kRight);
  p.drawText(QRectF(8, 4, 48, 48), Qt::AlignCenter, QStringLiteral("fx"));
  p.setPen(QPen(kAccent, 3));
  p.drawLine(QPointF(16, 48), QPointF(48, 48));
}

void orbit(QPainter& p) {
  p.setBrush(Qt::NoBrush);
  p.setPen(QPen(kLine, 3));
  p.drawEllipse(QRectF(8, 20, 48, 24));
  p.setBrush(kLeft);
  p.setPen(QPen(kLine, 2));
  p.drawEllipse(QRectF(22, 22, 20, 20));
  p.setBrush(kLine);
  p.drawPolygon(QPolygonF({QPointF(50, 40), QPointF(58, 34), QPointF(58, 46)}));
}

void pan(QPainter& p) {
  p.setPen(QPen(kLine, 3));
  p.drawLine(QPointF(32, 8), QPointF(32, 56));
  p.drawLine(QPointF(8, 32), QPointF(56, 32));
  p.setBrush(kLine);
  for (auto [x, y, dx, dy] : {std::array<double, 4>{32, 6, 0, 1}, {32, 58, 0, -1}, {6, 32, 1, 0}, {58, 32, -1, 0}})
    p.drawPolygon(QPolygonF({QPointF(x, y), QPointF(x + 8 * dx + 6 * dy, y + 8 * dy + 6 * dx),
                             QPointF(x + 8 * dx - 6 * dy, y + 8 * dy - 6 * dx)}));
}

void home(QPainter& p) {
  face(p, {QPointF(32, 8), QPointF(58, 30), QPointF(6, 30)}, kRight);
  face(p, {QPointF(14, 30), QPointF(50, 30), QPointF(50, 56), QPointF(14, 56)}, kTop);
  face(p, {QPointF(27, 40), QPointF(37, 40), QPointF(37, 56), QPointF(27, 56)}, kLeft);
}

void fit(QPainter& p) {
  p.setBrush(Qt::NoBrush);
  p.setPen(QPen(kLine, 3));
  for (auto [x, y, sx, sy] : {std::array<int, 4>{6, 6, 1, 1}, {58, 6, -1, 1}, {6, 58, 1, -1}, {58, 58, -1, -1}}) {
    p.drawLine(x, y, x + 14 * sx, y);
    p.drawLine(x, y, x, y + 14 * sy);
  }
  p.setPen(QPen(kLine, 2));
  box(p);
}

void arrow(QPainter& p, bool mirrored) {
  if (mirrored) {
    p.translate(64, 0);
    p.scale(-1, 1);
  }
  QPainterPath path;
  path.moveTo(16, 26);
  path.cubicTo(30, 10, 56, 14, 54, 40);
  p.setBrush(Qt::NoBrush);
  p.setPen(QPen(kRight, 6, Qt::SolidLine, Qt::RoundCap));
  p.drawPath(path);
  p.setPen(Qt::NoPen);
  p.setBrush(kRight);
  p.drawPolygon(QPolygonF({QPointF(6, 14), QPointF(26, 36), QPointF(4, 38)}));
}

void save(QPainter& p) {
  face(p, {QPointF(8, 8), QPointF(48, 8), QPointF(56, 16), QPointF(56, 56), QPointF(8, 56)}, kRight);
  face(p, {QPointF(18, 8), QPointF(44, 8), QPointF(44, 24), QPointF(18, 24)}, QColor(235, 240, 246));
  face(p, {QPointF(16, 34), QPointF(48, 34), QPointF(48, 56), QPointF(16, 56)}, QColor(250, 250, 252));
}

void document(QPainter& p) {
  face(p, {QPointF(14, 6), QPointF(40, 6), QPointF(52, 18), QPointF(52, 58), QPointF(14, 58)}, QColor(250, 250, 252));
  p.setPen(QPen(kLeft, 3));
  for (int y : {26, 36, 46}) p.drawLine(22, y, 44, y);
}

// Sketch-style icons: dark strokes, blue accents, on a transparent tile.
void stroke(QPainter& p, double w = 5, const QColor& c = kLine) {
  p.setBrush(Qt::NoBrush);
  // Never hairline: at 30 px a 64-unit icon line under 3.5 units vanishes.
  p.setPen(QPen(c, std::max(w, 3.5), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
}
void dot(QPainter& p, double x, double y, const QColor& c = kPoint) {
  // Sketch points: a bright filled dot with a dark rim, readable on any panel.
  p.setPen(QPen(kOutline, 1.5));
  p.setBrush(c == kRight ? kPoint : c);
  p.drawEllipse(QPointF(x, y), 6, 6);
}

void sketchIcon(QPainter& p) {
  face(p, {QPointF(4, 40), QPointF(32, 26), QPointF(60, 40), QPointF(32, 54)}, QColor(225, 235, 248));
  stroke(p, 3, kRight);
  p.drawRect(QRectF(22, 33, 18, 10));
  stroke(p, 4, kLine);
  p.drawLine(QPointF(40, 8), QPointF(26, 36));
  p.setBrush(kAccent);
  p.drawPolygon(QPolygonF({QPointF(26, 36), QPointF(24, 42), QPointF(30, 38)}));
}

// A fully defined sketch: the sketch icon with a small red lock.
void sketchLockedIcon(QPainter& p) {
  sketchIcon(p);
  const QColor red(210, 50, 45);
  p.setBrush(Qt::NoBrush);
  p.setPen(QPen(red, 4));
  p.drawArc(QRectF(41, 30, 14, 16), 0, 180 * 16);
  p.drawLine(QPointF(41, 38), QPointF(41, 42));
  p.drawLine(QPointF(55, 38), QPointF(55, 42));
  p.setPen(Qt::NoPen);
  p.setBrush(red);
  p.drawRoundedRect(QRectF(37, 40, 22, 18), 3, 3);
}

// Project: an edge above, dashed down onto the sketch plane.
void projectIcon(QPainter& p) {
  face(p, {QPointF(4, 44), QPointF(32, 30), QPointF(60, 44), QPointF(32, 58)}, QColor(225, 235, 248));
  stroke(p, 4, kAccent);
  p.drawLine(QPointF(14, 18), QPointF(44, 8));
  QPen dash(QColor(150, 90, 200), 3, Qt::DashLine);
  p.setPen(dash);
  p.drawLine(QPointF(14, 18), QPointF(14, 44));
  p.drawLine(QPointF(44, 8), QPointF(44, 36));
  p.setPen(QPen(QColor(150, 90, 200), 4));
  p.drawLine(QPointF(14, 44), QPointF(44, 36));
}

// Midpoint Line: a line with its middle marked, growing both ways.
void midpointLineIcon(QPainter& p) {
  stroke(p, 4, kLine);
  p.drawLine(QPointF(8, 52), QPointF(56, 12));
  p.setPen(Qt::NoPen);
  p.setBrush(kAccent);
  p.drawEllipse(QPointF(32, 32), 6, 6);
  p.setBrush(QColor(80, 80, 80));
  p.drawEllipse(QPointF(8, 52), 4, 4);
  p.drawEllipse(QPointF(56, 12), 4, 4);
}

// Include 3D Geometry: a box corner standing above the sketch plane, its
// edges kept in space (purple), no projection lines.
void include3dIcon(QPainter& p) {
  face(p, {QPointF(4, 46), QPointF(32, 32), QPointF(60, 46), QPointF(32, 60)}, QColor(225, 235, 248));
  p.setPen(QPen(QColor(150, 90, 200), 4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
  p.drawLine(QPointF(32, 40), QPointF(32, 12));
  p.drawLine(QPointF(32, 12), QPointF(12, 4 + 14));
  p.drawLine(QPointF(32, 12), QPointF(52, 18));
  p.drawLine(QPointF(32, 40), QPointF(14, 32));
  p.drawLine(QPointF(32, 40), QPointF(50, 32));
}

// Pattern on Path: three blocks along a curve.
void pathPatternIcon(QPainter& p) {
  stroke(p, 3, kLine);
  QPainterPath path(QPointF(6, 50));
  path.cubicTo(QPointF(20, 10), QPointF(44, 10), QPointF(58, 50));
  p.setBrush(Qt::NoBrush);
  p.drawPath(path);
  p.setPen(Qt::NoPen);
  p.setBrush(kAccent);
  for (const QPointF c : {QPointF(10, 42), QPointF(32, 20), QPointF(54, 42)}) p.drawRect(QRectF(c.x() - 6, c.y() - 6, 12, 12));
}

// The timeline's history marker: a bar with a grip.
void historyMarkerIcon(QPainter& p) {
  const QColor c(70, 150, 235);
  p.setPen(Qt::NoPen);
  p.setBrush(c);
  p.drawRect(QRectF(29, 6, 6, 52));
  p.drawRoundedRect(QRectF(22, 4, 20, 12), 3, 3);
  p.setPen(QPen(QColor(255, 255, 255), 2));
  for (int x : {27, 32, 37}) p.drawLine(QPointF(x, 7), QPointF(x, 13));
}

void extrudeIcon(QPainter& p) {
  face(p, {QPointF(8, 44), QPointF(32, 32), QPointF(56, 44), QPointF(32, 56)}, kTop);
  face(p, {QPointF(8, 44), QPointF(8, 22), QPointF(32, 10), QPointF(32, 32)}, kLeft);
  face(p, {QPointF(32, 32), QPointF(32, 10), QPointF(56, 22), QPointF(56, 44)}, kRight);
  stroke(p, 4, kAccent);
  p.drawLine(QPointF(32, 30), QPointF(32, 4));
  p.setBrush(kAccent);
  p.drawPolygon(QPolygonF({QPointF(26, 10), QPointF(32, 2), QPointF(38, 10)}));
}

void lineIcon(QPainter& p) {
  stroke(p);
  p.drawLine(QPointF(12, 50), QPointF(52, 14));
  dot(p, 12, 50);
  dot(p, 52, 14);
}

void rectIcon(QPainter& p) {
  stroke(p);
  p.drawRect(QRectF(10, 16, 44, 32));
  dot(p, 10, 48);
  dot(p, 54, 16);
}

void circleIcon(QPainter& p) {
  stroke(p);
  p.drawEllipse(QPointF(32, 32), 22, 22);
  dot(p, 32, 32);
}

void arcIcon(QPainter& p) {
  stroke(p);
  p.drawArc(QRectF(10, 10, 44, 44), 0, 180 * 16);
  dot(p, 32, 32);
  dot(p, 54, 32);
  dot(p, 10, 32);
}

void rect3Icon(QPainter& p) {   // a tilted rectangle from three clicks
  stroke(p);
  const QPointF a(12, 40), b(36, 16), c(52, 32), d(28, 56);
  p.drawPolygon(QPolygonF({a, b, c, d}));
  dot(p, a.x(), a.y());
  dot(p, b.x(), b.y());
  dot(p, c.x(), c.y());
}

void circle2Icon(QPainter& p) {   // a circle through the ends of a diameter
  stroke(p);
  p.drawEllipse(QPointF(32, 32), 22, 22);
  dot(p, 10, 32);
  dot(p, 54, 32);
}

void circle3Icon(QPainter& p) {   // a circle through three points
  stroke(p);
  p.drawEllipse(QPointF(32, 32), 22, 22);
  dot(p, 10, 32);
  dot(p, 32, 10);
  dot(p, 48, 48);
}

void arc3Icon(QPainter& p) {   // an arc through start, end and a point between
  stroke(p);
  p.drawArc(QRectF(10, 14, 44, 44), 0, 180 * 16);
  dot(p, 10, 36);
  dot(p, 54, 36);
  dot(p, 32, 14);
}

void arcTangentIcon(QPainter& p) {   // a line carrying on into an arc, tangent
  stroke(p, 2, kLine);
  p.drawLine(QPointF(6, 46), QPointF(30, 46));
  stroke(p);
  p.drawArc(QRectF(14, 14, 32, 32), -90 * 16, 180 * 16);
  dot(p, 30, 46);
  dot(p, 30, 14);
}

void circleTanIcon(QPainter& p, bool three) {   // a circle in the corner of lines
  stroke(p, 2, kLine);
  p.drawLine(QPointF(6, 54), QPointF(58, 54));
  p.drawLine(QPointF(6, 54), QPointF(40, 6));
  if (three) p.drawLine(QPointF(58, 54), QPointF(40, 6));
  stroke(p);
  p.drawEllipse(QPointF(three ? 36 : 34, 38), 14, 14);
}

void slotOverallIcon(QPainter& p) {   // a slot measured end to end
  stroke(p);
  p.drawRoundedRect(QRectF(8, 22, 48, 20), 10, 10);
  dot(p, 8, 32);
  dot(p, 56, 32);
}

void slotArcIcon(QPainter& p) {   // a curved slot round a centre
  stroke(p);
  p.drawArc(QRectF(8, 8, 48, 48), 20 * 16, 140 * 16);
  p.drawArc(QRectF(20, 20, 24, 24), 20 * 16, 140 * 16);
  dot(p, 32, 32);
}

void ellipseIcon(QPainter& p) {
  stroke(p);
  p.save();
  p.translate(32, 32);
  p.rotate(-25);
  p.drawEllipse(QPointF(0, 0), 25, 14);
  p.restore();
  dot(p, 32, 32);
}

void textIcon(QPainter& p) {   // a capital A on its baseline
  stroke(p);
  p.drawLine(QPointF(14, 52), QPointF(32, 10));
  p.drawLine(QPointF(32, 10), QPointF(50, 52));
  p.drawLine(QPointF(21, 38), QPointF(43, 38));
  dot(p, 10, 54);
}

void textPathIcon(QPainter& p) {   // letters standing on a curve
  stroke(p, 2, kLine);
  p.setBrush(Qt::NoBrush);
  p.drawArc(QRectF(6, 26, 52, 52), 30 * 16, 120 * 16);
  stroke(p);
  p.drawLine(QPointF(16, 34), QPointF(22, 14));
  p.drawLine(QPointF(22, 14), QPointF(30, 30));
  p.drawLine(QPointF(36, 28), QPointF(36, 10));
  p.drawLine(QPointF(36, 10), QPointF(46, 32));
  p.drawLine(QPointF(46, 32), QPointF(48, 14));
}

void sketchRectPatternIcon(QPainter& p) {
  stroke(p);
  for (int i = 0; i < 3; ++i)
    for (int j = 0; j < 2; ++j) p.drawRect(QRectF(8 + i * 17, 16 + j * 18, 12, 12));
}

void sketchCircPatternIcon(QPainter& p) {
  stroke(p);
  for (int k = 0; k < 6; ++k) {
    const double a = k * 3.14159265 / 3;
    p.drawEllipse(QPointF(32 + 20 * std::cos(a), 32 + 20 * std::sin(a)), 5, 5);
  }
  dot(p, 32, 32);
}

void sketchMoveIcon(QPainter& p) {
  stroke(p);
  p.drawLine(QPointF(32, 8), QPointF(32, 56));
  p.drawLine(QPointF(8, 32), QPointF(56, 32));
  for (auto [x, y, dx, dy] : {std::array<double, 4>{32, 8, 1, 1}, {32, 56, 1, -1}, {8, 32, 1, 1}, {56, 32, -1, 1}}) {
    if (y == 8 || y == 56) {
      p.drawLine(QPointF(x, y), QPointF(x - 6, y + 6 * dy));
      p.drawLine(QPointF(x, y), QPointF(x + 6, y + 6 * dy));
    } else {
      p.drawLine(QPointF(x, y), QPointF(x + 6 * dx, y - 6));
      p.drawLine(QPointF(x, y), QPointF(x + 6 * dx, y + 6));
    }
  }
}

void sketchScaleIcon(QPainter& p) {
  stroke(p);
  p.drawRect(QRectF(10, 30, 16, 16));
  p.drawRect(QRectF(10, 14, 36, 32));
  p.drawLine(QPointF(26, 30), QPointF(50, 8));
  p.drawLine(QPointF(50, 8), QPointF(42, 8));
  p.drawLine(QPointF(50, 8), QPointF(50, 16));
}

void breakIcon(QPainter& p) {   // a line split where another crosses it
  stroke(p, 2, kLine);
  p.drawLine(QPointF(32, 8), QPointF(32, 56));
  stroke(p);
  p.drawLine(QPointF(6, 32), QPointF(28, 32));
  p.drawLine(QPointF(36, 32), QPointF(58, 32));
  dot(p, 28, 32);
  dot(p, 36, 32);
}

void intersectIcon(QPainter& p) {   // a plane cutting a cylinder
  stroke(p, 2, kLine);
  p.drawEllipse(QRectF(20, 8, 24, 10));
  p.drawLine(QPointF(20, 13), QPointF(20, 51));
  p.drawLine(QPointF(44, 13), QPointF(44, 51));
  stroke(p);
  p.drawEllipse(QRectF(20, 27, 24, 10));
  p.drawLine(QPointF(6, 40), QPointF(58, 24));
}

void pointIcon(QPainter& p) {
  stroke(p, 2, kLine);
  p.drawLine(QPointF(32, 14), QPointF(32, 50));
  p.drawLine(QPointF(14, 32), QPointF(50, 32));
  dot(p, 32, 32, kAccent);
}

void dimensionIcon(QPainter& p) {
  stroke(p, 3);
  p.drawLine(QPointF(8, 22), QPointF(8, 46));
  p.drawLine(QPointF(56, 22), QPointF(56, 46));
  p.drawLine(QPointF(10, 34), QPointF(54, 34));
  p.setBrush(kLine);
  p.drawPolygon(QPolygonF({QPointF(10, 34), QPointF(18, 30), QPointF(18, 38)}));
  p.drawPolygon(QPolygonF({QPointF(54, 34), QPointF(46, 30), QPointF(46, 38)}));
  QFont f = p.font();
  f.setPixelSize(16);
  f.setBold(true);
  p.setFont(f);
  p.setPen(kRight);
  p.drawText(QRectF(8, 6, 48, 24), Qt::AlignCenter, QStringLiteral("10"));
}

void constraintIcon(QPainter& p, const QString& kind) {
  stroke(p, 4);
  if (kind == QLatin1String("coincident")) {
    p.drawLine(QPointF(8, 50), QPointF(32, 32));
    p.drawLine(QPointF(32, 32), QPointF(56, 44));
    dot(p, 32, 32, kAccent);
  } else if (kind == QLatin1String("horizontal-vertical")) {
    p.drawLine(QPointF(8, 46), QPointF(40, 46));
    p.drawLine(QPointF(50, 10), QPointF(50, 46));
    dot(p, 8, 46);
    dot(p, 50, 10);
  } else if (kind == QLatin1String("parallel")) {
    p.drawLine(QPointF(10, 40), QPointF(40, 10));
    p.drawLine(QPointF(24, 54), QPointF(54, 24));
  } else if (kind == QLatin1String("perpendicular")) {
    p.drawLine(QPointF(10, 52), QPointF(54, 52));
    p.drawLine(QPointF(32, 52), QPointF(32, 10));
    stroke(p, 2, kAccent);
    p.drawRect(QRectF(32, 42, 10, 10));
  } else if (kind == QLatin1String("equal")) {
    p.drawLine(QPointF(14, 24), QPointF(50, 24));
    p.drawLine(QPointF(14, 40), QPointF(50, 40));
  } else if (kind == QLatin1String("tangent")) {
    p.drawEllipse(QPointF(30, 36), 16, 16);
    p.drawLine(QPointF(6, 20), QPointF(58, 20));
  } else if (kind == QLatin1String("fix")) {
    p.setBrush(kTop);
    p.drawRoundedRect(QRectF(14, 28, 36, 26), 4, 4);
    p.setBrush(Qt::NoBrush);
    p.drawArc(QRectF(20, 10, 24, 30), 0, 180 * 16);
    p.drawLine(QPointF(20, 25), QPointF(20, 28));
    p.drawLine(QPointF(44, 25), QPointF(44, 28));
  } else if (kind == QLatin1String("midpoint")) {
    p.drawLine(QPointF(8, 44), QPointF(56, 20));
    dot(p, 32, 32, kAccent);
  } else if (kind == QLatin1String("collinear")) {
    p.drawLine(QPointF(4, 46), QPointF(26, 34));
    p.drawLine(QPointF(38, 28), QPointF(60, 16));
    p.setPen(QPen(kAccent, 1.5, Qt::DashLine));
    p.drawLine(QPointF(26, 34), QPointF(38, 28));
  } else if (kind == QLatin1String("symmetry")) {
    p.setPen(QPen(kAccent, 2, Qt::DashLine));
    p.drawLine(QPointF(32, 4), QPointF(32, 60));
    dot(p, 14, 30);
    dot(p, 50, 30);
    p.setPen(QPen(kLine, 2.5));
    p.drawLine(QPointF(8, 46), QPointF(24, 46));
    p.drawLine(QPointF(40, 46), QPointF(56, 46));
  } else if (kind == QLatin1String("concentric")) {
    p.drawEllipse(QPointF(32, 32), 24, 24);
    p.drawEllipse(QPointF(32, 32), 12, 12);
    dot(p, 32, 32, kAccent);
  } else if (kind == QLatin1String("curvature")) {   // an arc running on smoothly into a curve
    p.setBrush(Qt::NoBrush);
    p.drawArc(QRectF(6, 20, 40, 40), 90 * 16, 90 * 16);
    QPainterPath c;
    c.moveTo(26, 20);
    c.cubicTo(40, 20, 50, 30, 58, 50);
    p.setPen(QPen(kAccent, 4, Qt::SolidLine, Qt::RoundCap));
    p.drawPath(c);
    dot(p, 26, 20);
  }
}

void selectIcon(QPainter& p) {
  p.setPen(QPen(kLine, 2.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
  p.setBrush(QColor(250, 250, 252));
  p.drawPolygon(QPolygonF({QPointF(18, 8), QPointF(18, 50), QPointF(28, 40), QPointF(36, 56), QPointF(42, 53),
                           QPointF(34, 37), QPointF(48, 37)}));
}

void filletIcon(QPainter& p) {
  QPainterPath path;
  path.moveTo(8, 58);
  path.lineTo(8, 30);
  path.cubicTo(8, 16, 18, 8, 34, 8);
  path.lineTo(58, 8);
  path.lineTo(58, 58);
  path.closeSubpath();
  p.setBrush(kTop);
  p.setPen(QPen(kLine, 2.5));
  p.drawPath(path);
  p.setPen(QPen(kAccent, 4, Qt::SolidLine, Qt::RoundCap));
  p.setBrush(Qt::NoBrush);
  p.drawArc(QRectF(8, 8, 52, 44), 90 * 16, 90 * 16);
}

void chamferIcon(QPainter& p) {
  p.setBrush(kTop);
  p.setPen(QPen(kLine, 2.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
  p.drawPolygon(QPolygonF({QPointF(8, 58), QPointF(8, 30), QPointF(30, 8), QPointF(58, 8), QPointF(58, 58)}));
  p.setPen(QPen(kAccent, 4, Qt::SolidLine, Qt::RoundCap));
  p.drawLine(QPointF(8, 30), QPointF(30, 8));
}

void revolveIcon(QPainter& p) {
  QLinearGradient g(8, 0, 56, 0);
  g.setColorAt(0, kLeft);
  g.setColorAt(0.5, kTop);
  g.setColorAt(1, kRight);
  p.setBrush(g);
  p.setPen(QPen(kLine, 2.5));
  QPainterPath vase;
  vase.moveTo(22, 8);
  vase.cubicTo(10, 24, 30, 30, 12, 56);
  vase.lineTo(52, 56);
  vase.cubicTo(34, 30, 54, 24, 42, 8);
  vase.closeSubpath();
  p.drawPath(vase);
  p.setPen(QPen(kAccent, 2, Qt::DashLine));
  p.drawLine(QPointF(32, 2), QPointF(32, 62));
}

void finishIcon(QPainter& p) {
  p.setPen(Qt::NoPen);
  p.setBrush(QColor(40, 160, 90));
  p.drawEllipse(QRectF(6, 6, 52, 52));
  p.setPen(QPen(Qt::white, 7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
  p.setBrush(Qt::NoBrush);
  p.drawPolyline(QPolygonF({QPointF(18, 33), QPointF(28, 43), QPointF(46, 22)}));
}

void centerlineIcon(QPainter& p) {
  p.setBrush(Qt::NoBrush);
  p.setPen(QPen(kAccent, 4, Qt::DashDotLine, Qt::RoundCap));
  p.drawLine(QPointF(8, 52), QPointF(56, 12));
}

void constructionIcon(QPainter& p) {
  p.setBrush(Qt::NoBrush);
  p.setPen(QPen(kAccent, 4, Qt::DashLine, Qt::RoundCap));
  p.drawLine(QPointF(10, 50), QPointF(54, 14));
}


// ---- Modify, inspect, insert, select and planned tools. Each has its own
// silhouette so they can be told apart at a glance.
void cube(QPainter& p, double x, double y, double w, const QColor& top, const QColor& left, const QColor& right) {
  const double h = w * 0.5;
  face(p, {QPointF(x + w / 2, y), QPointF(x + w, y + h / 2), QPointF(x + w / 2, y + h), QPointF(x, y + h / 2)}, top);
  face(p, {QPointF(x, y + h / 2), QPointF(x + w / 2, y + h), QPointF(x + w / 2, y + h + w * 0.55), QPointF(x, y + h / 2 + w * 0.55)}, left);
  face(p, {QPointF(x + w / 2, y + h), QPointF(x + w, y + h / 2), QPointF(x + w, y + h / 2 + w * 0.55), QPointF(x + w / 2, y + h + w * 0.55)}, right);
}

void shellIcon(QPainter& p) {
  // A box with its top taken off: thin walls round a deep cavity.
  cube(p, 6, 6, 52, kTop, kLeft, kRight);
  const QPointF t(32, 11), r(51, 20.5), b(32, 30), l(13, 20.5);   // the opening, just inside the top's edges
  face(p, {t, r, b, l}, kCavity);                                    // the floor far below
  face(p, {l, b, QPointF(32, 42), QPointF(13, 32.5)}, kRight.darker(115));   // the inside of the left wall
  face(p, {b, r, QPointF(51, 32.5), QPointF(32, 42)}, kLeft.darker(105));    // the inside of the right wall
  face(p, {t, r, b, l}, Qt::transparent);
}

void combineIcon(QPainter& p) {
  cube(p, 4, 14, 34, kTop, kLeft, kRight);
  cube(p, 24, 4, 34, kAccent.lighter(130), kAccent, kAccent.darker(130));
}

void splitIcon(QPainter& p) {
  cube(p, 4, 18, 28, kTop, kLeft, kRight);
  cube(p, 30, 6, 28, kTop, kLeft, kRight);
  p.setPen(QPen(kAccent, 3, Qt::DashLine));
  p.drawLine(QPointF(8, 58), QPointF(58, 8));
}

void moveIcon(QPainter& p) {
  p.setPen(QPen(kLine, 3.5, Qt::SolidLine, Qt::RoundCap));
  p.drawLine(QPointF(32, 8), QPointF(32, 56));
  p.drawLine(QPointF(8, 32), QPointF(56, 32));
  p.setPen(Qt::NoPen);
  p.setBrush(kAccent);
  for (auto [x, y, dx, dy] : {std::array<double, 4>{32, 4, 0, 1}, {32, 60, 0, -1}, {4, 32, 1, 0}, {60, 32, -1, 0}})
    p.drawPolygon(QPolygonF({QPointF(x, y), QPointF(x + 9 * dx + 7 * dy, y + 9 * dy + 7 * dx), QPointF(x + 9 * dx - 7 * dy, y + 9 * dy - 7 * dx)}));
}

void scaleIcon(QPainter& p) {
  cube(p, 4, 26, 22, kTop, kLeft, kRight);
  p.setPen(QPen(kLine, 2, Qt::DashLine));
  p.setBrush(Qt::NoBrush);
  p.drawRect(QRectF(22, 6, 36, 36));
  p.setPen(QPen(kAccent, 3.5, Qt::SolidLine, Qt::RoundCap));
  p.drawLine(QPointF(26, 34), QPointF(52, 10));
  p.drawLine(QPointF(52, 10), QPointF(42, 11));
  p.drawLine(QPointF(52, 10), QPointF(51, 20));
}

void removeIcon(QPainter& p) {
  cube(p, 8, 10, 40, kTop, kLeft, kRight);
  p.setPen(QPen(QColor(220, 60, 50), 6, Qt::SolidLine, Qt::RoundCap));
  p.drawLine(QPointF(34, 34), QPointF(56, 56));
  p.drawLine(QPointF(56, 34), QPointF(34, 56));
}

void mirrorIcon(QPainter& p) {
  face(p, {QPointF(8, 14), QPointF(26, 22), QPointF(26, 50), QPointF(8, 42)}, kLeft);
  face(p, {QPointF(56, 14), QPointF(38, 22), QPointF(38, 50), QPointF(56, 42)}, kTop);
  p.setPen(QPen(kAccent, 3, Qt::DashLine));
  p.drawLine(QPointF(32, 4), QPointF(32, 60));
}

void measureIcon(QPainter& p) {
  p.setBrush(QColor(240, 196, 60));
  p.setPen(QPen(kLine, 2));
  p.drawRect(QRectF(4, 24, 56, 18));
  p.setPen(QPen(kLine, 2));
  for (int i = 0; i < 9; ++i) p.drawLine(QPointF(9 + i * 6, 24), QPointF(9 + i * 6, i % 2 ? 31 : 35));
}

void interferenceIcon(QPainter& p) {
  p.setBrush(kLeft);
  p.drawEllipse(QRectF(4, 14, 34, 34));
  p.setBrush(kTop);
  p.drawEllipse(QRectF(26, 14, 34, 34));
  QPainterPath a, b;
  a.addEllipse(QRectF(4, 14, 34, 34));
  b.addEllipse(QRectF(26, 14, 34, 34));
  p.setBrush(QColor(220, 60, 50));
  p.drawPath(a.intersected(b));
}

void sectionIcon(QPainter& p) {
  // A block with its right half cut away: the cut face shows, hatched.
  // Top corners: L left, C front; the cut runs from halfway along the back
  // left edge (Lm) to halfway along the front right edge (Cm).
  const double d = 28;   // height
  const QPointF C(32, 30), L(8, 18), Lm(20, 12), Cm(44, 24);
  auto down = [d](const QPointF& q) { return q + QPointF(0, d); };
  face(p, {L, Lm, Cm, C}, kTop);
  face(p, {L, C, down(C), down(L)}, kLeft);
  face(p, {C, Cm, down(Cm), down(C)}, kRight);
  const QPolygonF cut({Lm, Cm, down(Cm), down(Lm)});
  face(p, cut, QColor(240, 130, 60));
  p.save();
  p.setClipRegion(QRegion(cut.toPolygon()));
  p.setPen(QPen(QColor(130, 50, 20), 2));
  for (int i = -5; i < 8; ++i) p.drawLine(QPointF(10 + i * 7, 62), QPointF(26 + i * 7, 6));
  p.restore();
  p.setBrush(Qt::NoBrush);
  p.drawPolygon(cut);
}

void comIcon(QPainter& p) {
  p.setBrush(Qt::NoBrush);
  p.setPen(QPen(kLine, 3));
  p.drawEllipse(QRectF(10, 10, 44, 44));
  p.setPen(Qt::NoPen);
  p.setBrush(kLine);
  p.drawPie(QRectF(10, 10, 44, 44), 0, 90 * 16);
  p.drawPie(QRectF(10, 10, 44, 44), 180 * 16, 90 * 16);
  p.setBrush(kAccent);
  p.drawEllipse(QPointF(32, 32), 4, 4);
}

void insertIcon(QPainter& p, bool flat) {
  document(p);
  if (flat) {
    p.setPen(QPen(kRight, 2.5));
    p.drawRect(QRectF(20, 24, 22, 16));
  } else {
    cube(p, 18, 22, 26, kTop, kLeft, kRight);
  }
  p.setPen(QPen(kAccent, 4, Qt::SolidLine, Qt::RoundCap));
  p.drawLine(QPointF(52, 4), QPointF(52, 22));
  p.drawLine(QPointF(52, 22), QPointF(46, 16));
  p.drawLine(QPointF(52, 22), QPointF(58, 16));
}

void exportIcon(QPainter& p) {
  document(p);
  p.setPen(QPen(kAccent, 4, Qt::SolidLine, Qt::RoundCap));
  p.drawLine(QPointF(34, 40), QPointF(58, 40));
  p.drawLine(QPointF(58, 40), QPointF(50, 32));
  p.drawLine(QPointF(58, 40), QPointF(50, 48));
}

void printIcon(QPainter& p) {
  p.setBrush(kLeft);
  p.drawRect(QRectF(6, 50, 52, 8));
  p.setPen(QPen(kLine, 3));
  p.drawLine(QPointF(10, 8), QPointF(54, 8));
  p.drawLine(QPointF(32, 8), QPointF(32, 22));
  p.setBrush(kAccent);
  p.setPen(QPen(kLine, 2));
  p.drawPolygon(QPolygonF({QPointF(26, 22), QPointF(38, 22), QPointF(32, 30)}));
  face(p, {QPointF(20, 50), QPointF(44, 50), QPointF(40, 36), QPointF(24, 36)}, kTop);
}

void imageIcon(QPainter& p) {
  p.setBrush(QColor(250, 250, 252));
  p.drawRoundedRect(QRectF(6, 12, 52, 40), 4, 4);
  face(p, {QPointF(10, 48), QPointF(26, 28), QPointF(36, 40), QPointF(44, 32), QPointF(54, 48)}, kLeft);
  p.setBrush(kAccent);
  p.drawEllipse(QPointF(46, 22), 4, 4);
}

void gearIcon(QPainter& p) {
  p.setBrush(kLeft);
  p.setPen(QPen(kLine, 2));
  QPolygonF g;
  for (int i = 0; i < 16; ++i) {
    const double a = i * M_PI / 8, r = i % 2 ? 22 : 28;
    g << QPointF(32 + r * std::cos(a), 32 + r * std::sin(a));
  }
  p.drawPolygon(g);
  p.setBrush(QColor(250, 250, 252));
  p.drawEllipse(QPointF(32, 32), 9, 9);
}

void unitsIcon(QPainter& p) {
  measureIcon(p);
  QFont f = p.font();
  f.setPixelSize(17);
  f.setBold(true);
  p.setFont(f);
  p.setPen(kLine);
  p.drawText(QRectF(0, 0, 64, 22), Qt::AlignCenter, QStringLiteral("mm"));
}

void gridIcon(QPainter& p) {
  p.setPen(QPen(kLine, 2));
  for (int i = 0; i < 4; ++i) {
    p.drawLine(QPointF(10 + i * 14.6, 8), QPointF(10 + i * 14.6, 56));
    p.drawLine(QPointF(8, 10 + i * 14.6), QPointF(56, 10 + i * 14.6));
  }
}

void filterIcon(QPainter& p, const QString& what) {
  // Selection filters: a grey block with the kind of thing picked in orange.
  const QColor gt = kGreyTop, gl = kGreyLeft, gr = kGreyRight;
  if (what == QLatin1String("body")) {
    cube(p, 8, 6, 48, kTop, kLeft, kRight);
  } else if (what == QLatin1String("face")) {
    cube(p, 8, 6, 48, gt, gl, gr);
    face(p, {QPointF(32, 30), QPointF(56, 18), QPointF(56, 44.4), QPointF(32, 56.4)}, kAccent);   // the right face
  } else if (what == QLatin1String("edge")) {
    cube(p, 8, 6, 48, gt, gl, gr);
    p.setPen(QPen(kAccent, 7, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(32, 31), QPointF(32, 55));   // the front edge, upright
  } else {
    cube(p, 8, 6, 48, gt, gl, gr);
    p.setPen(QPen(Qt::white, 2.5));
    p.setBrush(kAccent);
    p.drawEllipse(QPointF(32, 30), 8.5, 8.5);       // the front top corner
  }
}

void componentIcon(QPainter& p) {
  cube(p, 4, 20, 26, kTop, kLeft, kRight);
  cube(p, 34, 20, 26, kTop, kLeft, kRight);
  cube(p, 19, 2, 26, kAccent.lighter(130), kAccent, kAccent.darker(130));
}

void jointIcon(QPainter& p, bool origin) {
  p.setBrush(kLeft);
  p.drawRect(QRectF(6, 36, 24, 18));
  p.setBrush(kTop);
  p.drawRect(QRectF(34, 12, 24, 18));
  p.setPen(QPen(kAccent, 3));
  p.setBrush(Qt::NoBrush);
  p.drawEllipse(QPointF(32, 33), 9, 9);
  if (origin) {
    p.drawLine(QPointF(32, 20), QPointF(32, 46));
    p.drawLine(QPointF(19, 33), QPointF(45, 33));
  }
}

void rigidIcon(QPainter& p) {
  cube(p, 6, 16, 30, kTop, kLeft, kRight);
  cube(p, 28, 16, 30, kTop, kLeft, kRight);
  p.setBrush(QColor(220, 60, 50));
  p.drawRoundedRect(QRectF(22, 4, 20, 14), 3, 3);
}

void motionIcon(QPainter& p) {
  p.setPen(QPen(kLine, 3));
  p.setBrush(Qt::NoBrush);
  p.drawArc(QRectF(8, 8, 48, 48), 30 * 16, 300 * 16);
  p.setBrush(kAccent);
  p.setPen(Qt::NoPen);
  p.drawPolygon(QPolygonF({QPointF(52, 14), QPointF(58, 30), QPointF(42, 26)}));
}

void configureIcon(QPainter& p) {
  p.setBrush(kTop);
  p.drawRect(QRectF(6, 8, 52, 48));
  p.setPen(QPen(kLine, 2));
  for (int i = 1; i < 4; ++i) p.drawLine(QPointF(6, 8 + i * 12), QPointF(58, 8 + i * 12));
  p.drawLine(QPointF(24, 8), QPointF(24, 56));
}

void planeIcon(QPainter& p) {
  face(p, {QPointF(4, 40), QPointF(30, 20), QPointF(60, 26), QPointF(34, 46)}, QColor(240, 160, 60, 200));
  face(p, {QPointF(4, 30), QPointF(30, 10), QPointF(60, 16), QPointF(34, 36)}, kTop);
}

// A sheet seen face-on with an eye-line arrow pointing straight at it.
void lookAtIcon(QPainter& p) {
  p.setPen(QPen(kLine, 2));
  p.setBrush(kTop);
  p.drawRect(QRectF(26, 8, 32, 40));
  p.setPen(QPen(kAccent, 4, Qt::SolidLine, Qt::RoundCap));
  p.drawLine(QPointF(4, 46), QPointF(20, 32));
  p.setPen(Qt::NoPen);
  p.setBrush(kAccent);
  p.drawPolygon(QPolygonF({QPointF(26, 27), QPointF(13, 30), QPointF(22, 39)}));
}

void axisIcon(QPainter& p) {
  p.setPen(QPen(kAccent, 4, Qt::DashLine, Qt::RoundCap));
  p.drawLine(QPointF(32, 2), QPointF(32, 62));
  p.setPen(QPen(kLine, 2));
  p.setBrush(kLeft);
  p.drawEllipse(QRectF(16, 16, 32, 10));
  p.drawRect(QRectF(16, 21, 32, 26));
}

void curvatureIcon(QPainter& p) {
  p.setPen(QPen(kLine, 3));
  QPainterPath c;
  c.moveTo(6, 50);
  c.cubicTo(22, 10, 42, 10, 58, 50);
  p.drawPath(c);
  p.setPen(QPen(kAccent, 2));
  for (int i = 0; i < 6; ++i) {
    const double t = 0.15 + i * 0.14;
    const QPointF pt = c.pointAtPercent(t);
    p.drawLine(pt, pt + QPointF(0, -10 - 8 * std::sin(t * M_PI)));
  }
}

// Create Form: a curved sheet over its control grid.
void formIcon(QPainter& p) {
  QPainterPath sheet;
  sheet.moveTo(6, 40);
  sheet.cubicTo(18, 22, 30, 50, 42, 30);
  sheet.lineTo(58, 22);
  sheet.cubicTo(46, 42, 34, 14, 22, 32);
  sheet.closeSubpath();
  QLinearGradient g(6, 20, 58, 46);
  g.setColorAt(0, kTop);
  g.setColorAt(1, kRight);
  p.setBrush(g);
  p.drawPath(sheet);
  p.setPen(Qt::NoPen);
  p.setBrush(kAccent);
  for (const QPointF c : {QPointF(6, 40), QPointF(24, 26), QPointF(42, 30), QPointF(58, 22), QPointF(22, 32), QPointF(40, 50)})
    p.drawEllipse(c, 3.2, 3.2);
}

void zebraIcon(QPainter& p) {
  // A sphere with reflection stripes bending over it.
  QPainterPath ball;
  ball.addEllipse(QRectF(6, 6, 52, 52));
  p.setBrush(QColor(248, 248, 250));
  p.drawPath(ball);
  p.save();
  p.setClipPath(ball);
  p.setPen(Qt::NoPen);
  p.setBrush(QColor(40, 48, 60));
  for (int i = 0; i < 4; ++i) {
    QPainterPath band;
    const double x0 = 2 + i * 15;
    band.moveTo(x0, 2);
    band.cubicTo(x0 + 16, 22, x0 + 16, 42, x0, 62);
    band.lineTo(x0 + 7, 62);
    band.cubicTo(x0 + 23, 42, x0 + 23, 22, x0 + 7, 2);
    band.closeSubpath();
    p.drawPath(band);
  }
  p.restore();
  p.setBrush(Qt::NoBrush);
  p.setPen(QPen(kOutline, 1.6));
  p.drawPath(ball);
}

void draftIcon(QPainter& p) {
  face(p, {QPointF(10, 56), QPointF(20, 8), QPointF(44, 8), QPointF(54, 56)}, kLeft);
  face(p, {QPointF(10, 56), QPointF(20, 8), QPointF(28, 8), QPointF(18, 56)}, QColor(80, 190, 120));
  face(p, {QPointF(54, 56), QPointF(44, 8), QPointF(36, 8), QPointF(46, 56)}, QColor(220, 80, 70));
}


void centerRectIcon(QPainter& p) {
  stroke(p);
  p.drawRect(QRectF(10, 16, 44, 32));
  p.setPen(QPen(kAccent, 1.5, Qt::DashLine));
  p.drawLine(QPointF(10, 16), QPointF(54, 48));
  p.drawLine(QPointF(54, 16), QPointF(10, 48));
  dot(p, 32, 32);
}

constexpr double kPiIcon = 3.14159265358979323846;

void polygonCircumscribedIcon(QPainter& p) {   // a hexagon round its circle
  p.setPen(QPen(kLine, 2, Qt::DashLine));
  p.setBrush(Qt::NoBrush);
  p.drawEllipse(QPointF(32, 32), 20, 20);
  stroke(p);
  QPolygonF h;
  for (int i = 0; i < 6; ++i) h << QPointF(32 + 23.1 * std::cos(kPiIcon / 6 + i * kPiIcon / 3), 32 + 23.1 * std::sin(kPiIcon / 6 + i * kPiIcon / 3));
  p.drawPolygon(h);
  dot(p, 32, 32);
}

void polygonEdgeIcon(QPainter& p) {   // a hexagon drawn from one side
  stroke(p);
  QPolygonF h;
  for (int i = 0; i < 6; ++i) h << QPointF(32 + 22 * std::cos(kPiIcon / 6 + i * kPiIcon / 3), 30 + 22 * std::sin(kPiIcon / 6 + i * kPiIcon / 3));
  p.drawPolygon(h);
  dot(p, h[1].x(), h[1].y());
  dot(p, h[2].x(), h[2].y());
}

void projectSurfaceIcon(QPainter& p) {   // a curve dropped onto a curved face
  p.setPen(QPen(kLine, 2));
  p.setBrush(kTop);
  QPainterPath face;
  face.moveTo(6, 46);
  face.cubicTo(20, 34, 44, 34, 58, 46);
  face.lineTo(58, 58);
  face.lineTo(6, 58);
  face.closeSubpath();
  p.drawPath(face);
  p.setPen(QPen(kAccent, 1.5, Qt::DashLine));
  for (double x : {18.0, 32.0, 46.0}) p.drawLine(QPointF(x, 12), QPointF(x, 38));
  stroke(p);
  p.drawLine(QPointF(14, 10), QPointF(50, 10));
  p.setPen(QPen(kAccent, 3.5, Qt::SolidLine, Qt::RoundCap));
  p.setBrush(Qt::NoBrush);
  QPainterPath on;
  on.moveTo(14, 41.5);
  on.cubicTo(24, 36, 40, 36, 50, 41.5);
  p.drawPath(on);
}

void polygonIcon(QPainter& p) {
  stroke(p);
  QPolygonF hex;
  for (int i = 0; i < 6; ++i) hex << QPointF(32 + 24 * std::cos(i * M_PI / 3), 32 + 24 * std::sin(i * M_PI / 3));
  p.drawPolygon(hex);
  dot(p, 32, 32);
}

void slotIcon(QPainter& p) {
  stroke(p);
  p.drawRoundedRect(QRectF(6, 20, 52, 24), 12, 12);
  dot(p, 18, 32);
  dot(p, 46, 32);
}

void trimIcon(QPainter& p) {
  stroke(p);
  p.drawLine(QPointF(8, 40), QPointF(30, 40));
  p.setPen(QPen(QColor(220, 60, 50), 3, Qt::DashLine));
  p.drawLine(QPointF(30, 40), QPointF(56, 40));
  // scissors
  p.setPen(QPen(kLine, 2.5));
  p.setBrush(Qt::NoBrush);
  p.drawEllipse(QPointF(20, 16), 6, 6);
  p.drawEllipse(QPointF(38, 16), 6, 6);
  p.drawLine(QPointF(24, 20), QPointF(36, 34));
  p.drawLine(QPointF(34, 20), QPointF(22, 34));
}

void pipeIcon(QPainter& p) {
  QPainterPath path;
  path.moveTo(8, 50);
  path.cubicTo(8, 20, 28, 14, 56, 14);
  p.setBrush(Qt::NoBrush);
  p.setPen(QPen(kLine, 14, Qt::SolidLine, Qt::FlatCap));
  p.drawPath(path);
  p.setPen(QPen(kLeft, 10, Qt::SolidLine, Qt::FlatCap));
  p.drawPath(path);
  p.setPen(QPen(kLine, 2));
  p.setBrush(kTop);
  p.drawEllipse(QPointF(8, 52), 6, 3);
}

void offsetFaceIcon(QPainter& p) {
  cube(p, 6, 18, 40, kTop, kLeft, kRight);
  p.setPen(QPen(kAccent, 2.5, Qt::DashLine));
  p.setBrush(Qt::NoBrush);
  p.drawPolygon(QPolygonF({QPointF(30, 4), QPointF(58, 16), QPointF(58, 30), QPointF(30, 18)}));
  p.setPen(QPen(kAccent, 2.5));
  p.drawLine(QPointF(44, 26), QPointF(52, 20));
}

// Compute All: two arrows going round.
void computeIcon(QPainter& p) {
  p.setPen(QPen(kAccent, 4, Qt::SolidLine, Qt::RoundCap));
  p.setBrush(Qt::NoBrush);
  p.drawArc(QRectF(10, 10, 44, 44), 30 * 16, 150 * 16);
  p.drawArc(QRectF(10, 10, 44, 44), 210 * 16, 150 * 16);
  p.setBrush(kAccent);
  p.drawPolygon(QPolygonF({QPointF(50, 4), QPointF(56, 18), QPointF(42, 16)}));
  p.drawPolygon(QPolygonF({QPointF(14, 60), QPointF(8, 46), QPointF(22, 48)}));
}

// Appearance: a paint swatch on a sphere.
void appearanceIcon(QPainter& p) {
  QRadialGradient g(QPointF(26, 24), 26);
  g.setColorAt(0, QColor(255, 210, 120));
  g.setColorAt(1, QColor(210, 90, 40));
  p.setPen(QPen(kLine, 2));
  p.setBrush(g);
  p.drawEllipse(QPointF(30, 32), 22, 22);
  p.setBrush(QColor(60, 130, 230));
  p.drawRoundedRect(QRectF(40, 6, 18, 14), 3, 3);
}

// Physical Material: a block with a weight marking.
void materialIcon(QPainter& p) {
  // A polished metal ball: light from the upper left, a sharp highlight.
  QRadialGradient g(QPointF(24, 22), 36);
  g.setColorAt(0, QColor(250, 250, 252));
  g.setColorAt(0.35, QColor(176, 182, 190));
  g.setColorAt(0.75, QColor(110, 116, 126));
  g.setColorAt(1, QColor(70, 76, 86));
  p.setBrush(g);
  p.drawEllipse(QRectF(8, 8, 48, 48));
  p.setPen(Qt::NoPen);
  p.setBrush(QColor(255, 255, 255, 220));
  p.drawEllipse(QRectF(19, 16, 10, 7));
}

// Accessibility: a block lit from one side (green) and shadowed (red).
void accessibilityIcon(QPainter& p) {
  cube(p, 8, 20, 36, QColor(80, 190, 90), QColor(210, 70, 60), QColor(80, 190, 90));
  p.setPen(QPen(kAccent, 3));
  p.drawLine(QPointF(32, 2), QPointF(32, 14));
  p.drawLine(QPointF(27, 9), QPointF(32, 14));
  p.drawLine(QPointF(37, 9), QPointF(32, 14));
}

// Minimum Radius: a tight inside corner marked red.
void minRadiusIcon(QPainter& p) {
  p.setPen(QPen(kLine, 3));
  p.drawLine(QPointF(10, 8), QPointF(10, 40));
  p.drawLine(QPointF(24, 54), QPointF(56, 54));
  p.setPen(QPen(QColor(210, 60, 50), 4));
  p.drawArc(QRectF(10, 26, 28, 28), 180 * 16, 90 * 16);
  p.setPen(QPen(kAccent, 2, Qt::DashLine));
  p.drawEllipse(QPointF(40, 30), 10, 10);
}

// Isocurve: a curved patch with its surface lines.
void isocurveIcon(QPainter& p) {
  p.setPen(QPen(QColor(40, 110, 230), 2));
  for (int i = 0; i <= 4; ++i) {
    QPainterPath u(QPointF(8, 14 + i * 9));
    u.cubicTo(QPointF(24, 6 + i * 9), QPointF(40, 22 + i * 9), QPointF(56, 14 + i * 9));
    p.drawPath(u);
    p.drawLine(QPointF(8 + i * 12, 14), QPointF(8 + i * 12, 50));
  }
}

// Rib: an L bracket with a thin triangle brace in its corner.
void ribIcon(QPainter& p) {
  p.setPen(QPen(kLine, 2));
  p.setBrush(kLeft);
  p.drawPolygon(QPolygonF({QPointF(8, 8), QPointF(18, 8), QPointF(18, 46), QPointF(56, 46), QPointF(56, 56), QPointF(8, 56)}));
  p.setBrush(kAccent);
  p.drawPolygon(QPolygonF({QPointF(18, 18), QPointF(46, 46), QPointF(18, 46)}));
}

// Web: a tray with thin walls crossing inside it.
void webIcon(QPainter& p) {
  p.setPen(QPen(kLine, 2));
  p.setBrush(kTop);
  p.drawRect(QRectF(6, 10, 52, 44));
  p.setPen(QPen(kAccent, 4));
  p.drawLine(QPointF(6, 32), QPointF(58, 32));
  p.drawLine(QPointF(32, 10), QPointF(32, 54));
}

// Thicken: a curved sheet with its thickness shown.
void thickenIcon(QPainter& p) {
  QPainterPath top(QPointF(6, 30));
  top.cubicTo(QPointF(22, 14), QPointF(42, 14), QPointF(58, 30));
  QPainterPath band = top;
  band.lineTo(QPointF(58, 42));
  band.cubicTo(QPointF(42, 26), QPointF(22, 26), QPointF(6, 42));
  band.closeSubpath();
  p.setPen(QPen(kLine, 2));
  p.setBrush(kRight);
  p.drawPath(band);
  p.setPen(QPen(kAccent, 3));
  p.setBrush(Qt::NoBrush);
  p.drawPath(top);
}

// Emboss: a slab with a raised "T" standing on its top face.
void embossIcon(QPainter& p) {
  QPolygonF top({QPointF(4, 36), QPointF(30, 24), QPointF(60, 36), QPointF(34, 48)});
  QPolygonF front({QPointF(4, 36), QPointF(34, 48), QPointF(34, 56), QPointF(4, 44)});
  QPolygonF side({QPointF(34, 48), QPointF(60, 36), QPointF(60, 44), QPointF(34, 56)});
  p.setPen(QPen(kLine, 2));
  p.setBrush(kTop);
  p.drawPolygon(top);
  p.setBrush(kLeft);
  p.drawPolygon(front);
  p.setBrush(kRight);
  p.drawPolygon(side);
  // The raised letter: a bar and a stem, lifted off the face.
  p.setPen(QPen(kLine, 1.5));
  p.setBrush(kAccent);
  p.drawPolygon(QPolygonF({QPointF(16, 26), QPointF(42, 26), QPointF(42, 32), QPointF(16, 32)}));
  p.drawPolygon(QPolygonF({QPointF(26, 32), QPointF(32, 32), QPointF(32, 42), QPointF(26, 42)}));
  p.setBrush(QColor(0, 0, 0, 60));
  p.setPen(Qt::NoPen);
  p.drawPolygon(QPolygonF({QPointF(26, 42), QPointF(32, 42), QPointF(36, 44), QPointF(30, 44)}));
}

// Boundary Fill: two walls (outlines) with the space between them filled.
void boundaryFillIcon(QPainter& p) {
  // The filled cell between the walls.
  p.setPen(QPen(kLine, 1.5));
  p.setBrush(kAccent);
  p.drawPolygon(QPolygonF({QPointF(20, 22), QPointF(44, 22), QPointF(44, 48), QPointF(20, 48)}));
  // The two tool walls, outlines only.
  p.setPen(QPen(kLine, 2.5));
  p.setBrush(Qt::NoBrush);
  p.drawRect(QRectF(8, 12, 12, 44));
  p.drawRect(QRectF(44, 12, 12, 44));
  // The plane closing the top, dashed.
  p.setPen(QPen(kLine, 2, Qt::DashLine));
  p.drawLine(QPointF(2, 22), QPointF(62, 22));
}

// Plane Along Path: a curved path with a plane standing across it.
void planePathIcon(QPainter& p) {
  QPainterPath path(QPointF(4, 50));
  path.cubicTo(QPointF(20, 10), QPointF(44, 60), QPointF(60, 14));
  p.setPen(QPen(kLine, 3));
  p.setBrush(Qt::NoBrush);
  p.drawPath(path);
  p.setPen(QPen(kLine, 1.5));
  p.setBrush(QColor(240, 160, 60, 170));
  p.drawPolygon(QPolygonF({QPointF(24, 10), QPointF(42, 18), QPointF(42, 54), QPointF(24, 46)}));
}

// Silhouette Split: a cylinder lying down, its outline line dashed along it.
void silhouetteIcon(QPainter& p) {
  p.setPen(QPen(kLine, 2));
  p.setBrush(kRight);
  p.drawRoundedRect(QRectF(8, 18, 48, 28), 14, 14);
  p.setBrush(kTop);
  p.drawEllipse(QRectF(42, 18, 14, 28));
  p.setPen(QPen(kAccent, 3, Qt::DashLine));
  p.drawLine(QPointF(10, 32), QPointF(49, 32));
}

// Align: a small block lifted onto a big one, an arrow between their faces.
void alignIcon(QPainter& p) {
  cube(p, 4, 30, 30, kTop, kLeft, kRight);
  cube(p, 36, 6, 22, kTop, kLeft, kRight);
  p.setPen(QPen(kAccent, 3));
  p.drawLine(QPointF(44, 34), QPointF(24, 34));
  p.drawLine(QPointF(24, 34), QPointF(30, 29));
  p.drawLine(QPointF(24, 34), QPointF(30, 39));
}

// Replace Face: a block whose top (dashed) gives way to a slanted face above.
void replaceFaceIcon(QPainter& p) {
  cube(p, 6, 26, 34, kTop, kLeft, kRight);
  p.setPen(QPen(kAccent, 3));
  p.drawLine(QPointF(4, 20), QPointF(60, 6));
  p.setPen(QPen(kAccent, 2, Qt::DashLine));
  p.drawLine(QPointF(30, 24), QPointF(30, 13));
  p.drawLine(QPointF(50, 30), QPointF(50, 9));
}

// Delete (faces): a block with a hole, the hole's face struck out.
void deleteFaceIcon(QPainter& p) {
  cube(p, 6, 18, 40, kTop, kLeft, kRight);
  p.setPen(QPen(kLine, 2));
  p.setBrush(QColor(90, 90, 90));
  p.drawEllipse(QPointF(30, 14), 8, 4);
  p.setPen(QPen(QColor(210, 50, 50), 4, Qt::SolidLine, Qt::RoundCap));
  p.drawLine(QPointF(40, 36), QPointF(58, 54));
  p.drawLine(QPointF(58, 36), QPointF(40, 54));
}

// Split Face: a face with a dashed cut across it.
void splitFaceIcon(QPainter& p) {
  cube(p, 6, 18, 40, kTop, kLeft, kRight);
  p.setPen(QPen(kAccent, 3, Qt::DashLine));
  p.drawLine(QPointF(4, 34), QPointF(36, 58));
  p.drawLine(QPointF(36, 58), QPointF(60, 30));
}

void threadIcon(QPainter& p) {
  p.setPen(QPen(kLine, 2));
  QLinearGradient g(14, 0, 50, 0);
  g.setColorAt(0, kLeft);
  g.setColorAt(1, kRight);
  p.setBrush(g);
  p.drawRect(QRectF(18, 6, 28, 52));
  p.setPen(QPen(kLine, 2.5));
  for (int i = 0; i < 6; ++i) {
    const double y = 10 + i * 8;
    p.drawLine(QPointF(14, y + 6), QPointF(50, y));
  }
}

void coilIcon(QPainter& p) {
  p.setBrush(Qt::NoBrush);
  for (int i = 0; i < 4; ++i) {
    const double y = 12 + i * 11;
    p.setPen(QPen(kLine, 6, Qt::SolidLine, Qt::RoundCap));
    p.drawArc(QRectF(12, y, 40, 12), 0, 180 * 16);
    p.setPen(QPen(kLeft, 4, Qt::SolidLine, Qt::RoundCap));
    p.drawArc(QRectF(12, y, 40, 12), 180 * 16, 180 * 16);
  }
}

void splineIcon(QPainter& p) {
  stroke(p);
  QPainterPath c;
  c.moveTo(6, 48);
  c.cubicTo(18, 4, 34, 60, 58, 14);
  p.setBrush(Qt::NoBrush);
  p.drawPath(c);
  p.setPen(QPen(kLine, 1.5));
  p.setBrush(kAccent);
  for (QPointF q : {QPointF(6, 48), QPointF(23, 30), QPointF(40, 34), QPointF(58, 14)}) p.drawEllipse(q, 4, 4);
}

void splineControlIcon(QPainter& p) {   // a curve inside its dashed frame
  p.setPen(QPen(kLine, 2, Qt::DashLine));
  p.drawPolyline(QPolygonF({QPointF(6, 52), QPointF(18, 10), QPointF(46, 54), QPointF(58, 12)}));
  stroke(p);
  QPainterPath c;
  c.moveTo(6, 52);
  c.cubicTo(18, 10, 46, 54, 58, 12);
  p.setBrush(Qt::NoBrush);
  p.drawPath(c);
  p.setPen(QPen(kLine, 1.5));
  p.setBrush(kAccent);
  for (QPointF q : {QPointF(6, 52), QPointF(18, 10), QPointF(46, 54), QPointF(58, 12)}) p.drawRect(QRectF(q.x() - 4, q.y() - 4, 8, 8));
}

void conicIcon(QPainter& p) {   // a conic between its ends, tangents meeting at the vertex
  p.setPen(QPen(kLine, 2, Qt::DashLine));
  p.drawPolyline(QPolygonF({QPointF(8, 54), QPointF(32, 8), QPointF(56, 54)}));
  stroke(p);
  QPainterPath c;
  c.moveTo(8, 54);
  c.quadTo(32, 8, 56, 54);
  p.setBrush(Qt::NoBrush);
  p.drawPath(c);
  dot(p, 8, 54);
  dot(p, 56, 54);
  dot(p, 32, 8);
}

void sketchFilletIcon(QPainter& p) {
  stroke(p);
  p.setBrush(Qt::NoBrush);
  p.drawLine(QPointF(10, 56), QPointF(10, 30));
  p.drawLine(QPointF(30, 10), QPointF(56, 10));
  p.setPen(QPen(kAccent, 4, Qt::SolidLine, Qt::RoundCap));
  p.drawArc(QRectF(10, 10, 40, 40), 90 * 16, 90 * 16);
  p.setPen(QPen(kLine, 1.5, Qt::DashLine));
  p.drawLine(QPointF(10, 10), QPointF(24, 24));
}

void sketchChamferIcon(QPainter& p) {
  stroke(p);
  p.setBrush(Qt::NoBrush);
  p.drawLine(QPointF(10, 56), QPointF(10, 30));
  p.drawLine(QPointF(30, 10), QPointF(56, 10));
  p.setPen(QPen(kAccent, 4, Qt::SolidLine, Qt::RoundCap));
  p.drawLine(QPointF(10, 30), QPointF(30, 10));
}

void extendIcon(QPainter& p) {
  stroke(p);
  p.drawLine(QPointF(6, 40), QPointF(30, 40));
  p.setPen(QPen(kAccent, 3, Qt::DashLine));
  p.drawLine(QPointF(30, 40), QPointF(50, 40));
  p.setPen(QPen(kLine, 4));
  p.drawLine(QPointF(54, 12), QPointF(54, 58));
  p.setBrush(kAccent);
  p.setPen(Qt::NoPen);
  p.drawPolygon(QPolygonF({QPointF(52, 40), QPointF(42, 34), QPointF(42, 46)}));
}

void sketchMirrorIcon(QPainter& p) {
  p.setPen(QPen(kAccent, 2.5, Qt::DashDotLine));
  p.drawLine(QPointF(32, 4), QPointF(32, 60));
  stroke(p);
  p.setBrush(Qt::NoBrush);
  p.drawPolyline(QPolygonF({QPointF(26, 14), QPointF(8, 30), QPointF(26, 50)}));
  p.setPen(QPen(kLeft, 3, Qt::DashLine));
  p.drawPolyline(QPolygonF({QPointF(38, 14), QPointF(56, 30), QPointF(38, 50)}));
}

void offsetIcon(QPainter& p) {
  stroke(p);
  p.setBrush(Qt::NoBrush);
  p.drawRoundedRect(QRectF(20, 20, 24, 24), 3, 3);
  p.setPen(QPen(kAccent, 3, Qt::DashLine));
  p.drawRoundedRect(QRectF(8, 8, 48, 48), 8, 8);
}

void holeIcon(QPainter& p) {
  // A block with a counterbored hole drilled into its top.
  cube(p, 6, 10, 52, kTop, kLeft, kRight);
  p.setPen(QPen(kOutline, 1.4));
  p.setBrush(kAccent.lighter(120));
  p.drawEllipse(QRectF(17, 15, 30, 15));            // the counterbore
  QPainterPath bore;                                 // looking down the hole: its far wall lit, the bottom dark
  bore.addEllipse(QRectF(23, 18.5, 18, 9));
  p.setBrush(kCavity);
  p.drawPath(bore);
  p.save();
  p.setClipPath(bore);
  p.setPen(Qt::NoPen);
  p.setBrush(kAccent.darker(115));
  p.drawEllipse(QRectF(23, 14, 18, 9));
  p.restore();
}

void patternIcon(QPainter& p, bool circular) {
  // Few, large copies with a fine outline: they stay solid at ribbon size.
  p.setPen(QPen(kOutline, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
  if (circular) {
    p.save();
    p.setPen(QPen(kAccent, 3, Qt::DashLine));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(QPointF(32, 32), 21, 21);
    p.restore();
    for (int i = 0; i < 5; ++i) {
      const double a = -M_PI / 2 + i * 2 * M_PI / 5;
      cube(p, 32 + 21 * std::cos(a) - 9, 32 + 21 * std::sin(a) - 9, 18, kTop, kLeft, kRight);
    }
  } else {
    for (int i = 0; i < 2; ++i)
      for (int j = 0; j < 2; ++j) cube(p, 6 + i * 28, 6 + j * 28, 24, kTop, kLeft, kRight);
  }
}

void sweepIcon(QPainter& p) {
  QPainterPath path;
  path.moveTo(10, 54);
  path.cubicTo(10, 20, 30, 10, 56, 12);
  p.setPen(QPen(kLeft, 14, Qt::SolidLine, Qt::RoundCap));
  p.setBrush(Qt::NoBrush);
  p.drawPath(path);
  p.setPen(QPen(kAccent, 2, Qt::DashLine));
  p.drawPath(path);
  p.setPen(QPen(kLine, 2));
  p.setBrush(kTop);
  p.drawEllipse(QRectF(2, 48, 16, 12));
}

void loftIcon(QPainter& p) {
  face(p, {QPointF(14, 54), QPointF(24, 12), QPointF(40, 12), QPointF(50, 54)}, kLeft);
  p.setBrush(kTop);
  p.drawEllipse(QRectF(22, 6, 20, 10));
  p.setPen(QPen(kAccent, 2.5));
  p.setBrush(Qt::NoBrush);
  p.drawRect(QRectF(10, 50, 44, 8));
}

void pressPullIcon(QPainter& p) {
  cube(p, 6, 18, 52, kTop, kLeft, kRight);
  face(p, {QPointF(32, 18), QPointF(58, 31), QPointF(32, 44), QPointF(6, 31)}, kAccent.lighter(140));
  p.setPen(QPen(kAccent, 4, Qt::SolidLine, Qt::RoundCap));
  p.drawLine(QPointF(32, 30), QPointF(32, 4));
  p.drawLine(QPointF(32, 4), QPointF(25, 11));
  p.drawLine(QPointF(32, 4), QPointF(39, 11));
}

void fallback(QPainter& p, const QString& name) {
  p.setBrush(kTop);
  p.drawRoundedRect(QRectF(6, 6, 52, 52), 8, 8);
  QFont f = p.font();
  f.setPixelSize(30);
  f.setBold(true);
  p.setFont(f);
  p.drawText(QRectF(6, 6, 52, 52), Qt::AlignCenter, name.left(1).toUpper());
}

// Surface tools (SURFACE tab): thin orange sheets, so they read apart from
// the blue solids at a glance.
const QColor kSheet(250, 176, 96);
const QColor kSheetDark(214, 128, 52);

void sheet(QPainter& p, const QPainterPath& path, bool dark = false) {
  p.setBrush(dark ? kSheetDark : kSheet);
  p.drawPath(path);
}

// A wavy sheet standing on the curve from (x0, y) to (x1, y), `h` high.
QPainterPath wave(double x0, double x1, double y, double h, double amp = 6) {
  QPainterPath s;
  const double m = (x0 + x1) / 2;
  s.moveTo(x0, y);
  s.cubicTo(m - 6, y - amp * 2, m + 6, y + amp * 2, x1, y);
  s.lineTo(x1, y - h);
  s.cubicTo(m + 6, y - h + amp * 2, m - 6, y - h - amp * 2, x0, y - h);
  s.closeSubpath();
  return s;
}

void surfaceIcon(QPainter& p, const QString& name) {
  p.setPen(QPen(kOutline, 2));
  if (name == QLatin1String("surf-extrude")) {
    sheet(p, wave(8, 50, 52, 30));
    p.setPen(QPen(kAccent, 3.5));
    p.drawLine(QPointF(56, 46), QPointF(56, 14));
    p.drawLine(QPointF(56, 12), QPointF(50, 20));
    p.drawLine(QPointF(56, 12), QPointF(62, 20));
  } else if (name == QLatin1String("surf-revolve")) {
    QPainterPath s;
    s.moveTo(10, 50);
    s.arcTo(QRectF(10, 40, 40, 16), 180, 180);
    s.lineTo(50, 14);
    s.arcTo(QRectF(10, 6, 40, 16), 0, -180);
    s.closeSubpath();
    sheet(p, s);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(kAccent, 3));
    p.drawArc(QRectF(36, 22, 24, 20), 90 * 16, -270 * 16);
  } else if (name == QLatin1String("surf-sweep")) {
    QPainterPath s;
    s.moveTo(6, 54);
    s.cubicTo(20, 54, 30, 20, 58, 18);
    s.lineTo(58, 6);
    s.cubicTo(28, 8, 18, 42, 6, 42);
    s.closeSubpath();
    sheet(p, s);
    p.setPen(QPen(kAccent, 3, Qt::DashLine));
    p.setBrush(Qt::NoBrush);
    QPainterPath path;
    path.moveTo(6, 60);
    path.cubicTo(20, 60, 32, 28, 60, 26);
    p.drawPath(path);
  } else if (name == QLatin1String("surf-loft")) {
    QPainterPath s;
    s.moveTo(6, 54);
    s.cubicTo(18, 46, 30, 60, 42, 52);
    s.lineTo(58, 12);
    s.cubicTo(48, 6, 36, 16, 24, 8);
    s.closeSubpath();
    sheet(p, s);
    p.setPen(QPen(kAccent, 3));
    p.setBrush(Qt::NoBrush);
    QPainterPath a, b;
    a.moveTo(6, 54);
    a.cubicTo(18, 46, 30, 60, 42, 52);
    b.moveTo(24, 8);
    b.cubicTo(36, 16, 48, 6, 58, 12);
    p.drawPath(a);
    p.drawPath(b);
  } else if (name == QLatin1String("patch")) {
    p.setBrush(kLeft);
    p.drawPolygon(QPolygonF({QPointF(4, 24), QPointF(30, 10), QPointF(60, 22), QPointF(34, 40)}));
    QPainterPath s;
    s.addPolygon(QPolygonF({QPointF(14, 26), QPointF(30, 18), QPointF(48, 24), QPointF(34, 33)}));
    s.closeSubpath();
    sheet(p, s);
    p.setPen(QPen(kAccent, 2.5, Qt::DashLine));
    p.setBrush(Qt::NoBrush);
    p.drawPolygon(QPolygonF({QPointF(14, 26), QPointF(30, 18), QPointF(48, 24), QPointF(34, 33)}));
    p.setPen(QPen(kOutline, 2));
    p.setBrush(kRight);
    p.drawPolygon(QPolygonF({QPointF(4, 24), QPointF(34, 40), QPointF(34, 58), QPointF(4, 42)}));
    p.setBrush(kLeft.darker(110));
    p.drawPolygon(QPolygonF({QPointF(34, 40), QPointF(60, 22), QPointF(60, 40), QPointF(34, 58)}));
  } else if (name == QLatin1String("surf-offset")) {
    sheet(p, wave(6, 46, 58, 22), true);
    sheet(p, wave(18, 58, 34, 22));
    p.setPen(QPen(kAccent, 3));
    p.drawLine(QPointF(26, 44), QPointF(36, 30));
  } else if (name == QLatin1String("stitch") || name == QLatin1String("unstitch")) {
    const bool apart = name == QLatin1String("unstitch");
    const double gap = apart ? 6 : 0;
    QPainterPath a, b;
    a.addPolygon(QPolygonF({QPointF(4, 20), QPointF(30 - gap, 10), QPointF(30 - gap, 46), QPointF(4, 56)}));
    a.closeSubpath();
    b.addPolygon(QPolygonF({QPointF(30 + gap, 10), QPointF(60, 20), QPointF(60, 56), QPointF(30 + gap, 46)}));
    b.closeSubpath();
    sheet(p, a, true);
    sheet(p, b);
    p.setPen(QPen(kAccent, 3));
    if (!apart)
      for (int k = 0; k < 4; ++k) p.drawLine(QPointF(25, 16 + 9 * k), QPointF(35, 20 + 9 * k));
    else {
      p.drawLine(QPointF(20, 32), QPointF(8, 32));
      p.drawLine(QPointF(44, 32), QPointF(56, 32));
    }
  } else if (name == QLatin1String("surf-trim")) {
    QPainterPath keep, cut;
    keep.addPolygon(QPolygonF({QPointF(4, 22), QPointF(34, 8), QPointF(34, 44), QPointF(4, 58)}));
    keep.closeSubpath();
    cut.addPolygon(QPolygonF({QPointF(34, 8), QPointF(60, 20), QPointF(60, 56), QPointF(34, 44)}));
    cut.closeSubpath();
    sheet(p, keep);
    p.setPen(QPen(kLine, 1.5, Qt::DashLine));
    p.setBrush(Qt::NoBrush);
    p.drawPath(cut);
    p.setPen(QPen(kAccent, 3.5));
    p.drawLine(QPointF(34, 2), QPointF(34, 62));
  } else if (name == QLatin1String("surf-ruled")) {
    QPainterPath s;
    s.addPolygon(QPolygonF({QPointF(4, 30), QPointF(34, 18), QPointF(34, 54), QPointF(4, 62)}));
    s.closeSubpath();
    sheet(p, s);
    QPainterPath r;
    r.addPolygon(QPolygonF({QPointF(4, 30), QPointF(34, 18), QPointF(60, 4), QPointF(30, 14)}));
    r.closeSubpath();
    sheet(p, r, true);
    p.setPen(QPen(kAccent, 3.5));
    p.drawLine(QPointF(4, 30), QPointF(34, 18));
  } else if (name == QLatin1String("surf-reverse")) {
    sheet(p, wave(6, 44, 58, 22));
    p.setPen(QPen(kAccent, 3));
    p.drawLine(QPointF(24, 40), QPointF(24, 12));
    p.drawLine(QPointF(24, 10), QPointF(18, 18));
    p.drawLine(QPointF(24, 10), QPointF(30, 18));
    p.drawLine(QPointF(42, 36), QPointF(42, 60));
    p.drawLine(QPointF(42, 62), QPointF(36, 54));
    p.drawLine(QPointF(42, 62), QPointF(48, 54));
  } else if (name == QLatin1String("surf-untrim")) {
    QPainterPath s;
    s.addPolygon(QPolygonF({QPointF(4, 22), QPointF(40, 8), QPointF(60, 26), QPointF(24, 58)}));
    s.closeSubpath();
    sheet(p, s);
    p.setPen(QPen(kAccent, 2.5, Qt::DashLine));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(QRectF(22, 24, 18, 12));
  } else if (name == QLatin1String("surf-extend")) {
    QPainterPath s;
    s.addPolygon(QPolygonF({QPointF(4, 22), QPointF(36, 8), QPointF(36, 44), QPointF(4, 58)}));
    s.closeSubpath();
    sheet(p, s);
    p.setPen(QPen(kAccent, 2.5, Qt::DashLine));
    p.setBrush(Qt::NoBrush);
    p.drawPolygon(QPolygonF({QPointF(36, 8), QPointF(60, -2), QPointF(60, 34), QPointF(36, 44)}));
  }
}

// Sheet metal tools: thin grey plates with a bend.
void sheetMetalIcon(QPainter& p, const QString& name) {
  const QColor top(214, 220, 228), front(150, 160, 174), side(118, 128, 142);
  p.setPen(QPen(kOutline, 2));
  if (name == QLatin1String("sheet-flange") || name == QLatin1String("sheet-flat")) {
    const bool flat = name == QLatin1String("sheet-flat");
    face(p, {QPointF(4, 34), QPointF(30, 22), QPointF(60, 32), QPointF(34, 46)}, top);
    face(p, {QPointF(4, 34), QPointF(34, 46), QPointF(34, 52), QPointF(4, 40)}, front);
    face(p, {QPointF(34, 46), QPointF(60, 32), QPointF(60, 38), QPointF(34, 52)}, side);
    if (flat) {
      p.setPen(QPen(kAccent, 2.5, Qt::DashLine));
      p.drawLine(QPointF(17, 28), QPointF(47, 40));
      p.drawLine(QPointF(24, 25), QPointF(54, 37));
    } else {
      p.setPen(QPen(kAccent, 3));
      p.drawLine(QPointF(32, 30), QPointF(32, 6));
      p.drawLine(QPointF(32, 4), QPointF(26, 12));
      p.drawLine(QPointF(32, 4), QPointF(38, 12));
    }
  } else if (name == QLatin1String("sheet-edge-flange")) {
    face(p, {QPointF(4, 40), QPointF(28, 28), QPointF(52, 38), QPointF(28, 50)}, top);
    face(p, {QPointF(4, 40), QPointF(28, 50), QPointF(28, 56), QPointF(4, 46)}, front);
    // The wall bent up along the right edge.
    face(p, {QPointF(52, 38), QPointF(28, 50), QPointF(28, 18), QPointF(52, 6)}, side);
    face(p, {QPointF(52, 38), QPointF(58, 35), QPointF(58, 3), QPointF(52, 6)}, front);
    p.setPen(QPen(kAccent, 3));
    p.drawLine(QPointF(28, 50), QPointF(52, 38));
  } else if (name == QLatin1String("sheet-bend")) {
    // A plate folded up along a dashed line.
    face(p, {QPointF(4, 42), QPointF(30, 30), QPointF(44, 36), QPointF(18, 48)}, top);
    face(p, {QPointF(44, 36), QPointF(30, 30), QPointF(30, 6), QPointF(44, 12)}, side);
    p.setPen(QPen(kAccent, 2.5, Qt::DashLine));
    p.drawLine(QPointF(30, 30), QPointF(44, 36));
  } else if (name == QLatin1String("sheet-contour")) {
    // A U-channel: the profile line bent twice.
    face(p, {QPointF(10, 16), QPointF(18, 12), QPointF(18, 44), QPointF(10, 48)}, side);
    face(p, {QPointF(10, 48), QPointF(18, 44), QPointF(54, 56), QPointF(46, 60)}, top);
    face(p, {QPointF(46, 60), QPointF(54, 56), QPointF(54, 24), QPointF(46, 28)}, front);
    p.setPen(QPen(kAccent, 3));
    p.setBrush(Qt::NoBrush);
    QPainterPath path;
    path.moveTo(10, 16);
    path.lineTo(10, 48);
    path.lineTo(46, 60);
    path.lineTo(46, 28);
    p.drawPath(path);
  }
}

QPixmap render(const QString& name, int size) {
  QPixmap pm(size, size);
  pm.fill(Qt::transparent);
  QPainter p(&pm);
  p.setRenderHint(QPainter::Antialiasing);
  p.scale(size / 64.0, size / 64.0);
  p.setPen(QPen(kOutline, 2.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
  if (name == QLatin1String("box")) box(p);
  else if (name == QLatin1String("cylinder")) cylinder(p);
  else if (name == QLatin1String("cone")) cone(p);
  else if (name == QLatin1String("sphere")) sphere(p);
  else if (name == QLatin1String("torus")) torus(p);
  else if (name == QLatin1String("parameters")) parameters(p);
  else if (name == QLatin1String("orbit")) orbit(p);
  else if (name == QLatin1String("pan")) pan(p);
  else if (name == QLatin1String("home")) home(p);
  else if (name == QLatin1String("fit")) fit(p);
  else if (name == QLatin1String("sketch")) sketchIcon(p);
  else if (name == QLatin1String("sketch-locked")) sketchLockedIcon(p);
  else if (name == QLatin1String("project")) projectIcon(p);
  else if (name == QLatin1String("history-marker")) historyMarkerIcon(p);
  else if (name == QLatin1String("extrude")) extrudeIcon(p);
  else if (name == QLatin1String("line")) lineIcon(p);
  else if (name == QLatin1String("rectangle")) rectIcon(p);
  else if (name == QLatin1String("circle")) circleIcon(p);
  else if (name == QLatin1String("arc")) arcIcon(p);
  else if (name == QLatin1String("rectangle-3pt")) rect3Icon(p);
  else if (name == QLatin1String("circle-2pt")) circle2Icon(p);
  else if (name == QLatin1String("circle-3pt")) circle3Icon(p);
  else if (name == QLatin1String("arc-3pt")) arc3Icon(p);
  else if (name == QLatin1String("arc-tangent")) arcTangentIcon(p);
  else if (name == QLatin1String("circle-2tan")) circleTanIcon(p, false);
  else if (name == QLatin1String("circle-3tan")) circleTanIcon(p, true);
  else if (name == QLatin1String("slot-overall")) slotOverallIcon(p);
  else if (name == QLatin1String("slot-arc")) slotArcIcon(p);
  else if (name == QLatin1String("ellipse")) ellipseIcon(p);
  else if (name == QLatin1String("text")) textIcon(p);
  else if (name == QLatin1String("text-path")) textPathIcon(p);
  else if (name == QLatin1String("sketch-rect-pattern")) sketchRectPatternIcon(p);
  else if (name == QLatin1String("sketch-circular-pattern")) sketchCircPatternIcon(p);
  else if (name == QLatin1String("sketch-move")) sketchMoveIcon(p);
  else if (name == QLatin1String("sketch-scale")) sketchScaleIcon(p);
  else if (name == QLatin1String("break")) breakIcon(p);
  else if (name == QLatin1String("intersect")) intersectIcon(p);
  else if (name == QLatin1String("include-3d")) include3dIcon(p);
  else if (name == QLatin1String("line-mid")) midpointLineIcon(p);
  else if (name == QLatin1String("point")) pointIcon(p);
  else if (name == QLatin1String("dimension")) dimensionIcon(p);
  else if (name == QLatin1String("finish")) finishIcon(p);
  else if (name == QLatin1String("fillet")) filletIcon(p);
  else if (name == QLatin1String("chamfer")) chamferIcon(p);
  else if (name == QLatin1String("revolve")) revolveIcon(p);
  else if (name == QLatin1String("select")) selectIcon(p);
  else if (name == QLatin1String("construction")) constructionIcon(p);
  else if (name == QLatin1String("centerline")) centerlineIcon(p);
  else if (name.startsWith(QLatin1String("c-"))) constraintIcon(p, name.mid(2));
  else if (name == QLatin1String("shell")) shellIcon(p);
  else if (name == QLatin1String("sweep")) sweepIcon(p);
  else if (name == QLatin1String("loft")) loftIcon(p);
  else if (name == QLatin1String("presspull")) pressPullIcon(p);
  else if (name == QLatin1String("center-rectangle")) centerRectIcon(p);
  else if (name == QLatin1String("polygon")) polygonIcon(p);
  else if (name == QLatin1String("project-surface")) projectSurfaceIcon(p);
  else if (name == QLatin1String("polygon-circumscribed")) polygonCircumscribedIcon(p);
  else if (name == QLatin1String("polygon-edge")) polygonEdgeIcon(p);
  else if (name == QLatin1String("slot")) slotIcon(p);
  else if (name == QLatin1String("trim")) trimIcon(p);
  else if (name == QLatin1String("spline")) splineIcon(p);
  else if (name == QLatin1String("spline-control")) splineControlIcon(p);
  else if (name == QLatin1String("conic")) conicIcon(p);
  else if (name == QLatin1String("pipe")) pipeIcon(p);
  else if (name == QLatin1String("coil")) coilIcon(p);
  else if (name == QLatin1String("thread")) threadIcon(p);
  else if (name == QLatin1String("offset-face")) offsetFaceIcon(p);
  else if (name == QLatin1String("delete-face")) deleteFaceIcon(p);
  else if (name == QLatin1String("thicken")) thickenIcon(p);
  else if (name == QLatin1String("emboss")) embossIcon(p);
  else if (name == QLatin1String("boundary-fill")) boundaryFillIcon(p);
  else if (name == QLatin1String("replace-face")) replaceFaceIcon(p);
  else if (name == QLatin1String("align")) alignIcon(p);
  else if (name == QLatin1String("silhouette")) silhouetteIcon(p);
  else if (name == QLatin1String("plane-path")) planePathIcon(p);
  else if (name == QLatin1String("rib")) ribIcon(p);
  else if (name == QLatin1String("accessibility")) accessibilityIcon(p);
  else if (name == QLatin1String("appearance")) appearanceIcon(p);
  else if (name == QLatin1String("compute")) computeIcon(p);
  else if (name == QLatin1String("material")) materialIcon(p);
  else if (name == QLatin1String("min-radius")) minRadiusIcon(p);
  else if (name == QLatin1String("isocurve")) isocurveIcon(p);
  else if (name == QLatin1String("web")) webIcon(p);
  else if (name == QLatin1String("split-face")) splitFaceIcon(p);
  else if (name == QLatin1String("sketch-fillet")) sketchFilletIcon(p);
  else if (name == QLatin1String("offset")) offsetIcon(p);
  else if (name == QLatin1String("sketch-chamfer")) sketchChamferIcon(p);
  else if (name == QLatin1String("extend")) extendIcon(p);
  else if (name == QLatin1String("sketch-mirror")) sketchMirrorIcon(p);
  else if (name == QLatin1String("hole")) holeIcon(p);
  else if (name == QLatin1String("pattern-rect")) patternIcon(p, false);
  else if (name == QLatin1String("pattern-path")) pathPatternIcon(p);
  else if (name == QLatin1String("pattern-circ")) patternIcon(p, true);
  else if (name == QLatin1String("combine")) combineIcon(p);
  else if (name == QLatin1String("split")) splitIcon(p);
  else if (name == QLatin1String("move")) moveIcon(p);
  else if (name == QLatin1String("scale")) scaleIcon(p);
  else if (name == QLatin1String("remove")) removeIcon(p);
  else if (name == QLatin1String("mirror")) mirrorIcon(p);
  else if (name == QLatin1String("measure")) measureIcon(p);
  else if (name == QLatin1String("interference")) interferenceIcon(p);
  else if (name == QLatin1String("section")) sectionIcon(p);
  else if (name == QLatin1String("com")) comIcon(p);
  else if (name == QLatin1String("insert")) insertIcon(p, false);
  else if (name == QLatin1String("insert-2d")) insertIcon(p, true);
  else if (name == QLatin1String("export")) exportIcon(p);
  else if (name == QLatin1String("print")) printIcon(p);
  else if (name == QLatin1String("image")) imageIcon(p);
  else if (name == QLatin1String("preferences")) gearIcon(p);
  else if (name == QLatin1String("units")) unitsIcon(p);
  else if (name == QLatin1String("grid")) gridIcon(p);
  else if (name == QLatin1String("body") || name == QLatin1String("face") || name == QLatin1String("edge") ||
           name == QLatin1String("vertex")) filterIcon(p, name);
  else if (name == QLatin1String("component")) componentIcon(p);
  else if (name == QLatin1String("joint")) jointIcon(p, false);
  else if (name == QLatin1String("joint-origin")) jointIcon(p, true);
  else if (name == QLatin1String("rigid")) rigidIcon(p);
  else if (name == QLatin1String("motion")) motionIcon(p);
  else if (name == QLatin1String("configure")) configureIcon(p);
  else if (name == QLatin1String("plane")) planeIcon(p);
  else if (name == QLatin1String("look-at")) lookAtIcon(p);
  else if (name == QLatin1String("plane-angle")) {
    planeIcon(p);
    p.setPen(QPen(kAccent, 3));
    p.setBrush(Qt::NoBrush);
    p.drawArc(QRectF(36, 30, 24, 24), 0, 90 * 16);
  } else if (name == QLatin1String("plane-mid")) {
    face(p, {QPointF(4, 50), QPointF(30, 34), QPointF(60, 40), QPointF(34, 56)}, kTop);
    face(p, {QPointF(4, 34), QPointF(30, 18), QPointF(60, 24), QPointF(34, 40)}, QColor(240, 160, 60, 220));
    face(p, {QPointF(4, 18), QPointF(30, 2), QPointF(60, 8), QPointF(34, 24)}, kTop);
  }
  else if (name == QLatin1String("axis")) axisIcon(p);
  else if (name == QLatin1String("curvature")) curvatureIcon(p);
  else if (name == QLatin1String("zebra")) zebraIcon(p);
  else if (name == QLatin1String("form")) formIcon(p);
  else if (name == QLatin1String("draft")) draftIcon(p);
  else if (name == QLatin1String("undo")) arrow(p, false);
  else if (name == QLatin1String("redo")) arrow(p, true);
  else if (name == QLatin1String("save")) save(p);
  else if (name == QLatin1String("file")) document(p);
  else if (name.startsWith(QLatin1String("surf-")) || name == QLatin1String("patch") || name == QLatin1String("stitch") ||
           name == QLatin1String("unstitch"))
    surfaceIcon(p, name);
  else if (name.startsWith(QLatin1String("sheet-"))) sheetMetalIcon(p, name);
  else if (name == QLatin1String("group")) {
    // A folder holding timeline features.
    p.setPen(QPen(kOutline, 2));
    p.setBrush(QColor(236, 186, 84));
    p.drawPolygon(QPolygonF({QPointF(6, 16), QPointF(26, 16), QPointF(31, 22), QPointF(58, 22), QPointF(58, 52),
                             QPointF(6, 52)}));
    p.setBrush(QColor(250, 208, 112));
    p.drawPolygon(QPolygonF({QPointF(6, 28), QPointF(58, 28), QPointF(58, 52), QPointF(6, 52)}));
    p.setPen(QPen(kRight, 3));
    for (int k = 0; k < 3; ++k) p.drawLine(QPointF(16 + 12 * k, 36), QPointF(16 + 12 * k, 46));
  }
  else if (name == QLatin1String("drawing")) {
    // A sheet with a title block and a part's outline.
    p.setPen(QPen(kOutline, 2));
    p.setBrush(QColor(250, 250, 252));
    p.drawRect(QRectF(6, 10, 52, 42));
    p.setBrush(Qt::NoBrush);
    p.drawRect(QRectF(36, 42, 22, 10));
    p.setPen(QPen(kRight, 2.5));
    p.drawRect(QRectF(12, 18, 16, 12));
    p.drawEllipse(QRectF(16, 20, 8, 8));
    p.drawRect(QRectF(34, 18, 16, 12));
  }
  else fallback(p, name);
  return pm;
}

} // namespace

QIcon themed(const QString& themeName, const QString& fallbackName) {
  // Desktop icon themes are drawn for light panels; use ours on dark ones.
  return gDark ? icon(fallbackName) : QIcon::fromTheme(themeName, icon(fallbackName));
}

QIcon icon(const QString& name) {
  auto it = cache().find(name);
  if (it != cache().end()) return *it;
  QIcon ic;
  for (int s : {16, 24, 32, 48, 64}) ic.addPixmap(render(name, s));
  cache().insert(name, ic);
  return ic;
}

QStringList iconNames() {
  return {QStringLiteral("box"), QStringLiteral("cylinder"), QStringLiteral("cone"), QStringLiteral("sphere"), QStringLiteral("torus"), QStringLiteral("parameters"), QStringLiteral("orbit"), QStringLiteral("pan"), QStringLiteral("home"), QStringLiteral("fit"), QStringLiteral("sketch"), QStringLiteral("sketch-locked"), QStringLiteral("project"), QStringLiteral("history-marker"), QStringLiteral("extrude"), QStringLiteral("line"), QStringLiteral("rectangle"), QStringLiteral("circle"), QStringLiteral("arc"), QStringLiteral("rectangle-3pt"), QStringLiteral("circle-2pt"), QStringLiteral("circle-3pt"), QStringLiteral("arc-3pt"), QStringLiteral("arc-tangent"), QStringLiteral("circle-2tan"), QStringLiteral("circle-3tan"), QStringLiteral("slot-overall"), QStringLiteral("slot-arc"), QStringLiteral("ellipse"), QStringLiteral("text"), QStringLiteral("text-path"), QStringLiteral("sketch-rect-pattern"), QStringLiteral("sketch-circular-pattern"), QStringLiteral("sketch-move"), QStringLiteral("sketch-scale"), QStringLiteral("break"), QStringLiteral("intersect"), QStringLiteral("include-3d"), QStringLiteral("line-mid"), QStringLiteral("point"), QStringLiteral("dimension"), QStringLiteral("finish"), QStringLiteral("fillet"), QStringLiteral("chamfer"), QStringLiteral("revolve"), QStringLiteral("select"), QStringLiteral("construction"), QStringLiteral("centerline"), QStringLiteral("shell"), QStringLiteral("sweep"), QStringLiteral("loft"), QStringLiteral("presspull"), QStringLiteral("center-rectangle"), QStringLiteral("polygon"), QStringLiteral("project-surface"), QStringLiteral("polygon-circumscribed"), QStringLiteral("polygon-edge"), QStringLiteral("slot"), QStringLiteral("trim"), QStringLiteral("spline"), QStringLiteral("spline-control"), QStringLiteral("conic"), QStringLiteral("pipe"), QStringLiteral("coil"), QStringLiteral("thread"), QStringLiteral("offset-face"), QStringLiteral("delete-face"), QStringLiteral("thicken"), QStringLiteral("emboss"), QStringLiteral("boundary-fill"), QStringLiteral("replace-face"), QStringLiteral("align"), QStringLiteral("silhouette"), QStringLiteral("plane-path"), QStringLiteral("rib"), QStringLiteral("accessibility"), QStringLiteral("appearance"), QStringLiteral("compute"), QStringLiteral("material"), QStringLiteral("min-radius"), QStringLiteral("isocurve"), QStringLiteral("web"), QStringLiteral("split-face"), QStringLiteral("sketch-fillet"), QStringLiteral("offset"), QStringLiteral("sketch-chamfer"), QStringLiteral("extend"), QStringLiteral("sketch-mirror"), QStringLiteral("hole"), QStringLiteral("pattern-rect"), QStringLiteral("pattern-path"), QStringLiteral("pattern-circ"), QStringLiteral("combine"), QStringLiteral("split"), QStringLiteral("move"), QStringLiteral("scale"), QStringLiteral("remove"), QStringLiteral("mirror"), QStringLiteral("measure"), QStringLiteral("interference"), QStringLiteral("section"), QStringLiteral("com"), QStringLiteral("insert"), QStringLiteral("insert-2d"), QStringLiteral("export"), QStringLiteral("print"), QStringLiteral("image"), QStringLiteral("preferences"), QStringLiteral("units"), QStringLiteral("grid"), QStringLiteral("body"), QStringLiteral("face"), QStringLiteral("edge"), QStringLiteral("vertex"), QStringLiteral("component"), QStringLiteral("joint"), QStringLiteral("joint-origin"), QStringLiteral("rigid"), QStringLiteral("motion"), QStringLiteral("configure"), QStringLiteral("plane"), QStringLiteral("look-at"), QStringLiteral("plane-angle"), QStringLiteral("plane-mid"), QStringLiteral("axis"), QStringLiteral("curvature"), QStringLiteral("zebra"), QStringLiteral("draft"), QStringLiteral("undo"), QStringLiteral("redo"), QStringLiteral("save"), QStringLiteral("file"), QStringLiteral("c-coincident"), QStringLiteral("c-horizontal-vertical"), QStringLiteral("c-parallel"), QStringLiteral("c-perpendicular"), QStringLiteral("c-equal"), QStringLiteral("c-tangent"), QStringLiteral("c-curvature"), QStringLiteral("c-fix"), QStringLiteral("surf-extrude"), QStringLiteral("surf-revolve"), QStringLiteral("surf-sweep"), QStringLiteral("surf-loft"), QStringLiteral("patch"), QStringLiteral("surf-offset"), QStringLiteral("stitch"), QStringLiteral("unstitch"), QStringLiteral("surf-trim"), QStringLiteral("surf-extend"), QStringLiteral("surf-ruled"), QStringLiteral("surf-reverse"), QStringLiteral("surf-untrim"), QStringLiteral("sheet-flange"), QStringLiteral("sheet-edge-flange"), QStringLiteral("sheet-contour"), QStringLiteral("sheet-bend"), QStringLiteral("sheet-flat"), QStringLiteral("drawing"), QStringLiteral("group"), QStringLiteral("form")};
}

void setIconTheme(const Theme::Colors& c) {
  kLine = c.iconLine;
  kTop = c.iconTop;
  kLeft = c.iconLeft;
  kRight = c.iconRight;
  kAccent = c.iconAccent;
  gDark = c.window.lightness() < 128;
  kOutline = gDark ? QColor(22, 28, 36) : QColor(36, 46, 60);
  kPoint = gDark ? QColor(64, 160, 255) : QColor(30, 120, 230);
  cache().clear();
}

void setIcon(QAbstractButton* button, const QString& name) {
  button->setProperty("tsrIcon", name);
  button->setIcon(icon(name));
}

void setIcon(QAction* action, const QString& name) {
  action->setProperty("tsrIcon", name);
  action->setIcon(icon(name));
}

void retintIcons(QObject* root) {
  for (QAbstractButton* b : root->findChildren<QAbstractButton*>()) {
    const QString n = b->property("tsrIcon").toString();
    if (!n.isEmpty()) b->setIcon(icon(n));
  }
  for (QAction* a : root->findChildren<QAction*>()) {
    const QString n = a->property("tsrIcon").toString();
    if (!n.isEmpty()) a->setIcon(icon(n));
  }
}

} // namespace tsr::app
