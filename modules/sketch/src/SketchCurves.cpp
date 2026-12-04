// Sketch operations on curves without a simple closed form: crossings of any
// two curves, Trim / Break and Offset of splines and ellipses, spline tangent
// handles, and Include 3D Geometry.
#include "tsr/sketch/SketchGeometry.h"
#include "tsr/sketch/SketchOps.h"

#include <BRepAdaptor_Curve.hxx>
#include <BRepAlgoAPI_Section.hxx>
#include <BRep_Tool.hxx>
#include <TopExp_Explorer.hxx>
#include <BRepProj_Projection.hxx>
#include <Geom_BSplineCurve.hxx>
#include <TColgp_HArray1OfPnt.hxx>
#include <TColgp_Array1OfPnt.hxx>
#include <GeomAPI_Interpolate.hxx>
#include <GeomAPI_PointsToBSpline.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <GeomAPI.hxx>
#include <Geom2dAPI_InterCurveCurve.hxx>
#include <Geom2dAPI_ProjectPointOnCurve.hxx>
#include <Geom2d_Curve.hxx>
#include <Geom2d_Line.hxx>
#include <Geom2d_TrimmedCurve.hxx>
#include <Geom_Curve.hxx>
#include <Standard_Failure.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <gp_Circ.hxx>
#include <gp_Elips.hxx>
#include <gp_Pln.hxx>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <optional>
#include <set>

namespace tsr::sketch {

namespace {

constexpr double kPi = std::numbers::pi;

const gp_Ax3& xyFrame() {
  static const gp_Ax3 f(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1), gp_Dir(1, 0, 0));
  return f;
}

// A curve in sketch coordinates (heights of included geometry dropped:
// crossings are seen along the sketch normal).
struct Curve2d {
  Handle(Geom2d_Curve) c;   // trimmed to the entity
  double t0 = 0, t1 = 0;
  bool periodic = false;    // a closed curve (circle, ellipse, closed spline)
};

std::optional<Curve2d> curve2d(const Sketch& flat, int entity) {
  try {
    const TopoDS_Shape sh = curve(flat, xyFrame(), entity);
    if (sh.IsNull()) return std::nullopt;
    const TopoDS_Edge edge = TopoDS::Edge(sh);
    double t0 = 0, t1 = 0;
    const Handle(Geom_Curve) g = BRep_Tool::Curve(edge, t0, t1);
    if (g.IsNull()) return std::nullopt;
    Curve2d out;
    const Handle(Geom2d_Curve) basis = GeomAPI::To2d(g, gp_Pln(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1)));
    if (basis.IsNull()) return std::nullopt;
    out.c = new Geom2d_TrimmedCurve(basis, t0, t1);
    out.t0 = t0;
    out.t1 = t1;
    const gp_Pnt2d a = out.c->Value(t0), b = out.c->Value(t1);
    out.periodic = a.Distance(b) < 1e-7 && t1 - t0 > 1e-9;
    if (!(t1 > t0)) return std::nullopt;
    return out;
  } catch (const Standard_Failure&) {
    return std::nullopt;
  }
}

Sketch flattened(const Sketch& s) {
  Sketch f = s;
  for (auto& p : f.points) p.z = 0;
  return f;
}

double paramOf(const Curve2d& c, double x, double y) {
  try {
    Geom2dAPI_ProjectPointOnCurve proj(gp_Pnt2d(x, y), c.c, c.t0, c.t1);
    if (proj.NbPoints() > 0) return proj.LowerDistanceParameter();
  } catch (const Standard_Failure&) {
  }
  return c.t0;
}

std::vector<Point> crossingsOf(const Sketch& flat, int entity, const Curve2d& target, int only) {
  std::vector<Point> out;
  for (int j = 0; j < static_cast<int>(flat.entities.size()); ++j) {
    if (j == entity || (only >= 0 && j != only)) continue;
    const auto other = curve2d(flat, j);
    if (!other) continue;
    try {
      Geom2dAPI_InterCurveCurve inter(target.c, other->c, 1e-9);
      for (int k = 1; k <= inter.NbPoints(); ++k) {
        const gp_Pnt2d p = inter.Point(k);
        bool dup = false;
        for (const auto& q : out) dup = dup || std::hypot(q.x - p.X(), q.y - p.Y()) < 1e-7;
        if (!dup) out.push_back({p.X(), p.Y()});
      }
    } catch (const Standard_Failure&) {
    }
  }
  return out;
}

// The nearest place on a curve to a point: its parameter and distance.
std::pair<double, double> nearestOn(const Curve2d& c, const gp_Pnt2d& q) {
  double u = c.t0, best = std::numeric_limits<double>::max();
  try {
    Geom2dAPI_ProjectPointOnCurve proj(q, c.c, c.t0, c.t1);
    if (proj.NbPoints() > 0) {
      u = proj.LowerDistanceParameter();
      best = proj.LowerDistance();
    }
  } catch (const Standard_Failure&) {
  }
  for (double ue : {c.t0, c.t1}) {
    const double d = c.c->Value(ue).Distance(q);
    if (d < best - 1e-12) {
      best = d;
      u = ue;
    }
  }
  return {u, best};
}

} // namespace

double curveDistance(const Sketch& s, int entity, double x, double y) {
  if (entity < 0 || entity >= static_cast<int>(s.entities.size())) return std::numeric_limits<double>::max();
  const auto c = s.isSpace() ? curve2d(flattened(s), entity) : curve2d(s, entity);
  if (!c) return std::numeric_limits<double>::max();
  return nearestOn(*c, gp_Pnt2d(x, y)).second;
}

double signedCurveDistance(const Sketch& s, int entity, const Point& p) {
  const auto c = s.isSpace() ? curve2d(flattened(s), entity) : curve2d(s, entity);
  if (!c) throw SketchError("a point is kept on a curve that has no shape");
  const gp_Pnt2d q(p.x, p.y);
  const auto [u, best] = nearestOn(*c, q);
  gp_Pnt2d f;
  gp_Vec2d t;
  c->c->D1(u, f, t);
  if (t.Magnitude() < 1e-12) return best;
  return (t.X() * (q.Y() - f.Y()) - t.Y() * (q.X() - f.X())) / t.Magnitude();
}

namespace {

int newPoint(Sketch& s, const gp_Pnt2d& p) { return s.addPoint(p.X(), p.Y()); }

// The source curve from parameter u0 to u1 (u1 > u0; may run past the end of
// a periodic curve) as a new entity with the given end points.
int makePiece(Sketch& s, const Entity& src, const Curve2d& c, double u0, double u1, int start, int end) {
  const double period = c.t1 - c.t0;
  auto wrap = [&](double u) {
    if (!c.periodic) return u;
    return c.t0 + std::fmod(std::fmod(u - c.t0, period) + period, period);
  };
  if (src.type == EntityType::Ellipse) return s.addEllipticalArc(src.center, src.a, src.radius, start, end, src.construction);
  // A spline: a fit point spline through its own fit points that lie on the
  // piece (or points sampled along it), starting and ending in the
  // directions the original runs there.
  std::vector<int> fit = {start};
  std::vector<Point> handles = {{0, 0}};
  if (src.kind == SplineKind::Fit) {
    std::vector<std::pair<double, int>> inner;
    const bool closed = src.fit.size() > 2 && src.fit.front() == src.fit.back();
    for (size_t i = 0; i < src.fit.size() - (closed ? 1 : 0); ++i) {
      const Point& q = s.points.at(src.fit[i]);
      double u = paramOf(c, q.x, q.y);
      if (c.periodic && u < u0) u += period * std::ceil((u0 - u) / period);
      if (u > u0 + 1e-7 && u < u1 - 1e-7) inner.emplace_back(u, static_cast<int>(i));
    }
    std::sort(inner.begin(), inner.end());
    for (const auto& [u, i] : inner) {
      fit.push_back(src.fit[i]);
      handles.push_back(i < static_cast<int>(src.handles.size()) ? src.handles[i] : Point{0, 0});
    }
  }
  if (fit.size() == 1) {
    const int n = src.kind == SplineKind::Fit ? 2 : 6;
    for (int k = 1; k <= n; ++k) {
      fit.push_back(newPoint(s, c.c->Value(wrap(u0 + (u1 - u0) * k / (n + 1)))));
      handles.push_back({0, 0});
    }
  }
  fit.push_back(end);
  handles.push_back({0, 0});
  for (auto [u, slot] : {std::pair{u0, size_t{0}}, std::pair{u1, handles.size() - 1}}) {
    gp_Pnt2d p;
    gp_Vec2d d;
    c.c->D1(wrap(u), p, d);
    if (d.Magnitude() > 1e-12) handles[slot] = {d.X() / d.Magnitude(), d.Y() / d.Magnitude()};
  }
  const int id = s.addSpline(fit, src.construction, SplineKind::Fit);
  s.entities[id].handles = handles;
  return id;
}

} // namespace

std::vector<Point> crossings(const Sketch& s, int entity, int other) {
  if (entity < 0 || entity >= static_cast<int>(s.entities.size())) return {};
  const Sketch flat = flattened(s);
  const auto c = curve2d(flat, entity);
  if (!c) return {};
  return crossingsOf(flat, entity, *c, other);
}

std::string trimCurve(Sketch& s, int entity, double x, double y, bool breakOnly) {
  const char* what = breakOnly ? "Break" : "Trim";
  if (entity < 0 || entity >= static_cast<int>(s.entities.size())) return std::string(what) + ": click a curve";
  const Entity src = s.entities[entity];
  if (src.type != EntityType::Spline && src.type != EntityType::Ellipse)
    return std::string(what) + ": this works on splines, conics and ellipses";
  if (src.projected) return std::string(what) + ": projected geometry cannot be cut";
  const Sketch flat = flattened(s);
  const auto c = curve2d(flat, entity);
  if (!c) return std::string(what) + ": that curve has no shape";
  const double period = c->t1 - c->t0;
  std::vector<double> cuts;
  for (const auto& p : crossingsOf(flat, entity, *c, -1)) {
    const double u = paramOf(*c, p.x, p.y);
    if (!c->periodic && (u < c->t0 + 1e-7 || u > c->t1 - 1e-7)) continue;   // at an end: nothing to cut
    cuts.push_back(u);
  }
  const double uc = paramOf(*c, x, y);
  // The crossings either side of the click, as parameters (lo < uc < hi;
  // on a closed curve hi may run past the end).
  std::optional<double> lo, hi;
  for (double u : cuts) {
    if (c->periodic) {
      double after = u, before = u;
      if (after <= uc + 1e-9) after += period * (std::floor((uc + 1e-9 - after) / period) + 1);
      if (before >= uc - 1e-9) before -= period * (std::floor((before - (uc - 1e-9)) / period) + 1);
      if (!hi || after < *hi) hi = after;
      if (!lo || before > *lo) lo = before;
    } else {
      if (u < uc - 1e-9 && (!lo || u > *lo)) lo = u;
      if (u > uc + 1e-9 && (!hi || u < *hi)) hi = u;
    }
  }
  const Sketch backup = s;
  auto pointAt = [&](double u) {
    if (c->periodic) u = c->t0 + std::fmod(std::fmod(u - c->t0, period) + period, period);
    return newPoint(s, c->c->Value(u));
  };
  std::vector<int> pieces;
  if (c->periodic) {
    // A closed curve needs two crossings to cut a piece out.
    std::vector<double> distinct;
    for (double u : cuts) {
      bool dup = false;
      for (double v : distinct) dup = dup || std::abs(std::remainder(u - v, period)) < 1e-7;
      if (!dup) distinct.push_back(u);
    }
    if (distinct.size() < 2) {
      if (breakOnly) return "Break: a closed curve must cross others twice to break";
      s.removeEntities({entity});
      return {};
    }
    const int pl = pointAt(*lo), ph = pointAt(*hi);
    // The rest: from the crossing after the click round to the one before.
    pieces.push_back(makePiece(s, src, *c, *hi, *lo + period, ph, pl));
    if (breakOnly) pieces.push_back(makePiece(s, src, *c, *lo, *hi, pl, ph));
  } else {
    if (!lo && !hi) {
      if (breakOnly) return "Break: nothing crosses that curve there";
      s.removeEntities({entity});
      return {};
    }
    const int startPt = src.type == EntityType::Ellipse ? src.fit[0] : src.fit.front();
    const int endPt = src.type == EntityType::Ellipse ? src.fit[1] : src.fit.back();
    const int pl = lo ? pointAt(*lo) : -1, ph = hi ? pointAt(*hi) : -1;
    if (lo) pieces.push_back(makePiece(s, src, *c, c->t0, *lo, startPt, pl));
    if (breakOnly) {
      if (lo && hi) pieces.push_back(makePiece(s, src, *c, *lo, *hi, pl, ph));
      else if (lo) pieces.push_back(makePiece(s, src, *c, *lo, c->t1, pl, endPt));
      else pieces.push_back(makePiece(s, src, *c, c->t0, *hi, startPt, ph));
    }
    if (hi) pieces.push_back(makePiece(s, src, *c, *hi, c->t1, ph, endPt));
  }
  // The new ends stay on the curves they were cut at (coincident where that
  // is the other curve's own end).
  {
    std::set<int> cutEnds;
    for (int piece : pieces) {
      const auto [a, b] = s.entities[piece].ends();
      for (int q : {a, b})
        if (q >= static_cast<int>(backup.points.size())) cutEnds.insert(q);
    }
    const int before = static_cast<int>(backup.entities.size());
    for (int q : cutEnds) {
      const Point at = s.points[q];
      for (int j = 0; j < before; ++j) {
        if (j == entity) continue;
        const auto [a, b] = s.entities[j].ends();
        int shared = -1;
        for (int oe : {a, b})
          if (oe >= 0 && std::hypot(s.points[oe].x - at.x, s.points[oe].y - at.y) < 1e-9) shared = oe;
        if (shared >= 0)
          s.addConstraint({ConstraintType::Coincident, {q, shared}, {}});
        else if (curveDistance(s, j, at.x, at.y) < 1e-6)
          s.addConstraint({ConstraintType::PointOnEntity, {q}, {j}});
      }
    }
  }
  // Points kept on an ellipse stay on its pieces (they share the ellipse).
  if (src.type == EntityType::Ellipse && !pieces.empty())
    for (auto& k : s.constraints)
      if (k.type == ConstraintType::PointOnEntity || k.type == ConstraintType::Radius)
        for (int& e : k.entities)
          if (e == entity) e = pieces.front();
  s.removeEntities({entity});
  const SolveResult r = solve(s);
  if (!r.ok) {
    s = backup;
    return std::string(what) + ": " + (r.message.empty() ? std::string("the result cannot be solved") : r.message);
  }
  return {};
}

std::string filletCurves(Sketch& s, int la, int lb, double radius, int* arcOut, const Point* pickA, const Point* pickB) {
  const int ne = static_cast<int>(s.entities.size());
  if (la < 0 || lb < 0 || la >= ne || lb >= ne || la == lb) return "Fillet: pick two curves that meet at a corner";
  if (!(radius > 0)) return "Fillet: the radius must be greater than zero";
  const Entity A = s.entities[la], B = s.entities[lb];
  for (const Entity* e : {&A, &B}) {
    if (e->type == EntityType::Circle || e->ends().first < 0) return "Fillet: pick curves with ends (not closed curves)";
    if (e->projected) return "Fillet: projected geometry cannot be cut";
  }
  // The corner: an end of each at the same place.
  int ea = -1, eb = -1;
  for (int pa : {A.ends().first, A.ends().second})
    for (int pb : {B.ends().first, B.ends().second})
      if (ea < 0 && (pa == pb || std::hypot(s.points[pa].x - s.points[pb].x, s.points[pa].y - s.points[pb].y) < 1e-6)) {
        ea = pa;
        eb = pb;
      }
  const bool shared = ea >= 0;
  const Sketch flat = flattened(s);
  auto ca = curve2d(flat, la), cb = curve2d(flat, lb);
  if (!ca || !cb || ca->periodic || cb->periodic) return "Fillet: those curves have no shape to round";
  gp_Pnt2d corner;
  // Which part of each curve stays: from the corner towards its higher
  // parameters, or its lower ones; and the corner's parameter on it.
  bool keepHighA = true, keepHighB = true;
  double ucA = 0, ucB = 0;
  if (shared) {
    corner = gp_Pnt2d(s.points[ea].x, s.points[ea].y);
    keepHighA = ca->c->Value(ca->t0).Distance(corner) < ca->c->Value(ca->t1).Distance(corner);
    keepHighB = cb->c->Value(cb->t0).Distance(corner) < cb->c->Value(cb->t1).Distance(corner);
    ucA = keepHighA ? ca->t0 : ca->t1;
    ucB = keepHighB ? cb->t0 : cb->t1;
  } else {
    // No shared end: the corner is where the curves cross, lines carried on
    // past their ends to reach (the fillet then trims or extends them). Of
    // several crossings, the one nearest the picks.
    double reach = 1;
    for (const auto& q : s.points) reach = std::max({reach, std::abs(q.x), std::abs(q.y)});
    reach *= 4;
    struct LineInfo {
      bool is = false;
      gp_Pnt2d a;
      gp_Dir2d d;
      double len = 0;
    };
    auto lineOf = [&](const Entity& e) {
      LineInfo li;
      if (e.type != EntityType::Line) return li;
      const Point &p = s.points[e.a], &q = s.points[e.b];
      li.len = std::hypot(q.x - p.x, q.y - p.y);
      if (li.len < 1e-9) return li;
      li.is = true;
      li.a = gp_Pnt2d(p.x, p.y);
      li.d = gp_Dir2d(q.x - p.x, q.y - p.y);
      return li;
    };
    const LineInfo lA = lineOf(A), lB = lineOf(B);
    auto spanned = [&](const LineInfo& li, double lo, double hi) {
      Curve2d c;
      c.c = new Geom2d_TrimmedCurve(new Geom2d_Line(li.a, li.d), lo, hi);
      c.t0 = lo;
      c.t1 = hi;
      return c;
    };
    const Curve2d xa = lA.is ? spanned(lA, -reach, lA.len + reach) : *ca;
    const Curve2d xb = lB.is ? spanned(lB, -reach, lB.len + reach) : *cb;
    double bestD = 1e300;
    try {
      Geom2dAPI_InterCurveCurve inter(xa.c, xb.c, 1e-9);
      for (int k = 1; k <= inter.NbPoints(); ++k) {
        const gp_Pnt2d q = inter.Point(k);
        double d = 0;
        if (pickA) d += q.Distance(gp_Pnt2d(pickA->x, pickA->y));
        if (pickB) d += q.Distance(gp_Pnt2d(pickB->x, pickB->y));
        if (!pickA && !pickB)   // nearest the curves as drawn
          d = std::min(q.Distance(ca->c->Value(ca->t0)), q.Distance(ca->c->Value(ca->t1))) +
              std::min(q.Distance(cb->c->Value(cb->t0)), q.Distance(cb->c->Value(cb->t1)));
        if (d < bestD) {
          bestD = d;
          corner = q;
        }
      }
    } catch (const Standard_Failure&) {
    }
    if (bestD > 1e299) return "Fillet: the two curves do not meet or cross";
    // Each curve from its far end to the corner (a line reaching it if short).
    auto settle = [&](const LineInfo& li, std::optional<Curve2d>& c, const Point* pick, bool& keepHigh, double& uc) {
      double lo = c->t0, hi = c->t1;
      if (li.is) {
        uc = gp_Vec2d(li.a, corner).Dot(gp_Vec2d(li.d));
        lo = 0;
        hi = li.len;
        c = spanned(li, std::min(0.0, uc), std::max(li.len, uc));
      } else {
        uc = paramOf(*c, corner.X(), corner.Y());
      }
      if (pick) keepHigh = paramOf(*c, pick->x, pick->y) > uc;
      else keepHigh = hi - uc >= uc - lo;   // the longer side stays
    };
    settle(lA, ca, pickA, keepHighA, ucA);
    settle(lB, cb, pickB, keepHighB, ucB);
  }

  // The fillet's centre is where the curves' offsets (moved `radius` to one
  // side or the other) cross. Each offset is followed as a polyline first,
  // then each crossing is refined on the curves themselves.
  constexpr int kN = 400;
  auto offsetAt = [&](const Curve2d& c, double u, double side, gp_Pnt2d& q) {
    gp_Pnt2d p;
    gp_Vec2d d;
    c.c->D1(std::clamp(u, c.t0, c.t1), p, d);
    const double l = d.Magnitude();
    if (l < 1e-12) return false;
    q = gp_Pnt2d(p.X() - d.Y() / l * side * radius, p.Y() + d.X() / l * side * radius);
    return true;
  };
  struct Sample {
    double u;
    gp_Pnt2d q;
  };
  auto offsets = [&](const Curve2d& c, double side) {
    std::vector<Sample> out;
    for (int k = 0; k <= kN; ++k) {
      const double u = c.t0 + (c.t1 - c.t0) * k / kN;
      gp_Pnt2d q;
      if (offsetAt(c, u, side, q)) out.push_back({u, q});
    }
    return out;
  };
  struct Found {
    double score = 1e300;
    double ua = 0, ub = 0;
    gp_Pnt2d c, ta, tb;
  } best;
  for (double sa : {-1.0, 1.0})
    for (double sb : {-1.0, 1.0}) {
      const auto oa = offsets(*ca, sa), ob = offsets(*cb, sb);
      for (size_t i = 0; i + 1 < oa.size(); ++i)
        for (size_t j = 0; j + 1 < ob.size(); ++j) {
          const gp_Vec2d r(oa[i].q, oa[i + 1].q), q(ob[j].q, ob[j + 1].q), w(oa[i].q, ob[j].q);
          const double den = r.Crossed(q);
          if (std::abs(den) < 1e-15) continue;
          const double ta = w.Crossed(q) / den, tb = w.Crossed(r) / den;
          if (ta < -1e-9 || ta > 1 + 1e-9 || tb < -1e-9 || tb > 1 + 1e-9) continue;
          double u = oa[i].u + (oa[i + 1].u - oa[i].u) * ta, v = ob[j].u + (ob[j + 1].u - ob[j].u) * tb;
          // Newton on offsetA(u) = offsetB(v).
          bool ok = false;
          for (int it = 0; it < 30; ++it) {
            gp_Pnt2d pa, pb;
            if (!offsetAt(*ca, u, sa, pa) || !offsetAt(*cb, v, sb, pb)) break;
            const double fx = pa.X() - pb.X(), fy = pa.Y() - pb.Y();
            if (std::hypot(fx, fy) < 1e-11) {
              ok = true;
              break;
            }
            const double hu = 1e-7 * (ca->t1 - ca->t0), hv = 1e-7 * (cb->t1 - cb->t0);
            gp_Pnt2d pa2, pb2;
            if (!offsetAt(*ca, u + hu, sa, pa2) || !offsetAt(*cb, v + hv, sb, pb2)) break;
            const double j11 = (pa2.X() - pa.X()) / hu, j21 = (pa2.Y() - pa.Y()) / hu;
            const double j12 = -(pb2.X() - pb.X()) / hv, j22 = -(pb2.Y() - pb.Y()) / hv;
            const double det = j11 * j22 - j12 * j21;
            if (std::abs(det) < 1e-300) break;
            u = std::clamp(u - (j22 * fx - j12 * fy) / det, ca->t0, ca->t1);
            v = std::clamp(v - (-j21 * fx + j11 * fy) / det, cb->t0, cb->t1);
          }
          if (!ok) continue;
          // Both touch points inside their curves, off the corner.
          const double ma = 1e-7 * (ca->t1 - ca->t0), mb = 1e-7 * (cb->t1 - cb->t0);
          if (u <= (keepHighA ? ucA : ca->t0) + ma || u >= (keepHighA ? ca->t1 : ucA) - ma ||
              v <= (keepHighB ? ucB : cb->t0) + mb || v >= (keepHighB ? cb->t1 : ucB) - mb)
            continue;
          gp_Pnt2d cen;
          offsetAt(*ca, u, sa, cen);
          const gp_Pnt2d ta2 = ca->c->Value(u), tb2 = cb->c->Value(v);
          // Inside the corner: the fillet stays near it, both touch points on the short way round.
          const double score = cen.Distance(corner) + ta2.Distance(corner) + tb2.Distance(corner);
          if (score < best.score) best = {score, u, v, cen, ta2, tb2};
        }
    }
  if (best.score > 1e299) return "Fillet: the radius does not fit that corner";

  const Sketch backup = s;
  // Each curve keeps the part from its touch point to its far end.
  std::vector<int> replaced;
  auto cut = [&](int id, const Entity& e, const Curve2d& c, bool keepHigh, double u, const gp_Pnt2d& t) {
    const auto [startPt, endPt] = e.ends();
    if (e.type == EntityType::Line || e.type == EntityType::Arc) {
      // The end on the corner's side moves to the touch point (a line is
      // trimmed or extended to it); an end other curves use is left to them.
      const int moved = keepHigh ? startPt : endPt;
      bool usedElsewhere = false;
      for (int i = 0; i < static_cast<int>(s.entities.size()); ++i)
        if (i != id)
          for (int q : s.entityPoints(i)) usedElsewhere = usedElsewhere || q == moved;
      if (usedElsewhere) {
        const int np = newPoint(s, t);
        Entity& r = s.entities[id];
        (r.a == moved ? r.a : r.b) = np;
        return std::make_pair(id, np);
      }
      s.points[moved].x = t.X();
      s.points[moved].y = t.Y();
      return std::make_pair(id, moved);
    }
    const int np = newPoint(s, t);
    const int piece = keepHigh ? makePiece(s, e, c, u, c.t1, np, endPt) : makePiece(s, e, c, c.t0, u, startPt, np);
    // What held the old curve now holds the piece (the corner's own ties go below).
    for (auto& k : s.constraints)
      for (int& x : k.entities)
        if (x == id) x = piece;
    replaced.push_back(id);
    return std::make_pair(piece, np);
  };
  const auto [na, pt1] = cut(la, A, *ca, keepHighA, best.ua, best.ta);
  const auto [nb, pt2] = cut(lb, B, *cb, keepHighB, best.ub, best.tb);
  // The corner no longer exists: drop what tied the two ends together there,
  // and the lines' length dimensions, which measured to it.
  std::vector<Constraint> kept;
  for (const auto& k : s.constraints) {
    const bool joinsEnds = shared && k.type == ConstraintType::Coincident && k.points.size() == 2 &&
                           ((k.points[0] == ea && k.points[1] == eb) || (k.points[0] == eb && k.points[1] == ea));
    const bool lengthDim = (k.type == ConstraintType::Distance || k.type == ConstraintType::HorizontalDistance ||
                            k.type == ConstraintType::VerticalDistance) &&
                           k.points.empty() && k.entities.size() == 1 && (k.entities[0] == na || k.entities[0] == nb) &&
                           s.entities[k.entities[0]].type == EntityType::Line;
    const bool atCorner = shared && k.type == ConstraintType::Curvature && k.points.size() == 2 &&
                          (k.points[0] == ea || k.points[0] == eb || k.points[1] == ea || k.points[1] == eb);
    if (!joinsEnds && !lengthDim && !atCorner) kept.push_back(k);
  }
  s.constraints = std::move(kept);
  const int pc = newPoint(s, best.c);
  const gp_Vec2d v1(best.c, best.ta), v2(best.c, best.tb);
  const bool ccw = v1.Crossed(v2) > 0;
  int arc = s.addArc(pc, ccw ? pt1 : pt2, ccw ? pt2 : pt1);
  s.entities[arc].radius = radius;
  s.addConstraint({ConstraintType::Tangent, {}, {na, arc}});
  s.addConstraint({ConstraintType::Tangent, {}, {nb, arc}});
  s.addConstraint({ConstraintType::Radius, {}, {arc}, radius});
  if (!replaced.empty()) {
    int below = 0;
    for (int r : replaced) below += r < arc;
    s.removeEntities(replaced);
    arc -= below;
  }
  // A corner point nothing uses any more goes too.
  bool used = false;
  if (shared && ea < static_cast<int>(s.points.size())) {
    for (int i = 0; i < static_cast<int>(s.entities.size()); ++i)
      for (int q : s.entityPoints(i)) used = used || q == ea;
    if (!used && ea > 0 && ea == eb && replaced.empty()) s.removePoints({ea});
  }
  const SolveResult r = solve(s);
  if (!r.ok) {
    s = backup;
    return "Fillet: " + (r.message.empty() ? std::string("the result cannot be solved") : r.message);
  }
  if (arcOut) *arcOut = arc;
  return {};
}

std::string offsetCurve(Sketch& s, int entity, double distance, std::vector<int>* created) {
  if (entity < 0 || entity >= static_cast<int>(s.entities.size())) return "Offset: pick a curve";
  const Entity src = s.entities[entity];
  if (src.type != EntityType::Spline && src.type != EntityType::Ellipse) return "Offset: pick a spline or an ellipse";
  if (std::abs(distance) < 1e-9) return "Offset: the distance must not be zero";
  const Sketch flat = flattened(s);
  const auto c = curve2d(flat, entity);
  if (!c) return "Offset: that curve has no shape";
  int n = 24;
  if (!c->periodic) n = src.type == EntityType::Spline ? std::max(8, 4 * static_cast<int>(src.fit.size() - 1)) : 12;
  std::vector<gp_Pnt2d> pts;
  std::vector<gp_Vec2d> tans;
  const int count = c->periodic ? n : n + 1;
  for (int k = 0; k < count; ++k) {
    gp_Pnt2d p;
    gp_Vec2d d;
    c->c->D1(c->t0 + (c->t1 - c->t0) * k / n, p, d);
    if (d.Magnitude() < 1e-12) return "Offset: the curve has a sharp point";
    pts.push_back(p);
    tans.push_back(d / d.Magnitude());
  }
  double d = distance;
  if (c->periodic) {
    double area = 0;
    for (int k = 0; k < count; ++k) {
      const gp_Pnt2d &p = pts[k], &q = pts[(k + 1) % count];
      area += p.X() * q.Y() - p.Y() * q.X();
    }
    if (area < 0) d = -d;   // the right-hand side is outward for an anticlockwise loop
  }
  if (src.type == EntityType::Ellipse) {
    const Point &o = s.points[src.center], &a = s.points[src.a];
    const double A = std::hypot(a.x - o.x, a.y - o.y), B = std::abs(src.radius);
    // Inside an ellipse the offset folds over once it passes the tightest
    // curvature, B^2 / A at the ends of the long axis. Anticlockwise, the
    // right-hand side is outside.
    const double tight = std::min(A, B) * std::min(A, B) / std::max(A, B);
    if (d < 0 && -d >= tight - 1e-9) return "Offset: the distance is larger than the ellipse's tightest curve";
  }
  const Sketch backup = s;
  std::vector<int> fit;
  std::vector<Point> handles;
  for (int k = 0; k < count; ++k) {
    const gp_Vec2d nrm(tans[k].Y(), -tans[k].X());
    const gp_Pnt2d q = pts[k].Translated(nrm * d);
    fit.push_back(newPoint(s, q));
    handles.push_back({0, 0});
  }
  if (c->periodic) {
    fit.push_back(fit.front());
    handles.push_back({0, 0});
  } else {
    handles.front() = {tans.front().X(), tans.front().Y()};
    handles.back() = {tans.back().X(), tans.back().Y()};
  }
  const int id = s.addSpline(fit, src.construction, SplineKind::Fit);
  s.entities[id].handles = handles;
  if (curve(s, xyFrame(), id).IsNull()) {
    s = backup;
    return "Offset: the offset curve cannot be made at that distance";
  }
  // The copy follows the original from now on, the distance a dimension.
  Constraint link{ConstraintType::Offset, {}, {entity, id}, std::abs(d)};
  link.value2 = d > 0 ? 1 : -1;
  s.addConstraint(link);
  const SolveResult r = solve(s);
  if (!r.ok) {
    s = backup;
    return "Offset: " + (r.message.empty() ? std::string("the result cannot be solved") : r.message);
  }
  if (created) *created = {id};
  return {};
}

bool isCurveOffset(const Sketch& s, const Constraint& c) {
  if (c.type != ConstraintType::Offset || c.entities.size() != 2) return false;
  const int n = static_cast<int>(s.entities.size());
  if (c.entities[0] < 0 || c.entities[1] < 0 || c.entities[0] >= n || c.entities[1] >= n) return false;
  const Entity &o = s.entities[c.entities[0]], &cp = s.entities[c.entities[1]];
  return (o.type == EntityType::Spline || o.type == EntityType::Ellipse) && cp.type == EntityType::Spline &&
         cp.kind == SplineKind::Fit && cp.fit.size() >= 2;
}

bool refreshCurveOffsets(Sketch& s) {
  bool changed = false;
  std::optional<Sketch> flat;
  for (const auto& k : s.constraints) {
    if (k.driven || !isCurveOffset(s, k)) continue;
    if (!flat) flat = flattened(s);
    const auto c = curve2d(*flat, k.entities[0]);
    if (!c) continue;
    Entity& cp = s.entities[k.entities[1]];
    const bool closed = cp.fit.size() > 2 && cp.fit.front() == cp.fit.back();
    if (closed != c->periodic) continue;
    const int count = static_cast<int>(cp.fit.size()) - (closed ? 1 : 0), n = closed ? count : count - 1;
    if (n < 1) continue;
    const double d = std::abs(k.value) * (k.value2 < 0 ? -1 : 1);
    if (!closed) cp.handles.assign(cp.fit.size(), Point{0, 0});
    for (int i = 0; i < count; ++i) {
      gp_Pnt2d p;
      gp_Vec2d t;
      c->c->D1(c->t0 + (c->t1 - c->t0) * i / n, p, t);
      if (t.Magnitude() < 1e-12) continue;
      t /= t.Magnitude();
      const double x = p.X() + t.Y() * d, y = p.Y() - t.X() * d;
      Point& q = s.points[cp.fit[i]];
      if (std::hypot(q.x - x, q.y - y) > 1e-10) changed = true;
      q.x = x;
      q.y = y;
      if (!closed && (i == 0 || i == count - 1)) cp.handles[i] = {t.X(), t.Y()};
    }
  }
  return changed;
}

std::string setSplineHandle(Sketch& s, int spline, int index, double tx, double ty) {
  if (spline < 0 || spline >= static_cast<int>(s.entities.size()) || s.entities[spline].type != EntityType::Spline ||
      s.entities[spline].kind != SplineKind::Fit)
    return "tangent handles belong to fit point splines";
  Entity& e = s.entities[spline];
  if (index < 0 || index >= static_cast<int>(e.fit.size())) return "the spline has no such point";
  if (!std::isfinite(tx) || !std::isfinite(ty)) return "the handle must be a finite direction";
  e.handles.resize(e.fit.size(), Point{0, 0});
  e.handles[index] = {tx, ty};
  const bool closed = e.fit.size() > 2 && e.fit.front() == e.fit.back();
  if (closed && (index == 0 || index + 1 == static_cast<int>(e.fit.size()))) e.handles.front() = e.handles.back() = {tx, ty};
  bool any = false;
  for (const auto& h : e.handles) any = any || std::hypot(h.x, h.y) > 1e-12;
  if (!any) e.handles.clear();
  return {};
}

bool isHandleRule(const Sketch& s, const Constraint& c) {
  if (c.type != ConstraintType::TangentHandle || c.points.size() != 1 || c.entities.empty()) return false;
  const int ne = static_cast<int>(s.entities.size());
  if (c.entities[0] < 0 || c.entities[0] >= ne) return false;
  const Entity& sp = s.entities[c.entities[0]];
  if (sp.type != EntityType::Spline || sp.kind != SplineKind::Fit) return false;
  if (std::find(sp.fit.begin(), sp.fit.end(), c.points[0]) == sp.fit.end()) return false;
  const int mode = static_cast<int>(std::lround(c.value));
  if (mode == 0 || mode == 1) return c.entities.size() == 1;
  if (mode != 2 && mode != 3) return false;
  return c.entities.size() == 2 && c.entities[1] >= 0 && c.entities[1] < ne && s.entities[c.entities[1]].type == EntityType::Line;
}

bool refreshHandles(Sketch& s) {
  bool changed = false;
  for (const Constraint& c : s.constraints) {
    if (c.driven || !isHandleRule(s, c)) continue;
    const int spline = c.entities[0];
    const int mode = static_cast<int>(std::lround(c.value));
    double dx = 1, dy = 0;
    if (mode == 1) {
      dx = 0, dy = 1;
    } else if (mode >= 2) {
      const Entity& l = s.entities[c.entities[1]];
      const double lx = s.points[l.b].x - s.points[l.a].x, ly = s.points[l.b].y - s.points[l.a].y;
      const double n = std::hypot(lx, ly);
      if (n < 1e-12) continue;
      dx = (mode == 2 ? lx : -ly) / n;
      dy = (mode == 2 ? ly : lx) / n;
    }
    const std::vector<int> fit = s.entities[spline].fit;
    const bool closed = fit.size() > 2 && fit.front() == fit.back();
    for (int i = 0; i < static_cast<int>(fit.size()) - (closed ? 1 : 0); ++i) {
      if (fit[i] != c.points[0]) continue;
      const Entity& e = s.entities[spline];
      // The handle as it is: its own direction and length, or (not set) the
      // way the curve runs there at the natural speed.
      double tx = 0, ty = 0;
      if (i < static_cast<int>(e.handles.size())) tx = e.handles[i].x, ty = e.handles[i].y;
      double len = std::hypot(tx, ty);
      if (len < 1e-9) {
        len = 1;
        for (const SplineHandle& h : splineHandles(s, spline))
          if (h.index == i) tx = h.tx, ty = h.ty;
      }
      const double sg = tx * dx + ty * dy < 0 ? -1.0 : 1.0;
      const double nx = sg * dx * len, ny = sg * dy * len;
      if (std::hypot(nx - tx, ny - ty) < 1e-12 && i < static_cast<int>(e.handles.size()) &&
          std::hypot(e.handles[i].x, e.handles[i].y) > 1e-9)
        continue;
      if (setSplineHandle(s, spline, i, nx, ny).empty()) changed = true;
    }
  }
  return changed;
}

int projectToSurface(Sketch& s, const gp_Ax3& frame, const TopoDS_Shape& faces, const std::vector<int>& entities,
                     bool closest, const gp_Dir* direction) {
  if (faces.IsNull()) return 0;
  std::vector<TopoDS_Edge> made;
  for (int id : entities) {
    if (id < 0 || id >= static_cast<int>(s.entities.size()) || s.entities[id].included) continue;
    const TopoDS_Shape c = curve(s, frame, id);
    if (c.IsNull()) continue;
    if (closest) {
      // Each curve: points along it moved to the nearest point of the faces,
      // a smooth curve through them.
      for (TopExp_Explorer ex(c, TopAbs_EDGE); ex.More(); ex.Next()) {
        try {
          BRepAdaptor_Curve ec(TopoDS::Edge(ex.Current()));
          const int n = 40;
          TColgp_Array1OfPnt pts(1, n + 1);
          for (int k = 0; k <= n; ++k) {
            const gp_Pnt p = ec.Value(ec.FirstParameter() + (ec.LastParameter() - ec.FirstParameter()) * k / n);
            BRepExtrema_DistShapeShape d(BRepBuilderAPI_MakeVertex(p).Vertex(), faces);
            if (!d.IsDone() || d.NbSolution() == 0) throw Standard_Failure("no closest point");
            pts.SetValue(k + 1, d.PointOnShape2(1));
          }
          const bool closed = pts(1).Distance(pts(n + 1)) < 1e-7;
          if (closed) {
            TColgp_Array1OfPnt open(1, n);
            for (int k = 1; k <= n; ++k) open.SetValue(k, pts(k));
            Handle(TColgp_HArray1OfPnt) h = new TColgp_HArray1OfPnt(open);
            GeomAPI_Interpolate interp(h, true, 1e-7);
            interp.Perform();
            if (interp.IsDone()) made.push_back(BRepBuilderAPI_MakeEdge(interp.Curve()).Edge());
          } else {
            GeomAPI_PointsToBSpline fit(pts, 3, 8, GeomAbs_C2, 1e-6);
            if (fit.IsDone()) made.push_back(BRepBuilderAPI_MakeEdge(fit.Curve()).Edge());
          }
        } catch (const Standard_Failure&) {
        }
      }
      continue;
    }
    try {
      // Straight along the sketch normal or the direction (both ways), onto the faces.
      BRepProj_Projection proj(c, faces, direction ? *direction : frame.Direction());
      for (; proj.More(); proj.Next())
        for (TopExp_Explorer x(proj.Current(), TopAbs_EDGE); x.More(); x.Next()) made.push_back(TopoDS::Edge(x.Current()));
    } catch (const Standard_Failure&) {
    }
  }
  return made.empty() ? 0 : includeEdges(s, frame, made);
}

std::optional<ProjectedEllipse> projectedEllipse(const TopoDS_Edge& edge, const gp_Ax3& frame) {
  if (edge.IsNull() || BRep_Tool::Degenerated(edge)) return std::nullopt;
  try {
    BRepAdaptor_Curve c(edge);
    // The curve as centre + a cos t + b sin t.
    gp_Pnt centre;
    gp_Vec a, b;
    if (c.GetType() == GeomAbs_Circle) {
      const gp_Circ k = c.Circle();
      if (std::abs(k.Axis().Direction().Dot(frame.Direction())) > 1 - 1e-9) return std::nullopt;   // square on: a circle
      centre = k.Location();
      a = gp_Vec(k.XAxis().Direction()) * k.Radius();
      b = gp_Vec(k.YAxis().Direction()) * k.Radius();
    } else if (c.GetType() == GeomAbs_Ellipse) {
      const gp_Elips k = c.Ellipse();
      centre = k.Location();
      a = gp_Vec(k.XAxis().Direction()) * k.MajorRadius();
      b = gp_Vec(k.YAxis().Direction()) * k.MinorRadius();
    } else {
      return std::nullopt;
    }
    // Seen along the normal: two conjugate half diameters; the half axes are
    // where the radius is longest and shortest.
    const gp_Vec X(frame.XDirection()), Y(frame.YDirection());
    const double ax = a.Dot(X), ay = a.Dot(Y), bx = b.Dot(X), by = b.Dot(Y);
    const double t0 = 0.5 * std::atan2(2 * (ax * bx + ay * by), (ax * ax + ay * ay) - (bx * bx + by * by));
    double ux = ax * std::cos(t0) + bx * std::sin(t0), uy = ay * std::cos(t0) + by * std::sin(t0);
    double vx = -ax * std::sin(t0) + bx * std::cos(t0), vy = -ay * std::sin(t0) + by * std::cos(t0);
    if (std::hypot(vx, vy) > std::hypot(ux, uy)) {
      std::swap(ux, vx);
      std::swap(uy, vy);
    }
    ProjectedEllipse out;
    out.minor = std::hypot(vx, vy);
    if (out.minor < 1e-7 || std::hypot(ux, uy) < 1e-7) return std::nullopt;   // edge on
    toSketch(frame, centre, out.cx, out.cy);
    out.ax = out.cx + ux;
    out.ay = out.cy + uy;
    const double f = c.FirstParameter(), l = c.LastParameter();
    const gp_Pnt p0 = c.Value(f), p1 = c.Value(l);
    out.full = p0.Distance(p1) < 1e-7;
    if (!out.full) {
      // Anticlockwise as seen in the sketch: by which way the middle lies.
      double x0, y0, xm, ym, x1, y1;
      toSketch(frame, p0, x0, y0);
      toSketch(frame, c.Value((f + l) / 2), xm, ym);
      toSketch(frame, p1, x1, y1);
      const double turn = (xm - x0) * (y1 - ym) - (ym - y0) * (x1 - xm);
      const bool ccw = turn > 0;
      out.sx = ccw ? x0 : x1;
      out.sy = ccw ? y0 : y1;
      out.ex = ccw ? x1 : x0;
      out.ey = ccw ? y1 : y0;
    }
    return out;
  } catch (const Standard_Failure&) {
    return std::nullopt;
  }
}

int includeEdges(Sketch& s, const gp_Ax3& frame, const std::vector<TopoDS_Edge>& edges,
                 const std::vector<std::string>& sources) {
  int made = 0;
  size_t index = 0;
  auto fixedPoint = [&](const gp_Pnt& p) {
    double x, y;
    toSketch(frame, p, x, y);
    const int i = s.addPoint(x, y);
    s.points[i].z = gp_Vec(frame.Location(), p).Dot(gp_Vec(frame.Direction()));
    s.addConstraint({ConstraintType::Fix, {i}, {}, x, y});
    return i;
  };
  auto mark = [&](int e) {
    s.entities[e].projected = true;
    s.entities[e].included = true;
    if (index - 1 < sources.size()) s.entities[e].source = sources[index - 1];
    ++made;
  };
  for (const auto& edge : edges) {
    ++index;
    if (edge.IsNull() || BRep_Tool::Degenerated(edge)) continue;
    try {
      BRepAdaptor_Curve c(edge);
      const double t0 = c.FirstParameter(), t1 = c.LastParameter();
      const gp_Pnt p0 = c.Value(t0), p1 = c.Value(t1);
      if (c.GetType() == GeomAbs_Line) {
        if (p0.Distance(p1) < 1e-7) continue;
        mark(s.addLine(fixedPoint(p0), fixedPoint(p1)));
        continue;
      }
      if (c.GetType() == GeomAbs_Circle && std::abs(c.Circle().Axis().Direction().Dot(frame.Direction())) > 1 - 1e-9) {
        const gp_Circ circ = c.Circle();
        const int centre = fixedPoint(circ.Location());
        if (p0.Distance(p1) < 1e-7) {
          const int e = s.addCircleAt(centre, circ.Radius());
          s.addConstraint({ConstraintType::Radius, {}, {e}, circ.Radius()});
          mark(e);
          continue;
        }
        // Stored anticlockwise seen from the sketch normal.
        double cx, cy, x0, y0, xm, ym, x1, y1;
        toSketch(frame, circ.Location(), cx, cy);
        toSketch(frame, p0, x0, y0);
        toSketch(frame, c.Value((t0 + t1) / 2), xm, ym);
        toSketch(frame, p1, x1, y1);
        auto ang = [&](double px, double py) { return std::atan2(py - cy, px - cx); };
        double sm = ang(xm, ym) - ang(x0, y0), s1 = ang(x1, y1) - ang(x0, y0);
        while (sm <= 0) sm += 2 * kPi;
        while (s1 <= 0) s1 += 2 * kPi;
        const int a = fixedPoint(p0), b = fixedPoint(p1);
        mark(sm < s1 ? s.addArc(centre, a, b) : s.addArc(centre, b, a));
        continue;
      }
      // Anything else: a fixed spline through points along it, in 3D.
      const int n = 32;
      const bool closed = p0.Distance(p1) < 1e-7;
      std::vector<int> fit;
      for (int k = 0; k < (closed ? n : n + 1); ++k) fit.push_back(fixedPoint(c.Value(t0 + (t1 - t0) * k / n)));
      if (closed) fit.push_back(fit.front());
      mark(s.addSpline(fit));
    } catch (const Standard_Failure&) {
    }
  }
  return made;
}

namespace {

// The end of `entity` nearest (x, y) must be free (no other curve uses it).
bool endIsFree(const Sketch& s, int entity, int endPt) {
  for (int i = 0; i < static_cast<int>(s.entities.size()); ++i)
    if (i != entity)
      for (int q : s.entityPoints(i))
        if (q == endPt) return false;
  return true;
}

std::string finishExtend(Sketch& s, const Sketch& backup, int entity, int endPt, const Point& to, int target) {
  s.points[endPt].x = to.x;
  s.points[endPt].y = to.y;
  // A length dimension on the curve changes: drop it; keep the end on the target.
  std::erase_if(s.constraints, [&](const Constraint& k) {
    return k.type == ConstraintType::Distance && k.points.empty() && k.entities.size() == 1 && k.entities[0] == entity;
  });
  s.addConstraint({ConstraintType::PointOnEntity, {endPt}, {target}});
  const SolveResult r = solve(s);
  if (!r.ok) {
    s = backup;
    return "Extend: " + (r.message.empty() ? std::string("the result cannot be solved") : r.message);
  }
  return {};
}

} // namespace

std::string extendCurve(Sketch& s, int entity, double x, double y) {
  if (entity < 0 || entity >= static_cast<int>(s.entities.size())) return "Extend: click a curve near the end to extend";
  const Entity e = s.entities[entity];
  if (e.type == EntityType::Line) {
    // Lines and circles / arcs in closed form first; then curves without one.
    const Point pa = s.points[e.a], pb = s.points[e.b];
    const bool atB = std::hypot(x - pb.x, y - pb.y) < std::hypot(x - pa.x, y - pa.y);
    const int endPt = atB ? e.b : e.a;
    if (!endIsFree(s, entity, endPt)) return "Extend: that end is connected to another curve";
    const Point from = atB ? pb : pa;
    double dx = atB ? pb.x - pa.x : pa.x - pb.x, dy = atB ? pb.y - pa.y : pa.y - pb.y;
    const double len = std::hypot(dx, dy);
    if (len < 1e-12) return "Extend: the line has no length";
    dx /= len;
    dy /= len;
    // A long ray from the end, as a line in a copy of the sketch.
    Sketch ray = s;
    for (auto& p : ray.points) p.z = 0;
    const int far = ray.addPoint(from.x + dx * 1e4, from.y + dy * 1e4);
    const int near = ray.addPoint(from.x, from.y);
    const int rayLine = ray.addLine(near, far);
    double best = 1e300;
    int target = -1;
    Point hit{};
    for (int j = 0; j < static_cast<int>(s.entities.size()); ++j) {
      if (j == entity) continue;
      for (const auto& q : crossings(ray, rayLine, j)) {
        const double t = (q.x - from.x) * dx + (q.y - from.y) * dy;
        if (t > 1e-7 && t < best) {
          best = t;
          target = j;
          hit = q;
        }
      }
    }
    if (target < 0) return "Extend: nothing to extend to in that direction";
    const Sketch backup = s;
    return finishExtend(s, backup, entity, endPt, hit, target);
  }
  if (e.type == EntityType::Arc) {
    const Point c = s.points[e.center], pa = s.points[e.a], pb = s.points[e.b];
    const bool atB = std::hypot(x - pb.x, y - pb.y) < std::hypot(x - pa.x, y - pa.y);
    const int endPt = atB ? e.b : e.a;
    if (!endIsFree(s, entity, endPt)) return "Extend: that end is connected to another curve";
    const double twoPi = 2 * kPi;
    auto norm = [&](double v) { return v - twoPi * std::floor(v / twoPi); };
    const double a0 = std::atan2(pa.y - c.y, pa.x - c.x), a1 = std::atan2(pb.y - c.y, pb.x - c.x);
    const double span = norm(a1 - a0);
    // The whole circle in a copy: where others cross it.
    Sketch whole = s;
    for (auto& p : whole.points) p.z = 0;
    whole.entities[entity].type = EntityType::Circle;
    double best = 1e300;
    int target = -1;
    Point hit{};
    for (int j = 0; j < static_cast<int>(s.entities.size()); ++j) {
      if (j == entity) continue;
      for (const auto& q : crossings(whole, entity, j)) {
        const double ang = std::atan2(q.y - c.y, q.x - c.x);
        // How far round from the end, going away from the arc.
        const double d = atB ? norm(ang - a1) : norm(a0 - ang);
        if (d > 1e-7 && d < twoPi - span - 1e-7 && d < best) {
          best = d;
          target = j;
          hit = q;
        }
      }
    }
    if (target < 0) return "Extend: nothing to extend to round that way";
    const Sketch backup = s;
    return finishExtend(s, backup, entity, endPt, hit, target);
  }
  if (e.type == EntityType::Ellipse && e.isEllipticalArc()) {
    // An elliptical arc: on round its ellipse (anticlockwise from fit[0] to
    // fit[1]) to the first crossing beyond the clicked end.
    const Point pa = s.points[e.fit[0]], pb = s.points[e.fit[1]];
    const bool atB = std::hypot(x - pb.x, y - pb.y) < std::hypot(x - pa.x, y - pa.y);
    const int endPt = atB ? e.fit[1] : e.fit[0];
    if (!endIsFree(s, entity, endPt)) return "Extend: that end is connected to another curve";
    Sketch whole = flattened(s);
    whole.entities[entity].fit.clear();
    const auto c = curve2d(whole, entity);
    if (!c || !c->periodic) return "Extend: that ellipse has no shape";
    const double period = c->t1 - c->t0;
    auto norm = [&](double v) { return v - period * std::floor(v / period); };
    const double u0 = paramOf(*c, pa.x, pa.y), u1 = paramOf(*c, pb.x, pb.y);
    const double span = norm(u1 - u0);
    double best = 1e300;
    int target = -1;
    Point hit{};
    for (int j = 0; j < static_cast<int>(s.entities.size()); ++j) {
      if (j == entity) continue;
      for (const auto& q : crossingsOf(whole, entity, *c, j)) {
        const double u = paramOf(*c, q.x, q.y);
        const double d = atB ? norm(u - u1) : norm(u0 - u);
        if (d > 1e-7 && d < period - span - 1e-7 && d < best) {
          best = d;
          target = j;
          hit = q;
        }
      }
    }
    if (target < 0) return "Extend: nothing to extend to round that way";
    const Sketch backup = s;
    return finishExtend(s, backup, entity, endPt, hit, target);
  }
  if (e.type == EntityType::Spline && e.kind != SplineKind::Conic && e.fit.size() >= 2 &&
      e.fit.front() != e.fit.back()) {
    // A spline: it carries on from the clicked end along its circle of
    // curvature there (straight when it is flat) to the first curve it
    // meets, which becomes its new end point.
    const Sketch flat = flattened(s);
    const auto c = curve2d(flat, entity);
    if (!c) return "Extend: that spline has no shape";
    const Point pa = s.points[e.fit.front()], pb = s.points[e.fit.back()];
    const bool atB = std::hypot(x - pb.x, y - pb.y) < std::hypot(x - pa.x, y - pa.y);
    const int endPt = atB ? e.fit.back() : e.fit.front();
    if (!endIsFree(s, entity, endPt)) return "Extend: that end is connected to another curve";
    gp_Pnt2d p;
    gp_Vec2d v, acc;
    c->c->D2(atB ? c->t1 : c->t0, p, v, acc);
    if (v.Magnitude() < 1e-12) return "Extend: the spline has no direction at that end";
    if (!atB) v.Reverse();   // travelling away from the curve
    const double speed = v.Magnitude();
    const double k = (v.X() * acc.Y() - v.Y() * acc.X()) / (speed * speed * speed);   // signed curvature
    const gp_Vec2d t = v / speed, left(-t.Y(), t.X());
    Sketch probe = flat;
    const int start = probe.addPoint(p.X(), p.Y());
    int path = -1;
    gp_Pnt2d centre;
    const bool round = std::abs(k) > 1e-6;
    if (round) {
      centre = p.Translated(left * (1 / k));
      path = probe.addCircleAt(probe.addPoint(centre.X(), centre.Y()), 1 / std::abs(k));
    } else {
      path = probe.addLine(start, probe.addPoint(p.X() + t.X() * 1e4, p.Y() + t.Y() * 1e4));
    }
    const double a0 = std::atan2(p.Y() - centre.Y(), p.X() - centre.X());
    double best = 1e300;
    int target = -1;
    Point hit{};
    for (int j = 0; j < static_cast<int>(s.entities.size()); ++j) {
      if (j == entity) continue;
      for (const auto& q : crossings(probe, path, j)) {
        double d;
        if (round) {
          const double ang = std::atan2(q.y - centre.Y(), q.x - centre.X());
          double turn = k > 0 ? ang - a0 : a0 - ang;   // anticlockwise when it bends left
          turn -= 2 * kPi * std::floor(turn / (2 * kPi));
          d = turn;
        } else {
          d = (q.x - p.X()) * t.X() + (q.y - p.Y()) * t.Y();
        }
        if (d > 1e-7 && d < best) {
          best = d;
          target = j;
          hit = q;
        }
      }
    }
    if (target < 0) return "Extend: nothing to extend to in that direction";
    const Sketch backup = s;
    Entity& sp = s.entities[entity];
    const int np = s.addPoint(hit.x, hit.y);
    // The old end stays as a point the curve passes through (or a frame point).
    if (atB) {
      sp.fit.push_back(np);
      if (!sp.handles.empty()) sp.handles.push_back({0, 0});
    } else {
      sp.fit.insert(sp.fit.begin(), np);
      if (!sp.handles.empty()) sp.handles.insert(sp.handles.begin(), Point{0, 0});
    }
    sp.a = sp.fit.front();
    sp.b = sp.fit.back();
    s.addConstraint({ConstraintType::PointOnEntity, {np}, {target}});
    const SolveResult r = solve(s);
    if (!r.ok || curve(s, xyFrame(), entity).IsNull()) {
      s = backup;
      return "Extend: " + (r.message.empty() ? std::string("the result cannot be solved") : r.message);
    }
    return {};
  }
  if (e.type == EntityType::Spline && e.kind == SplineKind::Conic) return "Extend: a conic cannot be extended";
  return "Extend: click near the free end of a line, arc, elliptical arc or spline";
}

int sectionCurves(Sketch& s, const gp_Ax3& frame, const TopoDS_Shape& body, const std::string& source) {
  std::vector<TopoDS_Edge> edges;
  try {
    BRepAlgoAPI_Section section(body, gp_Pln(frame), false);
    section.Approximation(true);
    section.Build();
    if (section.IsDone())
      for (TopExp_Explorer x(section.Shape(), TopAbs_EDGE); x.More(); x.Next()) edges.push_back(TopoDS::Edge(x.Current()));
  } catch (const Standard_Failure&) {
  }
  auto fixed = [&](double x, double y) {
    const int p = s.addPoint(x, y);
    s.addConstraint({ConstraintType::Fix, {p}, {}, x, y});
    return p;
  };
  auto fixedAt = [&](const gp_Pnt& w) {
    double x = 0, y = 0;
    toSketch(frame, w, x, y);
    return fixed(x, y);
  };
  int made = 0;
  for (const TopoDS_Edge& edge : edges) {
    BRepAdaptor_Curve c(edge);
    const double t0 = c.FirstParameter(), t1 = c.LastParameter();
    const gp_Pnt w0 = c.Value(t0), w1 = c.Value(t1);
    const bool closed = w0.Distance(w1) < 1e-7;
    int e = -1;
    if (c.GetType() == GeomAbs_Line) {
      if (closed) continue;
      const int a = fixedAt(w0);
      e = s.addLine(a, fixedAt(w1));
    } else if (c.GetType() == GeomAbs_Circle) {
      const gp_Circ circ = c.Circle();
      const int centre = fixedAt(circ.Location());
      if (closed) {
        e = s.addCircleAt(centre, circ.Radius());
      } else {
        // Arcs run anticlockwise in the sketch: start where that holds.
        double cx = 0, cy = 0, ax = 0, ay = 0, mx = 0, my = 0;
        toSketch(frame, circ.Location(), cx, cy);
        toSketch(frame, w0, ax, ay);
        toSketch(frame, c.Value((t0 + t1) / 2), mx, my);
        const bool ccw = (ax - cx) * (my - cy) - (ay - cy) * (mx - cx) > 0;
        const int a = fixedAt(ccw ? w0 : w1);
        e = s.addArc(centre, a, fixedAt(ccw ? w1 : w0));
        s.entities[e].radius = circ.Radius();
      }
      s.addConstraint({ConstraintType::Radius, {}, {e}, circ.Radius()});
    } else if (const auto el = c.GetType() == GeomAbs_Ellipse ? projectedEllipse(edge, frame) : std::nullopt) {
      const int centre = fixed(el->cx, el->cy), a = fixed(el->ax, el->ay);
      e = el->full ? s.addEllipse(centre, a, el->minor)
                   : s.addEllipticalArc(centre, a, el->minor, fixed(el->sx, el->sy), fixed(el->ex, el->ey));
      s.addConstraint({ConstraintType::Radius, {}, {e}, el->minor});
    } else {
      const int n = 32;
      std::vector<int> fit;
      for (int k = 0; k <= n - (closed ? 1 : 0); ++k) fit.push_back(fixedAt(c.Value(t0 + (t1 - t0) * k / n)));
      if (closed) fit.push_back(fit.front());
      e = s.addSpline(fit);
    }
    s.entities[e].projected = true;
    s.entities[e].source = source;
    ++made;
  }
  return made;
}

} // namespace tsr::sketch
