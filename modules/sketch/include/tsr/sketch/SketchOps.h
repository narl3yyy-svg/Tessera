#pragma once
// Sketch editing operations that change several curves at once: Fillet
// (round the corner between two lines) and Offset (a parallel copy of a
// connected chain of curves). Both keep the sketch solvable or leave it
// unchanged and report why.
#include "tsr/sketch/Sketch.h"

#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace tsr::sketch {

// The two curves with ends (lines, arcs, open splines, elliptical arcs)
// that meet at `point` (sharing it or coincident with it), if exactly two do.
std::optional<std::pair<int, int>> cornerAt(const Sketch& s, int point);

// Rounds the corner where two lines (or a line and an arc, or two arcs)
// meet with an arc of `radius`: the curves
// are shortened to the tangent points and the arc gets tangent constraints
// and a radius dimension. Dimensions of the two lines' lengths are dropped
// (the corner they measured is gone). Returns empty on success, else why
// not (the sketch is then unchanged). `arcOut` receives the new arc.
// Splines (fit, control point and conics) and elliptical arcs round too:
// they are cut back to the touch points (splines become fit point splines
// that keep their shape; see trimCurve) and the arc stays tangent to them.
// Curves that do not share an end are rounded where they cross (lines are
// carried on to reach): each keeps the side of the crossing it was picked on
// (`pickA`, `pickB`; without them the longer side) and is trimmed or
// extended to the arc.
std::string filletCorner(Sketch& s, int lineA, int lineB, double radius, int* arcOut = nullptr,
                         const Point* pickA = nullptr, const Point* pickB = nullptr);
// filletCorner for any two curves with ends (found numerically).
std::string filletCurves(Sketch& s, int curveA, int curveB, double radius, int* arcOut = nullptr,
                         const Point* pickA = nullptr, const Point* pickB = nullptr);

// The connected chain of lines and arcs through `entity` (ends joined by
// shared or coincident points), in order. A circle is a chain of one.
struct ChainSegment {
  int entity = -1;
  bool forward = true;   // traversed a -> b
};
std::vector<ChainSegment> chainOf(const Sketch& s, int entity, bool* closed = nullptr);

// Adds a copy of the chain through `entity` moved `distance` sideways (for a
// closed chain positive is outward; for an open one, to the right of its
// first curve's a -> b direction). New lines are parallel to the originals
// and new arcs share their centres. Returns empty on success, else why not.
// `created` receives the new entities. wholeChain false: the picked curve
// alone (to the right of its a -> b direction), not the chain it is part of.
std::string offsetChain(Sketch& s, int entity, double distance, std::vector<int>* created = nullptr,
                        bool wholeChain = true);

// A parallel copy of a spline, conic or ellipse `distance` sideways (closed
// curves: positive is outward; open ones: to the right of their direction),
// as a fit point spline through points along it. offsetChain calls it for
// those curves. Returns empty on success, else why not.
std::string offsetCurve(Sketch& s, int entity, double distance, std::vector<int>* created = nullptr);

// Where other curves cross `entity` (only `other`, if given), in sketch
// coordinates, seen along the sketch normal.
std::vector<Point> crossings(const Sketch& s, int entity, int other = -1);

// Trim (or Break, keeping every piece) of a spline, conic or ellipse at the
// point clicked, up to the nearest crossings either side. Ellipses become
// elliptical arcs; spline pieces are fit point splines that keep the
// original's points and its directions at the cuts. With nothing crossing,
// Trim removes the curve. Returns empty on success, else why not.
std::string trimCurve(Sketch& s, int entity, double x, double y, bool breakOnly = false);

// Sets a fit point spline's tangent handle at fit point `index` (tx, ty: the
// curve's derivative there, 1 = the natural speed; (0, 0) frees it).
std::string setSplineHandle(Sketch& s, int spline, int index, double tx, double ty);

// Bevels the corner where two lines (or arcs) meet: the first is cut back
// `distance`, the second `distance2` (negative: the same distance), and the
// cuts are joined by a new line. Line length dimensions on the two are
// dropped. Returns empty on success (lineOut: the new line), else why not.
std::string chamferCorner(Sketch& s, int lineA, int lineB, double distance, int* lineOut = nullptr,
                          double distance2 = -1);

// Distance and angle chamfer between two lines: how far the second line is
// cut back when the first is cut back `distance` and the chamfer line makes
// `angle` (radians) with the first. Empty when the two are not lines meeting
// at a corner or the angle leaves no chamfer (it must be between zero and
// what the corner leaves).
std::optional<double> chamferAngleDistance(const Sketch& s, int lineA, int lineB, double distance, double angle);

// Extends a line's free end nearest (x, y) to the first curve it meets,
// leaving the new end on that curve. Returns empty on success, else why not.
std::string extendLine(Sketch& s, int line, double x, double y);
// Extend for any curve that has one: a line (see extendLine; it also reaches
// splines and ellipses) or an arc, whose end nearest (x, y) runs on round its
// circle to the first curve it meets. Returns empty on success, else why not.
std::string extendCurve(Sketch& s, int entity, double x, double y);

// Mirror copies of `entities` across the line `mirrorLine`, tied to the
// originals with symmetry constraints (points on the mirror line are
// shared). Returns empty on success (`created`: the new entities).
std::string mirrorEntities(Sketch& s, const std::vector<int>& entities, int mirrorLine, std::vector<int>* created = nullptr);

// A placement of sketch geometry: p -> scale * R(angle) * p + (dx, dy).
struct Placement {
  double angle = 0, scale = 1, dx = 0, dy = 0;
  double cx = 0, cy = 0;   // rotation and scale centre
  Point apply(const Point& p) const;
};

// Copies of `entities` placed by `place`. Constraints among the copied
// geometry come with it when they still hold: shape relations always,
// horizontal / vertical ones when there is no turn, dimensions scaled.
// Returns empty on success (`created`: the new entities), else why not (the
// sketch is then unchanged).
std::string copyEntities(Sketch& s, const std::vector<int>& entities, const Placement& place,
                         std::vector<int>* created = nullptr);
// Moves (turns, scales) `entities` in place. Relations tying them to geometry
// that stays are dropped, as are horizontal / vertical ones when turning;
// dimensions among them scale. Returns empty on success, else why not.
std::string placeEntities(Sketch& s, const std::vector<int>& entities, const Placement& place);
// count1 x count2 copies (the originals included) along a direction at
// `angle` and across it. Returns empty on success, else why not.
std::string rectangularPattern(Sketch& s, const std::vector<int>& entities, double angle, int count1, double spacing1,
                               int count2, double spacing2, std::vector<int>* created = nullptr);
// `count` copies (the originals included) round the point `center`, spread
// over `totalAngle` (a full turn: evenly, without doubling the first).
std::string circularPattern(Sketch& s, const std::vector<int>& entities, int center, int count, double totalAngle,
                            std::vector<int>* created = nullptr);

// Patterns are kept with the sketch (Sketch::patterns). patternOf: the
// pattern a curve belongs to, as an original or a copy (-1: none).
// editPattern makes its copies again with new values: rectangular
// (count1, spacing1, count2, spacing2, angle = its direction) or circular
// (count1 = quantity, angle = the angle covered; the rest ignored). Changes
// made to the old copies are lost. Returns empty on success, else why not
// (the sketch is then unchanged).
int patternOf(const Sketch& s, int entity);
std::string editPattern(Sketch& s, int pattern, int count1, double spacing1, int count2, double spacing2, double angle);

} // namespace tsr::sketch
