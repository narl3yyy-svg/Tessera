#include "ProfileCache.h"
#include "MainWindow.h"

#include <nlohmann/json.hpp>
#include <QPushButton>
#include <QCoreApplication>
#include <QDateTime>
#include <QJsonObject>
#include <QJsonDocument>
#include <QDir>
#include <set>
#include "DrawingWindow.h"
#include <QInputDialog>
#include <QKeyEvent>
#include "tsr/sketch/Sketch.h"
#include <cstring>
#include "CommandDialog.h"
#include "MarkingMenu.h"
#include "ParametersDialog.h"
#include "SketchPalette.h"

#include <QScrollArea>
#include <QScrollBar>
#include <QWheelEvent>
#include "Icons.h"
#include "Theme.h"
#include "SketchEditor.h"
#include "TimelineBar.h"
#include "Viewport.h"

#include "tsr/doc/DocCommands.h"

#include "tsr/kernel/Kernel.h"

#include <QActionGroup>
#include <QCursor>
#include <QHeaderView>
#include <QRadioButton>
#include <QSettings>
#include <QClipboard>
#include <QFormLayout>
#include <QDialogButtonBox>
#include "tsr/kernel/Io.h"
#include <QMimeData>
#include <QFileSystemWatcher>
#include <QProcess>
#include <BRep_Builder.hxx>
#include <TopoDS_Compound.hxx>
#include <TopExp_Explorer.hxx>
#include <QApplication>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QFrame>
#include <QCloseEvent>
#include <QComboBox>
#include <QCompleter>
#include <QDockWidget>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QShortcut>
#include <QStatusBar>
#include <QTabWidget>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <map>
#include <vector>

namespace tsr::app {

namespace {
const QString kFilter = QStringLiteral("Tessera designs (*.tsr)");
constexpr int kFeatureIdRole = Qt::UserRole + 1;
constexpr int kBodyRole = Qt::UserRole + 2;
constexpr int kSketchRole = Qt::UserRole + 3;
constexpr int kUnitsRole = Qt::UserRole + 4;
constexpr int kAnalysisRole = Qt::UserRole + 5;
constexpr int kParametersRole = Qt::UserRole + 6;
constexpr int kPlaneRole = Qt::UserRole + 7;
constexpr int kOriginRole = Qt::UserRole + 8;   // an origin plane: its spec ("XY")
constexpr int kSketchLockedRole = Qt::UserRole + 9;   // a fully defined sketch
constexpr int kViewRole = Qt::UserRole + 11;          // a named view: its name ("TOP" ... or the design's)
constexpr int kViewsFolderRole = Qt::UserRole + 12;   // the Named Views folder
constexpr int kComponentsFolderRole = Qt::UserRole + 40;   // the Components folder
constexpr int kComponentRole = Qt::UserRole + 15;     // a component in the Browser: its name
constexpr int kCanvasRole = Qt::UserRole + 16;        // a canvas in the Browser: its name
constexpr int kSelectionSetRole = Qt::UserRole + 17;  // a selection set in the Browser: its name
constexpr int kDrawingRole = Qt::UserRole + 18;
constexpr int kOriginAxisRole = Qt::UserRole + 19;    // an origin axis in the Browser: "X", "Y" or "Z"       // a drawing in the Browser: its name

QString qs(const std::string& s) { return QString::fromStdString(s); }

QString commandIcon(const doc::Session& s, const std::string& commandId) {
  const Command* c = s.commands().find(commandId);
  return c ? qs(c->def().icon) : QStringLiteral("?");
}

QToolButton* flatButton(const QString& iconName, const QString& tip) {
  auto* b = new QToolButton;
  if (!iconName.isEmpty()) setIcon(b, iconName);
  b->setToolTip(tip);
  b->setAutoRaise(true);
  b->setIconSize(QSize(22, 22));
  return b;
}
} // namespace

MainWindow::MainWindow(doc::Session& session, api::PythonHost& python, QWidget* parent)
    : QMainWindow(parent), session_(session), python_(python) {
  setObjectName(QStringLiteral("MainWindow"));
  resize(1440, 900);
  setDockOptions(QMainWindow::AnimatedDocks | QMainWindow::AllowNestedDocks);

  buildUiCommands();
  buildAppBar();
  addToolBarBreak();
  buildRibbon();

  // Browser.
  browser_ = new QTreeWidget;
  browser_->setObjectName(QStringLiteral("browser"));
  browser_->setHeaderHidden(true);
  // Shift-click takes a range, Ctrl-click adds one, as in the familiar Browser.
  browser_->setSelectionMode(QAbstractItemView::ExtendedSelection);
  // A narrow second column: the radio button that activates a component.
  browser_->setColumnCount(2);
  browser_->header()->setStretchLastSection(false);
  browser_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
  browser_->header()->setSectionResizeMode(1, QHeaderView::Fixed);
  browser_->header()->resizeSection(1, 24);
  browser_->setAccessibleName(tr("Browser"));
  // Renaming in place, as in the familiar Browser: click a selected name again, or F2.
  browser_->setEditTriggers(QAbstractItemView::SelectedClicked | QAbstractItemView::EditKeyPressed);
  connect(browser_, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem* item, int) {
    if (const QString canvas = item->data(0, kCanvasRole).toString(); !canvas.isEmpty()) {
      const bool on = item->checkState(0) == Qt::Checked;
      if (on == !hiddenCanvases_.contains(canvas)) return;
      if (on) hiddenCanvases_.remove(canvas);
      else hiddenCanvases_.insert(canvas);
      QTimer::singleShot(0, this, [this] { refresh(); });
      return;
    }
    {
      const QString text = item->text(0).trimmed();
      if (const QString view = item->data(0, kViewRole).toString(); !view.isEmpty()) {
        if (view != text)
          QTimer::singleShot(0, this, [this, view, text] {
            const std::string err = session_.renameNamedView(view.toStdString(), text.toStdString());
            if (!err.empty()) statusBar()->showMessage(qs(err), 5000);
            refresh();
          });
        return;
      }
      const QString body = item->data(0, kBodyRole).toString();
      const QString sketch = item->data(0, kSketchRole).toString();
      // Renamed: done after this signal returns, because the rename refreshes
      // the Browser, which deletes the item being edited.
      const auto b = body.isEmpty() ? std::nullopt : session_.document().body(body.toStdString());
      const bool renameBody = b && qs(b->display) != text;
      const bool renameSketch = body.isEmpty() && !sketch.isEmpty() && sketch != text;
      if (renameBody || renameSketch) {
        QTimer::singleShot(0, this, [this, body, sketch, text, renameBody] {
          const std::string err = renameBody ? session_.renameBody(body.toStdString(), text.toStdString())
                                             : session_.renameSketch(sketch.toStdString(), text.toStdString());
          if (!err.empty()) statusBar()->showMessage(qs(err), 5000);
          refresh();
        });
        return;
      }
    }
    const QString body = item->data(0, kBodyRole).toString();
    if (!body.isEmpty()) viewport_->setBodyVisible(body, item->checkState(0) == Qt::Checked);
    const QString sketch = item->data(0, kSketchRole).toString();
    if (!sketch.isEmpty()) {
      sketchVisibility_[sketch.toStdString()] = item->checkState(0) == Qt::Checked;
      QTimer::singleShot(0, this, [this] { refresh(); });
    }
    if (item->data(0, kAnalysisRole).toBool()) {
      section_.visible = item->checkState(0) == Qt::Checked;
      keepSection();
      QTimer::singleShot(0, this, [this] { applySection(); });
    }
    const QString plane = item->data(0, kPlaneRole).toString();
    if (!plane.isEmpty()) {
      constructionVisibility_[plane.toStdString()] = item->checkState(0) == Qt::Checked;
      QTimer::singleShot(0, this, [this] { refresh(); });
    }
  });
  connect(browser_, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem* item, int) {
    // A selection set: its items selected again.
    if (const QString set = item->data(0, kSelectionSetRole).toString(); !set.isEmpty()) {
      const int n = selectSelectionSet(set);
      statusBar()->showMessage(tr("%n item(s) of %1 selected.", nullptr, n).arg(set), 3000);
      return;
    }
    if (item->data(0, kUnitsRole).toBool())
      QTimer::singleShot(0, this, [this, item] { chooseUnits(QCursor::pos()); });
    // Origin and construction geometry clicked while a command asks for an
    // axis, a plane or a point: it fills that field, as a click in the canvas.
    // (A pick may rebuild the Browser, and the item with it: everything is
    // read from the item first, and nothing after the pick.)
    if (active_ && !editor_) {
      const auto& d = session_.document();
      const QString con = item->data(0, kPlaneRole).toString();
      const QString ax = item->data(0, kOriginAxisRole).toString();
      const QString pl = item->data(0, kOriginRole).toString();
      if (!ax.isEmpty() && active_->hasAxisInput()) {
        active_->pickAxis(ax);
      } else if (!pl.isEmpty() && active_->planeInputShown()) {
        active_->pickPlane(pl, pl);
      } else if (!con.isEmpty()) {
        if (d.axis(con.toStdString()) && active_->hasAxisInput()) active_->pickAxis(con);
        else if (d.plane(con.toStdString()) && active_->planeInputShown()) active_->pickPlane(con, con);
        else if (d.point(con.toStdString()) && active_->hasVerticesInput()) active_->pickPoint(con);
      }
      return;
    }
    // A body: selected in the canvas too, as in the familiar Browser.
    if (const QString body = item->data(0, kBodyRole).toString(); !body.isEmpty() && !active_ && !editor_) {
      // Every body selected in the Browser (a Shift-click range, Ctrl-clicks).
      QStringList bodies{body};
      for (QTreeWidgetItem* s : browser_->selectedItems())
        if (const QString b = s->data(0, kBodyRole).toString(); !b.isEmpty() && !bodies.contains(b)) bodies << b;
      viewport_->selectBodies(bodies);
      if (bodies.size() > 1) statusBar()->showMessage(tr("%n body(ies) selected.", nullptr, static_cast<int>(bodies.size())), 3000);
    }
  });
  connect(browser_, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item, int) {
    // A component: activated (the design's name: back to the design), as in the familiar Browser.
    if (const QString comp = item->data(0, kComponentRole).toString(); !comp.isEmpty() || !item->parent()) {
      if (!active_ && !editor_)
        if (auto err = session_.activateComponent(comp.toStdString()); !err.empty()) statusBar()->showMessage(qs(err), 5000);
      return;
    }
    if (item->data(0, kAnalysisRole).toBool()) {
      QTimer::singleShot(0, this, [this] { openSection(); });
      return;
    }
    if (item->data(0, kParametersRole).toBool()) {
      QTimer::singleShot(0, this, [this] { showParameters(); });
      return;
    }
    if (const QString drawing = item->data(0, kDrawingRole).toString(); !drawing.isEmpty()) {
      QTimer::singleShot(0, this, [this, drawing] {
        // Already open: brought to the front.
        for (auto* w : findChildren<DrawingWindow*>())
          if (w->drawingName() == drawing) {
            w->raise();
            w->activateWindow();
            return;
          }
        openDrawing(drawing);
      });
      return;
    }
    if (const QString view = item->data(0, kViewRole).toString(); !view.isEmpty()) {
      goToNamedView(view);
      return;
    }
    const QString sketch = item->data(0, kSketchRole).toString();
    if (sketch.isEmpty()) return;
    for (const auto& f : session_.document().features())
      if (f.commandId == doc::kCmdSketch && f.name == sketch.toStdString()) {
        editSketch(f.id);
        return;
      }
  });
  connect(browser_, &QTreeWidget::itemExpanded, this, [this](QTreeWidgetItem* it) {
    if (it->data(0, kViewsFolderRole).toBool()) namedViewsOpen_ = true;
  });
  connect(browser_, &QTreeWidget::itemCollapsed, this, [this](QTreeWidgetItem* it) {
    if (it->data(0, kViewsFolderRole).toBool()) namedViewsOpen_ = false;
  });
  browser_->setContextMenuPolicy(Qt::CustomContextMenu);
  connect(browser_, &QTreeWidget::customContextMenuRequested, this, &MainWindow::showBrowserMenu);
  auto* browserDock = new QDockWidget(tr("BROWSER"));
  browserDock->setObjectName(QStringLiteral("browserDock"));
  browserDock->setWidget(browser_);
  browserDock->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);
  addDockWidget(Qt::LeftDockWidgetArea, browserDock);

  // Timeline: drawn as the familiar one (TimelineBar.cpp). Features and the
  // history marker are dragged there; the marker rolls the design live.
  timeline_ = new TimelineBar;
  timeline_->setFixedHeight(54);
  connect(timeline_, &TimelineBar::entryDoubleClicked, this, [this](int i) {
    const TimelineBar::Entry& e = timeline_->entry(i);
    if (e.kind == TimelineBar::Entry::Group) {   // a group opens or closes
      if (!expandedGroups_.remove(e.name)) expandedGroups_.insert(e.name);
      refreshTimeline();
    } else if (e.kind == TimelineBar::Entry::Feature && !active_ && !editor_) {
      editFeature(e.featureId);
    }
  });
  connect(timeline_, &TimelineBar::menuRequested, this, &MainWindow::showTimelineMenu);
  connect(timeline_, &TimelineBar::moveRequested, this, &MainWindow::applyTimelineMove);
  connect(timeline_, &TimelineBar::hoveredFeature, this, &MainWindow::timelineHover);
  // While a pattern wants features, a click on the timeline picks one.
  connect(timeline_, &TimelineBar::entryClicked, this, [this](int i) {
    if (!active_ || !active_->wantsFeatures()) return;
    if (const auto f = session_.document().feature(timeline_->entry(i).featureId)) {
      active_->toggleFeature(qs(f->name));
      updateDragArrow();
    }
  });
  connect(timeline_, &TimelineBar::markerDragStarted, this, [this] {
    setTimelinePlaying(false);
    if (active_ || editor_) return;
    if (auto err = session_.beginHistoryScrub(); !err.empty()) statusBar()->showMessage(qs(err), 4000);
  });
  connect(timeline_, &TimelineBar::markerDragMoved, this, [this](int marker) {
    if (!session_.historyScrubbing()) return;
    if (auto err = session_.scrubHistory(marker); !err.empty()) statusBar()->showMessage(qs(err), 4000);
  });
  connect(timeline_, &TimelineBar::markerDragEnded, this, [this](bool keep) {
    if (session_.historyScrubbing()) session_.endHistoryScrub(keep);
  });
  // Playback, as the familiar timeline: to the start, a step back, play, a
  // step forward, to the end (they move the history marker).
  playTimer_ = new QTimer(this);
  playTimer_->setInterval(450);
  connect(playTimer_, &QTimer::timeout, this, [this] {
    const int total = static_cast<int>(session_.document().features().size());
    const int now = session_.document().historyMarker();
    if (now >= total || !session_.historyScrubbing()) {
      setTimelinePlaying(false);
      return;
    }
    if (auto err = session_.scrubHistory(now + 1); !err.empty()) {
      statusBar()->showMessage(qs(err), 4000);
      setTimelinePlaying(false);
    }
  });
  auto* timelineBox = new QWidget;
  auto* timelineRow = new QHBoxLayout(timelineBox);
  timelineRow->setContentsMargins(0, 0, 0, 0);
  timelineRow->setSpacing(1);
  const std::pair<const char*, const char*> steps[] = {{"timeline.start", "\u23EE"},
                                                       {"timeline.back", "\u23F4"},
                                                       {"timeline.play", "\u25B6"},
                                                       {"timeline.forward", "\u23F5"},
                                                       {"timeline.end", "\u23ED"}};
  const char* tips[] = {QT_TR_NOOP("Go to the start"), QT_TR_NOOP("Step back"), QT_TR_NOOP("Play"),
                        QT_TR_NOOP("Step forward"), QT_TR_NOOP("Go to the end")};
  for (int i = 0; i < 5; ++i) {
    auto* b = new QToolButton;
    b->setObjectName(QString::fromLatin1(steps[i].first));
    b->setText(QString::fromUtf8(steps[i].second));
    b->setToolTip(tr(tips[i]));
    b->setAutoRaise(true);
    b->setFixedSize(24, 40);
    if (i == 2) {
      playButton_ = b;
      b->setCheckable(true);
      connect(b, &QToolButton::toggled, this, [this](bool on) { setTimelinePlaying(on); });
      timelineRow->addWidget(b);
      continue;
    }
    const int step = i < 2 ? i : i - 1;   // 0 start, 1 back, 2 forward, 3 end
    connect(b, &QToolButton::clicked, this, [this, step] {
      setTimelinePlaying(false);
      if (editor_ || active_) return;
      const int total = static_cast<int>(session_.document().features().size());
      const int now = session_.document().historyMarker();
      const int to = step == 0 ? 0 : step == 1 ? std::max(0, now - 1) : step == 2 ? std::min(total, now + 1) : total;
      if (to == now) return;
      if (auto err = session_.rollHistory(to); !err.empty()) statusBar()->showMessage(qs(err), 5000);
    });
    timelineRow->addWidget(b);
  }
  timelineRow->addWidget(timeline_, 1);
  auto* timelineDock = new QDockWidget(tr("TIMELINE"));
  timelineDock->setObjectName(QStringLiteral("timelineDock"));
  timelineDock->setWidget(timelineBox);
  timelineDock->setFeatures(QDockWidget::DockWidgetMovable);
  addDockWidget(Qt::BottomDockWidgetArea, timelineDock);

  // Canvas.
  viewport_ = new Viewport;
  setCentralWidget(viewport_);
  connect(viewport_, &Viewport::contextMenuRequested, this, &MainWindow::showContextMenu);
  connect(viewport_, &Viewport::profileClicked, this, &MainWindow::onProfileClicked);
  viewport_->setClickFilter([this](const QPointF& pos) { return pickAxisLine(pos); });
  connect(viewport_, &Viewport::dragArrowMoved, this, &MainWindow::onDragArrow);
  connect(viewport_, &Viewport::dragArrowTyped, this, [this](const QString& text) {
    if (sectionPanel_ && !sectionPicking_) {
      try {
        emit sectionArrowMoved(session_.document().evaluate(text.toStdString(), Unit::Millimeter));
      } catch (const std::exception& e) {
        statusBar()->showMessage(QString::fromUtf8(e.what()), 4000);
      }
    } else if (active_ && !arrowInput_.isEmpty()) {
      active_->setInputForTest(arrowInput_, text);
    }
    viewport_->setFocus();
  });
  // Typing in a canvas value box applies each complete value at once, as in
  // the familiar tool (OK without Enter keeps it); half-typed expressions
  // wait. The box keeps the focus.
  connect(viewport_, &Viewport::arrowValueEdited, this, [this](const QString& text, int which) {
    const QString& id = which == 0 ? arrowInput_ : arrowInput2_;
    if (!active_ || id.isEmpty() || text.isEmpty()) return;
    try {
      (void)session_.document().evaluate(text.toStdString(), Unit::Millimeter);
    } catch (const std::exception&) {
      return;
    }
    active_->setInputForTest(id, text);
  });
  // Construction axes and points clicked while a command takes them.
  connect(viewport_, &Viewport::constructionPicked, this, [this](const QString& spec) {
    if (!active_) return;
    if (spec.startsWith(QLatin1String("axis:")) && active_->hasAxisInput()) active_->pickAxis(spec.mid(5));
    else if (spec.startsWith(QLatin1String("point:")) && active_->hasVerticesInput()) active_->pickPoint(spec.mid(6));
    else if (spec.startsWith(QLatin1String("jointOrigin:")) && active_->hasJointOriginInput() &&
             active_->commandId() != QLatin1String(doc::kCmdJointOrigin))
      active_->pickJointOrigin(spec.mid(12));
  });
  // Move/Copy's triad: a drag sets the values it changed; typing in its box
  // sets the value of the handle used last.
  connect(viewport_, &Viewport::triadDragged, this, [this](int, const QVector<double>& v) {
    if (editor_ && sketchTriadPoint_ >= 0) return sketchTriadDrag(v);
    if (formOpen() && formSelected_ >= 0) return formTriadDrag(v);
    if (!active_ || active_->commandId() != QLatin1String(doc::kCmdMove)) return;
    for (int i = 0; i < 6 && i < v.size(); ++i) {
      const QString id = QString::fromLatin1(kMoveInputs[i]);
      if (std::abs(active_->realInput(id).value_or(0.0) - v[i]) > 1e-12) active_->setRealInput(id, v[i]);
    }
  });
  connect(viewport_, &Viewport::triadTyped, this, [this](int handle, const QString& text) {
    if (editor_ && sketchTriadPoint_ >= 0) {   // 3D Sketch: a typed move along X, Y or Z
      if (handle < 0 || handle > 2) return;
      try {
        QVector<double> v(sketchTriadValues_.begin(), sketchTriadValues_.end());
        v[handle] = session_.document().evaluate(text.toStdString(), Unit::Millimeter);
        sketchTriadLast_ = 0;
        sketchTriadDrag(v);
      } catch (const std::exception&) {
      }
      return;
    }
    if (!active_ || handle < 0 || handle > 5 || text.isEmpty()) return;
    try {
      (void)session_.document().evaluate(text.toStdString(), Unit::Millimeter);
    } catch (const std::exception&) {
      return;
    }
    active_->setInputForTest(QString::fromLatin1(kMoveInputs[handle]), text);
  });
  // The second arrow (Two Sides extrude) drives its own input.
  connect(viewport_, &Viewport::secondArrowMoved, this, [this](double value) {
    if (sectionPanel_ && !sectionPicking_) {
      emit sectionRingMoved(value);
      return;
    }
    if (!active_ || arrowInput2_.isEmpty()) return;
    if (arrowInput2_ == QLatin1String("offset")) {   // thread offset: from the face's end
      active_->setRealInput(arrowInput2_, std::max(value, 0.0));
      return;
    }
    if (std::abs(value) < 1e-9) return;
    if (active_->commandId() == QLatin1String(doc::kCmdLoft)) value = std::max(value, 0.0);   // a takeoff is never negative
    active_->setRealInput(arrowInput2_, value);
  });
  connect(viewport_, &Viewport::secondArrowTyped, this, [this](const QString& text) {
    if (active_ && !arrowInput2_.isEmpty()) active_->setInputForTest(arrowInput2_, text);
    viewport_->setFocus();
  });
  connect(viewport_, &Viewport::subShapeClicked, this, [this](const QString& body, const TopoDS_Shape& shape) {
    if (appearancePanel_ && appearanceFaces_ && shape.ShapeType() == TopAbs_FACE) {
      paintFace(body, shape);
      viewport_->clearSelection();
      return;
    }
    if (measure_) {
      measurePick(shape);
    } else if (combPicking_ && shape.ShapeType() == TopAbs_EDGE) {
      // Curvature Comb: clicking an edge adds it (or removes it again).
      auto it = std::find_if(combEdges_.begin(), combEdges_.end(), [&](const TopoDS_Shape& e) { return e.IsSame(shape); });
      if (it != combEdges_.end()) combEdges_.erase(it);
      else combEdges_.push_back(shape);
      emit combEdgesChanged();
    } else {
      onEdgeClicked(body, shape);
    }
  });
  connect(viewport_, &Viewport::planePicked, this, [this](const QString& spec, const QString& label) {
    if (sectionPanel_ && sectionPicking_) {
      emit sectionPlanePicked(spec, label);
      return;
    }
    if (active_ && active_->planeInputShown()) {
      active_->pickPlane(spec, label);
      return;
    }
    if (active_ && isPrimitiveCommand(active_->commandId())) {
      placePrimitiveOn(spec, viewport_->lastPressPos());
      return;
    }
    viewport_->setPlanePicking(false);
    if (startSketch(spec)) statusBar()->showMessage(tr("Sketching on %1.").arg(label), 4000);
  });
  connect(viewport_, &Viewport::statusMessage, this, [this](const QString& m) { statusBar()->showMessage(m, 5000); });
  // A primitive being made: a click on empty canvas places it on the ground.
  connect(viewport_, &Viewport::groundClicked, this, [this](const gp_Pnt& at) {
    if (!active_) return;
    const QString cid = active_->commandId();
    if (cid == QLatin1String(doc::kCmdBox) || cid == QLatin1String(doc::kCmdCylinder) || cid == QLatin1String(doc::kCmdSphere) ||
        cid == QLatin1String(doc::kCmdTorus) || cid == QLatin1String(doc::kCmdCone))
      placePrimitive(QString(), at);
  });
  connect(viewport_, &Viewport::bodyClicked, this, [this](const QString& name) {
    if (appearancePanel_ && !appearanceFaces_) {
      paintBody(name);
      viewport_->clearSelection();
      return;
    }
    if (measure_) {
      measurePick(viewport_->bodyShape(name));
      viewport_->clearSelection();
      return;
    }
    // A primitive: a click on a body's face places it there (X / Y / Z, its
    // direction along the face's normal) and joins it to that body.
    if (active_) {
      const QString cid = active_->commandId();
      const bool primitive = cid == QLatin1String(doc::kCmdBox) || cid == QLatin1String(doc::kCmdCylinder) ||
                             cid == QLatin1String(doc::kCmdSphere) || cid == QLatin1String(doc::kCmdTorus) ||
                             cid == QLatin1String(doc::kCmdCone);
      if (primitive) {
        if (const auto p = viewport_->pointAt(viewport_->lastPressPos())) placePrimitive(name, *p);
        viewport_->clearSelection();
        return;
      }
    }
    // Boundary Fill with Select cells on: the click picks a cell, not a tool.
    if (active_ && active_->cellPicking()) {
      if (const auto ray = viewport_->rayAt(viewport_->lastPressPos()))
        if (!active_->toggleCellOnRay(*ray, QGuiApplication::keyboardModifiers() & Qt::ShiftModifier))
          statusBar()->showMessage(tr("No cell of space there; Shift+click takes the tools' own cells too."), 4000);
      viewport_->clearSelection();
      return;
    }
    if (active_ && active_->hasBodiesInput() &&
        (!active_->hasBodyInput() || (!active_->currentBody().isEmpty() && active_->currentBody() != name))) {
      // Combine: further bodies toggle in the tool list.
      QStringList tools = active_->currentTools().split(QLatin1Char(';'), Qt::SkipEmptyParts);
      if (tools.contains(name)) tools.removeAll(name);
      else tools << name;
      active_->setTools(tools.join(QLatin1Char(';')));
      viewport_->clearSelection();
      return;
    }
    if (active_ && active_->pickBody(name)) viewport_->clearSelection();
  });
  connect(viewport_, &Viewport::selectionChanged, this, [this] {
    // A click elsewhere (without Shift / Ctrl) drops the profiles picked before.
    if (!active_ && !editor_ && !preProfiles_.isEmpty() &&
        !(QGuiApplication::keyboardModifiers() & (Qt::ShiftModifier | Qt::ControlModifier))) {
      preSketch_.clear();
      preProfiles_.clear();
      updateProfilePicking();
    }
    QStringList sel = viewport_->selectedBodies();
    sel.removeDuplicates();
    // Selection Filters > Components: a body brings the rest of its component.
    if (componentPriority_ && !active_ && !editor_ && !sel.isEmpty() && viewport_->selectionFilter().empty()) {
      QStringList all = sel;
      for (const QString& b : sel)
        if (const auto c = session_.document().componentOfBody(b.toStdString()))
          if (const auto comp = session_.document().component(*c))
            for (const auto& o : comp->bodies)
              if (!all.contains(qs(o))) all << qs(o);
      if (all.size() != sel.size()) {
        viewport_->selectBodies(all);   // comes back here with the whole component
        return;
      }
    }
    updateSelectionReadout();
    if (sel.isEmpty()) {
      statusBar()->clearMessage();
      return;
    }
    // Faces / edges picked: say how many, and on which bodies.
    int faces = 0, edges = 0, vertices = 0;
    for (const auto& [body, shape] : viewport_->selectedSubShapes()) {
      if (shape.ShapeType() == TopAbs_FACE) ++faces;
      else if (shape.ShapeType() == TopAbs_EDGE) ++edges;
      else ++vertices;
    }
    QStringList what;
    if (faces) what << tr("%n face(s)", nullptr, faces);
    if (edges) what << tr("%n edge(s)", nullptr, edges);
    if (vertices) what << tr("%n vertex(es)", nullptr, vertices);
    const QString bodies = sel.join(QStringLiteral(", "));
    statusBar()->showMessage(what.isEmpty() ? tr("Selected: %1").arg(bodies)
                                            : tr("Selected: %1 (%2)").arg(what.join(QStringLiteral(", ")), bodies));
  });
  if (!viewport_->unavailableReason().isEmpty()) statusBar()->showMessage(viewport_->unavailableReason());
  buildNavBar();
  buildShortcuts();

  // What is selected, measured (as the familiar status bar shows it).
  readoutLabel_ = new QLabel;
  readoutLabel_->setObjectName(QStringLiteral("selectionReadout"));
  readoutLabel_->setContentsMargins(8, 0, 8, 0);
  statusBar()->addPermanentWidget(readoutLabel_);
  unitsLabel_ = new QLabel;
  unitsLabel_->setContentsMargins(8, 0, 8, 0);
  statusBar()->addPermanentWidget(unitsLabel_);
  applyPreferences();

  connect(&Theme::instance(), &Theme::changed, this, [this] {
    retintIcons(this);
    styleNavBar();
    refresh();
  });
  listener_ = session_.addListener([this] {
    refresh();
    watchInsertedFiles();
  });
  // Inserted designs follow their files: a change on disk is read again
  // (after a moment, so a file still being written is read once, complete).
  insertWatcher_ = new QFileSystemWatcher(this);
  connect(insertWatcher_, &QFileSystemWatcher::fileChanged, this, [this](const QString& path) {
    QTimer::singleShot(400, this, [this, path] { insertFileChanged(path); });
  });
  refresh();
  watchInsertedFiles();
}

MainWindow::~MainWindow() {
  session_.removeListener(listener_);
  // Panels and tools are children of the canvas; take them down before the
  // window's own members go, without their callbacks into this window.
  for (QObject* o : {static_cast<QObject*>(active_.data()), static_cast<QObject*>(measure_.data())})
    if (o) {
      disconnect(o, nullptr, this, nullptr);
      delete o;
    }
}

// ---------------------------------------------------------------------------
void MainWindow::buildAppBar() {
  menuBar()->hide(); // all of it lives in the application bar's File menu
  auto* bar = new QToolBar(tr("Application bar"));
  bar->setObjectName(QStringLiteral("appBar"));
  bar->setMovable(false);
  bar->setIconSize(QSize(20, 20));
  addToolBar(Qt::TopToolBarArea, bar);

  auto* fileMenu = new QMenu(this);
  fileMenu->addAction(QIcon::fromTheme(QStringLiteral("document-new")), tr("&New Design"), QKeySequence::New, this,
                      [this] {
                        if (!maybeSave()) return;
                        removeRecovery();
                        session_.newDocument();
                        const QString u = QSettings().value(QStringLiteral("doc/defaultUnits"), QStringLiteral("mm")).toString();
                        if (u != QLatin1String("mm")) (void)session_.run(doc::kCmdUnits, {{"unit", u.toStdString()}});
                      });
  fileMenu->addAction(QIcon::fromTheme(QStringLiteral("document-open")), tr("&Open…"), QKeySequence::Open, this,
                      [this] { openFile(); });
  auto* recent = fileMenu->addMenu(QIcon::fromTheme(QStringLiteral("document-open-recent")), tr("Open &Recent"));
  recent->setObjectName(QStringLiteral("file.recent"));
  connect(recent, &QMenu::aboutToShow, this, [this, recent] { fillRecentMenu(recent); });
  QAction* save = fileMenu->addAction(icon(QStringLiteral("save")), tr("&Save"),
                                      QKeySequence::Save, this, [this] {
                                        if (session_.path()) saveTo(qs(session_.path()->string()));
                                        else saveAs();
                                      });
  fileMenu->addAction(QIcon::fromTheme(QStringLiteral("document-save-as")), tr("Save &As…"), QKeySequence::SaveAs,
                      this, [this] { saveAs(); });
  {
    QAction* sv = fileMenu->addAction(icon(QStringLiteral("save")), tr("Save &Version…"),
                                      QKeySequence(QStringLiteral("Ctrl+Alt+S")), this, [this] { saveVersion(); });
    sv->setObjectName(QStringLiteral("file.saveVersion"));
    QAction* vs = fileMenu->addAction(icon(QStringLiteral("history-marker")), tr("Versions…"), this, [this] { showVersions(); });
    vs->setObjectName(QStringLiteral("file.versions"));
  }
  setIcon(fileMenu->addAction(tr("Export…"), this, [this] { exportDesign(); }), QStringLiteral("export"));
  {
    // The timeline as a Python script that builds the design again.
    QAction* history = fileMenu->addAction(tr("Export History as Script…"), this, [this] {
      const QString path = QFileDialog::getSaveFileName(this, tr("Export History as Script"),
                                                        tr("history.py"), tr("Python script (*.py)"));
      if (path.isEmpty()) return;
      QFile f(path);
      if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate) ||
          f.write(QByteArray::fromStdString(session_.historyScript())) < 0) {
        QMessageBox::warning(this, tr("Export History"), tr("Could not write %1").arg(path));
        return;
      }
      statusBar()->showMessage(tr("Wrote %1: run it in an empty design (File > Run Script) to build this design.")
                                   .arg(QFileInfo(path).fileName()),
                               6000);
    });
    history->setObjectName(QStringLiteral("exportHistory"));
    setIcon(history, QStringLiteral("export"));
  }
  {
    // The design with everything needed to read it elsewhere, in one ZIP.
    QAction* archive = fileMenu->addAction(tr("Export Archive…"), this, [this] {
      const QString base = session_.path() ? QFileInfo(qs(session_.path()->string())).completeBaseName() : tr("Untitled");
      QString path = QFileDialog::getSaveFileName(this, tr("Export Archive"), base + QStringLiteral(".zip"),
                                                  tr("Design archive (*.zip)"));
      if (path.isEmpty()) return;
      if (!path.endsWith(QLatin1String(".zip"), Qt::CaseInsensitive)) path += QStringLiteral(".zip");
      if (auto err = session_.exportArchive(path.toStdString()); !err.empty()) {
        QMessageBox::warning(this, tr("Export Archive"), qs(err));
        return;
      }
      statusBar()->showMessage(tr("Wrote %1: the design, its bodies as STEP and its history script.")
                                   .arg(QFileInfo(path).fileName()),
                               6000);
    });
    archive->setObjectName(QStringLiteral("exportArchive"));
    setIcon(archive, QStringLiteral("export"));
  }
  {
    QAction* drawing = fileMenu->addAction(tr("New Drawing from Design…"), this, [this] { openDrawing(); });
    drawing->setObjectName(QStringLiteral("newDrawing"));
    setIcon(drawing, QStringLiteral("drawing"));
  }
  setIcon(fileMenu->addAction(tr("Insert Mesh / CAD File…"), this, [this] { insertFile(); }), QStringLiteral("insert"));
  fileMenu->addSeparator();
  setIcon(fileMenu->addAction(tr("3D Print…"), this, [this] { print3d(); }), QStringLiteral("print"));
  setIcon(fileMenu->addAction(tr("Capture Image…"), this, [this] { captureImage(); }), QStringLiteral("image"));
  fileMenu->addSeparator();
  setIcon(fileMenu->addAction(tr("Preferences…"), this, [this] { showPreferences(); }), QStringLiteral("preferences"));
  fileMenu->addSeparator();
  fileMenu->addAction(QIcon::fromTheme(QStringLiteral("text-x-python")), tr("&Run Script…"), this,
                      [this] { runScript(); });
  fileMenu->addSeparator();
  fileMenu->addAction(QIcon::fromTheme(QStringLiteral("application-exit")), tr("&Quit"), QKeySequence::Quit, this,
                      &QWidget::close);
  addActions(fileMenu->actions()); // keep shortcuts active while the menu is closed

  auto* fileButton = new QToolButton;
  fileButton->setText(tr("File"));
  setIcon(fileButton, QStringLiteral("file"));
  fileButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  fileButton->setPopupMode(QToolButton::InstantPopup);
  fileButton->setMenu(fileMenu);
  bar->addWidget(fileButton);
  bar->addAction(save);

  undo_ = new QAction(tr("Undo"), this);
  setIcon(undo_, QStringLiteral("undo"));
  undo_->setShortcut(QKeySequence::Undo);
  connect(undo_, &QAction::triggered, this, [this] {
    if (editor_) editor_->undo();
    else session_.undo();
  });
  redo_ = new QAction(tr("Redo"), this);
  setIcon(redo_, QStringLiteral("redo"));
  redo_->setShortcuts({QKeySequence::Redo, QKeySequence(Qt::CTRL | Qt::Key_Y)});
  connect(redo_, &QAction::triggered, this, [this] {
    if (editor_) editor_->redo();
    else session_.redo();
  });
  bar->addAction(undo_);
  bar->addAction(redo_);

  auto* spacer = new QWidget;
  spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
  bar->addWidget(spacer);

  // Command search (S): type part of a command name, press Enter.
  search_ = new QLineEdit;
  search_->setObjectName(QStringLiteral("commandSearch"));
  search_->setPlaceholderText(tr("Search commands  (Ctrl+F; S: toolbox)"));
  search_->setClearButtonEnabled(true);
  search_->setFixedWidth(260);
  QStringList names;
  for (const Command* c : session_.commands().all()) names << qs(c->def().name);
  // The ribbon's own tools (Drive Joints, Freeform Selection ...) too.
  for (const auto& u : uiCommands_)
    if (u.enabled && u.run) names << qs(u.name);
  names.removeDuplicates();
  auto* completer = new QCompleter(names, search_);
  completer->setCaseSensitivity(Qt::CaseInsensitive);
  completer->setFilterMode(Qt::MatchContains);
  search_->setCompleter(completer);
  auto run = [this](const QString& text) {
    for (const Command* c : session_.commands().all())
      if (qs(c->def().name).compare(text, Qt::CaseInsensitive) == 0) {
        search_->clear();
        startCommand(qs(c->def().id));
        return;
      }
    for (const auto& u : uiCommands_)
      if (u.enabled && u.run && qs(u.name).compare(text, Qt::CaseInsensitive) == 0) {
        search_->clear();
        if (viewport_) viewport_->setFocus();
        u.run();
        return;
      }
  };
  connect(completer, qOverload<const QString&>(&QCompleter::activated), this, run);
  connect(search_, &QLineEdit::returnPressed, this, [this, run] { run(search_->text()); });
  bar->addWidget(search_);
}

// Right-click on a tool in a panel's menu: Pin to Toolbar / Unpin from
// Toolbar, as the familiar ribbon's pin does. (A right click would otherwise
// run the tool.)
namespace {
class PinMenuFilter : public QObject {
public:
  PinMenuFilter(MainWindow* w, QMenu* menu) : QObject(menu), w_(w), menu_(menu) {}
  bool eventFilter(QObject*, QEvent* e) override {
    if (e->type() != QEvent::MouseButtonPress && e->type() != QEvent::MouseButtonRelease) return false;
    auto* me = static_cast<QMouseEvent*>(e);
    if (me->button() != Qt::RightButton) return false;
    if (e->type() == QEvent::MouseButtonRelease) {
      QAction* a = menu_->actionAt(me->position().toPoint());
      if (a && a->isEnabled() && !a->objectName().isEmpty()) {
        const QString id = a->objectName();
        const bool pinned = w_->ribbonPinned(id);
        QMenu m(menu_);
        MainWindow* w = w_;
        m.addAction(pinned ? MainWindow::tr("Unpin from Toolbar") : MainWindow::tr("Pin to Toolbar"), w,
                    [w, id, pinned] { w->setRibbonPinned(id, !pinned); })
            ->setObjectName(QStringLiteral("ribbon.pin"));
        const QPoint at = me->globalPosition().toPoint();
        QMenu* menu = menu_;
        m.exec(at);
        menu->close();
      }
    }
    return true;
  }

private:
  MainWindow* w_;
  QMenu* menu_;
};
}   // namespace

// A tool's button shows on the ribbon when it is pinned: as the user last
// set it, or else as the panel starts out.
bool MainWindow::ribbonPinned(const QString& id, bool fallback) const {
  const QSettings st;
  if (st.value(QStringLiteral("ribbon/pinned")).toStringList().contains(id)) return true;
  if (st.value(QStringLiteral("ribbon/unpinned")).toStringList().contains(id)) return false;
  return fallback;
}

bool MainWindow::ribbonPinned(const QString& id) const {
  bool fallback = false;
  if (ribbon_)
    for (QToolButton* b : ribbon_->findChildren<QToolButton*>(id))
      if (b->property("pinButton").toBool()) fallback = b->property("pinDefault").toBool();
  return ribbonPinned(id, fallback);
}

void MainWindow::setRibbonPinned(const QString& id, bool on) {
  QSettings st;
  QStringList pinned = st.value(QStringLiteral("ribbon/pinned")).toStringList();
  QStringList unpinned = st.value(QStringLiteral("ribbon/unpinned")).toStringList();
  pinned.removeAll(id);
  unpinned.removeAll(id);
  (on ? pinned : unpinned).append(id);
  st.setValue(QStringLiteral("ribbon/pinned"), pinned);
  st.setValue(QStringLiteral("ribbon/unpinned"), unpinned);
  if (!ribbon_) return;
  for (QToolButton* b : ribbon_->findChildren<QToolButton*>(id))
    if (b->property("pinButton").toBool()) b->setVisible(on);
  // Once the layout knows about the button: fit the ribbon to the window again.
  QTimer::singleShot(0, this, [this] {
    for (int i = 0; i < ribbon_->count(); ++i)
      if (auto* scroll = qobject_cast<QScrollArea*>(ribbon_->widget(i))) fitRibbon(scroll);
  });
  statusBar()->showMessage(on ? tr("Pinned to the toolbar.") : tr("Unpinned from the toolbar."), 3000);
}

void MainWindow::buildRibbon() {
  ribbon_ = new QTabWidget;
  ribbon_->setObjectName(QStringLiteral("ribbon"));
  ribbon_->setDocumentMode(true);

  auto* workspace = new QComboBox;
  workspace->setObjectName(QStringLiteral("workspace"));
  workspace->addItem(tr("DESIGN"));
  workspace->setToolTip(tr("Workspace"));
  workspace->setMinimumWidth(110);
  QFont wf = workspace->font();
  wf.setBold(true);
  workspace->setFont(wf);

  // Entries: document commands plus tool commands, grouped by tab and panel
  // in the familiar order. A panel shows its first few entries as large
  // buttons; its title opens a menu with all of them and their shortcuts.
  struct Entry {
    QString id, name, tooltip, icon, shortcut;
    bool enabled;
    std::function<void()> run;
  };
  const std::vector<std::string> panelOrder = {"Create", "Modify", "Assemble", "Configure", "Construct", "Inspect", "Insert", "Select"};
  // Panels per workspace tab (SOLID, SURFACE ...). A tab other than SOLID has
  // its own CREATE and MODIFY; the other panels are the same on every tab.
  std::map<std::string, std::map<std::string, std::vector<Entry>>> tabs;
  std::map<QString, Entry> byId;
  for (const Command* c : session_.commands().all()) {
    const CommandDef& d = c->def();
    if (d.panel.empty()) continue;   // reached another way (Document Settings, Insert)
    const QString id = qs(d.id);
    Entry e{id, qs(d.name), qs(d.tooltip), qs(d.icon), qs(d.shortcut), true, [this, id] { startCommand(id); }};
    byId[id] = e;
    tabs[d.tab.empty() ? std::string("Solid") : d.tab][d.panel].push_back(e);
  }
  for (const auto& u : uiCommands_) {
    Entry e{qs(u.id), qs(u.name), qs(u.tooltip), qs(u.icon), qs(u.shortcut), u.enabled, u.run};
    byId[e.id] = e;
    tabs["Solid"][u.panel].push_back(e);
  }
  // Menu-only entries: listed last in their panel's menu, not given a button.
  for (auto& [tab, panels] : tabs)
    for (auto& [panel, entries] : panels)
      std::stable_partition(entries.begin(), entries.end(),
                            [](const Entry& e) {
                              return e.id != QLatin1String(doc::kCmdComponentsFromBodies) &&
                                     e.id != QLatin1String(doc::kCmdJointOrigin) &&
                                     e.id != QLatin1String(doc::kCmdRuleFillet) &&
                                     e.id != QLatin1String("ui.componentColors") &&
                                     e.id != QLatin1String("ui.windowSelect") && e.id != QLatin1String("ui.freeformSelect") &&
                                     e.id != QLatin1String("ui.paintSelect") &&
                                     e.id != QLatin1String("ui.selectThrough") &&
                                     e.id != QLatin1String("ui.selectionFilters") &&
                                     e.id != QLatin1String("ui.createSelectionSet");
                            });
  {
    // SURFACE: its own tools first, then the solid tools that work on surfaces too.
    auto& surf = tabs["Surface"];
    for (const char* id : {doc::kCmdThicken, doc::kCmdBoundaryFill})
      if (auto it = byId.find(QString::fromLatin1(id)); it != byId.end()) surf["Create"].push_back(it->second);
    for (const Entry& e : tabs["Solid"]["Modify"]) {
      if (e.id == QLatin1String(doc::kCmdPressPull) || e.id == QLatin1String(doc::kCmdShell) ||
          e.id == QLatin1String(doc::kCmdDraft))
        continue;
      surf["Modify"].push_back(e);
    }
    for (const auto& [panel, entries] : tabs["Solid"])
      if (panel != "Create" && panel != "Modify") surf[panel] = entries;
    // SHEET METAL: its flanges and flat pattern, then holes, the solid MODIFY tools and the shared panels.
    auto& sheet = tabs["Sheet Metal"];
    for (const char* id : {doc::kCmdHole, doc::kCmdExtrude})
      if (auto it = byId.find(QString::fromLatin1(id)); it != byId.end()) sheet["Create"].push_back(it->second);
    // Its own MODIFY tools (Unfold, Refold) first, then the solid ones.
    auto own = sheet["Modify"];
    sheet["Modify"] = own;
    for (const Entry& e : tabs["Solid"]["Modify"]) sheet["Modify"].push_back(e);
    for (const auto& [panel, entries] : tabs["Solid"])
      if (panel != "Create" && panel != "Modify") sheet[panel] = entries;
  }

  auto buildPage = [&](const std::string& tab, const std::map<std::string, std::vector<Entry>>& panels) -> QWidget* {
    auto* page = new QWidget;
    auto* row = new QHBoxLayout(page);
    row->setContentsMargins(6, 2, 6, 2);
    row->setSpacing(2);
    for (const auto& panel : panelOrder) {
      const auto it = panels.find(panel);
      if (it == panels.end()) continue;
      auto* box = new QWidget;
      box->setObjectName(qs(tab + "." + panel));
      auto* col = new QVBoxLayout(box);
      col->setContentsMargins(4, 0, 4, 0);
      col->setSpacing(0);
      auto* buttons = new QHBoxLayout;
      buttons->setSpacing(0);
      auto* menu = new QMenu(box);
      menu->installEventFilter(new PinMenuFilter(this, menu));
      const size_t maxButtons = panel == "Create" || panel == "Modify" ? 7 : panel == "Assemble" ? 5 : 3;
      size_t shown = 0;
      for (const Entry& e : it->second) {
        const QString tip = QStringLiteral("<b>%1</b>%2<br>%3")
                                .arg(e.name, e.shortcut.isEmpty() ? QString() : QStringLiteral(" &nbsp;(%1)").arg(e.shortcut),
                                     e.tooltip);
        if (e.enabled) {
          // Every tool has a button; the pinned ones show (Pin to Toolbar in
          // the panel's menu). The first few are pinned to start with.
          auto* btn = new QToolButton;
          btn->setProperty("pinDefault", shown < maxButtons);
          btn->setProperty("pinButton", true);
          if (!ribbonPinned(e.id, shown < maxButtons)) btn->hide();
          btn->setContextMenuPolicy(Qt::CustomContextMenu);
          {
            const QString id = e.id;
            connect(btn, &QWidget::customContextMenuRequested, this, [this, btn, id](const QPoint& pos) {
              QMenu m(this);
              m.addAction(tr("Unpin from Toolbar"), this, [this, id] { setRibbonPinned(id, false); })
                  ->setObjectName(QStringLiteral("ribbon.pin"));
              m.exec(btn->mapToGlobal(pos));
            });
          }
          btn->setObjectName(e.id);
          btn->setText(e.name);
          setIcon(btn, e.icon);
          btn->setIconSize(QSize(30, 30));
          btn->setProperty("ribbonButton", true);   // shrinks when the window is narrow (fitRibbon)
          btn->setToolButtonStyle(Qt::ToolButtonIconOnly);
          btn->setAutoRaise(true);
          btn->setToolTip(tip);
          btn->setAccessibleName(e.name);
          auto run = e.run;
          connect(btn, &QToolButton::clicked, this, [run] { run(); });
          buttons->addWidget(btn);
          ++shown;
        }
        // The text after a tab is shown as the shortcut column.
        QAction* a = menu->addAction(e.shortcut.isEmpty() ? e.name : e.name + QLatin1Char('\t') + e.shortcut);
        a->setObjectName(e.id);
        a->setToolTip(tip);
        setIcon(a, e.icon);
        a->setEnabled(e.enabled);
        if (e.enabled) {
          auto run = e.run;
          connect(a, &QAction::triggered, this, [run] { run(); });
        } else {
          a->setText(a->text() + tr("  (planned)"));
        }
      }
      if (shown == 0) {
        // Planned-only panel: one greyed button keeps the layout recognisable.
        auto* btn = new QToolButton;
        setIcon(btn, it->second.front().icon);
        btn->setIconSize(QSize(30, 30));
        btn->setAutoRaise(true);
        btn->setEnabled(false);
        btn->setToolTip(tr("Planned: see docs/ROADMAP.md."));
        buttons->addWidget(btn);
      }
      // The buttons, and the one icon that stands for them when the ribbon
      // is too narrow (fitRibbon folds the panel, as the familiar ribbon does).
      auto* buttonBox = new QWidget;
      buttonBox->setObjectName(QStringLiteral("panelButtons"));
      buttonBox->setLayout(buttons);
      buttons->setContentsMargins(0, 0, 0, 0);
      col->addWidget(buttonBox);
      auto* folded = new QToolButton;
      folded->setObjectName(qs((tab == "Solid" ? "" : tab + ".") + "folded." + panel));
      for (const Entry& e : it->second)
        if (e.enabled) {
          setIcon(folded, e.icon);
          break;
        }
      folded->setIconSize(QSize(30, 30));
      folded->setAutoRaise(true);
      folded->setMenu(menu);
      folded->setPopupMode(QToolButton::InstantPopup);
      folded->setToolTip(tr("%1: every tool in the panel").arg(qs(panel)));
      folded->hide();
      col->addWidget(folded, 0, Qt::AlignHCenter);
      box->setProperty("ribbonPanel", true);
      auto* title = new QToolButton;
      title->setText(qs(panel).toUpper() + QStringLiteral(" \u25BE"));
      title->setPopupMode(QToolButton::InstantPopup);
      title->setObjectName(qs(tab == "Solid" ? "panel." + panel : tab + ".panel." + panel));
      title->setMenu(menu);
      title->setAutoRaise(true);
      title->setToolButtonStyle(Qt::ToolButtonTextOnly);
      QFont f = title->font();
      f.setPointSizeF(f.pointSizeF() * 0.85);
      title->setFont(f);
      col->addWidget(title, 0, Qt::AlignHCenter);
      row->addWidget(box);
      auto* sep = new QFrame;
      sep->setFrameShape(QFrame::VLine);
      sep->setFrameShadow(QFrame::Sunken);
      row->addWidget(sep);
    }
    row->addStretch();
    return page;
  };
  ribbon_->addTab(ribbonPage(buildPage("Solid", tabs["Solid"])), QStringLiteral("SOLID"));
  {
    QWidget* surface = buildPage("Surface", tabs["Surface"]);
    surface->setObjectName(QStringLiteral("surfaceTab"));
    ribbon_->addTab(ribbonPage(surface), QStringLiteral("SURFACE"));
  }
  {
    QWidget* sheet = buildPage("Sheet Metal", tabs["Sheet Metal"]);
    sheet->setObjectName(QStringLiteral("sheetMetalTab"));
    ribbon_->addTab(ribbonPage(sheet), QStringLiteral("SHEET METAL"));
  }

  auto* bar = new QToolBar(tr("Ribbon"));
  bar->setObjectName(QStringLiteral("ribbonBar"));
  bar->setMovable(false);
  bar->setFloatable(false);
  bar->addWidget(workspace);
  bar->addSeparator();
  // The ribbon takes the toolbar's remaining width; a QToolBar would
  // otherwise move a too-wide ribbon into its overflow menu and show nothing.
  ribbon_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
  ribbon_->setMinimumWidth(240);
  bar->addWidget(ribbon_);
  addToolBar(Qt::TopToolBarArea, bar);
}

QWidget* MainWindow::ribbonPage(QWidget* page) {
  // Narrow windows: the panels scroll sideways (mouse wheel) instead of the
  // whole ribbon disappearing.
  auto* scroll = new QScrollArea;
  scroll->setObjectName(page->objectName().isEmpty() ? QStringLiteral("ribbonPage") : page->objectName() + QStringLiteral("Scroll"));
  scroll->setFrameShape(QFrame::NoFrame);
  scroll->setWidgetResizable(true);
  scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  scroll->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  scroll->setFixedHeight(page->sizeHint().height());
  scroll->setMinimumWidth(200);
  scroll->setWidget(page);
  scroll->viewport()->setAutoFillBackground(false);
  page->setAutoFillBackground(false);
  scroll->installEventFilter(this);
  scroll->viewport()->installEventFilter(this);
  return scroll;
}

// A ribbon page wider than the window: its panel buttons get smaller icons
// (30, 24, then 20 px), then panels fold from the right into one icon each;
// what still does not fit scrolls.
void MainWindow::fitRibbon(QScrollArea* scroll) {
  QWidget* page = scroll ? scroll->widget() : nullptr;
  if (!page) return;
  // All open first, then smaller icons, then panels folded from the right
  // (each into one icon that opens its menu) until the rest fit.
  std::vector<QWidget*> panels;
  for (QWidget* w : page->findChildren<QWidget*>(Qt::FindDirectChildrenOnly))
    if (w->property("ribbonPanel").toBool()) panels.push_back(w);
  auto fold = [](QWidget* panel, bool on) {
    if (QWidget* b = panel->findChild<QWidget*>(QStringLiteral("panelButtons"))) b->setVisible(!on);
    for (QToolButton* t : panel->findChildren<QToolButton*>())
      if (t->objectName().contains(QLatin1String("folded."))) t->setVisible(on);
  };
  for (QWidget* p : panels) fold(p, false);
  auto fits = [&] {
    // Inside out: each panel's own layouts first, or the page still
    // measures the sizes from before the last change.
    for (QWidget* p : panels) {
      if (QWidget* b = p->findChild<QWidget*>(QStringLiteral("panelButtons")); b && b->layout()) {
        b->layout()->invalidate();
        b->layout()->activate();
      }
      if (p->layout()) {
        p->layout()->invalidate();
        p->layout()->activate();
      }
    }
    page->layout()->invalidate();
    page->layout()->activate();
    return page->minimumSizeHint().width() <= scroll->width();
  };
  const auto buttons = page->findChildren<QToolButton*>();
  for (int size : {30, 24, 20}) {
    for (QToolButton* b : buttons)
      if (b->property("ribbonButton").toBool()) b->setIconSize(QSize(size, size));
    if (fits()) return;
  }
  for (auto it = panels.rbegin(); it != panels.rend(); ++it) {
    fold(*it, true);
    if (fits()) return;
  }
}

void MainWindow::buildNavBar() {
  navBar_ = new QWidget(viewport_);
  navBar_->setObjectName(QStringLiteral("navBar"));
  navBar_->setAutoFillBackground(true);
  styleNavBar();
  auto* row = new QHBoxLayout(navBar_);
  row->setContentsMargins(6, 2, 6, 2);
  row->setSpacing(2);

  auto* orbit = flatButton(QStringLiteral("orbit"), tr("Orbit (left-drag). Shift+middle-drag also orbits."));
  orbit->setCheckable(true);
  orbit->setObjectName(QStringLiteral("nav.orbit"));
  auto* pan = flatButton(QStringLiteral("pan"), tr("Pan (left-drag). Middle-drag also pans."));
  pan->setCheckable(true);
  connect(orbit, &QToolButton::toggled, this, [this, pan](bool on) {
    if (on) pan->setChecked(false);
    viewport_->setOrbitTool(on);
  });
  connect(pan, &QToolButton::toggled, this, [this, orbit](bool on) {
    if (on) orbit->setChecked(false);
    viewport_->setPanTool(on);
  });
  {
    // Orbit type, like the orbit button's dropdown.
    auto* orbitMenu = new QMenu(orbit);
    auto* group = new QActionGroup(orbitMenu);
    QAction* free = orbitMenu->addAction(tr("Free Orbit"));
    QAction* constrained = orbitMenu->addAction(tr("Constrained Orbit"));
    for (QAction* a : {free, constrained}) {
      a->setCheckable(true);
      group->addAction(a);
    }
    const bool c = QSettings().value(QStringLiteral("nav/constrainedOrbit"), false).toBool();
    (c ? constrained : free)->setChecked(true);
    auto setOrbit = [this](bool constrainedOrbit) {
      QSettings().setValue(QStringLiteral("nav/constrainedOrbit"), constrainedOrbit);
      applyPreferences();
    };
    connect(free, &QAction::triggered, this, [setOrbit] { setOrbit(false); });
    connect(constrained, &QAction::triggered, this, [setOrbit] { setOrbit(true); });
    orbit->setMenu(orbitMenu);
    orbit->setPopupMode(QToolButton::MenuButtonPopup);
  }
  auto* fitB = flatButton(QStringLiteral("fit"), tr("Fit (F6)"));
  connect(fitB, &QToolButton::clicked, viewport_, &Viewport::fitAll);
  auto* homeB = flatButton(QStringLiteral("home"), tr("Home view (Home)"));
  connect(homeB, &QToolButton::clicked, viewport_, &Viewport::home);

  auto* views = flatButton(QString(), tr("Standard views"));
  views->setText(tr("Views"));
  views->setToolButtonStyle(Qt::ToolButtonTextOnly);
  views->setPopupMode(QToolButton::InstantPopup);
  auto* viewMenu = new QMenu(views);
  const std::pair<QString, V3d_TypeOfOrientation> std_views[] = {
      {tr("Front"), V3d_TypeOfOrientation_Zup_Front}, {tr("Back"), V3d_TypeOfOrientation_Zup_Back},
      {tr("Top"), V3d_TypeOfOrientation_Zup_Top},     {tr("Bottom"), V3d_TypeOfOrientation_Zup_Bottom},
      {tr("Left"), V3d_TypeOfOrientation_Zup_Left},   {tr("Right"), V3d_TypeOfOrientation_Zup_Right},
      {tr("Isometric"), V3d_TypeOfOrientation_Zup_AxoRight}};
  for (const auto& [name, o] : std_views) {
    const auto orient = o;
    viewMenu->addAction(name, this, [this, orient] { viewport_->viewFrom(orient); });
  }
  views->setMenu(viewMenu);

  auto* display = flatButton(QString(), tr("Display settings"));
  display->setObjectName(QStringLiteral("view.display"));
  display->setText(tr("Display"));
  display->setToolButtonStyle(Qt::ToolButtonTextOnly);
  display->setPopupMode(QToolButton::InstantPopup);
  auto* displayMenu = new QMenu(display);
  auto* styles = new QActionGroup(displayMenu);
  // Visual Style, with the familiar tool's names and order.
  using St = Viewport::Style;
  const std::tuple<QString, St, QString> styleList[] = {
      {tr("Shaded"), St::Shaded, QStringLiteral("view.style-shaded")},
      {tr("Shaded with Hidden Edges"), St::ShadedHidden, QStringLiteral("view.style-shaded-hidden")},
      {tr("Shaded with Visible Edges Only"), St::ShadedEdges, QStringLiteral("view.style-shaded-edges")},
      {tr("Wireframe"), St::Wireframe, QStringLiteral("view.style-wireframe")},
      {tr("Wireframe with Hidden Edges"), St::WireframeHidden, QStringLiteral("view.style-wireframe-hidden")},
      {tr("Wireframe with Visible Edges Only"), St::WireframeVisible, QStringLiteral("view.style-wireframe-visible")}};
  QMenu* styleMenu = displayMenu->addMenu(tr("Visual Style"));
  styleMenu->menuAction()->setObjectName(QStringLiteral("view.visual-style"));
  for (const auto& [name, st, id] : styleList) {
    const auto s = st;
    QAction* a = styleMenu->addAction(name, this, [this, s] { viewport_->setStyle(s); });
    a->setObjectName(id);
    a->setCheckable(true);
    a->setChecked(s == viewport_->style());
    styles->addAction(a);
  }
  displayMenu->addSeparator();
  auto* cameraGroup = new QActionGroup(displayMenu);
  QAction* ortho = displayMenu->addAction(tr("Orthographic"));
  QAction* persp = displayMenu->addAction(tr("Perspective"));
  for (QAction* a : {ortho, persp}) {
    a->setCheckable(true);
    cameraGroup->addAction(a);
  }
  (QSettings().value(QStringLiteral("nav/perspective"), false).toBool() ? persp : ortho)->setChecked(true);
  connect(ortho, &QAction::triggered, this, [this] {
    QSettings().setValue(QStringLiteral("nav/perspective"), false);
    applyPreferences();
  });
  connect(persp, &QAction::triggered, this, [this] {
    QSettings().setValue(QStringLiteral("nav/perspective"), true);
    applyPreferences();
  });

  // Grid and snaps.
  auto* gridButton = flatButton(QStringLiteral("grid"), tr("Grid and snaps"));
  gridButton->setPopupMode(QToolButton::InstantPopup);
  auto* gridMenu = new QMenu(gridButton);
  QAction* grid = gridMenu->addAction(tr("Layout Grid"));
  grid->setCheckable(true);
  grid->setChecked(true);
  connect(grid, &QAction::toggled, viewport_, &Viewport::setGridVisible);
  QAction* snap = gridMenu->addAction(tr("Snap to Grid"));
  snap->setCheckable(true);
  snap->setChecked(QSettings().value(QStringLiteral("grid/snap"), false).toBool());
  connect(snap, &QAction::toggled, this, [this](bool on) {
    QSettings().setValue(QStringLiteral("grid/snap"), on);
    viewport_->setGridSnap(on);
  });
  setIcon(gridMenu->addAction(tr("Grid Settings…"), this, [this] { gridSettings(); }), QStringLiteral("grid"));
  gridButton->setMenu(gridMenu);
  displayMenu->addSeparator();
  // Environment: background and light presets, kept in the settings.
  QMenu* envMenu = displayMenu->addMenu(tr("Environment"));
  envMenu->setObjectName(QStringLiteral("environmentMenu"));
  auto* envGroup = new QActionGroup(envMenu);
  const int savedEnv = QSettings().value(QStringLiteral("view/environment"), 0).toInt();
  const QStringList envNames = Viewport::environmentNames();
  for (int i = 0; i < envNames.size(); ++i) {
    QAction* a = envMenu->addAction(envNames[i]);
    a->setObjectName(QStringLiteral("environment%1").arg(i));
    a->setCheckable(true);
    a->setChecked(i == savedEnv);
    envGroup->addAction(a);
    connect(a, &QAction::triggered, this, [this, i] {
      QSettings().setValue(QStringLiteral("view/environment"), i);
      viewport_->setEnvironment(i);
    });
  }
  viewport_->setEnvironment(savedEnv);
  QAction* shadow = displayMenu->addAction(tr("Ground Shadow"));
  shadow->setObjectName(QStringLiteral("groundShadow"));
  shadow->setCheckable(true);
  shadow->setChecked(QSettings().value(QStringLiteral("view/groundShadow"), false).toBool());
  viewport_->setGroundShadow(shadow->isChecked());
  connect(shadow, &QAction::toggled, this, [this](bool on) {
    QSettings().setValue(QStringLiteral("view/groundShadow"), on);
    viewport_->setGroundShadow(on);
  });
  QAction* darkTheme = displayMenu->addAction(tr("Dark theme"));
  darkTheme->setObjectName(QStringLiteral("darkTheme"));
  darkTheme->setCheckable(true);
  darkTheme->setChecked(Theme::instance().dark());
  connect(darkTheme, &QAction::toggled, this, [](bool on) {
    Theme::instance().apply(on ? Theme::Mode::Dark : Theme::Mode::Light);
  });
  display->setMenu(displayMenu);

  for (QWidget* w : std::initializer_list<QWidget*>{orbit, pan, fitB, homeB, views, display, gridButton}) row->addWidget(w);
  navBar_->adjustSize();
  viewport_->installEventFilter(this);
  qApp->installEventFilter(this);   // Ctrl while picking edges (see ctrlFilter)
}

void MainWindow::styleNavBar() {
  if (!navBar_) return;
  const auto& c = themeColors();
  navBar_->setStyleSheet(QStringLiteral("#navBar { background: rgba(%1,%2,%3,%4); border: 1px solid rgba(%5,%6,%7,%8); "
                                        "border-radius: 6px; }")
                             .arg(c.navBackground.red()).arg(c.navBackground.green()).arg(c.navBackground.blue())
                             .arg(c.navBackground.alpha()).arg(c.navBorder.red()).arg(c.navBorder.green())
                             .arg(c.navBorder.blue()).arg(c.navBorder.alpha()));
}

void MainWindow::buildShortcuts() {
  auto add = [this](const QKeySequence& k, auto fn) {
    auto* s = new QShortcut(k, this);
    s->setContext(Qt::WindowShortcut);
    connect(s, &QShortcut::activated, this, fn);
    globalShortcuts_.push_back(s);
  };
  add(QKeySequence(Qt::Key_S), [this] { showToolbox(); });   // the toolbox at the cursor
  add(QKeySequence(QStringLiteral("Ctrl+F")), [this] { focusSearch(); });
  add(QKeySequence(Qt::Key_F6), [this] { viewport_->fitAll(); });
  add(QKeySequence(Qt::Key_Home), [this] { viewport_->home(); });
  add(QKeySequence(Qt::Key_Escape), [this] {
    if (measure_) measure_->close();
    else if (editor_) editor_->escape();
    else if (active_) active_->reject();   // an open panel first (a primitive's plane picking with it)
    else if (viewport_->planePicking()) {
      viewport_->setPlanePicking(false);
      statusBar()->showMessage(tr("Create Sketch cancelled."), 3000);
    }
    else clearPreSelection();
  });
  // Space: the last command again (in a sketch, the last sketch tool). In a
  // list of tick boxes (Boundary Fill's cells) it ticks the current row.
  add(QKeySequence(Qt::Key_Space), [this] {
    if (auto* list = qobject_cast<QListWidget*>(QApplication::focusWidget())) {
      if (QListWidgetItem* it = list->currentItem(); it && (it->flags() & Qt::ItemIsUserCheckable))
        it->setCheckState(it->checkState() == Qt::Checked ? Qt::Unchecked : Qt::Checked);
      return;
    }
    if (editor_) {
      if (editor_->tool() == SketchEditor::Tool::Select) {
        editor_->repeatLastTool();
        syncSketchTools();
      }
    } else if (!active_ && !lastCommand_.isEmpty()) {
      startCommand(lastCommand_);
    }
  });
  add(QKeySequence(Qt::Key_V), [this] {
    if (!editor_ && !active_) toggleSelectedVisibility();
  });
  add(QKeySequence(Qt::Key_Delete), [this] {
    if (editor_) {
      editor_->deleteSelection();
    } else if (!active_ && timeline_->hasFocus() && !timeline_->selectedFeatureIds().isEmpty()) {
      // The features selected in the timeline (undo brings them back).
      for (int id : timeline_->selectedFeatureIds())
        if (auto err = session_.deleteFeature(id); !err.empty()) {
          statusBar()->showMessage(qs(err), 5000);
          break;
        }
    }
  });
  // Sketch tool keys, active only in sketch mode.
  const std::pair<Qt::Key, SketchEditor::Tool> keys[] = {
      {Qt::Key_L, SketchEditor::Tool::Line},      {Qt::Key_R, SketchEditor::Tool::Rectangle},
      {Qt::Key_C, SketchEditor::Tool::Circle},    {Qt::Key_A, SketchEditor::Tool::Arc},
      {Qt::Key_P, SketchEditor::Tool::Project},     {Qt::Key_D, SketchEditor::Tool::Dimension},
      {Qt::Key_Q, SketchEditor::Tool::Select},    {Qt::Key_T, SketchEditor::Tool::Trim},
      {Qt::Key_O, SketchEditor::Tool::Offset}};
  for (const auto& [key, tool] : keys) {
    auto* s = new QShortcut(QKeySequence(key), this);
    s->setEnabled(false);
    const auto t = tool;
    connect(s, &QShortcut::activated, this, [this, t] {
      if (!editor_) return;
      editor_->setTool(t);
      syncSketchTools();
    });
    sketchShortcuts_.push_back(s);
  }
  auto* x = new QShortcut(QKeySequence(Qt::Key_X), this);
  x->setEnabled(false);
  connect(x, &QShortcut::activated, this, [this] {
    // Selected curves flip; with none selected, X switches the drawing mode.
    if (editor_ && !editor_->toggleSelectedConstruction() && constructionButton_) constructionButton_->click();
  });
  sketchShortcuts_.push_back(x);
  for (const auto& u : uiCommands_)
    if (u.enabled && !u.shortcut.empty()) {
      auto run = u.run;
      add(QKeySequence(qs(u.shortcut)), [this, run] {
        if (!editor_) run();
      });
    }
  for (const Command* c : session_.commands().all())
    if (!c->def().shortcut.empty()) {
      const QString id = qs(c->def().id);
      add(QKeySequence(qs(c->def().shortcut)), [this, id] { startCommand(id); });
    }
  // Copy / paste bodies (text fields keep their own Ctrl+C / Ctrl+V).
  add(QKeySequence::Copy, [this] {
    if (editor_) {
      editor_->copySelection();
      return;
    }
    if (active_) return;
    if (auto err = copyBodies(viewport_->selectedBodies()); !err.isEmpty()) statusBar()->showMessage(err, 4000);
  });
  add(QKeySequence::SelectAll, [this] {
    if (editor_) {
      editor_->selectAllCurves();
      return;
    }
    if (active_) return;
    QStringList all;
    for (const auto& b : session_.document().bodies())
      if (viewport_->isBodyVisible(qs(b.name))) all << qs(b.name);
    viewport_->selectItems(all, {});
  });
  add(QKeySequence::Paste, [this] {
    if (editor_) {
      editor_->pasteAtCursor();
      return;
    }
    if (active_) return;
    if (auto err = pasteBodies(); !err.isEmpty()) statusBar()->showMessage(err, 4000);
  });
}

// The clipboard's bodies: their names in this design (pasted here they are
// copied with Move/Copy) and their shapes (pasted into another design).
static const char* kBodiesMime = "application/x-tessera-bodies";

QString MainWindow::copyBodies(QStringList names) {
  names.removeDuplicates();
  const auto& doc = session_.document();
  BRep_Builder bb;
  TopoDS_Compound all;
  bb.MakeCompound(all);
  nlohmann::json list = nlohmann::json::array();
  for (const QString& n : names)
    if (const auto b = doc.body(n.toStdString())) {
      bb.Add(all, b->shape);
      list.push_back(b->name);
    }
  if (list.empty()) return tr("Select bodies to copy first.");
  // This window and this design (a new or opened design is another one).
  const QString design = clipboardDesign_ + QStringLiteral("|%1").arg(reinterpret_cast<quintptr>(&doc));
  const nlohmann::json j{{"design", design.toStdString()}, {"bodies", list}, {"brep", kernel::toBrep(all)}};
  auto* mime = new QMimeData;
  mime->setData(QString::fromLatin1(kBodiesMime), QByteArray::fromStdString(j.dump()));
  mime->setText(tr("%n Tessera body(ies)", nullptr, static_cast<int>(list.size())));
  QGuiApplication::clipboard()->setMimeData(mime);
  statusBar()->showMessage(tr("Copied %n body(ies).", nullptr, static_cast<int>(list.size())), 3000);
  return {};
}

// The radio button beside a component (or the design's name) in the Browser:
// a click makes it the active one, as in the familiar Browser.
void MainWindow::addActivateRadio(QTreeWidgetItem* item, const QString& component, bool isActive) {
  auto* radio = new QRadioButton;
  radio->setObjectName(QStringLiteral("browserRadio_") + (component.isEmpty() ? QStringLiteral("root") : component));
  radio->setAutoExclusive(false);
  radio->setChecked(isActive);
  radio->setFocusPolicy(Qt::NoFocus);
  radio->setToolTip(component.isEmpty() ? tr("Activate the design: new bodies go to the design itself.")
                                        : tr("Activate %1: new bodies go into it.").arg(component));
  connect(radio, &QRadioButton::clicked, this, [this, component, radio, isActive] {
    radio->setChecked(isActive);   // it shows the design's state, which the click below changes
    if (active_ || editor_) {
      statusBar()->showMessage(tr("Finish the current command first."), 4000);
      return;
    }
    // Later: activating rebuilds the Browser, and this button with it.
    QTimer::singleShot(0, this, [this, component] {
      if (auto err = session_.activateComponent(component.toStdString()); !err.empty()) statusBar()->showMessage(qs(err), 5000);
      else if (!component.isEmpty()) statusBar()->showMessage(tr("%1 is active: new bodies go into it.").arg(component), 4000);
    });
  });
  browser_->setItemWidget(item, 1, radio);
}

// Paste New: the copied component's bodies again, in a component of their
// own, placed with Move/Copy's triad.
QString MainWindow::pasteNewComponent() {
  const auto comp = session_.document().component(componentClipboard_.toStdString());
  if (!comp || comp->bodies.empty()) return tr("Nothing to paste: copy a component first (right-click it, Copy).");
  auto* dlg = startCommand(QString::fromLatin1(doc::kCmdMove));
  if (!dlg) return tr("Finish the current command first.");
  dlg->setInputForTest(QStringLiteral("moveObject"), QStringLiteral("Components"));
  dlg->setTools(qs(comp->bodies.front()));
  dlg->setInputForTest(QStringLiteral("copy"), true);
  statusBar()->showMessage(tr("Place the new component with the triad, then OK."), 4000);
  return {};
}

CommandDialog* MainWindow::activeCommandForTest() const { return active_; }

QString MainWindow::pasteBodies() {
  const QMimeData* mime = QGuiApplication::clipboard()->mimeData();
  if (!mime || !mime->hasFormat(QString::fromLatin1(kBodiesMime))) return tr("Nothing to paste: copy bodies first (Ctrl+C).");
  nlohmann::json j;
  try {
    j = nlohmann::json::parse(mime->data(QString::fromLatin1(kBodiesMime)).toStdString());
  } catch (const std::exception&) {
    return tr("The clipboard's bodies cannot be read.");
  }
  QStringList names;
  for (const auto& n : j.value("bodies", nlohmann::json::array())) names << qs(n.get<std::string>());
  const QString design = clipboardDesign_ + QStringLiteral("|%1").arg(reinterpret_cast<quintptr>(&session_.document()));
  const bool here = qs(j.value("design", std::string())) == design &&
                    std::all_of(names.begin(), names.end(), [this](const QString& n) {
                      return session_.document().body(n.toStdString()).has_value();
                    });
  if (here) {
    // In this design: a copy placed with Move/Copy's triad.
    auto* dlg = startCommand(QString::fromLatin1(doc::kCmdMove));
    if (!dlg) return tr("Finish the current command first.");
    dlg->setTools(names.join(QLatin1Char(';')));
    dlg->setInputForTest(QStringLiteral("copy"), true);
    statusBar()->showMessage(tr("Place the copy with the triad, then OK."), 4000);
    return {};
  }
  // From another design: its shapes come in as an Insert.
  tsr::Inputs in;
  in["source"] = std::string("Clipboard");
  in["brep"] = j.value("brep", std::string());
  return qs(session_.run(doc::kCmdInsert, in));
}

bool MainWindow::ctrlFilter(QEvent* e) {
  if (e->type() != QEvent::KeyPress && e->type() != QEvent::KeyRelease) return false;
  auto* k = static_cast<QKeyEvent*>(e);
  if (k->key() != Qt::Key_Control || k->isAutoRepeat()) return false;
  const bool picking = active_ && (active_->hasEdgesInput() || active_->hasFacesInput());
  setShowOriginal(e->type() == QEvent::KeyPress && picking);
  return false;
}

void MainWindow::focusSearch() {
  search_->setFocus(Qt::ShortcutFocusReason);
  search_->selectAll();
}

bool MainWindow::eventFilter(QObject* watched, QEvent* e) {
  // Ctrl held while a command picks edges or faces: the plain bodies show (no
  // preview). Key events reach this application-wide filter addressed to
  // whichever widget has the focus, so look at every one.
  if (e->type() == QEvent::KeyPress || e->type() == QEvent::KeyRelease) (void)ctrlFilter(e);
  if (watched == qApp) return false;
  if (!calibratingCanvas_.isEmpty() && viewport_ && watched == viewport_ && e->type() == QEvent::MouseButtonPress) {
    auto* me = static_cast<QMouseEvent*>(e);
    if (me->button() == Qt::LeftButton && calibrationClick(me->position())) return true;
  }
  if (watched == viewport_ && holeDrag(e)) return true;
  if (watched == viewport_ && formPick(e)) return true;
  if (watched == viewport_ && (e->type() == QEvent::Resize || e->type() == QEvent::Show) && navBar_) {
    navBar_->adjustSize();
    navBar_->move((viewport_->width() - navBar_->width()) / 2, viewport_->height() - navBar_->height() - 10);
    navBar_->raise();
    if (active_) placeDialog(active_);
    if (palette_) placeDialog(palette_);
  }
  if (e->type() == QEvent::Resize)
    if (auto* scroll = qobject_cast<QScrollArea*>(watched)) fitRibbon(scroll);
  if (e->type() == QEvent::Wheel) {
    // A ribbon too wide for the window scrolls sideways with the wheel.
    QWidget* w = qobject_cast<QWidget*>(watched);
    auto* scroll = w ? qobject_cast<QScrollArea*>(w) : nullptr;
    if (!scroll && w) scroll = qobject_cast<QScrollArea*>(w->parentWidget());
    if (scroll && scroll->horizontalScrollBar()->maximum() > 0) {
      auto* we = static_cast<QWheelEvent*>(e);
      const int delta = we->angleDelta().y() != 0 ? we->angleDelta().y() : we->angleDelta().x();
      scroll->horizontalScrollBar()->setValue(scroll->horizontalScrollBar()->value() - delta / 2);
      return true;
    }
  }
  return QMainWindow::eventFilter(watched, e);
}

// ---------------------------------------------------------------------------
CommandDialog* MainWindow::startCommand(const QString& commandId) {
  if (editor_) {
    statusBar()->showMessage(tr("Finish the sketch first (FINISH SKETCH)."), 3000);
    return nullptr;
  }
  if (commandId == QLatin1String(doc::kCmdSketch)) {
    beginSketch();
    return nullptr;
  }
  if (active_ || session_.document().hasOpenTransaction()) {
    statusBar()->showMessage(tr("Finish the current command first (OK or Esc)."), 3000);
    return nullptr;
  }
  // A SURFACE or SHEET METAL tool (from search or a shortcut) shows its tab.
  if (const Command* c = session_.commands().find(commandId.toStdString()); c && ribbon_) {
    const QString tab = qs(c->def().tab).toUpper();
    if (tab == QLatin1String("SURFACE") || tab == QLatin1String("SHEET METAL"))
      for (int i = 0; i < ribbon_->count(); ++i)
        if (ribbon_->tabText(i) == tab) ribbon_->setCurrentIndex(i);
  }
  // What was selected before: goes into the command.
  const auto preSubs = viewport_->selectedSubShapes();
  const QStringList preBodies = preSubs.empty() ? viewport_->selectedBodies() : QStringList();
  const QString preSketch = preSketch_;
  const QStringList preProfiles = preProfiles_;
  auto cmd = session_.begin(commandId.toStdString());
  if (!cmd) return nullptr;
  lastCommand_ = commandId;
  if (const Command* c = session_.commands().find(commandId.toStdString())) noteToolUsed(qs(c->def().name));
  editingFeature_ = -1;
  skipAutoProfile_ = !preSubs.empty() || !preProfiles.isEmpty();
  auto* dlg = showDialog(std::move(cmd));
  skipAutoProfile_ = false;
  if (dlg) applyPreSelection(dlg, preSketch, preProfiles, preSubs, preBodies);
  else clearPreSelection();
  return dlg;
}

void MainWindow::clearPreSelection() {
  const bool had = !preProfiles_.isEmpty();
  preSketch_.clear();
  preProfiles_.clear();
  viewport_->clearSelection();
  if (had) updateProfilePicking();
}

void MainWindow::applyPreSelection(CommandDialog* dlg, const QString& sketch, const QStringList& profiles,
                                   const std::vector<std::pair<QString, TopoDS_Shape>>& subs,
                                   const QStringList& bodies) {
  preSketch_.clear();
  preProfiles_.clear();
  viewport_->clearSelection();
  if (!profiles.isEmpty() && dlg->hasProfilesInput()) dlg->setProfiles(sketch, profiles.join(QLatin1Char(';')));
  for (const auto& [body, shape] : subs) {
    if (active_ != dlg) return;
    onEdgeClicked(body, shape);
  }
  // Commands that take bodies (no faces / edges / vertices) get the bodies
  // of the faces and edges picked.
  QStringList bodyPicks = bodies;
  if (!dlg->hasFacesInput() && !dlg->hasEdgesInput() && !dlg->hasVerticesInput())
    for (const auto& [body, shape] : subs)
      if (!bodyPicks.contains(body)) bodyPicks << body;
  for (const QString& body : bodyPicks) {
    if (active_ != dlg) return;
    emit viewport_->bodyClicked(body);
  }
  if (active_ != dlg) return;
  updateProfilePicking();
  syncPickedShapes();
  updateDragArrow();
}

CommandDialog* MainWindow::editFeature(int featureId) {
  if (const auto f = session_.document().feature(featureId); f && f->commandId == doc::kCmdSketch) {
    editSketch(featureId);
    return nullptr;
  }
  if (editor_ || active_ || session_.document().hasOpenTransaction()) {
    statusBar()->showMessage(tr("Finish the current command first (OK or Esc)."), 3000);
    return nullptr;
  }
  // The bodies before this feature (picks refer to them), known from the replay.
  std::map<std::string, TopoDS_Shape> before;
  for (const auto& b : session_.document().bodies()) before[b.name] = b.shape;
  if (const auto* eff = session_.document().featureEffect(featureId))
    for (const auto& [name, change] : eff->bodies)
      if (!change.first.IsNull()) before[name] = change.first;
  auto cmd = session_.editFeature(featureId);
  if (!cmd) return nullptr;
  editingFeature_ = featureId;
  auto* dlg = showDialog(std::move(cmd));
  shapesBeforeCommand_ = std::move(before);
  if (dlg) syncPickedShapes();
  return dlg;
}

CommandDialog* MainWindow::showDialog(std::unique_ptr<CommandSession> cmd) {
  const bool extrudeDialog = cmd->def().id == doc::kCmdExtrude;
  // Decided before the panel previews (a preview would count as using the sketch).
  std::pair<QString, QString> autoProfile;
  if (cmd->def().id == doc::kCmdExtrude) {
    const auto& d = session_.document();
    const auto sketches = d.sketches();
    if (!sketches.empty() && sketchVisible(sketches.back().name)) {
      try {
        const auto& rec = sketches.back();
        const gp_Ax3 frame = d.planeFrame(rec.plane, rec.offset);
        const auto profiles = cachedProfiles(sketch::Sketch::fromJson(rec.data), frame);
        if (profiles.size() == 1)
          autoProfile = {qs(rec.name), QStringLiteral("%1,%2").arg(profiles[0].x, 0, 'g', 12).arg(profiles[0].y, 0, 'g', 12)};
      } catch (const std::exception&) {
      }
    }
  }
  bodiesBeforeCommand_.clear();
  shapesBeforeCommand_.clear();
  for (const auto& b : session_.document().bodies()) {
    bodiesBeforeCommand_.push_back(b.name);
    shapesBeforeCommand_[b.name] = b.shape;
  }
  auto* dlg = new CommandDialog(session_, std::move(cmd), this);
  dlg->setAttribute(Qt::WA_DeleteOnClose);
  // Command panels live inside the canvas, top right, like the familiar layout.
  dlg->setParent(viewport_, Qt::Widget);
  dlg->setProperty("panel", true);
  dlg->setAutoFillBackground(true);
  active_ = dlg;
  connect(dlg, &CommandDialog::inputsChanged, this, [this, dlg] {
    refreshFormNet();
    updateProfilePicking();
    updateEdgePicking();   // fields shown with an option (Move/Copy: Point to Point) pick sub-shapes
    syncPickedShapes();   // Clear, typed or edited picks: the highlight follows
    updateDragArrow();
    viewport_->setConstructionPicking(dlg->hasAxisInput() || dlg->hasVerticesInput() || dlg->hasJointOriginInput());
    // Inputs that appear with an option (Extrude: To Object) switch plane picking.
    // Create Form, once a control point is picked: clicks pick points, not planes.
    const bool wantPlanes = dlg->planeInputShown() && !(formOpen() && formSelected_ >= 0);
    if (dlg->hasPlaneInput() && wantPlanes != viewport_->planePicking()) viewport_->setPlanePicking(wantPlanes);
  });
  // Embedded panels are not windows, so closing does not delete them: finish
  // here, synchronously, so the next command can start at once.
  connect(dlg, &QDialog::finished, this, [this, dlg] {
    if (active_ == dlg) active_ = nullptr;
    endPrimitiveDraw();
    refreshFormNet();   // the grid goes with the panel
    if (!active_) {
      viewport_->setFacePlaneRefs(false);
      viewport_->setBodyPlanePicks(false);
    }
    dlg->hide();
    dlg->deleteLater();
    viewport_->setProfilePicking(false);
    viewport_->setSubShapePicking({});
    viewport_->setPlanePicking(false);
    viewport_->setConstructionPicking(false);
    viewport_->clearDragArrow();
    viewport_->setCursorHint(QString());
    patternCentres_.clear();
    arrowInput_.clear();
    arrowInput2_.clear();
    pickedEdges_.clear();
    if (showingOriginal_) setShowOriginal(false);
    shapesBeforeCommand_.clear();
    refresh();
  });
  dlg->show();
  placeDialog(dlg);
  refresh();
  refreshFormNet();   // Create Form: its control grid to drag
  updateProfilePicking();
  if (dlg->planeInputShown()) viewport_->setPlanePicking(true);   // click a plane or flat face
  viewport_->setConstructionPicking(dlg->hasAxisInput() || dlg->hasVerticesInput() || dlg->hasJointOriginInput());
  viewport_->setBodyPlanePicks(extrudeDialog || dlg->commandId() == QLatin1String(doc::kCmdReplaceFace));
  viewport_->setFacePlaneRefs(dlg->commandId().startsWith(QLatin1String("tsr.construct.")) || isPrimitiveCommand(dlg->commandId()));
  // A primitive starts on a plane: an origin or construction plane, a flat
  // face, or the ground, clicked (the click is its first corner).
  if (isPrimitiveCommand(dlg->commandId()) && !viewport_->yUp() && !dlg->isEditingFeature())
    viewport_->setPlanePicking(true);
  // Editing an existing feature: show its edges (one entry per reference,
  // null when the reference does not resolve on the current body).
  syncPickedShapes();
  // Started fresh (not editing): Extrude waits for a pick, except that the
  // single profile of a just-finished sketch is taken at once.
  if (dlg->commandId() == QLatin1String(doc::kCmdExtrude) && !dlg->isEditingFeature()) {
    if (!autoProfile.second.isEmpty() && !skipAutoProfile_) dlg->setProfiles(autoProfile.first, autoProfile.second);
    dlg->setRequireSelection(true);   // satisfied while something is picked
  }
  updateDragArrow();
  return dlg;
}

void MainWindow::placeDialog(QWidget* dlg) {
  dlg->adjustSize();
  if (dlg->parentWidget() == viewport_ && !dlg->isWindow()) {
    // Embedded panel: right edge of the canvas, below the ViewCube.
    dlg->move(viewport_->width() - dlg->width() - 12, 150);
    dlg->raise();
    return;
  }
  // Separate tool window: upper right of the canvas, clear of the ViewCube.
  const QPoint topRight = viewport_->mapToGlobal(QPoint(viewport_->width(), 0));
  dlg->move(topRight.x() - dlg->width() - 170, topRight.y() + 16);
}

void MainWindow::showContextMenu(const QPoint& globalPos) { (void)openMarkingMenu(globalPos); }

// The right-click marking menu: a ring of the most used commands around the
// cursor and a list below, different in sketch mode and inside a command.
MarkingMenu* MainWindow::openMarkingMenu(const QPoint& globalPos) {
  using Item = MarkingMenu::Item;
  auto cmd = [this](const char* id, const QString& text = QString()) -> Item {
    const Command* c = session_.commands().find(id);
    if (!c) return {};
    const QString cid = QString::fromLatin1(id);
    return {text.isEmpty() ? qs(c->def().name) : text, icon(qs(c->def().icon)), [this, cid] { startCommand(cid); },
            !active_ && !editor_};
  };
  auto ui = [this](const QString& text, const char* iconName, std::function<void()> run, bool enabled = true) -> Item {
    return {text, icon(QString::fromLatin1(iconName)), std::move(run), enabled};
  };
  std::vector<Item> ring, list;
  if (editor_) {
    using T = SketchEditor::Tool;
    // Right-click on a curve, point or constraint acts on it (Delete,
    // Normal / Construction), as in the familiar tool.
    const bool picked = editor_->tool() == T::Select && editor_->selectAt(viewport_->mapFromGlobal(globalPos));
    auto tool = [this, &ui](const QString& text, const char* iconName, T t) {
      return ui(text, iconName, [this, t] {
        if (!editor_) return;
        editor_->setTool(t);
        syncSketchTools();
      });
    };
    ring = {tool(tr("Line"), "line", T::Line),
            ui(tr("Undo"), "undo", [this] { if (editor_) editor_->undo(); }, editor_->canUndo()),
            tool(tr("Trim"), "trim", T::Trim),
            tool(tr("Offset"), "offset", T::Offset),
            ui(tr("Finish Sketch"), "finish", [this] { QTimer::singleShot(0, this, [this] { finishSketch(); }); }),
            tool(tr("Circle"), "circle", T::Circle),
            tool(tr("Rectangle"), "rectangle", T::Rectangle),
            tool(tr("Sketch Dimension"), "dimension", T::Dimension)};
    list = {tool(tr("Arc"), "arc", T::Arc), tool(tr("Spline"), "spline", T::Spline), tool(tr("Fillet"), "sketch-fillet", T::Fillet),
            tool(tr("Mirror"), "sketch-mirror", T::Mirror),
            ui(tr("Normal / Construction"), "construction", [this] {
              if (!editor_) return;
              if (!editor_->toggleSelectedConstruction()) editor_->setConstruction(!editor_->construction());
              syncSketchTools();
            }),
            ui(tr("Look At"), "look-at", [this] { if (editor_) viewport_->lookAt(editor_->frame()); }),
            ui(tr("Cancel Sketch"), "undo", [this] { QTimer::singleShot(0, this, [this] { cancelSketch(); }); })};
    if (picked) {
      list.insert(list.begin(), ui(tr("Create Selection Set"), "select", [this] {
                    if (auto err = createSelectionSet(); !err.isEmpty()) statusBar()->showMessage(err, 4000);
                  }));
      list.insert(list.begin(), ui(tr("Delete"), "remove", [this] { if (editor_) editor_->deleteSelection(); }));
    }
  } else if (active_) {
    QPointer<CommandDialog> dlg = active_;
    ring = {ui(tr("OK"), "finish", [dlg] { if (dlg) dlg->accept(); }), {}, {}, {}, ui(tr("Cancel"), "undo", [dlg] { if (dlg) dlg->reject(); })};
  } else {
    // What the menu is for: what is selected, or else what is under the
    // cursor (it is selected first, as in the familiar tool).
    viewport_->selectUnder(viewport_->mapFromGlobal(globalPos));
    const auto subs = viewport_->selectedSubShapes();
    const QStringList bodies = viewport_->selectedBodies();
    enum class Ctx { None, Face, Edge, Body } ctx = Ctx::None;
    if (!subs.empty()) ctx = subs.front().second.ShapeType() == TopAbs_FACE ? Ctx::Face
                             : subs.front().second.ShapeType() == TopAbs_EDGE ? Ctx::Edge : Ctx::None;
    else if (!bodies.isEmpty()) ctx = Ctx::Body;
    // The feature that made the picked face or edge (its lasting name says).
    int maker = 0;
    if (ctx == Ctx::Face || ctx == Ctx::Edge) {
      const auto& [bodyName, shape] = subs.front();
      std::string n;
      if (ctx == Ctx::Face) n = kernel::faceName(shape);
      else if (const auto b = session_.document().body(bodyName.toStdString())) n = kernel::edgeName(b->shape, shape);
      if (n.size() > 1 && n[0] == 'f') maker = std::atoi(n.c_str() + 1);
    }
    Item repeat;
    if (!lastCommand_.isEmpty())
      if (const Command* c = session_.commands().find(lastCommand_.toStdString())) {
        const QString id = lastCommand_;
        repeat = {tr("Repeat %1").arg(qs(c->def().name)), icon(qs(c->def().icon)), [this, id] { startCommand(id); }};
      }
    // Over a flat face, Create Sketch sketches right on it.
    const QString facePlane = viewport_->sketchPlaneAt(viewport_->mapFromGlobal(globalPos));
    // The point of the model under the cursor, for Set Orbit Center.
    const std::optional<gp_Pnt> orbitAt = viewport_->pointAt(viewport_->mapFromGlobal(globalPos));
    ring = {repeat,
            ui(tr("Undo"), "undo", [this] { session_.undo(); }, session_.document().canUndo()),
            cmd(doc::kCmdPressPull),
            cmd(doc::kCmdHole),
            ui(tr("Create Sketch"), "sketch",
               [this, facePlane] {
                 if (facePlane.isEmpty()) beginSketch();
                 else if (startSketch(facePlane)) statusBar()->showMessage(tr("Sketching on the face."), 3000);
               }),
            cmd(doc::kCmdExtrude),
            cmd(doc::kCmdFillet),
            cmd(doc::kCmdMove)};
    list = {ui(tr("Redo"), "redo", [this] { session_.redo(); }, session_.document().canRedo()),
            ui(tr("Measure"), "measure", [this] { openMeasure(); }),
            ui(tr("Section Analysis"), "section", [this] { openSection(); }),
            ui(tr("Change Parameters"), "parameters", [this] { showParameters(); }),
            ui(tr("Fit"), "fit", [this] { viewport_->fitAll(); }),
            ui(tr("Home View"), "home", [this] { viewport_->home(); }),
            ui(tr("Set Orbit Center"), "orbit", [this, orbitAt] {
              viewport_->setOrbitCentre(orbitAt);
              statusBar()->showMessage(tr("The view now orbits around the picked point."), 4000);
            }, orbitAt.has_value()),
            ui(tr("Reset Orbit Center"), "orbit", [this] {
              viewport_->setOrbitCentre(std::nullopt);
              statusBar()->showMessage(tr("The view orbits around the middle of the design again."), 4000);
            }, viewport_->orbitCentre().has_value()),
            ui(tr("Command Search"), "select", [this] { focusSearch(); }),
            ui(tr("Create Selection Set"), "select", [this] {
              if (auto err = createSelectionSet(); !err.isEmpty()) statusBar()->showMessage(err, 4000);
            }, !viewport_->selectedBodies().isEmpty() || !viewport_->selectedSubShapes().empty())};
    // The ring and the top of the list follow the selection.
    std::vector<Item> top;
    if (maker > 0)
      if (const auto f = session_.document().feature(maker)) {
        const int id = f->id;
        const bool sketch = f->commandId == doc::kCmdSketch;
        top.push_back(ui(tr("Edit Feature: %1").arg(qs(f->name)), "history-marker", [this, id, sketch] {
          if (sketch) editSketch(id);
          else editFeature(id);
        }));
      }
    if (ctx == Ctx::Face) {
      ring[6] = cmd(doc::kCmdOffsetFace);
      top.push_back(cmd(doc::kCmdReplaceFace));
      top.push_back(cmd(doc::kCmdDraft));
      top.push_back(cmd(doc::kCmdDeleteFaces));
      top.push_back(ui(tr("Appearance"), "appearance", [this] { editAppearance(); }));
    } else if (ctx == Ctx::Edge) {
      ring[3] = cmd(doc::kCmdChamfer);
    } else if (ctx == Ctx::Body) {
      const QString body = bodies.front();
      ring[2] = cmd(doc::kCmdShell);
      ring[3] = cmd(doc::kCmdCombine);
      ring[5] = ui(tr("Appearance"), "appearance", [this] { editAppearance(); });
      top.push_back(ui(tr("Hide"), "visible", [this] { toggleSelectedVisibility(); }));
      top.push_back(isolated_.isEmpty() ? ui(tr("Isolate"), "visible", [this, body] { isolateBody(body); })
                                        : ui(tr("Unisolate"), "visible", [this] { isolateBody({}); }));
      top.push_back(ui(tr("Physical Material"), "material", [this] { editMaterial(); }));
      top.push_back(ui(tr("Properties"), "measure", [this, body] { showBodyProperties(body); }));
      top.push_back(ui(tr("Find in Timeline"), "history-marker", [this, body] {
        if (findInTimeline(body) == 0) statusBar()->showMessage(tr("No feature in the timeline changed that body."), 4000);
      }));
    } else if (isolated_.size() > 0) {
      top.push_back(ui(tr("Unisolate"), "visible", [this] { isolateBody({}); }));
    }
    list.insert(list.begin(), top.begin(), top.end());
  }
  auto* m = new MarkingMenu(std::move(ring), std::move(list), this);
  m->popupAt(globalPos);
  return m;
}

void MainWindow::showTimelineMenu(int index, const QPoint& globalPos) {
  if (index < 0) return;
  const TimelineBar::Entry& entry = timeline_->entry(index);
  const int markerPos = session_.document().historyMarker();
  const int total = static_cast<int>(session_.document().features().size());
  if (entry.kind == TimelineBar::Entry::Marker) {
    QMenu m(this);
    m.addAction(tr("Roll to End"), this, [this, total] {
      if (auto err = session_.rollHistory(total); !err.empty()) statusBar()->showMessage(qs(err), 5000);
    })->setEnabled(!active_ && markerPos < total);
    m.exec(globalPos);
    return;
  }
  if (entry.kind == TimelineBar::Entry::Group) {
    const QString g = entry.name;
    QMenu m(this);
    const bool open = !entry.collapsed;
    m.addAction(open ? tr("Collapse Group") : tr("Expand Group"), this, [this, g, open] {
      if (open) expandedGroups_.remove(g);
      else expandedGroups_.insert(g);
      refreshTimeline();
    });
    m.addAction(tr("Rename Group"), this, [this, g] {
      bool ok = false;
      const QString name = QInputDialog::getText(this, tr("Rename Group"), tr("Name:"), QLineEdit::Normal, g, &ok).trimmed();
      if (!ok || name.isEmpty() || name == g) return;
      if (auto err = session_.renameGroup(g.toStdString(), name.toStdString()); !err.empty())
        statusBar()->showMessage(qs(err), 5000);
      else if (expandedGroups_.remove(g))
        expandedGroups_.insert(name);
    });
    m.addAction(tr("Ungroup"), this, [this, g] {
      if (auto err = session_.ungroup(g.toStdString()); !err.empty()) statusBar()->showMessage(qs(err), 5000);
    });
    for (QAction* a : m.actions()) a->setEnabled(!active_ || a == m.actions().front());
    m.exec(globalPos);
    return;
  }
  const int id = entry.featureId;
  const auto f = session_.document().feature(id);
  if (!f) return;
  QMenu m(this);
  // Several features selected: Create Group, as the familiar timeline.
  std::vector<int> picked;
  for (int sid : timeline_->selectedFeatureIds()) picked.push_back(sid);
  if (picked.size() >= 2 && std::find(picked.begin(), picked.end(), id) != picked.end()) {
    m.addAction(tr("Create Group"), this, [this, picked] {
      if (auto err = session_.groupFeatures(picked); !err.empty()) statusBar()->showMessage(qs(err), 5000);
    });
    m.addSeparator();
  }
  m.addAction(tr("Edit Feature"), this, [this, id] { editFeature(id); });
  if (f->commandId == doc::kCmdInsert)
    m.addAction(tr("Update from File"), this, [this, id] {
      if (auto err = updateInsertFromFile(id); !err.isEmpty()) statusBar()->showMessage(err, 5000);
      else statusBar()->showMessage(tr("Updated from its file."), 3000);
    });
  m.addAction(tr("Rename"), this, [this, id, f] {
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("Rename"), tr("Name:"), QLineEdit::Normal, qs(f->name), &ok).trimmed();
    if (ok && !name.isEmpty() && name != qs(f->name))
      if (auto err = session_.renameFeature(id, name.toStdString()); !err.empty()) statusBar()->showMessage(qs(err), 5000);
  });
  // Features made from a sketch: open that sketch.
  if (auto s = f->inputs.find("sketch"); s != f->inputs.end())
    if (auto name = std::get_if<std::string>(&s->second); name && !name->empty())
      for (const auto& g : session_.document().features())
        if (g.commandId == doc::kCmdSketch && g.name == *name) {
          const int sid = g.id;
          m.addAction(icon(QStringLiteral("sketch")), tr("Edit Profile Sketch"), this, [this, sid] { editSketch(sid); });
          break;
        }
  m.addAction(f->suppressed ? tr("Unsuppress Feature") : tr("Suppress Feature"), this, [this, id, f] {
    if (auto err = session_.setFeatureSuppressed(id, !f->suppressed); !err.empty())
      statusBar()->showMessage(qs(err), 5000);
  });
  m.addSeparator();
  {
    // Roll the marker to just after this feature (it stays active).
    int index = 0;
    for (const auto& g : session_.document().features()) {
      ++index;
      if (g.id == id) break;
    }
    m.addAction(tr("Roll History Marker Here"), this, [this, index] {
      if (auto err = session_.rollHistory(index); !err.empty()) statusBar()->showMessage(qs(err), 5000);
    });
    if (markerPos < total)
      m.addAction(tr("Roll to End"), this, [this, total] {
        if (auto err = session_.rollHistory(total); !err.empty()) statusBar()->showMessage(qs(err), 5000);
      });
  }
  m.addSeparator();
  m.addAction(QIcon::fromTheme(QStringLiteral("edit-delete")), tr("Delete"), this, [this, id] {
    if (auto err = session_.deleteFeature(id); !err.empty()) statusBar()->showMessage(qs(err), 5000);
  });
  if (picked.size() >= 2 && std::find(picked.begin(), picked.end(), id) != picked.end()) {
    m.addAction(tr("Delete %1 Features").arg(picked.size()), this, [this, picked] {
      for (int pid : picked)
        if (auto err = session_.deleteFeature(pid); !err.empty()) {
          statusBar()->showMessage(qs(err), 5000);
          break;
        }
    });
  }
  for (QAction* a : m.actions()) a->setEnabled(!active_);
  m.exec(globalPos);
}

// ---------------------------------------------------------------------------
void MainWindow::refresh() {
  const UsedSketchesScope usedOnce(*this);
  doc::Document& d = session_.document();
  followKeptSection();   // opened, undone: the design's own section analysis
  const QString name = session_.path() ? QFileInfo(qs(session_.path()->string())).completeBaseName() : tr("Untitled");
  setWindowTitle(name + (d.isModified() ? QStringLiteral("*") : QString()) + QStringLiteral(" — Tessera"));
  const bool idle = !active_ && !d.hasOpenTransaction();
  undo_->setEnabled(editor_ ? editor_->canUndo() : idle && d.canUndo());
  redo_->setEnabled(editor_ ? editor_->canRedo() : idle && d.canRedo());
  {
    // Textured appearances (decoded again only when the design's textures change).
    static std::string decodedFrom;
    static std::map<std::string, Viewport::Texture> tex;
    if (const std::string t = d.textures(); t != decodedFrom) {
      decodedFrom = t;
      tex.clear();
      if (!t.empty())
      try {
        const auto all = nlohmann::json::parse(t);   // kept: items() refers into it
        for (const auto& [body, v] : all.items()) {
          Viewport::Texture x;
          x.image = QImage::fromData(QByteArray::fromBase64(QByteArray::fromStdString(v.value("image", std::string()))));
          x.repeat = v.value("repeat", 1.0);
          if (!x.image.isNull()) tex[body] = std::move(x);
        }
      } catch (const std::exception&) {
      }
    }
    viewport_->setTextures(tex);
  }
  if (componentColors_) {
    // Each component its own colour (bodies in no component stay as they are).
    static const char* palette[] = {"#e0533d", "#3d8ee8", "#4caf50", "#f2a93b", "#9c5fd6", "#20b2aa", "#e86fb0", "#8d6e63"};
    auto bodies = d.bodies();
    std::vector<std::string> comps;
    for (const auto& c : d.components())
      if (!c.rigid) comps.push_back(c.name);
    for (auto& b : bodies)
      if (const auto c = d.componentOfBody(b.name)) {
        const auto i = std::find(comps.begin(), comps.end(), *c) - comps.begin();
        b.color = palette[i % std::size(palette)];
        b.faceColors.clear();
      }
    viewport_->setBodies(bodies);
  } else {
    viewport_->setBodies(d.bodies());
  }
  {
    // A component active: the rest of the design faded.
    std::set<std::string> dim;
    if (const auto active = d.component(d.activeComponent()); active && !editor_)
      for (const auto& b : d.bodies())
        if (std::find(active->bodies.begin(), active->bodies.end(), b.name) == active->bodies.end()) dim.insert(b.name);
    viewport_->setDimmedBodies(dim);
  }
  {
    // Canvases: centred at (x, y) on their plane, turned and maybe mirrored.
    std::vector<Viewport::CanvasView> views;
    for (const auto& c : d.canvases()) {
      Viewport::CanvasView v;
      v.name = qs(c.name);
      v.image = QImage::fromData(QByteArray::fromBase64(QByteArray::fromStdString(c.image)));
      if (v.image.isNull()) continue;
      if (c.flip) v.image = v.image.flipped(Qt::Horizontal);
      try {
        gp_Ax3 plane = d.planeFrame(c.plane);
        // A decal sits on its face as the body is now.
        if (!c.face.empty())
          if (const auto f = decalFrame(c.face)) plane = *f;
        const gp_Pnt centre = sketch::toWorld(plane, c.x, c.y);
        gp_Dir right = plane.XDirection().Rotated(gp_Ax1(centre, plane.Direction()), c.angle);
        v.frame = gp_Ax3(centre, plane.Direction(), right);
      } catch (const std::exception&) {
        continue;
      }
      v.width = c.width;
      v.height = c.width * v.image.height() / std::max(1, v.image.width());
      if (!c.face.empty())
        if (const auto w = decalWrap(c.face, c.x, c.y, v.width, v.height)) {
          v.wrapFace = w->face;
          v.uvOrigin[0] = w->origin[0];
          v.uvOrigin[1] = w->origin[1];
          v.uvRepeat[0] = w->repeat[0];
          v.uvRepeat[1] = w->repeat[1];
        }
      v.opacity = c.opacity;
      v.visible = !hiddenCanvases_.contains(v.name);
      views.push_back(std::move(v));
    }
    viewport_->setCanvases(std::move(views));
  }
  if (unitsLabel_) unitsLabel_->setText(tr("Units: %1").arg(qs(d.lengthUnit())));

  std::vector<SketchDisplay> sketches;
  for (const auto& rec : d.sketches()) {
    SketchDisplay sd;
    sd.name = rec.name;
    sd.visible = sketchVisible(rec.name) && !(editor_ && editor_->name().toStdString() == rec.name);
    if (sd.visible) {
      try {
        sd.frame = d.planeFrame(rec.plane, rec.offset);
        const auto s = sketch::Sketch::fromJson(rec.data);
        // Fully defined curves apart from the rest, as the familiar tool
        // shows them (the solver says which are fixed).
        sketch::Sketch solvedCopy = s;
        const auto solved = sketch::solve(solvedCopy);
        TopoDS_Compound freeC, fixedC;
        BRep_Builder bb;
        bb.MakeCompound(freeC);
        bb.MakeCompound(fixedC);
        bool anyFixed = false;
        for (int i = 0; i < static_cast<int>(s.entities.size()); ++i) {
          if (s.entities[i].construction) continue;
          const TopoDS_Shape e = sketch::curve(s, sd.frame, i);
          if (e.IsNull()) continue;
          const bool fixed = solved.ok && i < static_cast<int>(solved.entityFixed.size()) && solved.entityFixed[i];
          bb.Add(fixed ? fixedC : freeC, e);
          anyFixed = anyFixed || fixed;
        }
        for (int i = 0; i < static_cast<int>(s.texts.size()); ++i)
          if (const TopoDS_Shape t = sketch::textShape(s, sd.frame, i); !t.IsNull())
            for (TopExp_Explorer x(t, TopAbs_EDGE); x.More(); x.Next()) bb.Add(freeC, x.Current());
        sd.curves = freeC;
        if (anyFixed) sd.fixedCurves = fixedC;
        sd.construction = sketch::curves(s, sd.frame, true);
        sd.profiles = cachedProfiles(s, sd.frame);
      } catch (const std::exception&) {
        sd.visible = false;
      }
    }
    sketches.push_back(std::move(sd));
  }
  viewport_->setSketches(std::move(sketches));
  std::vector<std::pair<std::string, gp_Ax3>> planes;
  for (const auto& pl : d.planes()) {
    auto vis = constructionVisibility_.find(pl.name);
    if (vis != constructionVisibility_.end() && !vis->second) continue;
    try {
      planes.emplace_back(pl.name, d.planeFrame(pl.name));
    } catch (const std::exception&) {
    }
  }
  viewport_->setConstructionPlanes(planes);
  {
    std::vector<std::pair<std::string, gp_Ax1>> axes;
    std::vector<std::pair<std::string, gp_Pnt>> points;
    auto shown = [&](const std::string& n) {
      auto vis = constructionVisibility_.find(n);
      return vis == constructionVisibility_.end() || vis->second;
    };
    for (const auto& a : d.axes())
      if (shown(a.name)) axes.emplace_back(a.name, a.axis);
    for (const auto& p : d.points())
      if (shown(p.name)) points.emplace_back(p.name, p.point);
    viewport_->setConstructionAxesPoints(axes, points);
    std::vector<std::pair<std::string, gp_Ax3>> origins;
    for (const auto& o : doc::jointOriginFrames(d))
      if (shown(o.name)) origins.emplace_back(o.name, o.frame);
    viewport_->setJointOrigins(origins);
  }
  refreshBrowser(name);
  refreshTimeline();
  updateProfilePicking();   // profiles stay clickable with no command running
}

// Right-click in the Browser: Create Sketch on a plane, Edit Sketch, and
// Show / Hide (V) for anything with a visibility box.
void MainWindow::showBrowserMenu(const QPoint& pos) {
  QTreeWidgetItem* it = browser_->itemAt(pos);
  if (!it) return;
  if (!it->isSelected()) browser_->setCurrentItem(it);   // a right-click inside the selection keeps it
  QMenu m(this);
  m.setObjectName(QStringLiteral("browserMenu"));
  QString planeSpec = it->data(0, kOriginRole).toString();
  if (planeSpec.isEmpty()) {
    const QString name = it->data(0, kPlaneRole).toString();
    if (!name.isEmpty() && session_.document().plane(name.toStdString())) planeSpec = name;
  }
  if (!planeSpec.isEmpty() && !editor_ && !active_) {
    QAction* a = m.addAction(icon(QStringLiteral("sketch")), tr("Create Sketch"));
    a->setObjectName(QStringLiteral("browserCreateSketch"));
    connect(a, &QAction::triggered, this, [this, planeSpec] {
      if (startSketch(planeSpec)) statusBar()->showMessage(tr("Sketching on %1.").arg(planeSpec), 3000);
    });
  }
  if (const QString drawing = it->data(0, kDrawingRole).toString(); !drawing.isEmpty()) {
    m.addAction(icon(QStringLiteral("drawing")), tr("Open Drawing"), this, [this, drawing] { openDrawing(drawing); });
    QAction* del = m.addAction(QIcon::fromTheme(QStringLiteral("edit-delete")), tr("Delete Drawing"), this, [this, drawing] {
      for (auto* w : findChildren<DrawingWindow*>())
        if (w->drawingName() == drawing) {
          w->disconnect(this);   // closing it must not keep it again
          w->close();
        }
      auto all = drawings();
      std::erase_if(all, [&](const auto& d) { return d.first == drawing; });
      if (auto err = setDrawings(all); !err.isEmpty()) statusBar()->showMessage(err, 5000);
    });
    del->setObjectName(QStringLiteral("browserDeleteDrawing"));
  }
  if (const QString canvas = it->data(0, kCanvasRole).toString(); !canvas.isEmpty()) {
    QAction* edit = m.addAction(icon(QStringLiteral("image")), tr("Edit Canvas"), this, [this, canvas] { editCanvas(canvas); });
    edit->setObjectName(QStringLiteral("browserEditCanvas"));
    edit->setEnabled(!active_ && !editor_);
    m.addAction(QIcon::fromTheme(QStringLiteral("edit-delete")), tr("Delete"), this, [this, canvas] {
      if (auto err = session_.removeCanvas(canvas.toStdString()); !err.empty()) statusBar()->showMessage(qs(err), 5000);
    })->setEnabled(!active_ && !editor_);
  }
  if (const QString set = it->data(0, kSelectionSetRole).toString(); !set.isEmpty()) {
    QAction* sel = m.addAction(icon(QStringLiteral("select")), tr("Select"), this, [this, set] { selectSelectionSet(set); });
    sel->setObjectName(QStringLiteral("browserSelectSet"));
    m.addAction(QIcon::fromTheme(QStringLiteral("edit-delete")), tr("Delete"), this, [this, set] {
      try {
        const auto all = nlohmann::json::parse(session_.document().selectionSets());
        nlohmann::json sets = nlohmann::json::array();
        for (const auto& s : all)
          if (qs(s.value("name", std::string())) != set) sets.push_back(s);
        if (auto err = session_.setSelectionSets(sets.empty() ? std::string() : sets.dump()); !err.empty())
          statusBar()->showMessage(qs(err), 5000);
      } catch (const std::exception&) {
      }
    });
  }
  // Activate Component (or the design itself again, from its root).
  if (!it->parent() && !session_.document().activeComponent().empty()) {
    QAction* a = m.addAction(tr("Activate"), this, [this] {
      if (auto err = session_.activateComponent({}); !err.empty()) statusBar()->showMessage(qs(err), 5000);
    });
    a->setObjectName(QStringLiteral("browserActivateRoot"));
    a->setEnabled(!active_ && !editor_);
  }
  if (const QString comp = it->data(0, kComponentRole).toString(); !comp.isEmpty()) {
    const bool isActive = session_.document().activeComponent() == comp.toStdString();
    QAction* act = m.addAction(isActive ? tr("Deactivate") : tr("Activate Component"), this, [this, comp, isActive] {
      if (auto err = session_.activateComponent(isActive ? std::string() : comp.toStdString()); !err.empty())
        statusBar()->showMessage(qs(err), 5000);
      else if (!isActive)
        statusBar()->showMessage(tr("%1 is active: new bodies go into it.").arg(comp), 4000);
    });
    act->setObjectName(QStringLiteral("browserActivate"));
    act->setEnabled(!active_ && !editor_);
    const bool grounded = session_.document().isGrounded(comp.toStdString());
    // Its bodies written out as a design of their own (to open, change or
    // insert elsewhere as a linked component).
    QAction* saveOut = m.addAction(tr("Save Copy As Design…"), this, [this, comp] {
      const QString path = QFileDialog::getSaveFileName(this, tr("Save Copy As Design"), comp + QStringLiteral(".tsr"),
                                                        tr("Tessera designs (*.tsr)"));
      if (path.isEmpty()) return;
      if (auto err = saveComponentAs(comp, path); !err.isEmpty()) statusBar()->showMessage(err, 6000);
      else statusBar()->showMessage(tr("%1 saved as %2.").arg(comp, QFileInfo(path).fileName()), 5000);
    });
    saveOut->setObjectName(QStringLiteral("browserSaveComponent"));
    // Copy, then Paste New: an independent copy in a component of its own.
    QAction* copyComp = m.addAction(QIcon::fromTheme(QStringLiteral("edit-copy")), tr("Copy"), this, [this, comp] {
      componentClipboard_ = comp;
      statusBar()->showMessage(tr("%1 copied: Paste New makes an independent copy.").arg(comp), 4000);
    });
    copyComp->setObjectName(QStringLiteral("browserCopyComponent"));
    QAction* g = m.addAction(grounded ? tr("Unground from Parent") : tr("Ground to Parent"), this, [this, comp, grounded] {
      if (auto err = session_.setGrounded(comp.toStdString(), !grounded); !err.empty())
        statusBar()->showMessage(qs(err), 5000);
    });
    g->setObjectName(QStringLiteral("browserGround"));
    g->setEnabled(!active_ && !editor_);
    // A component inserted from a file: read that file again.
    for (const auto& f : session_.document().features()) {
      const auto c = f.inputs.find("component");
      if (f.commandId != doc::kCmdInsert || c == f.inputs.end() || qs(std::get<std::string>(c->second)) != comp) continue;
      const int id = f.id;
      QAction* up = m.addAction(tr("Update from File"), this, [this, id] {
        if (auto err = updateInsertFromFile(id); !err.isEmpty()) statusBar()->showMessage(err, 5000);
        else statusBar()->showMessage(tr("Updated from its file."), 3000);
      });
      up->setObjectName(QStringLiteral("browserUpdateInsert"));
      // Its own file: opened in a window of its own to change it (saved
      // there, this design follows), or the link broken (it stays as it is).
      const QString source = [&] {
        const auto s = f.inputs.find("source");
        return s == f.inputs.end() ? QString() : qs(std::get<std::string>(s->second));
      }();
      if (!source.isEmpty()) {
        up->setEnabled(QFileInfo::exists(source) && !active_ && !editor_);
        QAction* open = m.addAction(tr("Open Design"), this, [this, source] {
          if (!QProcess::startDetached(QCoreApplication::applicationFilePath(), {source}))
            statusBar()->showMessage(tr("Could not open %1").arg(source), 5000);
          else
            statusBar()->showMessage(tr("%1 opened in a window of its own: save it there and this design follows.")
                                         .arg(QFileInfo(source).fileName()), 6000);
        });
        open->setObjectName(QStringLiteral("browserOpenLinked"));
        open->setEnabled(QFileInfo::exists(source));
        QAction* unlink = m.addAction(tr("Break Link"), this, [this, id] {
          if (auto err = session_.editFeature(id, {{"source", std::string()}}); !err.empty())
            statusBar()->showMessage(qs(err), 5000);
          else
            statusBar()->showMessage(tr("Link broken: the component no longer follows its file."), 4000);
        });
        unlink->setObjectName(QStringLiteral("browserBreakLink"));
        unlink->setEnabled(!active_ && !editor_);
      }
      up->setEnabled(!active_ && !editor_);
    }
  }
  // Paste New: on the design, the Components folder or any component, once one is copied.
  if (!componentClipboard_.isEmpty() && session_.document().component(componentClipboard_.toStdString()) &&
      (!it->parent() || it->data(0, kComponentsFolderRole).toBool() || !it->data(0, kComponentRole).toString().isEmpty())) {
    QAction* paste = m.addAction(QIcon::fromTheme(QStringLiteral("edit-paste")), tr("Paste New"), this, [this] {
      if (auto err = pasteNewComponent(); !err.isEmpty()) statusBar()->showMessage(err, 5000);
    });
    paste->setObjectName(QStringLiteral("browserPasteNew"));
    paste->setEnabled(!active_ && !editor_);
  }
  if (it->data(0, kViewsFolderRole).toBool() && !active_) {
    QAction* a = m.addAction(icon(QStringLiteral("look-at")), tr("New Named View"));
    a->setObjectName(QStringLiteral("browserNewView"));
    connect(a, &QAction::triggered, this, [this] { newNamedView(); });
  }
  if (const QString view = it->data(0, kViewRole).toString(); !view.isEmpty()) {
    QAction* go = m.addAction(tr("Go To"), this, [this, view] { goToNamedView(view); });
    go->setObjectName(QStringLiteral("browserGoToView"));
    if (it->flags() & Qt::ItemIsEditable) {
      QAction* ren = m.addAction(tr("Rename"), this, [this, it] { browser_->editItem(it, 0); });
      ren->setObjectName(QStringLiteral("browserRenameView"));
      QAction* del = m.addAction(QIcon::fromTheme(QStringLiteral("edit-delete")), tr("Delete"), this, [this, view] {
        if (auto err = session_.deleteNamedView(view.toStdString()); !err.empty()) statusBar()->showMessage(qs(err), 5000);
      });
      del->setObjectName(QStringLiteral("browserDeleteView"));
      del->setEnabled(!active_);
    }
  }
  const QString sketch = it->data(0, kSketchRole).toString();
  if (!sketch.isEmpty() && !editor_ && !active_)
    for (const auto& f : session_.document().features())
      if (f.commandId == doc::kCmdSketch && qs(f.name) == sketch) {
        const int id = f.id;
        m.addAction(icon(QStringLiteral("sketch")), tr("Edit Sketch"), this, [this, id] { editSketch(id); });
        m.addAction(icon(QStringLiteral("export")), tr("Save As DXF…"), this, [this, sketch] { saveSketchDxf(sketch); });
        break;
      }
  // Isolate: only this body shown; Unisolate brings the others back as they were.
  if (const QString body = it->data(0, kBodyRole).toString(); !body.isEmpty()) {
    if (isolated_.isEmpty()) {
      QAction* iso = m.addAction(tr("Isolate"), this, [this, body] { isolateBody(body); });
      iso->setObjectName(QStringLiteral("browserIsolate"));
    } else {
      QAction* un = m.addAction(tr("Unisolate"), this, [this] { isolateBody({}); });
      un->setObjectName(QStringLiteral("browserUnisolate"));
    }
    m.addAction(tr("Opacity…"), this, [this, body] {
      bool ok = false;
      const int pct = QInputDialog::getInt(this, tr("Opacity Control"), tr("Opacity (%):"),
                                           static_cast<int>(std::lround(viewport_->bodyOpacity(body) * 100)), 5, 100, 5, &ok);
      if (ok) viewport_->setBodyOpacity(body, pct / 100.0);
    });
    QAction* props = m.addAction(tr("Properties"), this, [this, body] { showBodyProperties(body); });
    props->setObjectName(QStringLiteral("browserProperties"));
    m.addAction(icon(QStringLiteral("history-marker")), tr("Find in Timeline"), this, [this, body] {
      if (findInTimeline(body) == 0) statusBar()->showMessage(tr("No feature in the timeline changed that body."), 4000);
    });
    // Texture: an image laid over the body's faces (an appearance).
    if (!editor_ && !active_) {
      const std::string name = body.toStdString();
      m.addAction(icon(QStringLiteral("appearance")), tr("Texture…"), this, [this, name] {
        const QString f = QFileDialog::getOpenFileName(this, tr("Texture"), QString(),
                                                       tr("Images (*.png *.jpg *.jpeg *.bmp)"));
        if (f.isEmpty()) return;
        QFile file(f);
        if (!file.open(QIODevice::ReadOnly) || QImage::fromData(file.readAll()).isNull()) {
          statusBar()->showMessage(tr("Could not read %1 as an image").arg(f), 5000);
          return;
        }
        file.seek(0);
        bool ok = false;
        const double repeat = QInputDialog::getDouble(this, tr("Texture"), tr("Times across each face:"), 1.0, 0.01, 1000, 2, &ok);
        if (!ok) return;
        if (auto err = session_.setBodyTexture(name, file.readAll().toBase64().toStdString(), repeat); !err.empty())
          statusBar()->showMessage(qs(err), 5000);
      });
      if (session_.document().textures().find("\"" + name + "\"") != std::string::npos)
        m.addAction(tr("Remove Texture"), this, [this, name] { (void)session_.setBodyTexture(name, {}); });
    }
  }
  if (it->flags() & Qt::ItemIsUserCheckable) {
    const bool shown = it->checkState(0) == Qt::Checked;
    QAction* a = m.addAction(shown ? tr("Hide\tV") : tr("Show\tV"));
    connect(a, &QAction::triggered, this, [it, shown] { it->setCheckState(0, shown ? Qt::Unchecked : Qt::Checked); });
  }
  if (m.isEmpty()) return;
  m.exec(browser_->viewport()->mapToGlobal(pos));
}

// Shows only `body` (the others hidden, their visibility remembered); an
// empty name puts every body back as it was.
void MainWindow::isolateBody(const QString& body) {
  if (body.isEmpty()) {
    for (auto it = isolated_.begin(); it != isolated_.end(); ++it) viewport_->setBodyVisible(it.key(), it.value());
    isolated_.clear();
  } else {
    if (isolated_.isEmpty())
      for (const auto& b : session_.document().bodies()) {
        const QString n = qs(b.name);
        isolated_[n] = viewport_->isBodyVisible(n);
      }
    for (const auto& b : session_.document().bodies()) viewport_->setBodyVisible(qs(b.name), qs(b.name) == body);
  }
  refresh();   // the Browser's boxes follow
}

// Selection Sets: what is selected now kept under a name, and selected again.
QString MainWindow::createSelectionSet() {
  nlohmann::json items = nlohmann::json::array();
  if (editor_) {   // in a sketch: its selected curves
    // By the curve's tag, which stays with it when other curves are deleted.
    for (int i : editor_->selectedCurves())
      items.push_back("sketch:" + editor_->name().toStdString() + "|#" + std::to_string(editor_->curveTag(i)) + "|" +
                      std::to_string(i));
    if (items.empty()) return tr("Select sketch curves first.");
    return addSelectionSet(items);
  }
  const auto subs = viewport_->selectedSubShapes();
  // A body counts as itself only when none of its faces / edges is what is picked.
  QStringList bodies;
  for (const QString& b : viewport_->selectedBodies())
    if (std::none_of(subs.begin(), subs.end(), [&](const auto& s) { return s.first == b; })) bodies << b;
  // Components picked in the Browser: kept as components (their bodies then).
  QStringList comps;
  for (QTreeWidgetItem* it : browser_->selectedItems())
    if (const QString c = it->data(0, kComponentRole).toString(); !c.isEmpty() && !comps.contains(c)) comps << c;
  if (bodies.isEmpty() && subs.empty() && comps.isEmpty()) return tr("Select bodies, components, faces or edges first.");
  for (const QString& c : comps) items.push_back("component:" + c.toStdString());
  for (const QString& b : bodies) items.push_back(b.toStdString());
  for (const auto& [body, s] : subs) {
    const auto b = session_.document().body(body.toStdString());
    if (!b) continue;
    try {
      if (s.ShapeType() == TopAbs_FACE)
        items.push_back(b->name + "|face|" + kernel::completeFaceReferences(b->shape, kernel::faceReference(b->shape, s)));
      else if (s.ShapeType() == TopAbs_EDGE)
        items.push_back(b->name + "|edge|" + kernel::completeEdgeReferences(b->shape, kernel::edgeReference(b->shape, s)));
      else if (s.ShapeType() == TopAbs_VERTEX)
        items.push_back(b->name + "|vertex|" + kernel::vertexReference(s));
    } catch (const std::exception&) {
    }
  }
  return addSelectionSet(items);
}

QString MainWindow::addSelectionSet(const nlohmann::json& items) {
  nlohmann::json sets = nlohmann::json::array();
  try {
    if (!session_.document().selectionSets().empty()) sets = nlohmann::json::parse(session_.document().selectionSets());
  } catch (const std::exception&) {
  }
  std::string name;
  for (int n = 1;; ++n) {
    name = "Selection Set " + std::to_string(n);
    if (std::none_of(sets.begin(), sets.end(), [&](const nlohmann::json& s) { return s.value("name", std::string()) == name; }))
      break;
  }
  sets.push_back({{"name", name}, {"items", items}});
  if (auto err = session_.setSelectionSets(sets.dump()); !err.empty()) return qs(err);
  statusBar()->showMessage(tr("%1 made.").arg(qs(name)), 3000);
  return {};
}

int MainWindow::selectSelectionSet(const QString& name) {
  // Sketch curves: that sketch opened (if it is not the one being edited)
  // with them selected.
  QString sketchName;
  // Each curve by its tag and its number when the set was made (tag 0: a
  // set made before tags, by number only).
  std::vector<std::pair<int, int>> named;
  try {
    for (const auto& set : nlohmann::json::parse(session_.document().selectionSets())) {
      if (qs(set.value("name", std::string())) != name) continue;
      for (const auto& item : set.value("items", nlohmann::json::array())) {
        const std::string spec = item.get<std::string>();
        if (spec.rfind("sketch:", 0) != 0) continue;
        const auto bar = spec.rfind('|');
        if (bar == std::string::npos) continue;
        if (const auto hash = spec.find("|#"); hash != std::string::npos && hash < bar) {
          sketchName = qs(spec.substr(7, hash - 7));
          named.emplace_back(std::atoi(spec.c_str() + hash + 2), std::atoi(spec.c_str() + bar + 1));
        } else {
          sketchName = qs(spec.substr(7, bar - 7));
          named.emplace_back(0, std::atoi(spec.c_str() + bar + 1));
        }
      }
    }
  } catch (const std::exception&) {
  }
  if (!sketchName.isEmpty()) {
    if (editor_ && editor_->name() != sketchName) {
      statusBar()->showMessage(tr("%1 is in %2: finish this sketch first.").arg(name, sketchName), 4000);
      return 0;
    }
    if (!editor_) {
      int id = -1;
      for (const auto& f : session_.document().features())
        if (f.commandId == doc::kCmdSketch && qs(f.name) == sketchName) id = f.id;
      if (id < 0 || !editSketch(id)) return 0;
    }
    std::vector<int> curves;
    for (const auto& [tag, n] : named) {
      // A tag the sketch never kept (it was cancelled after the set was
      // made): the curve's number then, as nothing was saved since.
      const int i = tag > 0 && editor_->curveTagIssued(tag) ? editor_->curveOfTag(tag) : n;
      if (i >= 0) curves.push_back(i);
    }
    const int found = editor_->selectCurves(curves);
    if (found < static_cast<int>(named.size()))
      statusBar()->showMessage(tr("%1: %2 of its %3 curves are left.").arg(name).arg(found).arg(named.size()), 4000);
    return found;
  }
  if (editor_) return 0;
  const auto [bodies, subs] = selectionSetItems(name);
  return viewport_->selectItems(bodies, subs);
}

std::pair<QStringList, std::vector<std::pair<QString, TopoDS_Shape>>> MainWindow::selectionSetItems(const QString& name) const {
  nlohmann::json sets;
  QStringList bodies;
  std::vector<std::pair<QString, TopoDS_Shape>> subs;
  try {
    sets = nlohmann::json::parse(session_.document().selectionSets());
  } catch (const std::exception&) {
    return {bodies, subs};
  }
  for (const auto& set : sets) {
    if (qs(set.value("name", std::string())) != name) continue;
    for (const auto& item : set.value("items", nlohmann::json::array())) {
      const std::string spec = item.get<std::string>();
      if (spec.rfind("component:", 0) == 0) {
        if (const auto c = session_.document().component(spec.substr(10)))
          for (const auto& b : c->bodies)
            if (!bodies.contains(qs(b))) bodies << qs(b);
        continue;
      }
      const auto bar1 = spec.find('|');
      if (bar1 == std::string::npos) {
        bodies << qs(spec);
        continue;
      }
      const auto bar2 = spec.find('|', bar1 + 1);
      const auto b = session_.document().body(spec.substr(0, bar1));
      if (!b || bar2 == std::string::npos) continue;
      const std::string kind = spec.substr(bar1 + 1, bar2 - bar1 - 1), ref = spec.substr(bar2 + 1);
      try {
        std::vector<TopoDS_Shape> found = kind == "face"   ? kernel::resolveFaces(b->shape, ref)
                                          : kind == "edge" ? kernel::resolveEdges(b->shape, ref)
                                                           : kernel::resolveVertices(b->shape, ref);
        for (const auto& f : found) subs.emplace_back(qs(b->name), f);
      } catch (const std::exception&) {
      }
    }
  }
  return {bodies, subs};
}

void MainWindow::goToNamedView(const QString& name) {
  if (name == QStringLiteral("TOP")) return viewport_->glideTo(V3d_TypeOfOrientation_Zup_Top);
  if (name == QStringLiteral("FRONT")) return viewport_->glideTo(V3d_TypeOfOrientation_Zup_Front);
  if (name == QStringLiteral("RIGHT")) return viewport_->glideTo(V3d_TypeOfOrientation_Zup_Right);
  if (name == QStringLiteral("HOME")) return viewport_->glideTo(V3d_TypeOfOrientation_Zup_AxoRight);
  for (const auto& v : session_.document().namedViews())
    if (qs(v.name) == name) {
      Viewport::ViewCamera c;
      c.eye = gp_Pnt(v.eye[0], v.eye[1], v.eye[2]);
      c.target = gp_Pnt(v.target[0], v.target[1], v.target[2]);
      c.up = gp_Dir(v.up[0], v.up[1], v.up[2]);
      c.size = v.size;
      viewport_->glideTo(c);
      return;
    }
}

// Saves the current camera as the next free "Named View N".
void MainWindow::newNamedView() {
  const auto existing = session_.document().namedViews();
  QString name;
  for (int n = 1;; ++n) {
    name = tr("Named View %1").arg(n);
    bool taken = false;
    for (const auto& v : existing) taken = taken || qs(v.name) == name;
    if (!taken) break;
  }
  const Viewport::ViewCamera c = viewport_->camera();
  doc::NamedView v;
  v.name = name.toStdString();
  for (int i = 0; i < 3; ++i) {
    v.eye[i] = c.eye.Coord(i + 1);
    v.target[i] = c.target.Coord(i + 1);
    v.up[i] = c.up.Coord(i + 1);
  }
  v.size = c.size;
  namedViewsOpen_ = true;
  if (auto err = session_.addNamedView(v); !err.empty()) statusBar()->showMessage(qs(err), 5000);
  else statusBar()->showMessage(tr("Saved the view as %1.").arg(name), 3000);
}

// V: shows or hides what is selected (bodies in the canvas, else the
// Browser's current item).
void MainWindow::toggleSelectedVisibility() {
  const QStringList bodies = viewport_->selectedBodies();
  if (!bodies.isEmpty()) {
    for (const QString& b : bodies) viewport_->setBodyVisible(b, !viewport_->isBodyVisible(b));
    viewport_->clearSelection();
    refresh();
    return;
  }
  QTreeWidgetItem* it = browser_->currentItem();
  if (it && (it->flags() & Qt::ItemIsUserCheckable))
    it->setCheckState(0, it->checkState(0) == Qt::Checked ? Qt::Unchecked : Qt::Checked);
}

void MainWindow::refreshBrowser(const QString& docName) {
  const UsedSketchesScope usedOnce(*this);
  const QSignalBlocker block(browser_);
  doc::Document& d = session_.document();
  browser_->clear();
  auto* root = new QTreeWidgetItem(browser_, {docName});
  root->setIcon(0, QIcon::fromTheme(QStringLiteral("document-edit")));

  auto* settings = new QTreeWidgetItem(root, {tr("Document Settings")});
  settings->setIcon(0, icon(QStringLiteral("preferences")));
  auto* units = new QTreeWidgetItem(settings, {tr("Units: %1").arg(qs(d.lengthUnit()))});
  units->setIcon(0, icon(QStringLiteral("units")));
  units->setData(0, kUnitsRole, true);
  units->setToolTip(0, tr("Click to change the design's units"));
  settings->setExpanded(true);

  // Named Views: the four standard ones, then the design's own (renamable).
  auto* views = new QTreeWidgetItem(root, {tr("Named Views")});
  views->setIcon(0, icon(QStringLiteral("look-at")));
  views->setData(0, kViewsFolderRole, true);
  views->setToolTip(0, tr("Double-click a view to go to it; right-click to save the current one"));
  for (const char* fixed : {"TOP", "FRONT", "RIGHT", "HOME"}) {
    auto* it = new QTreeWidgetItem(views, {QString::fromLatin1(fixed)});
    it->setIcon(0, icon(QString::fromLatin1(fixed) == QStringLiteral("HOME") ? QStringLiteral("home")
                                                                              : QStringLiteral("look-at")));
    it->setData(0, kViewRole, QString::fromLatin1(fixed));
  }
  for (const auto& v : d.namedViews()) {
    auto* it = new QTreeWidgetItem(views, {qs(v.name)});
    it->setIcon(0, icon(QStringLiteral("look-at")));
    it->setData(0, kViewRole, qs(v.name));
    it->setFlags(it->flags() | Qt::ItemIsEditable);   // click again (or F2) to rename
  }
  views->setExpanded(namedViewsOpen_);
  if (section_.active) {
    auto* analysis = new QTreeWidgetItem(root, {tr("Analysis")});
    analysis->setIcon(0, icon(QStringLiteral("section")));
    auto* sec = new QTreeWidgetItem(analysis, {tr("Section Analysis")});
    sec->setIcon(0, icon(QStringLiteral("section")));
    sec->setData(0, kAnalysisRole, true);
    sec->setFlags(sec->flags() | Qt::ItemIsUserCheckable);
    sec->setCheckState(0, section_.visible ? Qt::Checked : Qt::Unchecked);
    sec->setToolTip(0, tr("Double-click to edit"));
    analysis->setExpanded(true);
  }

  auto* origin = new QTreeWidgetItem(root, {tr("Origin")});
  origin->setIcon(0, QIcon::fromTheme(QStringLiteral("crosshairs")));
  for (const char* o : {"O", "X", "Y", "Z", "XY", "XZ", "YZ"}) {
    auto* it = new QTreeWidgetItem(origin, {QString::fromLatin1(o)});
    if (std::strlen(o) == 2) {
      it->setData(0, kOriginRole, QString::fromLatin1(o));
      it->setIcon(0, icon(QStringLiteral("plane")));
      it->setToolTip(0, tr("Right-click > Create Sketch"));
    } else {
      it->setIcon(0, icon(std::strlen(o) == 1 && o[0] == 'O' ? QStringLiteral("point") : QStringLiteral("axis")));
      if (o[0] != 'O') {
        it->setData(0, kOriginAxisRole, QString::fromLatin1(o));
        it->setToolTip(0, tr("Click while a command asks for an axis"));
      }
    }
  }

  // The design's own bodies: one in a component is listed under it, not here
  // too (as in the familiar Browser).
  const auto bodies = d.bodies();
  const auto rootBodies = std::count_if(bodies.begin(), bodies.end(),
                                        [&](const auto& b) { return !d.componentOfBody(b.name); });
  auto* bodiesItem = new QTreeWidgetItem(root, {tr("Bodies (%1)").arg(rootBodies)});
  bodiesItem->setIcon(0, icon(QStringLiteral("box")));
  // The volumes for the tooltips, kept from the last refresh while a body's
  // shape is the same (working them out again for every body on every change
  // was most of the cost of an edit in a design of many bodies).
  std::map<std::string, std::pair<TopoDS_Shape, double>> volumes;
  for (const auto& b : bodies) {
    const QString n = qs(b.name);
    auto known = bodyVolumes_.find(b.name);
    const double v = known != bodyVolumes_.end() && known->second.first.IsEqual(b.shape)
                         ? known->second.second
                         : kernel::massProperties(b.shape).volume * 1000.0; // cm³ -> mm³
    volumes[b.name] = {b.shape, v};
    if (d.componentOfBody(b.name)) continue;
    auto* it = new QTreeWidgetItem(bodiesItem, {qs(b.display)});
    it->setFlags(it->flags() | Qt::ItemIsEditable);   // click again (or F2) to rename
    it->setToolTip(0, tr("Volume %1 mm³").arg(v, 0, 'g', 6));
    it->setData(0, kBodyRole, n);
    it->setFlags(it->flags() | Qt::ItemIsUserCheckable);
    it->setCheckState(0, viewport_->isBodyVisible(n) ? Qt::Checked : Qt::Unchecked);
  }
  bodyVolumes_ = std::move(volumes);

  // What each component owns besides its bodies: the sketches and the
  // construction geometry made while it was active (as in the familiar
  // Browser, they are listed under it, not with the design's own).
  std::map<std::string, std::string> ownerOf;   // sketch / plane / axis / point name -> component
  for (const auto& f : d.features())
    if (!f.component.empty() && d.component(f.component)) {
      if (f.commandId == doc::kCmdSketch) ownerOf[f.name] = f.component;
      else if (f.commandId.rfind("tsr.construct.", 0) == 0)
        if (const auto it = f.inputs.find("name"); it != f.inputs.end())
          if (const auto* n = std::get_if<std::string>(&it->second); n && !n->empty()) ownerOf[*n] = f.component;
    }
  auto addSketchItem = [this](QTreeWidgetItem* parent, const doc::SketchRecord& s) {
    const QString n = qs(s.name);
    auto* it = new QTreeWidgetItem(parent, {n});
    it->setFlags(it->flags() | Qt::ItemIsEditable);
    // Fully defined sketches show a lock, as in the familiar Browser.
    // Solved once per version of the sketch, not on every refresh.
    const size_t key = std::hash<std::string>{}(s.data) ^ s.data.size();
    bool locked = false;
    if (auto known = sketchLocked_.find(s.name); known != sketchLocked_.end() && known->second.first == key) {
      locked = known->second.second;
    } else {
      try {
        auto sketchCopy = sketch::Sketch::fromJson(s.data);
        const auto r = sketch::solve(sketchCopy);
        locked = r.ok && r.dof == 0 && !sketchCopy.entities.empty();
      } catch (const std::exception&) {
      }
      sketchLocked_[s.name] = {key, locked};
    }
    it->setIcon(0, icon(locked ? QStringLiteral("sketch-locked") : QStringLiteral("sketch")));
    it->setData(0, kSketchLockedRole, locked);
    it->setToolTip(0, locked ? tr("Fully defined. Double-click to edit") : tr("Double-click to edit"));
    it->setData(0, kSketchRole, n);
    it->setFlags(it->flags() | Qt::ItemIsUserCheckable);
    it->setCheckState(0, sketchVisible(s.name) ? Qt::Checked : Qt::Unchecked);
  };
  auto addConstructionItem = [this](QTreeWidgetItem* parent, const std::string& name, const char* iconName) {
    const QString n = qs(name);
    auto* it = new QTreeWidgetItem(parent, {n});
    it->setIcon(0, icon(QString::fromLatin1(iconName)));
    it->setData(0, kPlaneRole, n);
    it->setFlags(it->flags() | Qt::ItemIsUserCheckable);
    const auto vis = constructionVisibility_.find(name);
    it->setCheckState(0, vis == constructionVisibility_.end() || vis->second ? Qt::Checked : Qt::Unchecked);
  };
  std::vector<std::pair<std::string, const char*>> cons;
  for (const auto& pl : d.planes()) cons.emplace_back(pl.name, "plane");
  for (const auto& a : d.axes()) cons.emplace_back(a.name, "axis");
  for (const auto& p : d.points()) cons.emplace_back(p.name, "point");

  // Rigid Groups are listed with the joints, as in the familiar Browser.
  auto comps = d.components();
  std::vector<doc::Component> groups;
  for (const auto& c : comps)
    if (c.rigid) groups.push_back(c);
  std::erase_if(comps, [](const doc::Component& c) { return c.rigid; });
  if (!comps.empty()) {
    auto* folder = new QTreeWidgetItem(root, {tr("Components (%1)").arg(comps.size())});
    folder->setIcon(0, icon(QStringLiteral("component")));
    folder->setData(0, kComponentsFolderRole, true);
    addActivateRadio(root, QString(), d.activeComponent().empty());
    for (const auto& c : comps) {
      const bool grounded = d.isGrounded(c.name);
      const bool isActive = d.activeComponent() == c.name;
      QString label = qs(c.name);
      // Linked to a design file of its own (Insert Design): marked so.
      QString linkedFile;
      for (const auto& f : d.features())
        if (f.commandId == doc::kCmdInsert)
          if (const auto ci = f.inputs.find("component"), si = f.inputs.find("source");
              ci != f.inputs.end() && si != f.inputs.end() && std::get<std::string>(ci->second) == c.name &&
              !std::get<std::string>(si->second).empty())
            linkedFile = qs(std::get<std::string>(si->second));
      if (!linkedFile.isEmpty()) label += QStringLiteral("  \u2197");   // an arrow: it lives in a file of its own
      if (grounded) label += tr("  (grounded)");
      if (isActive) label = QStringLiteral("\u25C9 ") + label;   // the active one: a filled radio mark
      auto* it = new QTreeWidgetItem(folder, {label});
      it->setIcon(0, icon(QStringLiteral("component")));
      it->setData(0, kComponentRole, qs(c.name));
      addActivateRadio(it, qs(c.name), isActive);
      if (isActive) {
        QFont f = it->font(0);
        f.setBold(true);
        it->setFont(0, f);
        it->setToolTip(0, tr("Active: new bodies go into it. Double-click the design's name to go back."));
      }
      if (grounded) it->setToolTip(0, tr("Grounded: joints move the other part"));
      if (!linkedFile.isEmpty())
        it->setToolTip(0, tr("Linked to %1: it follows that file. Right-click: Open Design, Break Link.").arg(linkedFile));
      for (const auto& b : c.bodies) {
        auto* bi = new QTreeWidgetItem(it, {qs(b)});
        bi->setIcon(0, icon(QStringLiteral("body")));
      }
      for (const auto& sr : d.sketches())
        if (auto o = ownerOf.find(sr.name); o != ownerOf.end() && o->second == c.name) addSketchItem(it, sr);
      for (const auto& [name, iconName] : cons)
        if (auto o = ownerOf.find(name); o != ownerOf.end() && o->second == c.name) addConstructionItem(it, name, iconName);
      it->setExpanded(true);
    }
    folder->setExpanded(true);
  }
  {
    std::vector<std::pair<int, std::string>> joints;
    for (const auto& f : d.features())
      if (f.commandId == doc::kCmdJoint || f.commandId == doc::kCmdAsBuiltJoint) joints.emplace_back(f.id, f.name);
    if (!joints.empty() || !groups.empty()) {
      auto* folder = new QTreeWidgetItem(root, {tr("Joints (%1)").arg(joints.size() + groups.size())});
      folder->setIcon(0, icon(QStringLiteral("joint")));
      for (const auto& [id, name] : joints) {
        auto* it = new QTreeWidgetItem(folder, {qs(name)});
        it->setIcon(0, icon(QStringLiteral("joint")));
      }
      for (const auto& g : groups) {
        QStringList members;
        for (const auto& m : g.bodies) members << qs(m);
        auto* it = new QTreeWidgetItem(folder, {qs(g.name)});
        it->setIcon(0, icon(QStringLiteral("rigid")));
        it->setToolTip(0, tr("Rigid Group: %1 move together").arg(members.join(QStringLiteral(", "))));
      }
      folder->setExpanded(true);
    }
  }

  if (const auto drawn = drawings(); !drawn.empty()) {
    auto* folder = new QTreeWidgetItem(root, {tr("Drawings (%1)").arg(drawn.size())});
    folder->setIcon(0, icon(QStringLiteral("drawing")));
    for (const auto& [name, state] : drawn) {
      auto* it = new QTreeWidgetItem(folder, {name});
      it->setIcon(0, icon(QStringLiteral("drawing")));
      it->setData(0, kDrawingRole, name);
      it->setToolTip(0, tr("Double-click to open; right-click to delete"));
    }
    folder->setExpanded(true);
  }
  if (const auto canvases = d.canvases(); !canvases.empty()) {
    auto* folder = new QTreeWidgetItem(root, {tr("Canvases (%1)").arg(canvases.size())});
    folder->setIcon(0, icon(QStringLiteral("image")));
    for (const auto& c : canvases) {
      auto* it = new QTreeWidgetItem(folder, {qs(c.name)});
      it->setIcon(0, icon(QStringLiteral("image")));
      it->setData(0, kCanvasRole, qs(c.name));
      it->setFlags(it->flags() | Qt::ItemIsUserCheckable);
      it->setCheckState(0, hiddenCanvases_.contains(qs(c.name)) ? Qt::Unchecked : Qt::Checked);
      it->setToolTip(0, tr("Reference image on %1; right-click to edit").arg(qs(c.plane)));
    }
    folder->setExpanded(true);
  }
  try {
    const auto sets = nlohmann::json::parse(d.selectionSets().empty() ? std::string("[]") : d.selectionSets());
    if (!sets.empty()) {
      auto* folder = new QTreeWidgetItem(root, {tr("Selection Sets (%1)").arg(sets.size())});
      folder->setIcon(0, icon(QStringLiteral("select")));
      for (const auto& set : sets) {
        auto* it = new QTreeWidgetItem(folder, {qs(set.value("name", std::string()))});
        it->setIcon(0, icon(QStringLiteral("select")));
        it->setData(0, kSelectionSetRole, qs(set.value("name", std::string())));
        it->setToolTip(0, tr("%n item(s); click to select them again", nullptr,
                             static_cast<int>(set.value("items", nlohmann::json::array()).size())));
      }
      folder->setExpanded(true);
    }
  } catch (const std::exception&) {
  }
  // The design's own sketches and construction geometry (a component's are under it).
  std::vector<doc::SketchRecord> sketches;
  for (const auto& sr : d.sketches())
    if (!ownerOf.count(sr.name)) sketches.push_back(sr);
  if (!sketches.empty()) {
    auto* sk = new QTreeWidgetItem(root, {tr("Sketches (%1)").arg(sketches.size())});
    sk->setIcon(0, icon(QStringLiteral("sketch")));
    for (const auto& sr : sketches) addSketchItem(sk, sr);
    sk->setExpanded(true);
  }

  // Construction: planes, axes and points, each with a visibility box.
  std::erase_if(cons, [&](const auto& c) { return ownerOf.count(c.first) > 0; });
  if (!cons.empty()) {
    auto* folder = new QTreeWidgetItem(root, {tr("Construction (%1)").arg(cons.size())});
    folder->setIcon(0, icon(QStringLiteral("plane")));
    for (const auto& [name, iconName] : cons) addConstructionItem(folder, name, iconName);
    folder->setExpanded(true);
  }

  auto* params = new QTreeWidgetItem(root, {tr("User Parameters")});
  params->setIcon(0, icon(QStringLiteral("parameters")));
  params->setData(0, kParametersRole, true);
  params->setToolTip(0, tr("Double-click to change parameters"));
  for (const auto& p : d.userParameters()) {
    auto* it = new QTreeWidgetItem(params, {qs(p.name + " = " + p.expression)});
    it->setData(0, kParametersRole, true);
    it->setToolTip(0, qs(p.comment.empty() ? p.unit : p.comment));
  }

  root->setExpanded(true);
  bodiesItem->setExpanded(true);
  params->setExpanded(true);
}

// The timeline after moving the entries `indices` to before entry `slot`:
// feature order and where the marker is; refused (and the bar restored) if a
// feature would break.
void MainWindow::applyTimelineMove(const QList<int>& indices, int slot) {
  std::vector<int> rest, moved;
  for (int i = 0; i < timeline_->count(); ++i) (indices.contains(i) ? moved : rest).push_back(i);
  int at = 0;   // where the moved block goes among the rest
  for (int i : rest)
    if (i < slot) ++at;
  std::vector<int> rows = rest;
  rows.insert(rows.begin() + at, moved.begin(), moved.end());
  std::vector<int> order;
  int marker = -1;
  for (int i : rows) {
    const TimelineBar::Entry& e = timeline_->entry(i);
    if (e.kind == TimelineBar::Entry::Marker) marker = static_cast<int>(order.size());
    else if (e.kind == TimelineBar::Entry::Feature) order.push_back(e.featureId);
    else if (e.collapsed)   // a collapsed group moves all its features
      for (int id : e.members) order.push_back(id);
  }
  if (marker < 0) marker = static_cast<int>(order.size());
  std::vector<int> current;
  for (const auto& f : session_.document().features()) current.push_back(f.id);
  if (order == current && marker == session_.document().historyMarker()) return;
  if (active_ || editor_) {
    statusBar()->showMessage(tr("Finish the current command first."), 4000);
    refresh();
    return;
  }
  if (const auto err = session_.setTimeline(order, marker); !err.empty()) {
    statusBar()->showMessage(qs(err), 6000);
    refresh();   // the bar goes back to the timeline as it is
  }
}

// Hovering a feature in the timeline shows what it made or changed in the canvas.
void MainWindow::timelineHover(int featureId) {
  TopoDS_Shape shape;
  const auto f = featureId ? session_.document().feature(featureId) : std::nullopt;
  if (f && !f->rolledBack && !f->suppressed && !session_.document().hasOpenTransaction()) {
    const doc::Document::FeatureEffect* e = nullptr;
    try {
      e = session_.document().featureEffect(featureId);
    } catch (...) {
    }
    if (e) {
      BRep_Builder b;
      TopoDS_Compound c;
      b.MakeCompound(c);
      int n = 0;
      // The solids it added or cut (an extrude's tool), else the bodies as it left them.
      for (const auto& t : e->tools)
        if (!t.shape.IsNull()) {
          b.Add(c, t.shape);
          ++n;
        }
      if (n == 0)
        for (const auto& [body, change] : e->bodies)
          if (!change.second.IsNull()) {
            b.Add(c, change.second);
            ++n;
          }
      if (n) shape = c;
    }
  }
  viewport_->showFeatureHighlight(shape);
}

void MainWindow::setTimelinePlaying(bool on) {
  if (on == playTimer_->isActive()) {
    if (playButton_->isChecked() != on) {
      QSignalBlocker block(playButton_);
      playButton_->setChecked(on);
    }
    return;
  }
  if (on) {
    if (active_ || editor_ || session_.document().features().empty()) {
      QSignalBlocker block(playButton_);
      playButton_->setChecked(false);
      return;
    }
    if (auto err = session_.beginHistoryScrub(); !err.empty()) {
      statusBar()->showMessage(qs(err), 4000);
      QSignalBlocker block(playButton_);
      playButton_->setChecked(false);
      return;
    }
    // From the start (or from where the marker is, if it is not at the end).
    if (session_.document().historyMarker() >= static_cast<int>(session_.document().features().size()))
      (void)session_.scrubHistory(0);
    playTimer_->start();
  } else {
    playTimer_->stop();
    if (session_.historyScrubbing()) session_.endHistoryScrub(true);
  }
  QSignalBlocker block(playButton_);
  playButton_->setChecked(on);
  playButton_->setText(on ? QStringLiteral("⏸") : QStringLiteral("▶"));
  playButton_->setToolTip(on ? tr("Pause") : tr("Play"));
}

void MainWindow::refreshTimeline() {
  const auto features = session_.document().features();
  const int marker = session_.document().historyMarker();
  std::vector<TimelineBar::Entry> entries;
  auto addMarker = [&] {
    TimelineBar::Entry m;
    m.kind = TimelineBar::Entry::Marker;
    m.name = tr("History Marker");
    m.tooltip = tr("<b>History marker</b><br>Drag it to roll the design back and forward; "
                   "features made then go in here.");
    entries.push_back(m);
  };
  // Groups: a folder before their first feature; collapsed, it stands for
  // them all (unless the history marker is inside the group).
  const auto groups = session_.document().timelineGroups();
  std::map<int, size_t> groupOf;
  for (size_t g = 0; g < groups.size(); ++g)
    for (int id : groups[g].features) groupOf[id] = g;
  std::map<int, int> position;
  for (int i = 0; i < static_cast<int>(features.size()); ++i) position[features[i].id] = i;
  std::set<int> hidden;
  int index = 0;
  for (const auto& f : features) {
    if (index++ == marker) addMarker();
    const auto gi = groupOf.find(f.id);
    if (gi != groupOf.end() && groups[gi->second].features.front() == f.id) {
      const auto& g = groups[gi->second];
      const QString name = qs(g.name);
      const int first = position[g.features.front()], last = position[g.features.back()];
      const bool markerInside = marker > first && marker <= last;
      TimelineBar::Entry ge;
      ge.kind = TimelineBar::Entry::Group;
      ge.name = name;
      ge.icon = icon(QStringLiteral("group"));
      ge.collapsed = !expandedGroups_.contains(name) && !markerInside;
      QStringList names;
      bool anyError = false;
      for (int id : g.features) {
        ge.members << id;
        if (const auto m = session_.document().feature(id)) {
          names << qs(m->name).toHtmlEscaped();
          anyError = anyError || (!m->error.empty() && !m->rolledBack);
        }
      }
      ge.error = ge.collapsed && anyError;
      ge.rolledBack = position[g.features.front()] >= marker;
      ge.tooltip = tr("<b>%1</b> (group of %2)<br>%3<br><i>Double-click to %4; drag to move them all</i>")
                       .arg(name.toHtmlEscaped())
                       .arg(g.features.size())
                       .arg(names.join(QStringLiteral(", ")))
                       .arg(ge.collapsed ? tr("expand") : tr("collapse"));
      entries.push_back(ge);
      if (ge.collapsed)
        for (int id : g.features) hidden.insert(id);
    }
    if (hidden.count(f.id)) continue;
    TimelineBar::Entry e;
    e.featureId = f.id;
    e.name = qs(f.name);
    e.icon = icon(commandIcon(session_, f.commandId));
    if (gi != groupOf.end()) e.group = qs(groups[gi->second].name);
    e.rolledBack = f.rolledBack;
    e.suppressed = f.suppressed;
    e.error = !f.error.empty() && !f.rolledBack;
    QString tip = QStringLiteral("<b>%1</b>").arg(e.name.toHtmlEscaped());
    if (f.rolledBack) tip += tr("<br>Rolled back (after the history marker)");
    if (f.suppressed) tip += tr("<br>Suppressed");
    if (e.error) tip += QStringLiteral("<br><span style='color:#c0392b'>%1</span>").arg(qs(f.error).toHtmlEscaped());
    e.warning = !e.error && !f.rolledBack && !f.warning.empty();
    if (e.warning) tip += QStringLiteral("<br><span style='color:#b8860b'>%1</span>").arg(qs(f.warning).toHtmlEscaped());
    if (const double ms = session_.document().featureTime(f.id); ms >= 0 && !f.rolledBack && !f.suppressed)
      tip += tr("<br>Built in %1").arg(ms < 1000 ? tr("%1 ms").arg(ms, 0, 'f', ms < 10 ? 1 : 0) : tr("%1 s").arg(ms / 1000, 0, 'f', 2));
    tip += tr("<br><i>Double-click to edit; drag to move</i>");
    e.tooltip = tip;
    entries.push_back(e);
  }
  if (marker >= static_cast<int>(features.size())) addMarker();
  // While the marker is dragged the design is mid-transaction: what each
  // feature uses is not needed then (no feature can be dragged meanwhile).
  std::map<int, std::set<int>> uses;
  if (!session_.document().hasOpenTransaction()) uses = session_.featureUses();
  timeline_->setEntries(std::move(entries), std::move(uses));
}

// ---------------------------------------------------------------------------
bool MainWindow::maybeSave() {
  if (!session_.document().isModified()) return true;
  const auto r = QMessageBox::question(this, tr("Tessera"), tr("Save changes to this design?"),
                                       QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
  if (r == QMessageBox::Cancel) return false;
  if (r == QMessageBox::Discard) return true;
  return session_.path() ? saveTo(qs(session_.path()->string())) : saveAs();
}

// Insert DXF / SVG: the drawing becomes a new sketch on a plane picked from a
// list (the origin planes and construction planes).
void MainWindow::insertDxf(bool svg) {
  if (editor_ || active_) {
    statusBar()->showMessage(tr("Finish the current command first."), 3000);
    return;
  }
  const QString title = svg ? tr("Insert SVG") : tr("Insert DXF");
  const QString path = QFileDialog::getOpenFileName(this, title, QString(),
                                                    svg ? tr("SVG drawing (*.svg)") : tr("DXF drawing (*.dxf)"));
  if (path.isEmpty()) return;
  QStringList planes = {QStringLiteral("XY"), QStringLiteral("XZ"), QStringLiteral("YZ")};
  for (const auto& p : session_.document().planes()) planes << qs(p.name);
  bool ok = false;
  const QString plane = QInputDialog::getItem(this, title, tr("Sketch plane:"), planes, 0, false, &ok);
  if (!ok) return;
  try {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) throw std::runtime_error("cannot read " + path.toStdString());
    const std::string data = f.readAll().toStdString();
    const sketch::Sketch s = svg ? sketch::fromSvg(data) : sketch::fromDxf(data);
    Inputs in{{"plane", plane.toStdString()}, {"data", s.toJson()}};
    if (auto err = session_.run(doc::kCmdSketch, in); !err.empty()) throw std::runtime_error(err);
    viewport_->fitAll();
  } catch (const std::exception& e) {
    QMessageBox::critical(this, title, QString::fromStdString(e.what()));
  }
}

void MainWindow::saveSketchDxf(const QString& name) {
  const auto rec = session_.document().sketch(name.toStdString());
  if (!rec) return;
  QString path = QFileDialog::getSaveFileName(this, tr("Save Sketch As DXF"), name + QStringLiteral(".dxf"),
                                              tr("DXF drawing (*.dxf)"));
  if (path.isEmpty()) return;
  if (!path.endsWith(QStringLiteral(".dxf"), Qt::CaseInsensitive)) path += QStringLiteral(".dxf");
  try {
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) throw std::runtime_error("cannot write " + path.toStdString());
    f.write(QByteArray::fromStdString(sketch::toDxf(sketch::Sketch::fromJson(rec->data))));
    statusBar()->showMessage(tr("Saved %1").arg(path), 3000);
  } catch (const std::exception& e) {
    QMessageBox::critical(this, tr("Save failed"), QString::fromStdString(e.what()));
  }
}

// Recent designs: newest first, at most ten, kept in the settings.
void MainWindow::noteRecent(const QString& path) {
  QSettings st;
  QStringList list = st.value(QStringLiteral("files/recent")).toStringList();
  const QString abs = QFileInfo(path).absoluteFilePath();
  list.removeAll(abs);
  list.prepend(abs);
  while (list.size() > 10) list.removeLast();
  st.setValue(QStringLiteral("files/recent"), list);
}

void MainWindow::fillRecentMenu(QMenu* menu) {
  menu->clear();
  const QStringList list = QSettings().value(QStringLiteral("files/recent")).toStringList();
  for (const QString& p : list) {
    if (!QFileInfo::exists(p)) continue;
    QAction* a = menu->addAction(QFileInfo(p).fileName(), this, [this, p] { openPath(p); });
    a->setToolTip(p);
    a->setStatusTip(p);
  }
  if (menu->isEmpty()) menu->addAction(tr("(none yet)"))->setEnabled(false);
  else {
    menu->addSeparator();
    menu->addAction(tr("Clear List"), this, [] { QSettings().remove(QStringLiteral("files/recent")); });
  }
}

void MainWindow::openPath(const QString& path) {
  if (!maybeSave()) return;
  try {
    session_.open(path.toStdString());
    applyViewState();
    noteRecent(path);
    viewport_->fitAll();
  } catch (const std::exception& e) {
    QMessageBox::critical(this, tr("Open failed"), QString::fromStdString(e.what()));
  }
}

bool MainWindow::saveAs() {
  QString path = QFileDialog::getSaveFileName(this, tr("Save Design"), QString(), kFilter);
  if (path.isEmpty()) return false;
  if (!path.endsWith(QStringLiteral(".tsr"), Qt::CaseInsensitive)) path += QStringLiteral(".tsr");
  return saveTo(path);
}

bool MainWindow::saveTo(const QString& path) {
  // An open drawing is kept with the design as it stands.
  for (auto* d : findChildren<DrawingWindow*>()) keepDrawing(d->drawingName(), d->state());
  keepViewState();
  try {
    session_.save(path.toStdString());
    removeRecovery();   // saved: the autosaved copy is not needed
    noteRecent(path);
    statusBar()->showMessage(tr("Saved %1").arg(path), 3000);
    return true;
  } catch (const std::exception& e) {
    QMessageBox::critical(this, tr("Save failed"), QString::fromStdString(e.what()));
    return false;
  }
}

QDialog* MainWindow::showBodyProperties(const QString& name) {
  const auto b = session_.document().body(name.toStdString());
  if (!b) return nullptr;
  auto* d = new QDialog(this);
  d->setObjectName(QStringLiteral("bodyProperties"));
  d->setAttribute(Qt::WA_DeleteOnClose);
  d->setWindowTitle(tr("Properties — %1").arg(qs(b->display)));
  auto* form = new QFormLayout(d);
  auto row = [&](const QString& label, const QString& value) {
    auto* v = new QLabel(value);
    v->setTextInteractionFlags(Qt::TextSelectableByMouse);
    v->setObjectName(QStringLiteral("prop_") + label);
    form->addRow(label, v);
  };
  const auto mp = kernel::massProperties(b->shape);
  const auto box = kernel::boundingBox(b->shape);
  const auto topo = kernel::topologyCounts(b->shape);
  const Unit u = lengthUnit();
  const QString sym = qs(std::string(unitSymbol(u)));
  const double k = fromInternal(1.0, u);   // cm -> the design's unit
  auto num = [](double v) { return QString::number(v, 'g', 6); };
  row(tr("Body"), qs(b->display));
  const auto mat = session_.document().material(b->material);
  row(tr("Material"), b->material.empty() ? tr("(none)") : qs(b->material));
  if (mat) {
    row(tr("Density"), QStringLiteral("%1 g/cm³").arg(num(mat->density)));
    row(tr("Mass"), QStringLiteral("%1 g").arg(num(mp.volume * mat->density)));
  }
  row(tr("Volume"), QStringLiteral("%1 %2³").arg(num(mp.volume * k * k * k), sym));
  row(tr("Area"), QStringLiteral("%1 %2²").arg(num(mp.area * k * k), sym));
  row(tr("Center of Mass"), QStringLiteral("%1, %2, %3 %4")
                                .arg(num(mp.centerOfMass.x * k), num(mp.centerOfMass.y * k), num(mp.centerOfMass.z * k), sym));
  row(tr("Bounding Box"), QStringLiteral("%1 × %2 × %3 %4")
                              .arg(num((box.max.x - box.min.x) * k), num((box.max.y - box.min.y) * k),
                                   num((box.max.z - box.min.z) * k), sym));
  row(tr("Faces / Edges / Vertices"),
      QStringLiteral("%1 / %2 / %3").arg(topo.faces).arg(topo.edges).arg(topo.vertices));
  if (mat && mat->youngs > 0) row(tr("Young's Modulus"), QStringLiteral("%1 GPa").arg(num(mat->youngs)));
  if (mat && mat->yield > 0) row(tr("Yield Strength"), QStringLiteral("%1 MPa").arg(num(mat->yield)));
  auto* close = new QDialogButtonBox(QDialogButtonBox::Close);
  connect(close, &QDialogButtonBox::rejected, d, &QDialog::close);
  form->addRow(close);
  d->show();
  return d;
}

int MainWindow::findInTimeline(const QString& body) {
  // The last feature whose effect touched the body.
  const auto all = session_.document().features();
  int found = 0;
  for (auto it = all.rbegin(); it != all.rend() && !found; ++it) {
    const auto* e = session_.document().featureEffect(it->id);
    if (e && e->bodies.count(body.toStdString())) found = it->id;
  }
  if (!found) return 0;
  timeline_->selectFeature(found);
  return found;
}

void MainWindow::keepViewState() {
  nlohmann::json bodies = nlohmann::json::array(), canvases = nlohmann::json::array();
  for (const auto& b : session_.document().bodies())
    if (!viewport_->isBodyVisible(qs(b.name))) bodies.push_back(b.name);
  for (const QString& c : hiddenCanvases_) canvases.push_back(c.toStdString());
  nlohmann::json opacity = nlohmann::json::object();
  for (const auto& b : session_.document().bodies())
    if (const double o = viewport_->bodyOpacity(qs(b.name)); o < 1) opacity[b.name] = o;
  const std::string json = bodies.empty() && canvases.empty() && opacity.empty()
                               ? std::string()
                               : nlohmann::json{{"hiddenBodies", bodies}, {"hiddenCanvases", canvases},
                                                {"opacity", opacity}}.dump();
  (void)session_.setViewState(json);
}

void MainWindow::applyViewState() {
  std::set<std::string> hidden;
  std::map<std::string, double> opacity;
  hiddenCanvases_.clear();
  try {
    if (const std::string v = session_.document().viewState(); !v.empty()) {
      const auto j = nlohmann::json::parse(v);
      for (const auto& b : j.value("hiddenBodies", nlohmann::json::array())) hidden.insert(b.get<std::string>());
      for (const auto& c : j.value("hiddenCanvases", nlohmann::json::array())) hiddenCanvases_.insert(qs(c.get<std::string>()));
      const auto ops = j.value("opacity", nlohmann::json::object());   // kept: items() refers into it
      for (const auto& [b, o] : ops.items()) opacity[b] = o.get<double>();
    }
  } catch (const std::exception&) {
  }
  for (const auto& b : session_.document().bodies()) {
    viewport_->setBodyVisible(qs(b.name), !hidden.count(b.name));
    viewport_->setBodyOpacity(qs(b.name), opacity.count(b.name) ? opacity[b.name] : 1.0);
  }
  refresh();
}

void MainWindow::openFile() {
  if (!maybeSave()) return;
  const QString path = QFileDialog::getOpenFileName(this, tr("Open Design"), QString(), kFilter);
  if (path.isEmpty()) return;
  try {
    session_.open(path.toStdString());
    applyViewState();
    noteRecent(path);
    viewport_->fitAll();
  } catch (const std::exception& e) {
    QMessageBox::critical(this, tr("Open failed"), QString::fromStdString(e.what()));
  }
}

void MainWindow::runScript() {
  const QString path = QFileDialog::getOpenFileName(this, tr("Run Script"), QString(), tr("Python (*.py)"));
  if (path.isEmpty()) return;
  const auto r = python_.runScript(path.toStdString());
  if (!r.ok)
    QMessageBox::warning(this, tr("Script failed"), QString::fromStdString(r.output + r.error));
  else if (!r.output.empty())
    QMessageBox::information(this, tr("Script output"), QString::fromStdString(r.output));
}

void MainWindow::closeEvent(QCloseEvent* e) {
  if (editor_) cancelSketch();
  if (active_) active_->reject();
  if (maybeSave()) {
    removeRecovery();   // closed on purpose: nothing to recover
    e->accept();
  } else {
    e->ignore();
  }
}

// ---------------------------------------------------------------------------
// Autosave and recovery: while the design has unsaved changes, a copy is
// written every few minutes to ~/.local/share/tessera/recovery (one file per
// running Tessera). Saving or closing removes it; a copy left by a Tessera
// that did not close (a crash, a power cut) is offered at the next start.

QString MainWindow::recoveryDir() {
  const QByteArray x = qgetenv("XDG_DATA_HOME");
  const QString base = !x.isEmpty() ? QString::fromLocal8Bit(x) : QDir::homePath() + QStringLiteral("/.local/share");
  return base + QStringLiteral("/tessera/recovery");
}

void MainWindow::enableAutosave(bool offer) {
  recoveryFile_ = recoveryDir() + QStringLiteral("/%1.tsr").arg(QCoreApplication::applicationPid());
  if (!autosave_) {
    autosave_ = new QTimer(this);
    connect(autosave_, &QTimer::timeout, this, [this] { autosaveNow(); });
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this] {
      if (!session_.document().isModified()) removeRecovery();
    });
  }
  const int minutes = QSettings().value(QStringLiteral("autosave/minutes"), 3).toInt();
  if (minutes > 0) autosave_->start(minutes * 60 * 1000);
  else autosave_->stop();
  if (offer) QTimer::singleShot(300, this, [this] { offerRecovery(); });
}

void MainWindow::autosaveNow() {
  if (recoveryFile_.isEmpty() || editor_ || active_ || session_.document().hasOpenTransaction()) return;
  if (!session_.document().isModified()) {   // saved, new or just opened: no copy to keep
    removeRecovery();
    return;
  }
  QDir().mkpath(recoveryDir());
  try {
    session_.saveCopy(recoveryFile_.toStdString());
    QFile meta(QString(recoveryFile_).replace(QStringLiteral(".tsr"), QStringLiteral(".json")));
    if (meta.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
      const QString original = session_.path() ? qs(session_.path()->string()) : QString();
      meta.write(QJsonDocument(QJsonObject{{QStringLiteral("file"), original},
                                           {QStringLiteral("time"), QDateTime::currentDateTime().toString(Qt::ISODate)}})
                     .toJson());
    }
  } catch (const std::exception& e) {
    statusBar()->showMessage(tr("Autosave failed: %1").arg(qs(e.what())), 5000);
  }
}

void MainWindow::removeRecovery() {
  if (recoveryFile_.isEmpty()) return;
  QFile::remove(recoveryFile_);
  QFile::remove(QString(recoveryFile_).replace(QStringLiteral(".tsr"), QStringLiteral(".json")));
}

void MainWindow::offerRecovery() {
  QDir dir(recoveryDir());
  struct Found {
    QString tsr, original;
    QDateTime time;
  };
  std::vector<Found> found;
  for (const QFileInfo& fi : dir.entryInfoList({QStringLiteral("*.tsr")}, QDir::Files)) {
    const QString pid = fi.completeBaseName();
    if (pid == QString::number(QCoreApplication::applicationPid())) continue;
    if (QFileInfo::exists(QStringLiteral("/proc/") + pid)) continue;   // that Tessera is still running
    QFile meta(fi.absolutePath() + QLatin1Char('/') + pid + QStringLiteral(".json"));
    QJsonObject o;
    if (meta.open(QIODevice::ReadOnly)) o = QJsonDocument::fromJson(meta.readAll()).object();
    found.push_back({fi.absoluteFilePath(), o.value(QStringLiteral("file")).toString(),
                     QDateTime::fromString(o.value(QStringLiteral("time")).toString(), Qt::ISODate)});
  }
  if (found.empty()) return;
  std::sort(found.begin(), found.end(), [](const Found& a, const Found& b) { return a.time > b.time; });
  auto forget = [](const Found& f) {
    QFile::remove(f.tsr);
    QFile::remove(QString(f.tsr).replace(QStringLiteral(".tsr"), QStringLiteral(".json")));
  };
  const Found& newest = found.front();
  const QString name = newest.original.isEmpty() ? tr("an unsaved design") : QFileInfo(newest.original).fileName();
  QMessageBox box(QMessageBox::Question, tr("Recover Design"),
                  tr("Tessera closed without saving %1 (autosaved %2).\nOpen the recovered copy?")
                      .arg(name, newest.time.isValid() ? newest.time.toString(QStringLiteral("yyyy-MM-dd hh:mm")) : tr("earlier")),
                  QMessageBox::NoButton, this);
  QPushButton* open = box.addButton(tr("Open Recovered"), QMessageBox::AcceptRole);
  QPushButton* discard = box.addButton(tr("Discard"), QMessageBox::DestructiveRole);
  box.addButton(tr("Later"), QMessageBox::RejectRole);
  box.exec();
  if (box.clickedButton() == static_cast<QAbstractButton*>(discard)) {
    forget(newest);
  } else if (box.clickedButton() == static_cast<QAbstractButton*>(open)) {
    if (!maybeSave()) return;
    try {
      session_.open(newest.tsr.toStdString());
      applyViewState();
      // Save goes where the design came from (or asks, for an unsaved one).
      session_.setPath(newest.original.isEmpty() ? std::nullopt
                                                 : std::optional<std::filesystem::path>(newest.original.toStdString()));
      session_.document().markModified();
      forget(newest);
      viewport_->fitAll();
      refresh();
      statusBar()->showMessage(tr("Recovered %1: save it to keep it.").arg(name), 8000);
    } catch (const std::exception& e) {
      QMessageBox::warning(this, tr("Recover Design"), qs(e.what()));
    }
  }
}

} // namespace tsr::app

namespace tsr::app {

// File > New Drawing from Design: the visible bodies on a sheet.
std::vector<std::pair<QString, QString>> MainWindow::drawings() const {
  std::vector<std::pair<QString, QString>> out;
  const std::string kept = session_.document().drawing();
  if (kept.empty()) return out;
  try {
    const auto j = nlohmann::json::parse(kept);
    if (j.is_object() && j.contains("drawings")) {
      for (const auto& d : j["drawings"]) out.emplace_back(qs(d.value("name", std::string())), qs(d.value("state", std::string())));
      return out;
    }
  } catch (const std::exception&) {
  }
  out.emplace_back(QStringLiteral("Drawing1"), qs(kept));   // a design from before: its one drawing
  return out;
}

QString MainWindow::setDrawings(const std::vector<std::pair<QString, QString>>& all) {
  nlohmann::json list = nlohmann::json::array();
  for (const auto& [n, st] : all) list.push_back({{"name", n.toStdString()}, {"state", st.toStdString()}});
  return qs(session_.setDrawing(all.empty() ? std::string() : nlohmann::json{{"drawings", list}}.dump()));
}

void MainWindow::keepDrawing(const QString& name, const QString& state) {
  auto all = drawings();
  auto it = std::find_if(all.begin(), all.end(), [&](const auto& d) { return d.first == name; });
  if (it != all.end()) it->second = state;
  else all.emplace_back(name, state);
  if (auto err = setDrawings(all); !err.isEmpty()) statusBar()->showMessage(err, 5000);
}

DrawingWindow* MainWindow::openDrawing(const QString& wanted) {
  std::vector<DrawingWindow::Source> bodies;
  for (const auto& b : session_.document().bodies())
    if (viewport_->isBodyVisible(QString::fromStdString(b.name))) {
      const auto comp = session_.document().componentOfBody(b.name);
      bodies.push_back({QString::fromStdString(b.display), b.shape, comp ? qs(*comp) : QString(), qs(b.material)});
    }
  const QString name =
      session_.path() ? QFileInfo(QString::fromStdString(session_.path()->string())).completeBaseName() : tr("Untitled");
  auto* w = new DrawingWindow(std::move(bodies), name, QString::fromStdString(session_.document().lengthUnit()), this);
  // A drawing kept with the design comes back; a new one gets the next free
  // name and is kept at once. Closing it keeps it again.
  QString drawingName = wanted;
  const auto all = drawings();
  if (drawingName.isEmpty()) {
    for (int i = 1;; ++i) {
      drawingName = QStringLiteral("Drawing%1").arg(i);
      if (std::none_of(all.begin(), all.end(), [&](const auto& d) { return d.first == drawingName; })) break;
    }
  } else if (const auto it = std::find_if(all.begin(), all.end(), [&](const auto& d) { return d.first == drawingName; });
             it != all.end() && !it->second.isEmpty()) {
    w->restore(it->second);
  }
  w->setDrawingName(drawingName);
  keepDrawing(drawingName, w->state());
  connect(w, &DrawingWindow::closing, this, [this, drawingName](const QString& state) { keepDrawing(drawingName, state); });
  w->show();
  return w;
}

}  // namespace tsr::app
