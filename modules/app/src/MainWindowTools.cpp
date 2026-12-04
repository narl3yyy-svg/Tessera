// MainWindow: tools that are not timeline features. INSPECT (Measure,
// Interference, Section Analysis, Center of Mass), INSERT, SELECT, the File
// menu's Export / 3D Print / Capture Image, Preferences, grid and units.
#include "CommandDialog.h"
#include "Icons.h"
#include "MainWindow.h"
#include "ParametersDialog.h"
#include "SketchEditor.h"
#include "Theme.h"
#include "Viewport.h"

#include "tsr/core/Units.h"
#include "tsr/doc/DocCommands.h"
#include "tsr/kernel/Io.h"
#include "tsr/kernel/Kernel.h"
#include "tsr/sketch/SketchGeometry.h"

#include <nlohmann/json.hpp>

#include <TopoDS.hxx>

#include <GProp_GProps.hxx>

#include <BRepGProp.hxx>

#include <BRepAdaptor_Surface.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepTools.hxx>

#include <QButtonGroup>
#include <QGridLayout>
#include <QPainter>
#include <QToolButton>
#include <QPixmap>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QFileSystemWatcher>
#include <QSlider>
#include <QSpinBox>
#include <QTimer>
#include <QStatusBar>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTableWidget>
#include <QElapsedTimer>
#include <QHeaderView>
#include <QVBoxLayout>

#include <BRepAlgoAPI_Common.hxx>
#include <BRep_Builder.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS_Compound.hxx>
#include <cctype>

#include <cmath>

namespace tsr::app {

namespace {
QString qs(const std::string& s) { return QString::fromStdString(s); }

QDialog* toolWindow(QWidget* parent, const QString& title) {
  auto* d = new QDialog(parent);
  d->setWindowTitle(title);
  d->setWindowFlag(Qt::Tool);
  d->setAttribute(Qt::WA_DeleteOnClose);
  return d;
}
} // namespace

Unit MainWindow::lengthUnit() const {
  return parseUnit(session_.document().lengthUnit()).value_or(Unit::Millimeter);
}

QString MainWindow::formatLength(double cm) const {
  const Unit u = lengthUnit();
  return QStringLiteral("%1 %2").arg(fromInternal(cm, u), 0, 'f', u == Unit::Inch ? 4 : 3).arg(qs(std::string(unitSymbol(u))));
}

// ---------------------------------------------------------------------------
// Ribbon entries that are not document commands. Planned ones are shown
// disabled so the layout matches the familiar one, with a note.

void MainWindow::buildUiCommands() {
  auto add = [this](const char* panel, const char* id, const char* name, const char* icon, const char* tip,
                    const char* shortcut, std::function<void()> run) {
    uiCommands_.push_back({"Solid", panel, id, name, tip, icon, shortcut, static_cast<bool>(run), std::move(run)});
  };
  add("Modify", "ui.appearance", "Appearance", "appearance",
      "Colours bodies or single faces: pick a swatch, then click them.", "A",
      [this] { editAppearance(); });
  add("Modify", "ui.physicalMaterial", "Physical Material", "material",
      "Gives the selected bodies (or every body) a material: its density gives their mass.", "", [this] { editMaterial(); });
  add("Modify", "ui.computeAll", "Compute All", "compute", "Rebuilds every feature from the start.", "Ctrl+B", [this] {
    if (auto err = session_.computeAll(); !err.empty()) statusBar()->showMessage(qs(err), 5000);
    else statusBar()->showMessage(tr("Computed all features."), 3000);
  });
  add("Modify", "ui.changeParameters", "Change Parameters", "parameters",
      "User parameters and every feature's values in one table; expressions such as width / 2 + 3 mm.", "",
      [this] { showParameters(); });
  add("Assemble", "ui.driveJoints", "Drive Joints", "motion", "Moves a joint through its range; Play animates it.", "",
      [this] { driveJoints(); });
  add("Assemble", "ui.contactSets", "Contact Sets", "rigid",
      "Components that stop each other instead of passing through when joints are driven.", "",
      [this] { openContactSets(); });
  add("Assemble", "ui.motionStudy", "Motion Study", "motion",
      "Joint values at steps in time, played as an animation (kept with the design).", "",
      [this] { openMotionStudy(); });
  add("Assemble", "ui.motionLink", "Motion Link", "motion",
      "Links two joints: moving one moves the other (e.g. 360 deg of a turn slides a rack 10 mm).", "",
      [this] { openMotionLink(); });
  add("Configure", "ui.configure", "Configurations", "configure",
      "Design variants in a table: each row sets parameter values and which features are suppressed.", "",
      [this] { openConfigurations(); });
  add("Inspect", "ui.measure", "Measure", "measure", "Distance, angle, length, area and volume of picked items.", "I",
      [this] { openMeasure(); });
  add("Inspect", "ui.interference", "Interference", "interference", "Finds bodies that overlap.", "",
      [this] { checkInterference(); });
  add("Inspect", "ui.section", "Section Analysis", "section", "Cuts the view with a plane to look inside.", "",
      [this] { openSection(); });
  add("Inspect", "ui.centerOfMass", "Center of Mass", "com", "Shows the center of mass of the selected body.", "",
      [this] { showCenterOfMass(); });
  add("Inspect", "ui.zebra", "Zebra Analysis", "zebra", "Stripes that show how smoothly faces meet.", "",
      [this] { openAnalysis(0); });
  add("Inspect", "ui.draftAnalysis", "Draft Analysis", "draft",
      "Green: enough draft to release from a mould; yellow: not enough; red: undercut.", "", [this] { openAnalysis(1); });
  add("Inspect", "ui.curvatureMap", "Curvature Map Analysis", "curvature", "Colours faces by how curved they are.", "",
      [this] { openAnalysis(2); });
  add("Inspect", "ui.curvature", "Curvature Comb Analysis", "curvature", "Teeth along edges show their curvature.", "",
      [this] { openAnalysis(3); });
  add("Inspect", "ui.accessibility", "Accessibility Analysis", "accessibility",
      "Green: faces a tool from the chosen direction can reach; red: faces turned away.", "", [this] { openAnalysis(4); });
  add("Inspect", "ui.minimumRadius", "Minimum Radius Analysis", "min-radius",
      "Red where the surface curves tighter than a radius (a cutter that size cannot reach).", "", [this] { openAnalysis(5); });
  add("Inspect", "ui.componentColors", "Display Component Colors", "component",
      "Draws each component in a colour of its own (again to turn it off).", "Shift+N", [this] {
        componentColors_ = !componentColors_;
        refresh();
        statusBar()->showMessage(componentColors_ ? tr("Component colours on.") : tr("Component colours off."), 3000);
      });
  add("Inspect", "ui.isocurve", "Isocurve Analysis", "isocurve", "Shows the faces' surface lines (U and V).", "",
      [this] { openAnalysis(6); });
  add("Insert", "ui.insert", "Insert Mesh / CAD File", "insert", "Adds bodies from a STEP, IGES, STL or BREP file.", "",
      [this] { insertFile(); });
  add("Insert", "ui.insertDxf", "Insert DXF", "insert-2d", "A new sketch from a DXF drawing (lines, arcs, polylines, splines).",
      "", [this] { insertDxf(); });
  add("Insert", "ui.insertSvg", "Insert SVG", "insert-2d", "A new sketch from an SVG drawing (paths, shapes; curves exact).",
      "", [this] { insertDxf(true); });
  add("Insert", "ui.canvas", "Canvas", "image",
      "Places a reference image (PNG, JPEG ...) on a plane to trace over; edit its size and place from the Browser.", "",
      [this] { insertCanvas(); });
  add("Insert", "ui.decal", "Decal", "image",
      "Puts an image (a label, a logo) on a flat face: select the face first, then pick the image.", "",
      [this] { insertDecal(); });
  add("Select", "ui.select", "Select", "select",
      "Click a face or edge; drag a window (left to right) or crossing (right to left) box; click and hold for "
      "everything under the cursor (Select Other). Esc clears.", "",
      [this] { viewport_->setOrbitTool(false); viewport_->setPanTool(false); });
  add("Select", "ui.windowSelect", "Window Selection", "select",
      "Dragging draws a box: left to right picks what is wholly inside, right to left what it touches.", "", [this] {
        viewport_->setFreeformSelect(false);
        viewport_->setPaintSelect(false);
        statusBar()->showMessage(tr("Window selection."), 3000);
      });
  add("Select", "ui.freeformSelect", "Freeform Selection", "select",
      "Dragging draws a free outline; what lies inside it is picked.", "", [this] {
        viewport_->setFreeformSelect(true);
        statusBar()->showMessage(tr("Freeform selection: drag an outline round what to pick."), 3000);
      });
  add("Select", "ui.paintSelect", "Paint Selection", "select",
      "Dragging adds every face or edge the cursor passes over.", "", [this] {
        viewport_->setPaintSelect(true);
        statusBar()->showMessage(tr("Paint selection: drag across the faces or edges to pick."), 3000);
      });
  add("Select", "ui.createSelectionSet", "Create Selection Set", "select",
      "Keeps what is selected under a name (Browser > Selection Sets): click it there to select it again.", "",
      [this] {
        if (auto err = createSelectionSet(); !err.isEmpty()) statusBar()->showMessage(err, 4000);
      });
  add("Select", "ui.selectThrough", "Select Through", "select",
      "On: boxes and lassos also take what lies behind. Off: only what can be seen (again to turn it back).", "",
      [this] {
        viewport_->setSelectThrough(!viewport_->selectThrough());
        statusBar()->showMessage(viewport_->selectThrough() ? tr("Select Through on: boxes take hidden items too.")
                                                            : tr("Select Through off: boxes take only what can be seen."),
                                 4000);
      });
  add("Select", "ui.selectionFilters", "Selection Filters", "select",
      "What a click may pick, as check items: bodies, faces, edges, vertices; Components takes a whole component.", "",
      [this] {
        QMenu* m = selectionFilterMenu(this);
        m->setAttribute(Qt::WA_DeleteOnClose);
        m->popup(QCursor::pos());
      });
  add("Select", "ui.filterDefault", "No Selection Priority", "face", "The default: a click picks the face or edge under the cursor.", "",
      [this] { setSelectionFilter({TopAbs_FACE, TopAbs_EDGE}); });
  add("Select", "ui.filterBodies", "Select Body Priority", "body", "A click picks whole bodies.", "",
      [this] { setSelectionFilter({}); });
  add("Select", "ui.filterFaces", "Select Face Priority", "face", "A click picks faces only.", "",
      [this] { setSelectionFilter({TopAbs_FACE}); });
  add("Select", "ui.filterEdges", "Select Edge Priority", "edge", "A click picks edges only.", "",
      [this] { setSelectionFilter({TopAbs_EDGE}); });
  add("Select", "ui.filterVertices", "Select Vertex Priority", "vertex", "A click picks vertices only.", "",
      [this] { setSelectionFilter({TopAbs_VERTEX}); });
}

// The bodies selected in the canvas, or every body when none is.
std::vector<std::string> MainWindow::lookTargets() const {
  std::vector<std::string> out;
  for (const QString& b : viewport_->selectedBodies()) out.push_back(b.toStdString());
  if (out.empty())
    for (const auto& b : session_.document().bodies()) out.push_back(b.name);
  return out;
}

void MainWindow::editAppearance() {
  if (appearancePanel_) {
    appearancePanel_->raise();
    return;
  }
  if (session_.document().bodies().empty()) {
    statusBar()->showMessage(tr("Appearance: there is no body yet."), 3000);
    return;
  }
  if (editor_ || active_) {
    statusBar()->showMessage(tr("Finish the current command first."), 3000);
    return;
  }
  // What was selected before: painted when a swatch is picked.
  const auto preBodies = viewport_->selectedBodies();
  std::vector<std::pair<QString, TopoDS_Shape>> preFaces;
  for (const auto& [b, s] : viewport_->selectedSubShapes())
    if (s.ShapeType() == TopAbs_FACE) preFaces.emplace_back(b, s);

  auto* d = new QDialog(viewport_);
  d->setParent(viewport_, Qt::Widget);
  d->setProperty("panel", true);
  d->setAutoFillBackground(true);
  d->setObjectName(QStringLiteral("appearancePanel"));
  d->setAttribute(Qt::WA_DeleteOnClose);
  appearancePanel_ = d;
  appearanceColour_ = QString();
  appearanceFaces_ = !preFaces.empty();
  auto* title = new QLabel(QStringLiteral("—  ") + tr("APPEARANCE"));
  title->setObjectName(QStringLiteral("panelTitle"));
  auto* applyTo = new QComboBox;
  applyTo->setObjectName(QStringLiteral("appearanceApplyTo"));
  applyTo->addItems({tr("Bodies/Components"), tr("Faces")});
  applyTo->setCurrentIndex(appearanceFaces_ ? 1 : 0);
  auto* hint = new QLabel;
  hint->setWordWrap(true);
  // The library: the default, plain paints, then the materials' looks.
  struct Swatch {
    QString name, colour;
  };
  std::vector<Swatch> swatches = {{tr("Default"), QString()},
                                  {tr("Paint - Red"), QStringLiteral("#c8302c")},
                                  {tr("Paint - Orange"), QStringLiteral("#e07a1f")},
                                  {tr("Paint - Yellow"), QStringLiteral("#e8c62e")},
                                  {tr("Paint - Green"), QStringLiteral("#3f9a4a")},
                                  {tr("Paint - Blue"), QStringLiteral("#2f6fc4")},
                                  {tr("Paint - Black"), QStringLiteral("#1f2124")},
                                  {tr("Paint - White"), QStringLiteral("#f2f2ee")}};
  for (const auto& m : doc::physicalMaterials()) swatches.push_back({qs(m.name), qs(m.color)});
  auto* grid = new QGridLayout;
  grid->setSpacing(4);
  auto* group = new QButtonGroup(d);
  group->setExclusive(true);
  auto swatchIcon = [](const QString& colour) {
    QPixmap px(26, 26);
    px.fill(Qt::transparent);
    QPainter p(&px);
    p.setRenderHint(QPainter::Antialiasing);
    if (colour.isEmpty()) {   // the default: grey, struck through
      p.setBrush(QColor(188, 194, 202));
      p.setPen(QPen(QColor(60, 60, 60), 1));
      p.drawRoundedRect(QRectF(2, 2, 22, 22), 4, 4);
      p.setPen(QPen(QColor(200, 50, 50), 2));
      p.drawLine(QPointF(5, 21), QPointF(21, 5));
    } else {
      p.setBrush(QColor(colour));
      p.setPen(QPen(QColor(60, 60, 60), 1));
      p.drawRoundedRect(QRectF(2, 2, 22, 22), 4, 4);
    }
    return QIcon(px);
  };
  // The selection made before the panel: the first swatch picked paints it.
  struct Pre {
    QStringList bodies;
    std::vector<std::pair<QString, TopoDS_Shape>> faces;
  };
  auto pre = std::make_shared<Pre>(Pre{preBodies, preFaces});
  auto pick = [this, pre](const QString& colour) {
    appearanceColour_ = colour.isEmpty() ? QStringLiteral("") : colour;
    if (appearanceFaces_)
      for (const auto& [b, f] : pre->faces) paintFace(b, f);
    else
      for (const QString& b : pre->bodies) paintBody(b);
    pre->faces.clear();
    pre->bodies.clear();
  };
  for (size_t i = 0; i < swatches.size(); ++i) {
    auto* b = new QToolButton;
    b->setObjectName(QStringLiteral("swatch.%1").arg(i));
    b->setCheckable(true);
    b->setAutoRaise(true);
    b->setIconSize(QSize(26, 26));
    b->setIcon(swatchIcon(swatches[i].colour));
    b->setToolTip(swatches[i].name);
    group->addButton(b);
    grid->addWidget(b, static_cast<int>(i) / 6, static_cast<int>(i) % 6);
    const QString colour = swatches[i].colour;
    connect(b, &QToolButton::clicked, d, [pick, colour] { pick(colour); });
  }
  auto* custom = new QPushButton(tr("Custom..."));
  custom->setObjectName(QStringLiteral("swatchCustom"));
  connect(custom, &QPushButton::clicked, d, [this, d, pick, group] {
    const QColor c = QColorDialog::getColor(QColor(188, 194, 202), d, tr("Custom Appearance"));
    if (!c.isValid()) return;
    if (auto* b = group->checkedButton()) {
      group->setExclusive(false);
      b->setChecked(false);
      group->setExclusive(true);
    }
    pick(c.name(QColor::HexRgb));
  });
  auto updateMode = [this, hint] {
    hint->setText(appearanceFaces_ ? tr("Pick a swatch, then click faces to paint them.")
                                   : tr("Pick a swatch, then click bodies to paint them."));
    viewport_->clearSelection();
    viewport_->setSubShapePicking(appearanceFaces_ ? std::vector<TopAbs_ShapeEnum>{TopAbs_FACE}
                                                   : std::vector<TopAbs_ShapeEnum>{});
  };
  connect(applyTo, &QComboBox::currentIndexChanged, d, [this, updateMode](int i) {
    appearanceFaces_ = i == 1;
    updateMode();
  });
  auto* close = new QDialogButtonBox(QDialogButtonBox::Close);
  close->button(QDialogButtonBox::Close)->setObjectName(QStringLiteral("appearanceClose"));
  connect(close, &QDialogButtonBox::rejected, d, &QDialog::reject);
  auto* form = new QFormLayout;
  form->addRow(tr("Apply To"), applyTo);
  // Finish: how the colour shines (kept with it as "#rrggbb;finish").
  auto* finish = new QComboBox;
  finish->setObjectName(QStringLiteral("appearanceFinish"));
  finish->addItem(tr("Satin"), QString());
  finish->addItem(tr("Matte"), QStringLiteral("matte"));
  finish->addItem(tr("Glossy"), QStringLiteral("glossy"));
  finish->addItem(tr("Metallic"), QStringLiteral("metal"));
  finish->setCurrentIndex(std::max(0, finish->findData(appearanceFinish_)));
  connect(finish, &QComboBox::currentIndexChanged, d, [this, finish] { appearanceFinish_ = finish->currentData().toString(); });
  form->addRow(tr("Finish"), finish);
  auto* lay = new QVBoxLayout(d);
  lay->setContentsMargins(10, 6, 10, 8);
  lay->addWidget(title);
  lay->addLayout(form);
  lay->addLayout(grid);
  lay->addWidget(custom);
  lay->addWidget(hint);
  lay->addWidget(close);
  connect(d, &QDialog::finished, this, [this, d] {
    viewport_->setSubShapePicking({});
    appearanceColour_ = QString();
    d->hide();
    d->deleteLater();
  });
  // Pre-selected faces keep their highlight for the first swatch.
  hint->setText(appearanceFaces_ ? tr("Pick a swatch, then click faces to paint them.")
                                 : tr("Pick a swatch, then click bodies to paint them."));
  if (appearanceFaces_) viewport_->setSubShapePicking({TopAbs_FACE});
  d->show();
  placeDialog(d);
}

void MainWindow::paintBody(const QString& body) {
  if (appearanceColour_.isNull()) {
    statusBar()->showMessage(tr("Appearance: pick a swatch first."), 3000);
    return;
  }
  const std::string hex = (appearanceColour_.isEmpty() || appearanceFinish_.isEmpty()
                               ? appearanceColour_
                               : appearanceColour_ + QLatin1Char(';') + appearanceFinish_)
                              .toStdString();
  if (auto err = session_.setBodyLooks({body.toStdString()}, &hex, nullptr); !err.empty())
    statusBar()->showMessage(qs(err), 4000);
}

void MainWindow::paintFace(const QString& body, const TopoDS_Shape& face) {
  if (appearanceColour_.isNull()) {
    statusBar()->showMessage(tr("Appearance: pick a swatch first."), 3000);
    return;
  }
  const auto b = session_.document().body(body.toStdString());
  if (!b) return;
  std::string ref;
  try {
    ref = kernel::faceReference(b->shape, face);
  } catch (const std::exception& e) {
    statusBar()->showMessage(QString::fromUtf8(e.what()), 4000);
    return;
  }
  const QString spec = appearanceColour_.isEmpty() || appearanceFinish_.isEmpty()
                           ? appearanceColour_
                           : appearanceColour_ + QLatin1Char(';') + appearanceFinish_;
  if (auto err = session_.setFaceColor(body.toStdString(), ref, spec.toStdString()); !err.empty())
    statusBar()->showMessage(qs(err), 4000);
}

namespace {
QIcon materialIcon(const QString& colour) {
  QPixmap px(16, 16);
  px.fill(Qt::transparent);
  QPainter p(&px);
  p.setRenderHint(QPainter::Antialiasing);
  p.setBrush(QColor(colour));
  p.setPen(QPen(QColor(60, 60, 60), 1));
  p.drawRoundedRect(QRectF(1, 1, 14, 14), 3, 3);
  return QIcon(px);
}

// The Material Editor: name, density and look of a material of your own.
std::optional<doc::PhysicalMaterial> editMaterialDialog(QWidget* parent, const doc::PhysicalMaterial& start, const QString& title) {
  QDialog d(parent);
  d.setObjectName(QStringLiteral("materialEditor"));
  d.setWindowTitle(title);
  auto* name = new QLineEdit(QString::fromStdString(start.name));
  name->setObjectName(QStringLiteral("materialName"));
  auto* density = new QDoubleSpinBox;
  density->setObjectName(QStringLiteral("materialDensity"));
  density->setDecimals(3);
  density->setRange(0.001, 100.0);
  density->setSuffix(QStringLiteral(" g/cm³"));
  density->setValue(start.density);
  QString colour = QString::fromStdString(start.color);
  auto* look = new QPushButton;
  look->setObjectName(QStringLiteral("materialColor"));
  auto showLook = [look, &colour] {
    look->setIcon(materialIcon(colour));
    look->setText(colour);
  };
  showLook();
  QObject::connect(look, &QPushButton::clicked, &d, [&d, &colour, showLook] {
    const QColor c = QColorDialog::getColor(QColor(colour), &d, QObject::tr("Appearance"));
    if (c.isValid()) colour = c.name(QColor::HexRgb);
    showLook();
  });
  auto spin = [](const char* id, double v, double hi, const QString& suffix, int decimals) {
    auto* s = new QDoubleSpinBox;
    s->setObjectName(QString::fromLatin1(id));
    s->setRange(0, hi);
    s->setDecimals(decimals);
    s->setSuffix(suffix);
    s->setSpecialValueText(QObject::tr("not given"));
    s->setValue(v);
    return s;
  };
  auto* youngs = spin("materialYoungs", start.youngs, 2000, QStringLiteral(" GPa"), 2);
  auto* poisson = spin("materialPoisson", start.poisson, 0.499, QString(), 3);
  auto* yield = spin("materialYield", start.yield, 10000, QStringLiteral(" MPa"), 1);
  auto* tensile = spin("materialTensile", start.tensile, 10000, QStringLiteral(" MPa"), 1);
  auto* conductivity = spin("materialConductivity", start.conductivity, 5000, QStringLiteral(" W/(m·K)"), 3);
  auto* form = new QFormLayout;
  form->addRow(QObject::tr("Name"), name);
  form->addRow(QObject::tr("Density"), density);
  form->addRow(QObject::tr("Appearance"), look);
  form->addRow(QObject::tr("Young's modulus"), youngs);
  form->addRow(QObject::tr("Poisson's ratio"), poisson);
  form->addRow(QObject::tr("Yield strength"), yield);
  form->addRow(QObject::tr("Ultimate tensile strength"), tensile);
  form->addRow(QObject::tr("Thermal conductivity"), conductivity);
  auto* buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
  buttons->button(QDialogButtonBox::Save)->setObjectName(QStringLiteral("materialSave"));
  QObject::connect(buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
  QObject::connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
  auto* lay = new QVBoxLayout(&d);
  lay->addLayout(form);
  lay->addWidget(buttons);
  if (d.exec() != QDialog::Accepted) return std::nullopt;
  return doc::PhysicalMaterial{name->text().trimmed().toStdString(), density->value(), colour.toStdString(),
                               youngs->value(), poisson->value(), yield->value(), tensile->value(),
                               conductivity->value()};
}
} // namespace

// Physical Material, as the familiar material browser: the built-in library,
// your own materials (a library on this machine), and those this design
// carries; Apply gives the selected bodies (or every body) the one picked.
// New makes a material of your own from the one picked; Edit and Delete
// change your own.
void MainWindow::editMaterial() {
  const auto targets = lookTargets();
  if (targets.empty()) {
    statusBar()->showMessage(tr("Physical Material: there is no body yet."), 3000);
    return;
  }
  QDialog d(this);
  d.setObjectName(QStringLiteral("materialDialog"));
  d.setWindowTitle(tr("Physical Material"));
  d.resize(380, 520);
  auto* list = new QListWidget;
  list->setObjectName(QStringLiteral("materialList"));
  enum Kind { BuiltIn = 1, Library = 2, Design = 3 };
  const std::string current = session_.document().body(targets.front()) ? session_.document().body(targets.front())->material : "";
  auto fill = [this, list, current](const std::string& select) {
    list->clear();
    auto heading = [list](const QString& text) {
      auto* h = new QListWidgetItem(text);
      h->setFlags(Qt::NoItemFlags);
      QFont f = h->font();
      f.setBold(true);
      h->setFont(f);
      list->addItem(h);
    };
    auto add = [list, &select, &current](const doc::PhysicalMaterial& m, int kind) {
      auto* it = new QListWidgetItem(materialIcon(qs(m.color)), QStringLiteral("%1   (%2 g/cm³)").arg(qs(m.name)).arg(m.density, 0, 'g', 4));
      it->setData(Qt::UserRole, qs(m.name));
      it->setData(Qt::UserRole + 1, kind);
      // Its other properties, where given.
      QStringList props;
      auto prop = [&](double v, const QString& label, const QString& unit) {
        if (v > 0) props << QStringLiteral("%1: %2%3").arg(label).arg(v, 0, 'g', 4).arg(unit);
      };
      prop(m.youngs, tr("Young's modulus"), QStringLiteral(" GPa"));
      prop(m.poisson, tr("Poisson's ratio"), QString());
      prop(m.yield, tr("Yield strength"), QStringLiteral(" MPa"));
      prop(m.tensile, tr("Ultimate tensile strength"), QStringLiteral(" MPa"));
      prop(m.conductivity, tr("Thermal conductivity"), QStringLiteral(" W/(m·K)"));
      if (!props.isEmpty()) it->setToolTip(props.join(QLatin1Char('\n')));
      list->addItem(it);
      if (m.name == (select.empty() ? current : select)) list->setCurrentItem(it);
    };
    heading(tr("Library"));
    for (const auto& m : doc::physicalMaterials()) add(m, BuiltIn);
    const auto mine = doc::libraryMaterials();
    heading(tr("My Materials"));
    for (const auto& m : mine) add(m, Library);
    std::vector<doc::PhysicalMaterial> carried;
    for (const auto& m : session_.document().designMaterials())
      if (std::none_of(mine.begin(), mine.end(), [&](const doc::PhysicalMaterial& x) { return x.name == m.name; }))
        carried.push_back(m);
    if (!carried.empty()) {
      heading(tr("In This Design"));
      for (const auto& m : carried) add(m, Design);
    }
  };
  fill({});
  auto* apply = new QPushButton(tr("Apply"));
  apply->setObjectName(QStringLiteral("materialApply"));
  auto* none = new QPushButton(tr("None"));
  none->setObjectName(QStringLiteral("materialNone"));
  none->setToolTip(tr("Takes the material away"));
  auto* make = new QPushButton(tr("New..."));
  make->setObjectName(QStringLiteral("materialNew"));
  make->setToolTip(tr("A material of your own, starting from the one picked"));
  auto* edit = new QPushButton(tr("Edit..."));
  edit->setObjectName(QStringLiteral("materialEdit"));
  auto* remove = new QPushButton(tr("Delete"));
  remove->setObjectName(QStringLiteral("materialDelete"));
  auto* close = new QPushButton(tr("Close"));
  close->setObjectName(QStringLiteral("materialClose"));
  auto picked = [list]() -> std::pair<std::string, int> {
    const auto* it = list->currentItem();
    if (!it || !(it->flags() & Qt::ItemIsSelectable)) return {{}, 0};
    return {it->data(Qt::UserRole).toString().toStdString(), it->data(Qt::UserRole + 1).toInt()};
  };
  auto update = [picked, edit, remove, apply] {
    const auto [name, kind] = picked();
    apply->setEnabled(!name.empty());
    edit->setEnabled(kind == Library);
    remove->setEnabled(kind == Library);
  };
  connect(list, &QListWidget::currentItemChanged, &d, update);
  update();
  auto applyName = [this, targets](const std::string& material) {
    if (auto err = session_.setBodyLooks(targets, nullptr, &material); !err.empty()) {
      statusBar()->showMessage(qs(err), 4000);
      return;
    }
    // The material's look comes with it, unless the body was coloured already.
    if (const auto m = session_.document().material(material)) {
      std::vector<std::string> plain;
      for (const auto& t : targets)
        if (const auto b = session_.document().body(t); b && b->color.empty()) plain.push_back(t);
      if (!plain.empty()) (void)session_.setBodyLooks(plain, &m->color, nullptr);
    }
  };
  connect(apply, &QPushButton::clicked, &d, [picked, applyName, &d] {
    applyName(picked().first);
    d.accept();
  });
  connect(list, &QListWidget::itemDoubleClicked, &d, [picked, applyName, &d] {
    if (picked().first.empty()) return;
    applyName(picked().first);
    d.accept();
  });
  connect(none, &QPushButton::clicked, &d, [applyName, &d] {
    applyName(std::string());
    d.accept();
  });
  connect(make, &QPushButton::clicked, &d, [this, &d, picked, fill] {
    doc::PhysicalMaterial start{"", 1.0, "#b0b4ba"};
    if (const auto m = session_.document().material(picked().first)) start = *m;
    start.name = start.name.empty() ? std::string("My Material") : start.name + " (copy)";
    const auto m = editMaterialDialog(&d, start, tr("New Material"));
    if (!m) return;
    try {
      doc::saveLibraryMaterial(*m);
    } catch (const std::exception& e) {
      QMessageBox::warning(&d, tr("Physical Material"), QString::fromUtf8(e.what()));
      return;
    }
    fill(m->name);
  });
  connect(edit, &QPushButton::clicked, &d, [this, &d, picked, fill] {
    const auto [name, kind] = picked();
    const auto old = session_.document().material(name);
    if (!old || kind != Library) return;
    const auto m = editMaterialDialog(&d, *old, tr("Edit Material"));
    if (!m) return;
    try {
      doc::saveLibraryMaterial(*m, name);
    } catch (const std::exception& e) {
      QMessageBox::warning(&d, tr("Physical Material"), QString::fromUtf8(e.what()));
      return;
    }
    fill(m->name);
  });
  connect(remove, &QPushButton::clicked, &d, [&d, picked, fill] {
    const auto [name, kind] = picked();
    if (kind != Library) return;
    if (QMessageBox::question(&d, QObject::tr("Physical Material"),
                              QObject::tr("Delete '%1' from your library? Designs that use it keep their copy.").arg(qs(name))) !=
        QMessageBox::Yes)
      return;
    try {
      doc::removeLibraryMaterial(name);
    } catch (const std::exception& e) {
      QMessageBox::warning(&d, QObject::tr("Physical Material"), QString::fromUtf8(e.what()));
    }
    fill({});
  });
  connect(close, &QPushButton::clicked, &d, &QDialog::reject);
  auto* buttons = new QHBoxLayout;
  buttons->addWidget(make);
  buttons->addWidget(edit);
  buttons->addWidget(remove);
  buttons->addStretch();
  auto* bottom = new QHBoxLayout;
  bottom->addWidget(none);
  bottom->addStretch();
  bottom->addWidget(apply);
  bottom->addWidget(close);
  auto* lay = new QVBoxLayout(&d);
  lay->addWidget(list, 1);
  lay->addLayout(buttons);
  lay->addLayout(bottom);
  d.exec();
}

// Drive Joints: pick a joint, move it with the slider (live preview), Play
// sweeps it back and forth; OK keeps the position as one undo step.
// INSERT > Canvas: an image on a plane, then its settings.
void MainWindow::insertCanvas() {
  if (editor_ || active_) {
    statusBar()->showMessage(tr("Finish the current command first."), 3000);
    return;
  }
  const QString path = QFileDialog::getOpenFileName(this, tr("Insert Canvas"), QString(),
                                                    tr("Images (*.png *.jpg *.jpeg *.bmp *.gif *.webp)"));
  if (path.isEmpty()) return;
  QFile f(path);
  if (!f.open(QIODevice::ReadOnly)) {
    statusBar()->showMessage(tr("Cannot read %1").arg(path), 5000);
    return;
  }
  const QByteArray bytes = f.readAll();
  if (QImage::fromData(bytes).isNull()) {
    statusBar()->showMessage(tr("%1 is not an image Tessera can read.").arg(QFileInfo(path).fileName()), 5000);
    return;
  }
  QStringList planes = {QStringLiteral("XY"), QStringLiteral("XZ"), QStringLiteral("YZ")};
  for (const auto& p : session_.document().planes()) planes << qs(p.name);
  bool ok = false;
  const QString plane = QInputDialog::getItem(this, tr("Insert Canvas"), tr("Plane:"), planes, 0, false, &ok);
  if (!ok) return;
  doc::Canvas c;
  c.plane = plane.toStdString();
  c.width = 10;   // 100 mm wide to start; Edit Canvas sets the real size
  c.image = bytes.toBase64().toStdString();
  if (auto err = session_.addCanvas(c); !err.empty()) {
    statusBar()->showMessage(qs(err), 5000);
    return;
  }
  editCanvas(qs(session_.document().canvases().back().name));
}

// Decal: an image laid on a selected flat face, a hair in front of it, fully
// opaque; afterwards it is a canvas like any other (Edit, hide, delete).
void MainWindow::insertDecal() {
  if (editor_ || active_) {
    statusBar()->showMessage(tr("Finish the current command first."), 3000);
    return;
  }
  TopoDS_Face face;
  for (const auto& [body, shape] : viewport_->selectedSubShapes())
    if (shape.ShapeType() == TopAbs_FACE) {
      face = TopoDS::Face(shape);
      break;
    }
  BRepAdaptor_Surface surf;
  if (!face.IsNull()) surf.Initialize(face, true);
  if (face.IsNull()) {
    statusBar()->showMessage(tr("Decal: select a face first, then choose Decal."), 5000);
    return;
  }
  const QString path = QFileDialog::getOpenFileName(this, tr("Insert Decal"), QString(),
                                                    tr("Images (*.png *.jpg *.jpeg *.bmp *.gif *.webp)"));
  if (path.isEmpty()) return;
  QFile f(path);
  if (!f.open(QIODevice::ReadOnly)) {
    statusBar()->showMessage(tr("Cannot read %1").arg(path), 5000);
    return;
  }
  const QByteArray bytes = f.readAll();
  if (QImage::fromData(bytes).isNull()) {
    statusBar()->showMessage(tr("%1 is not an image Tessera can read.").arg(QFileInfo(path).fileName()), 5000);
    return;
  }
  // On a curved face, centred where it was clicked (when that is on it).
  std::optional<gp_Pnt> at;
  if (surf.GetType() != GeomAbs_Plane)
    if (const auto p = viewport_->pointAt(viewport_->lastPressPos())) {
      BRepExtrema_DistShapeShape d(BRepBuilderAPI_MakeVertex(*p).Vertex(), face);
      if (d.IsDone() && d.Value() < 1e-3) at = *p;
    }
  if (auto err = addDecal(face, bytes, at); !err.isEmpty()) {
    statusBar()->showMessage(err, 5000);
    return;
  }
  editCanvas(qs(session_.document().canvases().back().name));
}

// A flat face's decal frame: its middle a hundredth of a millimetre in front
// of it (so the image shows over it), its normal, the surface's X.
static std::optional<gp_Ax3> faceDecalFrame(const TopoDS_Face& face) {
  BRepAdaptor_Surface surf(face, true);
  if (surf.GetType() != GeomAbs_Plane) return std::nullopt;
  gp_Dir n = surf.Plane().Axis().Direction();
  if (face.Orientation() == TopAbs_REVERSED) n.Reverse();
  GProp_GProps g;
  BRepGProp::SurfaceProperties(face, g);
  return gp_Ax3(g.CentreOfMass().Translated(gp_Vec(n) * 0.001), n, surf.Plane().XAxis().Direction());
}

// A decal on a curved face: the image's place in the face's (u, v)
// parameters - centred at the face's middle moved (x, y) cm along u and v,
// `width` x `height` cm there - as a texture origin and repeat.
std::optional<MainWindow::DecalWrap> MainWindow::decalWrap(const std::string& faceRef, double x, double y, double width,
                                                           double height) const {
  const auto bar = faceRef.find('|');
  if (bar == std::string::npos || width <= 0 || height <= 0) return std::nullopt;
  const auto body = session_.document().body(faceRef.substr(0, bar));
  if (!body) return std::nullopt;
  try {
    const auto faces = kernel::resolveFaces(body->shape, faceRef.substr(bar + 1));
    if (faces.empty()) return std::nullopt;
    const TopoDS_Face face = TopoDS::Face(faces.front());
    BRepAdaptor_Surface surf(face, true);
    if (surf.GetType() == GeomAbs_Plane) return std::nullopt;   // flat: an ordinary decal
    double u0, u1, v0, v1;
    BRepTools::UVBounds(face, u0, u1, v0, v1);
    if (u1 - u0 < 1e-12 || v1 - v0 < 1e-12) return std::nullopt;
    double uc = (u0 + u1) / 2, vc = (v0 + v1) / 2;
    gp_Pnt p;
    gp_Vec du, dv;
    surf.D1(uc, vc, p, du, dv);
    if (du.Magnitude() < 1e-12 || dv.Magnitude() < 1e-12) return std::nullopt;
    uc += x / du.Magnitude();
    vc += y / dv.Magnitude();
    const double wu = width / du.Magnitude(), wv = height / dv.Magnitude();
    DecalWrap w;
    w.face = face;
    // texel = (repeat * (u - u0) / (u1 - u0) - origin): 0.5 at the centre, 1 across the width.
    w.repeat[0] = (u1 - u0) / wu;
    w.repeat[1] = (v1 - v0) / wv;
    w.origin[0] = (uc - u0) / wu - 0.5;
    w.origin[1] = (vc - v0) / wv - 0.5;
    return w;
  } catch (const std::exception&) {
    return std::nullopt;
  } catch (const Standard_Failure&) {
    return std::nullopt;
  }
}

std::optional<gp_Ax3> MainWindow::decalFrame(const std::string& faceRef) const {
  const auto bar = faceRef.find('|');
  if (bar == std::string::npos) return std::nullopt;
  const auto body = session_.document().body(faceRef.substr(0, bar));
  if (!body) return std::nullopt;
  try {
    const auto faces = kernel::resolveFaces(body->shape, faceRef.substr(bar + 1));
    if (faces.empty()) return std::nullopt;
    return faceDecalFrame(TopoDS::Face(faces.front()));
  } catch (const std::exception&) {
    return std::nullopt;
  }
}

QString MainWindow::addDecal(const TopoDS_Face& face, const QByteArray& image, std::optional<gp_Pnt> at) {
  std::optional<gp_Ax3> decal = faceDecalFrame(face);
  if (!decal) {
    // A curved face: the decal wraps round it; its plane is the face's
    // tangent plane at its middle (used if the face is gone later).
    try {
      BRepAdaptor_Surface surf(face, true);
      double u0, u1, v0, v1;
      BRepTools::UVBounds(face, u0, u1, v0, v1);
      gp_Pnt p;
      gp_Vec du, dv;
      surf.D1((u0 + u1) / 2, (v0 + v1) / 2, p, du, dv);
      gp_Vec n = du.Crossed(dv);
      if (face.Orientation() == TopAbs_REVERSED) n.Reverse();
      if (n.Magnitude() < 1e-12 || du.Magnitude() < 1e-12) return tr("Decal: the face has no direction at its middle");
      decal = gp_Ax3(p, gp_Dir(n), gp_Dir(du));
    } catch (const Standard_Failure&) {
      return tr("Decal: the face has no direction at its middle");
    }
  }
  const gp_Ax3 frame = *decal;
  GProp_GProps g;
  BRepGProp::SurfaceProperties(face, g);
  doc::Canvas canvas;
  for (int i = 1;; ++i) {
    canvas.name = "Decal" + std::to_string(i);
    const auto all = session_.document().canvases();
    if (std::none_of(all.begin(), all.end(), [&](const doc::Canvas& o) { return o.name == canvas.name; })) break;
  }
  canvas.plane = sketch::customPlaneSpec(frame);
  // The face it lies on, so it follows the body.
  for (const auto& b : session_.document().bodies())
    for (TopExp_Explorer x(b.shape, TopAbs_FACE); x.More(); x.Next())
      if (x.Current().IsSame(face)) {
        try {
          canvas.face = b.name + "|" + kernel::completeFaceReferences(b.shape, kernel::faceReference(b.shape, face));
        } catch (const std::exception&) {
        }
      }
  canvas.width = std::max(0.1, 0.5 * std::sqrt(std::abs(g.Mass())));   // half the face's size to start
  // Wrapped round a curved face: centred on the clicked point.
  if (at && BRepAdaptor_Surface(face, true).GetType() != GeomAbs_Plane) {
    try {
      const auto [x, y] = kernel::faceOffsets(face, {at->X(), at->Y(), at->Z()});
      canvas.x = x;
      canvas.y = y;
    } catch (const kernel::KernelError&) {
    }
  }
  canvas.opacity = 1.0;
  canvas.image = image.toBase64().toStdString();
  return qs(session_.addCanvas(canvas));
}

// Edit Canvas: its place, size, turn, opacity and mirror, applied as typed.
void MainWindow::editCanvas(const QString& name) {
  const auto all = session_.document().canvases();
  const auto it = std::find_if(all.begin(), all.end(), [&](const doc::Canvas& c) { return qs(c.name) == name; });
  if (it == all.end()) return;
  const doc::Canvas start = *it;
  auto* d = new QDialog(this);
  d->setObjectName(QStringLiteral("canvasDialog"));
  d->setWindowTitle(tr("Canvas — %1").arg(name));
  d->setAttribute(Qt::WA_DeleteOnClose);
  auto* form = new QFormLayout(d);
  auto spin = [](double v, double lo, double hi, const QString& suffix, int dec = 2) {
    auto* s = new QDoubleSpinBox;
    s->setRange(lo, hi);
    s->setDecimals(dec);
    s->setSuffix(suffix);
    s->setValue(v);
    return s;
  };
  auto* x = spin(start.x * 10, -1e6, 1e6, QStringLiteral(" mm"));
  auto* y = spin(start.y * 10, -1e6, 1e6, QStringLiteral(" mm"));
  auto* w = spin(start.width * 10, 0.01, 1e7, QStringLiteral(" mm"));
  auto* a = spin(start.angle * 180 / M_PI, -360, 360, QStringLiteral(" deg"));
  auto* o = spin(start.opacity * 100, 5, 100, QStringLiteral(" %"), 0);
  auto* flip = new QCheckBox(tr("Mirror left to right"));
  flip->setChecked(start.flip);
  form->addRow(tr("Horizontal offset"), x);
  form->addRow(tr("Vertical offset"), y);
  form->addRow(tr("Width"), w);
  form->addRow(tr("Rotation"), a);
  form->addRow(tr("Opacity"), o);
  form->addRow(QString(), flip);
  auto* calibrate = new QPushButton(tr("Calibrate…"));
  calibrate->setObjectName(QStringLiteral("canvasCalibrate"));
  calibrate->setToolTip(tr("Click two points on the image whose real distance you know, then type it: the image is "
                           "scaled to match."));
  form->addRow(QString(), calibrate);
  connect(calibrate, &QPushButton::clicked, d, [this, d, name] {
    d->accept();
    calibratingCanvas_ = name;
    calibrationClicks_.clear();
    statusBar()->showMessage(tr("Calibrate: click the first point on the image."), 0);
  });
  auto* box = new QDialogButtonBox(QDialogButtonBox::Ok);
  form->addRow(box);
  connect(box, &QDialogButtonBox::accepted, d, &QDialog::accept);
  auto apply = [this, name, start, x, y, w, a, o, flip] {
    doc::Canvas c = start;
    c.image.clear();   // kept as it is
    c.x = x->value() / 10;
    c.y = y->value() / 10;
    c.width = w->value() / 10;
    c.angle = a->value() * M_PI / 180;
    c.opacity = o->value() / 100;
    c.flip = flip->isChecked();
    if (auto err = session_.updateCanvas(name.toStdString(), c); !err.empty()) statusBar()->showMessage(qs(err), 5000);
  };
  for (QDoubleSpinBox* s : {x, y, w, a, o}) connect(s, &QDoubleSpinBox::editingFinished, d, apply);
  connect(flip, &QCheckBox::toggled, d, apply);
  connect(d, &QDialog::accepted, this, apply);
  d->show();
}

// Canvas calibration: the canvas scaled about the first point so the two
// points (canvas plane coordinates, cm) end up `realCm` apart.
QString MainWindow::calibrateCanvas(const QString& name, QPointF a, QPointF b, double realCm) {
  const auto all = session_.document().canvases();
  const auto it = std::find_if(all.begin(), all.end(), [&](const doc::Canvas& c) { return qs(c.name) == name; });
  if (it == all.end()) return tr("There is no canvas %1").arg(name);
  const double measured = std::hypot(b.x() - a.x(), b.y() - a.y());
  if (measured < 1e-9) return tr("Calibrate: the two points are the same");
  if (realCm <= 0) return tr("Calibrate: the distance must be more than zero");
  const double f = realCm / measured;
  doc::Canvas c = *it;
  c.image.clear();   // kept as it is
  c.width *= f;
  c.x = a.x() + (c.x - a.x()) * f;
  c.y = a.y() + (c.y - a.y()) * f;
  return qs(session_.updateCanvas(name.toStdString(), c));
}

// A click while calibrating: two points on the canvas's plane, then the distance.
bool MainWindow::calibrationClick(const QPointF& widgetPos) {
  const auto all = session_.document().canvases();
  const auto it = std::find_if(all.begin(), all.end(), [&](const doc::Canvas& c) { return qs(c.name) == calibratingCanvas_; });
  if (it == all.end()) {
    calibratingCanvas_.clear();
    return false;
  }
  gp_Pnt p;
  gp_Ax3 frame;
  try {
    frame = session_.document().planeFrame(it->plane);
  } catch (const std::exception&) {
    calibratingCanvas_.clear();
    return false;
  }
  if (!viewport_->planePoint(widgetPos, frame, p)) return true;
  double x = 0, y = 0;
  sketch::toSketch(frame, p, x, y);
  calibrationClicks_.push_back(QPointF(x, y));
  if (calibrationClicks_.size() == 1) {
    statusBar()->showMessage(tr("Calibrate: now the second point."), 0);
    return true;
  }
  const QString canvas = calibratingCanvas_;
  const QPointF a = calibrationClicks_[0], b = calibrationClicks_[1];
  calibratingCanvas_.clear();
  calibrationClicks_.clear();
  statusBar()->clearMessage();
  bool ok = false;
  const QString text = QInputDialog::getText(this, tr("Calibrate"), tr("The real distance between the points:"),
                                             QLineEdit::Normal, QStringLiteral("100 mm"), &ok);
  if (!ok) return true;
  double real = 0;
  try {
    real = session_.document().evaluate(text.toStdString(), Unit::Millimeter);
  } catch (const std::exception& e) {
    statusBar()->showMessage(QString::fromUtf8(e.what()), 5000);
    return true;
  }
  if (auto err = calibrateCanvas(canvas, a, b, real); !err.isEmpty()) statusBar()->showMessage(err, 5000);
  else statusBar()->showMessage(tr("%1 calibrated.").arg(canvas), 3000);
  return true;
}

// Contact Sets: tick the components that collide, and turn contact on.
QDialog* MainWindow::openContactSets() {
  const auto comps = session_.document().components();
  std::vector<std::string> names;
  for (const auto& c : comps)
    if (!c.rigid) names.push_back(c.name);
  if (names.size() < 2) {
    statusBar()->showMessage(tr("Contact Sets need two components (Assemble > New Component)."), 4000);
    return nullptr;
  }
  bool enabled = true;
  std::vector<std::string> chosen = names;
  try {
    const auto j = nlohmann::json::parse(session_.document().contactSet());
    enabled = j.value("enabled", true);
    chosen = j.value("components", names);
  } catch (const std::exception&) {
  }
  auto* d = new QDialog(this);
  d->setObjectName(QStringLiteral("contactSetsDialog"));
  d->setWindowTitle(tr("Contact Sets"));
  d->setAttribute(Qt::WA_DeleteOnClose);
  auto* lay = new QVBoxLayout(d);
  auto* on = new QCheckBox(tr("Enable Contact Sets"));
  on->setObjectName(QStringLiteral("contactEnable"));
  on->setChecked(enabled);
  lay->addWidget(on);
  lay->addWidget(new QLabel(tr("Components that may not pass through each other:")));
  std::vector<QCheckBox*> boxes;
  for (const auto& n : names) {
    auto* b = new QCheckBox(qs(n));
    b->setChecked(std::find(chosen.begin(), chosen.end(), n) != chosen.end());
    lay->addWidget(b);
    boxes.push_back(b);
  }
  auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  buttons->button(QDialogButtonBox::Ok)->setObjectName(QStringLiteral("contactOk"));
  lay->addWidget(buttons);
  connect(buttons, &QDialogButtonBox::accepted, d, [this, d, on, boxes, names] {
    std::vector<std::string> picked;
    for (size_t i = 0; i < boxes.size(); ++i)
      if (boxes[i]->isChecked()) picked.push_back(names[i]);
    if (auto err = session_.setContactSet(on->isChecked(), picked); !err.empty())
      statusBar()->showMessage(qs(err), 5000);
    d->accept();
  });
  connect(buttons, &QDialogButtonBox::rejected, d, &QDialog::reject);
  d->show();
  return d;
}

// Motion Study: a table of steps (time, then each joint's value), a scrub
// slider and Play; OK keeps the study with the design. Playing shows frames
// worked out from the design without changing it.
QDialog* MainWindow::openMotionStudy() {
  if (editor_ || active_) {
    statusBar()->showMessage(tr("Finish the current command first."), 3000);
    return nullptr;
  }
  std::vector<doc::Feature> joints;
  for (const auto& f : session_.document().features())
    if ((f.commandId == doc::kCmdJoint || f.commandId == doc::kCmdAsBuiltJoint) && !f.suppressed) {
      const auto t = f.inputs.find("type");
      if (t != f.inputs.end() && std::get<std::string>(t->second) == "Rigid") continue;
      joints.push_back(f);
    }
  if (joints.empty()) {
    statusBar()->showMessage(tr("Motion Study: there is no joint that moves (Assemble > Joint)."), 4000);
    return nullptr;
  }
  const Unit u = lengthUnit();
  auto isSlide = [](const doc::Feature& f) { return doc::Session::jointMotionInput(f) == "slide"; };
  // By value: these are copied into the panel's callbacks, which run after
  // this function has returned.
  auto shown = [u, isSlide](const doc::Feature& f, double internal) {
    return isSlide(f) ? fromInternal(internal, u) : internal * 180.0 / M_PI;
  };
  auto stored = [u, isSlide](const doc::Feature& f, double display) {
    return isSlide(f) ? toInternal(display, u) : display * M_PI / 180.0;
  };
  auto current = [](const doc::Feature& f) {
    const auto it = f.inputs.find(doc::Session::jointMotionInput(f));
    return it != f.inputs.end() && std::holds_alternative<double>(it->second) ? std::get<double>(it->second) : 0.0;
  };

  auto* d = new QDialog(this);
  d->setObjectName(QStringLiteral("motionStudyDialog"));
  d->setWindowTitle(tr("Motion Study"));
  d->setAttribute(Qt::WA_DeleteOnClose);
  auto* lay = new QVBoxLayout(d);
  auto* table = new QTableWidget(0, static_cast<int>(joints.size()) + 1);
  table->setObjectName(QStringLiteral("motionStudyTable"));
  QStringList headers{tr("Time (%)")};
  for (const auto& j : joints)
    headers << QStringLiteral("%1 (%2)").arg(qs(j.name), isSlide(j) ? QString::fromUtf8(std::string(unitSymbol(u)).c_str()) : QStringLiteral("deg"));
  table->setHorizontalHeaderLabels(headers);
  table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
  auto addRow = [table](double t, const std::vector<double>& values) {
    const int r = table->rowCount();
    table->insertRow(r);
    table->setItem(r, 0, new QTableWidgetItem(QString::number(t * 100, 'g', 6)));
    for (size_t k = 0; k < values.size(); ++k)
      table->setItem(r, static_cast<int>(k) + 1, new QTableWidgetItem(QString::number(values[k], 'g', 8)));
  };
  // The study kept with the design (for these joints), or two steps at the joints' values.
  double duration = 4;
  bool loaded = false;
  try {
    const auto j = nlohmann::json::parse(session_.document().motionStudy());
    duration = j.value("duration", 4.0);
    const auto ids = j.value("joints", nlohmann::json::array());
    std::vector<int> column;   // study joint -> table column (-1: not shown)
    for (const auto& id : ids) {
      int c = -1;
      for (size_t k = 0; k < joints.size(); ++k)
        if (joints[k].id == id.get<int>()) c = static_cast<int>(k);
      column.push_back(c);
    }
    for (const auto& st : j.value("steps", nlohmann::json::array())) {
      std::vector<double> values;
      for (const auto& jf : joints) values.push_back(shown(jf, current(jf)));
      const auto vs = st.value("values", nlohmann::json::array());
      for (size_t k = 0; k < column.size() && k < vs.size(); ++k)
        if (column[k] >= 0) values[column[k]] = shown(joints[column[k]], vs[k].get<double>());
      addRow(st.value("t", 0.0), values);
      loaded = true;
    }
  } catch (const std::exception&) {
  }
  if (!loaded) {
    std::vector<double> values;
    for (const auto& jf : joints) values.push_back(shown(jf, current(jf)));
    addRow(0, values);
    addRow(1, values);
  }
  lay->addWidget(table);
  auto* rows = new QHBoxLayout;
  auto* addStep = new QPushButton(tr("Add Step"));
  auto* removeStep = new QPushButton(tr("Remove Step"));
  rows->addWidget(addStep);
  rows->addWidget(removeStep);
  rows->addStretch();
  rows->addWidget(new QLabel(tr("Duration")));
  auto* dur = new QDoubleSpinBox;
  dur->setObjectName(QStringLiteral("motionStudyDuration"));
  dur->setRange(0.1, 600);
  dur->setSuffix(QStringLiteral(" s"));
  dur->setValue(duration);
  rows->addWidget(dur);
  lay->addLayout(rows);
  auto* scrub = new QSlider(Qt::Horizontal);
  scrub->setObjectName(QStringLiteral("motionStudyScrub"));
  scrub->setRange(0, 1000);
  auto* play = new QPushButton(tr("Play"));
  play->setObjectName(QStringLiteral("motionStudyPlay"));
  play->setCheckable(true);
  auto* playRow = new QHBoxLayout;
  playRow->addWidget(play);
  playRow->addWidget(scrub, 1);
  lay->addLayout(playRow);
  auto* status = new QLabel;
  lay->addWidget(status);
  auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  buttons->button(QDialogButtonBox::Ok)->setObjectName(QStringLiteral("motionStudyOk"));
  lay->addWidget(buttons);

  // The table as the JSON the design keeps (internal units), or why not.
  auto study = [=]() -> std::pair<std::string, QString> {
    nlohmann::json j;
    j["duration"] = dur->value();
    j["joints"] = nlohmann::json::array();
    for (const auto& jf : joints) j["joints"].push_back(jf.id);
    std::vector<std::pair<double, std::vector<double>>> steps;
    for (int r = 0; r < table->rowCount(); ++r) {
      bool ok = false;
      const double t = table->item(r, 0) ? table->item(r, 0)->text().toDouble(&ok) / 100 : 0;
      if (!ok) return {{}, tr("Step %1: the time is not a number").arg(r + 1)};
      std::vector<double> values;
      for (size_t k = 0; k < joints.size(); ++k) {
        const auto* it = table->item(r, static_cast<int>(k) + 1);
        bool okv = false;
        const double v = it ? it->text().toDouble(&okv) : 0;
        if (!okv) return {{}, tr("Step %1: a value is not a number").arg(r + 1)};
        values.push_back(stored(joints[k], v));
      }
      steps.emplace_back(std::clamp(t, 0.0, 1.0), values);
    }
    std::stable_sort(steps.begin(), steps.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    j["steps"] = nlohmann::json::array();
    for (const auto& [t, v] : steps) j["steps"].push_back({{"t", t}, {"values", v}});
    return {j.dump(), {}};
  };
  // Shows the frame at `t` (0..1): the study as typed, applied without keeping
  // it. With Contact Sets on, a frame where parts collide is not shown: the
  // last one that was clear stays.
  auto show = [this, study, status](double t) {
    const auto [json, err] = study();
    if (!err.isEmpty()) {
      status->setText(err);
      return;
    }
    try {
      std::string contact;
      auto bodies = session_.motionStudyFrame(t, json, &contact);
      if (!contact.empty()) {
        status->setText(tr("%1 %: contact (%2)").arg(t * 100, 0, 'f', 1).arg(qs(contact)));
        return;
      }
      viewport_->setBodies(bodies);
      status->setText(tr("%1 %").arg(t * 100, 0, 'f', 1));
    } catch (const std::exception& e) {
      status->setText(QString::fromUtf8(e.what()));
    }
  };
  connect(addStep, &QPushButton::clicked, d, [=] {
    std::vector<double> values;
    const int last = table->rowCount() - 1;
    for (size_t k = 0; k < joints.size(); ++k)
      values.push_back(last >= 0 && table->item(last, static_cast<int>(k) + 1)
                           ? table->item(last, static_cast<int>(k) + 1)->text().toDouble()
                           : 0.0);
    addRow(1, values);
  });
  connect(removeStep, &QPushButton::clicked, d, [table] {
    if (table->rowCount() > 1) table->removeRow(table->currentRow() >= 0 ? table->currentRow() : table->rowCount() - 1);
  });
  connect(scrub, &QSlider::valueChanged, d, [show](int v) { show(v / 1000.0); });
  auto* timer = new QTimer(d);
  timer->setInterval(40);
  auto clock = std::make_shared<QElapsedTimer>();
  connect(play, &QPushButton::toggled, d, [timer, clock, play](bool on) {
    play->setText(on ? QObject::tr("Stop") : QObject::tr("Play"));
    if (on) {
      clock->start();
      timer->start();
    } else {
      timer->stop();
    }
  });
  connect(timer, &QTimer::timeout, d, [scrub, dur, clock, play] {
    const double t = clock->elapsed() / 1000.0 / dur->value();
    if (t >= 1) {
      scrub->setValue(1000);
      play->setChecked(false);
      return;
    }
    scrub->setValue(static_cast<int>(t * 1000));
  });
  connect(buttons, &QDialogButtonBox::accepted, d, [this, d, study, status] {
    const auto [json, err] = study();
    if (!err.isEmpty()) {
      status->setText(err);
      return;
    }
    if (auto e = session_.setMotionStudy(json); !e.empty()) {
      status->setText(qs(e));
      return;
    }
    d->accept();
  });
  connect(buttons, &QDialogButtonBox::rejected, d, &QDialog::reject);
  connect(d, &QDialog::finished, this, [this] { refresh(); });   // the model as it is again
  d->resize(560, 360);
  d->show();
  return d;
}

// ASSEMBLE > Motion Link: joint 2's motion follows joint 1's.
QDialog* MainWindow::openMotionLink() {
  std::vector<std::pair<int, QString>> joints;
  for (const auto& f : session_.document().features())
    if (f.commandId == doc::kCmdJoint || f.commandId == doc::kCmdAsBuiltJoint) joints.emplace_back(f.id, qs(f.name));
  if (joints.size() < 2) {
    statusBar()->showMessage(tr("Motion Link needs two joints."), 5000);
    return nullptr;
  }
  auto* d = new QDialog(this);
  d->setObjectName(QStringLiteral("motionLinkDialog"));
  d->setWindowTitle(tr("Motion Link"));
  d->setAttribute(Qt::WA_DeleteOnClose);
  auto* form = new QFormLayout(d);
  auto* j1 = new QComboBox;
  auto* j2 = new QComboBox;
  for (const auto& [id, name] : joints) {
    j1->addItem(name, id);
    j2->addItem(name, id);
  }
  j2->setCurrentIndex(1);
  auto* a1 = new QLineEdit;
  auto* a2 = new QLineEdit;
  auto* rev = new QCheckBox(tr("Reverse"));
  auto defaults = [this, j1, j2, a1, a2] {
    for (auto [box, edit] : {std::pair{j1, a1}, std::pair{j2, a2}})
      if (const auto f = session_.document().feature(box->currentData().toInt()))
        edit->setText(doc::Session::jointMotionInput(*f) == "slide" ? QStringLiteral("10 mm") : QStringLiteral("360 deg"));
  };
  defaults();
  connect(j1, &QComboBox::currentIndexChanged, d, defaults);
  connect(j2, &QComboBox::currentIndexChanged, d, defaults);
  form->addRow(tr("Joint 1"), j1);
  form->addRow(tr("Amount"), a1);
  form->addRow(tr("Joint 2"), j2);
  form->addRow(tr("Moves"), a2);
  form->addRow(QString(), rev);
  auto* box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  QPushButton* unlink = box->addButton(tr("Unlink"), QDialogButtonBox::ResetRole);
  form->addRow(box);
  connect(box, &QDialogButtonBox::rejected, d, &QDialog::reject);
  connect(box, &QDialogButtonBox::accepted, d, [this, d, j1, j2, a1, a2, rev] {
    if (auto err = session_.linkMotion(j1->currentData().toInt(), j2->currentData().toInt(), a1->text().toStdString(),
                                       a2->text().toStdString(), rev->isChecked());
        !err.empty()) {
      statusBar()->showMessage(qs(err), 6000);
      return;
    }
    statusBar()->showMessage(tr("%1 now follows %2.").arg(j2->currentText(), j1->currentText()), 5000);
    d->accept();
  });
  connect(unlink, &QPushButton::clicked, d, [this, d, j1, j2] {
    if (auto err = session_.linkMotion(j1->currentData().toInt(), j2->currentData().toInt(), {}, {}, false); !err.empty())
      statusBar()->showMessage(qs(err), 6000);
    else
      d->accept();
  });
  d->show();
  return d;
}

// CONFIGURE > Configurations: the design's variants in a table. Columns are
// user parameters (their expression per row) or a feature's suppression;
// Activate (or double-click a row's name) makes that row the design's state.
QDialog* MainWindow::openConfigurations() {
  if (auto* open = findChild<QDialog*>(QStringLiteral("configurationsDialog"))) {
    open->raise();
    return open;
  }
  auto* d = new QDialog(this);
  d->setObjectName(QStringLiteral("configurationsDialog"));
  d->setWindowTitle(tr("Configurations"));
  d->setAttribute(Qt::WA_DeleteOnClose);
  d->resize(640, 320);
  auto* lay = new QVBoxLayout(d);
  auto* table = new QTableWidget;
  table->setObjectName(QStringLiteral("configurationsTable"));
  table->setSelectionBehavior(QAbstractItemView::SelectItems);
  table->horizontalHeader()->setStretchLastSection(true);
  lay->addWidget(table, 1);
  auto* buttons = new QHBoxLayout;
  lay->addLayout(buttons);
  auto button = [&](const QString& text) {
    auto* b = new QPushButton(text);
    buttons->addWidget(b);
    return b;
  };
  QPushButton* addRow = button(tr("Add Configuration"));
  QPushButton* removeRow = button(tr("Remove"));
  QPushButton* addParam = button(tr("Add Parameter…"));
  QPushButton* addSuppress = button(tr("Add Suppression…"));
  QPushButton* addMaterial = button(tr("Add Material…"));
  QPushButton* addAppearance = button(tr("Add Appearance…"));
  QPushButton* addFeatureValue = button(tr("Add Feature Value…"));
  addFeatureValue->setToolTip(tr("A column for one value of a feature (a distance, a count, a choice), typed per row."));
  addAppearance->setToolTip(tr("A column of body colours: #rrggbb, optionally ;matte, ;glossy or ;metal."));
  QPushButton* removeCol = button(tr("Remove Column"));
  buttons->addStretch();
  QPushButton* exportAll = button(tr("Export All…"));
  exportAll->setObjectName(QStringLiteral("exportConfigurations"));
  exportAll->setToolTip(tr("Every configuration exported in turn, one file each (STEP, IGES, STL ...); the design "
                           "stays as it is."));
  QPushButton* activate = button(tr("Activate"));
  activate->setObjectName(QStringLiteral("activateConfiguration"));
  activate->setDefault(true);

  auto fill = std::make_shared<std::function<void()>>();
  // The table as the widget shows it now.
  auto read = [this, table] {
    auto& doc = session_.document();
    doc::ConfigTable t = doc.configurations();
    for (int r = 0; r < table->rowCount() && r < static_cast<int>(t.rows.size()); ++r) {
      if (auto* it = table->item(r, 0)) t.rows[r].name = it->text().trimmed().toStdString();
      for (int c = 0; c < static_cast<int>(t.columns.size()); ++c) {
        QTableWidgetItem* it = table->item(r, c + 1);
        if (!it) continue;
        t.rows[r].values[c] = t.columns[c].kind == "suppress"
                                  ? (it->checkState() == Qt::Checked ? "Suppressed" : "Unsuppressed")
                                  : it->text().trimmed().toStdString();
      }
    }
    return t;
  };
  auto store = [this, fill](const doc::ConfigTable& t) {
    if (auto err = session_.setConfigurations(t); !err.empty()) statusBar()->showMessage(qs(err), 5000);
    (*fill)();
  };
  *fill = [this, table] {
    auto& doc = session_.document();
    const QSignalBlocker block(table);
    const doc::ConfigTable t = doc.configurations();
    table->clear();
    table->setColumnCount(static_cast<int>(t.columns.size()) + 1);
    table->setRowCount(static_cast<int>(t.rows.size()));
    QStringList headers{tr("Configuration")};
    for (const auto& c : t.columns) {
      if (c.kind == "parameter") {
        headers << qs(c.target);
      } else if (c.kind == "material" || c.kind == "appearance") {
        const auto b = doc.body(c.target);
        headers << (c.kind == "material" ? tr("Material %1") : tr("Appearance %1")).arg(b ? qs(b->display) : qs(c.target));
      } else if (c.kind == "feature") {
        const auto colon = c.target.find(':');
        int id = 0;
        try {
          id = std::stoi(c.target.substr(0, colon));
        } catch (...) {
        }
        const auto f = doc.feature(id);
        const Command* cmd = f ? session_.commands().find(f->commandId) : nullptr;
        const InputDef* d = cmd && colon != std::string::npos ? cmd->def().input(c.target.substr(colon + 1)) : nullptr;
        headers << tr("%1 %2").arg(f ? qs(f->name) : qs(c.target), d ? qs(d->label) : QString());
      } else if (c.kind == "dimension") {
        const auto colon = c.target.find(':');
        int id = 0;
        try {
          id = std::stoi(c.target.substr(0, colon));
        } catch (...) {
        }
        const auto f = doc.feature(id);
        headers << tr("%1 %2").arg(f ? qs(f->name) : QString(), colon == std::string::npos ? qs(c.target) : qs(c.target.substr(colon + 1)));
      } else {
        int id = 0;
        try {
          id = std::stoi(c.target);
        } catch (...) {
        }
        const auto f = doc.feature(id);
        headers << tr("Suppress %1").arg(f ? qs(f->name) : qs(c.target));
      }
    }
    table->setHorizontalHeaderLabels(headers);
    for (int r = 0; r < static_cast<int>(t.rows.size()); ++r) {
      const bool active = t.rows[r].name == t.active;
      auto* name = new QTableWidgetItem(qs(t.rows[r].name));
      if (active) {
        QFont f = name->font();
        f.setBold(true);
        name->setFont(f);
        name->setToolTip(tr("The active configuration"));
      }
      table->setItem(r, 0, name);
      table->setVerticalHeaderItem(r, new QTableWidgetItem(active ? QStringLiteral("✓") : QString()));
      for (int c = 0; c < static_cast<int>(t.columns.size()); ++c) {
        auto* it = new QTableWidgetItem;
        if (t.columns[c].kind == "suppress") {
          it->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
          it->setCheckState(t.rows[r].values[c] == "Suppressed" ? Qt::Checked : Qt::Unchecked);
          it->setText(tr("Suppressed"));
        } else {
          it->setText(qs(t.rows[r].values[c]));
        }
        table->setItem(r, c + 1, it);
      }
    }
    table->resizeColumnsToContents();
  };
  (*fill)();

  connect(table, &QTableWidget::itemChanged, d, [read, store] { store(read()); });
  connect(addRow, &QPushButton::clicked, d, [this, read, store] {
    auto& doc = session_.document();
    doc::ConfigTable t = read();
    // A new row starts as the design is now.
    doc::ConfigRow row;
    for (int n = static_cast<int>(t.rows.size()) + 1;; ++n) {
      row.name = "Configuration" + std::to_string(n);
      if (std::none_of(t.rows.begin(), t.rows.end(), [&](const doc::ConfigRow& r) { return r.name == row.name; })) break;
    }
    for (const auto& c : t.columns) {
      if (c.kind == "parameter") {
        const auto p = doc.userParameter(c.target);
        row.values.push_back(p ? p->expression : std::string());
      } else if (c.kind == "material") {
        const auto b = doc.body(c.target);
        row.values.push_back(b ? b->material : std::string());
      } else if (c.kind == "appearance") {
        const auto b = doc.body(c.target);
        row.values.push_back(b ? b->color : std::string());
      } else if (c.kind == "feature" || c.kind == "dimension") {
        row.values.push_back(featureValueText(c.target));
      } else {
        int id = 0;
        try {
          id = std::stoi(c.target);
        } catch (...) {
        }
        const auto f = doc.feature(id);
        row.values.push_back(f && f->suppressed ? "Suppressed" : "Unsuppressed");
      }
    }
    t.rows.push_back(row);
    store(t);
  });
  connect(removeRow, &QPushButton::clicked, d, [table, read, store] {
    doc::ConfigTable t = read();
    const int r = table->currentRow();
    if (r < 0 || r >= static_cast<int>(t.rows.size())) return;
    t.rows.erase(t.rows.begin() + r);
    store(t);
  });
  auto addColumn = [this, d, read, store](bool suppress) {
    auto& doc = session_.document();
    doc::ConfigTable t = read();
    QStringList choices;
    std::vector<std::string> targets;
    if (suppress) {
      for (const auto& f : doc.features()) {
        const std::string id = std::to_string(f.id);
        if (std::none_of(t.columns.begin(), t.columns.end(), [&](const doc::ConfigColumn& c) {
              return c.kind == "suppress" && c.target == id;
            })) {
          choices << qs(f.name);
          targets.push_back(id);
        }
      }
    } else {
      for (const auto& p : doc.userParameters())
        if (std::none_of(t.columns.begin(), t.columns.end(), [&](const doc::ConfigColumn& c) {
              return c.kind == "parameter" && c.target == p.name;
            })) {
          choices << qs(p.name);
          targets.push_back(p.name);
        }
    }
    if (choices.isEmpty()) {
      statusBar()->showMessage(suppress ? tr("Every feature already has a column.")
                                        : tr("No user parameter to add: make one in Change Parameters."),
                               5000);
      return;
    }
    bool ok = false;
    const QString pick = QInputDialog::getItem(d, suppress ? tr("Add Suppression") : tr("Add Parameter"),
                                               suppress ? tr("Feature:") : tr("Parameter:"), choices, 0, false, &ok);
    if (!ok) return;
    const std::string target = targets[static_cast<size_t>(choices.indexOf(pick))];
    std::string now;
    if (suppress) {
      const auto f = doc.feature(std::stoi(target));
      now = f && f->suppressed ? "Suppressed" : "Unsuppressed";
    } else {
      now = doc.userParameter(target)->expression;
    }
    t.columns.push_back({suppress ? "suppress" : "parameter", target});
    for (auto& r : t.rows) r.values.push_back(now);
    store(t);
  };
  connect(exportAll, &QPushButton::clicked, d, [this, d] {
    const QString folder = QFileDialog::getExistingDirectory(d, tr("Export All Configurations"));
    if (folder.isEmpty()) return;
    bool ok = false;
    const QString type = QInputDialog::getItem(d, tr("Export All Configurations"), tr("File type:"),
                                               {QStringLiteral(".step"), QStringLiteral(".iges"), QStringLiteral(".stl"),
                                                QStringLiteral(".3mf"), QStringLiteral(".obj"), QStringLiteral(".brep")},
                                               0, false, &ok);
    if (!ok) return;
    std::vector<std::filesystem::path> written;
    if (auto err = session_.exportConfigurations(folder.toStdString(), type.toStdString(), &written); !err.empty())
      QMessageBox::warning(d, tr("Export All Configurations"), qs(err));
    else
      statusBar()->showMessage(tr("Exported %n configuration(s) to %1.", nullptr, static_cast<int>(written.size())).arg(folder), 5000);
  });
  connect(addParam, &QPushButton::clicked, d, [addColumn] { addColumn(false); });
  connect(addSuppress, &QPushButton::clicked, d, [addColumn] { addColumn(true); });
  auto addBodyColumn = [this, d, read, store](const std::string& kind) {
    auto& doc = session_.document();
    doc::ConfigTable t = read();
    QStringList choices;
    std::vector<std::string> targets;
    for (const auto& b : doc.bodies())
      if (std::none_of(t.columns.begin(), t.columns.end(),
                       [&](const doc::ConfigColumn& c) { return c.kind == kind && c.target == b.name; })) {
        choices << qs(b.display);
        targets.push_back(b.name);
      }
    const bool material = kind == "material";
    if (choices.isEmpty()) {
      statusBar()->showMessage(material ? tr("Every body already has a material column.")
                                        : tr("Every body already has an appearance column."), 5000);
      return;
    }
    bool ok = false;
    const QString pick = QInputDialog::getItem(d, material ? tr("Add Material") : tr("Add Appearance"), tr("Body:"),
                                               choices, 0, false, &ok);
    if (!ok) return;
    const std::string target = targets[static_cast<size_t>(choices.indexOf(pick))];
    t.columns.push_back({kind, target});
    const auto b = doc.body(target);
    for (auto& r : t.rows) r.values.push_back(material ? b->material : b->color);
    store(t);
  };
  connect(addMaterial, &QPushButton::clicked, d, [addBodyColumn] { addBodyColumn("material"); });
  connect(addAppearance, &QPushButton::clicked, d, [addBodyColumn] { addBodyColumn("appearance"); });
  connect(addFeatureValue, &QPushButton::clicked, d, [this, d, read, store] {
    auto& doc = session_.document();
    doc::ConfigTable t = read();
    QStringList features;
    std::vector<int> ids;
    for (const auto& f : doc.features()) {
      features << qs(f.name);
      ids.push_back(f.id);
    }
    if (features.isEmpty()) {
      statusBar()->showMessage(tr("There is no feature yet."), 5000);
      return;
    }
    bool ok = false;
    const QString fp = QInputDialog::getItem(d, tr("Add Feature Value"), tr("Feature:"), features, 0, false, &ok);
    if (!ok) return;
    const int id = ids[static_cast<size_t>(features.indexOf(fp))];
    const auto f = doc.feature(id);
    const Command* cmd = f ? session_.commands().find(f->commandId) : nullptr;
    if (!cmd) return;
    QStringList labels;
    std::vector<std::string> inputs;
    // A sketch: its named dimensions (d1, d2 ...).
    if (f->commandId == doc::kCmdSketch) {
      for (const auto& m : doc.modelParameters()) {
        const std::string target = std::to_string(id) + ":" + m.name;
        if (m.owner != f->name || !m.input.empty() ||
            std::any_of(t.columns.begin(), t.columns.end(),
                        [&](const doc::ConfigColumn& c) { return c.kind == "dimension" && c.target == target; }))
          continue;
        labels << qs(m.name);
        inputs.push_back(m.name);
      }
      if (labels.isEmpty()) {
        statusBar()->showMessage(tr("That sketch has no named dimension."), 5000);
        return;
      }
      const QString dp = QInputDialog::getItem(d, tr("Add Feature Value"), tr("Dimension:"), labels, 0, false, &ok);
      if (!ok) return;
      const std::string target = std::to_string(id) + ":" + inputs[static_cast<size_t>(labels.indexOf(dp))];
      t.columns.push_back({"dimension", target});
      const std::string now = featureValueText(target);
      for (auto& r : t.rows) r.values.push_back(now);
      store(t);
      return;
    }
    for (const auto& in : cmd->def().inputs) {
      const bool kindOk = in.type == InputType::Real || in.type == InputType::Integer || in.type == InputType::Bool ||
                          in.type == InputType::Choice;
      const std::string target = std::to_string(id) + ":" + in.id;
      if (!kindOk || (!in.visibleWhen.empty() && in.visibleWhen.find("=-") != std::string::npos)) continue;
      if (std::any_of(t.columns.begin(), t.columns.end(),
                      [&](const doc::ConfigColumn& c) { return c.kind == "feature" && c.target == target; }))
        continue;
      labels << qs(in.label);
      inputs.push_back(in.id);
    }
    if (labels.isEmpty()) {
      statusBar()->showMessage(tr("That feature has no value to add."), 5000);
      return;
    }
    const QString vp = QInputDialog::getItem(d, tr("Add Feature Value"), tr("Value:"), labels, 0, false, &ok);
    if (!ok) return;
    const std::string target = std::to_string(id) + ":" + inputs[static_cast<size_t>(labels.indexOf(vp))];
    t.columns.push_back({"feature", target});
    const std::string now = featureValueText(target);
    for (auto& r : t.rows) r.values.push_back(now);
    store(t);
  });
  connect(removeCol, &QPushButton::clicked, d, [table, read, store] {
    doc::ConfigTable t = read();
    const int c = table->currentColumn() - 1;
    if (c < 0 || c >= static_cast<int>(t.columns.size())) return;
    t.columns.erase(t.columns.begin() + c);
    for (auto& r : t.rows) r.values.erase(r.values.begin() + c);
    store(t);
  });
  auto activateRow = [this, table, fill](int r) {
    QTableWidgetItem* it = r >= 0 ? table->item(r, 0) : nullptr;
    if (!it) return;
    // The name copied first: activating refills the table (through the
    // session's listener), which deletes this item.
    const QString name = it->text();
    if (auto err = session_.activateConfiguration(name.toStdString()); !err.empty())
      statusBar()->showMessage(qs(err), 6000);
    else
      statusBar()->showMessage(tr("Configuration %1 is active.").arg(name), 4000);
    (*fill)();
  };
  connect(activate, &QPushButton::clicked, d, [table, activateRow] { activateRow(table->currentRow()); });
  connect(table->verticalHeader(), &QHeaderView::sectionDoubleClicked, d, activateRow);
  // Undo / redo and other edits: the table shows the design's.
  const int listener = session_.addListener([fill] { (*fill)(); });
  connect(d, &QObject::destroyed, this, [this, listener] { session_.removeListener(listener); });
  d->show();
  return d;
}

void MainWindow::driveJoints() {
  if (editor_ || active_) {
    statusBar()->showMessage(tr("Finish the current command first."), 3000);
    return;
  }
  std::vector<doc::Feature> joints;
  for (const auto& f : session_.document().features())
    if ((f.commandId == doc::kCmdJoint || f.commandId == doc::kCmdAsBuiltJoint) && !f.suppressed) joints.push_back(f);
  if (joints.empty()) {
    statusBar()->showMessage(tr("Drive Joints: there is no joint yet (Assemble > Joint)."), 4000);
    return;
  }
  auto* d = new QDialog(viewport_);
  d->setParent(viewport_, Qt::Widget);
  d->setProperty("panel", true);
  d->setAutoFillBackground(true);
  d->setObjectName(QStringLiteral("drivePanel"));
  d->setAttribute(Qt::WA_DeleteOnClose);
  auto* title = new QLabel(QStringLiteral("\u2014  ") + tr("DRIVE JOINTS"));
  title->setObjectName(QStringLiteral("panelTitle"));
  auto* jointBox = new QComboBox;
  jointBox->setObjectName(QStringLiteral("driveJoint"));
  for (const auto& j : joints) jointBox->addItem(qs(j.name), j.id);
  auto* slider = new QSlider(Qt::Horizontal);
  slider->setObjectName(QStringLiteral("driveSlider"));
  slider->setRange(-3600, 3600);   // tenths of a degree, or of a millimetre
  slider->setMinimumWidth(240);
  auto* value = new QLabel;
  auto* play = new QPushButton(tr("Play"));
  play->setObjectName(QStringLiteral("drivePlay"));
  play->setCheckable(true);
  auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  buttons->button(QDialogButtonBox::Ok)->setObjectName(QStringLiteral("driveOk"));
  auto* form = new QFormLayout;
  // Which of the joint's motions the slider drives (a cylindrical joint
  // turns and slides, a ball turns three ways ...).
  auto* motionBox = new QComboBox;
  motionBox->setObjectName(QStringLiteral("driveMotion"));
  form->addRow(tr("Joint"), jointBox);
  form->addRow(tr("Drive"), motionBox);
  form->addRow(tr("Motion"), slider);
  form->addRow(QString(), value);
  form->addRow(QString(), play);
  auto* lay = new QVBoxLayout(d);
  lay->setContentsMargins(10, 6, 10, 8);
  lay->addWidget(title);
  lay->addLayout(form);
  lay->addWidget(buttons);

  struct State {
    std::unique_ptr<CommandSession> edit;
    std::string input;   // "rotation" or "slide"
    double start = 0;
    int lastGood = 0;    // the slider's last value with no contact (Contact Sets)
  };
  auto st = std::make_shared<State>();
  auto* timer = new QTimer(d);
  const Unit u = lengthUnit();
  // Lengths (slides) and angles (turns) on the slider: tenths of a mm or a degree.
  auto linear = [](const std::string& id) { return id == "slide" || id == "slide2"; };
  auto selectMotion = [this, st, slider, u, linear] {
    if (!st->edit) return;
    const auto& in = st->edit->inputs();
    const auto it = in.find(st->input);
    st->start = it != in.end() && std::holds_alternative<double>(it->second) ? std::get<double>(it->second) : 0.0;
    const QSignalBlocker b(slider);
    // Motion limits, when the joint has them, bound the slider.
    auto on = [&](const char* id) {
      const auto it = in.find(id);
      return it != in.end() && std::holds_alternative<bool>(it->second) && std::get<bool>(it->second);
    };
    auto val = [&](const char* id) {
      const auto it = in.find(id);
      return it != in.end() && std::holds_alternative<double>(it->second) ? std::get<double>(it->second) : 0.0;
    };
    auto tick = [&](double v) {
      return static_cast<int>(std::lround(linear(st->input) ? fromInternal(v, u) * 10 : v * 1800.0 / 3.14159265358979323846));
    };
    if (st->input == "slide" && on("slideLimits")) slider->setRange(tick(val("slideMin")), tick(val("slideMax")));
    else if (st->input == "rotation" && on("rotationLimits")) slider->setRange(tick(val("rotationMin")), tick(val("rotationMax")));
    else slider->setRange(-3600, 3600);
    slider->setValue(tick(st->start));
    st->lastGood = slider->value();
  };
  auto begin = [this, st, jointBox, motionBox, value, selectMotion] {
    if (st->edit) st->edit->cancel();
    st->edit = session_.editFeature(jointBox->currentData().toInt());
    if (!st->edit) return;
    const auto& in = st->edit->inputs();
    const std::string type = std::get<std::string>(in.at("type"));
    if (type == "Rigid") value->setText(tr("A rigid joint does not move."));
    // The motions this type of joint has.
    std::vector<std::pair<QString, QString>> motions;
    if (type == "Slider") motions = {{tr("Slide"), QStringLiteral("slide")}};
    else if (type == "Cylindrical" || type == "Pin-Slot")
      motions = {{tr("Rotation"), QStringLiteral("rotation")}, {tr("Slide"), QStringLiteral("slide")}};
    else if (type == "Planar")
      motions = {{tr("Slide"), QStringLiteral("slide")}, {tr("Slide 2"), QStringLiteral("slide2")},
                 {tr("Rotation"), QStringLiteral("rotation")}};
    else if (type == "Ball")
      motions = {{tr("Rotation"), QStringLiteral("rotation")}, {tr("Pitch"), QStringLiteral("pitch")},
                 {tr("Yaw"), QStringLiteral("yaw")}};
    else motions = {{tr("Rotation"), QStringLiteral("rotation")}};
    {
      const QSignalBlocker b(motionBox);
      motionBox->clear();
      for (const auto& [label, id] : motions) motionBox->addItem(label, id);
    }
    st->input = motions.front().second.toStdString();
    selectMotion();
  };
  auto apply = [this, st, slider, value, u, linear] {
    if (!st->edit) return;
    const double v = linear(st->input) ? toInternal(slider->value() / 10.0, u)
                                       : slider->value() / 10.0 * 3.14159265358979323846 / 180.0;
    value->setText(linear(st->input) ? formatLength(v) : QStringLiteral("%1 deg").arg(slider->value() / 10.0, 0, 'f', 1));
    if (!st->edit->setInput(st->input, v).empty()) return;
    const std::string err = st->edit->preview();
    if (!err.empty()) statusBar()->showMessage(qs(err), 3000);
    // Contact Sets: parts that would pass through each other stop where they were.
    if (err.empty()) {
      if (const std::string hit = session_.contactCollision(); !hit.empty()) {
        statusBar()->showMessage(tr("Contact: %1").arg(qs(hit)), 3000);
        const QSignalBlocker b(slider);
        slider->setValue(st->lastGood);
        const double back = linear(st->input) ? toInternal(st->lastGood / 10.0, u)
                                              : st->lastGood / 10.0 * 3.14159265358979323846 / 180.0;
        if (st->edit->setInput(st->input, back).empty()) (void)st->edit->preview();
      } else {
        st->lastGood = slider->value();
      }
    }
    session_.notifyChanged();
  };
  connect(motionBox, &QComboBox::currentIndexChanged, d, [st, motionBox, selectMotion, apply] {
    st->input = motionBox->currentData().toString().toStdString();
    selectMotion();
    apply();
  });
  connect(jointBox, &QComboBox::currentIndexChanged, d, [begin, apply] {
    begin();
    apply();
  });
  connect(slider, &QSlider::valueChanged, d, apply);
  // Play: sweep forwards and back.
  auto step = std::make_shared<int>(30);
  connect(timer, &QTimer::timeout, d, [slider, step] {
    int v = slider->value() + *step;
    if (v > slider->maximum() || v < slider->minimum()) {
      *step = -*step;
      v = slider->value() + *step;
    }
    slider->setValue(v);
    if (slider->value() != v) *step = -*step;   // stopped by a contact: turn back
  });
  connect(play, &QPushButton::toggled, d, [timer, play](bool on) {
    play->setText(on ? QObject::tr("Stop") : QObject::tr("Play"));
    if (on) timer->start(40);
    else timer->stop();
  });
  connect(buttons, &QDialogButtonBox::accepted, d, [this, st, d] {
    if (st->edit) {
      const std::string err = st->edit->execute();
      if (!err.empty()) statusBar()->showMessage(qs(err), 5000);
      st->edit.reset();
    }
    d->accept();
  });
  connect(buttons, &QDialogButtonBox::rejected, d, &QDialog::reject);
  connect(d, &QDialog::finished, this, [this, st, timer, d] {
    timer->stop();
    if (st->edit) {
      st->edit->cancel();
      st->edit.reset();
    }
    d->hide();
    d->deleteLater();
    session_.notifyChanged();
  });
  begin();
  apply();
  d->show();
  placeDialog(d);
}

QDialog* MainWindow::openAnalysis(int kind) {
  if (editor_ || active_ || sectionPanel_) {
    statusBar()->showMessage(tr("Finish the current command first."), 3000);
    return nullptr;
  }
  if (analysisPanel_) analysisPanel_->reject();
  static const char* titles[] = {"ZEBRA ANALYSIS", "DRAFT ANALYSIS", "CURVATURE MAP ANALYSIS", "CURVATURE COMB ANALYSIS",
                                 "ACCESSIBILITY ANALYSIS", "MINIMUM RADIUS ANALYSIS", "ISOCURVE ANALYSIS"};
  auto* d = new QDialog(viewport_);
  d->setParent(viewport_, Qt::Widget);
  d->setProperty("panel", true);
  d->setAutoFillBackground(true);
  d->setObjectName(QStringLiteral("analysisPanel"));
  d->setAttribute(Qt::WA_DeleteOnClose);
  analysisPanel_ = d;
  auto* title = new QLabel(QStringLiteral("\u2014  ") + tr(titles[kind]));
  title->setObjectName(QStringLiteral("panelTitle"));
  auto* form = new QFormLayout;
  auto* lay = new QVBoxLayout(d);
  lay->setContentsMargins(10, 6, 10, 8);
  lay->addWidget(title);
  lay->addLayout(form);
  auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok);
  auto* remove = buttons->addButton(tr("Remove"), QDialogButtonBox::DestructiveRole);
  buttons->button(QDialogButtonBox::Ok)->setObjectName(QStringLiteral("analysisOk"));
  remove->setObjectName(QStringLiteral("analysisRemove"));

  AnalysisSettings base;
  if (kind == 0) {
    auto* stripes = new QSpinBox;
    stripes->setObjectName(QStringLiteral("zebraStripes"));
    stripes->setRange(2, 60);
    stripes->setValue(12);
    auto* dir = new QComboBox;
    dir->setObjectName(QStringLiteral("zebraDirection"));
    dir->addItems({tr("Horizontal"), tr("Vertical")});
    form->addRow(tr("Stripes"), stripes);
    form->addRow(tr("Direction"), dir);
    auto apply = [this, stripes, dir] {
      AnalysisSettings a;
      a.kind = AnalysisKind::Zebra;
      a.stripes = stripes->value();
      a.stripeAxis = dir->currentIndex() == 0 ? gp::DZ() : gp::DX();
      viewport_->setAnalysis(a);
    };
    connect(stripes, &QSpinBox::valueChanged, d, apply);
    connect(dir, &QComboBox::currentIndexChanged, d, apply);
    apply();
  } else if (kind == 1) {
    auto* plane = new QComboBox;
    plane->setObjectName(QStringLiteral("draftPlane"));
    plane->addItems({QStringLiteral("XY"), QStringLiteral("XZ"), QStringLiteral("YZ")});
    for (const auto& pl : session_.document().planes()) plane->addItem(qs(pl.name));
    auto* angle = new QDoubleSpinBox;
    angle->setObjectName(QStringLiteral("draftAngle"));
    angle->setRange(0, 45);
    angle->setDecimals(1);
    angle->setValue(1.0);
    angle->setSuffix(QStringLiteral(" deg"));
    auto* flip = new QCheckBox(tr("Flip pull direction"));
    form->addRow(tr("Pull direction"), plane);
    form->addRow(tr("Draft angle"), angle);
    form->addRow(QString(), flip);
    auto apply = [this, plane, angle, flip] {
      AnalysisSettings a;
      a.kind = AnalysisKind::Draft;
      try {
        gp_Dir n = session_.document().planeFrame(plane->currentText().toStdString()).Direction();
        if (flip->isChecked()) n.Reverse();
        a.pull = n;
      } catch (const std::exception&) {
      }
      a.draftAngle = angle->value() * 3.14159265358979323846 / 180.0;
      viewport_->setAnalysis(a);
    };
    connect(plane, &QComboBox::currentIndexChanged, d, apply);
    connect(angle, &QDoubleSpinBox::valueChanged, d, apply);
    connect(flip, &QCheckBox::toggled, d, apply);
    apply();
  } else if (kind == 2) {
    auto* scale = new QSlider(Qt::Horizontal);
    scale->setObjectName(QStringLiteral("curvatureScale"));
    scale->setRange(1, 100);
    scale->setValue(20);
    scale->setMinimumWidth(200);
    form->addRow(tr("Scale"), scale);
    auto* legend = new QLabel(tr("<span style='color:#3a8cff'>concave</span> \u2013 "
                                 "<span style='color:#40c050'>flat</span> \u2013 <span style='color:#ff5040'>convex</span>"));
    form->addRow(QString(), legend);
    auto apply = [this, scale] {
      AnalysisSettings a;
      a.kind = AnalysisKind::CurvatureMap;
      a.curvatureScale = scale->value() / 10.0;
      viewport_->setAnalysis(a);
    };
    connect(scale, &QSlider::valueChanged, d, apply);
    apply();
  } else if (kind == 4) {
    auto* plane = new QComboBox;
    plane->setObjectName(QStringLiteral("accessPlane"));
    plane->addItems({QStringLiteral("XY"), QStringLiteral("XZ"), QStringLiteral("YZ")});
    for (const auto& pl : session_.document().planes()) plane->addItem(qs(pl.name));
    auto* flip = new QCheckBox(tr("Flip direction"));
    form->addRow(tr("Direction (normal of)"), plane);
    form->addRow(QString(), flip);
    auto apply = [this, plane, flip] {
      AnalysisSettings a;
      a.kind = AnalysisKind::Accessibility;
      try {
        gp_Dir n = session_.document().planeFrame(plane->currentText().toStdString()).Direction();
        if (flip->isChecked()) n.Reverse();
        a.pull = n;
      } catch (const std::exception&) {
      }
      viewport_->setAnalysis(a);
    };
    connect(plane, &QComboBox::currentIndexChanged, d, apply);
    connect(flip, &QCheckBox::toggled, d, apply);
    apply();
  } else if (kind == 5) {
    auto* radius = new QDoubleSpinBox;
    radius->setObjectName(QStringLiteral("minRadius"));
    const Unit u = lengthUnit();
    radius->setRange(0.001, 1000);
    radius->setDecimals(3);
    radius->setValue(fromInternal(0.1, u));
    radius->setSuffix(QStringLiteral(" ") + qs(session_.document().lengthUnit()));
    form->addRow(tr("Minimum radius"), radius);
    auto apply = [this, radius, u] {
      AnalysisSettings a;
      a.kind = AnalysisKind::MinimumRadius;
      a.minRadius = toInternal(radius->value(), u);
      viewport_->setAnalysis(a);
    };
    connect(radius, &QDoubleSpinBox::valueChanged, d, apply);
    apply();
  } else if (kind == 6) {
    auto* lines = new QSpinBox;
    lines->setObjectName(QStringLiteral("isoLines"));
    lines->setRange(1, 50);
    lines->setValue(8);
    form->addRow(tr("Lines each way"), lines);
    auto apply = [this, lines] {
      AnalysisSettings a;
      a.kind = AnalysisKind::Isocurve;
      a.isoLines = lines->value();
      viewport_->setAnalysis(a);
    };
    connect(lines, &QSpinBox::valueChanged, d, apply);
    apply();
  } else {
    auto* info = new QLabel(tr("Click edges in the canvas."));
    info->setObjectName(QStringLiteral("combInfo"));
    auto* scale = new QSlider(Qt::Horizontal);
    scale->setObjectName(QStringLiteral("combScale"));
    scale->setRange(1, 100);
    scale->setValue(20);
    scale->setMinimumWidth(200);
    auto* clear = new QPushButton(tr("Clear"));
    form->addRow(tr("Edges"), info);
    form->addRow(tr("Comb scale"), scale);
    form->addRow(QString(), clear);
    combEdges_.clear();
    combPicking_ = true;
    viewport_->setSubShapePicking({TopAbs_EDGE});
    auto redraw = [this, scale, info] {
      combScale_ = scale->value() / 10.0;
      viewport_->setCurvatureComb(combEdges_, combScale_);
      info->setText(combEdges_.empty() ? tr("Click edges in the canvas.") : tr("%n edge(s)", nullptr, static_cast<int>(combEdges_.size())));
    };
    connect(scale, &QSlider::valueChanged, d, redraw);
    connect(clear, &QPushButton::clicked, d, [this, redraw] {
      combEdges_.clear();
      redraw();
    });
    connect(this, &MainWindow::combEdgesChanged, d, redraw);
  }
  lay->addWidget(buttons);
  connect(buttons, &QDialogButtonBox::accepted, d, &QDialog::accept);   // keeps the analysis shown
  connect(remove, &QPushButton::clicked, d, [this, d] {
    viewport_->setAnalysis({});
    viewport_->setCurvatureComb({}, 1.0);
    combEdges_.clear();
    d->reject();
  });
  connect(d, &QDialog::finished, this, [this, d] {
    if (combPicking_) {
      combPicking_ = false;
      viewport_->setSubShapePicking({});
    }
    analysisPanel_ = nullptr;
    d->hide();
    d->deleteLater();
  });
  d->show();
  placeDialog(d);
  return d;
}

ParametersDialog* MainWindow::showParameters() {
  if (!parameters_) parameters_ = new ParametersDialog(session_, this);
  parameters_->show();
  parameters_->raise();
  parameters_->activateWindow();
  return parameters_;
}

// Selection Filters: check items for what a click picks. Faces, Edges and
// Vertices can be combined; with none of them a click takes whole bodies
// (Bodies), and with Components the rest of the body's component too.
QMenu* MainWindow::selectionFilterMenu(QWidget* parent) {
  auto* m = new QMenu(parent);
  m->setObjectName(QStringLiteral("selectionFilters"));
  const auto now = viewport_->selectionFilter();
  auto has = [&](TopAbs_ShapeEnum t) { return std::find(now.begin(), now.end(), t) != now.end(); };
  QAction* all = m->addAction(tr("Select All"), this, [this] {
    componentPriority_ = false;
    setSelectionFilter({TopAbs_FACE, TopAbs_EDGE});
  });
  all->setObjectName(QStringLiteral("filter.all"));
  all->setToolTip(tr("Back to the default: faces and edges."));
  m->addSeparator();
  auto check = [&](const char* name, const QString& text, bool on, std::function<void(bool)> run) {
    QAction* a = m->addAction(text);
    a->setObjectName(QString::fromLatin1(name));
    a->setCheckable(true);
    a->setChecked(on);
    connect(a, &QAction::toggled, this, std::move(run));
    return a;
  };
  auto toggle = [this](TopAbs_ShapeEnum t) {
    return [this, t](bool on) {
      auto types = viewport_->selectionFilter();
      std::erase(types, t);
      if (on) types.push_back(t);
      // Kept in one order, whatever the order of the clicks.
      std::sort(types.begin(), types.end(), [](TopAbs_ShapeEnum a, TopAbs_ShapeEnum b) { return a < b; });
      setSelectionFilter(types);
    };
  };
  check("filter.bodies", tr("Bodies"), now.empty(), [this](bool on) {
    if (on) setSelectionFilter({});
    else setSelectionFilter({TopAbs_FACE, TopAbs_EDGE});
  });
  check("filter.faces", tr("Body Faces"), has(TopAbs_FACE), toggle(TopAbs_FACE));
  check("filter.edges", tr("Body Edges"), has(TopAbs_EDGE), toggle(TopAbs_EDGE));
  check("filter.vertices", tr("Body Vertices"), has(TopAbs_VERTEX), toggle(TopAbs_VERTEX));
  m->addSeparator();
  check("filter.components", tr("Components"), componentPriority_, [this](bool on) {
    componentPriority_ = on;
    if (on && !viewport_->selectionFilter().empty()) setSelectionFilter({});   // components are picked by their bodies
    statusBar()->showMessage(on ? tr("Selection: a click takes the whole component.")
                                : tr("Selection: a click takes one body."), 3000);
  });
  return m;
}

void MainWindow::setSelectionFilter(const std::vector<TopAbs_ShapeEnum>& types) {
  viewport_->setSelectionFilter(types);
  QStringList names;
  for (TopAbs_ShapeEnum t : types)
    names << (t == TopAbs_FACE ? tr("faces") : t == TopAbs_EDGE ? tr("edges") : tr("vertices"));
  const bool plain = types == std::vector<TopAbs_ShapeEnum>{TopAbs_FACE, TopAbs_EDGE};
  const QString what = types.empty()            ? tr("Body priority")
                        : plain                    ? tr("No priority (faces and edges)")
                        : types.size() > 1         ? names.join(tr(", "))
                        : types[0] == TopAbs_FACE  ? tr("Face priority")
                        : types[0] == TopAbs_EDGE  ? tr("Edge priority")
                                                   : tr("Vertex priority");
  statusBar()->showMessage(tr("Selection: %1.").arg(what), 3000);
}

// ---------------------------------------------------------------------------
// Units (Document Settings)

void MainWindow::chooseUnits(const QPoint& globalPos) {
  QMenu m(this);
  const QString current = qs(session_.document().lengthUnit());
  for (const char* u : {"mm", "in", "cm", "m"}) {
    QAction* a = m.addAction(QString::fromLatin1(u));
    a->setCheckable(true);
    a->setChecked(current == QLatin1String(u));
  }
  QAction* picked = m.exec(globalPos);
  if (!picked || picked->text() == current) return;
  if (auto err = session_.run(doc::kCmdUnits, {{"unit", picked->text().toStdString()}}); !err.empty())
    statusBar()->showMessage(qs(err), 5000);
}

// ---------------------------------------------------------------------------
// File: Export, 3D Print, Insert, Capture Image

void MainWindow::exportDesign() {
  auto* d = new QDialog(this);
  d->setWindowTitle(tr("Export"));
  d->setAttribute(Qt::WA_DeleteOnClose);
  d->setMinimumWidth(520);
  auto* lay = new QVBoxLayout(d);
  auto* name = new QLineEdit(session_.path() ? QFileInfo(qs(session_.path()->string())).completeBaseName() : tr("Untitled"));
  auto* types = new QListWidget;
  types->addItem(tr("Tessera Design (*.tsr)"));
  for (const auto& f : kernel::fileFormats())
    types->addItem(QStringLiteral("%1 (%2)").arg(QString::fromLatin1(f.name), QString::fromLatin1(f.extensions)));
  types->setCurrentRow(2);   // STEP, the usual exchange format
  types->setMaximumHeight(170);
  auto* refinement = new QComboBox;
  refinement->addItems({tr("Low"), tr("Medium"), tr("High")});
  refinement->setCurrentIndex(1);
  auto* refinementLabel = new QLabel(tr("Mesh refinement:"));
  auto updateRefinement = [=] {
    const int row = types->currentRow();
    const bool mesh = row >= 1 && (kernel::fileFormats()[row - 1].format == kernel::FileFormat::Stl ||
                                   kernel::fileFormats()[row - 1].format == kernel::FileFormat::Obj ||
                                   kernel::fileFormats()[row - 1].format == kernel::FileFormat::ThreeMF);
    refinement->setVisible(mesh);
    refinementLabel->setVisible(mesh);
  };
  connect(types, &QListWidget::currentRowChanged, d, updateRefinement);
  lay->addWidget(new QLabel(tr("Name:")));
  lay->addWidget(name);
  lay->addWidget(new QLabel(tr("Type:")));
  lay->addWidget(types);
  auto* row = new QHBoxLayout;
  row->addWidget(refinementLabel);
  row->addWidget(refinement);
  row->addStretch();
  lay->addLayout(row);
  auto* buttons = new QDialogButtonBox;
  buttons->addButton(tr("Export"), QDialogButtonBox::AcceptRole);
  buttons->addButton(QDialogButtonBox::Cancel);
  lay->addWidget(buttons);
  updateRefinement();
  connect(buttons, &QDialogButtonBox::rejected, d, &QDialog::reject);
  connect(buttons, &QDialogButtonBox::accepted, d, [=, this] {
    const int rowIndex = types->currentRow();
    const QString ext = rowIndex == 0 ? QStringLiteral("tsr")
                                      : QString::fromLatin1(kernel::fileFormats()[rowIndex - 1].extensions).section(QLatin1Char(' '), 0, 0).mid(2);
    QString path = QFileDialog::getSaveFileName(this, tr("Export"), name->text() + QLatin1Char('.') + ext,
                                                types->currentItem()->text());
    if (path.isEmpty()) return;
    if (!path.endsWith(QLatin1Char('.') + ext, Qt::CaseInsensitive)) path += QLatin1Char('.') + ext;
    try {
      if (rowIndex == 0) {
        session_.document().save(path.toStdString());
      } else {
        std::vector<kernel::NamedShape> bodies;
        for (const auto& b : session_.document().bodies())
          if (viewport_->isBodyVisible(qs(b.name))) bodies.emplace_back(b.name, b.shape);
        kernel::exportShapes(path.toStdString(), bodies, kernel::fileFormats()[rowIndex - 1].format,
                             refinement->currentIndex());
      }
      statusBar()->showMessage(tr("Exported %1").arg(path), 5000);
      d->accept();
    } catch (const std::exception& e) {
      QMessageBox::warning(this, tr("Export"), qs(e.what()));
    }
  });
  d->show();
}

void MainWindow::print3d() {
  const auto bodies = session_.document().bodies();
  if (bodies.empty()) {
    statusBar()->showMessage(tr("There is no body to print."), 4000);
    return;
  }
  QStringList names;
  for (const auto& b : bodies) names << qs(b.name);
  bool ok = false;
  const QString which = QInputDialog::getItem(this, tr("3D Print"), tr("Body (exported in mm):"),
                                              QStringList{tr("All visible bodies")} + names, 0, false, &ok);
  if (!ok) return;
  QString path = QFileDialog::getSaveFileName(this, tr("3D Print"), which.startsWith(tr("All")) ? tr("print.3mf") : which + QStringLiteral(".3mf"),
                                              tr("3MF (*.3mf);;STL (*.stl)"));
  if (path.isEmpty()) return;
  std::vector<kernel::NamedShape> out;
  for (const auto& b : bodies)
    if ((which.startsWith(tr("All")) && viewport_->isBodyVisible(qs(b.name))) || qs(b.name) == which)
      out.emplace_back(b.name, b.shape);
  try {
    const auto fmt = kernel::formatForPath(path.toStdString());
    kernel::exportShapes(path.toStdString(), out, fmt ? *fmt : kernel::FileFormat::ThreeMF, 2);
    statusBar()->showMessage(tr("Saved %1 for printing").arg(path), 5000);
  } catch (const std::exception& e) {
    QMessageBox::warning(this, tr("3D Print"), qs(e.what()));
  }
}

// Insert into this design: another design's bodies, as they are now, as a
// component named after the file (a copy: later changes to that file do not
// come through).
QString MainWindow::insertDesign(const QString& path) {
  std::unique_ptr<doc::Document> other;
  try {
    other = doc::Document::load(path.toStdString());
  } catch (const std::exception& e) {
    return qs(e.what());
  }
  BRep_Builder bb;
  TopoDS_Compound all;
  bb.MakeCompound(all);
  int n = 0;
  for (const auto& b : other->bodies()) {
    bb.Add(all, b.shape);
    ++n;
  }
  if (n == 0) return tr("%1 has no bodies").arg(QFileInfo(path).fileName());
  // A free component name from the file's.
  std::string base = QFileInfo(path).completeBaseName().toStdString();
  for (char& ch : base)
    if (!std::isalnum(static_cast<unsigned char>(ch))) ch = '_';
  if (base.empty() || std::isdigit(static_cast<unsigned char>(base[0]))) base = "Design_" + base;
  std::string name = base;
  for (int i = 2; session_.document().component(name); ++i) name = base + "_" + std::to_string(i);
  tsr::Inputs in;
  in["source"] = path.toStdString();
  in["brep"] = kernel::toBrep(all);
  in["component"] = name;
  return qs(session_.run(doc::kCmdInsert, in));
}

// An inserted file read again: the Insert feature's geometry replaced by the
// file's as it is now (a design: its bodies), so the design follows the file.
QString MainWindow::updateInsertFromFile(int featureId) {
  const auto f = session_.document().feature(featureId);
  if (!f || f->commandId != doc::kCmdInsert) return tr("That is not an inserted file");
  const auto src = f->inputs.find("source");
  const QString path = src == f->inputs.end() ? QString() : qs(std::get<std::string>(src->second));
  if (path.isEmpty() || !QFileInfo::exists(path)) return tr("The file %1 is not there any more").arg(path);
  TopoDS_Shape shape;
  try {
    if (path.endsWith(QLatin1String(".tsr"), Qt::CaseInsensitive)) {
      const auto other = doc::Document::load(path.toStdString());
      BRep_Builder bb;
      TopoDS_Compound all;
      bb.MakeCompound(all);
      for (const auto& b : other->bodies()) bb.Add(all, b.shape);
      shape = all;
    } else {
      shape = kernel::importShape(path.toStdString());
    }
  } catch (const std::exception& e) {
    return qs(e.what());
  }
  tsr::Inputs changes;
  changes["brep"] = kernel::toBrep(shape);
  return qs(session_.editFeature(featureId, changes));
}

void MainWindow::watchInsertedFiles() {
  if (!insertWatcher_) return;
  QStringList want;
  for (const auto& f : session_.document().features()) {
    if (f.commandId != doc::kCmdInsert) continue;
    const auto src = f.inputs.find("source");
    if (src == f.inputs.end()) continue;
    const QString path = qs(std::get<std::string>(src->second));
    if (!path.isEmpty() && QFileInfo::exists(path) && !want.contains(path)) want << path;
  }
  const QStringList have = insertWatcher_->files();
  for (const QString& p : have)
    if (!want.contains(p)) insertWatcher_->removePath(p);
  for (const QString& p : want)
    if (!have.contains(p)) insertWatcher_->addPath(p);
}

int MainWindow::insertFileChanged(const QString& path) {
  // Saved by replacing the file: watch the new one.
  if (insertWatcher_ && QFileInfo::exists(path) && !insertWatcher_->files().contains(path)) insertWatcher_->addPath(path);
  std::vector<int> ids;
  for (const auto& f : session_.document().features()) {
    if (f.commandId != doc::kCmdInsert) continue;
    const auto src = f.inputs.find("source");
    if (src != f.inputs.end() && qs(std::get<std::string>(src->second)) == path) ids.push_back(f.id);
  }
  if (ids.empty()) return 0;
  const QString file = QFileInfo(path).fileName();
  if (!QSettings().value(QStringLiteral("insert/autoUpdate"), true).toBool() || editor_ || active_ ||
      session_.document().hasOpenTransaction()) {
    statusBar()->showMessage(tr("%1 has changed: right-click its Insert in the timeline, Update from File.").arg(file), 8000);
    return 0;
  }
  int n = 0;
  for (int id : ids) {
    if (auto err = updateInsertFromFile(id); !err.isEmpty()) {
      statusBar()->showMessage(tr("%1 changed, but could not be read again: %2").arg(file, err), 8000);
      continue;
    }
    ++n;
  }
  if (n > 0) statusBar()->showMessage(tr("%1 changed: the design follows it (Undo puts it back).").arg(file), 6000);
  return n;
}

void MainWindow::insertFile() {
  if (editor_ || active_) return;
  const QString path = QFileDialog::getOpenFileName(
      this, tr("Insert Mesh / CAD File"), QString(),
      tr("Designs and CAD / mesh files (*.tsr *.step *.stp *.iges *.igs *.stl *.brep)"));
  if (path.isEmpty()) return;
  try {
    if (path.endsWith(QLatin1String(".tsr"), Qt::CaseInsensitive)) {
      if (auto err = insertDesign(path); !err.isEmpty()) throw std::runtime_error(err.toStdString());
      viewport_->fitAll();
      statusBar()->showMessage(tr("Inserted %1 as a component").arg(QFileInfo(path).fileName()), 5000);
      return;
    }
    const TopoDS_Shape s = kernel::importShape(path.toStdString());
    if (auto err = session_.run(doc::kCmdInsert, {{"source", path.toStdString()}, {"brep", kernel::toBrep(s)}});
        !err.empty())
      throw std::runtime_error(err);
    viewport_->fitAll();
    statusBar()->showMessage(tr("Inserted %1").arg(QFileInfo(path).fileName()), 5000);
  } catch (const std::exception& e) {
    QMessageBox::warning(this, tr("Insert"), qs(e.what()));
  }
}

void MainWindow::captureImage() {
  const QString path = QFileDialog::getSaveFileName(this, tr("Capture Image"), tr("capture.png"), tr("PNG image (*.png)"));
  if (path.isEmpty()) return;
  if (viewport_->capture().save(path)) statusBar()->showMessage(tr("Saved %1").arg(path), 4000);
  else QMessageBox::warning(this, tr("Capture Image"), tr("Could not save the image."));
}

// ---------------------------------------------------------------------------
// Preferences (navigation, camera, theme, grid)

// A feature's value as a configuration cell shows it: its expression, or the
// value in its unit ("12 mm"), a choice, or true / false.
std::string MainWindow::featureValueText(const std::string& target) const {
  const auto colon = target.find(':');
  if (colon == std::string::npos) return {};
  int id = 0;
  try {
    id = std::stoi(target.substr(0, colon));
  } catch (...) {
    return {};
  }
  const std::string input = target.substr(colon + 1);
  const auto f = session_.document().feature(id);
  // A sketch dimension: its expression, or its value.
  if (f && f->commandId == doc::kCmdSketch) {
    for (const auto& m : session_.document().modelParameters())
      if (m.owner == f->name && m.input.empty() && m.name == input)
        return m.expression.empty() ? formatQuantity(m.value, m.unit) : m.expression;
    return {};
  }
  const Command* cmd = f ? session_.commands().find(f->commandId) : nullptr;
  const InputDef* d = cmd ? cmd->def().input(input) : nullptr;
  if (!d) return {};
  if (auto it = f->inputs.find("=" + input); it != f->inputs.end())
    if (const auto* s = std::get_if<std::string>(&it->second)) return *s;
  const auto it = f->inputs.find(input);
  const Value v = it != f->inputs.end() ? it->second : d->defaultValue;
  if (const auto* x = std::get_if<double>(&v)) return d->type == InputType::Integer ? std::to_string(std::lround(*x))
                                                                                    : formatQuantity(*x, d->unit);
  if (const auto* b = std::get_if<bool>(&v)) return *b ? "true" : "false";
  if (const auto* s = std::get_if<std::string>(&v)) return *s;
  if (const auto* i = std::get_if<std::int64_t>(&v)) return std::to_string(*i);
  return {};
}

void MainWindow::applyPreferences() {
  QSettings s;
  const auto preset = static_cast<Viewport::NavPreset>(s.value(QStringLiteral("nav/preset"), 0).toInt());
  viewport_->setNavigation(preset, s.value(QStringLiteral("nav/reverseZoom"), false).toBool(),
                           s.value(QStringLiteral("nav/constrainedOrbit"), false).toBool(),
                           s.value(QStringLiteral("nav/perspective"), false).toBool());
  viewport_->setGridSpacing(s.value(QStringLiteral("grid/spacing"), 1.0).toDouble());
  // Incremental Move: steps in internal units (mm -> cm, deg -> rad).
  if (s.value(QStringLiteral("nav/incremental"), false).toBool())
    viewport_->setIncrements(s.value(QStringLiteral("nav/linearStep"), 1.0).toDouble() / 10,
                             s.value(QStringLiteral("nav/angularStep"), 5.0).toDouble() * M_PI / 180);
  else
    viewport_->setIncrements(0, 0);
  viewport_->setGridSnap(s.value(QStringLiteral("grid/snap"), true).toBool());
  viewport_->setAdaptiveGrid(s.value(QStringLiteral("grid/adaptive"), true).toBool());
  viewport_->setYUp(s.value(QStringLiteral("nav/yUp"), false).toBool());
}

void MainWindow::showPreferences() {
  QDialog d(this);
  d.setWindowTitle(tr("Preferences"));
  d.setMinimumWidth(460);
  QSettings s;
  auto* lay = new QVBoxLayout(&d);

  auto* nav = new QGroupBox(tr("Navigation"));
  auto* nf = new QFormLayout(nav);
  auto* preset = new QComboBox;
  preset->addItems({tr("Fusion style (middle pan, Shift+middle orbit)"), tr("SolidWorks style (middle orbit, Ctrl+middle pan)"),
                    tr("Tinkercad style (right orbit, middle pan)")});
  preset->setCurrentIndex(s.value(QStringLiteral("nav/preset"), 0).toInt());
  auto* reverse = new QCheckBox(tr("Reverse zoom direction"));
  reverse->setChecked(s.value(QStringLiteral("nav/reverseZoom"), false).toBool());
  auto* orbit = new QComboBox;
  orbit->addItems({tr("Free orbit"), tr("Constrained orbit (Z stays up)")});
  orbit->setCurrentIndex(s.value(QStringLiteral("nav/constrainedOrbit"), false).toBool() ? 1 : 0);
  auto* camera = new QComboBox;
  camera->addItems({tr("Orthographic"), tr("Perspective")});
  camera->setCurrentIndex(s.value(QStringLiteral("nav/perspective"), false).toBool() ? 1 : 0);
  nf->addRow(tr("Pan, Zoom, Orbit shortcuts"), preset);
  nf->addRow(QString(), reverse);
  nf->addRow(tr("Orbit type"), orbit);
  nf->addRow(tr("Default camera"), camera);
  // Default modeling orientation: which world axis the standard views,
  // the ViewCube and the ground treat as up.
  auto* upAxis = new QComboBox;
  upAxis->setObjectName(QStringLiteral("upAxis"));
  upAxis->addItems({tr("Z up"), tr("Y up")});
  upAxis->setCurrentIndex(s.value(QStringLiteral("nav/yUp"), false).toBool() ? 1 : 0);
  nf->addRow(tr("Default modeling orientation"), upAxis);
  lay->addWidget(nav);

  auto* gen = new QGroupBox(tr("General"));
  auto* gf = new QFormLayout(gen);
  auto* theme = new QComboBox;
  theme->addItems({tr("Dark"), tr("Light")});
  theme->setCurrentIndex(Theme::instance().dark() ? 0 : 1);
  auto* units = new QComboBox;
  units->addItems({QStringLiteral("mm"), QStringLiteral("in")});
  units->setCurrentText(s.value(QStringLiteral("doc/defaultUnits"), QStringLiteral("mm")).toString());
  gf->addRow(tr("Theme"), theme);
  gf->addRow(tr("Default units for new designs"), units);
  auto* autosave = new QSpinBox;
  autosave->setObjectName(QStringLiteral("autosaveMinutes"));
  autosave->setRange(0, 60);
  autosave->setSuffix(tr(" min"));
  autosave->setSpecialValueText(tr("Off"));
  autosave->setToolTip(tr("How often unsaved changes are copied for recovery after a crash (0: never)."));
  autosave->setValue(s.value(QStringLiteral("autosave/minutes"), 3).toInt());
  gf->addRow(tr("Autosave for recovery"), autosave);
  // Incremental Move: dragged arrows and the move triad go in round steps.
  auto* incremental = new QCheckBox(tr("Incremental move"));
  incremental->setObjectName(QStringLiteral("incrementalMove"));
  incremental->setChecked(s.value(QStringLiteral("nav/incremental"), false).toBool());
  auto* linearStep = new QDoubleSpinBox;
  linearStep->setRange(0.001, 1000);
  linearStep->setDecimals(3);
  linearStep->setSuffix(QStringLiteral(" mm"));
  linearStep->setValue(s.value(QStringLiteral("nav/linearStep"), 1.0).toDouble());
  auto* angularStep = new QDoubleSpinBox;
  angularStep->setRange(0.01, 180);
  angularStep->setSuffix(QStringLiteral(" deg"));
  angularStep->setValue(s.value(QStringLiteral("nav/angularStep"), 5.0).toDouble());
  gf->addRow(QString(), incremental);
  gf->addRow(tr("Linear increment"), linearStep);
  gf->addRow(tr("Angular increment"), angularStep);
  auto* autoInsert = new QCheckBox(tr("Update inserted designs when their files change"));
  autoInsert->setObjectName(QStringLiteral("insertAutoUpdate"));
  autoInsert->setChecked(s.value(QStringLiteral("insert/autoUpdate"), true).toBool());
  gf->addRow(QString(), autoInsert);
  lay->addWidget(gen);

  auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  lay->addWidget(buttons);
  connect(buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
  connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
  if (d.exec() != QDialog::Accepted) return;
  s.setValue(QStringLiteral("nav/preset"), preset->currentIndex());
  s.setValue(QStringLiteral("nav/reverseZoom"), reverse->isChecked());
  s.setValue(QStringLiteral("nav/constrainedOrbit"), orbit->currentIndex() == 1);
  s.setValue(QStringLiteral("nav/perspective"), camera->currentIndex() == 1);
  s.setValue(QStringLiteral("nav/yUp"), upAxis->currentIndex() == 1);
  s.setValue(QStringLiteral("doc/defaultUnits"), units->currentText());
  s.setValue(QStringLiteral("autosave/minutes"), autosave->value());
  s.setValue(QStringLiteral("nav/incremental"), incremental->isChecked());
  s.setValue(QStringLiteral("nav/linearStep"), linearStep->value());
  s.setValue(QStringLiteral("nav/angularStep"), angularStep->value());
  s.setValue(QStringLiteral("insert/autoUpdate"), autoInsert->isChecked());
  if (autosave_) enableAutosave(false);   // the new interval
  Theme::instance().apply(theme->currentIndex() == 0 ? Theme::Mode::Dark : Theme::Mode::Light);
  applyPreferences();
}

void MainWindow::gridSettings() {
  bool ok = false;
  // Adaptive (follows the zoom, the default) or a fixed spacing.
  const QStringList kinds{tr("Adaptive"), tr("Fixed")};
  const QString kind = QInputDialog::getItem(this, tr("Grid Settings"), tr("Grid:"), kinds,
                                             viewport_->adaptiveGrid() ? 0 : 1, false, &ok);
  if (!ok) return;
  const bool adaptive = kind == kinds[0];
  QSettings().setValue(QStringLiteral("grid/adaptive"), adaptive);
  viewport_->setAdaptiveGrid(adaptive);
  if (adaptive) return;
  const Unit u = lengthUnit();
  const double current = fromInternal(viewport_->fixedGridSpacing(), u);
  const double v = QInputDialog::getDouble(this, tr("Grid Settings"), tr("Grid spacing (%1):").arg(qs(std::string(unitSymbol(u)))),
                                           current, 0.001, 100000, u == Unit::Inch ? 4 : 3, &ok);
  if (!ok) return;
  QSettings().setValue(QStringLiteral("grid/spacing"), toInternal(v, u));
  viewport_->setGridSpacing(toInternal(v, u));
}

// ---------------------------------------------------------------------------
// INSPECT: Measure

void MainWindow::openMeasure() {
  if (measure_) {
    measure_->raise();
    return;
  }
  if (editor_) return;
  auto* d = toolWindow(this, tr("MEASURE"));
  measure_ = d;
  auto* lay = new QVBoxLayout(d);
  auto* filter = new QComboBox;
  filter->addItems({tr("Faces, edges, vertices"), tr("Bodies")});
  auto* form = new QFormLayout;
  form->addRow(tr("Selection filter"), filter);
  lay->addLayout(form);
  measureLabel_ = new QLabel(tr("Click one or two items in the canvas."));
  measureLabel_->setTextFormat(Qt::RichText);
  measureLabel_->setMinimumWidth(280);
  measureLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
  lay->addWidget(measureLabel_);
  auto* buttons = new QDialogButtonBox;
  auto* clear = buttons->addButton(tr("Clear"), QDialogButtonBox::ResetRole);
  buttons->addButton(QDialogButtonBox::Close);
  lay->addWidget(buttons);
  auto applyFilter = [this, filter] {
    measurePicks_.clear();
    viewport_->setSubShapePicking(filter->currentIndex() == 0
                                      ? std::vector<TopAbs_ShapeEnum>{TopAbs_VERTEX, TopAbs_EDGE, TopAbs_FACE}
                                      : std::vector<TopAbs_ShapeEnum>{});
    updateMeasure();
  };
  connect(filter, &QComboBox::currentIndexChanged, d, applyFilter);
  connect(clear, &QPushButton::clicked, d, [this] {
    measurePicks_.clear();
    updateMeasure();
  });
  connect(buttons, &QDialogButtonBox::rejected, d, &QDialog::close);
  connect(d, &QObject::destroyed, this, [this] {
    measurePicks_.clear();
    viewport_->setSubShapePicking({});
    viewport_->setMeasureLine(false);
    viewport_->setPickedShapes({});
  });
  d->show();
  placeDialog(d);
  applyFilter();
}

void MainWindow::measurePick(const TopoDS_Shape& s) {
  if (measurePicks_.size() >= 2) measurePicks_.clear();
  measurePicks_.push_back(s);
  updateMeasure();
}

void MainWindow::updateMeasure() {
  if (!measure_ || !measureLabel_) return;
  viewport_->setPickedShapes(measurePicks_);
  if (measurePicks_.empty()) {
    measureLabel_->setText(tr("Click one or two items in the canvas."));
    viewport_->setMeasureLine(false);
    return;
  }
  kernel::Measurement m;
  try {
    m = kernel::measure(measurePicks_);
  } catch (const std::exception& e) {
    measureLabel_->setText(qs(e.what()));
    return;
  }
  const Unit u = lengthUnit();
  const double f = fromInternal(1.0, u);
  const QString sym = qs(std::string(unitSymbol(u)));
  QString html = QStringLiteral("<table cellspacing='4'>");
  QString lineLabel;
  for (const auto& v : m.values) {
    QString text;
    switch (v.kind) {
      case kernel::Measurement::Kind::Length: text = QStringLiteral("%1 %2").arg(v.value * f, 0, 'f', u == Unit::Inch ? 4 : 3).arg(sym); break;
      case kernel::Measurement::Kind::Area: text = QStringLiteral("%1 %2²").arg(v.value * f * f, 0, 'f', 3).arg(sym); break;
      case kernel::Measurement::Kind::Volume: text = QStringLiteral("%1 %2³").arg(v.value * f * f * f, 0, 'f', 3).arg(sym); break;
      case kernel::Measurement::Kind::Angle: text = QStringLiteral("%1°").arg(v.value * 180.0 / M_PI, 0, 'f', 2); break;
    }
    if (v.name == "Distance") lineLabel = text;
    html += QStringLiteral("<tr><td><b>%1</b></td><td align='right'>%2</td></tr>").arg(qs(v.name), text);
  }
  html += QStringLiteral("</table>");
  measureLabel_->setText(html);
  if (m.hasLine)
    viewport_->setMeasureLine(true, gp_Pnt(m.from.x, m.from.y, m.from.z), gp_Pnt(m.to.x, m.to.y, m.to.z), lineLabel);
  else
    viewport_->setMeasureLine(false);
  measure_->adjustSize();
}

// ---------------------------------------------------------------------------
// INSPECT: Section Analysis, Center of Mass, Interference

gp_Ax3 MainWindow::sectionFrame() const {
  gp_Ax3 f;
  try {
    f = session_.document().planeFrame(section_.plane.toStdString());
  } catch (const std::exception&) {
    f = sketch::planeFrame("XZ");
  }
  if (std::abs(section_.angle) > 1e-12) f.Rotate(gp_Ax1(f.Location(), f.XDirection()), section_.angle);
  f.Translate(gp_Vec(f.Direction()) * section_.offset);
  return f;
}

gp_Pln MainWindow::sectionPlane() const {
  const gp_Ax3 f = sectionFrame();
  gp_Dir n = f.Direction();
  if (section_.flip) n.Reverse();
  return gp_Pln(f.Location(), n);
}

// The section's drag arrow: on the plane where it crosses the middle of the
// model, along the plane's normal (before the offset).
void MainWindow::updateSectionArrow() {
  if (!sectionPanel_ || sectionPicking_ || !section_.active) return;
  const gp_Ax3 f = sectionFrame();
  const gp_Dir n = f.Direction();
  gp_Pnt c = f.Location();
  bool any = false;
  double x0 = 1e300, y0 = 1e300, z0 = 1e300, x1 = -1e300, y1 = -1e300, z1 = -1e300;
  for (const auto& b : session_.document().bodies()) {
    const auto bb = kernel::boundingBox(b.shape);
    x0 = std::min(x0, bb.min.x), y0 = std::min(y0, bb.min.y), z0 = std::min(z0, bb.min.z);
    x1 = std::max(x1, bb.max.x), y1 = std::max(y1, bb.max.y), z1 = std::max(z1, bb.max.z);
    any = true;
  }
  if (any) {
    const gp_Pnt mid((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2);
    c = mid.Translated(-gp_Vec(n) * gp_Vec(f.Location(), mid).Dot(gp_Vec(n)));   // onto the section plane
  }
  const gp_Pnt base = c.Translated(-gp_Vec(n) * section_.offset);
  viewport_->setDragArrow(base, n, section_.offset, formatLength(section_.offset));
  // A ring round the plane's X axis turns it (the Angle), as in the familiar tool.
  gp_Dir n0 = n;   // the normal before the turn: where the angle counts from
  n0.Rotate(gp_Ax1(base, f.XDirection()), -section_.angle);
  double size = 1;
  if (any) size = 0.35 * std::max({x1 - x0, y1 - y0, z1 - z0});
  viewport_->setDragRing(gp_Ax1(base, f.XDirection()), n0, size, section_.angle,
                         QStringLiteral("%1 deg").arg(section_.angle * 180.0 / 3.14159265358979323846, 0, 'g', 4), 1);
}

// Section Analysis is kept with the design: its plane, offset, angle, flip,
// and whether it is on and shown.
void MainWindow::keepSection() {
  QJsonObject o{{QStringLiteral("active"), section_.active}, {QStringLiteral("visible"), section_.visible},
                {QStringLiteral("plane"), section_.plane},   {QStringLiteral("offset"), section_.offset},
                {QStringLiteral("angle"), section_.angle},   {QStringLiteral("flip"), section_.flip}};
  const std::string json =
      section_.active ? QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString() : std::string();
  sectionKept_ = json;
  if (auto err = session_.setSectionAnalysis(json); !err.empty()) statusBar()->showMessage(qs(err), 4000);
}

void MainWindow::followKeptSection() {
  if (sectionPanel_) return;   // being edited: the panel's state wins
  const std::string json = session_.document().sectionAnalysis();
  if (json == sectionKept_) return;
  sectionKept_ = json;
  SectionState s;
  if (!json.empty()) {
    const QJsonObject o = QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
    s.active = o.value(QStringLiteral("active")).toBool();
    s.visible = o.value(QStringLiteral("visible")).toBool(true);
    s.plane = o.value(QStringLiteral("plane")).toString(QStringLiteral("XZ"));
    s.offset = o.value(QStringLiteral("offset")).toDouble();
    s.angle = o.value(QStringLiteral("angle")).toDouble();
    s.flip = o.value(QStringLiteral("flip")).toBool();
  }
  section_ = s;
  viewport_->setSection(section_.active && section_.visible, sectionPlane());
}

void MainWindow::applySection() {
  viewport_->setSection(section_.active && section_.visible, sectionPlane());
  refresh();
}

void MainWindow::openSection() {
  if (editor_ || active_ || sectionPanel_) return;
  const auto saved = section_;
  // Like the familiar tool: first click a face or plane, then drag the arrow.
  auto* d = new QDialog(viewport_);
  d->setParent(viewport_, Qt::Widget);
  d->setProperty("panel", true);
  d->setAutoFillBackground(true);
  d->setObjectName(QStringLiteral("sectionPanel"));
  d->setAttribute(Qt::WA_DeleteOnClose);
  sectionPanel_ = d;
  sectionPicking_ = true;
  auto* title = new QLabel(QStringLiteral("\u2014  ") + tr("SECTION ANALYSIS"));
  title->setObjectName(QStringLiteral("panelTitle"));
  auto* form = new QFormLayout;
  auto* pickRow = new QWidget;
  auto* pickLay = new QHBoxLayout(pickRow);
  pickLay->setContentsMargins(0, 0, 0, 0);
  auto* pickLabel = new QLabel(tr("Click a face or plane"));
  auto* repick = new QPushButton(tr("Select"));
  repick->setObjectName(QStringLiteral("sectionSelect"));
  pickLay->addWidget(pickLabel, 1);
  pickLay->addWidget(repick);
  auto* plane = new QComboBox;
  plane->setObjectName(QStringLiteral("sectionPlane"));
  plane->addItems({QStringLiteral("XY"), QStringLiteral("XZ"), QStringLiteral("YZ")});
  for (const auto& pl : session_.document().planes()) plane->addItem(qs(pl.name));
  plane->setVisible(false);
  const Unit u = lengthUnit();
  auto* offset = new QDoubleSpinBox;
  offset->setRange(-1e6, 1e6);
  offset->setDecimals(u == Unit::Inch ? 4 : 2);
  offset->setSuffix(QStringLiteral(" ") + qs(std::string(unitSymbol(u))));
  offset->setValue(fromInternal(section_.offset, u));
  // Slider across the design's extent along the plane normal.
  double lo = -10, hi = 10;
  for (const auto& b : session_.document().bodies()) {
    const auto bb = kernel::boundingBox(b.shape);
    lo = std::min({lo, bb.min.x, bb.min.y, bb.min.z});
    hi = std::max({hi, bb.max.x, bb.max.y, bb.max.z});
  }
  auto* slider = new QSlider(Qt::Horizontal);
  slider->setRange(static_cast<int>(lo * 100), static_cast<int>(hi * 100));
  slider->setValue(static_cast<int>(section_.offset * 100));
  auto* flip = new QCheckBox(tr("Flip side"));
  flip->setChecked(section_.flip);
  offset->setObjectName(QStringLiteral("sectionDistance"));
  auto* angle = new QDoubleSpinBox;
  angle->setObjectName(QStringLiteral("sectionAngle"));
  angle->setRange(-360, 360);
  angle->setDecimals(1);
  angle->setSuffix(QStringLiteral(" deg"));
  angle->setValue(section_.angle * 180.0 / 3.14159265358979323846);
  form->addRow(tr("Face/Plane"), pickRow);
  form->addRow(QString(), plane);
  form->addRow(tr("Distance"), offset);
  form->addRow(QString(), slider);
  form->addRow(tr("Angle"), angle);
  form->addRow(QString(), flip);
  auto* lay = new QVBoxLayout(d);
  lay->setContentsMargins(10, 6, 10, 8);
  lay->addWidget(title);
  lay->addLayout(form);
  auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  auto* remove = buttons->addButton(tr("Remove"), QDialogButtonBox::DestructiveRole);
  buttons->button(QDialogButtonBox::Ok)->setObjectName(QStringLiteral("sectionOk"));
  remove->setObjectName(QStringLiteral("sectionRemove"));
  lay->addWidget(buttons);

  auto update = [this, offset, angle, flip, u] {
    if (sectionPicking_) return;
    section_.offset = toInternal(offset->value(), u);
    section_.angle = angle->value() * 3.14159265358979323846 / 180.0;
    section_.flip = flip->isChecked();
    section_.active = true;
    section_.visible = true;
    applySection();
    updateSectionArrow();
  };
  // A plane chosen (clicked in the canvas or from the list): the section starts there.
  auto usePlane = [this, offset, angle, pickLabel, update](const QString& spec, const QString& label) {
    section_.plane = spec;
    sectionPicking_ = false;
    viewport_->setPlanePicking(false);
    pickLabel->setText(label);
    {
      const QSignalBlocker a(offset), b(angle);
      offset->setValue(0);
      angle->setValue(0);
    }
    update();
  };
  connect(plane, &QComboBox::textActivated, d, [usePlane](const QString& t) { usePlane(t, t); });
  connect(repick, &QPushButton::clicked, d, [this, pickLabel] {
    sectionPicking_ = true;
    pickLabel->setText(tr("Click a face or plane"));
    viewport_->clearDragArrow();
    viewport_->setPlanePicking(true);
  });
  connect(this, &MainWindow::sectionPlanePicked, d, usePlane);
  connect(this, &MainWindow::sectionArrowMoved, d, [offset, u](double v) {
    offset->setValue(fromInternal(v, u));   // runs update()
  });
  connect(this, &MainWindow::sectionRingMoved, d, [angle](double a) {
    angle->setValue(std::remainder(a * 180.0 / 3.14159265358979323846, 360.0));   // runs update()
  });
  connect(offset, &QDoubleSpinBox::valueChanged, d, update);
  connect(angle, &QDoubleSpinBox::valueChanged, d, update);
  connect(flip, &QCheckBox::toggled, d, update);
  connect(slider, &QSlider::valueChanged, d, [offset, slider, u] {
    const QSignalBlocker b(slider);
    offset->setValue(fromInternal(slider->value() / 100.0, u));
  });
  connect(buttons, &QDialogButtonBox::accepted, d, &QDialog::accept);
  connect(d, &QDialog::accepted, this, [this] { keepSection(); });
  connect(buttons, &QDialogButtonBox::rejected, d, [this, d, saved] {
    section_ = saved;
    applySection();
    d->reject();
  });
  connect(remove, &QPushButton::clicked, d, [this, d] {
    section_.active = false;
    applySection();
    d->reject();
    keepSection();
  });
  connect(d, &QDialog::finished, this, [this, d] {
    sectionPanel_ = nullptr;   // closed now, deleted later
    sectionPicking_ = false;
    viewport_->setPlanePicking(false);
    viewport_->clearDragArrow();
    d->hide();
    d->deleteLater();
  });
  d->show();
  placeDialog(d);
  viewport_->setPlanePicking(true);
  statusBar()->showMessage(tr("Section Analysis: click a face or plane, then drag the arrow."), 5000);
}

void MainWindow::showCenterOfMass() {
  if (comShown_) {
    comShown_ = false;
    viewport_->setMarker(false);
    statusBar()->clearMessage();
    return;
  }
  const auto bodies = session_.document().bodies();
  if (bodies.empty()) {
    statusBar()->showMessage(tr("There is no body."), 3000);
    return;
  }
  const QStringList sel = viewport_->selectedBodies();
  const doc::Body* body = &bodies.back();
  for (const auto& b : bodies)
    if (!sel.isEmpty() && qs(b.name) == sel.first()) body = &b;
  const auto mp = kernel::massProperties(body->shape);
  const auto& c = mp.centerOfMass;
  const QString text = tr("%1 center of mass: X %2, Y %3, Z %4")
                           .arg(qs(body->name), formatLength(c.x), formatLength(c.y), formatLength(c.z));
  viewport_->setMarker(true, gp_Pnt(c.x, c.y, c.z), tr("Center of mass"));
  comShown_ = true;
  statusBar()->showMessage(text);
}

void MainWindow::checkInterference() {
  const auto bodies = session_.document().bodies();
  std::vector<TopoDS_Shape> overlaps;
  QStringList lines;
  const Unit u = lengthUnit();
  const double f = fromInternal(1.0, u);
  for (size_t i = 0; i < bodies.size(); ++i)
    for (size_t j = i + 1; j < bodies.size(); ++j) {
      BRepAlgoAPI_Common common(bodies[i].shape, bodies[j].shape);
      if (!common.IsDone()) continue;
      const double v = kernel::massProperties(common.Shape()).volume;
      if (v > 1e-9) {
        overlaps.push_back(common.Shape());
        lines << tr("%1 and %2 overlap by %3 %4³").arg(qs(bodies[i].name), qs(bodies[j].name))
                     .arg(v * f * f * f, 0, 'f', 3).arg(qs(std::string(unitSymbol(u))));
      }
    }
  viewport_->setPickedShapes(overlaps);
  QMessageBox::information(this, tr("Interference"),
                           lines.isEmpty() ? tr("No interference between %n bodies.", nullptr, static_cast<int>(bodies.size()))
                                           : lines.join(QLatin1Char('\n')));
  viewport_->setPickedShapes({});
}

} // namespace tsr::app
