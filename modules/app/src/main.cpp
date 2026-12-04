#include "CommandDialog.h"
#include "MainWindow.h"
#include "TimelineBar.h"

#include <BRepAlgoAPI_Section.hxx>
#include <gp_Pln.hxx>
#include "DrawingWindow.h"
#include <QFileInfo>
#include <QTemporaryDir>
#include <QPushButton>
#include <QTableWidget>
#include "MarkingMenu.h"
#include "ParametersDialog.h"
#include "SketchEditor.h"
#include "SketchPalette.h"
#include "Theme.h"
#include "Viewport.h"

#include <QBuffer>
#include <Bnd_Box.hxx>
#include <BRepBndLib.hxx>
#include <TopoDS.hxx>
#include <QSlider>
#include <QDialog>
#include "tsr/doc/DocCommands.h"
#include "tsr/kernel/Kernel.h"

#include <QAbstractItemView>
#include <QAbstractButton>
#include <QApplication>
#include <QRadioButton>
#include <memory>
#include <QSettings>
#include "Icons.h"
#include <QImage>
#include <QMenu>
#include <QToolTip>
#include <QAbstractSlider>
#include <QAbstractSpinBox>
#include <QComboBox>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLineEdit>

#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <TopExp_Explorer.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <QCommandLineParser>
#include <QListWidget>
#include <QTreeWidgetItemIterator>
#include <QPainter>
#include <QPixmap>
#include <QTabWidget>
#include <QTimer>
#include <QToolButton>
#include <QCheckBox>
#include <QLabel>
#include <QTreeWidget>

#include <cmath>
#include <cstdio>

namespace {

// --smoke: drive the real window through commands end to end and exit.
// Used by CI under QT_QPA_PLATFORM=offscreen (tests/gui).
int smoke(tsr::app::MainWindow& w, tsr::doc::Session& s) {
  auto fail = [](const char* what) {
    std::fprintf(stderr, "smoke: FAIL %s\n", what);
    return 1;
  };
  // Exact positions in these steps: no grid snapping.
  w.viewport()->setGridSnap(false);
  // Ribbon must expose every registered command.
  for (const tsr::Command* c : s.commands().all()) {
    const QString id = QString::fromStdString(c->def().id);
    if (c->def().panel.empty()) continue;
    if (!w.ribbon()->findChild<QToolButton*>(id) && !w.ribbon()->findChild<QAction*>(id)) return fail("ribbon entry missing");
  }

  auto* button = w.ribbon()->findChild<QToolButton*>(QStringLiteral("tsr.primitive.box"));
  button->click();
  auto* dlg = w.findChild<tsr::app::CommandDialog*>(QStringLiteral("tsr.primitive.box"));
  if (!dlg) return fail("box dialog did not open");
  if (w.startCommand(QStringLiteral("tsr.primitive.sphere"))) return fail("second command started while one is open");
  if (!dlg->setInputForTest(QStringLiteral("length"), 20.0)) return fail("cannot set length");
  if (s.document().bodies().size() != 1) return fail("preview did not create a body");
  dlg->accept();
  QApplication::processEvents();
  if (s.document().bodies().size() != 1 || s.document().hasOpenTransaction()) return fail("execute");
  if (w.browser()->findItems(QStringLiteral("Body1"), Qt::MatchStartsWith | Qt::MatchRecursive).isEmpty())
    return fail("browser not refreshed");
  if (w.timeline()->count() != 2) return fail("timeline not refreshed");   // the feature and the history marker

  // Cut a hole with a cylinder chosen through the Operation dropdown and a
  // body picked as in the 3D view.
  auto* cyl = w.startCommand(QStringLiteral("tsr.primitive.cylinder"));
  if (!cyl) return fail("cylinder dialog did not open");
  if (!cyl->setInputForTest(QStringLiteral("operation"), QStringLiteral("Cut"))) return fail("cannot set operation");
  if (!cyl->pickBody(QStringLiteral("Body1"))) return fail("cannot pick target body");
  if (!cyl->setInputForTest(QStringLiteral("x"), 10.0) || !cyl->setInputForTest(QStringLiteral("y"), 5.0) ||
      !cyl->setInputForTest(QStringLiteral("diameter"), 4.0))   // a hole, narrower than the box
    return fail("cannot set position");
  cyl->accept();
  QApplication::processEvents();
  if (s.document().bodies().size() != 1 || w.timeline()->count() != 3) return fail("cut");

  // Edit the box from the timeline: the cut must be replayed.
  const int boxId = s.document().features().front().id;
  auto* edit = w.editFeature(boxId);
  if (!edit) return fail("edit dialog did not open");
  if (!edit->setInputForTest(QStringLiteral("height"), 30.0)) return fail("cannot edit height");
  edit->accept();
  QApplication::processEvents();
  if (s.document().features().size() != 2 || !s.document().features()[1].error.empty()) return fail("replay");

  if (!s.undo() || !s.undo() || s.document().bodies().size() != 1) return fail("undo");
  if (!s.redo() || s.document().features().size() != 2) return fail("redo");

  // Sketch mode: rectangle from the origin with a hole, one dimension, finish.
  s.newDocument();
  using Tool = tsr::app::SketchEditor::Tool;
  auto* ed = w.startSketch(QStringLiteral("XY"));
  if (!ed) return fail("sketch mode did not start");
  if (w.startCommand(QStringLiteral("tsr.primitive.box"))) return fail("command started during sketch");
  ed->setTool(Tool::Rectangle);
  ed->clickAt(0, 0);   // snaps to the sketch origin
  ed->clickAt(4, 3);
  ed->setTool(Tool::Circle);
  ed->clickAt(2, 1.5);
  ed->clickAt(2.5, 1.5);
  if (ed->sketch().entities.size() != 5) return fail("rectangle + circle not drawn");
  ed->setTool(Tool::Dimension);
  ed->clickAt(2, 0);     // bottom edge
  ed->clickAt(9, 9);     // empty space: its length
  if (!ed->submitValue(QStringLiteral("50 mm"))) return fail("dimension box did not open");
  if (std::abs(ed->sketch().points[2].x - 5.0) > 1e-6) return fail("dimension did not drive the geometry");
  ed->undo();
  ed->redo();
  if (!w.finishSketch()) return fail("finish sketch");
  if (w.sketchEditor() || s.document().sketches().size() != 1) return fail("sketch not stored");

  // Extrude only the plate (not the disc) by 10 mm.
  auto* ex = w.startCommand(QStringLiteral("tsr.feature.extrude"));
  if (!ex || !ex->hasProfilesInput()) return fail("extrude dialog");
  ex->setProfiles(QStringLiteral("Sketch1"), QStringLiteral("0.3,0.3"));
  if (!ex->setInputForTest(QStringLiteral("distance"), 10.0)) return fail("extrude distance");
  ex->accept();
  QApplication::processEvents();
  const double pi = 3.14159265358979323846;
  auto volume = [&] {
    const auto b = s.document().bodies();
    return b.size() == 1 ? tsr::kernel::massProperties(b[0].shape).volume : -1.0;
  };
  if (std::abs(volume() - (15 - pi * 0.25)) > 1e-6) return fail("extrude volume");

  // Edit the sketch: make the hole 20 mm; the extrude follows.
  const int sketchId = s.document().features().front().id;
  ed = w.editSketch(sketchId);
  if (!ed) return fail("edit sketch");
  ed->setTool(Tool::Dimension);
  ed->clickAt(2.5, 1.5);   // the circle
  ed->clickAt(4.5, 3.5);   // where its diameter goes
  if (!ed->submitValue(QStringLiteral("20"))) return fail("diameter box");
  if (!w.finishSketch()) return fail("finish edited sketch");
  if (std::abs(volume() - (15 - pi)) > 1e-6) return fail("extrude did not follow the sketch edit");
  if (!s.undo() || std::abs(volume() - (15 - pi * 0.25)) > 1e-6) return fail("undo sketch edit");

  // Typed values while drawing: a 30 mm line and a 40 x 20 rectangle.
  s.newDocument();
  ed = w.startSketch(QStringLiteral("XY"));
  if (!ed) return fail("sketch for typed values");
  ed->setTool(Tool::Line);
  ed->clickAt(1, 1);
  if (!ed->typeValue(QStringLiteral("30"))) return fail("typed line length");
  ed->escape();
  ed->setTool(Tool::Rectangle);
  ed->clickAt(-5, -5);
  if (!ed->typeValue(QStringLiteral("40 x 20"))) return fail("typed rectangle");
  const auto& sk = ed->sketch();
  if (sk.entities.size() != 5) return fail("typed geometry count");
  const auto& l0 = sk.entities[0];
  if (std::abs(std::hypot(sk.points[l0.b].x - sk.points[l0.a].x, sk.points[l0.b].y - sk.points[l0.a].y) - 3.0) > 1e-9)
    return fail("typed line is not 30 mm");
  w.cancelSketch();

  // Arc boxes: the radius places the start, then the sweep places the end.
  s.newDocument();
  ed = w.startSketch(QStringLiteral("XY"));
  if (!ed) return fail("sketch for arc boxes");
  ed->setTool(Tool::Arc);
  ed->clickAt(0, 0);
  (void)ed->typeValue(QStringLiteral("20"));   // the start, 20 mm out
  if (!ed->typeValue(QStringLiteral("20, 90 deg"))) return fail("typed arc");
  {
    const auto& ak = ed->sketch();
    const auto& arc = ak.entities.back();
    if (arc.type != tsr::sketch::EntityType::Arc || std::abs(arc.radius - 2.0) > 1e-9) return fail("typed arc radius");
    const auto& c = ak.points[arc.center];
    const double a0 = std::atan2(ak.points[arc.a].y - c.y, ak.points[arc.a].x - c.x);
    const double a1 = std::atan2(ak.points[arc.b].y - c.y, ak.points[arc.b].x - c.x);
    double sweep = a1 - a0;
    while (sweep <= 0) sweep += 2 * pi;
    if (std::abs(sweep - pi / 2) > 1e-9) return fail("typed arc sweep");
  }
  // Center Point Arc Slot, typed: radius 10 mm, a quarter turn, 4 mm wide.
  ed->setTool(Tool::ArcSlot);
  ed->clickAt(300, 0);
  (void)ed->typeValue(QStringLiteral("10"));
  (void)ed->typeValue(QStringLiteral("10, 90 deg"));
  if (!ed->typeValue(QStringLiteral("10, 90 deg, 4"))) return fail("typed arc slot");
  {
    const auto& ak = ed->sketch();
    bool outer = false, inner = false, path = false;
    for (const auto& e : ak.entities)
      if (e.type == tsr::sketch::EntityType::Arc && std::abs(ak.points[e.center].x - 300.0) < 1e-9) {
        path = path || std::abs(e.radius - 1.0) < 1e-9;
        outer = outer || std::abs(e.radius - 1.2) < 1e-9;
        inner = inner || std::abs(e.radius - 0.8) < 1e-9;
      }
    if (!path || !outer || !inner) {
      for (const auto& e : ak.entities)
        if (e.type == tsr::sketch::EntityType::Arc)
          std::fprintf(stderr, "arc centre (%g, %g) r %g\n", ak.points[e.center].x, ak.points[e.center].y, e.radius);
      return fail("typed arc slot sizes");
    }
  }
  // 2-Tangent Circle: two lines meeting square at (400, 0) cm, then a 10 mm
  // circle typed in the corner the cursor is in.
  ed->setTool(Tool::Line);
  ed->clickAt(400, 0);
  ed->clickAt(440, 0);
  ed->setTool(Tool::Line);
  ed->clickAt(400, 0);
  ed->clickAt(400, 40);
  ed->setTool(Tool::TwoTangentCircle);
  ed->clickAt(420, 0);
  ed->clickAt(400, 20);
  ed->hoverAt(415, 15);
  if (!ed->typeValue(QStringLiteral("10"))) return fail("typed 2-tangent circle");
  {
    const auto& ak = ed->sketch();
    const auto& c = ak.entities.back();
    if (c.type != tsr::sketch::EntityType::Circle || std::abs(c.radius - 0.5) > 1e-6 ||
        std::abs(ak.points[c.center].x - 400.5) > 1e-6 || std::abs(ak.points[c.center].y - 0.5) > 1e-6)
      return fail("typed 2-tangent circle size");
  }
  // 3-Point Arc: the chord, then the radius, typed.
  ed->setTool(Tool::ThreePointArc);
  ed->clickAt(100, 0);
  (void)ed->typeValue(QStringLiteral("40"));   // the end, 40 mm along
  if (!ed->typeValue(QStringLiteral("40, 30"))) return fail("typed 3-point arc");
  {
    const auto& ak = ed->sketch();
    const auto& arc = ak.entities.back();
    const double chord = std::hypot(ak.points[arc.a].x - ak.points[arc.b].x, ak.points[arc.a].y - ak.points[arc.b].y);
    if (arc.type != tsr::sketch::EntityType::Arc || std::abs(arc.radius - 3.0) > 1e-6 || std::abs(chord - 4.0) > 1e-6)
      return fail("typed 3-point arc sizes");
  }
  // Tangent Arc off a line's end, its radius typed: a quarter-ish turn of 10 mm.
  ed->setTool(Tool::Line);
  ed->clickAt(200, 0);
  ed->clickAt(240, 0);
  ed->escape();
  ed->setTool(Tool::TangentArc);
  ed->clickAt(240, 0);
  ed->hoverAt(255, 20);
  if (!ed->typeValue(QStringLiteral("10"))) return fail("typed tangent arc");
  {
    const auto& ak = ed->sketch();
    const auto& arc = ak.entities.back();
    if (arc.type != tsr::sketch::EntityType::Arc || std::abs(arc.radius - 1.0) > 1e-6) return fail("typed tangent arc radius");
  }
  w.cancelSketch();

  // Sizes typed into the boxes before the shape exists.
  s.newDocument();
  ed = w.startSketch(QStringLiteral("XY"));
  ed->setTool(Tool::CenterRectangle);
  ed->clickAt(0, 0);
  if (!ed->typeValue(QStringLiteral("60 x 30"))) return fail("center rectangle sizes");
  ed->setTool(Tool::Polygon);
  ed->clickAt(10, 10);
  if (!ed->typeValue(QStringLiteral("20, 8"))) return fail("polygon diameter and sides");
  ed->setTool(Tool::Slot);
  ed->clickAt(-10, -10);
  if (!ed->typeValue(QStringLiteral("30 x 8"))) return fail("slot length and width");
  if (!ed->status().ok) return fail("typed shapes do not solve");
  {
    const auto& sk2 = ed->sketch();
    double minx = 1e9, maxx = -1e9;
    for (const auto& e : sk2.entities)
      if (e.type == tsr::sketch::EntityType::Line && !e.construction && std::abs(sk2.points[e.a].y - sk2.points[e.b].y) < 1e-9 &&
          std::abs(sk2.points[e.a].x) < 4 && std::abs(sk2.points[e.b].x) < 4) {
        minx = std::min({minx, sk2.points[e.a].x, sk2.points[e.b].x});
        maxx = std::max({maxx, sk2.points[e.a].x, sk2.points[e.b].x});
      }
    if (std::abs(maxx - minx - 6.0) > 1e-6) return fail("center rectangle is not 60 mm wide");
  }
  // Trim: a line across a circle loses its middle part.
  const size_t before = ed->sketch().entities.size();
  ed->setTool(Tool::Line);
  ed->clickAt(20, 0);
  ed->clickAt(40, 0);
  ed->escape();
  ed->setTool(Tool::Circle);
  ed->clickAt(30, 0);
  ed->clickAt(32, 0);
  auto onCurve = [&] {
    int n = 0;
    for (const auto& c : ed->sketch().constraints) n += c.type == tsr::sketch::ConstraintType::PointOnEntity;
    return n;
  };
  const int tiedBefore = onCurve();
  if (ed->selectAllCurves() != static_cast<int>(ed->sketch().entities.size())) return fail("sketch select all");
  {
    // Copy two curves, paste them centred at the cursor.
    const size_t n0 = ed->sketch().entities.size();
    ed->hoverAt(-50, -50);
    if (ed->copySelection() < 2 || ed->pasteAtCursor() != static_cast<int>(n0) ||
        ed->sketch().entities.size() != 2 * n0)
      return fail("sketch copy / paste");
    ed->undo();
    if (ed->sketch().entities.size() != n0) return fail("sketch paste undo");
  }
  ed->setTool(Tool::Trim);
  ed->clickAt(30.5, 0);   // on the line, inside the circle
  if (ed->sketch().entities.size() != before + 3) return fail("trim did not split the line");
  if (onCurve() != tiedBefore + 2) return fail("trimmed ends not kept on the circle");
  w.cancelSketch();

  // Selection sets of sketch curves: made in the sketch, clicked later they
  // open it again with those curves selected.
  s.newDocument();
  if (!s.run("tsr.sketch.create", {{"plane", std::string("XY")},
                                   {"data", std::string(R"({"points":[[0,0],[1,0],[1,1],[0,1]],"entities":[)"
                                                        R"({"type":"line","p":[0,1]},{"type":"line","p":[1,2]},)"
                                                        R"({"type":"line","p":[2,3]}],"constraints":[]})")}})
           .empty())
    return fail("sketch for a selection set");
  {
    auto* se = w.editSketch(s.document().features().back().id);
    if (!se || se->selectCurves({0, 2}) != 2) return fail("sketch curves selected");
    if (!w.createSelectionSet().isEmpty()) return fail("sketch selection set");
    if (s.document().selectionSets().find("sketch:Sketch1|#2|2") == std::string::npos) return fail("sketch set items");
    w.cancelSketch();
    if (w.selectSelectionSet(QStringLiteral("Selection Set 1")) != 2 || !w.sketchEditor() ||
        w.sketchEditor()->selectedCurves() != std::vector<int>{0, 2})
      return fail("sketch selection set reselected");
    w.cancelSketch();
    (void)s.setSelectionSets({});
  }

  // The Sketch Palette's settings are kept with the sketch.
  s.newDocument();
  if (!s.run("tsr.sketch.create", {{"plane", std::string("XY")},
                                   {"data", std::string(R"({"points":[[0,0],[1,0],[2,1]],"entities":[)"
                                                        R"({"type":"line","p":[1,2]}],"constraints":[]})")}})
           .empty())
    return fail("sketch for the palette");
  {
    auto* se = w.editSketch(s.document().features().back().id);
    if (!se) return fail("palette sketch");
    auto d = se->display();
    d.points = false;
    se->setDisplay(d);
    se->set3D(true);
    if (!w.finishSketch()) return fail("palette sketch finished");
    se = w.editSketch(s.document().features().back().id);
    if (!se || se->display().points || !se->is3D() || !se->display().dimensions)
      return fail("palette settings kept with the sketch");
    w.cancelSketch();
  }

  // 3D Sketch: the move triad on a selected point moves it in space.
  s.newDocument();
  if (!s.run("tsr.sketch.create", {{"plane", std::string("XY")},
                                   {"data", std::string(R"({"points":[[0,0],[1,0],[2,1]],"entities":[)"
                                                        R"({"type":"line","p":[1,2]}],"constraints":[]})")}})
           .empty())
    return fail("sketch for the 3D triad");
  {
    auto* se = w.editSketch(s.document().features().back().id);
    if (!se) return fail("3D triad sketch");
    se->set3D(true);
    se->selectPoint(2);
    w.updateSketchTriad();
    if (!w.viewport()->triadShown()) return fail("3D sketch triad shown");
    w.sketchTriadDrag({0.5, 0.0, 0.3, 0.0, 0.0, 0.0});
    const auto& p = se->sketch().points[2];
    if (std::abs(p.x - 2.5) > 1e-9 || std::abs(p.y - 1.0) > 1e-9 || std::abs(p.z - 0.3) > 1e-9)
      return fail("3D sketch point moved by the triad");
    se->selectPoint(-1);
    w.updateSketchTriad();
    if (w.viewport()->triadShown()) return fail("3D sketch triad cleared");
    w.cancelSketch();
  }

  // Fillet an edge through the dialog (edge picked as the canvas would).
  s.newDocument();
  if (!s.run("tsr.primitive.box", {{"length", 2.0}, {"width", 2.0}, {"height", 2.0}}).empty()) return fail("box");
  auto* fl = w.startCommand(QStringLiteral("tsr.feature.fillet"));
  if (!fl || !fl->hasEdgesInput()) return fail("fillet dialog");
  {
    // Clicked as the canvas would: the arrow appears on it, along the bisector.
    const auto picked = tsr::kernel::resolveEdges(w.viewport()->bodyShape(QStringLiteral("Body1")), "1,0,2");
    if (picked.empty()) return fail("fillet edge");
    w.clickSubShapeForTest(QStringLiteral("Body1"), picked.front());
  }
  if (fl->currentEdges().isEmpty()) fl->setEdges(QStringLiteral("1,0,2"));
  if (!fl->setInputForTest(QStringLiteral("radius"), 5.0)) return fail("fillet radius");
  if (!w.viewport()->dragArrowDirection()) return fail("fillet arrow shown");
  if (const auto d = w.viewport()->dragArrowDirection())   // the top-front corner's bisector: back and down
    if (std::abs(d->X()) > 1e-6 || std::abs(d->Y() - std::sqrt(0.5)) > 1e-6 || std::abs(d->Z() + std::sqrt(0.5)) > 1e-6)
      return fail("fillet arrow along the corner's bisector");
  fl->accept();
  QApplication::processEvents();
  if (std::abs(volume() - (8 - (0.25 - pi * 0.25 / 4) * 2)) > 1e-6) return fail("fillet volume");
  if (s.document().features().back().name != "Fillet1") return fail("fillet feature");

  // Fillet selection sets: a second set takes the next clicks, with its own radius.
  s.newDocument();
  if (!s.run("tsr.primitive.box", {{"length", 2.0}, {"width", 2.0}, {"height", 2.0}}).empty()) return fail("box");
  auto* fs = w.startCommand(QStringLiteral("tsr.feature.fillet"));
  if (!fs) return fail("fillet dialog (sets)");
  fs->setEdges(QStringLiteral("1,0,2"));
  if (!fs->setInputForTest(QStringLiteral("sets"), QStringLiteral("2"))) return fail("fillet sets choice");
  fs->setEdges(QStringLiteral("1,2,2"));   // goes to set 2 now
  if (!fs->textInput(QStringLiteral("edges")).startsWith(QLatin1String("1,0,2")) ||
      !fs->textInput(QStringLiteral("edges2")).startsWith(QLatin1String("1,2,2")))
    return fail("second selection set did not take the click");
  if (!fs->setInputForTest(QStringLiteral("radius2"), 4.0)) return fail("fillet radius 2");
  fs->accept();
  QApplication::processEvents();
  if (std::abs(volume() - (8 - (1 - pi / 4) * (0.01 + 0.16) * 2)) > 1e-6) return fail("fillet sets volume");

  // SURFACE > Ruled through the dialog: a strip leaving a picked edge, a new surface body.
  s.newDocument();
  if (!s.run("tsr.primitive.box", {{"length", 2.0}, {"width", 2.0}, {"height", 2.0}}).empty()) return fail("box");
  auto* rl = w.startCommand(QString::fromLatin1(tsr::doc::kCmdSurfRuled));
  if (!rl || !rl->hasEdgesInput()) return fail("ruled dialog");
  rl->setEdges(QStringLiteral("1,0,2"));
  if (!rl->setInputForTest(QStringLiteral("distance"), 5.0)) return fail("ruled distance");
  rl->accept();
  QApplication::processEvents();
  if (s.document().bodies().size() != 2 || !tsr::kernel::isSurfaceBody(s.document().bodies().back().shape))
    return fail("ruled made no surface body");

  // ASSEMBLE > Joint Origin through the dialog: a face click, then a lift; it shows in the canvas list.
  s.newDocument();
  if (!s.run("tsr.primitive.box", {{"length", 2.0}, {"width", 2.0}, {"height", 2.0}}).empty()) return fail("box");
  auto* jod = w.startCommand(QString::fromLatin1(tsr::doc::kCmdJointOrigin));
  if (!jod || !jod->hasJointOriginInput()) return fail("joint origin dialog");
  jod->pickJointOrigin(QStringLiteral("Body1|face|1,1,2"));
  if (!jod->setInputForTest(QStringLiteral("offsetZ"), 5.0)) return fail("joint origin offset");
  jod->accept();
  QApplication::processEvents();
  {
    const auto frames = tsr::doc::jointOriginFrames(s.document());
    if (frames.size() != 1 || std::abs(frames[0].frame.Location().Z() - 2.5) > 1e-9)
      return fail("joint origin not placed");
  }

  // Configurations: a feature value cell shows the value in its unit.
  {
    const auto& fs = s.document().features();
    const auto box = std::find_if(fs.begin(), fs.end(), [](const auto& f) { return f.commandId == "tsr.primitive.box"; });
    if (box == fs.end() || w.featureValueText(std::to_string(box->id) + ":height").find("mm") == std::string::npos)
      return fail("configuration feature value text");
  }

  // A selection set of a component holds the component: its bodies as they
  // are when the set is selected.
  if (!s.setSelectionSets(R"([{"name":"Parts","items":["component:Bracket"]}])").empty()) return fail("set json");
  if (!w.selectionSetItems(QStringLiteral("Parts")).first.isEmpty()) return fail("set of a missing component");
  s.newDocument();
  if (!s.run("tsr.primitive.box", {{"length", 1.0}, {"width", 1.0}, {"height", 1.0}}).empty() ||
      !s.run("tsr.primitive.box", {{"length", 1.0}, {"width", 1.0}, {"height", 1.0}, {"x", 3.0}}).empty() ||
      !s.run(tsr::doc::kCmdNewComponent, {{"name", std::string("Bracket")}, {"bodies", std::string("Body1;Body2")}}).empty())
    return fail("component for a selection set");
  if (!s.setSelectionSets(R"([{"name":"Parts","items":["component:Bracket"]}])").empty() ||
      w.selectionSetItems(QStringLiteral("Parts")).first != QStringList{QStringLiteral("Body1"), QStringLiteral("Body2")})
    return fail("selection set of a component");
  (void)s.setSelectionSets({});

  // Copy and paste: in the same design a copy placed with Move/Copy; into
  // another design the bodies come in as an Insert.
  s.newDocument();
  if (!s.run("tsr.primitive.box", {{"length", 1.0}, {"width", 1.0}, {"height", 1.0}}).empty()) return fail("copy box");
  if (!w.copyBodies({QStringLiteral("Body1")}).isEmpty() || !w.pasteBodies().isEmpty()) return fail("copy / paste");
  if (auto* mv = w.findChild<tsr::app::CommandDialog*>(QString::fromLatin1(tsr::doc::kCmdMove))) {
    if (mv->currentTools() != QLatin1String("Body1")) return fail("pasted bodies");
    mv->setInputForTest(QStringLiteral("z"), 20.0);
    mv->accept();
    QApplication::processEvents();
  } else {
    return fail("paste opens Move/Copy");
  }
  if (s.document().bodies().size() != 2) return fail("paste made no copy");
  s.newDocument();
  if (!w.pasteBodies().isEmpty() || s.document().bodies().size() != 1) return fail("paste into another design");

  // Browser > Properties and Find in Timeline.
  s.newDocument();
  if (!s.run("tsr.primitive.box", {{"length", 2.0}, {"width", 2.0}, {"height", 2.0}}).empty() ||
      !s.run("tsr.feature.fillet", {{"body", std::string("Body1")}, {"edges", std::string("1,0,2")}, {"radius", 0.2}}).empty())
    return fail("properties body");
  if (auto* pd = w.showBodyProperties(QStringLiteral("Body1"))) {
    auto* vol = pd->findChild<QLabel*>(QStringLiteral("prop_Volume"));
    const bool ok = vol && vol->text().endsWith(QStringLiteral("mm³")) && vol->text().toDouble() == 0 &&
                    vol->text().section(QLatin1Char(' '), 0, 0).toDouble() > 7900;
    if (!ok) std::fprintf(stderr, "props: %s\n", vol ? qPrintable(vol->text()) : "no label");
    pd->close();
    if (!ok) return fail("body properties volume");
  } else {
    return fail("body properties");
  }
  if (w.findInTimeline(QStringLiteral("Body1")) != s.document().features().back().id) return fail("find in timeline");

  // A cylinder placed by clicking a box's top face: there, upright, joined.
  s.newDocument();
  if (!s.run("tsr.primitive.box", {{"length", 2.0}, {"width", 2.0}, {"height", 2.0}}).empty()) return fail("place box");
  if (auto* cy = w.startCommand(QString::fromLatin1(tsr::doc::kCmdCylinder))) {
    w.placePrimitive(QStringLiteral("Body1"), gp_Pnt(1, 1, 2));
    // Drawn on that face (its plane), centred where it was clicked.
    const bool placed = cy->textInput(QStringLiteral("plane")).startsWith(QLatin1String("face:Body1|")) &&
                        cy->realInput(QStringLiteral("z")).value_or(1) == 0.0 &&
                        cy->textInput(QStringLiteral("operation")) == QLatin1String("Join") && w.drawingPrimitive();
    cy->setRealInput(QStringLiteral("diameter"), 0.5);
    cy->accept();
    QApplication::processEvents();
    if (!placed || w.drawingPrimitive() || s.document().bodies().size() != 1) return fail("primitive placed on a face");
    const auto bb = tsr::kernel::boundingBox(s.document().bodies().front().shape);
    if (bb.max.z <= 2.0 + 1e-9) return fail("placed cylinder stands on the face");
    // The cylinder's top, above the face, is centred on the click.
    BRepAlgoAPI_Section top(s.document().bodies().front().shape, gp_Pln(gp_Pnt(0, 0, 2.5), gp::DZ()));
    const auto tb = tsr::kernel::boundingBox(top.Shape());
    if (std::abs((tb.min.x + tb.max.x) / 2 - 1) > 1e-6 || std::abs((tb.min.y + tb.max.y) / 2 - 1) > 1e-6)
      return fail("placed cylinder where clicked");
  } else {
    return fail("cylinder dialog");
  }

  // Version history: two versions saved, the Versions window lists them
  // newest first, and Restore brings the first one back.
  {
    QTemporaryDir tmpVer;
    s.newDocument();
    if (!s.run("tsr.primitive.box", {{"length", 1.0}, {"width", 1.0}, {"height", 1.0}}).empty()) return fail("version box");
    s.save((tmpVer.filePath(QStringLiteral("v.tsr"))).toStdString());
    if (!w.saveVersion(QStringLiteral("one block"))) return fail("save version 1");
    if (!s.run("tsr.primitive.box", {{"length", 1.0}, {"width", 1.0}, {"height", 1.0}, {"x", 3.0}}).empty())
      return fail("version box 2");
    if (!w.saveVersion(QStringLiteral("two blocks"))) return fail("save version 2");
    auto* vd = w.showVersions();
    auto* list = vd ? vd->findChild<QTreeWidget*>(QStringLiteral("versionsList")) : nullptr;
    if (!list || list->topLevelItemCount() != 2 || list->topLevelItem(0)->text(2) != QLatin1String("two blocks"))
      return fail("versions window");
    list->setCurrentItem(list->topLevelItem(1));
    if (auto* r = vd->findChild<QPushButton*>(QStringLiteral("versionsRestore"))) r->click();
    QApplication::processEvents();
    if (s.document().bodies().size() != 1 || s.document().versions().size() != 2) return fail("restore version");
    vd->close();
    QApplication::processEvents();
  }
  // A sketch made with a component active is listed under that component in
  // the Browser (as the familiar Browser has it), not with the design's own.
  {
    s.newDocument();
    if (!s.run("tsr.primitive.box", {{"length", 1.0}, {"width", 1.0}, {"height", 1.0}}).empty() ||
        !s.run("tsr.assemble.newComponent", {{"name", std::string("Arm")}, {"bodies", std::string("Body1")}}).empty() ||
        !s.activateComponent("Arm").empty() ||
        !s.run("tsr.sketch.create", {{"plane", std::string("XY")},
                                     {"data", std::string(R"({"points":[[0,0],[1,1]],"entities":[{"type":"circle","c":1,"r":0.5}]})")}})
             .empty())
      return fail("component sketch setup");
    QApplication::processEvents();
    const auto found = w.browser()->findItems(QStringLiteral("Sketch1"), Qt::MatchExactly | Qt::MatchRecursive);
    if (found.size() != 1 || !found.front()->parent() || !found.front()->parent()->text(0).contains(QLatin1String("Arm")))
      return fail("component's sketch in the Browser");
    (void)s.activateComponent("");
  }
  // A hidden body stays hidden when the design is saved and opened again.
  {
    QTemporaryDir tmpView;
    const QString file = tmpView.filePath(QStringLiteral("view.tsr"));
    s.newDocument();
    if (!s.run("tsr.primitive.box", {{"length", 1.0}, {"width", 1.0}, {"height", 1.0}}).empty() ||
        !s.run("tsr.primitive.box", {{"length", 1.0}, {"width", 1.0}, {"height", 1.0}, {"x", 2.0}}).empty())
      return fail("view state boxes");
    w.viewport()->setBodyVisible(QStringLiteral("Body2"), false);
    w.viewport()->setBodyOpacity(QStringLiteral("Body1"), 0.4);
    w.keepViewState();   // as saving does
    s.save(file.toStdString());
    w.viewport()->setBodyVisible(QStringLiteral("Body2"), true);
    w.viewport()->setBodyOpacity(QStringLiteral("Body1"), 1.0);
    s.open(file.toStdString());
    w.applyViewState();
    if (w.viewport()->isBodyVisible(QStringLiteral("Body2")) || !w.viewport()->isBodyVisible(QStringLiteral("Body1")))
      return fail("hidden body not kept with the design");
    if (std::abs(w.viewport()->bodyOpacity(QStringLiteral("Body1")) - 0.4) > 1e-9) return fail("opacity not kept");
    w.viewport()->setBodyOpacity(QStringLiteral("Body1"), 1.0);
    w.viewport()->setBodyVisible(QStringLiteral("Body2"), true);
  }

  // A whole-number field takes an expression too: a circular pattern of 2 * 3.
  s.newDocument();
  if (!s.run("tsr.primitive.cylinder", {{"diameter", 0.5}, {"height", 1.0}, {"x", 3.0}}).empty()) return fail("peg");
  if (auto* cp = w.startCommand(QString::fromLatin1(tsr::doc::kCmdCircPattern))) {
    cp->setInputForTest(QStringLiteral("patternType"), QStringLiteral("Bodies"));
    cp->setInputForTest(QStringLiteral("quantity"), QStringLiteral("2 * 3"));
    cp->accept();
    QApplication::processEvents();
    const auto f = s.document().features().back();
    const auto q = f.inputs.find("quantity"), e = f.inputs.find("=quantity");
    if (f.commandId != tsr::doc::kCmdCircPattern || q == f.inputs.end() || e == f.inputs.end() ||
        std::get<std::int64_t>(q->second) != 6 || std::get<std::string>(e->second) != "2 * 3")
      return fail("integer field expression");
  } else {
    return fail("circular pattern dialog");
  }

  // Emboss: arrows in the canvas for the Horizontal and Vertical Distance;
  // dragging one sets its distance.
  s.newDocument();
  if (!s.run("tsr.primitive.box", {{"length", 4.0}, {"width", 4.0}, {"height", 1.0}}).empty() ||
      !s.run("tsr.sketch.create",
             {{"plane", std::string("XY")},
              {"data", std::string(R"({"points":[[1,1],[2,1],[2,2],[1,2]],"entities":[{"type":"line","p":[0,1]},)"
                                   R"({"type":"line","p":[1,2]},{"type":"line","p":[2,3]},{"type":"line","p":[3,0]}]})")}})
           .empty())
    return fail("emboss setup");
  if (auto* em = w.startCommand(QString::fromLatin1(tsr::doc::kCmdEmboss))) {
    em->setInputForTest(QStringLiteral("target"), QStringLiteral("Body1"));
    em->setInputForTest(QStringLiteral("faces"), QStringLiteral("2,2,1"));
    QApplication::processEvents();
    const bool arrows = w.viewport()->dragArrowActive(0) && w.viewport()->dragArrowActive(1);
    w.viewport()->dragArrowForTest(0.5, 0);
    QApplication::processEvents();
    const auto h = em->realInput(QStringLiteral("horizontal"));
    em->reject();
    QApplication::processEvents();
    if (!arrows || !h || std::abs(*h - 0.5) > 1e-9) return fail("emboss drag arrows");
  } else {
    return fail("emboss dialog");
  }

  // Boundary Fill: with Select cells on, a click picks the cell of space under
  // the cursor (Shift: the first cell, the tool's own material too).
  s.newDocument();
  if (!s.run("tsr.primitive.box", {{"length", 4.0}, {"width", 4.0}, {"height", 4.0}}).empty() ||
      !s.run("tsr.feature.shell", {{"body", std::string("Body1")}, {"thickness", 0.5}}).empty())
    return fail("hollow box");
  if (auto* bf = w.startCommand(QString::fromLatin1(tsr::doc::kCmdBoundaryFill))) {
    bf->setInputForTest(QStringLiteral("tools"), QStringLiteral("Body1"));
    auto* pick = bf->findChild<QToolButton*>(QStringLiteral("cellsSelect"));
    if (!pick) return fail("cells select button");
    pick->setChecked(true);
    const gp_Lin down(gp_Pnt(2, 2, 10), gp_Dir(0, 0, -1));
    const bool space = bf->cellPicking() && bf->toggleCellOnRay(down, false) &&
                       bf->textInput(QStringLiteral("cells")) == QLatin1String("2,2,2");
    const bool both = bf->toggleCellOnRay(down, true) &&
                      bf->textInput(QStringLiteral("cells")).split(QLatin1Char(';')).size() == 2;
    bf->reject();
    QApplication::processEvents();
    if (!space || !both) return fail("boundary fill cell picking");
  } else {
    return fail("boundary fill dialog");
  }

  // A design saved with one drawing (before named drawings) shows it as Drawing1.
  if (!s.setDrawing(R"({"sheet":1,"dimensions":[]})").empty() || w.drawings().size() != 1 ||
      w.drawings()[0].first != QLatin1String("Drawing1") || !w.drawings()[0].second.contains(QLatin1String("sheet")))
    return fail("legacy drawing");
  (void)s.setDrawing({});

  // Move/Copy: vertex clicks go to Pivot in Free Move, to Points in Point to Point.
  if (auto* mv = w.startCommand(QString::fromLatin1(tsr::doc::kCmdMove))) {
    const bool pivot = mv->verticesId() == "pivot";
    mv->setInputForTest(QStringLiteral("moveType"), QStringLiteral("Point to Point"));
    const bool points = mv->verticesId() == "points";
    mv->reject();
    QApplication::processEvents();
    if (!pivot || !points) return fail("move pivot / points pick routing");
  } else {
    return fail("move dialog");
  }

  // Inspect > Display Component Colors: on and off again from the ribbon menu.
  if (auto* cc = w.ribbon()->findChild<QAction*>(QStringLiteral("ui.componentColors"))) {
    cc->trigger();
    QApplication::processEvents();
    cc->trigger();
  } else {
    return fail("component colours entry");
  }

  // INSERT > Decal: an image on a box's top face, a hair above it, kept as a canvas.
  s.newDocument();
  if (!s.run("tsr.primitive.box", {{"length", 2.0}, {"width", 2.0}, {"height", 2.0}}).empty()) return fail("box");
  {
    TopoDS_Face top;
    for (TopExp_Explorer x(s.document().bodies().front().shape, TopAbs_FACE); x.More(); x.Next()) {
      Bnd_Box bb;
      BRepBndLib::Add(x.Current(), bb);
      if (bb.CornerMin().Z() > 2 - 1e-3) top = TopoDS::Face(x.Current());
    }
    QImage img(8, 8, QImage::Format_RGB32);
    img.fill(Qt::red);
    QByteArray png;
    QBuffer buf(&png);
    buf.open(QIODevice::WriteOnly);
    img.save(&buf, "PNG");
    if (top.IsNull() || !w.addDecal(top, png).isEmpty()) return fail("decal");
    const auto cv = s.document().canvases();
    if (cv.size() != 1 || cv[0].name != "Decal1" || cv[0].opacity != 1.0) return fail("decal canvas");
    if (std::abs(s.document().planeFrame(cv[0].plane).Location().Z() - 2.001) > 1e-9) return fail("decal height");
    // The box grows to 30 mm: the decal follows its face up.
    if (cv[0].face.empty()) return fail("decal face");
    if (!s.editFeature(s.document().features().front().id, {{"height", 3.0}}).empty()) return fail("decal box edit");
    const auto moved = w.decalFrame(s.document().canvases()[0].face);
    if (!moved || std::abs(moved->Location().Z() - 3.001) > 1e-9) return fail("decal did not follow its face");
    // On a cylinder's side: it wraps round, centred on the clicked point
    // (a quarter turn from the middle of the face's parameters).
    s.newDocument();
    if (!s.run("tsr.primitive.cylinder", {{"diameter", 2.0}, {"height", 2.0}}).empty()) return fail("decal cylinder");
    TopoDS_Face side;
    for (TopExp_Explorer x(s.document().bodies().front().shape, TopAbs_FACE); x.More(); x.Next())
      if (BRepAdaptor_Surface(TopoDS::Face(x.Current())).GetType() == GeomAbs_Cylinder) side = TopoDS::Face(x.Current());
    if (side.IsNull() || !w.addDecal(side, png, gp_Pnt(0, -1, 1)).isEmpty()) return fail("decal on a curved face");
    const auto wc = s.document().canvases();
    const auto wrap = wc.size() == 1 ? w.decalWrap(wc[0].face, wc[0].x, wc[0].y, wc[0].width, wc[0].width) : std::nullopt;
    if (!wrap || std::abs(std::abs(wc[0].x) - M_PI / 2) > 1e-6 ||
        std::abs(wrap->repeat[0] - 2 * M_PI / wc[0].width) > 1e-6)
      return fail("wrapped decal placement");
  }

  // ASSEMBLE > Motion Study: the panel's table, scrubbing, and OK keeping it with the design.
  s.newDocument();
  {
    using P = std::vector<std::pair<std::string, tsr::Value>>;
    auto run = [&](const char* id, const P& in) {
      tsr::Inputs inputs;
      for (const auto& [k, v] : in) inputs[k] = v;
      return s.run(id, inputs).empty();
    };
    if (!run("tsr.primitive.box", {{"length", 4.0}, {"width", 4.0}, {"height", 1.0}}) ||
        !run("tsr.primitive.box", {{"length", 1.0}, {"width", 2.0}, {"height", 3.0}, {"x", 10.0}, {"y", 10.0}}) ||
        !run("tsr.assemble.newComponent", {{"name", std::string("Plate")}, {"bodies", std::string("Body1")}}) ||
        !run("tsr.assemble.newComponent", {{"name", std::string("Block")}, {"bodies", std::string("Body2")}}) ||
        !run("tsr.assemble.joint", {{"origin1", std::string("Body2|face|10.5,11,0")},
                                    {"origin2", std::string("Body1|face|2,2,1")}, {"type", std::string("Slider")}}))
      return fail("motion study setup");
    QDialog* ms = w.openMotionStudy();
    auto* table = ms ? ms->findChild<QTableWidget*>(QStringLiteral("motionStudyTable")) : nullptr;
    if (!table || table->rowCount() != 2 || table->columnCount() != 2) return fail("motion study table");
    table->item(1, 1)->setText(QStringLiteral("10"));   // 10 mm by the end
    if (auto* scrub = ms->findChild<QSlider*>(QStringLiteral("motionStudyScrub"))) scrub->setValue(500);
    else return fail("motion study scrub");
    if (auto* ok = ms->findChild<QPushButton*>(QStringLiteral("motionStudyOk"))) ok->click();
    QApplication::processEvents();
    if (s.document().motionStudy().empty()) return fail("motion study not kept");
    // Playing it did not move the design: the block still stands on the plate.
    if (std::abs(tsr::kernel::boundingBox(s.document().bodies()[1].shape).min.z - 1.0) > 1e-9)
      return fail("motion study moved the design");
    // Contact Sets on: Drive Joints cannot push the block down into the plate, but can lift it.
    if (!s.setContactSet(true, {"Plate", "Block"}).empty()) return fail("contact set");
    auto* drive = w.ribbon()->findChild<QAction*>(QStringLiteral("ui.driveJoints"));
    if (!drive) return fail("drive joints entry");
    drive->trigger();
    QApplication::processEvents();
    auto* slider = w.viewport()->findChild<QSlider*>(QStringLiteral("driveSlider"));
    if (!slider) return fail("drive slider");
    auto* motion = w.viewport()->findChild<QComboBox*>(QStringLiteral("driveMotion"));
    if (!motion || motion->count() != 1 || motion->currentData().toString() != QLatin1String("slide"))
      return fail("drive motion choice");
    slider->setValue(-50);   // 5 mm down
    if (slider->value() != 0) return fail("contact did not stop the drive");
    slider->setValue(50);
    if (slider->value() != 50) return fail("contact stopped a free move");
    if (auto* panel = w.viewport()->findChild<QDialog*>(QStringLiteral("drivePanel"))) panel->reject();
    QApplication::processEvents();
  }

  // Canvas calibration: two points 20 mm apart on the image are really 40 mm apart.
  s.newDocument();
  {
    QImage img(8, 8, QImage::Format_RGB32);
    img.fill(Qt::blue);
    QByteArray png;
    QBuffer buf(&png);
    buf.open(QIODevice::WriteOnly);
    img.save(&buf, "PNG");
    tsr::doc::Canvas c;
    c.plane = "XY";
    c.width = 10;
    c.image = png.toBase64().toStdString();
    if (!s.addCanvas(c).empty()) return fail("calibration canvas");
    if (!w.calibrateCanvas(QStringLiteral("Canvas1"), QPointF(1, 0), QPointF(3, 0), 4.0).isEmpty())
      return fail("calibrate");
    const auto cv = s.document().canvases().front();
    if (std::abs(cv.width - 20) > 1e-9 || std::abs(cv.x + 1) > 1e-9) return fail("calibration result");
  }

  // Insert a design into this one: its bodies arrive as a component named after the file.
  {
    QTemporaryDir tmp;
    const QString part = tmp.filePath(QStringLiteral("bracket part.tsr"));
    s.newDocument();
    if (!s.run("tsr.primitive.box", {{"length", 2.0}, {"width", 1.0}, {"height", 1.0}}).empty()) return fail("part box");
    s.save(part.toStdString());
    s.newDocument();
    if (!s.run("tsr.primitive.box", {{"length", 1.0}, {"width", 1.0}, {"height", 1.0}}).empty()) return fail("host box");
    if (!w.insertDesign(part).isEmpty()) return fail("insert design");
    const auto comp = s.document().component("bracket_part");
    if (s.document().bodies().size() != 2 || !comp || comp->bodies.size() != 1) return fail("inserted component");
    // The part file changes (a box twice as long): Update from File brings it in.
    tsr::doc::Session other;
    other.open(part.toStdString());
    if (!other.editFeature(other.document().features().front().id, {{"length", 4.0}}).empty()) return fail("edit part file");
    other.save(part.toStdString());
    int insertId = 0;
    for (const auto& f : s.document().features())
      if (f.commandId == tsr::doc::kCmdInsert) insertId = f.id;
    if (!w.updateInsertFromFile(insertId).isEmpty()) return fail("update insert");
    if (std::abs(tsr::kernel::massProperties(s.document().body(comp->bodies.front())->shape).volume - 4.0) > 1e-9)
      return fail("insert did not follow its file");
    // Changed again on disk: the watched file is read again by itself.
    if (!other.editFeature(other.document().features().front().id, {{"length", 6.0}}).empty()) return fail("edit part 2");
    other.save(part.toStdString());
    if (w.insertFileChanged(part) != 1 ||
        std::abs(tsr::kernel::massProperties(s.document().body(comp->bodies.front())->shape).volume - 6.0) > 1e-9)
      return fail("insert did not update when its file changed");
    // The Browser marks it linked; Break Link: it keeps its shape and no
    // longer follows the file.
    QApplication::processEvents();
    const auto linked = w.browser()->findItems(QStringLiteral("bracket_part"), Qt::MatchStartsWith | Qt::MatchRecursive);
    bool marked = false;
    for (auto* item : linked) marked = marked || item->text(0).contains(QChar(0x2197));
    if (!marked) return fail("linked component not marked in the Browser");
    if (!s.editFeature(insertId, {{"source", std::string()}}).empty()) return fail("break link");
    if (!other.editFeature(other.document().features().front().id, {{"length", 8.0}}).empty()) return fail("edit part 3");
    other.save(part.toStdString());
    if (w.insertFileChanged(part) != 0 ||
        std::abs(tsr::kernel::massProperties(s.document().body(comp->bodies.front())->shape).volume - 6.0) > 1e-9)
      return fail("a broken link still followed its file");
    // Save Copy As Design: the component's bodies in a design of their own.
    const QString copy = tmp.filePath(QStringLiteral("copy.tsr"));
    if (!w.saveComponentAs(QStringLiteral("bracket_part"), copy).isEmpty()) return fail("save component as design");
    tsr::doc::Session check;
    check.open(copy.toStdString());
    if (check.document().bodies().size() != 1 ||
        std::abs(tsr::kernel::massProperties(check.document().bodies().front().shape).volume - 6.0) > 1e-9)
      return fail("saved component design");
  }

  // Incremental Move: a dragged value lands on whole steps.
  w.viewport()->setIncrements(0.1, M_PI / 36);
  if (std::abs(w.viewport()->snapIncrement(0.537, false) - 0.5) > 1e-12 ||
      std::abs(w.viewport()->snapIncrement(0.1, true) - M_PI / 36) > 1e-12)
    return fail("incremental move");
  w.viewport()->setIncrements(0, 0);

  // Display > Ground Shadow on and off.
  if (auto* gs = w.findChild<QAction*>(QStringLiteral("groundShadow"))) {
    const bool was = gs->isChecked();
    gs->setChecked(!was);
    if (w.viewport()->groundShadow() == was) return fail("ground shadow toggle");
    gs->setChecked(was);
  } else {
    return fail("ground shadow entry");
  }

  // Preferences > Y up: standard views as if Y were up; the ground shadow
  // goes under the model in the XZ plane.
  w.viewport()->setYUp(true);
  if (!w.viewport()->yUp() ||
      w.viewport()->oriented(V3d_TypeOfOrientation_Zup_Top) != V3d_TypeOfOrientation_Yup_Top ||
      w.viewport()->oriented(V3d_TypeOfOrientation_Zup_AxoRight) != V3d_TypeOfOrientation_Yup_AxoRight)
    return fail("y up orientation");
  w.viewport()->setGroundShadow(true);
  w.viewport()->setGroundShadow(false);
  w.viewport()->setYUp(false);
  if (w.viewport()->oriented(V3d_TypeOfOrientation_Zup_Top) != V3d_TypeOfOrientation_Zup_Top)
    return fail("z up orientation");

  // Browser > Isolate: only that body shows; Unisolate puts the others back.
  s.newDocument();
  if (!s.run("tsr.primitive.box", {{"length", 1.0}, {"width", 1.0}, {"height", 1.0}}).empty() ||
      !s.run("tsr.primitive.box", {{"length", 1.0}, {"width", 1.0}, {"height", 1.0}, {"x", 3.0}}).empty())
    return fail("isolate boxes");
  w.isolateBody(QStringLiteral("Body2"));
  if (w.viewport()->isBodyVisible(QStringLiteral("Body1")) || !w.viewport()->isBodyVisible(QStringLiteral("Body2")))
    return fail("isolate");
  w.isolateBody({});
  if (!w.viewport()->isBodyVisible(QStringLiteral("Body1"))) return fail("unisolate");

  // Autosave: a copy for recovery while there are unsaved changes, removed by Save.
  {
    QTemporaryDir tmp;
    qputenv("XDG_DATA_HOME", tmp.path().toUtf8());
    w.enableAutosave(false);
    s.newDocument();
    if (!s.run("tsr.primitive.box", {{"length", 1.0}, {"width", 1.0}, {"height", 1.0}}).empty()) return fail("autosave box");
    w.autosaveNow();
    const QString copy = tsr::app::MainWindow::recoveryDir() + QStringLiteral("/%1.tsr").arg(QCoreApplication::applicationPid());
    if (!QFileInfo::exists(copy)) return fail("autosave wrote no recovery copy");
    if (!s.document().isModified()) return fail("autosave marked the design saved");
    if (s.path()) return fail("autosave changed the design's path");
    const QString saved = tmp.path() + QStringLiteral("/saved.tsr");
    s.save(saved.toStdString());
    w.autosaveNow();   // nothing unsaved: nothing written
    QFile::remove(copy);
    w.autosaveNow();
    if (QFileInfo::exists(copy)) return fail("autosave wrote a copy of a saved design");
    qunsetenv("XDG_DATA_HOME");
  }

  // Configurations: the table window activates a row.
  s.newDocument();
  if (!s.run("tsr.parameters.addUser", {{"name", std::string("len")}, {"expression", std::string("20 mm")},
                                        {"unit", std::string("mm")}, {"comment", std::string()}}).empty())
    return fail("configurations parameter");
  {
    tsr::Inputs bi{{"length", std::string("len")}, {"width", 1.0}, {"height", 1.0}};
    if (!s.run("tsr.primitive.box", bi).empty()) return fail("configurations box");
  }
  {
    tsr::doc::ConfigTable t;
    t.columns.push_back({"parameter", "len"});
    t.rows.push_back({"Small", {"20 mm"}});
    t.rows.push_back({"Big", {"50 mm"}});
    if (!s.setConfigurations(t).empty()) return fail("set configurations");
  }
  auto* cd = w.openConfigurations();
  auto* table = cd ? cd->findChild<QTableWidget*>(QStringLiteral("configurationsTable")) : nullptr;
  if (!table || table->rowCount() != 2 || table->columnCount() != 2) return fail("configurations table");
  table->setCurrentCell(1, 0);
  if (auto* b = cd->findChild<QPushButton*>(QStringLiteral("activateConfiguration"))) b->click();
  QApplication::processEvents();
  if (std::abs(volume() - 5.0) > 1e-9 || s.document().configurations().active != "Big")
    return fail("activating a configuration");
  cd->close();
  QApplication::processEvents();

  // Parameters: expressions typed into a panel's fields, Change Parameters
  // driving the model, and a sketch dimension given as an expression.
  s.newDocument();
  auto* pd = w.showParameters();
  if (!pd) return fail("parameters dialog");
  if (!pd->addParameter(QStringLiteral("size"), QStringLiteral("mm"), QStringLiteral("20 mm"), QString()).isEmpty())
    return fail("add parameter");
  QApplication::processEvents();
  auto* bx = w.startCommand(QStringLiteral("tsr.primitive.box"));
  if (!bx || !bx->setInputForTest(QStringLiteral("length"), QStringLiteral("size * 2")) ||
      !bx->setInputForTest(QStringLiteral("width"), QStringLiteral("size")) ||
      !bx->setInputForTest(QStringLiteral("height"), QStringLiteral("size / 2")))
    return fail("box expressions");
  bx->accept();
  QApplication::processEvents();
  if (std::abs(volume() - 4 * 2 * 1) > 1e-9) return fail("box from expressions");
  if (tsr::inputExpression(s.document().features()[0].inputs, "length") != "size * 2")
    return fail("expression not recorded");
  if (!pd->setExpressionForTest(QStringLiteral("size"), QStringLiteral("30 mm"))) return fail("parameter row");
  QApplication::processEvents();
  if (std::abs(volume() - 6 * 3 * 1.5) > 1e-9) return fail("box did not follow the parameter");
  if (!pd->setExpressionForTest(QStringLiteral("Box1.height"), QStringLiteral("size"))) return fail("model parameter row");
  QApplication::processEvents();
  if (std::abs(volume() - 6 * 3 * 3) > 1e-9) return fail("model parameter edit");
  pd->setExpressionForTest(QStringLiteral("size"), QStringLiteral("size + 1"));
  if (pd->errorText().isEmpty()) return fail("circular parameter accepted");
  QApplication::processEvents();
  pd->close();
  ed = w.startSketch(QStringLiteral("XY"));
  ed->setTool(Tool::Rectangle);
  ed->clickAt(20, 20);   // clear of the box, whose bottom edges would snap
  ed->clickAt(24, 23);
  ed->setTool(Tool::Dimension);
  ed->clickAt(22, 20);
  ed->clickAt(29, 29);
  if (!ed->submitValue(QStringLiteral("size * 2"))) return fail("dimension expression box");
  {
    const auto& sk = ed->sketch();
    const auto& bottom = sk.entities[0];
    if (std::abs(std::abs(sk.points[bottom.b].x - sk.points[bottom.a].x) - 6.0) > 1e-6)
      return fail("dimension expression did not drive the geometry");
  }
  if (ed->sketch().constraints.back().expression != "size * 2") return fail("dimension expression not kept");
  w.cancelSketch();

  // Rectangle size boxes: Tab from the canvas reaches the boxes, Tab moves
  // from width to height, Enter creates the rectangle.
  s.newDocument();
  ed = w.startSketch(QStringLiteral("XY"));
  ed->setTool(Tool::Rectangle);
  QApplication::processEvents();   // drop size boxes of earlier sketches (deleteLater)
  QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
  ed->clickAt(0, 0);
  ed->hoverAt(1, 1);
  {
    auto key = [](QObject* to, int k) {
      QKeyEvent press(QEvent::KeyPress, k, Qt::NoModifier);
      QCoreApplication::sendEvent(to, &press);
    };
    key(w.viewport(), Qt::Key_Tab);   // must not move focus out of the canvas
    auto* wbox = w.viewport()->findChild<QLineEdit*>(QStringLiteral("hudWidth"));
    auto* hbox = w.viewport()->findChild<QLineEdit*>(QStringLiteral("hudHeight"));
    if (!wbox || !hbox) return fail("rectangle size boxes");
    wbox->setText(QStringLiteral("40"));
    emit wbox->textEdited(wbox->text());
    key(wbox, Qt::Key_Tab);
    hbox->setText(QStringLiteral("20"));
    emit hbox->textEdited(hbox->text());
    key(hbox, Qt::Key_Return);
  }
  if (ed->sketch().entities.size() != 4) return fail("Tab / Enter in the size boxes did not create the rectangle");
  {
    // Ellipse: its major radius typed, then the minor one.
    ed->setTool(Tool::Ellipse);
    QApplication::processEvents();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    ed->clickAt(10, 10);
    ed->hoverAt(11, 10.2);
    auto* major = w.viewport()->findChild<QLineEdit*>(QStringLiteral("hudMajor radius"));
    auto* minor = w.viewport()->findChild<QLineEdit*>(QStringLiteral("hudMinor radius"));
    if (!major || !minor) return fail("ellipse size boxes");
    auto key = [](QObject* to, int k) {
      QKeyEvent press(QEvent::KeyPress, k, Qt::NoModifier);
      QCoreApplication::sendEvent(to, &press);
    };
    major->setText(QStringLiteral("30"));
    emit major->textEdited(major->text());
    key(major, Qt::Key_Return);
    ed->hoverAt(10.2, 11);
    minor->setText(QStringLiteral("10"));
    emit minor->textEdited(minor->text());
    key(minor, Qt::Key_Return);
    const auto& es = ed->sketch().entities;
    if (es.size() != 5 || es.back().type != tsr::sketch::EntityType::Ellipse || std::abs(es.back().radius - 1.0) > 1e-9)
      return fail("ellipse made from its size boxes");
    const auto& sp = ed->sketch().points;
    const auto& ax = sp[es.back().a];
    const auto& ctr = sp[es.back().center];
    if (std::abs(std::hypot(ax.x - ctr.x, ax.y - ctr.y) - 3.0) > 1e-6) return fail("ellipse major radius");
    ed->undo();   // the rectangle alone, for the extrude below
    if (ed->sketch().entities.size() != 4) return fail("ellipse undo");
    // 2-Point Circle: its diameter typed.
    ed->setTool(Tool::TwoPointCircle);
    QApplication::processEvents();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    ed->clickAt(10, 10);
    ed->hoverAt(11, 10);
    auto* dia = w.viewport()->findChild<QLineEdit*>(QStringLiteral("hudDiameter"));
    if (!dia) return fail("2-point circle size box");
    dia->setText(QStringLiteral("25"));
    emit dia->textEdited(dia->text());
    key(dia, Qt::Key_Return);
    if (ed->sketch().entities.size() != 5 || std::abs(ed->sketch().entities.back().radius - 1.25) > 1e-9)
      return fail("2-point circle from its size box");
    ed->undo();
    // 3-Point Rectangle: its first side's length, then its width.
    ed->setTool(Tool::ThreePointRectangle);
    QApplication::processEvents();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    ed->clickAt(10, 10);
    ed->hoverAt(11, 11);
    auto* len3 = w.viewport()->findChild<QLineEdit*>(QStringLiteral("hudLength"));
    auto* wid3 = w.viewport()->findChild<QLineEdit*>(QStringLiteral("hudWidth"));
    if (!len3 || !wid3) return fail("3-point rectangle size boxes");
    len3->setText(QStringLiteral("30"));
    emit len3->textEdited(len3->text());
    key(len3, Qt::Key_Return);
    ed->hoverAt(9.5, 12);
    wid3->setText(QStringLiteral("10"));
    emit wid3->textEdited(wid3->text());
    key(wid3, Qt::Key_Return);
    {
      const auto& sk3 = ed->sketch();
      if (sk3.entities.size() != 8) return fail("3-point rectangle from its size boxes");
      double total = 0;
      for (size_t i = 4; i < 8; ++i)
        total += std::hypot(sk3.points[sk3.entities[i].b].x - sk3.points[sk3.entities[i].a].x,
                            sk3.points[sk3.entities[i].b].y - sk3.points[sk3.entities[i].a].y);
      if (std::abs(total - 8.0) > 1e-6) return fail("3-point rectangle size");
    }
    ed->undo();
    // Overall Slot: 40 mm long overall, 10 mm wide.
    ed->setTool(Tool::OverallSlot);
    QApplication::processEvents();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    ed->clickAt(10, 10);
    ed->hoverAt(11, 10);
    auto* lenS = w.viewport()->findChild<QLineEdit*>(QStringLiteral("hudLength"));
    auto* widS = w.viewport()->findChild<QLineEdit*>(QStringLiteral("hudWidth"));
    if (!lenS || !widS) return fail("overall slot size boxes");
    lenS->setText(QStringLiteral("40"));
    emit lenS->textEdited(lenS->text());
    key(lenS, Qt::Key_Return);
    ed->hoverAt(12, 10.3);
    widS->setText(QStringLiteral("10"));
    emit widS->textEdited(widS->text());
    key(widS, Qt::Key_Return);
    {
      const auto& sk4 = ed->sketch();
      double rad = 0;
      for (size_t i = 4; i < sk4.entities.size(); ++i)
        if (sk4.entities[i].type == tsr::sketch::EntityType::Arc) rad = sk4.entities[i].radius;
      if (sk4.entities.size() != 9 || std::abs(rad - 0.5) > 1e-6) return fail("overall slot from its size boxes");
    }
    ed->undo();
    // Midpoint Line: 30 mm long in all, at 90 degrees.
    ed->setTool(Tool::MidpointLine);
    QApplication::processEvents();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    ed->clickAt(10, 10);
    ed->hoverAt(11, 10.4);
    auto* lenM = w.viewport()->findChild<QLineEdit*>(QStringLiteral("hudLength"));
    auto* angM = w.viewport()->findChild<QLineEdit*>(QStringLiteral("hudAngle"));
    if (!lenM || !angM) return fail("midpoint line size boxes");
    lenM->setText(QStringLiteral("30"));
    emit lenM->textEdited(lenM->text());
    key(lenM, Qt::Key_Tab);
    angM->setText(QStringLiteral("90"));
    emit angM->textEdited(angM->text());
    key(angM, Qt::Key_Return);
    {
      const auto& sk5 = ed->sketch();
      if (sk5.entities.size() != 5) return fail("midpoint line from its size boxes");
      const auto& l = sk5.entities.back();
      const auto& p = sk5.points[l.a];
      const auto& q = sk5.points[l.b];
      if (std::abs(std::hypot(q.x - p.x, q.y - p.y) - 3.0) > 1e-6 || std::abs(q.x - p.x) > 1e-6)
        return fail("midpoint line size");
    }
    ed->undo();
    ed->setTool(Tool::Select);
  }
  if (!w.finishSketch()) return fail("finish rectangle sketch");

  // Extrude by dragging the arrow, then pull a face of the result.
  auto* ex2 = w.startCommand(QStringLiteral("tsr.feature.extrude"));
  if (!ex2 || !w.viewport()->dragArrowActive()) return fail("extrude arrow");
  w.viewport()->dragArrowForTest(1.5);
  if (std::abs(ex2->realInput(QStringLiteral("distance")).value_or(0) - 1.5) > 1e-9) return fail("arrow did not set the distance");
  ex2->accept();
  QApplication::processEvents();
  if (std::abs(volume() - 4 * 2 * 1.5) > 1e-6) return fail("arrow extrude volume");
  auto* ex3 = w.startCommand(QStringLiteral("tsr.feature.extrude"));
  {
    TopoDS_Shape top;
    double zmax = -1e9;
    for (TopExp_Explorer it(s.document().bodies().front().shape, TopAbs_FACE); it.More(); it.Next()) {
      GProp_GProps g;
      BRepGProp::SurfaceProperties(it.Current(), g);
      if (g.CentreOfMass().Z() > zmax) {
        zmax = g.CentreOfMass().Z();
        top = it.Current();
      }
    }
    emit w.viewport()->subShapeClicked(QStringLiteral("Body1"), top);   // as a click on the top face
  }
  if (ex3->currentFaces().isEmpty() || ex3->textInput(QStringLiteral("operation")) != QLatin1String("Join"))
    return fail("face pick for extrude");
  if (!w.viewport()->dragArrowActive()) return fail("face extrude arrow");
  w.viewport()->dragArrowForTest(0.5);
  ex3->accept();
  QApplication::processEvents();
  if (s.document().bodies().size() != 1 || std::abs(volume() - 4 * 2 * 2.0) > 1e-6) return fail("face extrude volume");

  // Sketch Palette: feature options, linetype, display options, Finish.
  s.newDocument();
  ed = w.startSketch(QStringLiteral("XY"));
  auto* pal = w.sketchPalette();
  if (!ed || !pal || !pal->isVisible()) return fail("sketch palette");
  auto paletteButton = [&](const char* name) { return pal->findChild<QAbstractButton*>(QString::fromLatin1(name)); };
  ed->setTool(Tool::Rectangle);
  pal->sync();
  paletteButton("palette.rectCenter")->click();
  if (ed->tool() != Tool::CenterRectangle) return fail("palette feature option");
  paletteButton("palette.linetypeConstruction")->click();
  if (!ed->construction()) return fail("palette linetype");
  paletteButton("palette.linetypeNormal")->click();
  paletteButton("palette.dimensions")->click();
  paletteButton("palette.points")->click();
  if (ed->display().dimensions || ed->display().points || !ed->display().profiles) return fail("palette display options");
  paletteButton("palette.grid")->click();
  if (w.viewport()->gridVisible()) return fail("palette sketch grid");
  paletteButton("palette.grid")->click();
  ed->clickAt(0, 0);
  ed->clickAt(2, 1);
  paletteButton("palette.finish")->click();
  QApplication::processEvents();
  if (w.sketchEditor() || w.sketchPalette() || s.document().sketches().size() != 1) return fail("palette Finish Sketch");

  // Sketch Fillet, Offset and Spline through the tools and size boxes.
  s.newDocument();
  ed = w.startSketch(QStringLiteral("XY"));
  ed->setTool(Tool::Rectangle);
  ed->clickAt(0, 0);
  ed->clickAt(4, 3);
  ed->setTool(Tool::Fillet);
  ed->clickAt(4, 3);   // the corner
  ed->hoverAt(4.5, 3.5);
  if (!ed->typeValue(QStringLiteral("5"))) return fail("fillet radius box");
  {
    int arcs = 0;
    for (const auto& e : ed->sketch().entities) arcs += e.type == tsr::sketch::EntityType::Arc;
    if (arcs != 1 || !ed->status().ok) return fail("fillet did not round the corner");
  }
  const size_t beforeOffset = ed->sketch().entities.size();
  ed->setTool(Tool::Offset);
  ed->clickAt(2, 0);   // bottom edge: the whole outline is offset
  ed->hoverAt(2, -1);  // outside
  if (!ed->typeValue(QStringLiteral("10"))) return fail("offset box");
  if (ed->sketch().entities.size() != beforeOffset + 5 || !ed->status().ok) return fail("offset of the outline");
  ed->setTool(Tool::Spline);
  ed->clickAt(10, 0);
  ed->clickAt(12, 3);
  ed->clickAt(11, 6);
  ed->commitCurve();   // Enter keeps it (Esc would throw it away)
  if (ed->sketch().entities.back().type != tsr::sketch::EntityType::Spline || ed->sketch().entities.back().fit.size() != 3)
    return fail("spline");
  if (!w.finishSketch()) return fail("finish sketch with fillet/offset/spline");

  // Line tool snapping: to a line's midpoint (with a midpoint constraint)
  // and horizontal from the previous point.
  s.newDocument();
  ed = w.startSketch(QStringLiteral("XY"));
  ed->setTool(Tool::Line);
  ed->clickAt(0, 0);
  ed->clickAt(4, 0);
  ed->escape();
  ed->clickAt(2.02, 0.01);   // near the middle of that line
  ed->clickAt(2, 2);
  ed->clickAt(4.5, 2.03);    // nearly level with the previous point
  ed->escape();
  {
    const auto& sk = ed->sketch();
    bool mid = false;
    for (const auto& c : sk.constraints) mid = mid || c.type == tsr::sketch::ConstraintType::Midpoint;
    if (!mid) return fail("line did not snap to the midpoint");
    const auto& last = sk.entities.back();
    if (std::abs(sk.points[last.a].y - sk.points[last.b].y) > 1e-9) return fail("line did not snap horizontal");
  }
  w.cancelSketch();

  // Line tool: drag from the end for a tangent arc; tangent and
  // perpendicular inference; snapping onto a body edge projects it.
  s.newDocument();
  if (!s.run("tsr.primitive.box", {{"length", 2.0}, {"width", 2.0}, {"height", 2.0}, {"x", 10.0}}).empty()) return fail("box for projection");
  if (!s.run("tsr.primitive.cylinder", {{"diameter", 2.0}, {"height", 1.0}, {"x", 30.0}}).empty()) return fail("cylinder for projection");
  ed = w.startSketch(QStringLiteral("XY"));
  ed->setTool(Tool::Line);
  ed->clickAt(0, 0);
  ed->clickAt(4, 0);
  if (!ed->dragTangentArcForTest(6, 2)) return fail("tangent arc drag");
  {
    const auto& sk = ed->sketch();
    const auto& arc = sk.entities.back();
    if (arc.type != tsr::sketch::EntityType::Arc || std::abs(arc.radius - 2) > 1e-6 || !ed->status().ok)
      return fail("tangent arc geometry");
  }
  ed->clickAt(6.03, 4);   // straight on from the arc's end: tangent
  {
    const auto& sk = ed->sketch();
    const auto& l = sk.entities.back();
    if (std::abs(sk.points[l.a].x - sk.points[l.b].x) > 1e-6) return fail("tangent inference");
    int tangents = 0;
    for (const auto& c : sk.constraints) tangents += c.type == tsr::sketch::ConstraintType::Tangent;
    if (tangents < 2) return fail("tangent constraints from the arc");
  }
  ed->escape();
  ed->clickAt(0, 6);
  ed->clickAt(3, 7);
  ed->clickAt(2.35, 9.0);   // close to perpendicular to the previous line (exact: 2.333, 9)
  {
    const auto& sk = ed->sketch();
    bool perp = false;
    for (const auto& c : sk.constraints) perp = perp || c.type == tsr::sketch::ConstraintType::Perpendicular;
    if (!perp) return fail("perpendicular inference");
  }
  ed->escape();
  ed->clickAt(0, 20);
  ed->clickAt(3, 21);       // an oblique line
  ed->escape();
  ed->clickAt(0, 23);
  ed->clickAt(3.02, 24.0);  // nearly parallel to it
  ed->escape();
  {
    bool par = false;
    for (const auto& c : ed->sketch().constraints) par = par || c.type == tsr::sketch::ConstraintType::Parallel;
    if (!par) return fail("parallel inference");
  }
  ed->clickAt(11, 0.01);    // on the box's bottom edge (in the sketch plane)
  ed->clickAt(11, -2);
  ed->escape();
  {
    bool projected = false;
    for (const auto& e : ed->sketch().entities) projected = projected || e.projected;
    if (!projected || !ed->status().ok) return fail("body edge projection");
  }
  ed->clickAt(30, 1.01);    // on the cylinder's bottom circle
  ed->clickAt(30, 3);
  ed->escape();
  {
    bool circle = false;
    for (const auto& e : ed->sketch().entities) circle = circle || (e.projected && e.type == tsr::sketch::EntityType::Circle);
    if (!circle || !ed->status().ok) return fail("curved body edge projection");
  }
  w.cancelSketch();

  // Regression: picking a face of the extrude's own preview, then Two Sides
  // and dragging, must not crash (the preview body is not a real body).
  s.newDocument();
  ed = w.startSketch(QStringLiteral("XY"));
  ed->setTool(Tool::Rectangle);
  ed->clickAt(0, 0);
  ed->clickAt(2, 1);
  if (!w.finishSketch()) return fail("sketch for two-sided extrude");
  {
    auto* ex4 = w.startCommand(QStringLiteral("tsr.feature.extrude"));
    if (!ex4 || s.document().bodies().size() != 1) return fail("extrude preview body");
    TopoDS_Shape face;
    for (TopExp_Explorer it(s.document().bodies().front().shape, TopAbs_FACE); it.More(); it.Next()) face = it.Current();
    emit w.viewport()->subShapeClicked(QString::fromStdString(s.document().bodies().front().name), face);
    QApplication::processEvents();
    if (!ex4->currentFaces().isEmpty()) return fail("a face of the extrude's own preview was picked");
    ex4->setInputForTest(QStringLiteral("direction"), QStringLiteral("Two Sides"));
    w.viewport()->dragArrowForTest(1.5);
    w.viewport()->dragArrowForTest(-1.0);   // past side 2: reported, not a crash
    ex4->setInputForTest(QStringLiteral("distance2"), 5.0);   // panel units: mm
    w.viewport()->dragArrowForTest(1.0);
    // Two Sides shows a second arrow, pointing the other way, for side 2.
    if (!w.viewport()->dragArrowActive(1)) return fail("two-sided extrude second arrow");
    w.viewport()->dragArrowForTest(0.8, 1);
    QApplication::processEvents();
    if (std::abs(ex4->realInput(QStringLiteral("distance2")).value_or(0) - 0.8) > 1e-9) return fail("second arrow sets side 2");
    ex4->accept();
    QApplication::processEvents();
    if (s.document().bodies().size() != 1 || std::abs(volume() - 2 * 1 * 1.8) > 1e-6) return fail("two-sided extrude volume");
  }
  // Section Analysis: pick a plane, then drag the arrow to set the depth.
  w.openSectionAnalysis();
  if (!w.sectionPanel()) return fail("section panel");
  emit w.viewport()->planePicked(QStringLiteral("XY"), QStringLiteral("XY plane"));
  if (!w.sectionActive() || !w.viewport()->dragArrowActive()) return fail("section after picking a plane");
  w.viewport()->dragArrowForTest(0.5);
  if (std::abs(w.sectionOffset() - 0.5) > 1e-9) return fail("section arrow did not move the plane");
  // Its ring turns the plane about its X axis.
  if (!w.viewport()->dragArrowActive(1)) return fail("section ring");
  w.viewport()->dragArrowForTest(pi / 6, 1);
  if (std::abs(w.sectionAngle() - pi / 6) > 1e-6) return fail("section ring did not turn the plane");
  if (std::abs(w.sectionOffset() - 0.5) > 1e-9) return fail("section ring moved the plane");
  w.sectionPanel()->accept();
  QApplication::processEvents();
  if (w.sectionPanel() || w.viewport()->dragArrowActive()) return fail("section panel close");
  // Kept with the design: Undo takes the section away again, Redo brings it back.
  if (s.document().sectionAnalysis().empty()) return fail("section not kept with the design");
  if (!s.undo() || w.sectionActive()) return fail("undo section");
  if (!s.redo() || !w.sectionActive() || std::abs(w.sectionOffset() - 0.5) > 1e-9) return fail("redo section");
  // A narrow window folds ribbon panels into one icon each (from the right,
  // CREATE last); a wide one shows them all open again.
  {
    const QSize was = w.size();
    auto foldedShown = [&w] {
      int n = 0;
      for (QToolButton* b : w.findChildren<QToolButton*>())
        if (b->objectName().startsWith(QLatin1String("folded.")) && b->isVisibleTo(&w)) ++n;
      return n;
    };
    w.resize(1000, was.height());
    for (int i = 0; i < 5; ++i) QApplication::processEvents();
    const int narrow = foldedShown();
    auto* create = w.findChild<QToolButton*>(QStringLiteral("folded.Create"));
    const bool createOpen = create && !create->isVisibleTo(&w);
    w.resize(2400, was.height());
    for (int i = 0; i < 5; ++i) QApplication::processEvents();
    const int wide = foldedShown();
    w.resize(was);
    for (int i = 0; i < 5; ++i) QApplication::processEvents();
    if (narrow == 0 || wide != 0 || !createOpen) {
      std::fprintf(stderr, "ribbon folding: %d folded narrow, %d wide, create open %d\n", narrow, wide, int(createOpen));
      return fail("ribbon folding");
    }
  }
  // Timeline playback: to the start rolls everything back, to the end replays.
  if (!s.document().features().empty()) {
    auto* start = w.findChild<QToolButton*>(QStringLiteral("timeline.start"));
    auto* end = w.findChild<QToolButton*>(QStringLiteral("timeline.end"));
    if (!start || !end) return fail("timeline playback buttons");
    start->click();
    if (s.document().historyMarker() != 0) return fail("timeline start");
    end->click();
    if (s.document().historyMarker() != static_cast<int>(s.document().features().size())) return fail("timeline end");
  }
  // Display > Environment: a preset applies and is remembered.
  if (auto* env = w.findChild<QAction*>(QStringLiteral("environment2"))) {
    env->trigger();
    if (w.viewport()->environment() != 2) return fail("environment");
    if (auto* back = w.findChild<QAction*>(QStringLiteral("environment0"))) back->trigger();
  } else {
    return fail("environment menu");
  }
  // Inspect analyses: each opens, shows, and Remove clears it.
  for (int k = 0; k < 7; ++k) {
    auto* panel = w.openAnalysis(k);
    if (!panel) return fail("analysis panel");
    if (k != 3 && w.viewport()->analysis().kind == tsr::app::AnalysisKind::None) return fail("analysis not shown");
    if (auto* rm = panel->findChild<QAbstractButton*>(QStringLiteral("analysisRemove"))) rm->click();
    QApplication::processEvents();
    if (w.analysisPanel() || w.viewport()->analysis().kind != tsr::app::AnalysisKind::None) return fail("analysis remove");
  }
  // Symmetry on two circles about a line: mirrored centres, equal sizes.
  s.newDocument();
  {
    auto* se = w.startSketch(QStringLiteral("XY"));
    if (!se) return fail("sketch for symmetry");
    se->setTool(Tool::Circle);
    se->clickAt(-2, 1);
    se->clickAt(-1.5, 1);     // r 0.5
    se->setTool(Tool::Circle);
    se->clickAt(3, 1.5);
    se->clickAt(3.8, 1.5);    // r 0.8
    se->setTool(Tool::Line);
    se->clickAt(0.3, -3);
    se->clickAt(0.3, 4);
    se->escape();
    int c1 = -1, c2 = -1, ln = -1;
    for (int i = 0; i < static_cast<int>(se->sketch().entities.size()); ++i) {
      const auto& e = se->sketch().entities[i];
      if (e.type == tsr::sketch::EntityType::Circle) (c1 < 0 ? c1 : c2) = i;
      if (e.type == tsr::sketch::EntityType::Line) ln = i;
    }
    if (c1 < 0 || c2 < 0 || ln < 0) return fail("symmetry geometry");
    se->setTool(Tool::Symmetry);
    se->clickAt(-1.5, 1);     // on the first circle
    se->clickAt(3.8, 1.5);    // on the second
    se->clickAt(0.3, 2);      // the line
    const auto& sk = se->sketch();
    const auto& a = sk.entities[c1];
    const auto& b = sk.entities[c2];
    const auto& pa = sk.points[a.center];
    const auto& pb = sk.points[b.center];
    const auto& l0 = sk.points[sk.entities[ln].a];
    if (std::abs(a.radius - b.radius) > 1e-6 || std::abs(pa.y - pb.y) > 1e-6 ||
        std::abs((pa.x + pb.x) / 2 - l0.x) > 1e-6)
      return fail("symmetry of two circles");
    w.cancelSketch();
  }
  // Browser: a fully defined sketch shows a lock; V hides the current body;
  // a construction plane's double-click no longer opens Change Parameters.
  s.newDocument();
  {
    if (!s.run("tsr.primitive.box", {{"length", 1.0}, {"width", 1.0}, {"height", 1.0}}).empty()) return fail("box for browser");
    const std::string data =
        R"({"points":[[0,0],[1,0]],"entities":[{"type":"line","p":[0,1]}],)"
        R"("constraints":[{"type":"horizontal","e":[0]},{"type":"distance","e":[0],"v":1.0}]})";
    if (const auto err = s.run("tsr.sketch.create", {{"plane", std::string("XY")}, {"data", data}}); !err.empty())
      return fail(("defined sketch: " + err).c_str());
    QApplication::processEvents();
    QTreeWidgetItem* skItem = nullptr;
    QTreeWidgetItem* bodyItem = nullptr;
    for (QTreeWidgetItemIterator it(w.browser()); *it; ++it) {
      if ((*it)->text(0) == QLatin1String("Sketch1")) skItem = *it;
      if ((*it)->text(0) == QLatin1String("Body1")) bodyItem = *it;
    }
    if (!skItem || !skItem->data(0, Qt::UserRole + 9).toBool()) return fail("fully defined sketch has no lock");
    if (!bodyItem) return fail("browser body item");
    w.browser()->setCurrentItem(bodyItem);
    w.toggleSelectedVisibility();
    QApplication::processEvents();
    if (w.viewport()->isBodyVisible(QStringLiteral("Body1"))) return fail("V did not hide the body");
    w.toggleSelectedVisibility();
    QApplication::processEvents();
  }
  // Constraint buttons grey out when they cannot apply to what is selected;
  // the Centerline line type draws centerlines.
  s.newDocument();
  if (!s.run("tsr.sketch.create",
             {{"plane", std::string("XY")},
              {"data", std::string(R"({"points":[[0,0],[1,1],[3,1],[1,2],[3,2.5],[5,5]],"entities":[{"type":"line","p":[1,2]},)"
                                   R"({"type":"line","p":[3,4]},{"type":"circle","c":5,"r":0.5}]})")}})
           .empty())
    return fail("constraint buttons setup");
  if (auto* se = w.editSketch(s.document().features().back().id)) {
    using T = tsr::app::SketchEditor::Tool;
    auto enabled = [&](const char* name) {
      const auto all = w.findChildren<QToolButton*>(QString::fromLatin1(name));   // the newest sketch toolbar's
      return !all.isEmpty() && all.back()->isEnabled();
    };
    QApplication::processEvents();
    const bool allOn = enabled("sketch.c-parallel") && enabled("sketch.c-concentric") && enabled("sketch.c-midpoint");
    se->selectCurves({2});   // the circle alone
    QApplication::processEvents();
    const bool circle = !enabled("sketch.c-parallel") && !enabled("sketch.c-horizontal-vertical") &&
                        !se->toolApplies(T::Midpoint) && enabled("sketch.dimension");
    se->selectCurves({0, 1});   // two lines
    QApplication::processEvents();
    const bool lines = enabled("sketch.c-parallel") && enabled("sketch.c-equal") && !enabled("sketch.c-concentric") &&
                       !enabled("sketch.c-tangent");
    se->selectCurves({});
    QApplication::processEvents();
    if (!allOn || !circle || !lines || !enabled("sketch.c-concentric")) return fail("constraint buttons follow the selection");
    auto* centre = w.sketchPalette() ? w.sketchPalette()->findChild<QAbstractButton*>(QStringLiteral("palette.linetypeCenterline"))
                                     : nullptr;
    if (!centre) return fail("centerline button");
    centre->click();
    QApplication::processEvents();
    se->setTool(T::Line);
    se->clickAt(-2, -1);
    se->clickAt(-2, 3);
    QApplication::processEvents();
    const auto& ents = se->sketch().entities;
    const bool drawn = se->centerline() && ents.size() >= 4 && ents.back().centerline && ents.back().construction &&
                       !ents[0].centerline;
    w.cancelSketch();
    QApplication::processEvents();
    if (!drawn) return fail("centerline line type");
  } else {
    return fail("constraint buttons sketch");
  }

  // Sweep: the arrow sets how much of the path is swept. Loft: a handle on
  // each end profile sets that end's takeoff.
  s.newDocument();
  {
    const std::string disc = R"({"points":[[0,0],[0,0]],"entities":[{"type":"circle","c":1,"r":0.5}]})";
    const std::string path = R"({"points":[[0,0],[0,4]],"entities":[{"type":"line","p":[0,1]}]})";
    if (!s.run("tsr.sketch.create", {{"plane", std::string("XY")}, {"data", disc}}).empty() ||
        !s.run("tsr.sketch.create", {{"plane", std::string("XZ")}, {"data", path}}).empty())
      return fail("sweep arrow setup");
    if (auto* sw = w.startCommand(QString::fromLatin1(tsr::doc::kCmdSweep))) {
      sw->setInputForTest(QStringLiteral("sketch"), QStringLiteral("Sketch1"));
      sw->setInputForTest(QStringLiteral("path"), QStringLiteral("Sketch2"));
      QApplication::processEvents();
      const bool arrow = w.viewport()->dragArrowActive(0);
      w.viewport()->dragArrowForTest(1.0, 0);   // 1 cm of the 4 cm path
      QApplication::processEvents();
      const auto d = sw->realInput(QStringLiteral("distance"));
      sw->reject();
      QApplication::processEvents();
      if (!arrow || !d || std::abs(*d - 0.25) > 1e-9) return fail("sweep distance arrow");
    } else {
      return fail("sweep dialog");
    }
    s.newDocument();
    if (!s.run("tsr.sketch.create", {{"plane", std::string("XY")}, {"data", disc}}).empty() ||
        !s.run("tsr.sketch.create", {{"plane", std::string("XY")}, {"offset", 6.0}, {"data", disc}}).empty())
      return fail("loft handles setup");
    if (auto* lf = w.startCommand(QString::fromLatin1(tsr::doc::kCmdLoft))) {
      QApplication::processEvents();
      const bool handles = w.viewport()->dragArrowActive(0) && w.viewport()->dragArrowActive(1);
      const auto dir = w.viewport()->dragArrowDirection();
      w.viewport()->dragArrowForTest(1.5, 0);
      QApplication::processEvents();
      w.viewport()->dragArrowForTest(-2.0, 1);   // never negative
      QApplication::processEvents();
      const auto t0 = lf->realInput(QStringLiteral("startTakeoff")), t1 = lf->realInput(QStringLiteral("endTakeoff"));
      lf->accept();
      QApplication::processEvents();
      if (!handles || !dir || dir->Z() < 0.99 || !t0 || !t1 || std::abs(*t0 - 1.5) > 1e-9 || std::abs(*t1) > 1e-9)
        return fail("loft takeoff handles");
      if (s.document().bodies().size() != 1) return fail("loft with a takeoff");
    } else {
      return fail("loft dialog");
    }
  }

  // Pin to Toolbar: a tool's ribbon button shows when pinned, and the choice is kept.
  {
    QSettings st;
    const QVariant wasPinned = st.value(QStringLiteral("ribbon/pinned")), wasUnpinned = st.value(QStringLiteral("ribbon/unpinned"));
    QToolButton* extra = nullptr;
    QToolButton* usual = nullptr;
    for (QToolButton* b : w.findChildren<QToolButton*>())
      if (b->property("pinButton").toBool()) {
        if (!b->property("pinDefault").toBool() && b->isHidden() && !extra) extra = b;
        if (b->property("pinDefault").toBool() && !b->isHidden() && !usual) usual = b;
      }
    if (!extra || !usual) return fail("ribbon pin buttons");
    const QString a = extra->objectName(), u = usual->objectName();
    w.setRibbonPinned(a, true);
    w.setRibbonPinned(u, false);
    const bool pinned = !extra->isHidden() && w.ribbonPinned(a) && usual->isHidden() && !w.ribbonPinned(u) &&
                        QSettings().value(QStringLiteral("ribbon/pinned")).toStringList().contains(a);
    w.setRibbonPinned(a, false);
    w.setRibbonPinned(u, true);
    const bool back = extra->isHidden() && !usual->isHidden();
    if (wasPinned.isValid()) st.setValue(QStringLiteral("ribbon/pinned"), wasPinned);
    else st.remove(QStringLiteral("ribbon/pinned"));
    if (wasUnpinned.isValid()) st.setValue(QStringLiteral("ribbon/unpinned"), wasUnpinned);
    else st.remove(QStringLiteral("ribbon/unpinned"));
    if (!pinned || !back) return fail("pin to toolbar");
  }

  // Orbit centre: set, then cleared from the marking menu.
  {
    w.viewport()->setOrbitCentre(gp_Pnt(1, 2, 3));
    const auto c = w.viewport()->orbitCentre();
    if (!c || c->Distance(gp_Pnt(1, 2, 3)) > 1e-12) return fail("orbit centre set");
    auto* mm = w.openMarkingMenu(QPoint(400, 400));
    if (!mm || !mm->triggerForTest(QStringLiteral("Reset Orbit Center"))) return fail("marking menu Reset Orbit Center");
    QApplication::processEvents();
    if (w.viewport()->orbitCentre()) return fail("orbit centre reset");
  }
  // Browser: Shift-click ranges, the radio button that activates a component,
  // Copy / Paste New, and the Selection Filters check items.
  {
    using tsr::Inputs;
    const size_t before = s.document().bodies().size();
    Inputs box{{"length", 1.0}, {"width", 1.0}, {"height", 1.0}, {"x", 30.0}};
    if (!s.run(tsr::doc::kCmdBox, box).empty()) return fail("radio: box");
    const std::string body = s.document().bodies().back().name;
    if (!s.run(tsr::doc::kCmdNewComponent, {{"name", std::string("RadioPart")}, {"bodies", body}}).empty())
      return fail("radio: component");
    QApplication::processEvents();
    if (w.browser()->selectionMode() != QAbstractItemView::ExtendedSelection) return fail("browser range selection");
    auto* radio = w.browser()->findChild<QRadioButton*>(QStringLiteral("browserRadio_RadioPart"));
    auto* rootRadio = w.browser()->findChild<QRadioButton*>(QStringLiteral("browserRadio_root"));
    if (!radio || !rootRadio || radio->isChecked() || !rootRadio->isChecked()) return fail("browser activate radios");
    radio->click();
    QApplication::processEvents();
    QApplication::processEvents();
    if (s.document().activeComponent() != "RadioPart") return fail("radio activates the component");
    radio = w.browser()->findChild<QRadioButton*>(QStringLiteral("browserRadio_RadioPart"));
    rootRadio = w.browser()->findChild<QRadioButton*>(QStringLiteral("browserRadio_root"));
    if (!radio || !rootRadio || !radio->isChecked() || rootRadio->isChecked()) return fail("radio shows the active component");
    rootRadio->click();
    QApplication::processEvents();
    QApplication::processEvents();
    if (!s.document().activeComponent().empty()) return fail("root radio activates the design");

    // Paste New: Move/Copy on the component, as a copy, in a component of its own.
    if (auto err = w.pasteNewForTest(QStringLiteral("RadioPart")); !err.isEmpty()) return fail("paste new starts");
    auto* dlg = w.activeCommandForTest();
    if (!dlg || dlg->commandId() != QLatin1String(tsr::doc::kCmdMove) ||
        dlg->textInput(QStringLiteral("moveObject")) != QLatin1String("Components"))
      return fail("paste new dialog");
    dlg->setInputForTest(QStringLiteral("moveType"), QStringLiteral("Translate"));
    dlg->setInputForTest(QStringLiteral("x"), 5.0);
    dlg->accept();
    QApplication::processEvents();
    if (s.document().bodies().size() != before + 2) return fail("paste new copies the body");
    const auto copyOwner = s.document().componentOfBody(s.document().bodies().back().name);
    if (!copyOwner || *copyOwner == "RadioPart") return fail("paste new makes a component of its own");

    // Selection Filters: check items change what a click picks.
    const auto was = w.viewport()->selectionFilter();
    auto trigger = [&](const char* name) {
      std::unique_ptr<QMenu> m(w.selectionFiltersForTest());
      auto* a = m->findChild<QAction*>(QString::fromLatin1(name));
      if (!a) return false;
      a->trigger();
      return true;
    };
    auto checked = [&](const char* name) {
      std::unique_ptr<QMenu> m(w.selectionFiltersForTest());
      auto* a = m->findChild<QAction*>(QString::fromLatin1(name));
      return a && a->isCheckable() && a->isChecked();
    };
    if (!trigger("filter.all")) return fail("selection filters menu");
    using T = std::vector<TopAbs_ShapeEnum>;
    if (w.viewport()->selectionFilter() != T{TopAbs_FACE, TopAbs_EDGE} || !checked("filter.faces") || !checked("filter.edges") ||
        checked("filter.vertices") || checked("filter.bodies"))
      return fail("selection filters: default");
    trigger("filter.vertices");
    trigger("filter.faces");
    if (w.viewport()->selectionFilter() != T{TopAbs_EDGE, TopAbs_VERTEX} || checked("filter.faces") || !checked("filter.vertices"))
      return fail("selection filters: combined check items");
    trigger("filter.components");
    if (!w.componentPriority() || !w.viewport()->selectionFilter().empty() || !checked("filter.bodies") || !checked("filter.components"))
      return fail("selection filters: components");
    trigger("filter.all");
    if (w.componentPriority() || checked("filter.components")) return fail("selection filters: select all");
    w.viewport()->setSelectionFilter(was);
  }

  // Marking menu: Create Sketch from the ring starts plane picking / sketch.
  s.newDocument();
  {
    auto* mm = w.openMarkingMenu(QPoint(400, 400));
    if (!mm || !mm->triggerForTest(QStringLiteral("Extrude"))) return fail("marking menu Extrude");
    QApplication::processEvents();
    auto* exm = w.findChild<tsr::app::CommandDialog*>(QStringLiteral("tsr.feature.extrude"));
    if (!exm) return fail("marking menu did not start Extrude");
    exm->reject();
    QApplication::processEvents();
  }
  std::puts("smoke: OK");
  return 0;
}

} // namespace

// Where things are on screen, for an external input driver: the window, the
// canvas, every named visible button / field / combo, open panels, and (in
// a sketch) where sketch points (0,0), (1,0) and (0,1) cm appear.
// The window plus any tool windows / panels drawn over it.
QPixmap grabWindowWithPanels(QWidget& window) {
  QPixmap shot = window.grab();
  QPainter p(&shot);
  for (QWidget* top : QApplication::topLevelWidgets())
    if (top != &window && top->isVisible() && top->parentWidget() == &window)
      p.drawPixmap(top->frameGeometry().topLeft() - window.frameGeometry().topLeft(), top->grab());
  return shot;
}

void writeLiveGeometry(tsr::app::MainWindow& w, const QString& file) {
  // Requests from the driver: a screenshot, or quitting.
  if (QFile req(file + QStringLiteral(".shot")); req.exists() && req.open(QIODevice::ReadOnly)) {
    const QString out = QString::fromUtf8(req.readAll()).trimmed();
    req.close();
    grabWindowWithPanels(w).save(out);
    QFile::remove(file + QStringLiteral(".shot"));
  }
  if (QFile::exists(file + QStringLiteral(".quit"))) {
    QFile::remove(file + QStringLiteral(".quit"));
    QApplication::exit(0);
    return;
  }
  auto rect = [](QWidget* x) {
    const QPoint p = x->mapToGlobal(QPoint(0, 0));
    return QJsonArray{p.x(), p.y(), x->width(), x->height()};
  };
  QJsonObject o;
  o[QStringLiteral("window")] = rect(&w);
  o[QStringLiteral("viewport")] = rect(w.viewport());
  QJsonObject widgets;
  for (QWidget* x : w.findChildren<QWidget*>()) {
    if (x->objectName().isEmpty() || !x->isVisible()) continue;
    if (!qobject_cast<QAbstractButton*>(x) && !qobject_cast<QLineEdit*>(x) && !qobject_cast<QComboBox*>(x) &&
        !qobject_cast<QAbstractSpinBox*>(x) && !qobject_cast<QAbstractSlider*>(x) && !qobject_cast<QAbstractItemView*>(x) &&
        !x->property("panel").toBool())
      continue;
    // The first visible one of a name wins (ribbon buttons before menu copies).
    if (!widgets.contains(x->objectName())) widgets[x->objectName()] = rect(x);
  }
  // Popups (menus, value suggestions) are windows of their own.
  for (QWidget* top : QApplication::topLevelWidgets())
    if (top != &w && top->isVisible() && !top->objectName().isEmpty() && !widgets.contains(top->objectName()))
      widgets[top->objectName()] = rect(top);
  // Entries of an open menu, by action name.
  for (QWidget* top : QApplication::topLevelWidgets())
    if (auto* m = qobject_cast<QMenu*>(top); m && m->isVisible())
      for (QAction* a : m->actions()) {
        if (a->objectName().isEmpty() || !a->isVisible() || widgets.contains(a->objectName())) continue;
        const QRect r = m->actionGeometry(a);
        const QPoint p = m->mapToGlobal(r.topLeft());
        widgets[a->objectName()] = QJsonArray{p.x(), p.y(), r.width(), r.height()};
      }
  o[QStringLiteral("widgets")] = widgets;
  // Change Parameters, when open: each parameter's star and name cells.
  for (auto* pd : w.findChildren<tsr::app::ParametersDialog*>())
    if (pd->isVisible()) {
      QJsonObject rows;
      const auto pts = pd->rowPoints();
      for (auto it = pts.begin(); it != pts.end(); ++it)
        rows[it.key()] = QJsonArray{it.value().first.x(), it.value().first.y(), it.value().second.x(), it.value().second.y()};
      o[QStringLiteral("parameters")] = rows;
      o[QStringLiteral("parameterRows")] = pd->visibleParameterRows();
    }
  o[QStringLiteral("tooltip")] = QToolTip::isVisible() ? QToolTip::text() : QString();
  o[QStringLiteral("readout")] = w.selectionReadout();
  {
    // Timeline items by feature name (centre, global coordinates).
    QJsonObject items;
    tsr::app::TimelineBar* tl = w.timeline();
    for (int i = 0; i < tl->count(); ++i) {
      const QPoint g = tl->viewport()->mapToGlobal(tl->entryRect(i).center());
      items[tl->entry(i).name] = QJsonArray{g.x(), g.y()};
    }
    o[QStringLiteral("timeline")] = items;
    // Browser items by text (first visible one wins), centre in global coordinates.
    QJsonObject tree;
    QTreeWidget* br = w.browser();
    for (QTreeWidgetItemIterator it(br); *it; ++it) {
      const QRect r = br->visualItemRect(*it);
      if (r.isEmpty() || tree.contains((*it)->text(0))) continue;
      const QPoint g = br->viewport()->mapToGlobal(r.center());
      tree[(*it)->text(0)] = QJsonArray{g.x(), g.y()};
    }
    o[QStringLiteral("browser")] = tree;
  }
  {
    // World axes (1 cm each) on screen: an affine map for the (orthographic) view.
    auto at = [&](double x, double y, double z) {
      // Sub-pixel: a whole-pixel error would grow with the distance from the origin.
      const QPointF g = QPointF(w.viewport()->mapToGlobal(QPoint(0, 0))) + w.viewport()->toWidget(gp_Pnt(x, y, z));
      return QJsonArray{g.x(), g.y()};
    };
    o[QStringLiteral("world")] = QJsonObject{{QStringLiteral("o"), at(0, 0, 0)}, {QStringLiteral("x"), at(1, 0, 0)},
                                             {QStringLiteral("y"), at(0, 1, 0)}, {QStringLiteral("z"), at(0, 0, 1)}};
  }
  if (const auto h = w.viewport()->dragArrowHandle()) {
    const QPoint g = w.viewport()->mapToGlobal(h->toPoint());
    o[QStringLiteral("arrow")] = QJsonArray{g.x(), g.y()};
  }
  if (w.viewport()->triadShown()) {
    QJsonArray handles;
    for (int i = 0; i < 9; ++i) {
      const QPoint g = w.viewport()->mapToGlobal(w.viewport()->triadHandle(i).value_or(QPointF()).toPoint());
      handles.append(QJsonArray{g.x(), g.y()});
    }
    o[QStringLiteral("triad")] = handles;
  }
  if (const auto h = w.viewport()->dragArrowHandle(1)) {
    const QPoint g = w.viewport()->mapToGlobal(h->toPoint());
    o[QStringLiteral("arrow2")] = QJsonArray{g.x(), g.y()};
  }
  if (w.viewport()->planePicking()) {
    QJsonObject planes;
    for (const auto& [spec, p] : w.viewport()->planeCentres()) {
      const QPoint g = w.viewport()->mapToGlobal(w.viewport()->toWidget(p).toPoint());
      planes[QString::fromStdString(spec)] = QJsonArray{g.x(), g.y()};
    }
    o[QStringLiteral("planes")] = planes;
  }
  if (auto* ed = w.sketchEditor()) {
    auto at = [&](double x, double y) {
      const QPointF g = QPointF(w.viewport()->mapToGlobal(QPoint(0, 0))) +
                        w.viewport()->toWidget(tsr::sketch::toWorld(ed->frame(), x, y));
      return QJsonArray{g.x(), g.y()};
    };
    o[QStringLiteral("sketch")] = QJsonObject{{QStringLiteral("o"), at(0, 0)}, {QStringLiteral("x"), at(1, 0)},   // 1 cm = 10 mm
                                              {QStringLiteral("y"), at(0, 1)}};
  }
  QFile f(file + QStringLiteral(".tmp"));
  if (f.open(QIODevice::WriteOnly)) {
    f.write(QJsonDocument(o).toJson(QJsonDocument::Compact));
    f.close();
    QFile::remove(file);
    QFile::rename(file + QStringLiteral(".tmp"), file);
  }
}

int main(int argc, char** argv) {
  // OCCT's OpenGL driver on Kubuntu talks GLX, so on a Wayland desktop run
  // through XWayland unless the user chose a platform explicitly.
  if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM") && qEnvironmentVariableIsSet("WAYLAND_DISPLAY") &&
      qEnvironmentVariableIsSet("DISPLAY"))
    qputenv("QT_QPA_PLATFORM", "xcb");
  QApplication::setAttribute(Qt::AA_ShareOpenGLContexts);

  QApplication app(argc, argv);
  QApplication::setApplicationName(QStringLiteral("Tessera"));
  QApplication::setOrganizationDomain(QStringLiteral("tessera.org"));
  QApplication::setApplicationVersion(QStringLiteral(TSR_VERSION_STRING));
  QApplication::setDesktopFileName(QStringLiteral("org.tessera.Tessera"));
  QApplication::setWindowIcon(QIcon::fromTheme(QStringLiteral("org.tessera.Tessera")));
  tsr::app::Theme::instance().apply(tsr::app::Theme::saved(), /*save=*/false);

  QCommandLineParser parser;
  parser.setApplicationDescription(QStringLiteral("Tessera — precision, joined."));
  parser.addHelpOption();
  parser.addVersionOption();
  QCommandLineOption smokeOpt(QStringLiteral("smoke"), QStringLiteral("Run the GUI smoke test and exit."));
  QCommandLineOption scriptOpt(QStringLiteral("script"), QStringLiteral("Run a Python script after startup."),
                               QStringLiteral("file.py"));
  QCommandLineOption shotOpt(QStringLiteral("screenshot"),
                             QStringLiteral("Save a PNG of the window once it has rendered, then exit."),
                             QStringLiteral("file.png"));
  QCommandLineOption editSketchOpt(QStringLiteral("edit-sketch"),
                                   QStringLiteral("Open this sketch in sketch mode after startup (screenshots)."),
                                   QStringLiteral("name"));
  parser.addOption(editSketchOpt);
  QCommandLineOption commandOpt(QStringLiteral("start-command"),
                                QStringLiteral("Open this command's dialog after startup (screenshots)."), QStringLiteral("id"));
  parser.addOption(commandOpt);
  QCommandLineOption hudOpt(QStringLiteral("demo-hud"), QStringLiteral("Start a rectangle with its size boxes (screenshots)."));
  parser.addOption(hudOpt);
  // Live GUI testing on a (virtual) X display: an external driver injects real
  // mouse/keyboard events (scripts/xdrive.py) and reads where things are.
  QCommandLineOption geometryOpt(QStringLiteral("live-geometry"),
                                 QStringLiteral("Keep writing widget and sketch positions (screen pixels) to this JSON file."),
                                 QStringLiteral("file"));
  parser.addOption(geometryOpt);
  QCommandLineOption saveExitOpt(QStringLiteral("save-on-exit"), QStringLiteral("Save the design here when quitting."),
                                 QStringLiteral("file"));
  parser.addOption(saveExitOpt);
  QCommandLineOption quitOpt(QStringLiteral("quit-after"), QStringLiteral("Quit after this many milliseconds."),
                             QStringLiteral("ms"));
  parser.addOption(quitOpt);
  QCommandLineOption sizeOpt(QStringLiteral("window-size"), QStringLiteral("Start with the window this size (e.g. 1000x760)."),
                             QStringLiteral("WxH"));
  parser.addOption(sizeOpt);
  QCommandLineOption glCheckOpt(QStringLiteral("gl-check"),
                                QStringLiteral("Open the window, check the 3D view draws, print the graphics it runs on, and exit "
                                               "(0: it works)."));
  parser.addOption(glCheckOpt);
  parser.addOption(smokeOpt);
  parser.addOption(scriptOpt);
  parser.addOption(shotOpt);
  QCommandLineOption iconSheetOpt(QStringLiteral("icon-sheet"), QStringLiteral("Save every icon, ribbon size, to FILE and exit."),
                                  QStringLiteral("file"));
  parser.addOption(iconSheetOpt);
  QCommandLineOption drawingOpt(QStringLiteral("drawing"),
                                QStringLiteral("Open a drawing of the design, add a dimension, write PREFIX.pdf, "
                                               "PREFIX.dxf and PREFIX.png, then exit."),
                                QStringLiteral("prefix"));
  parser.addOption(drawingOpt);
  parser.addPositionalArgument(QStringLiteral("file"), QStringLiteral("Design to open (.tsr)."), QStringLiteral("[file]"));
  parser.process(app);

  tsr::doc::Session session;
  tsr::api::PythonHost python(session);
  tsr::app::MainWindow window(session, python);

  if (!parser.positionalArguments().isEmpty()) {
    try {
      session.open(parser.positionalArguments().first().toStdString());
    } catch (const std::exception& e) {
      std::fprintf(stderr, "tessera: %s\n", e.what());
    }
  }

  if (parser.isSet(iconSheetOpt)) {
    // Every icon at ribbon size (and 16 px) on the window's own background.
    const QStringList names = tsr::app::iconNames();
    const int cols = 10, cw = 120, ch = 78;
    QImage sheet(cols * cw, ((static_cast<int>(names.size()) + cols - 1) / cols) * ch, QImage::Format_ARGB32);
    sheet.fill(window.palette().color(QPalette::Window));
    QPainter p(&sheet);
    p.setPen(window.palette().color(QPalette::WindowText));
    QFont f = p.font();
    f.setPointSizeF(7.5);
    p.setFont(f);
    for (int i = 0; i < static_cast<int>(names.size()); ++i) {
      const int x = (i % cols) * cw, y = (i / cols) * ch;
      const QIcon ic = tsr::app::icon(names[i]);
      p.drawPixmap(x + 30, y + 6, ic.pixmap(30, 30));
      p.drawPixmap(x + 72, y + 13, ic.pixmap(16, 16));
      p.drawText(QRect(x, y + 44, cw, 30), Qt::AlignHCenter | Qt::AlignTop, names[i]);
    }
    p.end();
    return sheet.save(parser.value(iconSheetOpt)) ? 0 : 1;
  }
  if (parser.isSet(sizeOpt)) {
    const QStringList wh = parser.value(sizeOpt).split(QLatin1Char('x'));
    if (wh.size() == 2 && wh[0].toInt() > 0 && wh[1].toInt() > 0) window.resize(wh[0].toInt(), wh[1].toInt());
  }
  if (parser.isSet(smokeOpt)) {
    window.show();
    return smoke(window, session);
  }
  if (parser.isSet(glCheckOpt)) {
    // A real check on the machine's own graphics: the view must start, and
    // what it drew must not be blank (a gradient, the grid and the cube).
    window.show();
    QTimer::singleShot(2000, &app, [&window] {
      tsr::app::Viewport* v = window.viewport();
      QString problem = v->unavailableReason();
      if (problem.isEmpty() && v->glInfo().isEmpty()) problem = QStringLiteral("the 3D view did not start");
      if (problem.isEmpty()) {
        const QImage img = v->grabFramebuffer();
        QSet<QRgb> colours;
        for (int y = 0; y < img.height() && colours.size() <= 64; y += std::max(1, img.height() / 40))
          for (int x = 0; x < img.width() && colours.size() <= 64; x += std::max(1, img.width() / 40)) colours.insert(img.pixel(x, y));
        if (img.isNull() || colours.size() < 8) problem = QStringLiteral("the 3D view drew nothing (blank)");
      }
      if (problem.isEmpty()) std::printf("3D view: OK | %s\n", qPrintable(v->glInfo()));
      else std::printf("3D view: FAILED | %s | %s\n", qPrintable(problem), qPrintable(v->glInfo()));
      std::fflush(stdout);
      QApplication::exit(problem.isEmpty() ? 0 : 1);
    });
    return app.exec();
  }

  window.show();
  if (parser.isSet(geometryOpt)) {
    const QString file = parser.value(geometryOpt);
    auto* timer = new QTimer(&window);
    QObject::connect(timer, &QTimer::timeout, &window, [&window, file] { writeLiveGeometry(window, file); });
    timer->start(200);
  }
  if (parser.isSet(saveExitOpt)) {
    const std::string out = parser.value(saveExitOpt).toStdString();
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &window, [&session, out] {
      try {
        session.save(out);
      } catch (const std::exception& e) {
        std::fprintf(stderr, "tessera: save-on-exit: %s\n", e.what());
      }
    });
  }
  if (parser.isSet(quitOpt))
    QTimer::singleShot(parser.value(quitOpt).toInt(), &app, [] { QApplication::exit(0); });
  // Autosave for recovery; the offer to recover only when started by a person
  // (not by tests, scripts or screenshots).
  {
    const bool automated = parser.isSet(geometryOpt) || parser.isSet(quitOpt) || parser.isSet(scriptOpt) ||
                           parser.isSet(shotOpt) || parser.isSet(drawingOpt) || parser.isSet(commandOpt) ||
                           parser.isSet(editSketchOpt) || parser.isSet(hudOpt) || qEnvironmentVariableIsSet("TSR_NO_RECOVERY");
    window.enableAutosave(!automated);
  }
  if (parser.isSet(scriptOpt)) {
    const auto r = python.runScript(parser.value(scriptOpt).toStdString());
    std::fputs(r.output.c_str(), stdout);
    if (!r.ok) {
      std::fprintf(stderr, "tessera: script failed: %s\n", r.error.c_str());
      return 1;
    }
    window.viewport()->fitAll();
  }
  if (parser.isSet(hudOpt)) {
    QTimer::singleShot(500, &window, [&window] {
      if (auto* ed = window.startSketch(QStringLiteral("XY"))) {
        ed->setTool(tsr::app::SketchEditor::Tool::Rectangle);
        ed->clickAt(0, 0);
        ed->hoverAt(4.0, 2.5);
      }
    });
  }
  if (parser.isSet(commandOpt)) {
    const QString id = parser.value(commandOpt);
    QTimer::singleShot(400, &window, [&window, id] {
      // Ribbon tools that are not document commands ("ui.changeParameters").
      if (id.startsWith(QLatin1String("ui."))) {
        if (auto* a = window.ribbon()->findChild<QAction*>(id)) a->trigger();
        return;
      }
      window.startCommand(id);
    });
  }
  if (parser.isSet(editSketchOpt)) {
    // After the window is up, as when a user double-clicks the sketch.
    const std::string name = parser.value(editSketchOpt).toStdString();
    QTimer::singleShot(400, &window, [&window, &session, name] {
      for (const auto& f : session.document().features())
        if (f.name == name) window.editSketch(f.id);
    });
  }
  if (parser.isSet(drawingOpt)) {
    const QString prefix = parser.value(drawingOpt);
    QTimer::singleShot(300, &window, [&window, prefix] {
      tsr::app::DrawingWindow* d = window.openDrawing();
      // Section A-A through the middle (seen from the right) and a detail of the front view.
      d->setSection(1, 0.0);
      bool detail = d->addDetail(QStringLiteral("front"), QPointF(0, 0), QPointF(8, 0), 2);
      {
        // A rectangular boundary: the detail view as wide, its corners filled.
        const double round = d->viewWidth(QStringLiteral("detail"));
        d->setDetailRectangular(true);
        const double square = d->viewWidth(QStringLiteral("detail"));
        detail = detail && d->detailRectangular() && std::abs(round - square) < 1e-6 && square > 0;
        if (!detail) std::fprintf(stderr, "detail rectangle: %g / %g\n", round, square);
        d->setDetailRectangular(false);
      }
      // Diameter notes: the two mounting holes share one note.
      d->setHoleNotes(true);
      const QStringList notes = d->holeNotes();
      (void)d->grab().save(prefix + QStringLiteral("_notes.png"));
      d->setHoleNotes(false);
      const bool notesOk = std::any_of(notes.begin(), notes.end(), [](const QString& n) {
        return n.startsWith(QStringLiteral("2× ")) && n.contains(QString::fromUtf8("\u23006"));
      });
      if (!notesOk) std::fprintf(stderr, "diameter notes: %s\n", qPrintable(notes.join(QStringLiteral(" | "))));
      detail = detail && notesOk;
      // Hole table: the through hole (A1, the largest) and the two mounting holes
      // (B1, B2) from the top view's lower-left corner; the sphere and boss are not holes.
      d->setHoleTable(true);
      const QStringList holeRows = d->holeTableRows();
      (void)d->grab().save(prefix + QStringLiteral("_holes.png"));
      d->setHoleTable(false);
      const QString dia = QString::fromUtf8("\u2300");
      const bool holesOk = holeRows == QStringList{QStringLiteral("A1 | 40 | 25 | ") + dia + QStringLiteral("16"),
                                                    QStringLiteral("B1 | 10 | 25 | ") + dia + QStringLiteral("6"),
                                                    QStringLiteral("B2 | 70 | 25 | ") + dia + QStringLiteral("6")};
      if (!holesOk) std::fprintf(stderr, "hole table: %s\n", qPrintable(holeRows.join(QStringLiteral(" / "))));
      detail = detail && holesOk;
      const int hatches = d->hatchCount();
      const int hatchDirs = d->hatchDirections();
      // Section hatching by material family.
      using DW = tsr::app::DrawingWindow;
      detail = detail && DW::hatchFamily(QStringLiteral("Steel AISI 1020")) == QLatin1String("steel") &&
               DW::hatchFamily(QStringLiteral("Cast Iron")) == QLatin1String("steel") &&
               DW::hatchFamily(QStringLiteral("Brass")) == QLatin1String("brass") &&
               DW::hatchFamily(QStringLiteral("ABS Plastic")) == QLatin1String("plastic") &&
               DW::hatchFamily(QStringLiteral("Aluminum 6061")).isEmpty() && DW::hatchFamily(QString()).isEmpty();
      // Section Line: clicked 10 mm right of the Front view's middle, the
      // vertical cut moves there (and back to the middle).
      {
        const bool placed = d->placeSectionLine(QPointF(10, 0));
        const double off = d->sectionOffset();
        detail = detail && placed && off > 0.05 && off < 100;
        if (!(placed && off > 0.05)) std::fprintf(stderr, "section line: %d %g\n", placed, off);
        d->setSection(1, 0.0);
      }
      // Hidden lines in the isometric view, when asked for.
      if (auto* isoHidden = d->findChild<QCheckBox*>(QStringLiteral("isoHidden"))) {
        const int before = d->layerItemCount(QStringLiteral("HIDDEN"));
        isoHidden->setChecked(true);
        const int after = d->layerItemCount(QStringLiteral("HIDDEN"));
        isoHidden->setChecked(false);
        if (after <= before) std::fprintf(stderr, "iso hidden lines: %d -> %d\n", before, after);
        detail = detail && after > before;
      } else {
        detail = false;
      }
      // A half section: half the cut faces' hatching.
      d->setHalfSection(true);
      const int halfHatches = d->hatchCount();
      d->setHalfSection(false);
      if (!(halfHatches > 0 && halfHatches < hatches))
        std::fprintf(stderr, "half section: %d hatch lines of %d\n", halfHatches, hatches);
      detail = detail && halfHatches > 0 && halfHatches < hatches;
      const int centres = d->centreMarkCount();
      const int parts = d->partsListRows();
      QStringList quantities;
      for (int q : d->partsListQuantities()) quantities << QString::number(q);
      const int dimsBefore = d->dimensionCount();
      // A hand-placed dimension too: across the front view's bottom corners.
      const bool added = d->addDimension(QStringLiteral("front"), QPointF(-10, 0), QPointF(10, 0), QPointF(0, -30)) &&
                         d->addAngleDimension(QStringLiteral("front"), QPointF(0, 0), QPointF(10, 0), QPointF(0, -10),
                                              QPointF(7, -7));
      d->addNote(QPointF(30, 250), QStringLiteral("BREAK ALL SHARP EDGES"));
      d->addNote(QPointF(30, 240), QStringLiteral("⌖|⌀0.1|A|B"));   // a feature control frame
      d->addNote(QPointF(80, 240), QStringLiteral("datum:A"));
      d->addNote(QPointF(110, 245), QStringLiteral("surface:Ra 1.6"));
      d->addNote(QPointF(140, 245), QStringLiteral("weld:5|TIG"));
      d->addNote(QPointF(180, 245), QStringLiteral("weld:V 6"));
      const bool symbols = d->finishSymbolCount() == 1 && d->weldSymbolCount() == 2;
      d->setDimensionSuffix(0, QStringLiteral("±0.1"));   // the hand-placed linear dimension
      // A second one, vertical, with a stacked limit tolerance.
      d->addDimension(QStringLiteral("right"), QPointF(0, -10), QPointF(0, 10), QPointF(-25, 0));
      d->setDimensionSuffix(2, QStringLiteral("+0.1/-0.05"));
      // Base view Right: the Front view now shows the model's right side, so
      // the front view is as wide as the model is deep.
      // Break: the Front view leaves out its middle; the overall dimensions
      // still read the true lengths.
      d->addSheet();
      const double frontWhole = d->viewSize(QStringLiteral("front")).width();
      QStringList dimsWhole = d->dimensionTexts();
      d->setBreak(true);
      const double frontBroken = d->viewSize(QStringLiteral("front")).width();
      QStringList dimsBroken = d->dimensionTexts();
      (void)d->grab().save(prefix + QStringLiteral("_break.png"));
      // Placed by hand: 10 % kept at the start, 20 % at the end.
      d->setBreakKeep(10, 20);
      const double frontHand = d->viewSize(QStringLiteral("front")).width();
      QStringList dimsHand = d->dimensionTexts();
      dimsHand.sort();
      const bool handOk = frontHand > 0.3 * frontWhole && frontHand < 0.4 * frontWhole;
      if (!handOk) std::fprintf(stderr, "break by hand: %g of %g\n", frontHand, frontWhole);
      d->setBreakKeep(30, 30);
      // Dragged on the sheet: the start's line 10 % of the length on, the
      // end's line 10 % back.
      const double len = frontWhole;
      const bool dragOk = d->dragBreak(QStringLiteral("front"), -1, 0.1 * len) && d->breakKeep() == 40 &&
                          d->dragBreak(QStringLiteral("front"), 1, -0.1 * len) && d->breakKeepEnd() == 40;
      if (!dragOk) std::fprintf(stderr, "break drag: %d %d\n", d->breakKeep(), d->breakKeepEnd());
      d->setBreakKeep(30, 30);
      // A second break further along (80 - 95 %): two gaps, the dimensions
      // still true; its end line dragged back 5 %.
      d->setMoreBreaks(QStringLiteral("80-95"));
      const double frontTwo = d->viewSize(QStringLiteral("front")).width();
      QStringList dimsTwo = d->dimensionTexts();
      dimsTwo.sort();
      (void)d->grab().save(prefix + QStringLiteral("_breaks2.png"));
      const bool twoDrag = d->dragBreak(QStringLiteral("front"), 1, -0.05 * len, 0) && d->moreBreaks() == QLatin1String("80-90");
      const bool twoOk = d->breakCount(QStringLiteral("front")) == 2 && frontTwo > 0.5 * frontWhole &&
                         frontTwo < 0.56 * frontWhole && twoDrag;
      if (!twoOk)
        std::fprintf(stderr, "two breaks: %d, %g of %g, %s\n", d->breakCount(QStringLiteral("front")), frontTwo, frontWhole,
                     qPrintable(d->moreBreaks()));
      d->setMoreBreaks(QString());
      dimsWhole.sort();
      dimsBroken.sort();
      d->removeSheet(1);
      const bool breakOk = frontBroken < 0.7 * frontWhole && frontBroken > 0.6 * frontWhole && dimsWhole == dimsBroken &&
                           !dimsWhole.isEmpty() && handOk && dimsHand == dimsWhole && dragOk && twoOk && dimsTwo == dimsWhole;
      if (!breakOk)
        std::fprintf(stderr, "break: %g -> %g, %s | %s\n", frontWhole, frontBroken, qPrintable(dimsWhole.join(',')),
                     qPrintable(dimsBroken.join(',')));
      // Projected views keep in line with the Front view: Top dragged sideways
      // stays in its column, Right dragged up stays on its row, and moving
      // the Front view carries both along.
      bool alignOk = false;
      {
        const QPointF f0 = d->viewPos(QStringLiteral("front")), t0 = d->viewPos(QStringLiteral("top")),
                      r0 = d->viewPos(QStringLiteral("right"));
        d->moveViewForTest(QStringLiteral("top"), QPointF(30, -10));
        d->moveViewForTest(QStringLiteral("right"), QPointF(15, 25));
        const QPointF t1 = d->viewPos(QStringLiteral("top")), r1 = d->viewPos(QStringLiteral("right"));
        d->moveViewForTest(QStringLiteral("front"), QPointF(8, 6));
        const QPointF f2 = d->viewPos(QStringLiteral("front")), t2 = d->viewPos(QStringLiteral("top")),
                      r2 = d->viewPos(QStringLiteral("right"));
        auto same = [](QPointF a, QPointF b) { return std::abs(a.x() - b.x()) < 1e-9 && std::abs(a.y() - b.y()) < 1e-9; };
        alignOk = same(t1, QPointF(t0.x(), t0.y() - 10)) && same(r1, QPointF(r0.x() + 15, r0.y())) &&
                  same(f2, f0 + QPointF(8, 6)) && same(t2, t1 + QPointF(8, 6)) && same(r2, r1 + QPointF(8, 6)) &&
                  std::abs(t2.x() - f2.x()) < 1e-9 && std::abs(r2.y() - f2.y()) < 1e-9;
        if (!alignOk)
          std::fprintf(stderr, "aligned views: top (%g,%g)->(%g,%g)->(%g,%g) right (%g,%g)->(%g,%g)->(%g,%g) front (%g,%g)->(%g,%g)\n",
                       t0.x(), t0.y(), t1.x(), t1.y(), t2.x(), t2.y(), r0.x(), r0.y(), r1.x(), r1.y(), r2.x(), r2.y(),
                       f0.x(), f0.y(), f2.x(), f2.y());
      }
      // Auxiliary view square to a level line of the Front view: it looks
      // down on the model, as the Top view does (the same size).
      d->addSheet();
      const int viewsPlain = d->viewCount();
      const bool auxAdded = d->addAuxiliary(QStringLiteral("front"), QPointF(-10, 0), QPointF(10, 0));
      const QSizeF auxSize = d->viewSize(QStringLiteral("aux")), topSize = d->viewSize(QStringLiteral("top"));
      const bool auxOk = auxAdded && d->viewCount() == viewsPlain + 1 && std::abs(auxSize.width() - topSize.width()) < 1e-6 &&
                         std::abs(auxSize.height() - topSize.height()) < 1e-6;
      if (!auxOk)
        std::fprintf(stderr, "aux: %d %g x %g vs top %g x %g\n", auxAdded, auxSize.width(), auxSize.height(),
                     topSize.width(), topSize.height());
      // A second one square to a plumb line of the Front view: the Right view
      // turned a quarter (the line runs left to right in it).
      const bool aux2 = d->addAuxiliary(QStringLiteral("front"), QPointF(0, -10), QPointF(0, 10)) &&
                        d->viewCount() == viewsPlain + 2 &&
                        std::abs(d->viewSize(QStringLiteral("aux2")).width() - d->viewSize(QStringLiteral("right")).height()) < 1e-6 &&
                        std::abs(d->viewSize(QStringLiteral("aux2")).height() - d->viewSize(QStringLiteral("right")).width()) < 1e-6;
      if (!aux2)
        std::fprintf(stderr, "aux2: %g x %g vs right %g x %g\n", d->viewSize(QStringLiteral("aux2")).width(),
                     d->viewSize(QStringLiteral("aux2")).height(), d->viewSize(QStringLiteral("right")).width(),
                     d->viewSize(QStringLiteral("right")).height());
      d->removeSheet(1);
      const QSizeF rightBefore = d->viewSize(QStringLiteral("right"));
      d->addSheet();
      d->setBaseView(3);
      const QSizeF frontNow = d->viewSize(QStringLiteral("front"));
      d->removeSheet(1);
      const bool baseOk = std::abs(frontNow.width() - rightBefore.width()) < 1e-6 &&
                          std::abs(frontNow.height() - rightBefore.height()) < 1e-6 && d->sheetCount() == 1 &&
                          std::abs(d->viewSize(QStringLiteral("right")).width() - rightBefore.width()) < 1e-6;
      // A second sheet: the same views, none of the first sheet's dimensions
      // or notes; back on the first, they are all there.
      const int dimsSheet1 = d->dimensionCount();
      d->addSheet();
      d->addNote(QPointF(30, 250), QStringLiteral("SHEET TWO"));
      const bool sheet2 = d->sheetCount() == 2 && d->currentSheet() == 1 && d->dimensionCount() < dimsSheet1;
      d->setCurrentSheet(0);
      const bool sheets = sheet2 && d->dimensionCount() == dimsSheet1;
      const bool pdf = d->exportPdf(prefix + QStringLiteral(".pdf"));
      const bool dxf = d->exportDxf(prefix + QStringLiteral(".dxf"));
      const bool png = d->grab().save(prefix + QStringLiteral(".png"));
      // Kept with the design: closed and opened again, it comes back the same.
      const int views = d->viewCount(), dims = d->dimensionCount();
      const double scale = d->scale();
      d->close();   // deleted on close: not used after this
      QApplication::processEvents();
      const QString drawingName = QStringLiteral("Drawing1");
      tsr::app::DrawingWindow* again = window.openDrawing(drawingName);
      const bool kept = again->viewCount() == views && again->dimensionCount() == dims && again->hatchCount() == hatches &&
                        again->sheetCount() == 2 && again->currentSheet() == 0;
      again->close();
      QApplication::processEvents();
      // A second drawing of the same design: its own name, the first kept.
      tsr::app::DrawingWindow* second = window.openDrawing();
      const bool two = second->drawingName() == QLatin1String("Drawing2") && window.drawings().size() == 2 &&
                       second->dimensionCount() < dims;
      second->close();
      QApplication::processEvents();
      const bool several = two && window.drawings().size() == 2 && window.drawings()[0].first == drawingName;
      std::printf("drawing: views=%d dims=%d added=%d scale=%g pdf=%d dxf=%d png=%d hatch=%d hatchdirs=%d detail=%d centres=%d kept=%d parts=%d qty=%s sheets=%d symbols=%d drawings=%d\n",
                  views, dimsBefore, dims - dimsBefore, scale, pdf, dxf, png, hatches, hatchDirs,
                  detail, centres, kept, parts, qPrintable(quantities.join(QLatin1Char(','))), sheets, symbols, several);
      if (!added) std::fprintf(stderr, "drawing: no front view to dimension\n");
      std::fflush(stdout);
      QApplication::exit(pdf && dxf && png && views == 6 && hatches > 0 && detail && centres > 0 && kept && sheets && symbols && baseOk && several && breakOk && auxOk && aux2 && alignOk ? 0 : 1);
    });
  }
  if (parser.isSet(shotOpt)) {
    const QString out = parser.value(shotOpt);
    QTimer::singleShot(1500, &window, [&window, out] {
      // The window plus any tool windows open over it (Parameters, Measure).
      const bool ok = grabWindowWithPanels(window).save(out);
      std::fprintf(ok ? stdout : stderr, "screenshot %s: %s\n", ok ? "saved" : "FAILED", qPrintable(out));
      const bool view3d = window.viewport()->available();
      if (!view3d) std::fprintf(stderr, "screenshot: %s\n", qPrintable(window.viewport()->unavailableReason()));
      QApplication::exit(!ok ? 1 : view3d ? 0 : 3); // 3: window fine, but no 3D view
    });
  }
  return app.exec();
}
