// MainWindow: primitives drawn in the canvas, as in the familiar tool. The
// first click (on a flat face, or on the ground) is the plane and the first
// corner (a round primitive's centre); the base then follows the pointer
// until the second click; Box, Cylinder and Cone then get a drag arrow for
// their height. OK at any point makes it as it stands.
#include "CommandDialog.h"
#include "MainWindow.h"
#include "SketchEditor.h"
#include "Viewport.h"

#include "tsr/doc/DocCommands.h"
#include "tsr/kernel/Kernel.h"

#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <gp_Circ.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <IntCurvesFace_ShapeIntersector.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>

#include <QCursor>
#include <QKeyEvent>
#include <QLineF>
#include <nlohmann/json.hpp>
#include <QLineEdit>
#include <QStyle>
#include <QMouseEvent>
#include <QStatusBar>
#include <QTimer>

#include <cmath>
#include <functional>

namespace tsr::app {

// Keys in a size box (Tab, Enter, Escape) handed to a function.
class BoxKeys : public QObject {
public:
  std::function<bool(QKeyEvent*)> onKey;
  bool eventFilter(QObject*, QEvent* e) override {
    if (e->type() == QEvent::KeyPress) return onKey(static_cast<QKeyEvent*>(e));
    if (e->type() == QEvent::ShortcutOverride) {   // keep Tab / Enter / Escape here, not the window's shortcuts
      const int k = static_cast<QKeyEvent*>(e)->key();
      if (k == Qt::Key_Tab || k == Qt::Key_Backtab || k == Qt::Key_Return || k == Qt::Key_Enter || k == Qt::Key_Escape) {
        e->accept();
        return true;
      }
    }
    return false;
  }
};

// Takes the canvas's left button while a primitive's base is drawn; size
// boxes beside the cursor take typed sizes (Tab: the next box, Enter: done).
class PrimitiveDrawer : public ViewInteractor {
public:
  ~PrimitiveDrawer() override {
    for (QLineEdit* b : boxes) b->deleteLater();
  }
  Viewport* view = nullptr;
  gp_Ax3 frame;
  std::function<void(const gp_Pnt&)> moved, clicked;
  std::function<void()> cancelled;
  // The size boxes: Length and Width (a box) or Diameter; a typed value locks it.
  std::vector<QLineEdit*> boxes;
  std::vector<bool> locked, editing;
  std::vector<double> typed;   // internal units
  gp_Pnt last;                 // the cursor on the plane, last seen
  bool seen = false;
  QPointF cursor;              // ... and on the canvas
  BoxKeys keys;

  void place() {
    for (size_t i = 0; i < boxes.size(); ++i) {
      QPointF at = cursor + QPointF(18, 14 + 30.0 * static_cast<double>(i));
      at.setX(std::min(at.x(), view->width() - boxes[i]->width() - 4.0));
      at.setY(std::min(at.y(), view->height() - boxes[i]->height() - 4.0));
      boxes[i]->move(at.toPoint());
    }
  }
  void mouseMove(QMouseEvent* e) override {
    cursor = e->position();
    place();
    gp_Pnt p;
    if (view->planePoint(e->position(), frame, p)) {
      last = p;
      seen = true;
      moved(p);
    }
  }
  void mousePress(QMouseEvent* e) override {
    gp_Pnt p;
    if (view->planePoint(e->position(), frame, p)) clicked(p);
  }
  bool keyPress(QKeyEvent* e) override {
    if (e->key() != Qt::Key_Escape) return false;
    cancelled();
    return true;
  }
};

namespace {
bool isPrimitive(const QString& cid) {
  return cid == QLatin1String(doc::kCmdBox) || cid == QLatin1String(doc::kCmdCylinder) ||
         cid == QLatin1String(doc::kCmdSphere) || cid == QLatin1String(doc::kCmdTorus) ||
         cid == QLatin1String(doc::kCmdCone);
}

// The flat face of `body` that `at` lies on, as a "face:" plane reference.
QString faceSpecAt(const doc::Body& body, const gp_Pnt& at) {
  const TopoDS_Shape v = BRepBuilderAPI_MakeVertex(at).Vertex();
  double best = 1e-4;
  QString spec;
  for (TopExp_Explorer x(body.shape, TopAbs_FACE); x.More(); x.Next()) {
    if (BRepAdaptor_Surface(TopoDS::Face(x.Current())).GetType() != GeomAbs_Plane) continue;
    BRepExtrema_DistShapeShape d(v, x.Current());
    if (!d.IsDone() || d.Value() >= best) continue;
    best = d.Value();
    spec = QStringLiteral("face:") + QString::fromStdString(body.name) + QLatin1Char('|') +
           QString::fromStdString(kernel::faceReference(body.shape, x.Current()));
  }
  return spec;
}
}  // namespace

bool MainWindow::drawingPrimitive() const { return drawer_ != nullptr; }

bool MainWindow::isPrimitiveCommand(const QString& commandId) { return isPrimitive(commandId); }

void MainWindow::placePrimitiveOn(const QString& planeSpec, const QPointF& canvasPos) {
  if (!active_ || !isPrimitive(active_->commandId()) || drawer_) return;
  // A body under the cursor wins over an origin or construction plane drawn
  // in front of it: what is aimed at is the face.
  if (!planeSpec.startsWith(QLatin1String("face:")))
    if (const auto ray = viewport_->rayAt(canvasPos)) {
      // The nearest real body along the line of sight (not the preview).
      double best = 1e300;
      std::string bestBody;
      gp_Pnt bestPoint;
      for (const auto& b : session_.document().bodies()) {
        if (isPreviewBody(b.name)) continue;
        IntCurvesFace_ShapeIntersector hit;
        hit.Load(b.shape, 1e-6);
        hit.Perform(*ray, -1e100, 1e100);
        for (int i = 1; i <= hit.NbPnt(); ++i)
          if (hit.WParameter(i) < best) {
            best = hit.WParameter(i);
            bestBody = b.name;
            bestPoint = hit.Pnt(i);
          }
      }
      if (!bestBody.empty())
        if (const auto b = session_.document().body(bestBody); b && !faceSpecAt(*b, bestPoint).isEmpty()) {
          placePrimitive(QString::fromStdString(bestBody), bestPoint);
          return;
        }
    }
  gp_Ax3 frame;
  try {
    frame = session_.document().planeFrame(planeSpec.toStdString());
  } catch (const std::exception& e) {
    statusBar()->showMessage(QString::fromUtf8(e.what()), 4000);
    return;
  }
  gp_Pnt at;
  if (!viewport_->planePoint(canvasPos, frame, at)) return;
  placeOnPlane(planeSpec, frame, at);
}

bool MainWindow::isPreviewBody(const std::string& name) const {
  return std::find(bodiesBeforeCommand_.begin(), bodiesBeforeCommand_.end(), name) == bodiesBeforeCommand_.end();
}

void MainWindow::placePrimitive(const QString& body, const gp_Pnt& at) {
  if (!active_ || !isPrimitive(active_->commandId())) return;
  if (!body.isEmpty() && isPreviewBody(body.toStdString())) return;   // its own preview: not a place
  endPrimitiveDraw();
  QString spec;
  if (body.isEmpty()) {
    if (viewport_->yUp()) {   // the ground is XZ there, whose normal points down: world axes instead
      active_->setInputForTest(QStringLiteral("plane"), QString());
      active_->setInputForTest(QStringLiteral("axis"), QStringLiteral("Y"));
      active_->setRealInput(QStringLiteral("x"), at.X());
      active_->setRealInput(QStringLiteral("y"), at.Y());
      active_->setRealInput(QStringLiteral("z"), at.Z());
      statusBar()->showMessage(tr("Placed on the ground."), 3000);
      return;
    }
    spec = QStringLiteral("XY");
  } else if (const auto b = session_.document().body(body.toStdString())) {
    spec = faceSpecAt(*b, at);
    if (spec.isEmpty()) {
      statusBar()->showMessage(tr("Click a flat face, or empty ground."), 4000);
      return;
    }
  } else {
    return;
  }
  gp_Ax3 frame;
  try {
    frame = session_.document().planeFrame(spec.toStdString());
  } catch (const std::exception& e) {
    statusBar()->showMessage(QString::fromUtf8(e.what()), 4000);
    return;
  }
  placeOnPlane(spec, frame, at);
}

void MainWindow::placeOnPlane(const QString& spec, const gp_Ax3& frame, const gp_Pnt& at) {
  // On a body's face: joined to that body.
  QString body;
  if (spec.startsWith(QLatin1String("face:"))) body = spec.mid(5, spec.indexOf(QLatin1Char('|')) - 5);
  viewport_->setPlanePicking(false);   // the plane is chosen; the clicks now draw
  active_->setInputForTest(QStringLiteral("plane"), spec);
  const gp_Vec d(frame.Location(), at);
  const double u = d.Dot(gp_Vec(frame.XDirection())), v = d.Dot(gp_Vec(frame.YDirection()));
  active_->setRealInput(QStringLiteral("x"), u);
  active_->setRealInput(QStringLiteral("y"), v);
  active_->setRealInput(QStringLiteral("z"), 0.0);
  const QString cid = active_->commandId();
  if (cid == QLatin1String(doc::kCmdSphere))   // resting on the plane
    active_->setRealInput(QStringLiteral("z"), active_->realInput(QStringLiteral("diameter")).value_or(1) / 2);
  else if (cid == QLatin1String(doc::kCmdTorus))
    active_->setRealInput(QStringLiteral("z"), active_->realInput(QStringLiteral("section")).value_or(0.5) / 2);
  // With a component active, a face of another component's body is only
  // where it is drawn: the new body is the active component's own.
  if (!body.isEmpty()) {
    const auto& d = session_.document();
    if (const auto ac = d.component(d.activeComponent()))
      if (std::find(ac->bodies.begin(), ac->bodies.end(), body.toStdString()) == ac->bodies.end()) body.clear();
  }
  if (!body.isEmpty()) {   // on a body's face: joined to it
    if (active_->textInput(QStringLiteral("operation")) == QLatin1String("New Body"))
      active_->setInputForTest(QStringLiteral("operation"), QStringLiteral("Join"));
    active_->pickBody(body);
  } else if (active_->textInput(QStringLiteral("operation")) != QLatin1String("New Body") &&
             active_->textInput(QStringLiteral("operation")) != QLatin1String("New Component")) {
    active_->setInputForTest(QStringLiteral("operation"), QStringLiteral("New Body"));
  }
  startPrimitiveDraw(frame, u, v);
  statusBar()->showMessage(body.isEmpty() ? tr("Drawing on %1.").arg(spec == QLatin1String("XY") ? tr("the ground") : spec)
                                          : tr("Placed on %1.").arg(body), 3000);
}

void MainWindow::startPrimitiveDraw(const gp_Ax3& frame, double u0, double v0) {
  auto drawer = std::make_shared<PrimitiveDrawer>();
  drawer->view = viewport_;
  drawer->frame = frame;
  const QString cid = active_->commandId();
  const bool box = cid == QLatin1String(doc::kCmdBox);
  auto local = [frame](const gp_Pnt& p) {
    const gp_Vec d(frame.Location(), p);
    return std::pair<double, double>(d.Dot(gp_Vec(frame.XDirection())), d.Dot(gp_Vec(frame.YDirection())));
  };
  PrimitiveDrawer* d = drawer.get();
  const Unit unit = lengthUnit();
  auto show = [unit](double cm) {
    return QString::number(fromInternal(cm, unit), 'f', 2) + QLatin1Char(' ') + QString::fromUtf8(unitSymbol(unit).data(), static_cast<qsizetype>(unitSymbol(unit).size()));
  };
  // The base from the cursor, with typed sizes kept (the cursor still gives the side).
  drawer->moved = [this, d, box, cid, local, u0, v0, show](const gp_Pnt& p) {
    if (!active_) return;
    const auto [u, v] = local(p);
    const double tiny = 1e-4;
    if (box) {
      const double su = u < u0 ? -1 : 1, sv = v < v0 ? -1 : 1;
      const double len = d->locked[0] ? d->typed[0] : std::abs(u - u0);
      const double wid = d->locked[1] ? d->typed[1] : std::abs(v - v0);
      if (len < tiny || wid < tiny) return;
      active_->setRealInput(QStringLiteral("x"), su < 0 ? u0 - len : u0);
      active_->setRealInput(QStringLiteral("y"), sv < 0 ? v0 - wid : v0);
      active_->setRealInput(QStringLiteral("length"), len);
      active_->setRealInput(QStringLiteral("width"), wid);
      if (!d->editing[0]) d->boxes[0]->setText(show(len));
      if (!d->editing[1]) d->boxes[1]->setText(show(wid));
      return;
    }
    const double dia = d->locked[0] ? d->typed[0] : 2 * std::hypot(u - u0, v - v0);
    if (dia < tiny) return;
    active_->setRealInput(QStringLiteral("diameter"), dia);
    if (cid == QLatin1String(doc::kCmdSphere)) active_->setRealInput(QStringLiteral("z"), dia / 2);
    if (!d->editing[0]) d->boxes[0]->setText(show(dia));
  };
  drawer->clicked = [this](const gp_Pnt& p) {
    if (!drawer_) return;
    drawer_->moved(p);
    // Done with the base: the height is the arrow's (or typed).
    QTimer::singleShot(0, this, [this] { endPrimitiveDraw(); });
  };
  drawer->cancelled = [this] { QTimer::singleShot(0, this, [this] { endPrimitiveDraw(); }); };
  // The size boxes.
  const QStringList names = box ? QStringList{tr("Length"), tr("Width")} : QStringList{tr("Diameter")};
  for (const QString& name : names) {
    auto* e = new QLineEdit(viewport_);
    e->setObjectName(QStringLiteral("primitive") + name);
    e->setToolTip(tr("%1: type a value, Tab for the next box, Enter to set the base").arg(name));
    e->setAlignment(Qt::AlignCenter);
    e->setFixedWidth(110);
    e->setStyleSheet(QStringLiteral("QLineEdit { background: rgba(30,34,40,215); color: #f0f2f5; border: 1px solid #5b6472;"
                                    " border-radius: 3px; padding: 2px; }"
                                    "QLineEdit:focus { border: 1px solid #5b6472; border-bottom: 2px solid #3d8ee8; }"
                                    "QLineEdit[locked=\"true\"] { border: 2px solid #3d8ee8; font-weight: bold; }"));
    e->installEventFilter(&drawer->keys);
    const size_t i = drawer->boxes.size();
    connect(e, &QLineEdit::textEdited, this, [d, i] { d->editing[i] = true; });
    drawer->boxes.push_back(e);
  }
  drawer->locked.assign(names.size(), false);
  drawer->editing.assign(names.size(), false);
  drawer->typed.assign(names.size(), 0.0);
  // A typed box: its value locked (the base follows it), then Tab moves on
  // and Enter sets the base.
  drawer->keys.onKey = [this, d, unit](QKeyEvent* k) {
    if (!drawer_ || drawer_.get() != d) return false;
    const int key = k->key();
    if (key == Qt::Key_Escape) {
      d->cancelled();
      return true;
    }
    if (key != Qt::Key_Tab && key != Qt::Key_Backtab && key != Qt::Key_Return && key != Qt::Key_Enter) return false;
    size_t i = 0;
    while (i < d->boxes.size() && !d->boxes[i]->hasFocus()) ++i;
    if (i < d->boxes.size() && d->editing[i]) {
      try {
        const double v = session_.document().evaluate(d->boxes[i]->text().toStdString(), unit);
        if (v > 0) {
          d->typed[i] = v;
          d->locked[i] = true;
          d->boxes[i]->setProperty("locked", true);
          d->boxes[i]->style()->unpolish(d->boxes[i]);
          d->boxes[i]->style()->polish(d->boxes[i]);
        }
      } catch (const std::exception& e) {
        statusBar()->showMessage(QString::fromUtf8(e.what()), 4000);
        return true;
      }
      d->editing[i] = false;
      if (d->seen) d->moved(d->last);
    }
    if (key == Qt::Key_Return || key == Qt::Key_Enter) {
      if (d->seen) d->clicked(d->last);
      else QTimer::singleShot(0, this, [this] { endPrimitiveDraw(); });
      return true;
    }
    const size_t n = d->boxes.size();
    const size_t next = key == Qt::Key_Backtab ? (i + n - 1) % n : (i + 1) % n;
    d->boxes[next]->setFocus();
    d->boxes[next]->selectAll();
    return true;
  };
  // Until the cursor moves, the first corner stands for it (sizes typed at once).
  drawer->last = frame.Location()
                     .Translated(gp_Vec(frame.XDirection()) * u0)
                     .Translated(gp_Vec(frame.YDirection()) * v0);
  drawer->seen = true;
  drawer_ = drawer;
  {
    const QPoint c = viewport_->mapFromGlobal(QCursor::pos());
    drawer->cursor = c;
    drawer->place();
    for (QLineEdit* b : drawer->boxes) b->show();
    drawer->boxes.front()->setFocus();
    drawer->boxes.front()->selectAll();
  }
  viewport_->setInteractor(drawer.get());
  viewport_->setCursorHint(box ? tr("Click the opposite corner, or type the sizes")
                               : tr("Click to set the diameter, or type it"));
  updateDragArrow();
}

void MainWindow::endPrimitiveDraw() {
  if (!drawer_) return;
  viewport_->setInteractor(nullptr);
  drawer_.reset();
  viewport_->setCursorHint(QString());
  updateDragArrow();
}

// The centre of a round edge of `shape` (a face or a whole body) within 10 px
// of the cursor; with `plane`, only centres lying in it.
std::optional<gp_Pnt> MainWindow::circleCentreNear(const TopoDS_Shape& shape, const QPointF& pos, const gp_Ax3* plane) const {
  std::optional<gp_Pnt> best;
  double bestD = 10;
  for (TopExp_Explorer it(shape, TopAbs_EDGE); it.More(); it.Next()) {
    BRepAdaptor_Curve c(TopoDS::Edge(it.Current()));
    if (c.GetType() != GeomAbs_Circle) continue;
    const gp_Pnt centre = c.Circle().Location();
    if (plane && std::abs(gp_Vec(plane->Location(), centre).Dot(gp_Vec(plane->Direction()))) > 1e-6) continue;
    const double d = QLineF(viewport_->toWidget(centre), pos).length();
    if (d < bestD) {
      bestD = d;
      best = centre;
    }
  }
  return best;
}

bool MainWindow::holeDrag(QEvent* e) {
  if (e->type() != QEvent::MouseButtonPress && e->type() != QEvent::MouseMove && e->type() != QEvent::MouseButtonRelease)
    return false;
  auto* me = static_cast<QMouseEvent*>(e);
  const bool holeOpen = active_ && active_->commandId() == QLatin1String(doc::kCmdHole) &&
                        active_->textInput(QStringLiteral("placement")) == QLatin1String("On Face");
  if (!holeOpen) {
    holeDragIndex_ = -1;
    return false;
  }
  QStringList pts = active_->textInput(QStringLiteral("points")).split(QLatin1Char(';'), Qt::SkipEmptyParts);
  auto pointOf = [](const QString& s) -> std::optional<gp_Pnt> {
    const QStringList xyz = s.split(QLatin1Char(','));
    if (xyz.size() != 3) return std::nullopt;
    return gp_Pnt(xyz[0].toDouble(), xyz[1].toDouble(), xyz[2].toDouble());
  };
  switch (e->type()) {
    case QEvent::MouseButtonPress: {
      if (me->button() != Qt::LeftButton) return false;
      // On a placed hole's centre (within 10 px): drag it, in its face's plane.
      for (int i = 0; i < pts.size(); ++i) {
        const auto p = pointOf(pts[i]);
        if (!p || (viewport_->toWidget(*p) - me->position()).manhattanLength() > 10) continue;
        const TopoDS_Shape body = originalShape(active_->currentBody());
        const auto at = body.IsNull() ? std::nullopt : kernel::pointOnBody(body, {p->X(), p->Y(), p->Z()});
        if (!at) return false;
        holeDragPlane_ = gp_Ax3(*p, gp_Dir(at->normal.x, at->normal.y, at->normal.z));
        holeDragIndex_ = i;
        viewport_->setCursor(Qt::SizeAllCursor);
        return true;
      }
      return false;
    }
    case QEvent::MouseMove: {
      if (holeDragIndex_ < 0) {
        // Over a hole's centre: the cursor says it can be dragged.
        bool over = false;
        for (const QString& s : pts)
          if (const auto p = pointOf(s); p && (viewport_->toWidget(*p) - me->position()).manhattanLength() <= 10) over = true;
        if (over) viewport_->setCursor(Qt::SizeAllCursor);
        else if (viewport_->cursor().shape() == Qt::SizeAllCursor) viewport_->unsetCursor();
        return false;
      }
      gp_Pnt p;
      if (holeDragIndex_ >= pts.size() || !viewport_->planePoint(me->position(), holeDragPlane_, p)) return true;
      // Snaps to the centre of a round edge in the hole's plane (a boss, another hole).
      if (!(me->modifiers() & Qt::ControlModifier)) {
        const TopoDS_Shape body = originalShape(active_->currentBody());
        if (!body.IsNull())
          if (const auto c = circleCentreNear(body, me->position(), &holeDragPlane_)) {
            p = *c;
            statusBar()->showMessage(tr("Snapped to a circle's centre (hold Ctrl to move freely)."), 2000);
          }
      }
      pts[holeDragIndex_] = QStringLiteral("%1,%2,%3").arg(p.X(), 0, 'g', 12).arg(p.Y(), 0, 'g', 12).arg(p.Z(), 0, 'g', 12);
      active_->setInputForTest(QStringLiteral("points"), pts.join(QLatin1Char(';')));
      return true;
    }
    case QEvent::MouseButtonRelease:
      if (holeDragIndex_ < 0) return false;
      holeDragIndex_ = -1;
      viewport_->unsetCursor();
      updateDragArrow();
      return true;
    default:
      return false;
  }
}

// --- Edit Form: the open Create Form panel's control grid in the canvas ----

bool MainWindow::formOpen() const { return active_ && active_->commandId() == QLatin1String(doc::kCmdForm); }

void MainWindow::refreshFormNet() {
  if (!formOpen()) {
    if (!formNet_.empty() || formSelected_ >= 0) {
      formNet_.clear();
      formSelected_ = -1;
      viewport_->setControlNet({}, 0, 0, false, -1);
      viewport_->clearTriad();
    }
    return;
  }
  const tsr::Inputs& in = active_->commandInputs();
  try {
    formFrame_ = session_.document().planeFrame(active_->textInput(QStringLiteral("plane")).toStdString());
  } catch (const std::exception&) {
    return;
  }
  formLocal_ = doc::formControlPoints(in);
  const auto [rows, cols] = doc::formGrid(in);
  formRows_ = rows;
  formCols_ = cols;
  formClosed_ = doc::formClosed(in);
  formPinched_ = doc::formPinched(in);
  formNet_.clear();
  for (const auto& p : formLocal_)
    formNet_.push_back(formFrame_.Location()
                           .Translated(gp_Vec(formFrame_.XDirection()) * p.x)
                           .Translated(gp_Vec(formFrame_.YDirection()) * p.y)
                           .Translated(gp_Vec(formFrame_.Direction()) * p.z));
  if (formSelected_ >= static_cast<int>(formNet_.size())) formSelected_ = -1;
  viewport_->setControlNet(formNet_, rows, cols, formClosed_, formSelected_);
}

bool MainWindow::formPick(QEvent* e) {
  if (e->type() != QEvent::MouseButtonPress || !formOpen() || formNet_.empty()) return false;
  auto* me = static_cast<QMouseEvent*>(e);
  if (me->button() != Qt::LeftButton) return false;
  int best = -1;
  double bestD = 12;
  for (size_t i = 0; i < formNet_.size(); ++i)
    if (const double d = QLineF(viewport_->toWidget(formNet_[i]), me->position()).length(); d < bestD) {
      bestD = d;
      best = static_cast<int>(i);
    }
  if (best < 0) return false;
  formSelected_ = best;
  viewport_->setPlanePicking(false);   // clicks now pick control points, so no plane hint
  viewport_->setCursorHint(tr("Drag the triad, or click another control point"));
  formTriadStart_ = formNet_[static_cast<size_t>(best)];
  formTriadValues_ = {};
  QStringList texts;
  for (int i = 0; i < 6; ++i) texts << (i < 3 ? QStringLiteral("0 mm") : QStringLiteral("0 deg"));
  viewport_->setTriad(formTriadStart_, formTriadValues_, texts);
  viewport_->setControlNet(formNet_, formRows_, formCols_, formClosed_, formSelected_);
  statusBar()->showMessage(tr("Control point %1: drag the triad to move it.").arg(best + 1), 4000);
  return true;
}

void MainWindow::formTriadDrag(const QVector<double>& values) {
  if (!formOpen() || formSelected_ < 0 || formSelected_ >= static_cast<int>(formLocal_.size())) return;
  for (int i = 0; i < 3 && i < values.size(); ++i) formTriadValues_[i] = values[i];
  const gp_Pnt to(formTriadStart_.X() + formTriadValues_[0], formTriadStart_.Y() + formTriadValues_[1],
                  formTriadStart_.Z() + formTriadValues_[2]);
  // Back into the plane's axes, then the grid into the panel (the preview follows).
  const gp_Vec d(formFrame_.Location(), to);
  const kernel::Vec3 local{d.Dot(gp_Vec(formFrame_.XDirection())), d.Dot(gp_Vec(formFrame_.YDirection())),
                           d.Dot(gp_Vec(formFrame_.Direction()))};
  const int row = formCols_ > 0 ? formSelected_ / formCols_ : 0;
  if (formPinched_ && (row == 0 || row == formRows_ - 1)) {
    // A pole of a sphere or box form: its whole row is the one point.
    for (int c = 0; c < formCols_; ++c) formLocal_[static_cast<size_t>(row * formCols_ + c)] = local;
  } else {
    formLocal_[static_cast<size_t>(formSelected_)] = local;
  }
  nlohmann::json net = nlohmann::json::array();
  for (const auto& p : formLocal_) net.push_back({p.x, p.y, p.z});
  active_->setInputForTest(QStringLiteral("net"), QString::fromStdString(net.dump()));
  QStringList texts;
  for (int i = 0; i < 6; ++i) texts << (i < 3 ? QStringLiteral("%1 mm").arg(formTriadValues_[i] * 10, 0, 'g', 6) : QStringLiteral("0 deg"));
  viewport_->setTriad(to, formTriadValues_, texts);
}

}  // namespace tsr::app
