#pragma once
#include <TopoDS_Shape.hxx>
// Sketch mode: draws, constrains and dimensions one sketch in the 3D view.
//
// The editor works on its own copy of the sketch and only touches the
// document on Finish (one undo step: create the sketch feature, or change an
// existing one so the timeline replays). Inside sketch mode it keeps its own
// undo history.
#include "Viewport.h"

#include <BRepAdaptor_Curve.hxx>
#include <TopoDS_Edge.hxx>

#include "tsr/doc/Session.h"
#include "tsr/sketch/Sketch.h"
#include "tsr/sketch/SketchGeometry.h"

#include <AIS_InteractiveObject.hxx>
#include <Quantity_Color.hxx>

#include <QObject>
#include <QPointer>
#include <QString>

#include "tsr/core/Units.h"

#include <array>
#include <map>
#include <optional>
#include <vector>

class QLineEdit;

namespace tsr::app {

class SketchEditor final : public QObject, public ViewInteractor {
  Q_OBJECT
public:
  enum class Tool {
    Select, Line, Rectangle, Circle, Arc, Point, Dimension,
    Coincident, HorizontalVertical, Parallel, Perpendicular, Equal, Tangent, Fix, Midpoint, Concentric,
    CenterRectangle, Polygon, Slot, Trim, Collinear, Symmetry,
    Spline, Fillet, Offset, Chamfer, Extend, Mirror, Project,
    ThreePointRectangle, TwoPointCircle, ThreePointCircle, ThreePointArc,
    TwoTangentCircle, ThreeTangentCircle, OverallSlot, ArcSlot, Ellipse, Text,
    RectPattern, CircPattern, MoveCopy, SketchScale, Break, Intersect, TangentArc, ControlSpline, Conic, TextOnPath,
    CircumscribedPolygon, EdgePolygon, Curvature, ProjectSurface,
    Include3D, MidpointLine,
  };

  // featureId < 0: a new sketch named `name`.
  SketchEditor(doc::Session& session, Viewport* viewport, const QString& name, const QString& plane, double offset,
               int featureId, const sketch::Sketch& initial, QObject* parent = nullptr);
  ~SketchEditor() override;

  QString name() const { return name_; }
  const sketch::Sketch& sketch() const { return sk_; }
  const sketch::SolveResult& status() const { return res_; }
  const gp_Ax3& frame() const { return frame_; }

  void setTool(Tool t);
  // Space: the last drawing tool again (after Esc went back to selecting).
  void repeatLastTool() { setTool(lastTool_); }
  Tool tool() const { return tool_; }
  void setConstruction(bool on) {
    construction_ = on;
    if (!on) centerline_ = false;
    emit changed();
  }
  // Centerline linetype: lines drawn from now on are centre lines (dash-dot
  // construction lines); with lines selected, those are switched instead.
  void setCenterline(bool on);
  bool centerline() const { return centerline_; }
  bool toggleSelectedCenterline();

  // What the canvas shows (Sketch Palette > Options).
  struct Display {
    bool profiles = true;       // closed regions shaded
    bool points = true;
    bool dimensions = true;
    bool constraints = true;    // constraint glyphs
    bool construction = true;   // construction curves
    bool projected = true;      // geometry projected from bodies
  };
  const Display& display() const { return display_; }
  void setDisplay(const Display& d);
  void keepPalette();   // the palette's settings into the sketch (saved with it)
  bool construction() const { return construction_; }

  // Sketch Chamfer's type (Sketch Palette > Feature Options): the same
  // distance on both curves, a distance and an angle from the first curve,
  // or a distance on each. Flip swaps which curve is first.
  enum class ChamferType { Equal, DistanceAngle, TwoDistances };
  ChamferType chamferType() const { return chamferType_; }
  void setChamferType(ChamferType t);
  bool chamferFlipped() const { return chamferFlip_; }
  void flipChamfer();
  // Project, Intersect and Include 3D Geometry (Sketch Palette > Feature
  // Options): Projection Link on, the copies follow the body they came from
  // when it changes; off, they stay where they were made.
  bool projectionLink() const { return projectionLink_; }
  void setProjectionLink(bool on) { projectionLink_ = on; }
  // Offset's Chain Selection: the whole connected chain (on), or the
  // clicked curve alone.
  bool offsetChain() const { return offsetChain_; }
  void setOffsetChain(bool on) { offsetChain_ = on; }

  void undo();
  void redo();
  bool canUndo() const { return !undo_.empty(); }
  bool canRedo() const { return !redo_.empty(); }
  void deleteSelection();
  // X / Normal-Construction with curves selected: flips those curves between
  // normal and construction. False when no curve is selected.
  bool toggleSelectedConstruction();
  QStringList parameterNames() const;   // user parameters, for value suggestions
  // Right-click: selects what is under the widget position if nothing
  // selected is there (so the menu acts on it). True if anything is selected.
  bool selectAt(const QPointF& widgetPos);
  bool hasSelection() const { return !selection_.empty(); }
  // Whether a constraint tool can act on the current selection (the ribbon
  // greys out the ones that cannot).
  bool toolApplies(Tool t) const;
  // Ctrl+A: every curve of the sketch selected (with the Select tool).
  int selectAllCurves();
  // Selection sets: the selected curves (entity indices), and those curves
  // selected again (with the Select tool; returns how many there were).
  std::vector<int> selectedCurves() const;
  int selectCurves(const std::vector<int>& curves);
  // A curve's lasting tag (given now if it has none), and the curve of a tag
  // (-1: deleted since).
  int curveTag(int curve) { return sk_.tagEntity(curve); }
  int curveOfTag(int tag) const { return sk_.entityByTag(tag); }
  bool curveTagIssued(int tag) const { return tag > 0 && tag <= sk_.nextTag; }
  void selectPoint(int point);   // that point alone selected (Select tool)
  // Ctrl+C / Ctrl+V in the sketch: the selected curves copied, then a copy
  // put down centred on the cursor (and selected). Returns how many.
  int copySelection();
  int pasteAtCursor();
  // Esc: abandons the current drawing step, then the tool.
  // 3D Sketch (Sketch Palette): clicks snap to body corners anywhere in
  // space, so curves can leave the plane; double-click a point to set its height.
  void set3D(bool on);
  bool is3D() const { return sketch3d_; }
  // 3D Sketch: the one point selected (none: -1), where it is in space, and
  // moving it there (the move triad); `step` starts a new undo step.
  int selectedPoint3D() const;
  gp_Pnt pointInSpace(int point) const;
  void movePointTo(int point, const gp_Pnt& world, bool step);
  void escape();
  // Enter: finishes a spline being drawn (Esc throws it away).
  void commitCurve();

  // Adds a constraint if it keeps the sketch solvable; empty or an error.
  std::string constrain(const sketch::Constraint& c);

  // Commits to the document. Returns empty on success, else the error (the
  // editor stays open).
  std::string finish();

  // For scripted tests: a left click at sketch coordinates (cm), and typing a
  // value into the open dimension box.
  void clickAt(double x, double y);
  bool submitValue(const QString& text);
  void hoverAt(double x, double y) {   // as if the cursor moved there (tests, screenshots)
    cursorX_ = x;
    cursorY_ = y;
    updatePreview(x, y);
  }

  // ViewInteractor
  void mousePress(QMouseEvent* e) override;
  void mouseMove(QMouseEvent* e) override;
  void mouseRelease(QMouseEvent* e) override;
  void mouseDoubleClick(QMouseEvent* e) override;
  bool keyPress(QKeyEvent* e) override;
  bool eventFilter(QObject* watched, QEvent* e) override;

  // Typing a value while drawing (like the on-canvas input): a length for a
  // line, a diameter for a circle, "w x h" for a rectangle. For tests too.
  bool typeValue(const QString& text);

signals:
  void changed();
  void toolChanged();
  void redrawn();   // after the canvas is redrawn (the selection may have changed)
  void message(const QString& text);

private:
  struct Hit {
    enum Kind { None, Point, Entity, Label } kind = None;
    int index = -1;
  };
  TopoDS_Shape surfaceFaces_;   // Project to Surface: the faces picked so far
  int projectMode_ = 0;         // Project to Surface: 0 sketch normal, 1-3 along X/Y/Z, 4 closest point (Tab cycles), 5 along an edge (Alt+click)
  gp_Dir projectEdgeDir_;       // Project to Surface: the edge's direction (mode 5)
  void projectSurfacePick(double x, double y, const QPointF& widgetPos);
  bool projectToSurfaceNow(bool closest = false);   // closest: to the nearest point of the faces
  void cycleProjectDirection();   // Tab in Project to Surface: normal, X, Y, Z, closest point
  int projectMode() const { return projectMode_; }
  bool sketch3d_ = false;
  std::optional<std::array<double, 3>> snap3d_;   // this click: a body corner (x, y, height)
  void press2d(double x, double y, Qt::KeyboardModifiers mods, const QPointF& widgetPos);
  void press3d(double x, double y, Qt::KeyboardModifiers mods);
  std::optional<std::array<double, 3>> bodyCornerNear(const QPointF& widgetPos) const;
  struct Pick {
    Hit hit;
    double x = 0, y = 0;
    int handle = -1;       // constraint tools: this fit point's tangent handle of spline hit.index
    int onEntity = -1;     // lands on this curve: a point-on-curve constraint is added
    int midpointOf = -1;   // at this line's midpoint: a midpoint constraint is added
    int perpendicularTo = -1;   // the new line is perpendicular to this line
    int tangentTo = -1;         // the new line is tangent to this arc (or continues this line)
    int parallelTo = -1;        // the new line is parallel to this line
    int bodyArc = -1;           // on this curved body edge: it is projected too
    bool bodyPoint = false;     // on body geometry: the point is projected (fixed)
    int bodySegment = -1;       // on this straight body edge: the edge is projected too
    bool onXAxis = false;       // on the sketch's X axis (lined up with the origin): kept there
    bool onYAxis = false;       // on the sketch's Y axis
    double z = 0;               // 3D Sketch: height above the plane (a body corner off it)
  };

  // Where the cursor snaps while drawing, like the familiar sketcher:
  // existing points, line midpoints, body vertices and edges lying in the
  // sketch plane, curves, horizontal/vertical from the previous point,
  // alignment with other points, then the grid.
  struct Snap {
    enum Kind { Free, Point, Midpoint, OnCurve, BodyVertex, BodyEdge, Grid } kind = Free;
    double x = 0, y = 0;
    int point = -1;
    int entity = -1;
    bool horizontal = false, vertical = false;   // H/V from the previous point
    bool perpendicular = false, tangent = false; // to the curve the line starts from
    bool parallel = false;                       // to `reference`, a line elsewhere
    int reference = -1;                          // that curve
    int bodySegment = -1;                        // BodyEdge: which straight body edge
    int bodyArc = -1;                            // BodyEdge: which curved body edge
    int alignX = -1, alignY = -1;                // lined up with these points
    double fromX = 0, fromY = 0;                 // the previous point (for H/V guides)
  };
  Snap snapAt(double x, double y, int exclude = -1) const;
  void showSnap(const Snap& s);
  // Body geometry lying in the sketch plane (sketch coordinates).
  struct PlaneEdges {
    std::vector<std::pair<double, double>> vertices;
    std::vector<std::array<double, 4>> segments;          // x1, y1, x2, y2
    std::vector<std::array<double, 5>> arcs;              // cx, cy, r, a0, sweep (full circle: sweep 2*pi)
    std::vector<std::vector<std::pair<double, double>>> curves;   // anything else: points along it
    // The body edge each segment / arc came from ("Body1|<edge reference>",
    // empty: none), in step with `segments` and `arcs`.
    std::vector<sketch::ProjectedEllipse> ellipses;       // ellipses, and circles seen at a tilt
    std::vector<std::string> segmentSources, arcSources, curveSources, ellipseSources;
    bool empty() const { return segments.empty() && arcs.empty() && curves.empty() && ellipses.empty(); }
    std::string sourceOf(const std::vector<std::string>& v, size_t i) const { return i < v.size() ? v[i] : std::string(); }
  } bodyEdges_;
  // A body edge's reference for projected geometry ("Body1|<signature>"), or
  // empty when it is on no body.
  std::string edgeSource(const TopoDS_Edge& e) const;
  // Adds projected (fixed, purple) geometry: lines, arcs and other curves (as
  // splines through their points). Returns how many curves were added.
  int addProjected(const PlaneEdges& g);
  void intersectAt(const QPointF& widgetPos);
  bool projectEdgeShape(const TopoDS_Edge& edge, PlaneEdges& out, const std::string& source = {}) const;
  bool projectCurvePoints(const BRepAdaptor_Curve& c, double t0, double t1, PlaneEdges& out, const std::string& source = {}) const;
  void collectBodyEdges();
  // Constraint labels that belong to projected geometry are not shown.
  bool onlyProjected(const sketch::Constraint& c) const;
  // The curve (line or arc) that ends at `point`, if exactly one does, and
  // its direction there, pointing out of the curve.
  int curveEndingAt(int point, int exclude = -1) const;
  std::optional<std::pair<double, double>> leavingDirection(int entity, int point) const;
  // Click and drag from the end of a line (Line tool): a tangent arc.
  bool arcDrag_ = false;
  bool arcDragMoved_ = false;
  bool arcEndsChain_ = false;   // started by a double-click: no drag ends the chain
  int arcFrom_ = -1;   // the point it starts at
  int arcRef_ = -1;    // the curve it is tangent to
  bool tangentArc(double x, double y, double& cx, double& cy, double& r, bool& ccw) const;
  void finishArcDrag(double x, double y);

public:
  // Tests: a click-and-drag from the line chain's last point to (x, y).
  bool dragTangentArcForTest(double x, double y);
  // Tests: Mirror's Enter (objects picked, now the mirror line).
  void mirrorObjectsDoneForTest() { if (!picks_.empty()) mirrorLineStage_ = true; }

private:

  bool toSketch(const QPointF& pos, double& x, double& y) const;
  double tolerance() const;   // hit radius in sketch units
  Hit hitTest(double x, double y, bool pointsFirst = true) const;
  Hit hitEntity(double x, double y) const;
  int snapPoint(double x, double y, int exclude = -1) const;
  int materialize(const Pick& p);   // the picked point, created if it was empty space
  Pick pickPoint(double x, double y, int exclude = -1) const;
  void press(double x, double y, Qt::KeyboardModifiers mods, const QPointF& widgetPos);
  void constraintPick(double x, double y);
  int projectSegment(const std::array<double, 4>& g, const std::string& source = {});
  int projectArc(const std::array<double, 5>& g, const std::string& source = {});
  void projectAt(const QPointF& widgetPos);
  // Include 3D Geometry: the clicked body edge (or a face's edges) kept in 3D.
  void includeAt(const QPointF& widgetPos);
  // The visible body edge nearest the widget position (within 8 pixels), or null.
  TopoDS_Edge bodyEdgeNear(const QPointF& widgetPos) const;
  // Spline tangent handles: shown on selected fit point splines (or ones with
  // a selected fit point); drag a handle's end to set it, double-click to
  // free it.
  struct HandleHit {
    int spline = -1, index = -1;
    bool back = false;   // the end behind the point
  };
  bool showsHandles(int spline) const;
  HandleHit handleAt(double x, double y) const;
  void moveHandle(const HandleHit& h, double x, double y);
  HandleHit dragHandle_;
  void evaluateConstraintPicks();
  void applyToSelection(const std::vector<Hit>& selected);
  static bool isConstraintTool(Tool t);
  static bool snapsSuppressed();   // Ctrl held
  void dimensionPick(double x, double y, const QPointF& widgetPos);
  void askValue(const sketch::Constraint& c, const QPointF& widgetPos, int editIndex = -1);
  double currentValue(const sketch::Constraint& c) const;
  void autoHorizontalVertical(int line);

  void checkpoint();   // before a change: push undo state
  void solveAndShow();
  void resetSteps();
  void rebuild();
  void updatePreview(double x, double y);
  void clearPreview();
  std::optional<std::pair<double, double>> labelAnchor(int constraintIndex) const;
  std::optional<std::pair<double, double>> entityBadge(int constraintIndex, int entity) const;
  std::vector<std::pair<double, double>> labelAnchors(int constraintIndex) const;
  // Dimensions drawn as in the familiar sketcher: extension lines, a
  // dimension line with arrows (or a leader / an arc), the value at (lx, ly).
  std::pair<double, double> dimensionBase(const sketch::Constraint& c) const;
  std::optional<std::pair<double, double>> dimensionDirection(const sketch::Constraint& c) const;
  void addDimensionGraphics(const sketch::Constraint& c, double lx, double ly, const Quantity_Color& colour,
                            std::vector<Handle(AIS_InteractiveObject)>& out) const;
  // Dimension tool: the dimension the picks make with the cursor at (x, y)
  // (where the cursor is decides horizontal / vertical / aligned).
  std::optional<sketch::Constraint> dimensionCandidate(double x, double y) const;
  int dragLabel_ = -1;   // Select: a dimension's value being dragged
  // Text: the panel for a new text at a point (textIndex < 0) or to change one.
  // Returns false if cancelled.
  bool editText(sketch::Text& t, bool isNew);
  int textAt(double x, double y) const;   // the text whose letters' box holds (x, y), or -1
  // Rectangular / Circular Pattern, Move/Copy, Scale: pick curves, Enter,
  // (a centre / base point,) then a panel of values.
  static bool isTransformTool(Tool t) {
    return t == Tool::RectPattern || t == Tool::CircPattern || t == Tool::MoveCopy || t == Tool::SketchScale;
  }
  bool xformPointStage_ = false;
  void transformPick(double x, double y);
  void transformEnter();
  void transformApply(int centerPoint, double cx, double cy);
  // A panel of values: labels, object names and default texts; returns the
  // texts typed, or nothing if cancelled. `check` adds a checkbox.
  bool editPatternOf(int entity);   // double-click a patterned curve: its values again
  std::optional<std::vector<QString>> askFields(const QString& title, const std::vector<std::array<QString, 3>>& fields,
                                                const QString& check = {}, bool* checked = nullptr);
  // 2- / 3-Tangent Circle: the lines picked so far (and where they were clicked).
  std::vector<int> tangentLines_;
  std::vector<std::pair<double, double>> tangentClicks_;
  // The circle tangent to the picked lines, placed by the cursor (2) or
  // nearest the clicks (3); false if there is none.
  bool tangentCircle(double x, double y, double& cx, double& cy, double& r) const;
  // This sketch's named dimensions (d1, d2 ...) as expression names; `skip`
  // leaves one out (a dimension cannot use itself).
  std::map<std::string, Quantity> localDimensions(int skip = -1) const;
  // Dimensions with expressions take their values again (after an edit).
  void refreshLocalExpressions();
  QString labelText(const sketch::Constraint& c) const;

  // On-canvas size boxes (the heads-up inputs). After the first click of a
  // drawing tool they show the live sizes; typing a value locks it (Tab moves
  // to the next box, Enter creates the shape), and locked values become
  // dimensions on the new geometry.
  struct HudField {
    QPointer<QLineEdit> edit;
    enum Kind { Length, Angle, Count, Number } kind = Length;   // Number: a plain value (a conic's rho)
    bool locked = false;
    bool editing = false;
    double value = 0;
  };
  std::vector<HudField> hud_;
  bool hudTool() const;
  bool hudActive() const;   // its size boxes apply now (after the first click, or the 2-tangent circle's lines)
  void ensureHud();
  void clearHud();
  bool hudLocked(size_t i) const { return i < hud_.size() && hud_[i].locked; }
  double hudValue(size_t i) const { return i < hud_.size() ? hud_[i].value : 0; }
  bool hudAnyLocked() const;
  bool lockField(size_t i);
  void commitHud();
  std::pair<double, double> hudTarget(double x, double y) const;
  void updateHud(double x, double y);
  int polygonSides() const;
  // Trim: removes the clicked piece up to the nearest crossings. Break
  // (breakOnly): splits the curve there and keeps every piece.
  void trimAt(double x, double y, bool breakOnly = false);

  void snapToGrid(double& x, double& y) const;
  // Spline / Fillet / Offset
  void finishSpline(bool closed);
  std::vector<std::pair<double, double>> curveSamples(int entity) const;   // sketch coordinates
  double entityDistance(int entity, double x, double y) const;
  double filletRadiusAt(double x, double y) const;
  double offsetAt(double x, double y, double magnitude) const;   // signed: the side of the cursor
  std::pair<int, int> filletLines_{-1, -1};
  int firstFilletLine_ = -1;
  // Fillet on two picked curves: where each was clicked (the side that stays
  // when they cross rather than meet at an end).
  sketch::Point filletPickA_, filletPickB_;
  bool filletPicked_ = false;
  ChamferType chamferType_ = ChamferType::Equal;
  bool chamferFlip_ = false;
  bool projectionLink_ = true;
  bool offsetChain_ = true;
  // The chamfer at the cursor: its two curves (first one cut back d1) and
  // distances. False (err: why) when it cannot be made.
  bool chamferSizes(double x, double y, int& la, int& lb, double& d1, double& d2, std::string* err = nullptr) const;
  int offsetEntity_ = -1;
  bool mirrorLineStage_ = false;      // Mirror: objects picked, now the mirror line
  void mirrorPick(double x, double y);
  QString lengthText(double cm) const;

  doc::Session& session_;
  Tool lastTool_ = Tool::Line;
  Unit unit_ = Unit::Millimeter;
  double cursorX_ = 0, cursorY_ = 0;
  QPointer<Viewport> view_;
  QString name_;
  QString plane_;
  double offset_ = 0;
  int featureId_ = -1;
  gp_Ax3 frame_;
  gp_Ax3 previousGrid_;

  sketch::Sketch sk_;
  sketch::SolveResult res_;
  std::vector<sketch::Sketch> undo_, redo_;

  Tool tool_ = Tool::Line;
  bool construction_ = false;
  bool centerline_ = false;
  size_t centerlineFrom_ = 0;   // entities from here on are new while Centerline is on
  std::vector<Pick> steps_;       // clicks so far in the current drawing tool
  std::vector<Pick> picks_;       // constraint / dimension picks so far
  int chainStart_ = -1;           // first point of a line chain (once created)
  Hit hover_;
  std::vector<Hit> selection_;
  std::vector<int> clipboard_;   // copied curves (this sketch)
  int dragPoint_ = -1;
  int dragLine_ = -1;
  double dragX_ = 0, dragY_ = 0;
  bool dragged_ = false;
  bool boxing_ = false;      // Select: a press on empty space; a drag draws a box
  bool boxShown_ = false;
  void selectInBox(const QPointF& from, const QPointF& to, Qt::KeyboardModifiers mods);
  QPointF pressPos_;
  QPointer<QLineEdit> valueBox_;

  Display display_;
  std::vector<Handle(AIS_InteractiveObject)> objects_;
  std::vector<Handle(AIS_InteractiveObject)> preview_;
};

} // namespace tsr::app
