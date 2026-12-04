#include "SketchPalette.h"
#include "Icons.h"
#include "SketchEditor.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPushButton>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

namespace tsr::app {

using Tool = SketchEditor::Tool;

SketchPalette::SketchPalette(SketchEditor* editor, QWidget* parent) : QDialog(parent), editor_(editor) {
  setParent(parent, Qt::Widget);   // embedded in the canvas, not a window
  setObjectName(QStringLiteral("sketchPalette"));
  setProperty("panel", true);
  setAutoFillBackground(true);
  setMinimumWidth(250);

  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(10, 6, 10, 8);
  layout->setSpacing(2);

  // Title row: "—" folds the palette away, like the familiar one.
  auto* titleRow = new QHBoxLayout;
  auto* fold = new QToolButton;
  fold->setObjectName(QStringLiteral("palette.fold"));
  fold->setText(QStringLiteral("—"));
  fold->setAutoRaise(true);
  fold->setToolTip(tr("Collapse or expand the palette"));
  auto* title = new QLabel(tr("SKETCH PALETTE"));
  title->setObjectName(QStringLiteral("panelTitle"));
  titleRow->addWidget(fold);
  titleRow->addWidget(title, 1);
  layout->addLayout(titleRow);

  body_ = new QWidget;
  auto* bodyLayout = new QVBoxLayout(body_);
  bodyLayout->setContentsMargins(0, 0, 0, 0);
  bodyLayout->setSpacing(2);
  layout->addWidget(body_);
  connect(fold, &QToolButton::clicked, this, [this] {
    body_->setVisible(!body_->isVisible());
    fit();
  });

  // Feature Options: the variants of the current tool.
  featureSection_ = new QWidget;
  {
    auto* g = new QGridLayout(featureSection_);
    g->setContentsMargins(14, 2, 0, 4);
    // A row per tool family: its name and one button per variant, as the
    // familiar palette shows them.
    struct Variant {
      Tool tool;
      const char* name;
      const char* icon;
      QString tip;
    };
    auto family = [&](const QString& label, const std::vector<Variant>& variants) {
      Family f;
      f.row = new QWidget;
      auto* buttons = new QHBoxLayout(f.row);
      buttons->setContentsMargins(0, 0, 0, 0);
      buttons->setSpacing(2);
      buttons->addWidget(new QLabel(label), 1);
      for (const Variant& v : variants) {
        QToolButton* b = toolButton(QString::fromLatin1(v.name), QString::fromLatin1(v.icon), v.tip);
        const Tool tool = v.tool;
        connect(b, &QToolButton::clicked, this, [this, tool] {
          if (editor_) editor_->setTool(tool);
          sync();
        });
        buttons->addWidget(b);
        f.buttons.emplace_back(static_cast<int>(tool), b);
      }
      g->addWidget(f.row, static_cast<int>(families_.size()), 0);
      families_.push_back(std::move(f));
    };
    family(tr("Rectangle"), {{Tool::Rectangle, "palette.rect2pt", "rectangle", tr("2-Point Rectangle")},
                             {Tool::ThreePointRectangle, "palette.rect3pt", "rectangle-3pt", tr("3-Point Rectangle")},
                             {Tool::CenterRectangle, "palette.rectCenter", "center-rectangle", tr("Center Rectangle")}});
    family(tr("Circle"), {{Tool::Circle, "palette.circleCenter", "circle", tr("Center Diameter Circle")},
                          {Tool::TwoPointCircle, "palette.circle2pt", "circle-2pt", tr("2-Point Circle")},
                          {Tool::ThreePointCircle, "palette.circle3pt", "circle-3pt", tr("3-Point Circle")},
                          {Tool::TwoTangentCircle, "palette.circle2tan", "circle-2tan", tr("2-Tangent Circle")},
                          {Tool::ThreeTangentCircle, "palette.circle3tan", "circle-3tan", tr("3-Tangent Circle")}});
    family(tr("Arc"), {{Tool::ThreePointArc, "palette.arc3pt", "arc-3pt", tr("3-Point Arc")},
                       {Tool::Arc, "palette.arcCenter", "arc", tr("Center Point Arc")},
                       {Tool::TangentArc, "palette.arcTangent", "arc-tangent", tr("Tangent Arc")}});
    family(tr("Polygon"), {{Tool::CircumscribedPolygon, "palette.polygonCircumscribed", "polygon-circumscribed", tr("Circumscribed Polygon")},
                           {Tool::Polygon, "palette.polygonInscribed", "polygon", tr("Inscribed Polygon")},
                           {Tool::EdgePolygon, "palette.polygonEdge", "polygon-edge", tr("Edge Polygon")}});
    family(tr("Slot"), {{Tool::Slot, "palette.slotCenter", "slot", tr("Center to Center Slot")},
                        {Tool::OverallSlot, "palette.slotOverall", "slot-overall", tr("Overall Slot")},
                        {Tool::ArcSlot, "palette.slotArc", "slot-arc", tr("Center Point Arc Slot")}});
    family(tr("Spline"), {{Tool::Spline, "palette.splineFit", "spline", tr("Fit Point Spline")},
                          {Tool::ControlSpline, "palette.splineControl", "spline-control", tr("Control Point Spline")}});
    family(tr("Line"), {{Tool::Line, "palette.line", "line", tr("Line")},
                        {Tool::MidpointLine, "palette.lineMid", "line-mid", tr("Midpoint Line")}});
    family(tr("Text"), {{Tool::Text, "palette.text", "text", tr("Text (in a box or on a point)")},
                        {Tool::TextOnPath, "palette.textPath", "text-path", tr("Text on Path")}});
    const int chamferAt = static_cast<int>(families_.size());

    // Chamfer: its type, and Flip (which curve the first distance is on).
    chamferRow_ = new QWidget;
    auto* ch = new QGridLayout(chamferRow_);
    ch->setContentsMargins(0, 0, 0, 0);
    ch->addWidget(new QLabel(tr("Chamfer type")), 0, 0, 1, 2);
    chamferType_ = new QComboBox;
    chamferType_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    chamferType_->setMinimumContentsLength(14);
    chamferType_->setObjectName(QStringLiteral("palette.chamferType"));
    chamferType_->addItems({tr("Equal distance"), tr("Distance and angle"), tr("Two distances")});
    chamferFlip_ = new QToolButton;
    chamferFlip_->setObjectName(QStringLiteral("palette.chamferFlip"));
    chamferFlip_->setText(QString::fromUtf8("\u21C4"));   // two arrows: swap
    chamferFlip_->setToolTip(tr("Flip: put the first distance on the other curve"));
    chamferFlip_->setCheckable(true);
    ch->addWidget(chamferType_, 1, 0);
    ch->addWidget(chamferFlip_, 1, 1);
    ch->setColumnStretch(0, 1);
    connect(chamferType_, &QComboBox::activated, this, [this](int i) {
      if (editor_) editor_->setChamferType(static_cast<SketchEditor::ChamferType>(i));
      sync();
    });
    connect(chamferFlip_, &QToolButton::clicked, this, [this] {
      if (editor_) editor_->flipChamfer();
      sync();
    });
    g->addWidget(chamferRow_, chamferAt, 0);
    // Project, Intersect, Include 3D Geometry: whether the copies stay linked
    // to the body (and follow it when it changes).
    projectRow_ = new QWidget;
    auto* pr = new QHBoxLayout(projectRow_);
    pr->setContentsMargins(0, 0, 0, 0);
    projectionLink_ = new QCheckBox(tr("Projection Link"));
    projectionLink_->setObjectName(QStringLiteral("palette.projectionLink"));
    projectionLink_->setFocusPolicy(Qt::NoFocus);
    projectionLink_->setToolTip(tr("On: projected geometry follows the body it came from when the body changes. "
                                   "Off: it stays where it was made."));
    projectionLink_->setChecked(true);
    pr->addWidget(projectionLink_);
    pr->addStretch(1);
    connect(projectionLink_, &QCheckBox::toggled, this, [this](bool on) {
      if (editor_) editor_->setProjectionLink(on);
    });
    g->addWidget(projectRow_, chamferAt + 1, 0);
    // Offset: the whole connected chain, or the clicked curve alone.
    offsetRow_ = new QWidget;
    auto* orow = new QHBoxLayout(offsetRow_);
    orow->setContentsMargins(0, 0, 0, 0);
    offsetChain_ = new QCheckBox(tr("Chain Selection"));
    offsetChain_->setObjectName(QStringLiteral("palette.offsetChain"));
    offsetChain_->setFocusPolicy(Qt::NoFocus);
    offsetChain_->setToolTip(tr("On: the curves connected to the one you click are offset together. "
                                "Off: only the curve you click."));
    offsetChain_->setChecked(true);
    orow->addWidget(offsetChain_);
    orow->addStretch(1);
    connect(offsetChain_, &QCheckBox::toggled, this, [this](bool on) {
      if (editor_) editor_->setOffsetChain(on);
    });
    g->addWidget(offsetRow_, chamferAt + 2, 0);
    g->setColumnStretch(0, 1);
  }
  bodyLayout->addWidget(sectionHeader(tr("Feature Options"), featureSection_));
  bodyLayout->addWidget(featureSection_);

  // Options.
  auto* options = new QWidget;
  auto* g = new QGridLayout(options);
  g->setContentsMargins(14, 2, 0, 4);
  g->setVerticalSpacing(4);
  g->setColumnStretch(0, 1);
  int row = 0;
  auto addRow = [&](const QString& label, QWidget* control) {
    g->addWidget(new QLabel(label), row, 0);
    g->addWidget(control, row, 1, Qt::AlignRight);
    ++row;
  };
  auto addRowLayout = [&](const QString& label, QLayout* control) {
    g->addWidget(new QLabel(label), row, 0);
    g->addLayout(control, row, 1, Qt::AlignRight);
    ++row;
  };

  lineNormal_ = toolButton(QStringLiteral("palette.linetypeNormal"), QStringLiteral("line"), tr("Normal geometry"));
  lineConstruction_ = toolButton(QStringLiteral("palette.linetypeConstruction"), QStringLiteral("construction"),
                                 tr("Construction geometry (X): reference only, never a profile"));
  connect(lineNormal_, &QToolButton::clicked, this, [this] { if (editor_) editor_->setConstruction(false); sync(); });
  connect(lineConstruction_, &QToolButton::clicked, this, [this] { if (editor_) editor_->setConstruction(true); sync(); });
  auto* linetype = new QHBoxLayout;
  linetype->addWidget(lineNormal_);
  linetype->addWidget(lineConstruction_);
  lineCenter_ = toolButton(QStringLiteral("palette.linetypeCenterline"), QStringLiteral("centerline"),
                           tr("Centerline: selected lines become centre lines (dash-dot, reference only); with none "
                              "selected, the lines drawn next are"));
  connect(lineCenter_, &QToolButton::clicked, this, [this] {
    if (editor_ && !editor_->toggleSelectedCenterline()) editor_->setCenterline(!editor_->centerline());
    sync();
  });
  linetype->addWidget(lineCenter_);
  addRowLayout(tr("Linetype"), linetype);

  auto* lookAt = toolButton(QStringLiteral("palette.lookAt"), QStringLiteral("look-at"), tr("Look straight at the sketch plane"));
  lookAt->setCheckable(false);
  connect(lookAt, &QToolButton::clicked, this, &SketchPalette::lookAtRequested);
  addRow(tr("Look At"), lookAt);

  grid_ = option(QStringLiteral("palette.grid"), tr("Sketch Grid"), true);
  snap_ = option(QStringLiteral("palette.snap"), tr("Snap"), false);
  slice_ = option(QStringLiteral("palette.slice"), tr("Slice"), false);
  slice_->setToolTip(tr("Cut away the bodies in front of the sketch plane"));
  profiles_ = option(QStringLiteral("palette.profiles"), tr("Profile"), true);
  points_ = option(QStringLiteral("palette.points"), tr("Points"), true);
  dimensions_ = option(QStringLiteral("palette.dimensions"), tr("Dimensions"), true);
  constraints_ = option(QStringLiteral("palette.constraints"), tr("Constraints"), true);
  projected_ = option(QStringLiteral("palette.projected"), tr("Projected Geometries"), true);
  projected_->setToolTip(tr("Body edges and corners copied into the sketch when you snap to them (purple)"));
  QCheckBox* projected = projected_;
  construction_ = option(QStringLiteral("palette.construction"), tr("Construction Geometries"), true);
  auto* sketch3d = option(QStringLiteral("palette.3d"), tr("3D Sketch"), false);
  sketch3d->setToolTip(tr("Draw off the sketch plane: clicks snap to body corners anywhere; double-click a point to "
                          "set its height"));
  connect(sketch3d, &QCheckBox::toggled, this, [this](bool on) {
    if (editor_) editor_->set3D(on);
  });
  for (QCheckBox* c : {grid_, snap_, slice_, profiles_, points_, dimensions_, constraints_, projected, construction_, sketch3d})
    addRow(c->accessibleName(), c);
  // As this sketch was left (its settings are kept with it).
  if (editor_) {
    const auto& d = editor_->display();
    for (const auto& [box, on] : {std::pair{profiles_, d.profiles}, {points_, d.points}, {dimensions_, d.dimensions},
                                  {constraints_, d.constraints}, {projected_, d.projected},
                                  {construction_, d.construction}, {sketch3d, editor_->is3D()}}) {
      const QSignalBlocker quiet(box);
      box->setChecked(on);
    }
  }

  connect(grid_, &QCheckBox::toggled, this, &SketchPalette::gridToggled);
  connect(snap_, &QCheckBox::toggled, this, &SketchPalette::snapToggled);
  connect(slice_, &QCheckBox::toggled, this, &SketchPalette::sliceToggled);
  for (QCheckBox* c : {profiles_, points_, dimensions_, constraints_, construction_, projected_})
    connect(c, &QCheckBox::toggled, this, [this] { applyDisplay(); });

  bodyLayout->addWidget(sectionHeader(tr("Options"), options));
  bodyLayout->addWidget(options);

  auto* finish = new QPushButton(tr("Finish Sketch"));
  finish->setObjectName(QStringLiteral("palette.finish"));
  connect(finish, &QPushButton::clicked, this, &SketchPalette::finishRequested);
  auto* finishRow = new QHBoxLayout;
  finishRow->addStretch();
  finishRow->addWidget(finish);
  bodyLayout->addLayout(finishRow);

  if (editor_) {
    const auto& d = editor_->display();
    for (auto [box, on] : {std::pair{profiles_, d.profiles}, {points_, d.points}, {dimensions_, d.dimensions},
                           {constraints_, d.constraints}, {construction_, d.construction}}) {
      const QSignalBlocker b(box);
      box->setChecked(on);
    }
  }
  sync();
}

void SketchPalette::keyPressEvent(QKeyEvent* e) {
  // Hand the key to the canvas (the sketch's tools) and the focus with it.
  if (QWidget* canvas = parentWidget()) {
    canvas->setFocus();
    QCoreApplication::sendEvent(canvas, e);
    return;
  }
  e->ignore();
}

QToolButton* SketchPalette::toolButton(const QString& name, const QString& iconName, const QString& tip) {
  auto* b = new QToolButton;
  b->setFocusPolicy(Qt::NoFocus);   // a click on it leaves the keyboard with the sketch
  b->setObjectName(name);
  setIcon(b, iconName);
  b->setIconSize(QSize(20, 20));
  b->setCheckable(true);
  b->setAutoRaise(true);
  b->setToolTip(tip);
  b->setAccessibleName(tip);
  return b;
}

QWidget* SketchPalette::sectionHeader(const QString& title, QWidget* body) {
  auto* h = new QToolButton;
  h->setText(title);
  h->setObjectName(QStringLiteral("palette.section"));
  h->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  h->setArrowType(Qt::DownArrow);
  h->setAutoRaise(true);
  QFont f = h->font();
  f.setBold(true);
  h->setFont(f);
  connect(h, &QToolButton::clicked, this, [this, h, body] {
    const bool show = !body->isVisible();
    body->setVisible(show);
    h->setArrowType(show ? Qt::DownArrow : Qt::RightArrow);
    fit();
  });
  return h;
}

QCheckBox* SketchPalette::option(const QString& name, const QString& label, bool on) {
  auto* c = new QCheckBox;
  c->setObjectName(name);
  c->setAccessibleName(label);
  c->setChecked(on);
  return c;
}

void SketchPalette::applyDisplay() {
  if (!editor_) return;
  SketchEditor::Display d;
  d.profiles = profiles_->isChecked();
  d.points = points_->isChecked();
  d.dimensions = dimensions_->isChecked();
  d.constraints = constraints_->isChecked();
  d.construction = construction_->isChecked();
  d.projected = projected_->isChecked();
  editor_->setDisplay(d);
}

void SketchPalette::sync() {
  if (!editor_) return;
  const Tool t = editor_->tool();
  const bool chamfer = t == Tool::Chamfer;
  const bool project = t == Tool::Project || t == Tool::Intersect || t == Tool::Include3D;
  const bool offset = t == Tool::Offset;
  bool any = chamfer || project || offset;
  for (auto& f : families_) {
    bool mine = false;
    for (auto& [tool, button] : f.buttons) {
      button->setChecked(tool == static_cast<int>(t));
      mine = mine || tool == static_cast<int>(t);
    }
    f.row->setVisible(mine);
    any = any || mine;
  }
  chamferRow_->setVisible(chamfer);
  projectRow_->setVisible(project);
  projectionLink_->setChecked(editor_->projectionLink());
  offsetRow_->setVisible(offset);
  offsetChain_->setChecked(editor_->offsetChain());
  chamferType_->setCurrentIndex(static_cast<int>(editor_->chamferType()));
  chamferFlip_->setChecked(editor_->chamferFlipped());
  featureSection_->setVisible(any);
  // The section header sits right before the section.
  if (auto* lay = body_->layout())
    for (int i = 0; i + 1 < lay->count(); ++i)
      if (lay->itemAt(i + 1)->widget() == featureSection_ && lay->itemAt(i)->widget())
        lay->itemAt(i)->widget()->setVisible(any);
  lineNormal_->setChecked(!editor_->construction());
  lineConstruction_->setChecked(editor_->construction() && !editor_->centerline());
  lineCenter_->setChecked(editor_->centerline());
  fit();
}

void SketchPalette::fit() {
  if (body_ && body_->layout()) body_->layout()->activate();
  if (layout()) layout()->activate();
  adjustSize();
  // Once Qt has laid out what was shown or hidden, fit again.
  QTimer::singleShot(0, this, [this] {
    if (layout()) layout()->activate();
    adjustSize();
  });
}

void SketchPalette::setGrid(bool on, bool snap) {
  const QSignalBlocker a(grid_), b(snap_);
  grid_->setChecked(on);
  snap_->setChecked(snap);
}

bool SketchPalette::sliceOn() const { return slice_->isChecked(); }

} // namespace tsr::app
