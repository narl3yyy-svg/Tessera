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

#include <BRepAdaptor_Surface.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>

#include <QKeyEvent>
#include <QMouseEvent>
#include <QStatusBar>
#include <QTimer>

#include <cmath>
#include <functional>

namespace tsr::app {

// Takes the canvas's left button while a primitive's base is drawn.
class PrimitiveDrawer : public ViewInteractor {
public:
  Viewport* view = nullptr;
  gp_Ax3 frame;
  std::function<void(const gp_Pnt&)> moved, clicked;
  std::function<void()> cancelled;

  void mouseMove(QMouseEvent* e) override {
    gp_Pnt p;
    if (view->planePoint(e->position(), frame, p)) moved(p);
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

void MainWindow::placePrimitive(const QString& body, const gp_Pnt& at) {
  if (!active_ || !isPrimitive(active_->commandId())) return;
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
  if (!body.isEmpty()) {   // on a body's face: joined to it
    if (active_->textInput(QStringLiteral("operation")) == QLatin1String("New Body"))
      active_->setInputForTest(QStringLiteral("operation"), QStringLiteral("Join"));
    active_->pickBody(body);
  } else if (active_->textInput(QStringLiteral("operation")) != QLatin1String("New Body")) {
    active_->setInputForTest(QStringLiteral("operation"), QStringLiteral("New Body"));
  }
  startPrimitiveDraw(frame, u, v);
  statusBar()->showMessage(body.isEmpty() ? tr("Placed on the ground.") : tr("Placed on %1.").arg(body), 3000);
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
  drawer->moved = [this, box, cid, local, u0, v0](const gp_Pnt& p) {
    if (!active_) return;
    const auto [u, v] = local(p);
    const double tiny = 1e-4;
    if (box) {
      if (std::abs(u - u0) < tiny || std::abs(v - v0) < tiny) return;
      active_->setRealInput(QStringLiteral("x"), std::min(u, u0));
      active_->setRealInput(QStringLiteral("y"), std::min(v, v0));
      active_->setRealInput(QStringLiteral("length"), std::abs(u - u0));
      active_->setRealInput(QStringLiteral("width"), std::abs(v - v0));
      return;
    }
    const double r = std::hypot(u - u0, v - v0);
    if (r < tiny) return;
    active_->setRealInput(QStringLiteral("diameter"), 2 * r);
    if (cid == QLatin1String(doc::kCmdSphere)) active_->setRealInput(QStringLiteral("z"), r);
  };
  drawer->clicked = [this](const gp_Pnt& p) {
    if (!drawer_) return;
    drawer_->moved(p);
    // Done with the base: the height is the arrow's (or typed).
    QTimer::singleShot(0, this, [this] { endPrimitiveDraw(); });
  };
  drawer->cancelled = [this] { endPrimitiveDraw(); };
  drawer_ = drawer;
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

}  // namespace tsr::app
