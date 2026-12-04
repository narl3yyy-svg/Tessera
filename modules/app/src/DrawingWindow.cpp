#include "DrawingWindow.h"

#include <gp_Cylinder.hxx>

#include <TopoDS.hxx>

#include <TopExp_Explorer.hxx>

#include <BRepAdaptor_Surface.hxx>

#include <BRepBndLib.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <GProp_PrincipalProps.hxx>
#include <Bnd_Box.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <gp_Ax3.hxx>
#include <gp_Trsf.hxx>
#include <array>
#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDate>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QGraphicsItemGroup>
#include <QGraphicsPathItem>
#include <QGraphicsRectItem>
#include <QGraphicsScene>
#include <QGraphicsSimpleTextItem>
#include <QGraphicsView>
#include <set>
#include <QInputDialog>
#include <QCloseEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QRegularExpression>
#include <QScrollBar>
#include <QStatusBar>
#include <QTextStream>
#include <QToolBar>
#include <QToolButton>
#include <QTabBar>
#include <QSpinBox>
#include <QHBoxLayout>
#include <QMenu>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <functional>
#include <numbers>

namespace tsr::app {
// A view on the sheet: dragged as one piece; a view projected from the Front
// view keeps in line with it (constrain), and the Front view carries its
// projected views along (moved).
class ViewGroup : public QGraphicsItemGroup {
public:
  ViewGroup() { setFlag(QGraphicsItem::ItemSendsGeometryChanges); }
  std::function<QPointF(const QPointF&)> constrain;
  std::function<void(const QPointF&)> moved;   // by how much
protected:
  QVariant itemChange(GraphicsItemChange change, const QVariant& value) override {
    if (change == ItemPositionChange && constrain) return constrain(value.toPointF());
    if (change == ItemPositionHasChanged && moved) {
      const QPointF now = value.toPointF();
      const QPointF d = now - last_;
      last_ = now;
      if (!d.isNull()) moved(d);
    }
    if (change == ItemPositionHasChanged) last_ = value.toPointF();
    return QGraphicsItemGroup::itemChange(change, value);
  }
public:
  QPointF last_;
};


namespace {

constexpr double kGap = 20;          // mm between views
constexpr double kBorder = 10;       // mm from the paper's edge to the frame
constexpr double kTitleW = 180, kTitleH = 40;
constexpr double kTextPx = 40;       // font size the text items are drawn at, scaled to mm
constexpr int kLayer = 0, kCircle = 1, kCx = 2, kCy = 3, kR = 4, kA0 = 5, kA1 = 6, kTextH = 7, kDimIndex = 8;

struct Dir {
  const char* key;
  kernel::Vec3 toward, right;
};
const Dir kDirs[] = {
    {"front", {0, -1, 0}, {1, 0, 0}},
    {"top", {0, 0, 1}, {1, 0, 0}},
    {"right", {1, 0, 0}, {0, 1, 0}},
    {"iso", {1 / std::numbers::sqrt3, -1 / std::numbers::sqrt3, 1 / std::numbers::sqrt3},
     {1 / std::numbers::sqrt2, 1 / std::numbers::sqrt2, 0}},
};

QPen pen(double width, Qt::PenStyle style = Qt::SolidLine, QColor c = Qt::black) {
  QPen p(c, width, style, Qt::RoundCap, Qt::RoundJoin);
  p.setCosmetic(false);
  if (style == Qt::DashLine) p.setDashPattern({3.0 / width, 1.5 / width});
  return p;
}

QGraphicsSimpleTextItem* text(QGraphicsItem* parent, QGraphicsScene* scene, const QString& s, QPointF centre,
                              double height, double rotation = 0, const char* layer = "TEXT") {
  auto* t = new QGraphicsSimpleTextItem(s);
  QFont f(QStringLiteral("DejaVu Sans"));
  f.setPixelSize(static_cast<int>(kTextPx));
  t->setFont(f);
  t->setBrush(Qt::black);
  const QRectF br = t->boundingRect();
  t->setTransformOriginPoint(br.center());
  t->setScale(height / (kTextPx * 0.72));   // cap height ~ 0.72 em
  t->setRotation(rotation);
  t->setPos(centre - br.center());
  t->setData(kLayer, QString::fromLatin1(layer));
  t->setData(kTextH, height);
  if (parent) t->setParentItem(parent);
  else scene->addItem(t);
  return t;
}

QGraphicsPathItem* pathItem(QGraphicsItem* parent, QGraphicsScene* scene, const QPainterPath& p, const QPen& pn,
                            const char* layer, bool filled = false) {
  auto* it = new QGraphicsPathItem(p);
  it->setPen(pn);
  it->setBrush(filled ? QBrush(Qt::black) : QBrush(Qt::NoBrush));
  it->setData(kLayer, QString::fromLatin1(layer));
  if (parent) it->setParentItem(parent);
  else scene->addItem(it);
  return it;
}

// Puts an item made in a view's own coordinates into the view's group
// (addToGroup keeps scene positions, so it is moved there first).
void attach(QGraphicsItemGroup* g, QGraphicsItem* it) {
  it->moveBy(g->scenePos().x(), g->scenePos().y());
  g->addToGroup(it);
}

// A filled arrowhead with its tip at `tip`, pointing along `dir`.
void arrow(QPainterPath& p, QPointF tip, QPointF dir) {
  const double len = std::hypot(dir.x(), dir.y());
  if (len < 1e-12) return;
  const QPointF u = dir / len, n(-u.y(), u.x());
  const QPointF base = tip - u * 3.0;
  p.moveTo(tip);
  p.lineTo(base + n * 0.6);
  p.lineTo(base - n * 0.6);
  p.closeSubpath();
}

// Section directions: the parent view the cut is drawn on, and the section
// view's own direction (pointing at the viewer) and right.
struct SectionDir {
  const char* parent;
  kernel::Vec3 toward, right;
};
const SectionDir kSections[] = {
    {"front", {0, 0, 0}, {0, 0, 0}},   // 0: none
    {"front", {1, 0, 0}, {0, 1, 0}},   // vertical cut on Front, seen from the right
    {"front", {0, 0, 1}, {1, 0, 0}},   // horizontal cut on Front, seen from above
    {"top", {0, -1, 0}, {1, 0, 0}},    // horizontal cut on Top, seen from the front
};

const Dir* dirOf(const QString& key) {
  for (const Dir& d : kDirs)
    if (key == QLatin1String(d.key)) return &d;
  return nullptr;
}

double dot(kernel::Vec3 a, kernel::Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
kernel::Vec3 cross(kernel::Vec3 a, kernel::Vec3 b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

// The parts of a polyline inside a circle.
std::vector<std::vector<std::pair<double, double>>> clipToCircle(const std::vector<std::pair<double, double>>& pts,
                                                                  double cx, double cy, double r) {
  std::vector<std::vector<std::pair<double, double>>> out;
  std::vector<std::pair<double, double>> cur;
  auto inside = [&](double x, double y) { return std::hypot(x - cx, y - cy) <= r; };
  for (size_t i = 1; i < pts.size(); ++i) {
    const auto [ax, ay] = pts[i - 1];
    const auto [bx, by] = pts[i];
    const double dx = bx - ax, dy = by - ay;
    const double A = dx * dx + dy * dy, B = 2 * (dx * (ax - cx) + dy * (ay - cy));
    const double C = (ax - cx) * (ax - cx) + (ay - cy) * (ay - cy) - r * r;
    double t0 = 0, t1 = 1;
    if (A < 1e-24) {
      if (!inside(ax, ay)) continue;
    } else {
      const double disc = B * B - 4 * A * C;
      if (disc <= 0) {
        if (!cur.empty()) out.push_back(std::move(cur)), cur.clear();
        continue;
      }
      const double sq = std::sqrt(disc);
      t0 = std::max(0.0, (-B - sq) / (2 * A));
      t1 = std::min(1.0, (-B + sq) / (2 * A));
      if (t0 >= t1) {
        if (!cur.empty()) out.push_back(std::move(cur)), cur.clear();
        continue;
      }
    }
    const std::pair<double, double> p0{ax + dx * t0, ay + dy * t0}, p1{ax + dx * t1, ay + dy * t1};
    if (cur.empty() || t0 > 1e-12) {
      if (!cur.empty()) out.push_back(std::move(cur)), cur.clear();
      cur.push_back(p0);
    }
    cur.push_back(p1);
    if (t1 < 1 - 1e-12) out.push_back(std::move(cur)), cur.clear();
  }
  if (cur.size() >= 2) out.push_back(std::move(cur));
  std::erase_if(out, [](const auto& l) { return l.size() < 2; });
  return out;
}

// The parts of a polyline inside a square (centre, half side), clipped
// segment by segment (Liang-Barsky).
std::vector<std::vector<std::pair<double, double>>> clipToSquare(const std::vector<std::pair<double, double>>& pts,
                                                                  double cx, double cy, double h) {
  std::vector<std::vector<std::pair<double, double>>> out;
  std::vector<std::pair<double, double>> cur;
  for (size_t i = 1; i < pts.size(); ++i) {
    const auto [ax, ay] = pts[i - 1];
    const auto [bx, by] = pts[i];
    const double dx = bx - ax, dy = by - ay;
    double t0 = 0, t1 = 1;
    bool in = true;
    for (const auto& [p, q] : {std::pair{-dx, ax - (cx - h)}, std::pair{dx, (cx + h) - ax}, std::pair{-dy, ay - (cy - h)},
                               std::pair{dy, (cy + h) - ay}}) {
      if (std::abs(p) < 1e-15) {
        if (q < 0) in = false;
        continue;
      }
      const double r = q / p;
      if (p < 0) t0 = std::max(t0, r);
      else t1 = std::min(t1, r);
    }
    if (!in || t0 >= t1) {
      if (!cur.empty()) out.push_back(std::move(cur)), cur.clear();
      continue;
    }
    const std::pair<double, double> p0{ax + dx * t0, ay + dy * t0}, p1{ax + dx * t1, ay + dy * t1};
    if (cur.empty() || t0 > 1e-12) {
      if (!cur.empty()) out.push_back(std::move(cur)), cur.clear();
      cur.push_back(p0);
    }
    cur.push_back(p1);
    if (t1 < 1 - 1e-12) out.push_back(std::move(cur)), cur.clear();
  }
  if (cur.size() >= 2) out.push_back(std::move(cur));
  std::erase_if(out, [](const auto& l) { return l.size() < 2; });
  return out;
}

// 45 degree hatch lines filling closed loops (even-odd: holes stay empty),
// `gap` apart; everything in sheet mm.
std::vector<std::pair<QPointF, QPointF>> hatch(const std::vector<QPolygonF>& loops, double gap,
                                               double angle = std::numbers::pi / 4, double shift = 0) {
  std::vector<std::pair<QPointF, QPointF>> out;
  const double c = std::cos(angle), sn = std::sin(angle);
  // Turned by -angle, the hatch lines are horizontal.
  auto turn = [&](QPointF p) { return QPointF(p.x() * c + p.y() * sn, -p.x() * sn + p.y() * c); };
  auto back = [&](QPointF p) { return QPointF(p.x() * c - p.y() * sn, p.x() * sn + p.y() * c); };
  std::vector<QPolygonF> t;
  double y0 = 1e300, y1 = -1e300;
  for (const auto& l : loops) {
    QPolygonF q;
    for (const QPointF& p : l) {
      q << turn(p);
      y0 = std::min(y0, q.back().y());
      y1 = std::max(y1, q.back().y());
    }
    t.push_back(q);
  }
  for (double y = std::floor(y0 / gap) * gap + gap / 2 + shift; y < y1; y += gap) {
    std::vector<double> xs;
    for (const auto& q : t)
      for (int i = 0; i < q.size(); ++i) {
        const QPointF a = q[i], b = q[(i + 1) % q.size()];
        if ((a.y() <= y) == (b.y() <= y)) continue;
        xs.push_back(a.x() + (y - a.y()) / (b.y() - a.y()) * (b.x() - a.x()));
      }
    std::sort(xs.begin(), xs.end());
    for (size_t i = 0; i + 1 < xs.size(); i += 2) out.emplace_back(back(QPointF(xs[i], y)), back(QPointF(xs[i + 1], y)));
  }
  return out;
}

}  // namespace

DrawingWindow::DrawingWindow(std::vector<Source> bodies, const QString& title, const QString& unit, QWidget* parent)
    : QMainWindow(parent), bodies_(std::move(bodies)), unit_(unit) {
  setObjectName(QStringLiteral("drawingWindow"));
  designTitle_ = title;
  setWindowTitle(tr("%1 — Drawing — Tessera").arg(title));
  setAttribute(Qt::WA_DeleteOnClose);
  resize(1400, 900);

  scene_ = new QGraphicsScene(this);
  scene_->setBackgroundBrush(QColor(96, 100, 108));
  view_ = new QGraphicsView(scene_);
  view_->setObjectName(QStringLiteral("drawingView"));
  view_->setRenderHint(QPainter::Antialiasing);
  view_->setDragMode(QGraphicsView::RubberBandDrag);
  view_->setTransformationAnchor(QGraphicsView::AnchorUnderMouse);
  view_->viewport()->installEventFilter(this);
  // Sheet tabs under the sheet, with + to add one; right-click a tab to delete it.
  auto* centre = new QWidget;
  auto* column = new QVBoxLayout(centre);
  column->setContentsMargins(0, 0, 0, 0);
  column->setSpacing(0);
  column->addWidget(view_, 1);
  auto* tabRow = new QHBoxLayout;
  tabs_ = new QTabBar;
  tabs_->setObjectName(QStringLiteral("drawingSheets"));
  tabs_->setShape(QTabBar::RoundedSouth);
  tabs_->setContextMenuPolicy(Qt::CustomContextMenu);
  auto* plus = new QToolButton;
  plus->setObjectName(QStringLiteral("newSheet"));
  plus->setText(QStringLiteral("+"));
  plus->setToolTip(tr("New Sheet"));
  tabRow->addWidget(tabs_);
  tabRow->addWidget(plus);
  tabRow->addStretch();
  column->addLayout(tabRow);
  setCentralWidget(centre);
  connect(tabs_, &QTabBar::currentChanged, this, [this](int i) { setCurrentSheet(i); });
  connect(plus, &QToolButton::clicked, this, [this] { addSheet(); });
  connect(tabs_, &QTabBar::customContextMenuRequested, this, [this](const QPoint& at) {
    const int i = tabs_->tabAt(at);
    if (i < 0 || sheetCount() < 2) return;
    QMenu m;
    m.addAction(tr("Delete Sheet %1").arg(i + 1), this, [this, i] { removeSheet(i); });
    m.exec(tabs_->mapToGlobal(at));
  });

  // Settings, as the familiar Drawing panel: sheet, views, scale, title block.
  auto* panel = new QWidget;
  auto* form = new QFormLayout(panel);
  sheet_ = new QComboBox;
  sheet_->setObjectName(QStringLiteral("sheet"));
  sheet_->addItems({QStringLiteral("A4"), QStringLiteral("A3"), QStringLiteral("A2"), QStringLiteral("A1"),
                    QStringLiteral("Letter"), QStringLiteral("Tabloid")});
  sheet_->setCurrentIndex(1);
  form->addRow(tr("Sheet (landscape)"), sheet_);
  angle_ = new QComboBox;
  angle_->addItems({tr("Third Angle"), tr("First Angle")});
  form->addRow(tr("Projection"), angle_);
  base_ = new QComboBox;
  base_->setObjectName(QStringLiteral("baseView"));
  base_->addItems({tr("Front"), tr("Back"), tr("Left"), tr("Right"), tr("Top"), tr("Bottom")});
  base_->setToolTip(tr("The side of the model the Front view shows; the other views are projected from it."));
  form->addRow(tr("Base view"), base_);
  for (const auto& b : bodies_) originals_.push_back(b.shape);
  scaleBox_ = new QComboBox;
  scaleBox_->setObjectName(QStringLiteral("scale"));
  scaleBox_->addItems({tr("Auto"), QStringLiteral("10:1"), QStringLiteral("5:1"), QStringLiteral("2:1"),
                       QStringLiteral("1:1"), QStringLiteral("1:2"), QStringLiteral("1:5"), QStringLiteral("1:10"),
                       QStringLiteral("1:20"), QStringLiteral("1:50"), QStringLiteral("1:100")});
  form->addRow(tr("Scale"), scaleBox_);
  auto check = [&](const QString& label, bool on) {
    auto* c = new QCheckBox(label);
    c->setChecked(on);
    form->addRow(QString(), c);
    return c;
  };
  front_ = check(tr("Front view"), true);
  top_ = check(tr("Top view"), true);
  right_ = check(tr("Right view"), true);
  iso_ = check(tr("Isometric view"), true);
  hidden_ = check(tr("Hidden lines"), true);
  isoHidden_ = check(tr("Hidden lines in the isometric view"), false);
  isoHidden_->setObjectName(QStringLiteral("isoHidden"));
  tangent_ = check(tr("Tangent edges"), true);
  dims_ = check(tr("Overall dimensions"), true);
  centres_ = check(tr("Centre marks"), true);
  holeNotes_ = check(tr("Diameter notes"), false);
  holeNotes_->setObjectName(QStringLiteral("holeNotes"));
  holeNotes_->setToolTip(tr("A note for each size of round edge (holes, bosses) seen square on in the Front, Top and "
                            "Right views: \"2× ⌀6.00\" with a leader."));
  holeTable_ = check(tr("Hole table"), false);
  holeTable_->setObjectName(QStringLiteral("holeTable"));
  holeTable_->setToolTip(tr("Tags each hole seen square on in the view with the most of them (A1, A2, B1 ...: a letter "
                            "per size) and lists them above the title block: X and Y from the view's lower-left corner, "
                            "and the diameter."));
  parts_ = check(tr("Parts list and balloons"), true);
  break_ = check(tr("Break long views (Front, Top)"), false);
  break_->setObjectName(QStringLiteral("breakViews"));
  break_->setToolTip(tr("Leaves out the middle of the Front and Top views, keeping part of the length at each end; "
                        "dimensions across the break show the true length."));
  breakKeep_ = new QSpinBox;
  breakKeep_->setObjectName(QStringLiteral("breakKeep"));
  breakKeep_->setRange(5, 85);
  breakKeep_->setValue(30);
  breakKeep_->setSuffix(QStringLiteral(" %"));
  breakKeep_->setToolTip(tr("How much of the length the start (left) of the view keeps: where the break begins."));
  form->addRow(tr("Break: keep at start"), breakKeep_);
  breakKeepEnd_ = new QSpinBox;
  breakKeepEnd_->setObjectName(QStringLiteral("breakKeepEnd"));
  breakKeepEnd_->setRange(5, 85);
  breakKeepEnd_->setValue(30);
  breakKeepEnd_->setSuffix(QStringLiteral(" %"));
  breakKeepEnd_->setToolTip(tr("How much of the length the end (right) of the view keeps: where the break ends."));
  form->addRow(tr("Break: keep at end"), breakKeepEnd_);
  moreBreaks_ = new QLineEdit;
  moreBreaks_->setObjectName(QStringLiteral("moreBreaks"));
  moreBreaks_->setPlaceholderText(tr("e.g. 80-90"));
  moreBreaks_->setToolTip(tr("Further stretches of the length left out, as percentages from the left: "
                             "\"10-20, 80-90\". Each is a break of its own (drag its lines to move it)."));
  form->addRow(tr("Break: more breaks"), moreBreaks_);
  section_ = new QComboBox;
  section_->setObjectName(QStringLiteral("section"));
  section_->addItems({tr("None"), tr("Front, vertical cut (seen from the right)"),
                      tr("Front, horizontal cut (seen from above)"), tr("Top, horizontal cut (seen from the front)")});
  form->addRow(tr("Section A-A"), section_);
  sectionAt_ = new QDoubleSpinBox;
  sectionAt_->setObjectName(QStringLiteral("sectionAt"));
  sectionAt_->setRange(-1e6, 1e6);
  sectionAt_->setDecimals(3);
  sectionAt_->setSuffix(QStringLiteral(" ") + unit);
  sectionAt_->setToolTip(tr("Where the cut is, from the middle of the model."));
  form->addRow(tr("Cut at"), sectionAt_);
  sectionHalf_ = new QCheckBox(tr("Half section"));
  sectionHalf_->setObjectName(QStringLiteral("sectionHalf"));
  sectionHalf_->setToolTip(tr("Cuts away only the right half (as the section is seen): one half shows the inside, "
                              "the other the outside."));
  form->addRow(QString(), sectionHalf_);
  connect(sectionHalf_, &QCheckBox::toggled, this, [this] {
    projections_.erase(QStringLiteral("section"));
    rebuild();
  });
  detailScale_ = new QComboBox;
  detailScale_->addItems({QStringLiteral("2×"), QStringLiteral("3×"), QStringLiteral("4×"), QStringLiteral("5×"),
                          QStringLiteral("10×")});
  detailScale_->setToolTip(tr("How much larger the detail view is than its parent view."));
  form->addRow(tr("Detail B enlargement"), detailScale_);
  detailShape_ = new QComboBox;
  detailShape_->setObjectName(QStringLiteral("detailShape"));
  detailShape_->addItems({tr("Circle"), tr("Rectangle")});
  detailShape_->setToolTip(tr("The detail's boundary: a circle, or a square as wide as the circle would be."));
  form->addRow(tr("Detail B boundary"), detailShape_);
  title_ = new QLineEdit(title);
  number_ = new QLineEdit;
  author_ = new QLineEdit(qEnvironmentVariable("USER"));
  form->addRow(tr("Title"), title_);
  form->addRow(tr("Part number"), number_);
  form->addRow(tr("Drawn by"), author_);
  hint_ = new QLabel;
  hint_->setWordWrap(true);
  form->addRow(hint_);
  auto* dock = new QDockWidget(tr("Drawing"), this);
  dock->setObjectName(QStringLiteral("drawingSettings"));
  dock->setFeatures(QDockWidget::NoDockWidgetFeatures);
  dock->setWidget(panel);
  addDockWidget(Qt::LeftDockWidgetArea, dock);

  for (QComboBox* c : {sheet_, angle_, scaleBox_})
    connect(c, &QComboBox::currentIndexChanged, this, [this] { rebuild(); });
  connect(base_, &QComboBox::currentIndexChanged, this, [this] {
    applyBaseView();
    rebuild();
  });
  connect(section_, &QComboBox::currentIndexChanged, this, [this] {
    projections_.erase(QStringLiteral("section"));
    rebuild();
  });
  connect(sectionAt_, &QDoubleSpinBox::editingFinished, this, [this] {
    projections_.erase(QStringLiteral("section"));
    rebuild();
  });
  connect(detailShape_, &QComboBox::currentIndexChanged, this, [this] {
    if (detail_) detail_->square = detailShape_->currentIndex() == 1;
    rebuild();
  });
  connect(detailScale_, &QComboBox::currentIndexChanged, this, [this] {
    static const int f[] = {2, 3, 4, 5, 10};
    if (detail_) detail_->factor = f[std::clamp(detailScale_->currentIndex(), 0, 4)];
    rebuild();
  });
  for (QCheckBox* c : {front_, top_, right_, iso_, hidden_, tangent_, dims_, centres_, parts_, holeNotes_, holeTable_})
    connect(c, &QCheckBox::toggled, this, [this] { rebuild(); });
  connect(isoHidden_, &QCheckBox::toggled, this, [this] {
    projections_.erase(QStringLiteral("iso"));
    rebuild();
  });
  connect(break_, &QCheckBox::toggled, this, [this] {
    projections_.clear();
    rebuild();
  });
  for (QSpinBox* keep : {breakKeep_, breakKeepEnd_})
    connect(keep, &QSpinBox::valueChanged, this, [this] {
      if (!break_->isChecked()) return;
      projections_.clear();
      rebuild();
    });
  connect(moreBreaks_, &QLineEdit::editingFinished, this, [this] {
    if (!break_->isChecked()) return;
    projections_.clear();
    rebuild();
  });
  for (QLineEdit* e : {title_, number_, author_}) connect(e, &QLineEdit::editingFinished, this, [this] { rebuild(); });

  auto* bar = addToolBar(tr("Drawing"));
  bar->setObjectName(QStringLiteral("drawingBar"));
  auto* tools = new QActionGroup(this);
  QAction* sel = bar->addAction(tr("Select"));
  QAction* dim = bar->addAction(tr("Dimension (D)"));
  QAction* angleTool = bar->addAction(tr("Angle"));
  angleTool->setToolTip(tr("Angle dimension: click the corner, a point on each arm, then where the arc goes."));
  QAction* noteTool = bar->addAction(tr("Note"));
  noteTool->setToolTip(tr("Click where a note goes, then type it."));
  QAction* auxTool = bar->addAction(tr("Auxiliary View"));
  auxTool->setToolTip(tr("Click two points along a slanted edge of a front, top or right view: a view square to it."));
  QAction* det = bar->addAction(tr("Detail View"));
  det->setToolTip(tr("Click the middle of the detail on a view, then how far it reaches."));
  QAction* cutTool = bar->addAction(tr("Section Line"));
  cutTool->setToolTip(tr("Click on the section's parent view where the cutting line goes."));
  connect(cutTool, &QAction::triggered, this, [this] { setTool(Tool::SectionLine); });
  for (QAction* a : {sel, dim, angleTool, noteTool, auxTool, det, cutTool}) {
    a->setCheckable(true);
    tools->addAction(a);
  }
  sel->setChecked(true);
  dim->setShortcut(QKeySequence(Qt::Key_D));
  connect(sel, &QAction::triggered, this, [this] { setTool(Tool::Select); });
  connect(dim, &QAction::triggered, this, [this] { setTool(Tool::Dimension); });
  connect(det, &QAction::triggered, this, [this] { setTool(Tool::Detail); });
  connect(auxTool, &QAction::triggered, this, [this] { setTool(Tool::Auxiliary); });
  connect(angleTool, &QAction::triggered, this, [this] { setTool(Tool::Angle); });
  connect(noteTool, &QAction::triggered, this, [this] { setTool(Tool::Note); });
  bar->addAction(tr("Remove Auxiliary"), this, [this] {
    auxes_.clear();
    std::erase_if(userDims_, [](const UserDim& d) { return d.view.startsWith(QLatin1String("aux")); });
    projections_.erase(QStringLiteral("aux"));
    projections_.erase(QStringLiteral("aux2"));
    rebuild();
  });
  bar->addAction(tr("Remove Detail"), this, [this] {
    detail_.reset();
    std::erase_if(userDims_, [](const UserDim& d) { return d.view == QLatin1String("detail"); });
    rebuild();
  });
  bar->addSeparator();
  bar->addAction(tr("Fit (F6)"), QKeySequence(Qt::Key_F6), this,
                 [this] { view_->fitInView(QRectF(QPointF(), sheetSize()), Qt::KeepAspectRatio); });
  bar->addAction(tr("Clear Dimensions"), this, [this] {
    userDims_.clear();
    rebuild();
  });
  bar->addAction(tr("Clear Notes"), this, [this] {
    notes_.clear();
    rebuild();
  });
  bar->addSeparator();
  bar->addAction(tr("Export PDF…"), this, [this] {
    const QString f = QFileDialog::getSaveFileName(this, tr("Export PDF"), title_->text() + QStringLiteral(".pdf"),
                                                   tr("PDF (*.pdf)"));
    if (!f.isEmpty() && !exportPdf(f)) QMessageBox::warning(this, tr("Export PDF"), tr("Could not write %1").arg(f));
  });
  bar->addAction(tr("Export DXF…"), this, [this] {
    const QString f = QFileDialog::getSaveFileName(this, tr("Export DXF"), title_->text() + QStringLiteral(".dxf"),
                                                   tr("DXF (*.dxf)"));
    if (!f.isEmpty() && !exportDxf(f)) QMessageBox::warning(this, tr("Export DXF"), tr("Could not write %1").arg(f));
  });

  setTool(Tool::Select);
  rebuild();
  refreshTabs();
  view_->fitInView(QRectF(QPointF(), sheetSize()), Qt::KeepAspectRatio);
}

void DrawingWindow::setDrawingName(const QString& name) {
  name_ = name;
  setWindowTitle(tr("%1 — %2 — Tessera").arg(designTitle_, name));
}

void DrawingWindow::setBreak(bool on) { break_->setChecked(on); }

double DrawingWindow::viewWidth(const QString& key) const {
  for (const auto& v : views_)
    if (v.key == key) return v.box.width();
  return 0;
}

int DrawingWindow::breakKeep() const { return breakKeep_->value(); }
int DrawingWindow::breakKeepEnd() const { return breakKeepEnd_->value(); }

std::vector<DrawingWindow::Range> DrawingWindow::breakRanges() const {
  std::vector<Range> out;
  double keep = breakKeep_ ? breakKeep_->value() / 100.0 : 0.3, keepEnd = breakKeepEnd_ ? breakKeepEnd_->value() / 100.0 : 0.3;
  if (keep + keepEnd > 0.9) {   // something left out: shares cut back alike
    const double k = 0.9 / (keep + keepEnd);
    keep *= k;
    keepEnd *= k;
  }
  out.push_back({keep, 1 - keepEnd, -1});
  if (moreBreaks_) {
    const QStringList parts = moreBreaks_->text().split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (int i = 0; i < parts.size(); ++i) {
      const QStringList ab = parts[i].split(QLatin1Char('-'), Qt::SkipEmptyParts);
      bool ok1 = false, ok2 = false;
      if (ab.size() != 2) continue;
      double from = ab[0].trimmed().toDouble(&ok1) / 100, to = ab[1].trimmed().toDouble(&ok2) / 100;
      if (!ok1 || !ok2) continue;
      if (from > to) std::swap(from, to);
      from = std::clamp(from, 0.02, 0.98);
      to = std::clamp(to, 0.02, 0.98);
      if (to - from < 0.01) continue;
      out.push_back({from, to, i});
    }
  }
  std::sort(out.begin(), out.end(), [](const Range& x, const Range& y) { return x.from < y.from; });
  // Overlapping stretches: the later one starts where the earlier ends (kept apart by a sliver).
  std::vector<Range> clean;
  for (const Range& r : out) {
    Range c = r;
    if (!clean.empty() && c.from < clean.back().to + 0.02) c.from = clean.back().to + 0.02;
    if (c.to - c.from >= 0.01) clean.push_back(c);
  }
  return clean;
}

void DrawingWindow::setMoreBreaks(const QString& ranges) {
  moreBreaks_->setText(ranges);
  if (!break_->isChecked()) return;
  projections_.clear();
  rebuild();
}

QString DrawingWindow::moreBreaks() const { return moreBreaks_->text(); }

int DrawingWindow::breakCount(const QString& key) const {
  for (const auto& v : views_)
    if (v.key == key) return static_cast<int>(v.breaks.size());
  return 0;
}

bool DrawingWindow::dragBreak(const QString& key, int side, double dx, int which) {
  for (const auto& v : views_) {
    if (v.key != key || v.breaks.empty() || v.breakLen < 1e-9) continue;
    const int share = static_cast<int>(std::lround(100.0 * dx / v.breakLen));
    if (which < 0) {
      if (side < 0) setBreakKeep(std::clamp(breakKeep_->value() + share, 5, 85), breakKeepEnd_->value());
      else setBreakKeep(breakKeep_->value(), std::clamp(breakKeepEnd_->value() - share, 5, 85));
      return true;
    }
    // A "More breaks" range: that end moved by its share of the length.
    QStringList parts = moreBreaks_->text().split(QLatin1Char(','), Qt::SkipEmptyParts);
    if (which >= parts.size()) return false;
    const QStringList ab = parts[which].split(QLatin1Char('-'), Qt::SkipEmptyParts);
    if (ab.size() != 2) return false;
    double from = ab[0].trimmed().toDouble(), to = ab[1].trimmed().toDouble();
    if (from > to) std::swap(from, to);
    if (side < 0) from = std::clamp(from + share, 2.0, to - 1);
    else to = std::clamp(to + share, from + 1, 98.0);
    parts[which] = QStringLiteral("%1-%2").arg(from).arg(to);
    setMoreBreaks(parts.join(QStringLiteral(", ")));
    return true;
  }
  return false;
}

void DrawingWindow::setBreakKeep(int start, int end) {
  {
    const QSignalBlocker quiet(breakKeep_), quietEnd(breakKeepEnd_);
    breakKeep_->setValue(start);
    breakKeepEnd_->setValue(end);
  }
  projections_.clear();
  rebuild();
}

void DrawingWindow::setBaseView(int index) { base_->setCurrentIndex(std::clamp(index, 0, base_->count() - 1)); }

// The bodies turned so the chosen side faces the viewer of the Front view
// (toward -Y, right +X, up +Z).
void DrawingWindow::applyBaseView() {
  struct Side {
    gp_Dir toward, right;
  };
  static const Side sides[] = {{gp_Dir(0, -1, 0), gp_Dir(1, 0, 0)},  {gp_Dir(0, 1, 0), gp_Dir(-1, 0, 0)},
                               {gp_Dir(-1, 0, 0), gp_Dir(0, -1, 0)}, {gp_Dir(1, 0, 0), gp_Dir(0, 1, 0)},
                               {gp_Dir(0, 0, 1), gp_Dir(1, 0, 0)},   {gp_Dir(0, 0, -1), gp_Dir(1, 0, 0)}};
  const Side& s = sides[std::clamp(base_->currentIndex(), 0, 5)];
  const gp_Dir up = s.toward.Crossed(s.right);
  gp_Trsf turn;
  turn.SetDisplacement(gp_Ax3(gp::Origin(), up, s.right), gp_Ax3(gp::Origin(), gp::DZ(), gp::DX()));
  for (size_t i = 0; i < bodies_.size() && i < originals_.size(); ++i)
    bodies_[i].shape = base_->currentIndex() == 0 ? originals_[i] : BRepBuilderAPI_Transform(originals_[i], turn, true).Shape();
  projections_.clear();
}

QSizeF DrawingWindow::sheetSize() const {
  switch (sheet_ ? sheet_->currentIndex() : 1) {
    case 0: return {297, 210};
    case 2: return {594, 420};
    case 3: return {841, 594};
    case 4: return {279.4, 215.9};
    case 5: return {431.8, 279.4};
    default: return {420, 297};
  }
}

const kernel::Projection2D& DrawingWindow::projection(const QString& key) {
  auto it = projections_.find(key);
  if (it != projections_.end()) return it->second;
  std::vector<TopoDS_Shape> shapes;
  for (const auto& b : bodies_) shapes.push_back(b.shape);
  kernel::Projection2D p;
  if (key == QLatin1String("section")) {
    const SectionDir& sd = kSections[std::clamp(section_->currentIndex(), 0, 3)];
    kernel::Vec3 lo{1e300, 1e300, 1e300}, hi{-1e300, -1e300, -1e300};
    for (const auto& s : shapes) {
      const auto b = kernel::boundingBox(s);
      lo = {std::min(lo.x, b.min.x), std::min(lo.y, b.min.y), std::min(lo.z, b.min.z)};
      hi = {std::max(hi.x, b.max.x), std::max(hi.y, b.max.y), std::max(hi.z, b.max.z)};
    }
    const double off = sectionAt_->value() * unitCm();
    const kernel::Vec3 at{(lo.x + hi.x) / 2 + sd.toward.x * off, (lo.y + hi.y) / 2 + sd.toward.y * off,
                          (lo.z + hi.z) / 2 + sd.toward.z * off};
    try {
      p = kernel::sectionView(shapes, sd.toward, sd.right, at, true, 0.005, sectionHalf_ && sectionHalf_->isChecked());
    } catch (const kernel::KernelError& e) {
      statusBar()->showMessage(QString::fromUtf8(e.what()), 6000);
    }
    sectionPoint_ = at;
    return projections_.emplace(key, std::move(p)).first->second;
  }
  if (const Aux* aux = auxOf(key)) {
    // Square to the picked line, in the parent view's plane: the view looks
    // along the line's normal there, the line running left to right.
    if (const Dir* pd = dirOf(aux->parent)) {
      const kernel::Vec3 up = cross(pd->toward, pd->right);
      const double ex = aux->b.x() - aux->a.x(), ey = aux->b.y() - aux->a.y(), len = std::hypot(ex, ey);
      if (len > 1e-9) {
        const double ux = ex / len, uy = ey / len;
        const kernel::Vec3 along{pd->right.x * ux + up.x * uy, pd->right.y * ux + up.y * uy, pd->right.z * ux + up.z * uy};
        const kernel::Vec3 normal{-pd->right.x * uy + up.x * ux, -pd->right.y * uy + up.y * ux,
                                  -pd->right.z * uy + up.z * ux};
        try {
          p = kernel::projectView(shapes, normal, along, true);
        } catch (const kernel::KernelError& e) {
          statusBar()->showMessage(QString::fromUtf8(e.what()), 6000);
        }
      }
    }
    return projections_.emplace(key, std::move(p)).first->second;
  }
  for (const Dir& d : kDirs)
    if (key == QLatin1String(d.key)) {
      try {
        p = kernel::projectView(shapes, d.toward, d.right, key != QLatin1String("iso") || isoHidden_->isChecked());
      } catch (const kernel::KernelError& e) {
        statusBar()->showMessage(QString::fromUtf8(e.what()), 6000);
      }
    }
  breaks_.erase(key);
  if (break_ && break_->isChecked() && (key == QLatin1String("front") || key == QLatin1String("top"))) {
    // Left out: each stretch of the length the breaks name; what follows
    // each moves up to a small gap.
    const double len = p.box[2] - p.box[0];
    breakLength_ = len;
    if (len > 1e-9) {
      struct Cut {
        double a, b, shiftAfter;   // the stretch left out, and the shift of all after it
        int source;
      };
      std::vector<Cut> cuts;
      double shift = 0;
      const double gap = 0.04 * len;
      for (const Range& r : breakRanges()) {
        const double a = p.box[0] + r.from * len, b = p.box[0] + r.to * len;
        if (b - a <= gap) continue;
        shift += (b - a) - gap;
        cuts.push_back({a, b, shift, r.source});
      }
      // The kept stretch x is in (0: before the first cut), or -1 inside a cut.
      auto region = [&](double x) {
        int r = 0;
        for (const Cut& c : cuts) {
          if (x > c.a + 1e-12 && x < c.b - 1e-12) return -1;
          if (x >= c.b - 1e-12) ++r;
        }
        return r;
      };
      auto shiftOf = [&](int r) { return r == 0 ? 0.0 : cuts[r - 1].shiftAfter; };
      auto cut = [&](std::vector<kernel::Polyline2D>& lines) {
        std::vector<kernel::Polyline2D> out;
        for (const auto& l : lines) {
          // Wholly in one kept stretch: moved as it is.
          int whole = l.points.empty() ? -1 : region(l.points.front().first);
          for (const auto& [x, y] : l.points)
            if (region(x) != whole) whole = -2;
          if (whole >= 0) {
            kernel::Polyline2D m = l;
            const double sh = shiftOf(whole);
            for (auto& [x, y] : m.points) x -= sh;
            m.cx -= sh;
            out.push_back(m);
            continue;
          }
          // Otherwise piece by piece, split at every cut edge it crosses.
          kernel::Polyline2D cur;
          int curRegion = -1;
          auto flush = [&] {
            if (cur.points.size() >= 2) out.push_back(cur);
            cur = kernel::Polyline2D();
            curRegion = -1;
          };
          for (size_t i = 1; i < l.points.size(); ++i) {
            const auto [px, py] = l.points[i - 1];
            const auto [x, y] = l.points[i];
            std::vector<double> ts{0.0, 1.0};
            for (const Cut& c : cuts)
              for (const double e : {c.a, c.b})
                if ((px - e) * (x - e) < 0) ts.push_back((e - px) / (x - px));
            std::sort(ts.begin(), ts.end());
            for (size_t k = 1; k < ts.size(); ++k) {
              const double t0 = ts[k - 1], t1 = ts[k];
              if (t1 - t0 < 1e-12) continue;
              const double mx = px + (x - px) * (t0 + t1) / 2;
              const int r = region(mx);
              if (r < 0) {
                flush();
                continue;
              }
              const double sh = shiftOf(r);
              const std::pair<double, double> s0{px + (x - px) * t0 - sh, py + (y - py) * t0},
                  s1{px + (x - px) * t1 - sh, py + (y - py) * t1};
              if (r != curRegion) {
                flush();
                curRegion = r;
                cur.points.push_back(s0);
              }
              cur.points.push_back(s1);
            }
          }
          flush();
        }
        lines = std::move(out);
      };
      cut(p.visible);
      cut(p.tangent);
      cut(p.hidden);
      p.box[2] -= shift;
      std::vector<Break> list;
      double before = 0;
      for (const Cut& c : cuts) {
        list.push_back(Break{c.a - before + gap / 2, (c.b - c.a) - gap, c.source});
        before = c.shiftAfter;
      }
      if (!list.empty()) breaks_[key] = list;
    }
  }
  return projections_.emplace(key, std::move(p)).first->second;
}

void DrawingWindow::setTool(Tool t) {
  tool_ = t;
  picks_.clear();
  pendingCircle_.reset();
  detailCentre_.reset();
  auxFirst_.reset();
  view_->setDragMode(t == Tool::Select ? QGraphicsView::RubberBandDrag : QGraphicsView::NoDrag);
  view_->viewport()->setCursor(t == Tool::Select ? Qt::ArrowCursor : Qt::CrossCursor);
  hint_->setText(t == Tool::Select ? tr("Drag views to move them. Wheel zooms, middle drag pans. D: dimension.")
                 : t == Tool::Note ? tr("Note: click where it goes on the sheet, then type the text.")
                 : t == Tool::Angle
                     ? tr("Angle: click the corner, then a point on each arm (ends, corners), then where the arc goes.")
                 : t == Tool::Detail
                     ? tr("Click the middle of the detail on a front, top or right view, then how far it reaches.")
                 : t == Tool::Auxiliary
                     ? tr("Auxiliary view: click two points (ends, corners) along a slanted edge of a front, top or "
                          "right view.")
                 : t == Tool::SectionLine
                     ? tr("Section Line: click on the section's parent view where the cut goes (a corner or end "
                          "nearby is snapped to).")
                     : tr("Click two points of a view (corners, ends, circle centres), then where the dimension goes; "
                          "hold Shift for an aligned one. Click a circle for its diameter. Esc stops."));
}

double DrawingWindow::unitCm() const {
  if (unit_ == QLatin1String("mm")) return 0.1;
  if (unit_ == QLatin1String("m")) return 100;
  if (unit_ == QLatin1String("in")) return 2.54;
  return 1;
}

double DrawingWindow::sectionOffset() const { return sectionAt_->value() * unitCm(); }

bool DrawingWindow::placeSectionLine(QPointF at) {
  const int kind = section_->currentIndex();
  if (kind <= 0) return false;
  const SectionDir& sd = kSections[kind];
  const Dir* d = dirOf(QString::fromLatin1(sd.parent));
  if (!d) return false;
  for (const auto& v : views_) {
    if (v.key != QLatin1String(sd.parent)) continue;
    // The view-plane point, then how far along the cut's normal it is from the middle.
    const double u = at.x() / v.k + v.cx, w = -at.y() / v.k + v.cy;
    const gp_Vec R(d->right.x, d->right.y, d->right.z), Tv(d->toward.x, d->toward.y, d->toward.z);
    const gp_Vec U = Tv.Crossed(R);
    const gp_Vec T(sd.toward.x, sd.toward.y, sd.toward.z);
    kernel::Vec3 lo{1e300, 1e300, 1e300}, hi{-1e300, -1e300, -1e300};
    for (const auto& b : bodies_) {
      const auto bb = kernel::boundingBox(b.shape);
      lo = {std::min(lo.x, bb.min.x), std::min(lo.y, bb.min.y), std::min(lo.z, bb.min.z)};
      hi = {std::max(hi.x, bb.max.x), std::max(hi.y, bb.max.y), std::max(hi.z, bb.max.z)};
    }
    const gp_Vec mid((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, (lo.z + hi.z) / 2);
    const double off = u * R.Dot(T) + w * U.Dot(T) - mid.Dot(T);
    setSection(kind, off);
    return true;
  }
  return false;
}

void DrawingWindow::setSection(int kind, double offset) {
  QSignalBlocker b1(section_), b2(sectionAt_);
  section_->setCurrentIndex(std::clamp(kind, 0, 3));
  sectionAt_->setValue(offset / unitCm());
  projections_.erase(QStringLiteral("section"));
  rebuild();
}

void DrawingWindow::setHalfSection(bool on) { sectionHalf_->setChecked(on); }

bool DrawingWindow::addAuxiliary(const QString& view, QPointF a, QPointF b) {
  for (const auto& v : views_)
    if (v.key == view && dirOf(view) && view != QLatin1String("iso")) {
      if (std::hypot(b.x() - a.x(), b.y() - a.y()) < 1e-6) return false;
      // A third one takes the place of the oldest.
      const Aux made{view, QPointF(a.x() / v.k + v.cx, -a.y() / v.k + v.cy), QPointF(b.x() / v.k + v.cx, -b.y() / v.k + v.cy)};
      if (auxes_.size() >= 2) {
        auxes_.erase(auxes_.begin());
        std::erase_if(userDims_, [](const UserDim& d) { return d.view == QLatin1String("aux"); });
        for (auto& d : userDims_)
          if (d.view == QLatin1String("aux2")) d.view = QStringLiteral("aux");
      }
      auxes_.push_back(made);
      projections_.erase(QStringLiteral("aux"));
      projections_.erase(QStringLiteral("aux2"));
      rebuild();
      return true;
    }
  return false;
}

void DrawingWindow::setDetailRectangular(bool on) { detailShape_->setCurrentIndex(on ? 1 : 0); }
bool DrawingWindow::detailRectangular() const { return detail_ && detail_->square; }

bool DrawingWindow::addDetail(const QString& view, QPointF centre, QPointF edge, int factor) {
  for (const auto& v : views_)
    if (v.key == view && dirOf(view) && view != QLatin1String("iso")) {
      const double r = std::hypot(edge.x() - centre.x(), edge.y() - centre.y()) / v.k;
      if (r < 1e-9) return false;
      detail_ = Detail{view, QPointF(centre.x() / v.k + v.cx, -centre.y() / v.k + v.cy), r, factor,
                       detailShape_ && detailShape_->currentIndex() == 1};
      std::erase_if(userDims_, [](const UserDim& d) { return d.view == QLatin1String("detail"); });
      rebuild();
      return true;
    }
  return false;
}

// The components, identical ones together (a row of the parts list each):
// the same number of bodies with the same materials, volumes, areas and
// principal moments of inertia, wherever they stand and however turned.
std::vector<std::vector<QString>> DrawingWindow::partGroups() const {
  std::vector<QString> comps;
  for (const auto& b : bodies_)
    if (!b.component.isEmpty() && std::find(comps.begin(), comps.end(), b.component) == comps.end())
      comps.push_back(b.component);
  struct Mark {
    QString material;
    double v[5];   // volume, area, three principal moments
  };
  auto marksOf = [&](const QString& comp) {
    std::vector<Mark> out;
    for (const auto& b : bodies_) {
      if (b.component != comp) continue;
      Mark m{b.material, {0, 0, 0, 0, 0}};
      try {
        GProp_GProps vol, area;
        BRepGProp::VolumeProperties(b.shape, vol);
        BRepGProp::SurfaceProperties(b.shape, area);
        m.v[0] = vol.Mass();
        m.v[1] = area.Mass();
        // A surface body has no volume: its moments as a skin.
        (std::abs(vol.Mass()) > 1e-12 ? vol : area).PrincipalProperties().Moments(m.v[2], m.v[3], m.v[4]);
        std::sort(m.v + 2, m.v + 5);
      } catch (const Standard_Failure&) {
      }
      out.push_back(m);
    }
    std::sort(out.begin(), out.end(), [](const Mark& a, const Mark& b) {
      return a.v[0] != b.v[0] ? a.v[0] < b.v[0] : a.v[1] < b.v[1];
    });
    return out;
  };
  auto same = [](const std::vector<Mark>& a, const std::vector<Mark>& b) {
    if (a.size() != b.size() || a.empty()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
      if (a[i].material != b[i].material) return false;
      for (int k = 0; k < 5; ++k)
        if (std::abs(a[i].v[k] - b[i].v[k]) > 1e-6 * std::max({std::abs(a[i].v[k]), std::abs(b[i].v[k]), 1e-9})) return false;
    }
    return true;
  };
  std::vector<std::vector<QString>> groups;
  std::vector<std::vector<Mark>> marks;
  for (const QString& c : comps) {
    const auto m = marksOf(c);
    size_t g = 0;
    while (g < groups.size() && !same(marks[g], m)) ++g;
    if (g == groups.size()) {
      groups.emplace_back();
      marks.push_back(m);
    }
    groups[g].push_back(c);
  }
  return groups;
}

// Parts list (one row per part: item, name, quantity, material) above
// the title block, and a numbered balloon on each component in the front
// view (or the first view shown), with a leader to its middle.
void DrawingWindow::drawPartsList() {
  partRows_ = 0;
  if (!parts_->isChecked()) return;
  // A row per part: identical components share one, named after the first.
  const auto groups = partGroups();
  std::vector<QString> comps;
  for (const auto& g : groups) comps.push_back(g.front());
  if (comps.empty()) return;
  const QSizeF s = sheetSize();
  const double rowH = 6, w0 = 12, w1 = 90, w2 = 20, w3 = kTitleW - w0 - w1 - w2;
  const double x0 = s.width() - kBorder - kTitleW;
  const double bottom = s.height() - kBorder - kTitleH;
  const double top = bottom - rowH * (comps.size() + 1);
  QPainterPath grid;
  grid.addRect(QRectF(x0, top, kTitleW, bottom - top));
  for (size_t r = 1; r <= comps.size(); ++r) {
    grid.moveTo(x0, top + rowH * r);
    grid.lineTo(x0 + kTitleW, top + rowH * r);
  }
  for (double x : {x0 + w0, x0 + w0 + w1, x0 + w0 + w1 + w2}) {
    grid.moveTo(x, top);
    grid.lineTo(x, bottom);
  }
  pathItem(nullptr, scene_, grid, pen(0.35), "FRAME");
  auto cell = [&](double cx, int row, const QString& t, double h = 2.8) {
    text(nullptr, scene_, t, QPointF(cx, top + rowH * row + rowH / 2), h);
  };
  cell(x0 + w0 / 2, 0, tr("ITEM"), 2.2);
  cell(x0 + w0 + w1 / 2, 0, tr("PART"), 2.2);
  cell(x0 + w0 + w1 + w2 / 2, 0, tr("QTY"), 2.2);
  cell(x0 + w0 + w1 + w2 + w3 / 2, 0, tr("MATERIAL"), 2.2);
  for (size_t i = 0; i < comps.size(); ++i) {
    QString material;
    for (const auto& b : bodies_)
      if (b.component == comps[i] && !b.material.isEmpty()) material = b.material;
    cell(x0 + w0 / 2, static_cast<int>(i) + 1, QString::number(i + 1));
    cell(x0 + w0 + w1 / 2, static_cast<int>(i) + 1, comps[i]);
    cell(x0 + w0 + w1 + w2 / 2, static_cast<int>(i) + 1, QString::number(groups[i].size()));
    cell(x0 + w0 + w1 + w2 + w3 / 2, static_cast<int>(i) + 1, material.isEmpty() ? QStringLiteral("-") : material);
  }
  partRows_ = static_cast<int>(comps.size());
  // Balloons in the front view, or else the first standard view shown.
  const ViewInfo* view = nullptr;
  for (const auto& v : views_)
    if (v.key == QLatin1String("front")) view = &v;
  for (const auto& v : views_)
    if (!view && dirOf(v.key) && v.key != QLatin1String("iso")) view = &v;
  if (!view) return;
  const Dir* d = dirOf(view->key);
  const kernel::Vec3 up = cross(d->toward, d->right);
  // Where each part's leader ends (its middle in the view).
  std::vector<std::pair<size_t, QPointF>> targets;
  for (size_t i = 0; i < comps.size(); ++i) {
    Bnd_Box box;
    for (const auto& b : bodies_)
      if (b.component == comps[i]) BRepBndLib::Add(b.shape, box);
    if (box.IsVoid()) continue;
    double a0, b0, c0, a1, b1, c1;
    box.Get(a0, b0, c0, a1, b1, c1);
    const kernel::Vec3 mid{(a0 + a1) / 2, (b0 + b1) / 2, (c0 + c1) / 2};
    targets.emplace_back(i, QPointF((dot(mid, d->right) - view->cx) * view->k, -(dot(mid, up) - view->cy) * view->k));
  }
  // Balloons stand in a column left of the view (the overall sizes are below
  // and to the right), in the order of their targets' height so the leaders
  // do not cross.
  std::stable_sort(targets.begin(), targets.end(), [](const auto& a, const auto& b) { return a.second.y() < b.second.y(); });
  for (size_t slot = 0; slot < targets.size(); ++slot) {
    const auto& [i, at] = targets[slot];
    const QPointF ball(view->box.left() - 14, view->box.top() + (view->box.height() * (slot + 0.5)) / targets.size());
    QPainterPath leader, dot;
    const QPointF dir = (at - ball) / std::max(1e-9, std::hypot(at.x() - ball.x(), at.y() - ball.y()));
    leader.moveTo(ball + dir * 4);
    leader.lineTo(at);
    dot.addEllipse(at, 0.6, 0.6);
    QPainterPath ring;
    ring.addEllipse(ball, 4, 4);
    attach(view->group, pathItem(nullptr, scene_, leader, pen(0.25), "DIM"));
    attach(view->group, pathItem(nullptr, scene_, dot, pen(0.1), "DIM", true));
    attach(view->group, pathItem(nullptr, scene_, ring, pen(0.35), "DIM"));
    attach(view->group, text(nullptr, scene_, QString::number(i + 1), ball, 3.5, 0, "DIMTEXT"));
  }
}

void DrawingWindow::editDimensionSuffix(int index) {
  if (index < 0 || index >= static_cast<int>(userDims_.size())) return;
  bool ok = false;
  const QString t = QInputDialog::getText(this, tr("Dimension"), tr("Tolerance or text after the value (e.g. ±0.1, H7):"),
                                          QLineEdit::Normal, userDims_[index].suffix.trimmed(), &ok);
  if (!ok) return;
  setDimensionSuffix(index, t);
}

void DrawingWindow::setDimensionSuffix(int index, const QString& suffix) {
  if (index < 0 || index >= static_cast<int>(userDims_.size())) return;
  userDims_[index].suffix = suffix.trimmed().isEmpty() ? QString() : QStringLiteral(" ") + suffix.trimmed();
  rebuild();
}

QStringList DrawingWindow::dimensionTexts() const {
  QStringList out;
  for (QGraphicsItem* it : scene_->items(Qt::AscendingOrder))
    if (it->data(kLayer).toString() == QLatin1String("DIMTEXT"))
      if (auto* t = dynamic_cast<QGraphicsSimpleTextItem*>(it)) out << t->text();
  return out;
}

void DrawingWindow::addNote(QPointF at, const QString& text) {
  notes_.push_back({at, text});
  rebuild();
}

QString DrawingWindow::hatchFamily(const QString& material) {
  const QString m = material.toLower();
  auto any = [&](std::initializer_list<const char*> words) {
    for (const char* w : words)
      if (m.contains(QLatin1String(w))) return true;
    return false;
  };
  if (m.isEmpty()) return {};
  if (any({"steel", "iron"})) return QStringLiteral("steel");
  if (any({"brass", "bronze", "copper"})) return QStringLiteral("brass");
  if (any({"plastic", "abs", "nylon", "pla", "petg", "polycarbonate", "acrylic", "rubber", "delrin", "acetal", "pom",
           "polyprop", "polyeth", "pvc", "ptfe", "peek"}))
    return QStringLiteral("plastic");
  return {};
}

void DrawingWindow::setHoleNotes(bool on) { holeNotes_->setChecked(on); }

void DrawingWindow::setHoleTable(bool on) { holeTable_->setChecked(on); }

void DrawingWindow::drawHoleTable() {
  holeRows_.clear();
  if (!holeTable_->isChecked()) return;
  // The holes of a view, from the model: inside (concave) cylinder faces whose
  // axis is the view's direction, one per centre (the smallest there: a
  // counterbore's hole, not its bore).
  auto holesOf = [this](const ViewInfo& v) {
    std::vector<ViewInfo::Circle> out;
    const Dir* d = dirOf(v.key);
    if (!d) return out;
    const kernel::Vec3 up = cross(d->toward, d->right);
    const gp_Dir toward(d->toward.x, d->toward.y, d->toward.z);
    for (const auto& b : bodies_)
      for (TopExp_Explorer x(b.shape, TopAbs_FACE); x.More(); x.Next()) {
        const TopoDS_Face f = TopoDS::Face(x.Current());
        BRepAdaptor_Surface su(f);
        if (su.GetType() != GeomAbs_Cylinder) continue;
        const gp_Cylinder cy = su.Cylinder();
        if (std::abs(cy.Axis().Direction().Dot(toward)) < 0.9999) continue;
        // Concave: the face's normal at a point points back to the axis.
        const double u = (su.FirstUParameter() + su.LastUParameter()) / 2, w = (su.FirstVParameter() + su.LastVParameter()) / 2;
        gp_Pnt p;
        gp_Vec du, dv;
        su.D1(u, w, p, du, dv);
        gp_Vec n = du.Crossed(dv);
        if (f.Orientation() == TopAbs_REVERSED) n.Reverse();
        const gp_Pnt o = cy.Location();
        gp_Vec radial(o, p);
        radial -= gp_Vec(cy.Axis().Direction()) * radial.Dot(gp_Vec(cy.Axis().Direction()));
        if (n.Dot(radial) >= 0) continue;   // an outside face: a boss or the part's own round
        const kernel::Vec3 c{o.X(), o.Y(), o.Z()};
        const QPointF at((dot(c, d->right) - v.cx) * v.k, -(dot(c, up) - v.cy) * v.k);
        const double r = cy.Radius() * v.k;
        auto it = std::find_if(out.begin(), out.end(), [&](const auto& h) { return std::hypot(h.c.x() - at.x(), h.c.y() - at.y()) < 1e-6; });
        if (it == out.end()) out.push_back({at, r, true});
        else if (r < it->r) it->r = r;
      }
    return out;
  };
  const ViewInfo* view = nullptr;
  std::vector<ViewInfo::Circle> holes;
  for (const auto& v : views_) {
    if (v.key != QLatin1String("front") && v.key != QLatin1String("top") && v.key != QLatin1String("right")) continue;
    if (!v.breaks.empty()) continue;   // positions across a break would not be true
    auto h = holesOf(v);
    if (h.size() > holes.size()) view = &v, holes = std::move(h);
  }
  if (!view || holes.empty()) return;
  // Sizes largest first get the letters; within a size, left to right, then bottom to top.
  std::vector<double> sizes;
  for (const auto& h : holes)
    if (std::none_of(sizes.begin(), sizes.end(), [&](double d) { return std::abs(d - 2 * h.r) < 1e-3; })) sizes.push_back(2 * h.r);
  std::sort(sizes.begin(), sizes.end(), std::greater<>());
  struct Row { QString tag; QPointF c; double dia; };
  std::vector<Row> rows;
  for (size_t si = 0; si < sizes.size() && si < 26; ++si) {
    std::vector<QPointF> cs;
    for (const auto& h : holes)
      if (std::abs(2 * h.r - sizes[si]) < 1e-3) cs.push_back(h.c);
    std::sort(cs.begin(), cs.end(), [](QPointF a, QPointF b) {
      return std::abs(a.x() - b.x()) > 1e-6 ? a.x() < b.x() : a.y() > b.y();
    });
    for (size_t i = 0; i < cs.size(); ++i)
      rows.push_back({QString(QChar(u'A' + static_cast<int>(si))) + QString::number(i + 1), cs[i], sizes[si]});
  }
  // Tags beside the holes, up and right of each.
  for (const auto& r : rows)
    attach(view->group, text(nullptr, scene_, r.tag, r.c + QPointF(r.dia / 2 + 2.5, -r.dia / 2 - 1.5), 2.5, 0, "HOLETAG"));
  // The datum: a small cross at the view's lower-left corner, marked 0,0.
  {
    const QPointF o = view->box.bottomLeft();
    QPainterPath m;
    m.moveTo(o - QPointF(3, 0));
    m.lineTo(o + QPointF(3, 0));
    m.moveTo(o - QPointF(0, -3));
    m.lineTo(o + QPointF(0, -3));
    attach(view->group, pathItem(nullptr, scene_, m, pen(0.25), "DIM"));
    attach(view->group, text(nullptr, scene_, QStringLiteral("0,0"), o + QPointF(-4, 3.5), 2.2, 0, "HOLETAG"));
  }
  // The table, above the title block (and the parts list, if there is one).
  const QSizeF s = sheetSize();
  const double rowH = 5.5, w0 = 16, w1 = 34, w2 = 34, w3 = kTitleW - w0 - w1 - w2;
  const double x0 = s.width() - kBorder - kTitleW;
  const double bottom = s.height() - kBorder - kTitleH - (partRows_ > 0 ? 6.0 * (partRows_ + 1) + 4 : 0);
  const double top = bottom - rowH * (rows.size() + 1);
  QPainterPath grid;
  grid.addRect(QRectF(x0, top, kTitleW, bottom - top));
  for (size_t r = 1; r <= rows.size(); ++r) {
    grid.moveTo(x0, top + rowH * r);
    grid.lineTo(x0 + kTitleW, top + rowH * r);
  }
  for (double x : {x0 + w0, x0 + w0 + w1, x0 + w0 + w1 + w2}) {
    grid.moveTo(x, top);
    grid.lineTo(x, bottom);
  }
  pathItem(nullptr, scene_, grid, pen(0.35), "FRAME");
  auto cell = [&](double cx, size_t row, const QString& t, double h = 2.6) {
    text(nullptr, scene_, t, QPointF(cx, top + rowH * row + rowH / 2), h, 0, "HOLETABLE");
  };
  cell(x0 + w0 / 2, 0, tr("HOLE"), 2.2);
  cell(x0 + w0 + w1 / 2, 0, tr("X"), 2.2);
  cell(x0 + w0 + w1 + w2 / 2, 0, tr("Y"), 2.2);
  cell(x0 + w0 + w1 + w2 + w3 / 2, 0, tr("SIZE"), 2.2);
  for (size_t i = 0; i < rows.size(); ++i) {
    const auto& r = rows[i];
    const QString x = formatLength(r.c.x() - view->box.left(), view->k);
    const QString y = formatLength(view->box.bottom() - r.c.y(), view->k);
    const QString d = QString::fromUtf8("\u2300") + formatLength(r.dia, view->k);
    cell(x0 + w0 / 2, i + 1, r.tag);
    cell(x0 + w0 + w1 / 2, i + 1, x);
    cell(x0 + w0 + w1 + w2 / 2, i + 1, y);
    cell(x0 + w0 + w1 + w2 + w3 / 2, i + 1, d);
    holeRows_ << QStringLiteral("%1 | %2 | %3 | %4").arg(r.tag, x, y, d);
  }
}

QStringList DrawingWindow::holeNotes() const {
  QStringList out;
  for (QGraphicsItem* it : scene_->items())
    if (it->data(kLayer).toString() == QLatin1String("HOLENOTE"))
      if (auto* t = dynamic_cast<QGraphicsSimpleTextItem*>(it)) out << t->text();
  out.sort();
  return out;
}

int DrawingWindow::hatchCount() const {
  int n = 0;
  for (QGraphicsItem* it : scene_->items())
    if (it->data(kLayer).toString() == QLatin1String("HATCH"))
      if (auto* pi = dynamic_cast<QGraphicsPathItem*>(it)) n += pi->path().elementCount() / 2;
  return n;
}

int DrawingWindow::layerItemCount(const QString& layer) const {
  int n = 0;
  for (QGraphicsItem* it : scene_->items()) n += it->data(kLayer).toString() == layer;
  return n;
}

int DrawingWindow::hatchDirections() const {
  std::set<int> dirs;
  for (QGraphicsItem* it : scene_->items())
    if (it->data(kLayer).toString() == QLatin1String("HATCH"))
      if (auto* pi = dynamic_cast<QGraphicsPathItem*>(it)) {
        const QPainterPath& path = pi->path();
        for (int i = 0; i + 1 < path.elementCount(); i += 2) {
          const auto a = path.elementAt(i), b = path.elementAt(i + 1);
          const double deg = std::atan2(b.y - a.y, b.x - a.x) * 180 / std::numbers::pi;
          dirs.insert(static_cast<int>(std::lround(std::fmod(deg + 360, 180))) % 180);
        }
      }
  return static_cast<int>(dirs.size());
}

int DrawingWindow::centreMarkCount() const {
  int n = 0;
  for (QGraphicsItem* it : scene_->items())
    if (it->data(kLayer).toString() == QLatin1String("CENTER"))
      if (auto* pi = dynamic_cast<QGraphicsPathItem*>(it)) n += pi->path().elementCount() / 12;
  return n;
}

QString DrawingWindow::state() const {
  QJsonObject o = QJsonDocument::fromJson(sheetState().toUtf8()).object();
  QJsonArray all;
  for (int i = 0; i < sheetCount(); ++i) all.append(i == current_ ? sheetState() : sheets_[static_cast<size_t>(i)]);
  o[QStringLiteral("sheets")] = all;
  o[QStringLiteral("current")] = current_;
  return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
}

void DrawingWindow::restore(const QString& json) {
  const QJsonObject o = QJsonDocument::fromJson(json.toUtf8()).object();
  if (o.isEmpty()) return;
  // Older designs keep one sheet, as the top level.
  sheets_.clear();
  for (const auto& v : o[QLatin1String("sheets")].toArray()) sheets_.push_back(v.toString());
  if (sheets_.empty()) sheets_.push_back(json);
  current_ = std::clamp(o[QLatin1String("current")].toInt(), 0, sheetCount() - 1);
  restoreSheet(sheets_[static_cast<size_t>(current_)]);
  refreshTabs();
}

void DrawingWindow::refreshTabs() {
  if (!tabs_) return;
  const QSignalBlocker quiet(tabs_);
  while (tabs_->count() > sheetCount()) tabs_->removeTab(tabs_->count() - 1);
  while (tabs_->count() < sheetCount()) tabs_->addTab(QString());
  for (int i = 0; i < sheetCount(); ++i) tabs_->setTabText(i, tr("Sheet %1").arg(i + 1));
  tabs_->setCurrentIndex(current_);
  tabs_->setVisible(true);
}

void DrawingWindow::setCurrentSheet(int index) {
  if (index < 0 || index >= sheetCount() || index == current_) return;
  sheets_[static_cast<size_t>(current_)] = sheetState();
  current_ = index;
  const QString next = sheets_[static_cast<size_t>(index)];
  restoreSheet(next);
  refreshTabs();
}

void DrawingWindow::addSheet() {
  sheets_[static_cast<size_t>(current_)] = sheetState();
  QJsonObject o = QJsonDocument::fromJson(sheetState().toUtf8()).object();
  o.remove(QStringLiteral("dimensions"));
  o.remove(QStringLiteral("notes"));
  o.remove(QStringLiteral("detail"));
  o[QStringLiteral("section")] = 0;
  sheets_.push_back(QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)));
  current_ = sheetCount() - 1;
  restoreSheet(sheets_.back());
  refreshTabs();
}

bool DrawingWindow::removeSheet(int index) {
  if (sheetCount() < 2 || index < 0 || index >= sheetCount()) return false;
  sheets_[static_cast<size_t>(current_)] = sheetState();
  sheets_.erase(sheets_.begin() + index);
  current_ = std::min(index, sheetCount() - 1);
  restoreSheet(sheets_[static_cast<size_t>(current_)]);
  refreshTabs();
  return true;
}

QString DrawingWindow::sheetState() const {
  QJsonObject o;
  o[QStringLiteral("sheet")] = sheet_->currentIndex();
  o[QStringLiteral("projection")] = angle_->currentIndex();
  o[QStringLiteral("base")] = base_->currentIndex();
  o[QStringLiteral("scale")] = scaleBox_->currentIndex();
  const std::pair<const char*, QCheckBox*> checks[] = {{"front", front_}, {"top", top_},         {"right", right_},
                                                       {"iso", iso_},     {"hidden", hidden_},   {"tangent", tangent_},
                                                       {"dims", dims_},   {"centres", centres_}, {"parts", parts_},
                                                       {"break", break_}, {"isoHidden", isoHidden_}, {"holeNotes", holeNotes_},
                                                       {"holeTable", holeTable_}};
  for (const auto& [k, c] : checks) o[QString::fromLatin1(k)] = c->isChecked();
  o[QStringLiteral("section")] = section_->currentIndex();
  o[QStringLiteral("sectionAt")] = sectionAt_->value();
  o[QStringLiteral("sectionHalf")] = sectionHalf_->isChecked();
  o[QStringLiteral("detailScale")] = detailScale_->currentIndex();
  if (detail_)
    o[QStringLiteral("detail")] = QJsonObject{{QStringLiteral("parent"), detail_->parent},
                                              {QStringLiteral("x"), detail_->c.x()},
                                              {QStringLiteral("y"), detail_->c.y()},
                                              {QStringLiteral("r"), detail_->r},
                                              {QStringLiteral("factor"), detail_->factor},
                                              {QStringLiteral("square"), detail_->square}};
  for (size_t i = 0; i < auxes_.size(); ++i)
    o[i == 0 ? QStringLiteral("aux") : QStringLiteral("aux2")] =
        QJsonObject{{QStringLiteral("parent"), auxes_[i].parent},
                    {QStringLiteral("a"), QJsonArray{auxes_[i].a.x(), auxes_[i].a.y()}},
                    {QStringLiteral("b"), QJsonArray{auxes_[i].b.x(), auxes_[i].b.y()}}};
  o[QStringLiteral("breakKeep")] = breakKeep_->value();
  o[QStringLiteral("breakKeepEnd")] = breakKeepEnd_->value();
  if (!moreBreaks_->text().trimmed().isEmpty()) o[QStringLiteral("moreBreaks")] = moreBreaks_->text().trimmed();
  o[QStringLiteral("title")] = title_->text();
  o[QStringLiteral("number")] = number_->text();
  o[QStringLiteral("author")] = author_->text();
  QJsonArray dims;
  for (const auto& d : userDims_)
    dims.append(QJsonObject{{QStringLiteral("view"), d.view},
                            {QStringLiteral("a"), QJsonArray{d.a.x(), d.a.y()}},
                            {QStringLiteral("b"), QJsonArray{d.b.x(), d.b.y()}},
                            {QStringLiteral("at"), QJsonArray{d.at.x(), d.at.y()}},
                            {QStringLiteral("aligned"), d.aligned},
                            {QStringLiteral("diameter"), d.diameter},
                            {QStringLiteral("angle"), d.angle},
                            {QStringLiteral("suffix"), d.suffix},
                            {QStringLiteral("c"), QJsonArray{d.c.x(), d.c.y()}}});
  o[QStringLiteral("dimensions")] = dims;
  QJsonArray notes;
  for (const auto& n : notes_)
    notes.append(QJsonObject{{QStringLiteral("at"), QJsonArray{n.at.x(), n.at.y()}}, {QStringLiteral("text"), n.text}});
  o[QStringLiteral("notes")] = notes;
  return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
}

void DrawingWindow::restoreSheet(const QString& json) {
  const QJsonObject o = QJsonDocument::fromJson(json.toUtf8()).object();
  if (o.isEmpty()) return;
  std::vector<std::unique_ptr<QSignalBlocker>> quiet;
  for (QObject* w : std::initializer_list<QObject*>{sheet_, angle_, base_, scaleBox_, front_, top_, right_, iso_, hidden_,
                                                    tangent_, dims_, centres_, parts_, break_, section_, sectionAt_, detailScale_,
                                                    title_, number_, author_})
    quiet.push_back(std::make_unique<QSignalBlocker>(w));
  auto index = [&](QComboBox* c, const char* k) {
    if (o.contains(QLatin1String(k))) c->setCurrentIndex(std::clamp(o[QLatin1String(k)].toInt(), 0, c->count() - 1));
  };
  index(sheet_, "sheet");
  index(angle_, "projection");
  const int baseBefore = base_->currentIndex();
  const bool breakBefore = break_->isChecked();
  const int keepBefore = breakKeep_->value(), keepEndBefore = breakKeepEnd_->value();
  const QString moreBefore = moreBreaks_->text();
  moreBreaks_->setText(o[QLatin1String("moreBreaks")].toString());
  {
    const QSignalBlocker quietKeep(breakKeep_), quietEnd(breakKeepEnd_);
    const int k = o.contains(QLatin1String("breakKeep")) ? o[QLatin1String("breakKeep")].toInt() : 30;
    breakKeep_->setValue(k);
    breakKeepEnd_->setValue(o.contains(QLatin1String("breakKeepEnd")) ? o[QLatin1String("breakKeepEnd")].toInt() : k);
  }
  base_->setCurrentIndex(std::clamp(o[QLatin1String("base")].toInt(), 0, base_->count() - 1));
  index(scaleBox_, "scale");
  index(section_, "section");
  index(detailScale_, "detailScale");
  const std::pair<const char*, QCheckBox*> checks[] = {{"front", front_}, {"top", top_},         {"right", right_},
                                                       {"iso", iso_},     {"hidden", hidden_},   {"tangent", tangent_},
                                                       {"dims", dims_},   {"centres", centres_}, {"parts", parts_},
                                                       {"break", break_}, {"isoHidden", isoHidden_}, {"holeNotes", holeNotes_},
                                                       {"holeTable", holeTable_}};
  for (const auto& [k, c] : checks)
    if (o.contains(QLatin1String(k))) c->setChecked(o[QLatin1String(k)].toBool());
  if (o.contains(QLatin1String("sectionAt"))) sectionAt_->setValue(o[QLatin1String("sectionAt")].toDouble());
  {
    const bool halfBefore = sectionHalf_->isChecked();
    const QSignalBlocker quietHalf(sectionHalf_);
    sectionHalf_->setChecked(o[QLatin1String("sectionHalf")].toBool());
    if (sectionHalf_->isChecked() != halfBefore) projections_.erase(QStringLiteral("section"));
  }
  for (const auto& [k, e] : {std::pair<const char*, QLineEdit*>{"title", title_}, {"number", number_}, {"author", author_}})
    if (o.contains(QLatin1String(k))) e->setText(o[QLatin1String(k)].toString());
  detail_.reset();
  if (o.contains(QLatin1String("detail"))) {
    const QJsonObject d = o[QLatin1String("detail")].toObject();
    detail_ = Detail{d[QLatin1String("parent")].toString(),
                     QPointF(d[QLatin1String("x")].toDouble(), d[QLatin1String("y")].toDouble()),
                     d[QLatin1String("r")].toDouble(), d[QLatin1String("factor")].toInt(2),
                     d[QLatin1String("square")].toBool()};
    const QSignalBlocker quietShape(detailShape_);
    detailShape_->setCurrentIndex(detail_->square ? 1 : 0);
  }
  userDims_.clear();
  auto pt = [](const QJsonValue& v) {
    const QJsonArray a = v.toArray();
    return QPointF(a.size() > 0 ? a[0].toDouble() : 0, a.size() > 1 ? a[1].toDouble() : 0);
  };
  auxes_.clear();
  projections_.erase(QStringLiteral("aux"));
  projections_.erase(QStringLiteral("aux2"));
  for (const char* k : {"aux", "aux2"})
    if (o.contains(QLatin1String(k))) {
      const QJsonObject x = o[QLatin1String(k)].toObject();
      auxes_.push_back(Aux{x[QLatin1String("parent")].toString(), pt(x[QLatin1String("a")]), pt(x[QLatin1String("b")])});
    }
  for (const auto& v : o[QLatin1String("dimensions")].toArray()) {
    const QJsonObject d = v.toObject();
    UserDim u{d[QLatin1String("view")].toString(), pt(d[QLatin1String("a")]), pt(d[QLatin1String("b")]),
              pt(d[QLatin1String("at")]), d[QLatin1String("aligned")].toBool(), d[QLatin1String("diameter")].toBool()};
    u.angle = d[QLatin1String("angle")].toBool();
    u.suffix = d[QLatin1String("suffix")].toString();
    u.c = pt(d[QLatin1String("c")]);
    userDims_.push_back(u);
  }
  notes_.clear();
  for (const auto& v : o[QLatin1String("notes")].toArray()) {
    const QJsonObject n = v.toObject();
    notes_.push_back({pt(n[QLatin1String("at")]), n[QLatin1String("text")].toString()});
  }
  quiet.clear();
  if (base_->currentIndex() != baseBefore) applyBaseView();
  if (break_->isChecked() != breakBefore || breakKeep_->value() != keepBefore || breakKeepEnd_->value() != keepEndBefore ||
      moreBreaks_->text() != moreBefore)
    projections_.clear();   // broken views drawn whole again, or the other way
  projections_.erase(QStringLiteral("section"));
  rebuild();
}

void DrawingWindow::closeEvent(QCloseEvent* e) {
  emit closing(state());
  QMainWindow::closeEvent(e);
}

int DrawingWindow::viewCount() const { return static_cast<int>(views_.size()); }

int DrawingWindow::dimensionCount() const {
  int n = 0;
  for (QGraphicsItem* it : scene_->items())
    if (it->data(kLayer).toString() == QLatin1String("DIMTEXT")) ++n;
  return n;
}

QString DrawingWindow::formatLength(double paperMm, double k) const {
  double v = paperMm * 10 / (k > 0 ? k : 10 * scale_);   // model mm
  if (unit_ == QLatin1String("cm")) v /= 10;
  else if (unit_ == QLatin1String("m")) v /= 1000;
  else if (unit_ == QLatin1String("in")) v /= 25.4;
  QString s = QString::number(v, 'f', unit_ == QLatin1String("in") ? 3 : 2);
  while (s.contains(QLatin1Char('.')) && (s.endsWith(QLatin1Char('0')) || s.endsWith(QLatin1Char('.')))) s.chop(1);
  return s;
}

void DrawingWindow::drawFrame() {
  const QSizeF s = sheetSize();
  auto* paper = scene_->addRect(QRectF(QPointF(), s), QPen(Qt::NoPen), QBrush(Qt::white));
  paper->setZValue(-10);
  paper->setData(kLayer, QStringLiteral("SHEET"));
  QPainterPath frame;
  frame.addRect(QRectF(kBorder, kBorder, s.width() - 2 * kBorder, s.height() - 2 * kBorder));
  // Title block, bottom right.
  const double x0 = s.width() - kBorder - kTitleW, y0 = s.height() - kBorder - kTitleH;
  const double x1 = s.width() - kBorder;
  frame.addRect(QRectF(x0, y0, kTitleW, kTitleH));
  const double rowH = kTitleH / 4;
  for (int r = 1; r < 4; ++r) {
    frame.moveTo(x0, y0 + r * rowH);
    frame.lineTo(x1, y0 + r * rowH);
  }
  const double mid = x0 + kTitleW / 2;
  for (int r = 1; r < 4; ++r) {
    frame.moveTo(mid, y0 + r * rowH);
    frame.lineTo(mid, y0 + (r + 1) * rowH);
  }
  pathItem(nullptr, scene_, frame, pen(0.5), "FRAME");
  auto cell = [&](double cx, double cy, const QString& label, const QString& value) {
    text(nullptr, scene_, label, QPointF(cx, cy - rowH * 0.28), 1.6);
    text(nullptr, scene_, value, QPointF(cx, cy + rowH * 0.15), 3.0);
  };
  text(nullptr, scene_, title_->text().isEmpty() ? tr("Untitled") : title_->text(),
       QPointF((x0 + x1) / 2, y0 + rowH / 2), 5.0);
  const QString scaleText = scale_ >= 1 ? QStringLiteral("%1:1").arg(scale_) : QStringLiteral("1:%1").arg(1 / scale_);
  cell((x0 + mid) / 2, y0 + 1.5 * rowH, tr("PART NUMBER"), number_->text().isEmpty() ? QStringLiteral("-") : number_->text());
  cell((mid + x1) / 2, y0 + 1.5 * rowH, tr("SCALE"), scaleText);
  cell((x0 + mid) / 2, y0 + 2.5 * rowH, tr("DRAWN BY"), author_->text().isEmpty() ? QStringLiteral("-") : author_->text());
  cell((mid + x1) / 2, y0 + 2.5 * rowH, tr("DATE"), QDate::currentDate().toString(Qt::ISODate));
  QString sheetText = unit_ + QStringLiteral(" · ") + sheet_->currentText();
  if (sheetCount() > 1) sheetText += QStringLiteral(" · %1/%2").arg(current_ + 1).arg(sheetCount());
  cell((x0 + mid) / 2, y0 + 3.5 * rowH, tr("UNITS / SHEET"), sheetText);
  cell((mid + x1) / 2, y0 + 3.5 * rowH, tr("PROJECTION"), angle_->currentText());
}

// As in the familiar drawings: the Top view stays in the Front view's column
// (it moves up and down only), the Right view on its row (side to side only),
// and moving the Front view carries both along.
void DrawingWindow::alignProjectedViews() {
  ViewGroup* front = nullptr;
  std::vector<std::pair<ViewGroup*, bool>> projected;   // the view, and whether it keeps the front's column
  for (const auto& v : views_) {
    auto* g = dynamic_cast<ViewGroup*>(v.group);
    if (!g) continue;
    if (v.key == QLatin1String("front")) front = g;
    else if (v.key == QLatin1String("top")) projected.emplace_back(g, true);
    else if (v.key == QLatin1String("right")) projected.emplace_back(g, false);
  }
  if (!front) return;
  for (auto [g, column] : projected)
    g->constrain = [front, column](const QPointF& p) {
      return column ? QPointF(front->pos().x(), p.y()) : QPointF(p.x(), front->pos().y());
    };
  front->moved = [projected](const QPointF& d) {
    for (auto [g, column] : projected) g->setPos(g->pos() + d);
  };
}

QPointF DrawingWindow::viewPos(const QString& key) const {
  for (const auto& v : views_)
    if (v.key == key && v.group) return v.group->pos();
  return {};
}

void DrawingWindow::moveViewForTest(const QString& key, const QPointF& by) {
  for (const auto& v : views_)
    if (v.key == key && v.group) v.group->setPos(v.group->pos() + by);
}

QGraphicsItemGroup* DrawingWindow::drawView(const QString& key, const kernel::Projection2D& p, QPointF centre,
                                            ViewInfo& info, double factor, std::optional<Clip> clip) {
  auto* g = new ViewGroup;
  scene_->addItem(g);
  g->setFlag(QGraphicsItem::ItemIsMovable);
  g->setFlag(QGraphicsItem::ItemIsSelectable);
  g->setData(kLayer, QStringLiteral("VIEW"));
  g->setPos(centre);
  g->last_ = centre;
  const double k = 10 * scale_ * factor;   // cm in the model -> mm on paper
  const double cx = clip ? clip->cx : (p.box[0] + p.box[2]) / 2, cy = clip ? clip->cy : (p.box[1] + p.box[3]) / 2;
  info.key = key;
  info.group = g;
  info.cx = cx;
  info.cy = cy;
  info.k = k;
  auto local = [&](double x, double y) { return QPointF((x - cx) * k, -(y - cy) * k); };
  auto drawLine = [&](const std::vector<std::pair<double, double>>& pts, const kernel::Polyline2D* whole, const QPen& pn,
                      const char* layer, bool snaps) {
    QPainterPath path;
    path.moveTo(local(pts.front().first, pts.front().second));
    for (size_t i = 1; i < pts.size(); ++i) path.lineTo(local(pts[i].first, pts[i].second));
    auto* it = pathItem(nullptr, scene_, path, pn, layer);
    if (whole && whole->circle) {
      it->setData(kCircle, true);
      const QPointF c = local(whole->cx, whole->cy);
      it->setData(kCx, c.x());
      it->setData(kCy, c.y());
      it->setData(kR, whole->r * k);
      it->setData(kA0, whole->a0);
      it->setData(kA1, whole->a1);
      if (snaps) {
        info.snaps.push_back(c);
        info.circles.push_back({c, whole->r * k, std::abs(whole->a1 - whole->a0) >= 2 * std::numbers::pi - 1e-6});
      }
    }
    attach(g, it);
    if (snaps) {
      info.snaps.push_back(local(pts.front().first, pts.front().second));
      info.snaps.push_back(local(pts.back().first, pts.back().second));
    }
  };
  auto draw = [&](const std::vector<kernel::Polyline2D>& lines, const QPen& pn, const char* layer, bool snaps) {
    for (const auto& l : lines) {
      if (!clip) {
        drawLine(l.points, &l, pn, layer, snaps);
        continue;
      }
      // A detail view: only what lies inside its circle or rectangle (no longer whole circles).
      const auto parts = clip->square ? clipToSquare(l.points, clip->cx, clip->cy, clip->r)
                                      : clipToCircle(l.points, clip->cx, clip->cy, clip->r);
      const bool whole = parts.size() == 1 && parts.front().size() == l.points.size();
      for (const auto& part : parts) drawLine(part, whole ? &l : nullptr, pn, layer, snaps);
    }
  };
  // Cut faces of a section view, hatched.
  // Each body its own hatching, as parts side by side are drawn: 45 deg,
  // 135 deg, then those again more closely spaced.
  for (size_t fi = 0; fi < p.cutFaces.size(); ++fi) {
    const auto& face = p.cutFaces[fi];
    std::vector<QPolygonF> loops;
    for (const auto& loop : face) {
      QPolygonF q;
      for (const auto& [x, y] : loop) q << local(x, y);
      loops.push_back(q);
    }
    const int body = fi < p.cutBodies.size() ? p.cutBodies[fi] : 0;
    const double angle = (body % 2 == 0 ? 1 : 3) * std::numbers::pi / 4, gap = (body / 2) % 2 == 0 ? 2.0 : 1.2;
    // The pattern says what it is made of, as drawings show it: steel and
    // iron close pairs of lines, brass and bronze solid and dashed lines in
    // turn, plastics and rubber a crosshatch, anything else single lines.
    const QString family = body < static_cast<int>(bodies_.size()) ? hatchFamily(bodies_[body].material) : QString();
    QPainterPath lines, dashed;
    auto add = [](QPainterPath& path, const std::vector<std::pair<QPointF, QPointF>>& segs) {
      for (const auto& [a, b] : segs) {
        path.moveTo(a);
        path.lineTo(b);
      }
    };
    if (family == QLatin1String("steel")) {
      add(lines, hatch(loops, gap * 1.6, angle));
      add(lines, hatch(loops, gap * 1.6, angle, 0.45));
    } else if (family == QLatin1String("brass")) {
      add(lines, hatch(loops, gap * 2, angle));
      add(dashed, hatch(loops, gap * 2, angle, gap));
    } else if (family == QLatin1String("plastic")) {
      add(lines, hatch(loops, gap * 1.4, angle));
      add(lines, hatch(loops, gap * 1.4, angle + std::numbers::pi / 2));
    } else {
      add(lines, hatch(loops, gap, angle));
    }
    if (!lines.isEmpty()) attach(g, pathItem(nullptr, scene_, lines, pen(0.18, Qt::SolidLine, QColor(70, 70, 70)), "HATCH"));
    if (!dashed.isEmpty()) attach(g, pathItem(nullptr, scene_, dashed, pen(0.18, Qt::DashLine, QColor(70, 70, 70)), "HATCH"));
  }
  if (hidden_->isChecked() && key != QLatin1String("section") && (key != QLatin1String("iso") || isoHidden_->isChecked()))
    draw(p.hidden, pen(0.25, Qt::DashLine, QColor(60, 60, 60)), "HIDDEN", false);
  if (tangent_->isChecked()) draw(p.tangent, pen(0.18, Qt::SolidLine, QColor(110, 110, 110)), "TANGENT", true);
  draw(p.visible, pen(0.5), "VISIBLE", true);
  if (clip) {
    const double r = clip->r * k;
    info.box = QRectF(-r, -r, 2 * r, 2 * r);
    QPainterPath ring;
    if (clip->square) ring.addRect(QRectF(-r, -r, 2 * r, 2 * r));
    else ring.addEllipse(QPointF(0, 0), r, r);
    attach(g, pathItem(nullptr, scene_, ring, pen(0.35), "VISIBLE"));
  } else {
    info.box = QRectF(local(p.box[0], p.box[3]), local(p.box[2], p.box[1]));
  }
  // A break: two zigzag lines across the view at the gap's edges.
  if (const auto b = breaks_.find(key); b != breaks_.end() && !clip) {
    double removed = 0;
    for (const Break& br : b->second) removed += br.removed;
    const double whole = p.box[2] - p.box[0] + removed;
    info.breakLen = whole * k;
    const double gapHalf = 0.02 * whole * k;
    QPainterPath zig;
    for (const Break& br : b->second) {
      const double x = local(br.at, 0).x();
      info.breaks.push_back({x, br.removed * k, gapHalf, br.source});
      for (const double xe : {x - gapHalf, x + gapHalf}) {
        const double top = info.box.top() - 2, bottom = info.box.bottom() + 2, step = (bottom - top) / 6;
        zig.moveTo(xe, top);
        for (int i = 1; i <= 6; ++i) zig.lineTo(xe + ((i % 2) ? 1.2 : -1.2), top + step * i);
      }
    }
    attach(g, pathItem(nullptr, scene_, zig, pen(0.25), "VISIBLE"));
  }
  // The view's name under it.
  QString name;
  if (key == QLatin1String("front")) name = QStringLiteral("FRONT");
  else if (key == QLatin1String("top")) name = QStringLiteral("TOP");
  else if (key == QLatin1String("right")) name = QStringLiteral("RIGHT");
  else if (key == QLatin1String("iso")) name = QStringLiteral("ISOMETRIC");
  else if (key == QLatin1String("section")) name = QStringLiteral("SECTION A-A");
  else if (key == QLatin1String("aux")) name = QStringLiteral("AUXILIARY VIEW");
  else if (key == QLatin1String("aux2")) name = QStringLiteral("AUXILIARY VIEW 2");
  else {
    const double sc = scale_ * factor;
    name = QStringLiteral("DETAIL B (%1)")
               .arg(sc >= 1 ? QStringLiteral("%1:1").arg(sc) : QStringLiteral("1:%1").arg(1 / sc));
  }
  auto* label = text(nullptr, scene_, name, QPointF(0, info.box.bottom() + 6), 2.5);
  attach(g, label);
  return g;
}

// The cutting line A-A across its parent view, with arrows showing which
// way the section is seen.
void DrawingWindow::drawSectionLine(const ViewInfo& parent) {
  const SectionDir& sd = kSections[std::clamp(section_->currentIndex(), 0, 3)];
  const Dir* pd = dirOf(parent.key);
  if (!pd) return;
  const kernel::Vec3 up = cross(pd->toward, pd->right);
  // On the parent's paper: the plane's trace and the section's direction.
  const QPointF at((dot(sectionPoint_, pd->right) - parent.cx) * parent.k,
                   -(dot(sectionPoint_, up) - parent.cy) * parent.k);
  const QPointF t(dot(sd.toward, pd->right), -dot(sd.toward, up));
  const QPointF along(-t.y(), t.x());
  const QRectF b = parent.box.adjusted(-4, -4, 4, 4);
  // Long enough to cross the view's box.
  const double half = std::hypot(b.width(), b.height()) / 2;
  QPointF e0 = at - along * half, e1 = at + along * half;
  // Clamp the ends onto the box.
  auto clampTo = [&](QPointF q) {
    return QPointF(std::clamp(q.x(), b.left(), b.right()), std::clamp(q.y(), b.top(), b.bottom()));
  };
  e0 = clampTo(e0);
  e1 = clampTo(e1);
  QPainterPath line;
  line.moveTo(e0);
  line.lineTo(e1);
  QPen chain = pen(0.35, Qt::DashDotLine);
  chain.setDashPattern({8 / 0.35, 1.5 / 0.35, 1 / 0.35, 1.5 / 0.35});
  attach(parent.group, pathItem(nullptr, scene_, line, chain, "CUTLINE"));
  QPainterPath heads;
  for (const QPointF& e : {e0, e1}) {
    heads.moveTo(e);
    heads.lineTo(e - t * 6);
    arrow(heads, e - t * 6, -t);
  }
  auto* h = pathItem(nullptr, scene_, heads, pen(0.35), "CUTLINE", true);
  attach(parent.group, h);
  // The letters just past the line's ends, beside the arrows.
  for (const QPointF& e : {e0, e1}) {
    QPointF out = e - at;
    const double len = std::hypot(out.x(), out.y());
    out = len > 1e-9 ? out / len : QPointF();
    attach(parent.group, text(nullptr, scene_, QStringLiteral("A"), e - t * 3 + out * 3, 3.5));
  }
}

void DrawingWindow::drawDetailCircle(const ViewInfo& parent) {
  const QPointF c((detail_->c.x() - parent.cx) * parent.k, -(detail_->c.y() - parent.cy) * parent.k);
  const double r = detail_->r * parent.k;
  QPainterPath ring;
  if (detail_->square) ring.addRect(QRectF(c.x() - r, c.y() - r, 2 * r, 2 * r));
  else ring.addEllipse(c, r, r);
  attach(parent.group, pathItem(nullptr, scene_, ring, pen(0.35), "CUTLINE"));
  attach(parent.group,
         text(nullptr, scene_, QStringLiteral("B"), c + QPointF(r * 0.75 + 3, -r * 0.75 - 3), 3.5));
}

void DrawingWindow::rebuild() {
  // Dimensions placed by hand are kept in model terms and put back.
  scene_->clear();
  views_.clear();
  finishSymbols_ = weldSymbols_ = 0;
  const QSizeF s = sheetSize();

  // Which views where: a 2 x 2 grid, third or first angle, and a third
  // column for the detail and section views.
  const bool third = angle_->currentIndex() == 0;
  QString grid[2][4];
  if (third) {
    grid[0][0] = QStringLiteral("top");
    grid[0][1] = QStringLiteral("iso");
    grid[1][0] = QStringLiteral("front");
    grid[1][1] = QStringLiteral("right");
  } else {
    grid[0][0] = QStringLiteral("right");
    grid[0][1] = QStringLiteral("front");
    grid[1][0] = QStringLiteral("iso");
    grid[1][1] = QStringLiteral("top");
  }
  grid[0][2] = QStringLiteral("detail");
  grid[1][2] = QStringLiteral("section");
  grid[0][3] = QStringLiteral("aux");
  grid[1][3] = QStringLiteral("aux2");
  auto shownPlain = [&](const QString& k) {
    return (k == QLatin1String("front") && front_->isChecked()) || (k == QLatin1String("top") && top_->isChecked()) ||
           (k == QLatin1String("right") && right_->isChecked()) || (k == QLatin1String("iso") && iso_->isChecked());
  };
  auto shown = [&](const QString& k) {
    if (k.isEmpty()) return false;
    if (k == QLatin1String("section")) return section_->currentIndex() > 0;
    if (const Aux* aux = auxOf(k)) return shownPlain(aux->parent);
    if (k.startsWith(QLatin1String("aux"))) return false;
    if (k == QLatin1String("detail")) return detail_.has_value() && shownPlain(detail_->parent);
    return shownPlain(k);
  };
  auto sizeOf = [&](const QString& k) -> QSizeF {
    if (!shown(k) || bodies_.empty()) return {0, 0};
    if (k == QLatin1String("detail")) {
      const double d = 2 * detail_->r * 10 * detail_->factor;
      return {d, d};
    }
    const auto& p = projection(k);
    return {(p.box[2] - p.box[0]) * 10, (p.box[3] - p.box[1]) * 10};   // model mm
  };
  double colW[4] = {0, 0, 0, 0}, rowH[2] = {0, 0};
  for (int r = 0; r < 2; ++r)
    for (int c = 0; c < 4; ++c) {
      const QSizeF z = sizeOf(grid[r][c]);
      colW[c] = std::max(colW[c], z.width());
      rowH[r] = std::max(rowH[r], z.height());
    }
  const double availW = s.width() - 2 * kBorder - 2 * kGap;
  // Room above the title block for the parts list (a row per component).
  int partCount = 0;
  if (parts_->isChecked()) partCount = static_cast<int>(partGroups().size());
  const double availH = s.height() - 2 * kBorder - kTitleH - 2 * kGap - (partCount > 0 ? 6.0 * (partCount + 1) : 0.0);
  const int cols = (colW[0] > 0) + (colW[1] > 0) + (colW[2] > 0) + (colW[3] > 0), rows = (rowH[0] > 0) + (rowH[1] > 0);
  const double needW = colW[0] + colW[1] + colW[2] + colW[3], needH = rowH[0] + rowH[1];
  // Room for dimensions and labels round each view.
  const double fit = std::min(needW > 0 ? (availW - cols * 2 * kGap) / needW : 1e9,
                              needH > 0 ? (availH - rows * 2 * kGap) / needH : 1e9);
  static const double standard[] = {10, 5, 2, 1, 0.5, 0.2, 0.1, 0.05, 0.02, 0.01};
  if (scaleBox_->currentIndex() == 0) {
    scale_ = standard[std::size(standard) - 1];
    for (double v : standard)
      if (v <= fit) {
        scale_ = v;
        break;
      }
  } else {
    scale_ = standard[scaleBox_->currentIndex() - 1];
  }

  drawFrame();
  if (bodies_.empty()) {
    text(nullptr, scene_, tr("There are no visible bodies to draw."), QPointF(s.width() / 2, s.height() / 2), 6);
    return;
  }
  const double bw = needW * scale_ + (cols > 1 ? (cols - 1) * 2 * kGap : 0);
  const double bh = needH * scale_ + (rows > 1 ? 2 * kGap : 0);
  const double ox = kBorder + kGap + std::max(0.0, (availW - bw) / 2);
  const double oy = kBorder + kGap + std::max(0.0, (availH - bh) / 2);
  auto colX = [&](int c) {
    double x = ox;
    for (int j = 0; j < c; ++j) x += colW[j] * scale_ + (colW[j] > 0 ? 2 * kGap : 0);
    return x + colW[c] * scale_ / 2;
  };
  // The detail view goes last: it draws its parent's projection.
  for (int pass = 0; pass < 2; ++pass)
    for (int r = 0; r < 2; ++r)
      for (int c = 0; c < 4; ++c) {
        const QString k = grid[r][c];
        if (!shown(k) || (k == QLatin1String("detail")) != (pass == 1)) continue;
        const double x = colX(c);
        const double y = oy + (r == 0 ? rowH[0] * scale_ / 2 : rowH[0] * scale_ + (rowH[0] > 0 ? 2 * kGap : 0) + rowH[1] * scale_ / 2);
        ViewInfo info;
        if (k == QLatin1String("detail"))
          drawView(k, projection(detail_->parent), QPointF(x, y), info, detail_->factor,
                   Clip{detail_->c.x(), detail_->c.y(), detail_->r, detail_->square});
        else
          drawView(k, projection(k), QPointF(x, y), info);
        views_.push_back(std::move(info));
      }
  alignProjectedViews();
  for (const auto& v : views_) {
    if (section_->currentIndex() > 0 && v.key == QLatin1String(kSections[section_->currentIndex()].parent))
      drawSectionLine(v);
    if (detail_ && v.key == detail_->parent) drawDetailCircle(v);
  }
  // Centre marks: a short cross at each whole circle's centre, its arms
  // reaching a little past the circle.
  if (centres_->isChecked())
    for (const auto& v : views_) {
      if (v.key == QLatin1String("iso")) continue;
      std::vector<QPointF> done;
      QPainterPath marks;
      for (const auto& c : v.circles) {
        if (!c.full || c.r < 0.5) continue;
        if (std::any_of(done.begin(), done.end(),
                        [&](QPointF d) { return std::hypot(d.x() - c.c.x(), d.y() - c.c.y()) < 1e-6; }))
          continue;   // concentric circles share one mark
        done.push_back(c.c);
        const double arm = c.r + 2;
        const double gap = std::min(1.0, c.r / 3);
        for (const QPointF u : {QPointF(1, 0), QPointF(0, 1)}) {
          // Long dash, gap, a short cross at the centre, gap, long dash.
          marks.moveTo(c.c - u * arm);
          marks.lineTo(c.c - u * (gap * 2));
          marks.moveTo(c.c - u * gap);
          marks.lineTo(c.c + u * gap);
          marks.moveTo(c.c + u * (gap * 2));
          marks.lineTo(c.c + u * arm);
        }
      }
      if (!marks.isEmpty()) attach(v.group, pathItem(nullptr, scene_, marks, pen(0.18), "CENTER"));
    }
  // Hole notes: one for each size of hole in a view, "2× ⌀6.00", its leader
  // from the first such hole up and out to the right.
  if (holeNotes_->isChecked())
    for (const auto& v : views_) {
      if (v.key != QLatin1String("front") && v.key != QLatin1String("top") && v.key != QLatin1String("right")) continue;
      std::vector<std::pair<double, std::vector<QPointF>>> sizes;   // diameter (sheet mm) -> centres
      for (const auto& c : v.circles) {
        if (!c.full || c.r < 0.5) continue;
        auto it = std::find_if(sizes.begin(), sizes.end(), [&](const auto& z) { return std::abs(z.first - 2 * c.r) < 1e-3; });
        if (it == sizes.end()) {
          sizes.push_back({2 * c.r, {c.c}});
        } else if (std::none_of(it->second.begin(), it->second.end(),
                                [&](QPointF d) { return std::hypot(d.x() - c.c.x(), d.y() - c.c.y()) < 1e-6; })) {
          it->second.push_back(c.c);   // the same hole seen twice (both ends) counts once
        }
      }
      std::vector<QPointF> used;   // centres already given a note: the next concentric one fans out
      std::vector<QRectF> placed;  // where the notes' texts are
      for (const auto& [dia, centres] : sizes) {
        const QPointF c = *std::max_element(centres.begin(), centres.end(),
                                            [](QPointF a, QPointF b) { return a.x() + -a.y() < b.x() + -b.y(); });
        const int before = static_cast<int>(std::count_if(used.begin(), used.end(), [&](QPointF d) {
          return std::hypot(d.x() - c.x(), d.y() - c.y()) < 1e-6;
        }));
        used.push_back(c);
        const double ang = (45.0 - 28.0 * before) * std::numbers::pi / 180;   // 45°, 17°, -11° ...
        const QPointF u(std::cos(ang), -std::sin(ang));
        const QPointF a = c + u * (dia / 2);
        QPointF knee = c + u * (dia / 2 + 8);
        // Clear of the notes already placed: raised a line at a time.
        auto box = [&](QPointF k) { return QRectF(k.x(), k.y() - 5.2, 22, 5.4); };
        for (int tries = 0; tries < 12 && std::any_of(placed.begin(), placed.end(), [&](const QRectF& r) {
               return r.intersects(box(knee));
             }); ++tries)
          knee += QPointF(0, -5.6);
        placed.push_back(box(knee));
        const QPointF end = knee + QPointF(14, 0);
        QPainterPath leader;
        leader.moveTo(a);
        leader.lineTo(knee);
        leader.lineTo(end);
        QPainterPath head;   // the arrow on the hole's edge
        head.moveTo(a);
        head.lineTo(a + u * 2.2 + QPointF(-u.y(), u.x()) * 0.7);
        head.lineTo(a + u * 2.2 - QPointF(-u.y(), u.x()) * 0.7);
        head.closeSubpath();
        attach(v.group, pathItem(nullptr, scene_, leader, pen(0.25), "DIM"));
        attach(v.group, pathItem(nullptr, scene_, head, pen(0.1), "DIM", true));
        const QString label = (centres.size() > 1 ? QStringLiteral("%1× ").arg(centres.size()) : QString()) +
                              QString::fromUtf8("\u2300") + formatLength(dia, v.k);
        attach(v.group, text(nullptr, scene_, label, (knee + end) / 2 + QPointF(0, -2.4), 3.5, 0, "HOLENOTE"));
      }
    }
  // Overall sizes on the orthographic views.
  if (dims_->isChecked())
    for (auto& v : views_) {
      if (v.key == QLatin1String("iso") || v.key == QLatin1String("detail") || v.key == QLatin1String("section") ||
          v.box.width() < 1e-6)
        continue;
      const QRectF b = v.box;
      if (v.key != QLatin1String("right") || !front_->isChecked())
        addLinear(v, b.bottomLeft(), b.bottomRight(), QPointF(b.center().x(), b.bottom() + 10), false);
      if (v.key != QLatin1String("top") || !front_->isChecked())
        addLinear(v, b.bottomRight(), b.topRight(), QPointF(b.right() + 10, b.center().y()), false);
    }
  for (size_t di = 0; di < userDims_.size(); ++di)
    for (auto& v : views_) {
      const UserDim& d = userDims_[di];
      if (v.key != d.view) continue;
      dimIndex_ = static_cast<int>(di);
      dimSuffix_ = d.suffix;
      const double k = v.k;
      auto local = [&](QPointF m) { return QPointF((m.x() - v.cx) * k, -(m.y() - v.cy) * k); };
      if (d.angle) {
        addAngle(v, local(d.c), local(d.a), local(d.b), local(d.at));
      } else if (d.diameter) {
        for (const auto& c : v.circles)
          if (std::hypot(c.c.x() - local(d.a).x(), c.c.y() - local(d.a).y()) < 1e-6) addDiameter(v, c, local(d.at));
      } else {
        addLinear(v, local(d.a), local(d.b), local(d.at), d.aligned);
      }
      dimIndex_ = -1;
      dimSuffix_.clear();
    }
  drawPartsList();
  drawHoleTable();
  // Notes, on the sheet itself (left-aligned at their point). A note with
  // "|" in it is a feature control frame: each part in a box of its own.
  for (const auto& n : notes_) {
    // "datum:A": a datum feature symbol, the letter boxed on a filled triangle.
    if (n.text.startsWith(QLatin1String("datum:"), Qt::CaseInsensitive)) {
      const QString letter = n.text.mid(6).trimmed();
      const double h = 6;
      QPainterPath box, tri;
      box.addRect(QRectF(n.at.x() - h / 2, n.at.y() - h / 2, h, h));
      box.moveTo(n.at.x(), n.at.y() + h / 2);
      box.lineTo(n.at.x(), n.at.y() + h);
      tri.moveTo(n.at.x() - 2, n.at.y() + h + 2.5);
      tri.lineTo(n.at.x() + 2, n.at.y() + h + 2.5);
      tri.lineTo(n.at.x(), n.at.y() + h);
      tri.closeSubpath();
      pathItem(nullptr, scene_, box, pen(0.35), "TEXT");
      pathItem(nullptr, scene_, tri, pen(0.1), "TEXT", true);
      text(nullptr, scene_, letter, n.at, 3.5, 0, "TEXT");
      continue;
    }
    // "surface:Ra 1.6": a surface finish symbol (material removal required),
    // its tip at the point, the value over its long leg.
    if (n.text.startsWith(QLatin1String("surface:"), Qt::CaseInsensitive)) {
      const QPointF p = n.at;
      const double c60 = 0.5, s60 = std::sqrt(3.0) / 2;
      const QPointF shortEnd = p + QPointF(-c60 * 5, -s60 * 5), longEnd = p + QPointF(c60 * 10, -s60 * 10);
      QPainterPath sym;
      sym.moveTo(shortEnd);
      sym.lineTo(p);
      sym.lineTo(longEnd);
      sym.lineTo(longEnd + QPointF(14, 0));
      sym.moveTo(shortEnd);
      sym.lineTo(p + QPointF(c60 * 5, -s60 * 5));   // the bar: material removed
      pathItem(nullptr, scene_, sym, pen(0.35), "TEXT");
      text(nullptr, scene_, n.text.mid(8).trimmed(), longEnd + QPointF(7, -2.2), 3.0, 0, "TEXT");
      ++finishSymbols_;
      continue;
    }
    // "weld:5" (or "weld:5|TIG"): a fillet weld symbol, arrow side - the arrow
    // to the joint at the point, the reference line, the triangle under it
    // with the size, and the tail with its note.
    if (n.text.startsWith(QLatin1String("weld:"), Qt::CaseInsensitive)) {
      QStringList parts = n.text.mid(5).split(QLatin1Char('|'));
      // The weld's type, before its size: fillet (the default), V, bevel or square.
      QString kind = QStringLiteral("fillet");
      {
        const QStringList words = parts.value(0).trimmed().split(QLatin1Char(' '), Qt::SkipEmptyParts);
        static const QStringList kinds{QStringLiteral("fillet"), QStringLiteral("v"), QStringLiteral("bevel"),
                                       QStringLiteral("square")};
        if (!words.isEmpty() && kinds.contains(words.front().toLower())) {
          kind = words.front().toLower();
          parts[0] = words.mid(1).join(QLatin1Char(' '));
        }
      }
      const QPointF tip = n.at, r = tip + QPointF(8, -8);
      QPainterPath lines, head, tri;
      lines.moveTo(tip);
      lines.lineTo(r);
      lines.lineTo(r + QPointF(22, 0));
      // Arrowhead along the leader, at the joint.
      const QPointF u = QPointF(r - tip) / std::hypot(8.0, 8.0), nrm(-u.y(), u.x());
      head.moveTo(tip);
      head.lineTo(tip + u * 3 + nrm * 0.9);
      head.lineTo(tip + u * 3 - nrm * 0.9);
      head.closeSubpath();
      // The symbol under the line (the arrow side).
      const QPointF c = r + QPointF(11, 0);
      if (kind == QLatin1String("v")) {   // open at the line, the root below
        tri.moveTo(c + QPointF(-2.5, 0));
        tri.lineTo(c + QPointF(0, 4));
        tri.lineTo(c + QPointF(2.5, 0));
      } else if (kind == QLatin1String("bevel")) {   // one leg square to the line
        tri.moveTo(c + QPointF(-1, 0));
        tri.lineTo(c + QPointF(-1, 4));
        tri.lineTo(c + QPointF(2, 0));
      } else if (kind == QLatin1String("square")) {
        tri.moveTo(c + QPointF(-1, 0));
        tri.lineTo(c + QPointF(-1, 4));
        tri.moveTo(c + QPointF(1, 0));
        tri.lineTo(c + QPointF(1, 4));
      } else {
        tri.moveTo(r + QPointF(9, 0));
        tri.lineTo(r + QPointF(9, 4));
        tri.lineTo(r + QPointF(13, 0));
      }
      if (parts.size() > 1) {   // the tail
        lines.moveTo(r + QPointF(22, 0));
        lines.lineTo(r + QPointF(25, -3));
        lines.moveTo(r + QPointF(22, 0));
        lines.lineTo(r + QPointF(25, 3));
      }
      pathItem(nullptr, scene_, lines, pen(0.35), "TEXT");
      pathItem(nullptr, scene_, head, pen(0.1), "TEXT", true);
      pathItem(nullptr, scene_, tri, pen(0.35), "TEXT");
      text(nullptr, scene_, parts.value(0).trimmed(), r + QPointF(5, 2.2), 3.0, 0, "TEXT");
      if (parts.size() > 1) {
        auto* t = text(nullptr, scene_, parts.mid(1).join(QLatin1Char(' ')).trimmed(), r + QPointF(26, 0), 3.0, 0, "TEXT");
        t->setPos(t->pos() + QPointF(t->boundingRect().width() * t->scale() / 2, 0));
      }
      ++weldSymbols_;
      continue;
    }
    if (!n.text.contains(QLatin1Char('|'))) {
      auto* t = text(nullptr, scene_, n.text, n.at, 3.5, 0, "TEXT");
      t->setPos(t->pos() + QPointF(t->boundingRect().width() * t->scale() / 2, 0));
      continue;
    }
    const QStringList cells = n.text.split(QLatin1Char('|'));
    const double h = 6, pad = 1.5;
    double x = n.at.x();
    QPainterPath frame;
    for (const QString& c : cells) {
      auto* t = text(nullptr, scene_, c.trimmed(), QPointF(0, 0), 3.5, 0, "TEXT");
      const double w = std::max(h, t->boundingRect().width() * t->scale() + 2 * pad);
      t->setPos(t->pos() + QPointF(x + w / 2, n.at.y()));
      frame.addRect(QRectF(x, n.at.y() - h / 2, w, h));
      x += w;
    }
    pathItem(nullptr, scene_, frame, pen(0.35), "TEXT");
  }
}

void DrawingWindow::addLinear(ViewInfo& v, QPointF a, QPointF b, QPointF at, bool aligned) {
  QPainterPath lines, heads;
  QPointF d1, d2;   // ends of the dimension line
  double rotation = 0;
  if (aligned) {
    QPointF u = b - a;
    const double len = std::hypot(u.x(), u.y());
    if (len < 1e-9) return;
    u /= len;
    const QPointF n(-u.y(), u.x());
    const double off = QPointF::dotProduct(at - a, n);
    d1 = a + n * off;
    d2 = b + n * off;
    rotation = std::atan2(u.y(), u.x()) * 180 / std::numbers::pi;
    if (rotation > 90) rotation -= 180;
    if (rotation < -90) rotation += 180;
  } else {
    const double minX = std::min(a.x(), b.x()), maxX = std::max(a.x(), b.x());
    const bool horizontal = std::abs(a.x() - b.x()) > 1e-9 &&
                            (std::abs(a.y() - b.y()) < 1e-9 || (at.x() > minX && at.x() < maxX));
    if (horizontal) {
      d1 = QPointF(a.x(), at.y());
      d2 = QPointF(b.x(), at.y());
    } else {
      d1 = QPointF(at.x(), a.y());
      d2 = QPointF(at.x(), b.y());
      rotation = -90;
    }
  }
  const double len = std::hypot(d2.x() - d1.x(), d2.y() - d1.y());
  if (len < 1e-6) return;
  // Extension lines: a small gap off the part, a little past the dimension line.
  auto extension = [&](QPointF from, QPointF to) {
    QPointF u = to - from;
    const double l = std::hypot(u.x(), u.y());
    if (l < 1e-9) return;
    u /= l;
    lines.moveTo(from + u * 1.5);
    lines.lineTo(to + u * 2.0);
  };
  extension(a, d1);
  extension(b, d2);
  lines.moveTo(d1);
  lines.lineTo(d2);
  arrow(heads, d1, d1 - d2);
  arrow(heads, d2, d2 - d1);
  const QPointF mid = (d1 + d2) / 2;
  // The text sits just off the line, on the side away from the part.
  QPointF u = (d2 - d1) / len, n(-u.y(), u.x());
  if (QPointF::dotProduct(mid - (a + b) / 2, n) < 0) n = -n;
  auto* l = pathItem(nullptr, scene_, lines, pen(0.25), "DIM");
  auto* h = pathItem(nullptr, scene_, heads, pen(0.1), "DIM", true);
  // A limit tolerance "+0.1/-0.05" is stacked small after the value.
  static const QRegularExpression stacked(QStringLiteral("^\\s*([+-][0-9.]+)\\s*/\\s*([+-][0-9.]+)\\s*$"));
  const auto limits = stacked.match(dimSuffix_);
  // Across a break the part left out counts too.
  double trueLen = len, across = 0;
  for (const auto& br : v.breaks)
    if (std::min(d1.x(), d2.x()) < br.x && std::max(d1.x(), d2.x()) > br.x) across += br.gap;
  if (across > 0) trueLen = std::hypot(std::abs(d2.x() - d1.x()) + across, d2.y() - d1.y());
  auto* t = text(nullptr, scene_, formatLength(trueLen, v.k) + (limits.hasMatch() ? QString() : dimSuffix_), mid + n * 2.6,
                 3.5, rotation, "DIMTEXT");
  t->setData(kDimIndex, dimIndex_);
  attach(v.group, l);
  attach(v.group, h);
  attach(v.group, t);
  if (limits.hasMatch()) {
    const double r = rotation * std::numbers::pi / 180;
    const QPointF along(std::cos(r), std::sin(r)), up(std::sin(r), -std::cos(r));
    const double w = t->boundingRect().width() * t->scale();
    const QPointF c = mid + n * 2.6;
    for (const auto& [part, side] : {std::pair{limits.captured(1), 1.0}, std::pair{limits.captured(2), -1.0}}) {
      auto* s = text(nullptr, scene_, part, QPointF(0, 0), 2.0, rotation, "DIMTEXT");
      const double sw = s->boundingRect().width() * s->scale();
      s->setPos(s->pos() + c + along * (w / 2 + 0.8 + sw / 2) + up * (side * 1.3));
      s->setData(kDimIndex, dimIndex_);
      attach(v.group, s);
    }
  }
}

// An angle between two arms meeting at a corner: an arc through `at` from
// one arm to the other (the angle the arc spans, under 180 deg on the side
// `at` lies), with arrowheads and the value in degrees.
void DrawingWindow::addAngle(ViewInfo& v, QPointF corner, QPointF a, QPointF b, QPointF at) {
  auto ang = [&](QPointF p) { return std::atan2(-(p.y() - corner.y()), p.x() - corner.x()); };   // y up
  const double r = std::hypot(at.x() - corner.x(), at.y() - corner.y());
  if (r < 1e-6) return;
  double a0 = ang(a), a1 = ang(b), am = ang(at);
  auto norm = [](double x) {
    while (x < 0) x += 2 * std::numbers::pi;
    while (x >= 2 * std::numbers::pi) x -= 2 * std::numbers::pi;
    return x;
  };
  // Sweep from a0 to a1 anticlockwise; if `at` is not on it, the arms swap
  // to the other side (the arc through `at`).
  double sweep = norm(a1 - a0);
  if (norm(am - a0) > sweep) {
    // `at` lies in the other part: measure the supplement on the side it marks.
    std::swap(a0, a1);
    sweep = norm(a1 - a0);
  }
  QPainterPath lines, heads;
  const QRectF box(corner.x() - r, corner.y() - r, 2 * r, 2 * r);
  lines.arcMoveTo(box, a0 * 180 / std::numbers::pi);
  lines.arcTo(box, a0 * 180 / std::numbers::pi, sweep * 180 / std::numbers::pi);
  auto on = [&](double t) { return corner + QPointF(std::cos(t), -std::sin(t)) * r; };
  auto tangent = [&](double t, double dir) { return QPointF(-std::sin(t), -std::cos(t)) * dir; };
  arrow(heads, on(a0), tangent(a0, -1));
  arrow(heads, on(a0 + sweep), tangent(a0 + sweep, 1));
  // Extension lines along the arms when the arc lies past their ends.
  for (const auto& [arm, t] : {std::pair{a, a0}, std::pair{b, a1}}) {
    const double len = std::hypot(arm.x() - corner.x(), arm.y() - corner.y());
    if (len + 1 < r) {
      lines.moveTo(corner + (arm - corner) / len * (len + 1.5));
      lines.lineTo(on(t) + (on(t) - corner) / r * 2.0);
    }
  }
  const double deg = sweep * 180 / std::numbers::pi;
  QString label = QString::number(deg, 'f', 1);
  if (label.endsWith(QLatin1String(".0"))) label.chop(2);
  auto* l = pathItem(nullptr, scene_, lines, pen(0.25), "DIM");
  auto* h = pathItem(nullptr, scene_, heads, pen(0.1), "DIM", true);
  auto* t = text(nullptr, scene_, label + QStringLiteral("°") + dimSuffix_, on(a0 + sweep / 2) + (on(a0 + sweep / 2) - corner) / r * 3.5,
                 3.5, 0, "DIMTEXT");
  t->setData(kDimIndex, dimIndex_);
  attach(v.group, l);
  attach(v.group, h);
  attach(v.group, t);
}

bool DrawingWindow::addAngleDimension(const QString& view, QPointF corner, QPointF a, QPointF b, QPointF at) {
  for (auto& v : views_)
    if (v.key == view) {
      auto model = [&](QPointF l) { return QPointF(l.x() / v.k + v.cx, -l.y() / v.k + v.cy); };
      UserDim d{view, model(a), model(b), model(at), false, false};
      d.angle = true;
      d.c = model(corner);
      userDims_.push_back(d);
      dimIndex_ = static_cast<int>(userDims_.size()) - 1;
      addAngle(v, corner, a, b, at);
      dimIndex_ = -1;
      return true;
    }
  return false;
}

void DrawingWindow::addDiameter(ViewInfo& v, const ViewInfo::Circle& c, QPointF at) {
  QPointF u = at - c.c;
  const double l = std::hypot(u.x(), u.y());
  if (l < 1e-9) u = QPointF(1, 0);
  else u /= l;
  const QPointF onCircle = c.c + u * c.r;
  QPainterPath lines, heads;
  // An arc gets a radius: from the centre out through the arc.
  lines.moveTo(c.full ? c.c - u * c.r : c.c);
  lines.lineTo(at);
  const double shelf = at.x() >= c.c.x() ? 8 : -8;
  lines.lineTo(at + QPointF(shelf, 0));
  arrow(heads, onCircle, onCircle - at);
  if (c.full) arrow(heads, c.c - u * c.r, -(onCircle - at));
  auto* li = pathItem(nullptr, scene_, lines, pen(0.25), "DIM");
  auto* h = pathItem(nullptr, scene_, heads, pen(0.1), "DIM", true);
  auto* t = text(nullptr, scene_, (c.full ? QStringLiteral("⌀") + formatLength(2 * c.r, v.k) : QStringLiteral("R") + formatLength(c.r, v.k)) + dimSuffix_, at + QPointF(shelf / 2, -2.6), 3.5, 0,
                 "DIMTEXT");
  t->setData(kDimIndex, dimIndex_);
  attach(v.group, li);
  attach(v.group, h);
  attach(v.group, t);
}

std::optional<std::pair<int, QPointF>> DrawingWindow::snapAt(QPointF scenePos, double tol) const {
  std::optional<std::pair<int, QPointF>> best;
  double bestD = tol;
  for (int i = 0; i < static_cast<int>(views_.size()); ++i)
    for (const QPointF& p : views_[i].snaps) {
      const QPointF s = views_[i].group->mapToScene(p);
      const double d = std::hypot(s.x() - scenePos.x(), s.y() - scenePos.y());
      if (d < bestD) {
        bestD = d;
        best = std::make_pair(i, p);
      }
    }
  return best;
}

bool DrawingWindow::addDimension(const QString& view, QPointF a, QPointF b, QPointF at) {
  for (auto& v : views_)
    if (v.key == view) {
      const double k = v.k;
      auto model = [&](QPointF l) { return QPointF(l.x() / k + v.cx, -l.y() / k + v.cy); };
      userDims_.push_back({view, model(a), model(b), model(at), false, false});
      dimIndex_ = static_cast<int>(userDims_.size()) - 1;
      addLinear(v, a, b, at, false);
      dimIndex_ = -1;
      return true;
    }
  return false;
}

bool DrawingWindow::eventFilter(QObject* watched, QEvent* event) {
  if (watched != view_->viewport()) return QMainWindow::eventFilter(watched, event);
  if (event->type() == QEvent::Wheel) {
    auto* w = static_cast<QWheelEvent*>(event);
    const double f = std::pow(1.0015, w->angleDelta().y());
    view_->scale(f, f);
    return true;
  }
  if (event->type() == QEvent::MouseButtonDblClick && tool_ == Tool::Select) {
    // A placed dimension's value: double-click to add a tolerance or text after it.
    auto* m = static_cast<QMouseEvent*>(event);
    const QPointF sp = view_->mapToScene(m->position().toPoint());
    for (QGraphicsItem* it : scene_->items(sp)) {
      const QVariant idx = it->data(kDimIndex);
      if (it->data(kLayer).toString() != QLatin1String("DIMTEXT") || !idx.isValid() || idx.toInt() < 0) continue;
      editDimensionSuffix(idx.toInt());
      return true;
    }
  }
  if (event->type() == QEvent::MouseButtonPress) {
    auto* m = static_cast<QMouseEvent*>(event);
    if (m->button() == Qt::MiddleButton) {
      panFrom_ = m->position();
      panning_ = true;
      return true;
    }
    if (tool_ == Tool::Select && m->button() == Qt::LeftButton) {
      // On a break's zigzag line: drag it along the view to move the break.
      const QPointF sp = view_->mapToScene(m->position().toPoint());
      const double tol = 6 / std::max(view_->transform().m11(), 1e-9);
      for (size_t i = 0; i < views_.size(); ++i) {
        const auto& v = views_[i];
        if (v.breaks.empty() || !v.group) continue;
        const QPointF lp = v.group->mapFromScene(sp);
        if (lp.y() < v.box.top() - 3 || lp.y() > v.box.bottom() + 3) continue;
        for (const auto& br : v.breaks)
          for (const int side : {-1, 1})
            if (std::abs(lp.x() - (br.x + side * br.half)) < tol) {
              breakDragView_ = static_cast<int>(i);
              breakDragSide_ = side;
              breakDragWhich_ = br.source;
              breakDragFrom_ = lp.x();
              view_->viewport()->setCursor(Qt::SizeHorCursor);
              return true;
            }
      }
    }
    if (tool_ == Tool::Select) return false;
    if (m->button() == Qt::RightButton) {
      setTool(tool_);
      return true;
    }
    if (m->button() != Qt::LeftButton) return false;
    const QPointF sp = view_->mapToScene(m->position().toPoint());
    if (tool_ == Tool::Note) {
      bool ok = false;
      const QString t = QInputDialog::getText(this, tr("Note"), tr("Text:"), QLineEdit::Normal, QString(), &ok);
      if (ok && !t.trimmed().isEmpty()) addNote(sp, t.trimmed());
      return true;
    }
    if (tool_ == Tool::SectionLine) {
      if (section_->currentIndex() <= 0) {
        statusBar()->showMessage(tr("Choose a Section A-A first (on the left)."), 4000);
        return true;
      }
      const QString parent = QString::fromLatin1(kSections[section_->currentIndex()].parent);
      for (const auto& v : views_)
        if (v.key == parent && v.group) {
          // A corner or end nearby is snapped to.
          const double tolS = 10 / std::max(view_->transform().m11(), 1e-9);
          QPointF lp = v.group->mapFromScene(sp);
          if (const auto hit = snapAt(sp, tolS); hit && views_[hit->first].key == parent) lp = hit->second;
          placeSectionLine(lp);
          return true;
        }
      statusBar()->showMessage(tr("Show the section's parent view (%1) first.").arg(parent), 4000);
      return true;
    }
    if (tool_ == Tool::Auxiliary) {
      const double tolA = 10 / std::max(view_->transform().m11(), 1e-9);
      const auto hit = snapAt(sp, tolA);
      if (!hit || !dirOf(views_[hit->first].key) || views_[hit->first].key == QLatin1String("iso")) {
        statusBar()->showMessage(tr("Click an end or corner on a front, top or right view."), 4000);
        return true;
      }
      if (!auxFirst_) {
        auxFirst_ = hit;
        statusBar()->showMessage(tr("Now the other end of the edge."), 4000);
        return true;
      }
      const auto first = *auxFirst_;
      auxFirst_.reset();
      if (first.first != hit->first || !addAuxiliary(views_[first.first].key, first.second, hit->second))
        statusBar()->showMessage(tr("Click two different points of one view."), 4000);
      setTool(Tool::Select);
      for (QAction* a : findChildren<QAction*>())
        if (a->text() == tr("Select")) a->setChecked(true);
      return true;
    }
    if (tool_ == Tool::Detail) {
      if (detailCentre_) {
        const auto [vi, c] = *detailCentre_;
        const QString key = views_[vi].key;
        const QPointF edge = views_[vi].group->mapFromScene(sp);
        detailCentre_.reset();
        static const int f[] = {2, 3, 4, 5, 10};
        if (!addDetail(key, c, edge, f[std::clamp(detailScale_->currentIndex(), 0, 4)])) statusBar()->showMessage(tr("Too small."), 4000);
        setTool(Tool::Select);
        for (QAction* a : findChildren<QAction*>())
          if (a->text() == tr("Select")) a->setChecked(true);
        return true;
      }
      for (int i = 0; i < static_cast<int>(views_.size()); ++i) {
        const auto& v = views_[i];
        if (!dirOf(v.key) || v.key == QLatin1String("iso")) continue;
        const QPointF l = v.group->mapFromScene(sp);
        if (v.box.adjusted(-5, -5, 5, 5).contains(l)) {
          detailCentre_ = std::make_pair(i, l);
          statusBar()->showMessage(tr("Now click how far the detail reaches."), 4000);
          return true;
        }
      }
      statusBar()->showMessage(tr("Click inside a front, top or right view."), 4000);
      return true;
    }
    const double tol = 10 / std::max(view_->transform().m11(), 1e-9);
    // Placing: the last click says where the dimension goes.
    if (pendingCircle_) {
      auto& v = views_[pendingCircle_->first];
      const auto c = v.circles[pendingCircle_->second];
      const QPointF at = v.group->mapFromScene(sp);
      const double k = v.k;
      auto model = [&](QPointF l) { return QPointF(l.x() / k + v.cx, -l.y() / k + v.cy); };
      userDims_.push_back({v.key, model(c.c), model(c.c), model(at), false, true});
      dimIndex_ = static_cast<int>(userDims_.size()) - 1;
      addDiameter(v, c, at);
      dimIndex_ = -1;
      setTool(Tool::Dimension);
      return true;
    }
    if (tool_ == Tool::Angle && picks_.size() == 3) {
      auto& v = views_[picks_[0].first];
      const QPointF at = v.group->mapFromScene(sp);
      addAngleDimension(v.key, picks_[0].second, picks_[1].second, picks_[2].second, at);
      setTool(Tool::Angle);
      return true;
    }
    if (tool_ == Tool::Dimension && picks_.size() == 2) {
      auto& v = views_[picks_[0].first];
      const QPointF at = v.group->mapFromScene(sp);
      const bool aligned = m->modifiers() & Qt::ShiftModifier;
      const double k = v.k;
      auto model = [&](QPointF l) { return QPointF(l.x() / k + v.cx, -l.y() / k + v.cy); };
      userDims_.push_back({v.key, model(picks_[0].second), model(picks_[1].second), model(at), aligned, false});
      dimIndex_ = static_cast<int>(userDims_.size()) - 1;
      addLinear(v, picks_[0].second, picks_[1].second, at, aligned);
      dimIndex_ = -1;
      setTool(Tool::Dimension);
      return true;
    }
    if (const auto snap = snapAt(sp, tol)) {
      if (!picks_.empty() && picks_[0].first != snap->first) {
        statusBar()->showMessage(tr("Pick both points in the same view."), 4000);
        return true;
      }
      picks_.push_back(*snap);
      if (tool_ == Tool::Angle)
        statusBar()->showMessage(picks_.size() == 1   ? tr("Now a point on the first arm.")
                                 : picks_.size() == 2 ? tr("Now a point on the second arm.")
                                                      : tr("Click where the arc goes."),
                                 4000);
      else
        statusBar()->showMessage(picks_.size() == 1 ? tr("Now the second point.") : tr("Click where the dimension goes."),
                                 4000);
      return true;
    }
    if (picks_.empty() && tool_ == Tool::Dimension)
      for (int i = 0; i < static_cast<int>(views_.size()); ++i) {
        const QPointF l = views_[i].group->mapFromScene(sp);
        for (int c = 0; c < static_cast<int>(views_[i].circles.size()); ++c) {
          const auto& ci = views_[i].circles[c];
          if (std::abs(std::hypot(l.x() - ci.c.x(), l.y() - ci.c.y()) - ci.r) < tol) {
            pendingCircle_ = std::make_pair(i, c);
            statusBar()->showMessage(tr("Click where the diameter goes."), 4000);
            return true;
          }
        }
      }
    return true;
  }
  if (breakDragView_ >= 0 && (event->type() == QEvent::MouseMove || event->type() == QEvent::MouseButtonRelease)) {
    if (event->type() == QEvent::MouseMove) return true;
    auto* m = static_cast<QMouseEvent*>(event);
    const int vi = breakDragView_;
    breakDragView_ = -1;
    view_->viewport()->unsetCursor();
    if (vi < static_cast<int>(views_.size()) && views_[vi].group) {
      const double dx = views_[vi].group->mapFromScene(view_->mapToScene(m->position().toPoint())).x() - breakDragFrom_;
      dragBreak(views_[vi].key, breakDragSide_, dx, breakDragWhich_);
    }
    return true;
  }
  if (event->type() == QEvent::MouseMove && panning_) {
    auto* m = static_cast<QMouseEvent*>(event);
    const QPointF d = m->position() - panFrom_;
    panFrom_ = m->position();
    view_->horizontalScrollBar()->setValue(view_->horizontalScrollBar()->value() - static_cast<int>(d.x()));
    view_->verticalScrollBar()->setValue(view_->verticalScrollBar()->value() - static_cast<int>(d.y()));
    return true;
  }
  if (event->type() == QEvent::MouseButtonRelease && panning_) {
    panning_ = false;
    return true;
  }
  return false;
}

void DrawingWindow::keyPressEvent(QKeyEvent* e) {
  if (e->key() == Qt::Key_Escape) {
    setTool(Tool::Select);
    for (QAction* a : findChildren<QAction*>())
      if (a->text() == tr("Select")) a->setChecked(true);
    return;
  }
  QMainWindow::keyPressEvent(e);
}

bool DrawingWindow::exportPdf(const QString& path) {
  // Every sheet, a page each (in its own size), starting with the first.
  const int shown = current_;
  const auto selected = scene_->selectedItems();
  scene_->clearSelection();
  if (sheetCount() > 1) setCurrentSheet(0);
  QSizeF s = sheetSize();
  QPdfWriter w(path);
  w.setPageSize(QPageSize(s, QPageSize::Millimeter));
  w.setPageMargins(QMarginsF(0, 0, 0, 0));
  w.setResolution(600);
  w.setTitle(title_->text());
  w.setCreator(QStringLiteral("Tessera"));
  QPainter p;
  if (!p.begin(&w)) return false;
  for (int i = 0; i < sheetCount(); ++i) {
    if (i > 0) {
      setCurrentSheet(i);
      s = sheetSize();
      w.setPageSize(QPageSize(s, QPageSize::Millimeter));
      w.newPage();
    }
    scene_->clearSelection();
    scene_->render(&p, QRectF(0, 0, w.width(), w.height()), QRectF(QPointF(), s));
  }
  p.end();
  setCurrentSheet(shown);
  for (QGraphicsItem* it : selected) it->setSelected(true);
  return QFile(path).size() > 0;
}

bool DrawingWindow::exportDxf(const QString& path) {
  QFile f(path);
  if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) return false;
  QTextStream o(&f);
  o.setRealNumberPrecision(9);
  const double H = sheetSize().height();
  auto pair = [&](int code, const QString& v) { o << code << '\n' << v << '\n'; };
  auto num = [&](int code, double v) { o << code << '\n' << QString::number(v, 'f', 6) << '\n'; };
  // R12 with layers and a dashed line type for hidden lines; millimetres.
  pair(0, QStringLiteral("SECTION"));
  pair(2, QStringLiteral("HEADER"));
  pair(9, QStringLiteral("$ACADVER"));
  pair(1, QStringLiteral("AC1009"));
  pair(9, QStringLiteral("$INSUNITS"));
  pair(70, QStringLiteral("4"));
  pair(0, QStringLiteral("ENDSEC"));
  pair(0, QStringLiteral("SECTION"));
  pair(2, QStringLiteral("TABLES"));
  pair(0, QStringLiteral("TABLE"));
  pair(2, QStringLiteral("LTYPE"));
  pair(70, QStringLiteral("2"));
  pair(0, QStringLiteral("LTYPE"));
  pair(2, QStringLiteral("CONTINUOUS"));
  pair(70, QStringLiteral("0"));
  pair(3, QStringLiteral("Solid line"));
  pair(72, QStringLiteral("65"));
  pair(73, QStringLiteral("0"));
  num(40, 0);
  pair(0, QStringLiteral("LTYPE"));
  pair(2, QStringLiteral("DASHED"));
  pair(70, QStringLiteral("0"));
  pair(3, QStringLiteral("Dashed __ __ __"));
  pair(72, QStringLiteral("65"));
  pair(73, QStringLiteral("2"));
  num(40, 4.5);
  num(49, 3.0);
  num(49, -1.5);
  pair(0, QStringLiteral("ENDTAB"));
  const std::vector<std::tuple<QString, int, QString>> layers = {
      {QStringLiteral("VISIBLE"), 7, QStringLiteral("CONTINUOUS")}, {QStringLiteral("HIDDEN"), 8, QStringLiteral("DASHED")},
      {QStringLiteral("TANGENT"), 9, QStringLiteral("CONTINUOUS")}, {QStringLiteral("DIM"), 5, QStringLiteral("CONTINUOUS")},
      {QStringLiteral("FRAME"), 7, QStringLiteral("CONTINUOUS")},   {QStringLiteral("TEXT"), 7, QStringLiteral("CONTINUOUS")},
      {QStringLiteral("HATCH"), 8, QStringLiteral("CONTINUOUS")},   {QStringLiteral("CUTLINE"), 1, QStringLiteral("CONTINUOUS")},
      {QStringLiteral("CENTER"), 3, QStringLiteral("CONTINUOUS")}};
  pair(0, QStringLiteral("TABLE"));
  pair(2, QStringLiteral("LAYER"));
  pair(70, QString::number(layers.size()));
  for (const auto& [name, color, lt] : layers) {
    pair(0, QStringLiteral("LAYER"));
    pair(2, name);
    pair(70, QStringLiteral("0"));
    pair(62, QString::number(color));
    pair(6, lt);
  }
  pair(0, QStringLiteral("ENDTAB"));
  pair(0, QStringLiteral("ENDSEC"));
  pair(0, QStringLiteral("SECTION"));
  pair(2, QStringLiteral("ENTITIES"));
  for (QGraphicsItem* it : scene_->items(Qt::AscendingOrder)) {
    QString layer = it->data(kLayer).toString();
    if (layer == QLatin1String("DIMTEXT")) layer = QStringLiteral("DIM");
    if (layer.isEmpty() || layer == QLatin1String("SHEET") || layer == QLatin1String("VIEW")) continue;
    if (auto* t = dynamic_cast<QGraphicsSimpleTextItem*>(it)) {
      const QPointF c = t->mapToScene(t->boundingRect().center());
      pair(0, QStringLiteral("TEXT"));
      pair(8, layer);
      num(10, c.x());
      num(20, H - c.y());
      num(30, 0);
      num(40, t->data(kTextH).toDouble());
      // DXF's own codes for the symbols CAD programs expect: plus/minus, degree, diameter.
      QString txt = t->text();
      txt.replace(QStringLiteral("±"), QStringLiteral("%%p"))
          .replace(QStringLiteral("°"), QStringLiteral("%%d"))
          .replace(QStringLiteral("⌀"), QStringLiteral("%%c"));
      pair(1, txt);
      num(50, -t->rotation());
      pair(72, QStringLiteral("1"));
      pair(73, QStringLiteral("2"));
      num(11, c.x());
      num(21, H - c.y());
      num(31, 0);
      continue;
    }
    auto* pi = dynamic_cast<QGraphicsPathItem*>(it);
    if (!pi) continue;
    if (pi->data(kCircle).toBool()) {
      const QPointF c = pi->mapToScene(QPointF(pi->data(kCx).toDouble(), pi->data(kCy).toDouble()));
      const double r = pi->data(kR).toDouble();
      const double a0 = pi->data(kA0).toDouble(), a1 = pi->data(kA1).toDouble();
      if (std::abs(a1 - a0) >= 2 * std::numbers::pi - 1e-6) {
        pair(0, QStringLiteral("CIRCLE"));
        pair(8, layer);
        num(10, c.x());
        num(20, H - c.y());
        num(30, 0);
        num(40, r);
      } else {
        auto deg = [](double a) {
          double d = std::fmod(a * 180 / std::numbers::pi, 360.0);
          return d < 0 ? d + 360 : d;
        };
        pair(0, QStringLiteral("ARC"));
        pair(8, layer);
        num(10, c.x());
        num(20, H - c.y());
        num(30, 0);
        num(40, r);
        num(50, deg(a0));
        num(51, deg(a1));
      }
      continue;
    }
    for (const QPolygonF& poly : pi->path().toSubpathPolygons(pi->sceneTransform()))
      for (int i = 1; i < poly.size(); ++i) {
        pair(0, QStringLiteral("LINE"));
        pair(8, layer);
        num(10, poly[i - 1].x());
        num(20, H - poly[i - 1].y());
        num(30, 0);
        num(11, poly[i].x());
        num(21, H - poly[i].y());
        num(31, 0);
      }
  }
  pair(0, QStringLiteral("ENDSEC"));
  pair(0, QStringLiteral("EOF"));
  return o.status() == QTextStream::Ok;
}

}  // namespace tsr::app
