#pragma once
// tsr-sketch: 2D sketch geometry, constraints and the constraint solver.
//
// Coordinates are sketch-plane coordinates in internal units (cm). Point 0 is
// the sketch origin; it always exists and never moves, so geometry can be
// tied to it.
//
// Entities reference points by index:
//   Line    a -> b
//   Circle  center, radius
//   Arc     center, a = start, b = end, radius; runs counter-clockwise a -> b
//   Spline  fit = points the curve passes through, in order (a = first,
//           b = last; closed when first == last)
//   Ellipse center, a = the end of one axis (its direction and half
//           length), radius = the other half axis (b = -1); an elliptical
//           arc also has fit = {start, end}, running counter-clockwise
//
// Included 3D geometry (Include 3D Geometry) keeps body edges as they are in
// space: its points carry a height `z` above the sketch plane. It is fixed,
// drawn like projected geometry and never part of a profile.
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace tsr::sketch {

class SketchError : public std::runtime_error {
public:
  using std::runtime_error::runtime_error;
};

struct Point {
  double x = 0, y = 0;
  double z = 0;   // height above the sketch plane (3D sketches and included 3D geometry)
};

enum class EntityType { Line, Circle, Arc, Spline, Ellipse };
// A spline's points: ones it passes through (Fit), the frame it is drawn
// in (Control: a cubic B-spline through its ends), or a conic's start,
// vertex (where the end tangents meet) and end (Conic: rho in `radius`).
enum class SplineKind { Fit, Control, Conic };
inline bool isRound(EntityType t) { return t == EntityType::Circle || t == EntityType::Arc; }

struct Entity {
  EntityType type = EntityType::Line;
  int a = -1, b = -1;     // line ends / arc start, end
  int center = -1;        // circle, arc
  double radius = 0;      // circle, arc
  bool construction = false;
  bool centerline = false;   // a centre line (also construction): drawn dash-dot, an axis to revolve about
  bool projected = false;   // copied from a body edge (drawn purple, its points fixed)
  bool included = false;    // Include 3D Geometry: a body edge kept in 3D (also `projected`)
  // Projected lines, circles and arcs: the body edge they came from
  // ("Body1|<edge reference>"), so they follow it when the body changes.
  std::string source;
  std::vector<int> fit;   // spline fit points; an elliptical arc's start and end
  SplineKind kind = SplineKind::Fit;   // splines: what `fit` holds
  // Fit point splines: a tangent handle per fit point (same order as `fit`).
  // (0, 0) leaves the direction to the curve; otherwise the curve's
  // derivative there, 1 being the natural speed (length 1 = unchanged
  // fullness). Empty: no handles set.
  std::vector<Point> handles;
  // A conic's rho as typed when it is an expression ("d1 / 20"), evaluated
  // as the sketch replays; empty: the plain value in `radius`.
  std::string expression;
  // A tag that stays with the curve when others are deleted (selection sets
  // name curves by it). 0: none yet; given by Sketch::tagEntity.
  int id = 0;
  bool isEllipticalArc() const { return type == EntityType::Ellipse && fit.size() == 2; }
  // The curve's two end points (start, end); {-1, -1} for curves without
  // ends (circles, whole ellipses, closed splines).
  std::pair<int, int> ends() const {
    switch (type) {
      case EntityType::Line:
      case EntityType::Arc: return {a, b};
      case EntityType::Spline:
        if (fit.size() >= 2 && fit.front() != fit.back()) return {fit.front(), fit.back()};
        return {-1, -1};
      case EntityType::Ellipse:
        if (fit.size() == 2) return {fit[0], fit[1]};
        return {-1, -1};
      default: return {-1, -1};
    }
  }
};

enum class ConstraintType {
  Coincident,         // points[0], points[1]
  Horizontal,         // entities[0] (line)  or points[0], points[1]
  Vertical,           // same
  Parallel,           // entities[0], entities[1] (lines)
  Perpendicular,      // entities[0], entities[1] (lines)
  Equal,              // two lines (length) or two circles/arcs (radius)
  Tangent,            // line + circle/arc, or two circles/arcs; value 1 = internal
  PointOnEntity,      // points[0] on entities[0]
  Midpoint,           // points[0] at the middle of entities[0] (line)
  Concentric,         // entities[0], entities[1] (circles/arcs)
  Fix,                // points[0] stays at (value, value2)
  Collinear,          // entities[0], entities[1] (lines) on one infinite line
  Symmetry,           // points[0], points[1] mirror images across line entities[0]
  Polygon,            // points[0] the centre, entities its sides in order: a regular polygon
                      // (value +1: corners run anticlockwise, -1 clockwise)
  Curvature,          // entities[0] a fit point spline, entities[1] any curve, joined at points[0]
                      // (the spline's end) and points[1]: smooth there, tangent and equally curved (G2)
  // 3D sketches: entities[0] (a line) parallel to the sketch's X, Y or Z axis
  // (in a flat sketch Along X is Horizontal and Along Y Vertical).
  AlongX,
  AlongY,
  AlongZ,
  // A fit point spline's tangent handle held in a direction: entities[0] the
  // spline, points[0] its fit point; value 0 horizontal, 1 vertical, 2
  // parallel to the line entities[1], 3 perpendicular to it. The handle keeps
  // its length (the curve's fullness there); refreshHandles turns it.
  TangentHandle,
  // Dimensions (value in cm or radians):
  Distance,           // points[0]-points[1]; or a line's length; or points[0] to line entities[0]
  HorizontalDistance, // signed x distance points[0] -> points[1] (or along a line)
  VerticalDistance,   // signed y distance
  Radius,             // entities[0]
  Diameter,           // entities[0]
  Angle,              // entities[0] -> entities[1], counter-clockwise, radians
  Offset,             // entities in pairs (original, copy): each copy line's ends at the distance
                      // from its original line, each copy circle/arc's radius the distance from
                      // its original's (one dimension for a whole offset chain)
};

struct Constraint {
  ConstraintType type = ConstraintType::Coincident;
  std::vector<int> points;
  std::vector<int> entities;
  double value = 0;
  double value2 = 0;
  // Fix in a 3D sketch: the height the point stays at (has3: set; older
  // sketches hold x and y only).
  double value3 = 0;
  bool has3 = false;
  // Dimensions only: the expression the value came from ("width / 2"), empty
  // for a plain number. Evaluated again when the design recomputes.
  std::string expression;
  // Dimensions only: where the value is shown, as an offset (cm) from the
  // dimension's base point (the middle of what it measures, a circle's
  // centre, the lines' crossing), so it moves with the geometry. Unset: a
  // default place next to the geometry.
  bool hasLabel = false;
  double labelX = 0, labelY = 0;
  // Dimensions only: a driven (reference) dimension shows what the geometry
  // measures and does not drive it; the solver ignores it.
  bool driven = false;
  // Dimensions only: the model parameter name (d1, d2 ... as in the familiar
  // tool), usable in other expressions. Empty: unnamed.
  std::string name;
};

bool isDimension(ConstraintType t);
const char* typeName(ConstraintType t);

// Sketch text: letters standing on a point (bottom left of the first line),
// as closed outlines that are profiles. `height` is the font size (cm),
// `angle` turns the text about its point (radians, from the sketch's X).
struct Text {
  int point = -1;     // on a point: the start (bottom left); in a box: one corner
  std::string text;   // lines split by '\n'
  double height = 0.5;
  double angle = 0;
  std::string font;   // a font family; empty: the default sans-serif
  bool bold = false, italic = false;
  double spacing = 0;  // extra space between letters (cm); text on a point or a path
  // A text box (as the familiar Text command): `point` to `corner`, the
  // lines aligned in it. -1: text on a point.
  int corner = -1;
  std::string hAlign = "left";     // left, center, right (also along a path)
  std::string vAlign = "bottom";   // top, middle, bottom
  // Text on Path: the curve the letters stand on (-1: none); flip runs it
  // from the other end, the letters on the other side.
  int path = -1;
  bool flip = false;
};

// A sketch pattern kept so its count and spacing can be changed later: the
// curves it copies and the copies it made, by their tags.
struct Pattern {
  bool circular = false;
  std::vector<int> sources;   // tags of the original curves
  std::vector<int> copies;    // tags of the copies it made
  // Rectangular: direction (radians), count and spacing along it and across.
  double angle = 0;
  int count1 = 2, count2 = 1;
  double spacing1 = 0, spacing2 = 0;
  // Circular: the centre (where its point was), and the angle covered
  // (count1 is the quantity).
  double cx = 0, cy = 0;
  double totalAngle = 0;
};

class Sketch {
public:
  Sketch();
  std::vector<Pattern> patterns;

  std::vector<Point> points;     // points[0] is the origin
  std::vector<Text> texts;
  // The Sketch Palette's settings for this sketch (a JSON object; the
  // editor's business, kept with the sketch).
  std::string palette;
  // A 3D sketch (its palette's 3D Sketch option): points' heights are solved
  // too, and lengths, coincidence, parallel and perpendicular are in space.
  bool isSpace() const;
  std::vector<Entity> entities;
  std::vector<Constraint> constraints;

  int addPoint(double x, double y);
  int addLine(int a, int b, bool construction = false);
  int addLine(double x1, double y1, double x2, double y2, bool construction = false);
  int addCircleAt(int center, double radius, bool construction = false);
  int addCircle(double cx, double cy, double radius, bool construction = false);
  int addArc(int center, int start, int end, bool construction = false);
  // A smooth curve through the points (at least 2). Closed if the first and
  // last are the same point.
  int addSpline(const std::vector<int>& fitPoints, bool construction = false, SplineKind kind = SplineKind::Fit);
  // A conic from `start` to `end` whose end tangents meet at `vertex`;
  // rho in (0, 1): below 0.5 an ellipse's arc, 0.5 a parabola, above a hyperbola.
  int addConic(int start, int vertex, int end, double rho, bool construction = false);
  int addEllipse(int center, int axisEnd, double otherRadius, bool construction = false);
  // An elliptical arc: the ellipse's part from `start` to `end`, counter-clockwise.
  int addEllipticalArc(int center, int axisEnd, double otherRadius, int start, int end, bool construction = false);
  int addText(int point, const std::string& text, double height, double angle = 0, const std::string& font = {});
  int addConstraint(Constraint c);   // no solving; see SolveResult / addConstraintChecked

  // Removes entities (and constraints that reference them), then the points
  // they owned that nothing else uses. Indices of the remaining items are
  // compacted.
  void removeEntities(std::vector<int> ids);
  // Removes points (never the origin), the entities built on them and the
  // constraints that reference any of those.
  void removePoints(std::vector<int> ids);
  // Both at once (indices refer to the sketch before the call).
  void removeItems(const std::vector<int>& entities, const std::vector<int>& points);
  void removeConstraint(int index);

  // Points an entity owns, in order (line: a, b; circle: center; arc: center, a, b).
  std::vector<int> entityPoints(int entity) const;

  // Curve tags: tagEntity gives the curve a tag (never used before in this
  // sketch) if it has none and returns it; entityByTag finds it (-1: gone).
  int nextTag = 0;
  int tagEntity(int entity);
  int entityByTag(int tag) const;

  std::string toJson() const;
  static Sketch fromJson(const std::string& text);   // empty text -> empty sketch; throws SketchError

  void checkIndices() const;   // throws SketchError on a dangling reference

private:
  void removeImpl(const std::set<int>& entities, const std::set<int>& points);
};

struct SolveResult {
  bool ok = false;
  int dof = 0;                        // remaining degrees of freedom
  int iterations = 0;
  double residual = 0;
  std::vector<bool> pointFixed;       // fully determined by constraints
  std::vector<bool> entityFixed;
  std::string message;
};

// Moves geometry to satisfy every constraint, changing it as little as
// possible. `locked` points keep their current position (used while dragging).
// On failure the sketch is left unchanged and ok is false.
SolveResult solve(Sketch& s, const std::vector<int>& locked = {});

// Tests: solve every group of unknowns with dense matrices (large groups
// normally use sparse ones), to compare the two ways.
void setSolverDense(bool on);

// An Offset constraint between a spline or an ellipse (entities[0]) and its
// copy, a fit point spline (entities[1]): value is the distance, value2 the
// side (+1: right of the original's direction, -1: left).
bool isCurveOffset(const Sketch& s, const Constraint& c);
// Rebuilds every such copy from its original (points along it, moved the
// distance sideways). solve() calls it; true when a copy moved.
bool refreshCurveOffsets(Sketch& s);

// A TangentHandle constraint that names a fit point spline, one of its fit points
// and (parallel / perpendicular) a line.
bool isHandleRule(const Sketch& s, const Constraint& c);
// Turns every constrained tangent handle to its direction (keeping its
// length, and the side it already points to). solve() calls it; true when a
// handle changed.
bool refreshHandles(Sketch& s);

// How far a point is from a curve (any entity), measured to the curve itself.
double curveDistance(const Sketch& s, int entity, double x, double y);
// The same with a side: positive left of the curve's direction, negative
// right. Past an open curve's end it is the distance to the curve carried on
// straight, so the value changes smoothly as the point crosses the curve
// (what the solver needs for a point kept on a spline).
double signedCurveDistance(const Sketch& s, int entity, const Point& p);

// Adds a constraint only if the sketch stays solvable and the constraint
// actually removes a degree of freedom. Returns empty on success, else why not.
std::string addConstraintChecked(Sketch& s, const Constraint& c);

} // namespace tsr::sketch
