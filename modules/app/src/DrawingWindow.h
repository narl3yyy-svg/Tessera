#pragma once
// The Drawing workspace: 2D drawings of the design on a sheet. Standard views
// (front, top, right, isometric) are exact hidden-line projections laid out
// in third or first angle, with a border, a title block and dimensions, and
// are exported as PDF or DXF.
#include "tsr/kernel/Kernel.h"

#include <QMainWindow>
#include <QPointF>

#include <map>
#include <optional>
#include <vector>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QGraphicsItemGroup;
class QGraphicsScene;
class QGraphicsView;
class QLineEdit;
class QLabel;
class QKeyEvent;
class QCloseEvent;
class QTabBar;
class QSpinBox;

namespace tsr::app {

class DrawingWindow : public QMainWindow {
  Q_OBJECT
public:
  struct Source {
    QString name;
    TopoDS_Shape shape;
    QString component;   // the component it belongs to (empty: none)
    QString material;    // its physical material (empty: none)
  };
  // `unit`: the design's length unit ("mm", "cm", "in", "m").
  DrawingWindow(std::vector<Source> bodies, const QString& title, const QString& unit, QWidget* parent = nullptr);

  // For tests and scripts.
  bool exportPdf(const QString& path);
  bool exportDxf(const QString& path);
  double scale() const { return scale_; }
  int viewCount() const;
  // Break: on or off; a view's drawn width (sheet mm) shows its effect.
  void setBreak(bool on);
  void setBreakKeep(int start, int end);   // % of the length kept at each end
  // A break line dragged along the view (side -1: the start's line, +1:
  // the end's) by dx sheet mm; false if the view has no break.
  bool dragBreak(const QString& key, int side, double dx, int which = -1);
  // Further breaks: "a-b" ranges of the length (%) also left out.
  void setMoreBreaks(const QString& ranges);
  QString moreBreaks() const;
  int breakCount(const QString& key) const;   // breaks drawn in that view
  int breakKeep() const;
  int breakKeepEnd() const;
  double viewWidth(const QString& key) const;
  // Where a view sits on the sheet (its centre), and a drag of it as the
  // mouse would (projected views keep in line with the Front view).
  QPointF viewPos(const QString& key) const;
  // How a section shows a material: "steel", "brass", "plastic" or "" (plain lines).
  static QString hatchFamily(const QString& material);
  void setHoleNotes(bool on);
  QStringList holeNotes() const;   // the notes' texts on this sheet
  // Hole table: every hole seen square on in one view tagged (A1, A2, B1 ...:
  // a letter per size) and listed above the title block with its X and Y from
  // the view's lower-left corner and its diameter.
  void setHoleTable(bool on);
  QStringList holeTableRows() const { return holeRows_; }   // "A1 | 10 | 5 | ⌀6"
  void moveViewForTest(const QString& key, const QPointF& by);
  int dimensionCount() const;
  // Adds a dimension between two points of a view (sheet mm), placed through `at`.
  bool addDimension(const QString& view, QPointF a, QPointF b, QPointF at);
  // An angle dimension: the corner and a point on each arm (sheet mm, view
  // group coordinates), its arc through `at`.
  bool addAngleDimension(const QString& view, QPointF corner, QPointF a, QPointF b, QPointF at);
  // Section A-A: 0 none, 1 vertical cut on Front (seen from the right),
  // 2 horizontal cut on Front (seen from above), 3 horizontal cut on Top
  // (seen from the front); `offset` (cm) from the model's middle.
  void setSection(int kind, double offset);
  // Section Line: the cut moved to where `at` (group coordinates, sheet mm)
  // is on the section's parent view. False without a section or that view.
  bool placeSectionLine(QPointF at);
  double sectionOffset() const;   // cm from the model's middle
  void setHalfSection(bool on);
  // Detail B of a view: a circle round `centre` (view group coordinates,
  // sheet mm) reaching `edge`, drawn `factor` times larger.
  bool addDetail(const QString& view, QPointF centre, QPointF edge, int factor = 2);
  void setDetailRectangular(bool on);   // Detail B's boundary a rectangle (else a circle)
  bool detailRectangular() const;
  // An auxiliary view of `view`, square to the line through a and b (view
  // group coordinates, sheet mm).
  bool addAuxiliary(const QString& view, QPointF a, QPointF b);
  // Everything about the drawing that is kept with the design, as JSON, and
  // put back (the views are made again from the bodies).
  QString state() const;
  void restore(const QString& json);
  // A tolerance or text after hand-placed dimension `index`'s value.
  void setDimensionSuffix(int index, const QString& suffix);
  QStringList dimensionTexts() const;
  // A note: text on the sheet at `at` (sheet mm), kept with the drawing.
  void addNote(QPointF at, const QString& text);
  // Parts list rows drawn (one per component).
  int partsListRows() const { return partRows_; }
  // Their quantities, in row order.
  std::vector<int> partsListQuantities() const {
    std::vector<int> q;
    for (const auto& g : partGroups()) q.push_back(static_cast<int>(g.size()));
    return q;
  }
  // Hatch lines drawn in the section view.
  int hatchCount() const;
  int hatchDirections() const;
  int layerItemCount(const QString& layer) const;   // items drawn on a DXF layer (HIDDEN, VISIBLE ...)   // how many directions the hatch lines run in
  // Centre marks drawn (one per whole circle seen square on).
  int centreMarkCount() const;
  // Symbols drawn from notes "surface:<value>" and "weld:<size>[|<tail>]".
  int finishSymbolCount() const { return finishSymbols_; }
  int weldSymbolCount() const { return weldSymbols_; }
  // Its name in the design ("Drawing1"), shown in the window title.
  QString drawingName() const { return name_; }
  void setDrawingName(const QString& name);
  // Base view: 0 Front, 1 Back, 2 Left, 3 Right, 4 Top, 5 Bottom.
  void setBaseView(int index);
  // A standard view's size on the model (mm), as projected now.
  QSizeF viewSize(const QString& key) {
    const auto& p = projection(key);
    return {(p.box[2] - p.box[0]) * 10, (p.box[3] - p.box[1]) * 10};
  }
  // Sheets: each has its own size, views, dimensions and notes. A new sheet
  // starts with the current one's settings and title block, no dimensions.
  int sheetCount() const { return static_cast<int>(sheets_.size()); }
  int currentSheet() const { return current_; }
  void addSheet();
  void setCurrentSheet(int index);
  bool removeSheet(int index);

signals:
  void closing(const QString& state);

protected:
  void closeEvent(QCloseEvent* e) override;
  bool eventFilter(QObject* watched, QEvent* event) override;
  void keyPressEvent(QKeyEvent* e) override;

private:
  enum class Tool { Select, Dimension, Detail, Angle, Note, Auxiliary, SectionLine };
  // An auxiliary view: seen square to a line of another view (two points on
  // it, that view's plane cm), showing slanted faces in their true shape.
  struct Aux {
    QString parent;
    QPointF a, b;
  };
  std::vector<Aux> auxes_;   // up to two: views "aux" and "aux2"
  const Aux* auxOf(const QString& key) const {
    const size_t i = key == QLatin1String("aux") ? 0 : key == QLatin1String("aux2") ? 1 : 99;
    return i < auxes_.size() ? &auxes_[i] : nullptr;
  }
  std::optional<std::pair<int, QPointF>> auxFirst_;   // the tool's first click
  struct ViewInfo {
    QString key;                 // "front", "top", "right", "iso"
    QGraphicsItemGroup* group = nullptr;
    std::vector<QPointF> snaps;  // ends and circle centres, group coordinates
    struct Circle {
      QPointF c;
      double r;
      bool full = true;   // a whole circle (diameter); else an arc (radius)
    };
    std::vector<Circle> circles;
    QRectF box;                  // the drawn geometry, group coordinates
    double cx = 0, cy = 0;       // the view-plane point (cm) at the group's origin
    double k = 10;               // sheet mm per model cm in this view
    struct Gap {
      double x = 0, gap = 0, half = 0;   // a break: its x, the length left out there, half the drawn gap (sheet mm)
      int source = -1;                   // -1: the first break (the keep boxes); else that "More breaks" range
    };
    std::vector<Gap> breaks;
    double breakLen = 0;                 // the whole length unbroken (sheet mm)
  };
  // A detail view: part of another view, enlarged, inside a circle.
  struct Detail {
    QString parent;
    QPointF c;        // centre, the parent's view-plane cm
    double r = 0;     // radius, cm (a rectangle's: half its side)
    int factor = 2;
    bool square = false;   // a rectangular boundary, not a circle
  };
  struct Clip {
    double cx, cy, r;   // model cm
    bool square = false;
  };
  // A dimension placed by hand, in view-plane cm, so it survives a rebuild.
  struct UserDim {
    QString view;
    QPointF a, b, at;
    bool aligned = false;
    bool diameter = false;   // a: the circle's centre
    bool angle = false;      // c: the corner; a, b: a point on each arm
    QPointF c;
    QString suffix;          // after the value: a tolerance (" ±0.1") or text
  };
  int dimIndex_ = -1;        // the hand-placed dimension being drawn (its texts know it)
  QString dimSuffix_;
  void editDimensionSuffix(int index);

  void rebuild();
  QString sheetState() const;            // the sheet shown
  void restoreSheet(const QString& json);
  void refreshTabs();
  std::vector<QString> sheets_{QString()};   // each sheet's state (the shown one is current in the widgets)
  int current_ = 0;
  QTabBar* tabs_ = nullptr;
  QSizeF sheetSize() const;
  void drawFrame();
  void alignProjectedViews();
  QGraphicsItemGroup* drawView(const QString& key, const kernel::Projection2D& p, QPointF centre, ViewInfo& info,
                               double factor = 1, std::optional<Clip> clip = std::nullopt);
  void drawSectionLine(const ViewInfo& parent);
  void drawDetailCircle(const ViewInfo& parent);
  void addLinear(ViewInfo& v, QPointF a, QPointF b, QPointF at, bool aligned);
  void addDiameter(ViewInfo& v, const ViewInfo::Circle& c, QPointF at);
  void addAngle(ViewInfo& v, QPointF corner, QPointF a, QPointF b, QPointF at);
  QString formatLength(double paperMm, double k = 0) const;
  double unitCm() const;   // one design unit in cm
  const kernel::Projection2D& projection(const QString& key);
  std::optional<std::pair<int, QPointF>> snapAt(QPointF scenePos, double tol) const;
  void setTool(Tool t);

  std::vector<Source> bodies_;
  QString unit_;
  std::map<QString, kernel::Projection2D> projections_;
  std::vector<ViewInfo> views_;
  double scale_ = 1;

  QGraphicsScene* scene_ = nullptr;
  QGraphicsView* view_ = nullptr;
  QComboBox* sheet_ = nullptr;
  QComboBox* scaleBox_ = nullptr;
  QComboBox* angle_ = nullptr;
  // Base view: which side of the model the Front view shows (the model is
  // turned so that side faces front; the other views follow).
  QComboBox* base_ = nullptr;
  std::vector<TopoDS_Shape> originals_;
  QString name_, designTitle_;
  void applyBaseView();
  QCheckBox *front_ = nullptr, *top_ = nullptr, *right_ = nullptr, *iso_ = nullptr;
  QCheckBox* isoHidden_ = nullptr;   // hidden lines in the isometric view too
  QCheckBox *hidden_ = nullptr, *tangent_ = nullptr, *dims_ = nullptr, *centres_ = nullptr, *parts_ = nullptr;
  QCheckBox* holeNotes_ = nullptr;   // "2× ⌀6.00" notes on the holes
  QCheckBox* holeTable_ = nullptr;   // the hole table and its tags
  QStringList holeRows_;
  void drawHoleTable();
  // Break: the middle of the Front and Top views left out (long parts).
  QCheckBox* break_ = nullptr;
  QSpinBox* breakKeep_ = nullptr;      // % of the length kept at the start (left)
  QSpinBox* breakKeepEnd_ = nullptr;   // ... and at the end (right): the break placed by hand
  int breakDragView_ = -1, breakDragSide_ = 0;   // a break line being dragged on the sheet
  int breakDragWhich_ = -1;                      // ... which break (-1: the keep boxes' one)
  double breakDragFrom_ = 0;                     // where (view x, sheet mm) the drag started
  struct Break {
    double at = 0;        // view-plane x (cm) of the gap's middle, after the break
    double removed = 0;   // model length left out (cm)
    int source = -1;      // -1: the keep boxes' break; else its "More breaks" range
  };
  std::map<QString, std::vector<Break>> breaks_;
  double breakLength_ = 0;   // the broken views' length unbroken (cm), for dragging
  QLineEdit* moreBreaks_ = nullptr;   // further stretches left out: "75-90, ..." (% of the length)
  // The stretches left out (fractions of the length, in order), each with its source.
  struct Range {
    double from, to;
    int source;
  };
  std::vector<Range> breakRanges() const;
  int partRows_ = 0;
  int finishSymbols_ = 0, weldSymbols_ = 0;
  void drawPartsList();
  // The parts list's rows: the components, identical ones together.
  std::vector<std::vector<QString>> partGroups() const;
  QComboBox* section_ = nullptr;
  QDoubleSpinBox* sectionAt_ = nullptr;
  QCheckBox* sectionHalf_ = nullptr;   // a half section: only the right half cut away
  QComboBox* detailScale_ = nullptr;
  QComboBox* detailShape_ = nullptr;   // Detail B's boundary: Circle or Rectangle
  std::optional<Detail> detail_;
  kernel::Vec3 sectionPoint_{};   // a point of the cutting plane (cm)
  std::optional<std::pair<int, QPointF>> detailCentre_;   // detail tool: (view, group point)
  QLineEdit *title_ = nullptr, *number_ = nullptr, *author_ = nullptr;
  QLabel* hint_ = nullptr;

  Tool tool_ = Tool::Select;
  std::vector<std::pair<int, QPointF>> picks_;   // dimension tool: (view, group point)
  std::optional<std::pair<int, int>> pendingCircle_;   // (view, circle) waiting to be placed
  std::vector<UserDim> userDims_;
  struct Note {
    QPointF at;   // sheet mm
    QString text;
  };
  std::vector<Note> notes_;
  bool panning_ = false;
  QPointF panFrom_;
};

}  // namespace tsr::app
