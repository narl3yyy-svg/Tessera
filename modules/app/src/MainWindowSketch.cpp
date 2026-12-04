// MainWindow: sketch mode (SKETCH ribbon tab, plane picking, finish/cancel)
// and profile picking for features that take profiles (Extrude).
#include "ProfileCache.h"
#include "CommandDialog.h"
#include "Icons.h"
#include "MainWindow.h"
#include "TimelineBar.h"

#include <QDateTime>
#include <QCursor>
#include <BRepAdaptor_Surface.hxx>

#include <QGuiApplication>
#include <QMenu>
#include <limits>
#include <TopoDS.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <BRep_Tool.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include "SketchEditor.h"
#include "SketchPalette.h"
#include "Viewport.h"

#include "tsr/doc/DocCommands.h"
#include "tsr/kernel/Kernel.h"

#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include "tsr/sketch/SketchGeometry.h"

#include <QButtonGroup>

#include <algorithm>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QShortcut>
#include <QStatusBar>
#include <QTabWidget>
#include <QToolButton>
#include <QTimer>
#include <QVBoxLayout>
#include <gp_Pln.hxx>

namespace tsr::app {

namespace {
QString qs(const std::string& s) { return QString::fromStdString(s); }
} // namespace

bool MainWindow::sketchVisible(const std::string& name) const {
  if (auto it = sketchVisibility_.find(name); it != sketchVisibility_.end()) return it->second;
  // Default: hidden once a later feature uses it (the profile became solid).
  if (usedSketchesNow_) return !usedSketchesNow_->count(name);
  return !usedSketches().count(name);
}

// The sketches a working feature takes as its sketch, path or a section.
std::set<std::string> MainWindow::usedSketches() const {
  std::set<std::string> used;
  for (const auto& f : session_.document().features()) {
    if (!f.error.empty() || f.suppressed) continue;
    for (const char* key : {"sketch", "path"})
      if (auto it = f.inputs.find(key); it != f.inputs.end())
        if (auto s = std::get_if<std::string>(&it->second)) used.insert(*s);
    if (auto it = f.inputs.find("sections"); it != f.inputs.end())
      if (auto s = std::get_if<std::string>(&it->second))
        for (const auto& part : QString::fromStdString(*s).split(QLatin1Char(';'))) used.insert(part.toStdString());
  }
  return used;
}

// While one lives, sketchVisible() reads the used sketches found once, not
// for every sketch (reading the features parses all of them).
MainWindow::UsedSketchesScope::UsedSketchesScope(const MainWindow& w) : w_(w), outer_(w.usedSketchesNow_.has_value()) {
  if (!outer_) w_.usedSketchesNow_ = w_.usedSketches();
}
MainWindow::UsedSketchesScope::~UsedSketchesScope() {
  if (!outer_) w_.usedSketchesNow_.reset();
}

// ---------------------------------------------------------------------------
void MainWindow::beginSketch() {
  if (editor_ || active_) {
    statusBar()->showMessage(tr("Finish the current command first."), 3000);
    return;
  }
  if (!viewport_->available()) {
    // No 3D view to click in: sketch on the XY plane.
    startSketch(QStringLiteral("XY"));
    return;
  }
  viewport_->setPlanePicking(true);
  statusBar()->showMessage(tr("Create Sketch: click an origin plane or a flat face (Esc cancels)."));
}

SketchEditor* MainWindow::startSketch(const QString& planeSpec) {
  if (editor_ || active_) return nullptr;
  try {
    (void)session_.document().planeFrame(planeSpec.toStdString());
  } catch (const std::exception& e) {
    statusBar()->showMessage(qs(e.what()), 5000);
    return nullptr;
  }
  viewport_->setPlanePicking(false);
  const QString name = qs(session_.document().nextSketchName());
  rememberViewBeforeSketch();
  editor_ = new SketchEditor(session_, viewport_, name, planeSpec, 0.0, -1, sketch::Sketch(), this);
  enterSketchMode();
  return editor_;
}

SketchEditor* MainWindow::editSketch(int featureId) {
  if (editor_ || active_ || session_.document().hasOpenTransaction()) {
    statusBar()->showMessage(tr("Finish the current command first."), 3000);
    return nullptr;
  }
  const auto f = session_.document().feature(featureId);
  if (!f || f->commandId != doc::kCmdSketch) return nullptr;
  auto str = [&](const char* k) {
    auto it = f->inputs.find(k);
    if (it == f->inputs.end()) return std::string();
    auto p = std::get_if<std::string>(&it->second);
    return p ? *p : std::string();
  };
  double offset = 0;
  if (auto it = f->inputs.find("offset"); it != f->inputs.end())
    if (auto p = std::get_if<double>(&it->second)) offset = *p;
  sketch::Sketch s;
  try {
    // Prefer the solved geometry stored by the last recompute.
    const auto rec = session_.document().sketch(f->name);
    s = sketch::Sketch::fromJson(rec ? rec->data : str("data"));
    // Where the last recompute put it (a sketch on a face follows the face).
    const QString plane = rec ? qs(rec->plane) : qs(str("plane"));
    rememberViewBeforeSketch();
    editor_ = new SketchEditor(session_, viewport_, qs(f->name), plane, offset, featureId, s, this);
  } catch (const sketch::SketchError& e) {
    QMessageBox::warning(this, tr("Edit Sketch"), qs(e.what()));
    return nullptr;
  }
  enterSketchMode();
  return editor_;
}

void MainWindow::rememberViewBeforeSketch() {
  const Viewport::ViewCamera c = viewport_->camera();
  const gp_Vec out(c.target, c.eye);
  viewBeforeSketch_.reset();
  if (out.Magnitude() < 1e-9) return;
  const gp_Dir d(out);
  viewBeforeSketch_ = {d.X(), d.Y(), d.Z(), c.up.X(), c.up.Y(), c.up.Z()};
}

void MainWindow::enterSketchMode() {
  connect(editor_, &SketchEditor::message, this, [this](const QString& m) { statusBar()->showMessage(m); });
  connect(editor_, &SketchEditor::changed, this, [this] {
    undo_->setEnabled(editor_ && editor_->canUndo());
    redo_->setEnabled(editor_ && editor_->canRedo());
  });
  connect(editor_, &SketchEditor::redrawn, this, [this] { updateSketchTriad(); });
  sketchTab_ = buildSketchTab();
  ribbon_->insertTab(0, ribbonPage(sketchTab_), tr("SKETCH"));
  ribbon_->setCurrentIndex(0);
  for (int i = 1; i < ribbon_->count(); ++i) ribbon_->setTabEnabled(i, false);
  for (QShortcut* s : sketchShortcuts_) s->setEnabled(true);
  for (QShortcut* g : globalShortcuts_)
    for (QShortcut* s : sketchShortcuts_)
      if (g->key() == s->key()) g->setEnabled(false);
  timeline_->setEnabled(false);
  viewport_->setBodiesGhosted(true);

  // SKETCH PALETTE, in the canvas on the right like the command panels.
  palette_ = new SketchPalette(editor_, viewport_);
  palette_->setGrid(viewport_->gridVisible(), viewport_->gridSnap());
  connect(palette_, &SketchPalette::lookAtRequested, this, [this] {
    if (editor_) viewport_->lookAt(editor_->frame());
  });
  connect(palette_, &SketchPalette::sliceToggled, this, [this](bool on) {
    if (!editor_) return;
    const gp_Ax3& f = editor_->frame();
    viewport_->setSection(on, gp_Pln(f.Location(), f.Direction()));   // removes what is in front of the plane
  });
  connect(palette_, &SketchPalette::gridToggled, this, [this](bool on) { viewport_->setGridVisible(on); });
  connect(palette_, &SketchPalette::snapToggled, this, [this](bool on) { viewport_->setGridSnap(on); });
  connect(palette_, &SketchPalette::finishRequested, this, [this] {
    QTimer::singleShot(0, this, [this] { finishSketch(); });   // not from inside the palette that closes
  });
  connect(editor_, &SketchEditor::changed, palette_, &SketchPalette::sync);
  connect(editor_, &SketchEditor::toolChanged, this, &MainWindow::syncSketchTools);
  connect(editor_, &SketchEditor::redrawn, this, &MainWindow::syncConstraintButtons);
  palette_->show();
  placeDialog(palette_);
  syncSketchTools();
  refresh();
  viewport_->setFocus();
}

void MainWindow::exitSketchMode() {
  if (sketchTriadPoint_ >= 0) viewport_->clearTriad();
  sketchTriadPoint_ = -1;
  for (QShortcut* s : sketchShortcuts_) s->setEnabled(false);
  for (QShortcut* g : globalShortcuts_) g->setEnabled(true);
  if (sketchTab_) {
    for (int i = 0; i < ribbon_->count(); ++i)
      if (ribbon_->widget(i)->isAncestorOf(sketchTab_)) {
        QWidget* wrapper = ribbon_->widget(i);
        ribbon_->removeTab(i);
        wrapper->deleteLater();
        break;
      }
    sketchTab_->deleteLater();
    sketchTab_ = nullptr;
  }
  toolButtons_.clear();
  constructionButton_ = nullptr;
  for (int i = 0; i < ribbon_->count(); ++i)
    ribbon_->setTabEnabled(i, !ribbon_->tabToolTip(i).startsWith(tr("Planned")));
  timeline_->setEnabled(true);
  viewport_->setBodiesGhosted(false);
  if (palette_) {
    const bool sliced = palette_->sliceOn();
    palette_->hide();
    palette_->deleteLater();
    palette_ = nullptr;
    if (sliced) applySection();   // back to the design's own section analysis, if any
  }
  delete editor_;   // restores the view's grid and mouse handling
  editor_ = nullptr;
  refresh();
  // Back to the way the design was looked at before the sketch (as the
  // familiar tool turns back), still centred on where the sketch was.
  if (viewBeforeSketch_) {
    const auto& w = *viewBeforeSketch_;
    Viewport::ViewCamera back = viewport_->camera();
    back.eye = back.target.Translated(gp_Vec(w[0], w[1], w[2]) * back.eye.Distance(back.target));
    back.up = gp_Dir(w[3], w[4], w[5]);
    viewport_->glideTo(back);
    viewBeforeSketch_.reset();
  }
}

bool MainWindow::finishSketch() {
  if (!editor_) return false;
  const std::string err = editor_->finish();
  if (!err.empty()) {
    QMessageBox::warning(this, tr("Finish Sketch"), qs(err));
    return false;
  }
  const QString name = editor_->name();
  exitSketchMode();
  statusBar()->showMessage(tr("%1 finished. Use Extrude (E) to give it depth.").arg(name), 6000);
  return true;
}

void MainWindow::cancelSketch() {
  if (!editor_) return;
  exitSketchMode();
  statusBar()->showMessage(tr("Sketch changes discarded."), 3000);
}

QWidget* MainWindow::buildSketchTab() {
  auto* page = new QWidget;
  auto* row = new QHBoxLayout(page);
  row->setContentsMargins(6, 2, 6, 2);
  row->setSpacing(2);
  auto* group = new QButtonGroup(page);
  group->setExclusive(true);
  toolButtons_.clear();

  // A ribbon panel, as the familiar sketch tab has: its everyday tools in a
  // row, and its title (CREATE \u25be) a menu of every tool in it.
  struct Panel {
    QHBoxLayout* row;
    QMenu* menu;
  };
  constexpr int kIcon = 24;
  auto panel = [&](const QString& title) {
    auto* box = new QWidget;
    auto* col = new QVBoxLayout(box);
    col->setContentsMargins(3, 0, 3, 0);
    col->setSpacing(0);
    auto* buttons = new QHBoxLayout;
    buttons->setSpacing(0);
    col->addLayout(buttons);
    auto* label = new QToolButton;
    label->setObjectName(QStringLiteral("sketch.panel-") + title.toLower());
    label->setText(title + QStringLiteral(" \u25be"));
    label->setAutoRaise(true);
    label->setPopupMode(QToolButton::InstantPopup);
    label->setToolButtonStyle(Qt::ToolButtonTextOnly);
    label->setStyleSheet(QStringLiteral("QToolButton::menu-indicator { image: none; width: 0; }"));
    QFont f = label->font();
    f.setPointSizeF(f.pointSizeF() * 0.85);
    label->setFont(f);
    auto* menu = new QMenu(label);
    label->setMenu(menu);
    col->addWidget(label, 0, Qt::AlignHCenter);
    row->addWidget(box);
    auto* sep = new QFrame;
    sep->setFrameShape(QFrame::VLine);
    sep->setFrameShadow(QFrame::Sunken);
    row->addWidget(sep);
    return Panel{buttons, menu};
  };
  // A tool in the panel's menu; `inRow` also gives it a button in the row.
  auto menuEntry = [&](const Panel& into, SketchEditor::Tool tool, const QString& iconName, const QString& name,
                       const QString& key) {
    QAction* a = into.menu->addAction(key.isEmpty() ? name : name + QLatin1Char('\t') + key);
    a->setObjectName(QStringLiteral("sketch.menu-") + iconName);
    setIcon(a, iconName);
    connect(a, &QAction::triggered, this, [this, tool] {
      if (editor_) editor_->setTool(tool);
    });
  };
  auto toolButton = [&](const Panel& into, SketchEditor::Tool tool, const QString& iconName, const QString& name,
                        const QString& key, bool inRow = true) {
    menuEntry(into, tool, iconName, name, key);
    if (!inRow) return;
    auto* b = new QToolButton;
    b->setObjectName(QStringLiteral("sketch.") + iconName);
    setIcon(b, iconName);
    b->setIconSize(QSize(kIcon, kIcon));
    b->setAutoRaise(true);
    b->setCheckable(true);
    b->setToolTip(key.isEmpty() ? name : QStringLiteral("%1 (%2)").arg(name, key));
    b->setAccessibleName(name);
    group->addButton(b);
    into.row->addWidget(b);
    connect(b, &QToolButton::clicked, this, [this, tool] {
      if (editor_) editor_->setTool(tool);
    });
    toolButtons_.emplace_back(static_cast<int>(tool), b);
  };

  // A split button for kindred tools, as the familiar CREATE panel has
  // (Rectangle, Circle, Arc, Slot): it runs the tool it shows; its arrow
  // lists the others, and the one picked is shown from then on.
  struct Item {
    SketchEditor::Tool tool;
    QString icon, name, key;
  };
  auto toolGroup = [&](const Panel& into, const QString& id, const std::vector<Item>& items) {
    for (const Item& it : items) menuEntry(into, it.tool, it.icon, it.name, it.key);
    auto* b = new QToolButton;
    b->setObjectName(QStringLiteral("sketch.group-") + id);
    b->setIconSize(QSize(kIcon, kIcon));
    b->setAutoRaise(true);
    b->setCheckable(true);
    b->setPopupMode(QToolButton::MenuButtonPopup);
    auto* menu = new QMenu(b);
    auto show = [this, b](const Item& it) {
      setIcon(b, it.icon);
      b->setToolTip(it.key.isEmpty() ? it.name : QStringLiteral("%1 (%2)").arg(it.name, it.key));
      b->setAccessibleName(it.name);
      b->setProperty("tool", static_cast<int>(it.tool));
    };
    show(items.front());
    for (const Item& it : items) {
      QAction* a = menu->addAction(it.key.isEmpty() ? it.name : it.name + QLatin1Char('\t') + it.key);
      a->setObjectName(QStringLiteral("sketch.") + it.icon);
      setIcon(a, it.icon);
      connect(a, &QAction::triggered, this, [this, b, it, show] {
        show(it);
        if (editor_) editor_->setTool(it.tool);
      });
      toolButtons_.emplace_back(static_cast<int>(it.tool), b);
    }
    b->setMenu(menu);
    group->addButton(b);
    into.row->addWidget(b);
    // A variant picked elsewhere (the Sketch Palette, a shortcut, the panel
    // menu) is the one the button shows from then on.
    if (editor_)
      connect(editor_, &SketchEditor::toolChanged, b, [this, items, show] {
        if (!editor_) return;
        for (const Item& it : items)
          if (it.tool == editor_->tool()) show(it);
      });
    connect(b, &QToolButton::clicked, this, [this, b] {
      if (editor_) editor_->setTool(static_cast<SketchEditor::Tool>(b->property("tool").toInt()));
    });
  };

  using T = SketchEditor::Tool;
  const Panel create = panel(tr("CREATE"));
  toolButton(create, T::Select, QStringLiteral("select"), tr("Select / move"), QStringLiteral("Q"));
  toolButton(create, T::Line, QStringLiteral("line"), tr("Line"), QStringLiteral("L"));
  toolButton(create, T::MidpointLine, QStringLiteral("line-mid"), tr("Midpoint Line"), {}, false);
  toolGroup(create, QStringLiteral("rectangle"),
            {{T::Rectangle, QStringLiteral("rectangle"), tr("2-Point Rectangle"), QStringLiteral("R")},
             {T::ThreePointRectangle, QStringLiteral("rectangle-3pt"), tr("3-Point Rectangle"), {}},
             {T::CenterRectangle, QStringLiteral("center-rectangle"), tr("Center Rectangle"), {}}});
  toolGroup(create, QStringLiteral("circle"),
            {{T::Circle, QStringLiteral("circle"), tr("Center Diameter Circle"), QStringLiteral("C")},
             {T::TwoPointCircle, QStringLiteral("circle-2pt"), tr("2-Point Circle"), {}},
             {T::ThreePointCircle, QStringLiteral("circle-3pt"), tr("3-Point Circle"), {}},
             {T::TwoTangentCircle, QStringLiteral("circle-2tan"), tr("2-Tangent Circle"), {}},
             {T::ThreeTangentCircle, QStringLiteral("circle-3tan"), tr("3-Tangent Circle"), {}}});
  toolGroup(create, QStringLiteral("arc"),
            {{T::Arc, QStringLiteral("arc"), tr("Center Point Arc"), QStringLiteral("A")},
             {T::ThreePointArc, QStringLiteral("arc-3pt"), tr("3-Point Arc"), {}},
             {T::TangentArc, QStringLiteral("arc-tangent"), tr("Tangent Arc"), {}}});
  toolGroup(create, QStringLiteral("polygon"),
            {{T::CircumscribedPolygon, QStringLiteral("polygon-circumscribed"), tr("Circumscribed Polygon"), {}},
             {T::Polygon, QStringLiteral("polygon"), tr("Inscribed Polygon"), {}},
             {T::EdgePolygon, QStringLiteral("polygon-edge"), tr("Edge Polygon"), {}}});
  toolButton(create, T::Ellipse, QStringLiteral("ellipse"), tr("Ellipse"), {}, false);
  toolGroup(create, QStringLiteral("slot"),
            {{T::Slot, QStringLiteral("slot"), tr("Center to Center Slot"), {}},
             {T::OverallSlot, QStringLiteral("slot-overall"), tr("Overall Slot"), {}},
             {T::ArcSlot, QStringLiteral("slot-arc"), tr("Center Point Arc Slot"), {}}});
  toolGroup(create, QStringLiteral("spline"),
            {{T::Spline, QStringLiteral("spline"), tr("Fit Point Spline"), {}},
             {T::ControlSpline, QStringLiteral("spline-control"), tr("Control Point Spline"), {}}});
  toolButton(create, T::Conic, QStringLiteral("conic"), tr("Conic Curve"), {}, false);
  toolButton(create, T::Mirror, QStringLiteral("sketch-mirror"), tr("Mirror"), {});
  toolButton(create, T::CircPattern, QStringLiteral("sketch-circular-pattern"), tr("Circular Pattern"), {}, false);
  toolButton(create, T::RectPattern, QStringLiteral("sketch-rect-pattern"), tr("Rectangular Pattern"), {}, false);
  toolButton(create, T::Point, QStringLiteral("point"), tr("Point"), {});
  toolGroup(create, QStringLiteral("text"),
            {{T::Text, QStringLiteral("text"), tr("Text"), {}},
             {T::TextOnPath, QStringLiteral("text-path"), tr("Text on Path"), {}}});
  toolGroup(create, QStringLiteral("project"),
            {{T::Project, QStringLiteral("project"), tr("Project"), QStringLiteral("P")},
             {T::Intersect, QStringLiteral("intersect"), tr("Intersect"), {}},
             {T::Include3D, QStringLiteral("include-3d"), tr("Include 3D Geometry"), {}},
             {T::ProjectSurface, QStringLiteral("project-surface"), tr("Project to Surface"), {}}});
  auto* construction = new QToolButton;
  construction->setObjectName(QStringLiteral("sketch.construction"));
  setIcon(construction, QStringLiteral("construction"));
  construction->setIconSize(QSize(kIcon, kIcon));
  construction->setAutoRaise(true);
  construction->setCheckable(true);
  construction->setToolTip(tr("Construction geometry (X): new curves are reference only, not profiles"));
  connect(construction, &QToolButton::toggled, this, [this](bool on) {
    if (editor_) editor_->setConstruction(on);
  });
  create.row->addWidget(construction);
  constructionButton_ = construction;

  // MODIFY: Fillet, Trim and Offset in the row; the rest in its menu.
  const Panel modify = panel(tr("MODIFY"));
  toolButton(modify, T::Fillet, QStringLiteral("sketch-fillet"), tr("Fillet"), {});
  toolButton(modify, T::Trim, QStringLiteral("trim"), tr("Trim"), QStringLiteral("T"));
  toolButton(modify, T::Offset, QStringLiteral("offset"), tr("Offset"), QStringLiteral("O"));
  toolButton(modify, T::Chamfer, QStringLiteral("sketch-chamfer"), tr("Chamfer"), {}, false);
  toolButton(modify, T::Extend, QStringLiteral("extend"), tr("Extend"), {}, false);
  toolButton(modify, T::Break, QStringLiteral("break"), tr("Break"), {}, false);
  toolButton(modify, T::MoveCopy, QStringLiteral("sketch-move"), tr("Move/Copy"), QStringLiteral("M"), false);
  toolButton(modify, T::SketchScale, QStringLiteral("sketch-scale"), tr("Sketch Scale"), {}, false);

  const Panel constraints = panel(tr("CONSTRAINTS"));
  toolButton(constraints, T::Dimension, QStringLiteral("dimension"), tr("Sketch Dimension"), QStringLiteral("D"));
  toolButton(constraints, T::Coincident, QStringLiteral("c-coincident"), tr("Coincident"), {});
  toolButton(constraints, T::HorizontalVertical, QStringLiteral("c-horizontal-vertical"), tr("Horizontal/Vertical"), {});
  toolButton(constraints, T::Parallel, QStringLiteral("c-parallel"), tr("Parallel"), {});
  toolButton(constraints, T::Perpendicular, QStringLiteral("c-perpendicular"), tr("Perpendicular"), {});
  toolButton(constraints, T::Equal, QStringLiteral("c-equal"), tr("Equal"), {});
  toolButton(constraints, T::Tangent, QStringLiteral("c-tangent"), tr("Tangent"), {});
  toolButton(constraints, T::Curvature, QStringLiteral("c-curvature"), tr("Curvature"), {});
  toolButton(constraints, T::Concentric, QStringLiteral("c-concentric"), tr("Concentric"), {});
  toolButton(constraints, T::Midpoint, QStringLiteral("c-midpoint"), tr("Midpoint"), {});
  toolButton(constraints, T::Collinear, QStringLiteral("c-collinear"), tr("Collinear"), {});
  toolButton(constraints, T::Symmetry, QStringLiteral("c-symmetry"), tr("Symmetry"), {});
  toolButton(constraints, T::Fix, QStringLiteral("c-fix"), tr("Fix/Unfix"), {});

  const Panel view = panel(tr("VIEW"));
  auto* look = new QToolButton;
  setIcon(look, QStringLiteral("sketch"));
  look->setIconSize(QSize(kIcon, kIcon));
  look->setAutoRaise(true);
  look->setToolTip(tr("Look at the sketch plane"));
  connect(look, &QToolButton::clicked, this, [this] {
    if (editor_) viewport_->lookAt(editor_->frame());
  });
  view.row->addWidget(look);
  {
    QAction* a = view.menu->addAction(tr("Look At"));
    setIcon(a, QStringLiteral("sketch"));
    connect(a, &QAction::triggered, this, [this] {
      if (editor_) viewport_->lookAt(editor_->frame());
    });
  }

  row->addStretch();
  auto* finish = new QPushButton(tr("FINISH SKETCH"));
  setIcon(finish, QStringLiteral("finish"));
  finish->setObjectName(QStringLiteral("finishSketch"));
  finish->setIconSize(QSize(26, 26));
  finish->setToolTip(tr("Save the sketch to the design and leave sketch mode"));
  connect(finish, &QPushButton::clicked, this, [this] { finishSketch(); });
  auto* cancel = new QPushButton(tr("Cancel"));
  cancel->setToolTip(tr("Leave sketch mode without saving changes"));
  connect(cancel, &QPushButton::clicked, this, [this] {
    if (editor_ && (editor_->canUndo()) &&
        QMessageBox::question(this, tr("Cancel Sketch"), tr("Discard the changes made in this sketch?")) !=
            QMessageBox::Yes)
      return;
    cancelSketch();
  });
  row->addWidget(cancel);
  row->addWidget(finish);
  return page;
}

SketchPalette* MainWindow::sketchPalette() const { return palette_; }

void MainWindow::syncSketchTools() {
  if (!editor_) return;
  if (palette_) palette_->sync();
  // The buttons share an exclusive group, which never lets the last checked
  // one go: a tool with no button (in a menu only) must leave none lit.
  QButtonGroup* group = toolButtons_.empty() ? nullptr : toolButtons_.front().second->group();
  if (group) group->setExclusive(false);
  for (auto& [tool, button] : toolButtons_) button->setChecked(false);
  for (auto& [tool, button] : toolButtons_)
    if (tool == static_cast<int>(editor_->tool())) button->setChecked(true);
  if (group) group->setExclusive(true);
  if (constructionButton_) constructionButton_->setChecked(editor_->construction());
  syncConstraintButtons();
}

// Constraints that cannot apply to what is selected are greyed out.
void MainWindow::syncConstraintButtons() {
  if (!editor_) return;
  for (auto& [tool, button] : toolButtons_) {
    const bool on = editor_->toolApplies(static_cast<SketchEditor::Tool>(tool));
    if (button->isEnabled() != on) button->setEnabled(on);
  }
}

// ---------------------------------------------------------------------------
// Profile picking (Extrude)

void MainWindow::updateProfilePicking() {
  // Profiles are clickable while a command wants them, and with no command
  // running (picked first, then E extrudes them).
  const bool idle = !active_ && !editor_;
  const bool on = idle || (active_ && active_->hasProfilesInput());
  viewport_->setProfilePicking(on);
  if (!on) return;
  QString sketchName = idle ? preSketch_ : active_->currentSketch();
  const QString picks = idle ? preProfiles_.join(QLatin1Char(';')) : active_->currentProfiles();
  const auto& d = session_.document();
  if (idle && sketchName.isEmpty()) {
    viewport_->setPickedProfiles({}, {});
    return;
  }
  if (sketchName.isEmpty()) {
    const auto all = d.sketches();
    if (all.empty()) return;
    sketchName = qs(all.back().name);
  }
  const auto rec = d.sketch(sketchName.toStdString());
  if (!rec) return;
  std::vector<int> indices;
  try {
    const gp_Ax3 frame = session_.document().planeFrame(rec->plane, rec->offset);
    const auto profiles = cachedProfiles(sketch::Sketch::fromJson(rec->data), frame);
    for (const QString& item : picks.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
      const auto xy = item.split(QLatin1Char(','));
      if (xy.size() != 2) continue;
      const int i = sketch::profileAt(profiles, frame, xy[0].toDouble(), xy[1].toDouble());
      if (i >= 0) indices.push_back(i);
    }
  } catch (const std::exception&) {
    return;
  }
  viewport_->setPickedProfiles(sketchName.toStdString(), indices);
}

// ---------------------------------------------------------------------------
// Edge picking (Fillet, Chamfer)

TopoDS_Shape MainWindow::originalShape(const QString& body) const {
  if (auto it = shapesBeforeCommand_.find(body.toStdString()); it != shapesBeforeCommand_.end()) return it->second;
  return viewport_->bodyShape(body);
}

// The edge or face of the original body a click on the (preview) body means:
// the same one when it is still there, else the nearest one of that kind. A
// click on a fillet's edge therefore means the edge it rounds, as in the
// familiar tool, where clicking it again deselects it.
TopoDS_Shape MainWindow::toOriginal(const QString& body, const TopoDS_Shape& picked) const {
  const TopoDS_Shape orig = originalShape(body);
  if (orig.IsNull() || picked.IsNull()) return picked;
  TopTools_IndexedMapOfShape subs;
  TopExp::MapShapes(orig, picked.ShapeType(), subs);
  if (subs.Contains(picked)) return picked;
  // A point well inside the picked shape.
  gp_Pnt probe;
  if (picked.ShapeType() == TopAbs_EDGE) {
    BRepAdaptor_Curve c(TopoDS::Edge(picked));
    probe = c.Value((c.FirstParameter() + c.LastParameter()) / 2);
  } else if (picked.ShapeType() == TopAbs_FACE) {
    GProp_GProps g;
    BRepGProp::SurfaceProperties(picked, g);
    probe = g.CentreOfMass();
  } else if (picked.ShapeType() == TopAbs_VERTEX) {
    probe = BRep_Tool::Pnt(TopoDS::Vertex(picked));
  } else {
    return picked;
  }
  const TopoDS_Vertex pv = BRepBuilderAPI_MakeVertex(probe).Vertex();
  TopoDS_Shape best;
  double bestD = std::numeric_limits<double>::max();
  for (int i = 1; i <= subs.Extent(); ++i) {
    BRepExtrema_DistShapeShape d(pv, subs(i));
    if (d.IsDone() && d.NbSolution() > 0 && d.Value() < bestD) {
      bestD = d.Value();
      best = subs(i);
    }
  }
  return best.IsNull() ? picked : best;
}

// The highlighted edges / faces are always what the panel holds, resolved on
// the original bodies (so Clear, edits and re-picks all show correctly).
void MainWindow::syncPickedShapes() {
  pickedEdges_.clear();
  if (!active_) return;
  const QString body = active_->currentBody();
  const TopoDS_Shape shape = originalShape(body.isEmpty() && !shapesBeforeCommand_.empty()
                                               ? QString::fromStdString(shapesBeforeCommand_.rbegin()->first)
                                               : body);
  auto add = [&](const QString& refs, bool faces) {
    if (shape.IsNull()) return;
    for (const QString& ref : refs.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
      try {
        const auto r = faces ? kernel::resolveFaces(shape, ref.toStdString()) : kernel::resolveEdges(shape, ref.toStdString());
        if (!r.empty()) pickedEdges_.push_back(r.front());
      } catch (const std::exception&) {
      }
    }
  };
  if (active_->hasEdgesInput()) add(active_->currentEdges(), false);
  if (active_->hasFacesInput()) add(active_->currentFaces(), true);
  updateEdgePicking();
}

// Ctrl held while picking edges or faces: the bodies as they were, without
// the preview, so the picked edges are easy to see.
void MainWindow::setShowOriginal(bool on) {
  if (on == showingOriginal_) return;
  showingOriginal_ = on;
  viewport_->setBodyOverrides(on ? shapesBeforeCommand_ : std::map<std::string, TopoDS_Shape>{});
}

void MainWindow::updateEdgePicking() {
  std::vector<TopAbs_ShapeEnum> types;
  if (active_ && active_->hasEdgesInput()) types.push_back(TopAbs_EDGE);
  if (active_ && active_->hasFacesInput()) types.push_back(TopAbs_FACE);
  if (active_ && active_->hasVerticesInput()) types.push_back(TopAbs_VERTEX);
  // An axis field takes a body edge too (its line, or a round edge's axis),
  // while no faces or edges are being picked for something else.
  if (active_ && active_->hasAxisInput() && types.empty() && !active_->picksBodies())
    types = {TopAbs_EDGE, TopAbs_FACE};   // an edge's line, or a round face's axis
  if (active_ && active_->hasJointOriginInput()) types = {TopAbs_FACE, TopAbs_EDGE, TopAbs_VERTEX};
  if (active_ && active_->commandId() == QLatin1String(doc::kCmdHole) &&
      active_->textInput(QStringLiteral("placement")) == QLatin1String("On Face"))
    types = {TopAbs_FACE, TopAbs_EDGE};   // a click on the body places a hole; an edge is a reference to dimension it to
  if (active_ && active_->commandId() == QLatin1String(doc::kCmdSurfTrim))
    types = {TopAbs_FACE};   // a click on the surface marks a piece to remove
  viewport_->setSubShapePicking(types);
  if (!types.empty()) viewport_->setPickedShapes(pickedEdges_);
}

void MainWindow::onEdgeClicked(const QString& body, const TopoDS_Shape& edge) {
  if (!active_) return;
  if (std::find(bodiesBeforeCommand_.begin(), bodiesBeforeCommand_.end(), body.toStdString()) == bodiesBeforeCommand_.end()) {
    statusBar()->showMessage(tr("That is the preview of this command; pick a face or edge of an existing body."), 4000);
    return;
  }
  if (edge.ShapeType() == TopAbs_EDGE && active_->hasAxisInput() && !active_->hasEdgesInput() &&
      !active_->hasJointOriginInput()) {
    // An axis field: the clicked edge's line (or a round edge's axis).
    const TopoDS_Shape shape = originalShape(body);
    try {
      const std::string ref = kernel::completeEdgeReferences(shape, kernel::edgeReference(shape, toOriginal(body, edge)));
      active_->pickAxis(QStringLiteral("edge:") + body + QLatin1Char('|') + QString::fromStdString(ref));
    } catch (const std::exception& e) {
      statusBar()->showMessage(QString::fromUtf8(e.what()), 4000);
    }
    return;
  }
  // Axis Perpendicular at Point: where the face was clicked is where the axis goes.
  if (edge.ShapeType() == TopAbs_FACE && active_->commandId() == QLatin1String(doc::kCmdAxisNormalAtPoint))
    if (const auto at = viewport_->pointAt(viewport_->mapFromGlobal(QCursor::pos())))
      active_->setInputForTest(QStringLiteral("at"),
                               QStringLiteral("%1,%2,%3").arg(at->X(), 0, 'g', 12).arg(at->Y(), 0, 'g', 12).arg(at->Z(), 0, 'g', 12));
  if (edge.ShapeType() == TopAbs_FACE && active_->hasAxisInput() && !active_->hasEdgesInput() &&
      !active_->hasJointOriginInput() && !active_->hasFacesInput()) {
    // An axis field: a round face's axis.
    const TopoDS_Shape shape = originalShape(body);
    const TopoDS_Shape face = toOriginal(body, edge);
    const auto type = BRepAdaptor_Surface(TopoDS::Face(face)).GetType();
    if (type != GeomAbs_Cylinder && type != GeomAbs_Cone && type != GeomAbs_Torus &&
        type != GeomAbs_SurfaceOfRevolution) {
      statusBar()->showMessage(tr("Click a round face for its axis, or an edge."), 4000);
      return;
    }
    try {
      const std::string ref = kernel::completeFaceReferences(shape, kernel::faceReference(shape, face));
      active_->pickAxis(QStringLiteral("face:") + body + QLatin1Char('|') + QString::fromStdString(ref));
    } catch (const std::exception& e) {
      statusBar()->showMessage(QString::fromUtf8(e.what()), 4000);
    }
    return;
  }
  if (active_->hasJointOriginInput()) {
    // Joint: the face / edge / point clicked becomes the next joint origin.
    const TopoDS_Shape shape = viewport_->bodyShape(body);
    try {
      QString spec;
      // Ctrl held over a face: the joint snaps to the point of that face
      // nearest the click (a corner, the middle of an edge, a round edge's
      // centre) instead of the face's own centre.
      if (edge.ShapeType() == TopAbs_FACE && (QGuiApplication::keyboardModifiers() & Qt::ControlModifier)) {
        if (const auto at = viewport_->pointAt(viewport_->lastPressPos())) {
          const gp_Pnt p = doc::nearestFaceSnapPoint(edge, *at);
          active_->pickJointOrigin(body + QStringLiteral("|faceat|%1,%2,%3;").arg(p.X(), 0, 'g', 12).arg(p.Y(), 0, 'g', 12).arg(p.Z(), 0, 'g', 12) +
                                   QString::fromStdString(kernel::faceReference(shape, edge)));
          statusBar()->showMessage(tr("Joint origin snapped to a point of the face."), 3000);
          return;
        }
      }
      switch (edge.ShapeType()) {
        case TopAbs_FACE: spec = body + QStringLiteral("|face|") + QString::fromStdString(kernel::faceReference(shape, edge)); break;
        case TopAbs_EDGE: spec = body + QStringLiteral("|edge|") + QString::fromStdString(kernel::edgeReference(shape, edge)); break;
        case TopAbs_VERTEX: spec = body + QStringLiteral("|vertex|") + QString::fromStdString(kernel::vertexReference(edge)); break;
        default: return;
      }
      active_->pickJointOrigin(spec);
    } catch (const std::exception& e) {
      statusBar()->showMessage(QString::fromUtf8(e.what()), 5000);
    }
    return;
  }
  // Hole, On Face: the clicked spot (on any face) is a hole position. A
  // straight edge clicked once a hole is placed is a reference to dimension
  // the hole to; any other edge click places a hole like a face click (a
  // round edge: at its centre when that is on the body).
  const bool holeOnFace = active_->commandId() == QLatin1String(doc::kCmdHole) &&
                          active_->textInput(QStringLiteral("placement")) == QLatin1String("On Face");
  bool holeSpot = holeOnFace && edge.ShapeType() == TopAbs_FACE;
  if (holeOnFace && edge.ShapeType() == TopAbs_EDGE) {
    const bool straight = BRepAdaptor_Curve(TopoDS::Edge(edge)).GetType() == GeomAbs_Line;
    if (!straight || active_->textInput(QStringLiteral("points")).isEmpty()) holeSpot = true;
  }
  if (holeSpot) {
    auto p = viewport_->pointAt(viewport_->lastPressPos());
    if (!p) return;
    // Near the centre of a round edge of this face: exactly there.
    if (edge.ShapeType() == TopAbs_FACE)
      if (const auto c = circleCentreNear(edge, viewport_->lastPressPos())) p = *c;
    QStringList pts = active_->textInput(QStringLiteral("points")).split(QLatin1Char(';'), Qt::SkipEmptyParts);
    pts << QStringLiteral("%1,%2,%3").arg(p->X(), 0, 'g', 12).arg(p->Y(), 0, 'g', 12).arg(p->Z(), 0, 'g', 12);
    active_->pickBody(body);
    active_->setInputForTest(QStringLiteral("points"), pts.join(QLatin1Char(';')));
    return;
  }
  // Surface Trim: the first click picks the surface; every click marks the
  // piece under it to remove (pieces are told apart once it is cut).
  if (active_->commandId() == QLatin1String(doc::kCmdSurfTrim) && edge.ShapeType() == TopAbs_FACE) {
    const auto p = viewport_->pointAt(viewport_->lastPressPos());
    if (!p) return;
    QStringList pts = active_->textInput(QStringLiteral("points")).split(QLatin1Char(';'), Qt::SkipEmptyParts);
    if (active_->currentBody() != body) {
      pts.clear();
      active_->pickBody(body);
    }
    pts << QStringLiteral("%1,%2,%3").arg(p->X(), 0, 'g', 12).arg(p->Y(), 0, 'g', 12).arg(p->Z(), 0, 'g', 12);
    active_->setInputForTest(QStringLiteral("points"), pts.join(QLatin1Char(';')));
    return;
  }
  if (edge.ShapeType() == TopAbs_VERTEX) {
    if (!active_->hasVerticesInput()) return;
    const QString ref = QString::fromStdString(kernel::vertexReference(edge));
    // Move/Copy's pivot: one point, on any body (the objects stay as picked).
    if (active_->verticesId() == "pivot") {
      active_->setVertices(active_->currentVertices() == ref ? QString() : ref);
      return;
    }
    QStringList refs = active_->currentVertices().split(QLatin1Char(';'), Qt::SkipEmptyParts);
    if (!active_->currentBody().isEmpty() && active_->currentBody() != body) refs.clear();
    active_->pickBody(body);
    if (refs.contains(ref)) {
      if (viewport_->boxPicking()) return;   // a box adds, never removes
      refs.removeAll(ref);
    }
    else refs << ref;
    active_->setVertices(refs.join(QLatin1Char(';')));
    return;
  }
  const bool isFace = edge.ShapeType() == TopAbs_FACE;
  if (isFace ? !active_->hasFacesInput() : !(edge.ShapeType() == TopAbs_EDGE && active_->hasEdgesInput())) return;
  const TopoDS_Shape shape = originalShape(body);
  if (shape.IsNull()) return;
  const TopoDS_Shape picked = toOriginal(body, edge);
  auto current = [&] { return isFace ? active_->currentFaces() : active_->currentEdges(); };
  auto store = [&](const QString& v) {
    if (isFace) active_->setFaces(v);
    else active_->setEdges(v);
  };
  // Picks from another body start a new selection.
  QStringList refs = current().split(QLatin1Char(';'), Qt::SkipEmptyParts);
  if (!active_->currentBody().isEmpty() && active_->currentBody() != body) {
    refs.clear();
    pickedEdges_.clear();
  }
  active_->pickBody(body);
  // Fillet and Chamfer take the whole tangent chain of an edge (the kernel
  // rounds all of it anyway), as with the familiar Tangent Chain option.
  std::vector<TopoDS_Shape> group{picked};
  if (!isFace && (active_->commandId() == QLatin1String(doc::kCmdFillet) ||
                  active_->commandId() == QLatin1String(doc::kCmdChamfer)))
    group = kernel::tangentChain(shape, picked);
  auto inGroup = [&](const TopoDS_Shape& s) {
    return std::any_of(group.begin(), group.end(), [&](const TopoDS_Shape& g) { return g.IsSame(s); });
  };
  // Clicking a picked edge again removes it, with its chain (the picks
  // resolved on the original body are compared with the clicked one).
  std::vector<bool> resolvedInGroup(refs.size(), false);
  bool hit = false;
  for (int i = 0; i < static_cast<int>(refs.size()); ++i) {
    try {
      const auto r = isFace ? kernel::resolveFaces(shape, refs[i].toStdString())
                            : kernel::resolveEdges(shape, refs[i].toStdString());
      if (!r.empty() && inGroup(r.front())) {
        resolvedInGroup[i] = true;
        hit = hit || r.front().IsSame(picked);
      }
    } catch (const std::exception&) {
    }
  }
  if (hit) {
    if (viewport_->boxPicking()) return;   // a box adds, never removes
    QStringList kept;
    for (int i = 0; i < static_cast<int>(refs.size()); ++i)
      if (!resolvedInGroup[i]) kept << refs[i];
    store(kept.join(QLatin1Char(';')));
    syncPickedShapes();
    updateDragArrow();
    return;
  }
  try {
    // Every edge of the group not picked yet.
    const int before = static_cast<int>(refs.size());
    for (const TopoDS_Shape& g : group) {
      bool already = false;
      for (int i = 0; i < before && !already; ++i)
        if (resolvedInGroup[i]) {
          const auto r = kernel::resolveEdges(shape, refs[i].toStdString());
          already = !r.empty() && r.front().IsSame(g);
        }
      if (!already)
        refs << QString::fromStdString(isFace ? kernel::faceReference(shape, g) : kernel::edgeReference(shape, g));
    }
  } catch (const std::exception& e) {
    statusBar()->showMessage(QString::fromUtf8(e.what()), 5000);
    return;
  }
  // Extruding a body face adds to that body by default.
  if (isFace && active_->commandId() == QLatin1String(doc::kCmdExtrude) &&
      active_->textInput(QStringLiteral("operation")) == QLatin1String("New Body"))
    active_->setInputForTest(QStringLiteral("operation"), QStringLiteral("Join"));
  store(refs.join(QLatin1Char(';')));
  syncPickedShapes();
  updateDragArrow();
}

void MainWindow::onProfileClicked(const QString& sketchName, int index) {
  if (!active_ && !editor_) {
    // No command: the profile is selected for the next one (Shift / Ctrl add).
    const auto rec = session_.document().sketch(sketchName.toStdString());
    if (!rec) return;
    try {
      const gp_Ax3 frame = session_.document().planeFrame(rec->plane, rec->offset);
      const auto profiles = cachedProfiles(sketch::Sketch::fromJson(rec->data), frame);
      if (index < 0 || index >= static_cast<int>(profiles.size())) return;
      const QString item = QStringLiteral("%1,%2").arg(profiles[index].x, 0, 'g', 12).arg(profiles[index].y, 0, 'g', 12);
      const bool add = viewport_->boxPicking() ||
                       (QGuiApplication::keyboardModifiers() & (Qt::ShiftModifier | Qt::ControlModifier));
      if (!add || preSketch_ != sketchName) {
        const bool same = preSketch_ == sketchName && preProfiles_ == QStringList{item};
        preProfiles_.clear();
        viewport_->clearSelection();
        if (same && !viewport_->boxPicking()) {   // clicking the one picked profile again deselects it
          preSketch_.clear();
          updateProfilePicking();
          return;
        }
      }
      preSketch_ = sketchName;
      if (preProfiles_.contains(item)) {
        if (!viewport_->boxPicking()) preProfiles_.removeAll(item);
      } else {
        preProfiles_ << item;
      }
      statusBar()->showMessage(tr("%n profile(s) selected.", nullptr, static_cast<int>(preProfiles_.size())), 3000);
    } catch (const std::exception&) {
      return;
    }
    updateProfilePicking();
    return;
  }
  if (!active_ || !active_->hasProfilesInput()) return;
  const auto rec = session_.document().sketch(sketchName.toStdString());
  if (!rec) return;
  try {
    const gp_Ax3 frame = session_.document().planeFrame(rec->plane, rec->offset);
    const auto profiles = cachedProfiles(sketch::Sketch::fromJson(rec->data), frame);
    if (index < 0 || index >= static_cast<int>(profiles.size())) return;
    // Current picks on this sketch (picks on another sketch are replaced).
    std::vector<int> picked;
    QString current = active_->currentSketch();
    if (current.isEmpty()) {
      const auto all = session_.document().sketches();
      if (!all.empty()) current = qs(all.back().name);
    }
    if (current == sketchName)
      for (const QString& item : active_->currentProfiles().split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
        const auto xy = item.split(QLatin1Char(','));
        if (xy.size() != 2) continue;
        const int i = sketch::profileAt(profiles, frame, xy[0].toDouble(), xy[1].toDouble());
        if (i >= 0 && std::find(picked.begin(), picked.end(), i) == picked.end()) picked.push_back(i);
      }
    if (auto it = std::find(picked.begin(), picked.end(), index); it != picked.end()) {
      if (!viewport_->boxPicking()) picked.erase(it);
    } else {
      picked.push_back(index);
    }
    QStringList items;
    for (int i : picked)
      items << QStringLiteral("%1,%2").arg(profiles[i].x, 0, 'g', 12).arg(profiles[i].y, 0, 'g', 12);
    active_->setProfiles(sketchName, items.join(QLatin1Char(';')));
  } catch (const std::exception&) {
  }
  updateProfilePicking();
}

bool MainWindow::pickAxisLine(const QPointF& widgetPos) {
  if (!active_ || editor_ || !active_->findChild<QWidget*>(QStringLiteral("axisLine"))) return false;
  if (active_->textInput(QStringLiteral("axis")) != QLatin1String("Sketch line")) return false;
  QString name = active_->currentSketch();
  if (name.isEmpty()) {
    const auto all = session_.document().sketches();
    if (!all.empty()) name = qs(all.back().name);
  }
  const auto rec = session_.document().sketch(name.toStdString());
  if (!rec) return false;
  try {
    const gp_Ax3 frame = session_.document().planeFrame(rec->plane, rec->offset);
    const sketch::Sketch sk = sketch::Sketch::fromJson(rec->data);
    int n = 0, best = 0;
    double bestGap = 7;   // pixels
    for (const auto& e : sk.entities) {
      if (e.type != sketch::EntityType::Line) continue;
      ++n;
      const QPointF a = viewport_->toWidget(sketch::toWorld(frame, sk.points[e.a].x, sk.points[e.a].y));
      const QPointF b = viewport_->toWidget(sketch::toWorld(frame, sk.points[e.b].x, sk.points[e.b].y));
      const QPointF d = b - a, w = widgetPos - a;
      const double len2 = d.x() * d.x() + d.y() * d.y();
      if (len2 < 1e-9) continue;
      const double t = std::clamp((w.x() * d.x() + w.y() * d.y()) / len2, 0.0, 1.0);
      const double gap = std::hypot(w.x() - t * d.x(), w.y() - t * d.y());
      if (gap < bestGap) {
        bestGap = gap;
        best = n;
      }
    }
    if (best == 0) return false;
    active_->setInputForTest(QStringLiteral("axisLine"), QString::number(best));
    statusBar()->showMessage(tr("Axis: line %1 of %2.").arg(best).arg(name), 3000);
    return true;
  } catch (const std::exception&) {
    return false;
  }
}

void MainWindow::updateSketchTriad() {
  const int p = editor_ ? editor_->selectedPoint3D() : -1;
  if (p < 0) {
    if (sketchTriadPoint_ >= 0) viewport_->clearTriad();
    sketchTriadPoint_ = -1;
    return;
  }
  if (sketchTriadMoving_) return;
  const gp_Pnt at = editor_->pointInSpace(p);
  if (p == sketchTriadPoint_ && viewport_->triadShown()) {
    const gp_Pnt expected(sketchTriadStart_.X() + sketchTriadValues_[0], sketchTriadStart_.Y() + sketchTriadValues_[1],
                          sketchTriadStart_.Z() + sketchTriadValues_[2]);
    if (expected.Distance(at) < 1e-9) return;   // where the triad left it
  }
  sketchTriadPoint_ = p;
  sketchTriadStart_ = at;
  sketchTriadValues_ = {};
  QStringList texts;
  for (int i = 0; i < 6; ++i) texts << (i < 3 ? QStringLiteral("0 mm") : QStringLiteral("0 deg"));
  viewport_->setTriad(at, sketchTriadValues_, texts);
}

void MainWindow::sketchTriadDrag(const QVector<double>& values) {
  if (!editor_ || sketchTriadPoint_ < 0 || editor_->selectedPoint3D() != sketchTriadPoint_) return;
  for (int i = 0; i < 3 && i < values.size(); ++i) sketchTriadValues_[i] = values[i];
  const gp_Pnt to(sketchTriadStart_.X() + sketchTriadValues_[0], sketchTriadStart_.Y() + sketchTriadValues_[1],
                  sketchTriadStart_.Z() + sketchTriadValues_[2]);
  const qint64 now = QDateTime::currentMSecsSinceEpoch();
  sketchTriadMoving_ = true;
  editor_->movePointTo(sketchTriadPoint_, to, now - sketchTriadLast_ > 500);
  sketchTriadLast_ = now;
  QStringList texts;
  for (int i = 0; i < 6; ++i)
    texts << (i < 3 ? QStringLiteral("%1 mm").arg(sketchTriadValues_[i] * 10, 0, 'g', 6) : QStringLiteral("0 deg"));
  viewport_->setTriad(to, sketchTriadValues_, texts);
  sketchTriadMoving_ = false;
}

} // namespace tsr::app
