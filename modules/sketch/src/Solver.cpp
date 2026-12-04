// Sketch constraint solver.
//
// Unknowns: x, y of every point except the origin and locked points, and the
// radius of every circle/arc. Each constraint contributes one or two residual
// equations. Gauss-Newton with minimum-norm steps (complete orthogonal
// decomposition) moves the geometry as little as possible, which is what
// makes an under-constrained sketch keep its drawn shape. The Jacobian is
// numeric (central differences); sketches are small.
//
// Degrees of freedom: n - rank(J). A parameter is fully determined when its
// row of the Jacobian's null space is zero.
#include "tsr/sketch/Sketch.h"

#include <Eigen/Dense>
#include <Eigen/Sparse>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <numbers>
#include <set>

namespace tsr::sketch {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kTol = 1e-10;   // residual (cm / rad)
constexpr double kRankTol = 1e-7;

struct Layout {
  std::vector<int> px, py;   // param index per point, -1 if not a parameter
  std::vector<int> pz;       // 3D sketches: the point's height too (-1: kept)
  std::vector<int> rad;      // param index per entity radius, -1 if none
  int n = 0;
};

Layout makeLayout(const Sketch& s, const std::set<int>& locked) {
  Layout L;
  L.px.assign(s.points.size(), -1);
  L.py.assign(s.points.size(), -1);
  L.pz.assign(s.points.size(), -1);
  L.rad.assign(s.entities.size(), -1);
  // In a 3D sketch heights are unknowns too, except on included body edges.
  std::vector<bool> keepZ(s.points.size(), !s.isSpace());
  for (const auto& e : s.entities)
    if (e.included)
      for (int p : s.entityPoints(static_cast<int>(&e - &s.entities[0])))
        if (p >= 0 && p < static_cast<int>(keepZ.size())) keepZ[p] = true;
  for (size_t i = 1; i < s.points.size(); ++i)
    if (!locked.count(static_cast<int>(i))) {
      L.px[i] = L.n++;
      L.py[i] = L.n++;
      if (!keepZ[i]) L.pz[i] = L.n++;
    }
  for (size_t i = 0; i < s.entities.size(); ++i)
    if (isRound(s.entities[i].type) || s.entities[i].type == EntityType::Ellipse) L.rad[i] = L.n++;
  return L;
}

Eigen::VectorXd pack(const Sketch& s, const Layout& L) {
  Eigen::VectorXd q(L.n);
  for (size_t i = 0; i < s.points.size(); ++i) {
    if (L.px[i] >= 0) q[L.px[i]] = s.points[i].x;
    if (L.py[i] >= 0) q[L.py[i]] = s.points[i].y;
    if (L.pz[i] >= 0) q[L.pz[i]] = s.points[i].z;
  }
  for (size_t i = 0; i < s.entities.size(); ++i)
    if (L.rad[i] >= 0) q[L.rad[i]] = s.entities[i].radius;
  return q;
}

void unpack(Sketch& s, const Layout& L, const Eigen::VectorXd& q) {
  for (size_t i = 0; i < s.points.size(); ++i) {
    if (L.px[i] >= 0) s.points[i].x = q[L.px[i]];
    if (L.py[i] >= 0) s.points[i].y = q[L.py[i]];
    if (L.pz[i] >= 0) s.points[i].z = q[L.pz[i]];
  }
  for (size_t i = 0; i < s.entities.size(); ++i)
    if (L.rad[i] >= 0) s.entities[i].radius = q[L.rad[i]];
}

double wrapAngle(double a) {
  // remainder, not a loop: a huge typed angle must not spin forever.
  return std::isfinite(a) ? std::remainder(a, 2 * kPi) : a;
}

// Evaluates every residual for the geometry in `s`.
class Residuals {
public:
  explicit Residuals(const Sketch& s) : s_(s), space_(s.isSpace()) {}
  Residuals(const Sketch& s, bool space) : s_(s), space_(space) {}

  std::vector<double> operator()() const {
    std::vector<double> r;
    // Arcs: both ends lie on the arc's circle.
    for (size_t i = 0; i < s_.entities.size(); ++i) {
      const Entity& e = s_.entities[i];
      if (e.type != EntityType::Arc) continue;
      r.push_back(dist(e.a, e.center) - e.radius);
      r.push_back(dist(e.b, e.center) - e.radius);
    }
    // Elliptical arcs: both ends lie on the ellipse.
    for (size_t i = 0; i < s_.entities.size(); ++i)
      if (s_.entities[i].isEllipticalArc())
        for (int p : s_.entities[i].fit) r.push_back(onEllipse(p, static_cast<int>(i)));
    for (const auto& c : s_.constraints) add(c, r);
    return r;
  }

  // The residuals in blocks, in the order operator() gives them: one block
  // per arc, per elliptical arc and per constraint. A block reads only the
  // points and curves it names, which lets the Jacobian be filled block by
  // block (see System::jacobian).
  struct Block {
    enum Kind { Arc, EllipticalArc, Rule } kind;
    int index;   // the entity, or the constraint
  };
  std::vector<Block> blocks() const {
    std::vector<Block> out;
    for (size_t i = 0; i < s_.entities.size(); ++i)
      if (s_.entities[i].type == EntityType::Arc) out.push_back({Block::Arc, static_cast<int>(i)});
    for (size_t i = 0; i < s_.entities.size(); ++i)
      if (s_.entities[i].isEllipticalArc()) out.push_back({Block::EllipticalArc, static_cast<int>(i)});
    for (size_t i = 0; i < s_.constraints.size(); ++i) out.push_back({Block::Rule, static_cast<int>(i)});
    return out;
  }
  void evaluate(const Block& b, std::vector<double>& r) const {
    if (b.kind == Block::Rule) {
      add(s_.constraints[b.index], r);
      return;
    }
    const Entity& e = s_.entities[b.index];
    if (b.kind == Block::Arc) {
      r.push_back(dist(e.a, e.center) - e.radius);
      r.push_back(dist(e.b, e.center) - e.radius);
    } else {
      for (int p : e.fit) r.push_back(onEllipse(p, b.index));
    }
  }

  // Number of residual rows a constraint contributes.
  int rows(const Constraint& c) const {
    std::vector<double> r;
    add(c, r);
    return static_cast<int>(r.size());
  }

private:
  const Point& P(int i) const { return s_.points.at(i); }
  const Entity& E(int i) const { return s_.entities.at(i); }
  // In a 3D sketch lengths and distances are in space.
  double dist(int a, int b) const {
    return space_ ? std::hypot(P(a).x - P(b).x, P(a).y - P(b).y, P(a).z - P(b).z)
                  : std::hypot(P(a).x - P(b).x, P(a).y - P(b).y);
  }
  void dir3(int line, double& dx, double& dy, double& dz) const {
    const Entity& e = E(line);
    dx = P(e.b).x - P(e.a).x;
    dy = P(e.b).y - P(e.a).y;
    dz = space_ ? P(e.b).z - P(e.a).z : 0;
  }
  void dir(int line, double& dx, double& dy) const {
    const Entity& e = E(line);
    dx = P(e.b).x - P(e.a).x;
    dy = P(e.b).y - P(e.a).y;
  }
  double len(int line) const {
    double dx, dy, dz;
    dir3(line, dx, dy, dz);
    return std::hypot(dx, dy, dz);
  }
  double pointLineDistance(int p, int line) const {   // signed
    double dx, dy;
    dir(line, dx, dy);
    const double l = std::max(std::hypot(dx, dy), 1e-12);
    const Point& a = P(E(line).a);
    return (dx * (P(p).y - a.y) - dy * (P(p).x - a.x)) / l;
  }
  // How far a point is off a line in space: the three components of the
  // offset across the line (two of them independent).
  void offLine3(int p, int line, std::vector<double>& r) const {
    double dx, dy, dz;
    dir3(line, dx, dy, dz);
    const double l = std::max(std::hypot(dx, dy, dz), 1e-12);
    const Point& a = P(E(line).a);
    const double vx = P(p).x - a.x, vy = P(p).y - a.y, vz = P(p).z - a.z;
    r.push_back((vy * dz - vz * dy) / l);
    r.push_back((vz * dx - vx * dz) / l);
    r.push_back((vx * dy - vy * dx) / l);
  }
  bool isRound(int e) const { return sketch::isRound(E(e).type); }
  // How far a point is off an ellipse: in its own axes (s/A)^2 + (t/B)^2 = 1,
  // scaled to a distance.
  double onEllipse(int p, int ellipse) const {
    const Entity& el = E(ellipse);
    const double ux = P(el.a).x - P(el.center).x, uy = P(el.a).y - P(el.center).y;
    const double A = std::max(std::hypot(ux, uy), 1e-12), B = std::max(std::abs(el.radius), 1e-12);
    const double dx = P(p).x - P(el.center).x, dy = P(p).y - P(el.center).y;
    const double s = (dx * ux + dy * uy) / A, t = (-dx * uy + dy * ux) / A;
    return (std::hypot(s / A, t / B) - 1) * std::min(A, B);
  }
  // An end point two lines/arcs have in common, or -1.
  int sharedEnd(int e0, int e1) const {
    const auto [a0, a1] = E(e0).ends();
    const auto [b0, b1] = E(e1).ends();
    for (int p : {a0, a1})
      if (p >= 0 && (p == b0 || p == b1)) return p;
    return -1;
  }
  // Like sharedEnd, but ends held together by a Coincident constraint count
  // too: the first curve's end.
  int joinedEnd(int e0, int e1) const {
    if (const int sp = sharedEnd(e0, e1); sp >= 0) return sp;
    const auto [a0, a1] = E(e0).ends();
    const auto [b0, b1] = E(e1).ends();
    for (const auto& k : s_.constraints)
      if (k.type == ConstraintType::Coincident && k.points.size() == 2)
        for (int p : {a0, a1})
          for (int q : {b0, b1})
            if (p >= 0 && q >= 0 && ((k.points[0] == p && k.points[1] == q) || (k.points[0] == q && k.points[1] == p))) return p;
    return -1;
  }
  // An ellipse's outward normal at a point on it (unit).
  void ellipseNormal(int ellipse, int p, double& nx, double& ny) const {
    const Entity& el = E(ellipse);
    const double ux = P(el.a).x - P(el.center).x, uy = P(el.a).y - P(el.center).y;
    const double A = std::max(std::hypot(ux, uy), 1e-12), B = std::max(std::abs(el.radius), 1e-12);
    const double dx = P(p).x - P(el.center).x, dy = P(p).y - P(el.center).y;
    const double s = (dx * ux + dy * uy) / A, t = (-dx * uy + dy * ux) / A;
    const double gs = s / (A * A), gt = t / (B * B);   // gradient in the ellipse's own axes
    nx = (gs * ux - gt * uy) / A;
    ny = (gs * uy + gt * ux) / A;
    const double l = std::max(std::hypot(nx, ny), 1e-300);
    nx /= l;
    ny /= l;
  }
  // A curve's unit normal at its end point p: lines (left of a -> b), arcs
  // (along the radius), ellipses (outward).
  bool normalAt(int e, int p, double& nx, double& ny) const {
    if (E(e).type == EntityType::Line) {
      double dx, dy;
      dir(e, dx, dy);
      const double l = std::max(std::hypot(dx, dy), 1e-12);
      nx = -dy / l;
      ny = dx / l;
      return true;
    }
    if (isRound(e)) {
      const Point& c = P(E(e).center);
      const double dx = P(p).x - c.x, dy = P(p).y - c.y, l = std::max(std::hypot(dx, dy), 1e-12);
      nx = dx / l;
      ny = dy / l;
      return true;
    }
    if (E(e).type == EntityType::Ellipse) {
      ellipseNormal(e, p, nx, ny);
      return true;
    }
    return false;
  }

  // Two points from a constraint: explicit points, or a line's ends.
  bool pointPair(const Constraint& c, int& a, int& b) const {
    if (c.points.size() >= 2) {
      a = c.points[0];
      b = c.points[1];
      return true;
    }
    if (c.entities.size() == 1 && E(c.entities[0]).type == EntityType::Line) {
      a = E(c.entities[0]).a;
      b = E(c.entities[0]).b;
      return true;
    }
    return false;
  }

  void add(const Constraint& c, std::vector<double>& r) const {
    if (c.driven) return;   // reference only: it follows the geometry
    const auto& p = c.points;
    const auto& e = c.entities;
    auto bad = [&] { throw SketchError(std::string("malformed '") + typeName(c.type) + "' constraint"); };
    // Curvature (G2) at a spline's end: the solver keeps the ends together;
    // the spline's shape there (direction and bend) is matched when it is
    // built (SketchGeometry).
    if (c.type == ConstraintType::Curvature) {
      if (p.size() != 2 || e.size() != 2 || E(e[0]).type != EntityType::Spline || E(e[0]).kind != SplineKind::Fit ||
          e[0] == e[1])
        bad();
      r.push_back(P(p[0]).x - P(p[1]).x);
      r.push_back(P(p[0]).y - P(p[1]).y);
      return;
    }
    // A tangent handle's direction is set where handles are refreshed
    // (refreshHandles); the points it sits on are not moved by it.
    if (c.type == ConstraintType::TangentHandle) {
      if (!isHandleRule(s_, c)) bad();
      return;
    }
    // An offset copy of a spline or an ellipse is rebuilt from its original
    // after each solve (refreshCurveOffsets); its points are held meanwhile.
    if (c.type == ConstraintType::Offset && e.size() == 2 && isCurveOffset(s_, c)) return;
    // Tangent where a fit point spline or an elliptical arc ends on another
    // curve. A spline is built to leave the joint in the other curve's
    // direction (SketchGeometry), so the solver only keeps the ends shared;
    // an ellipse's normal there must match the other curve's.
    if (c.type == ConstraintType::Tangent && e.size() == 2 && e[0] != e[1] &&
        (E(e[0]).type == EntityType::Spline || E(e[1]).type == EntityType::Spline ||
         E(e[0]).type == EntityType::Ellipse || E(e[1]).type == EntityType::Ellipse)) {
      const int sp = joinedEnd(e[0], e[1]);
      for (int i : e)
        if (E(i).type == EntityType::Spline && E(i).kind != SplineKind::Fit)
          throw SketchError("'tangent' to a spline needs a fit point spline");
      if (sp < 0) throw SketchError("'tangent' to a spline or an ellipse needs the curves to meet at an end");
      if (E(e[0]).type == EntityType::Spline || E(e[1]).type == EntityType::Spline) return;
      double n0x, n0y, n1x, n1y;
      if (!normalAt(e[0], sp, n0x, n0y) || !normalAt(e[1], sp, n1x, n1y)) bad();
      r.push_back(n0x * n1y - n0y * n1x);   // normals along one line
      return;
    }
    // Splines follow their fit points; constraints act on those points only.
    // (A point can be kept on the curve itself.)
    for (int i : e)
      if (E(i).type == EntityType::Spline && c.type != ConstraintType::PointOnEntity)
        throw SketchError(std::string("'") + typeName(c.type) + "' cannot apply to a spline; constrain its points");
    // Ellipses: a point can lie on one; other relations act on its centre
    // and axis point.
    for (int i : e)
      if (E(i).type == EntityType::Ellipse && c.type != ConstraintType::PointOnEntity && c.type != ConstraintType::Radius)
        throw SketchError(std::string("'") + typeName(c.type) + "' cannot apply to an ellipse; constrain its centre and axis point");
    switch (c.type) {
      case ConstraintType::Curvature:   // handled above
      case ConstraintType::TangentHandle:
        return;
      case ConstraintType::Coincident:
        if (p.size() != 2) bad();
        r.push_back(P(p[0]).x - P(p[1]).x);
        r.push_back(P(p[0]).y - P(p[1]).y);
        if (space_) r.push_back(P(p[0]).z - P(p[1]).z);
        return;
      case ConstraintType::AlongX:
      case ConstraintType::AlongY:
      case ConstraintType::AlongZ: {
        // The line's other two components vanish (in a flat sketch: Along X
        // is Horizontal, Along Y Vertical).
        if (e.size() != 1 || isRound(e[0])) bad();
        if (!space_ && c.type == ConstraintType::AlongZ) bad();
        double dx, dy, dz;
        dir3(e[0], dx, dy, dz);
        if (c.type != ConstraintType::AlongX) r.push_back(dx);
        if (c.type != ConstraintType::AlongY) r.push_back(dy);
        if (space_ && c.type != ConstraintType::AlongZ) r.push_back(dz);
        return;
      }
      case ConstraintType::Horizontal:
      case ConstraintType::Vertical: {
        int a, b;
        if (!pointPair(c, a, b)) bad();
        r.push_back(c.type == ConstraintType::Horizontal ? P(b).y - P(a).y : P(b).x - P(a).x);
        return;
      }
      case ConstraintType::Parallel:
      case ConstraintType::Perpendicular: {
        if (e.size() != 2) bad();
        if (space_) {   // in space: the cross product vanishes (parallel), or the dot product (perpendicular)
          double x1, y1, z1, x2, y2, z2;
          dir3(e[0], x1, y1, z1);
          dir3(e[1], x2, y2, z2);
          const double n = std::max(std::hypot(x1, y1, z1) * std::hypot(x2, y2, z2), 1e-12);
          if (c.type == ConstraintType::Parallel) {
            r.push_back((y1 * z2 - z1 * y2) / n);
            r.push_back((z1 * x2 - x1 * z2) / n);
            r.push_back((x1 * y2 - y1 * x2) / n);
          } else {
            r.push_back((x1 * x2 + y1 * y2 + z1 * z2) / n);
          }
          return;
        }
        double x1, y1, x2, y2;
        dir(e[0], x1, y1);
        dir(e[1], x2, y2);
        const double n = std::max(std::hypot(x1, y1) * std::hypot(x2, y2), 1e-12);
        r.push_back(c.type == ConstraintType::Parallel ? (x1 * y2 - y1 * x2) / n : (x1 * x2 + y1 * y2) / n);
        return;
      }
      case ConstraintType::Equal:
        if (e.size() != 2) bad();
        if (isRound(e[0]) && isRound(e[1])) r.push_back(E(e[0]).radius - E(e[1]).radius);
        else if (!isRound(e[0]) && !isRound(e[1])) r.push_back(len(e[0]) - len(e[1]));
        else bad();
        return;
      case ConstraintType::Tangent: {
        if (e.size() != 2) bad();
        const bool r0 = isRound(e[0]), r1 = isRound(e[1]);
        // Curves that share an end point: at that point the radius is
        // perpendicular to the line (or both centres lie on one line through
        // it). The distance form below is redundant at first order there, so
        // the solver would not see the constraint at all.
        if (const int sp = sharedEnd(e[0], e[1]); sp >= 0) {
          const Point& q = P(sp);
          if (r0 != r1) {
            const int line = r0 ? e[1] : e[0];
            const Point& c0 = P(E(r0 ? e[0] : e[1]).center);
            double dx, dy;
            dir(line, dx, dy);
            const double l = std::max(std::hypot(dx, dy), 1e-12);
            r.push_back(((c0.x - q.x) * dx + (c0.y - q.y) * dy) / l);
            return;
          }
          if (r0 && r1) {
            const Point& c0 = P(E(e[0]).center);
            const Point& c1 = P(E(e[1]).center);
            const double l = std::max(std::max(E(e[0]).radius, E(e[1]).radius), 1e-12);
            r.push_back(((c0.x - q.x) * (c1.y - q.y) - (c0.y - q.y) * (c1.x - q.x)) / l);
            return;
          }
        }
        if (r0 && r1) {
          const double d = dist(E(e[0]).center, E(e[1]).center);
          r.push_back(c.value != 0 ? d - std::abs(E(e[0]).radius - E(e[1]).radius) : d - (E(e[0]).radius + E(e[1]).radius));
        } else if (r0 != r1) {
          const int line = r0 ? e[1] : e[0];
          const int circ = r0 ? e[0] : e[1];
          r.push_back(std::abs(pointLineDistance(E(circ).center, line)) - E(circ).radius);
        } else {
          bad();
        }
        return;
      }
      case ConstraintType::PointOnEntity:
        if (p.size() != 1 || e.size() != 1) bad();
        if (isRound(e[0])) {
          r.push_back(dist(p[0], E(e[0]).center) - E(e[0]).radius);
        } else if (E(e[0]).type == EntityType::Ellipse) {
          r.push_back(onEllipse(p[0], e[0]));
        } else if (E(e[0]).type == EntityType::Spline) {
          r.push_back(signedCurveDistance(s_, e[0], P(p[0])));
        } else if (space_) {
          offLine3(p[0], e[0], r);
        } else {
          r.push_back(pointLineDistance(p[0], e[0]));
        }
        return;
      case ConstraintType::Midpoint: {
        if (p.size() != 1 || e.size() != 1 || isRound(e[0])) bad();
        const Entity& l = E(e[0]);
        r.push_back(P(p[0]).x - (P(l.a).x + P(l.b).x) / 2);
        r.push_back(P(p[0]).y - (P(l.a).y + P(l.b).y) / 2);
        if (space_) r.push_back(P(p[0]).z - (P(l.a).z + P(l.b).z) / 2);
        return;
      }
      case ConstraintType::Concentric:
        if (e.size() != 2 || !isRound(e[0]) || !isRound(e[1])) bad();
        r.push_back(P(E(e[0]).center).x - P(E(e[1]).center).x);
        r.push_back(P(E(e[0]).center).y - P(E(e[1]).center).y);
        return;
      case ConstraintType::Collinear: {
        if (e.size() != 2 || isRound(e[0]) || isRound(e[1])) bad();
        if (space_) {
          offLine3(E(e[1]).a, e[0], r);
          offLine3(E(e[1]).b, e[0], r);
          return;
        }
        r.push_back(pointLineDistance(E(e[1]).a, e[0]));
        r.push_back(pointLineDistance(E(e[1]).b, e[0]));
        return;
      }
      case ConstraintType::Symmetry: {
        if (p.size() != 2 || e.size() != 1 || isRound(e[0])) bad();
        // The midpoint lies on the line and the pair is perpendicular to it.
        const Entity& l = E(e[0]);
        double dx, dy;
        dir(e[0], dx, dy);
        const double n = std::max(std::hypot(dx, dy), 1e-12);
        const double mx = (P(p[0]).x + P(p[1]).x) / 2, my = (P(p[0]).y + P(p[1]).y) / 2;
        r.push_back((dx * (my - P(l.a).y) - dy * (mx - P(l.a).x)) / n);
        r.push_back((dx * (P(p[1]).x - P(p[0]).x) + dy * (P(p[1]).y - P(p[0]).y)) / n);
        return;
      }
      case ConstraintType::Polygon: {
        // Each corner is the first one turned about the centre by a whole
        // number of sides' angles: equal sides and equal angles.
        if (p.size() != 1 || e.size() < 3) bad();
        for (int i : e)
          if (isRound(i)) bad();
        const int n = static_cast<int>(e.size());
        const double sign = c.value < 0 ? -1.0 : 1.0;
        const double vx = P(E(e[0]).a).x - P(p[0]).x, vy = P(E(e[0]).a).y - P(p[0]).y;
        for (int k = 1; k < n; ++k) {
          const double ang = sign * 2 * std::numbers::pi * k / n;
          const double ex = P(p[0]).x + vx * std::cos(ang) - vy * std::sin(ang);
          const double ey = P(p[0]).y + vx * std::sin(ang) + vy * std::cos(ang);
          r.push_back(P(E(e[k]).a).x - ex);
          r.push_back(P(E(e[k]).a).y - ey);
        }
        return;
      }
      case ConstraintType::Fix:
        if (p.size() != 1) bad();
        r.push_back(P(p[0]).x - c.value);
        r.push_back(P(p[0]).y - c.value2);
        if (space_ && c.has3) r.push_back(P(p[0]).z - c.value3);
        return;
      case ConstraintType::Distance: {
        if (p.size() == 1 && e.size() == 1 && !isRound(e[0])) {
          if (space_) {
            std::vector<double> off;
            offLine3(p[0], e[0], off);
            r.push_back(std::hypot(off[0], off[1], off[2]) - c.value);
            return;
          }
          r.push_back(std::abs(pointLineDistance(p[0], e[0])) - c.value);
          return;
        }
        int a, b;
        if (!pointPair(c, a, b)) bad();
        r.push_back(dist(a, b) - c.value);
        return;
      }
      case ConstraintType::HorizontalDistance:
      case ConstraintType::VerticalDistance: {
        int a, b;
        if (!pointPair(c, a, b)) bad();
        r.push_back((c.type == ConstraintType::HorizontalDistance ? P(b).x - P(a).x : P(b).y - P(a).y) - c.value);
        return;
      }
      case ConstraintType::Radius:
      case ConstraintType::Diameter:
        // An ellipse's radius is its second half axis (the first is the
        // distance from the centre to its axis point).
        if (e.size() != 1 || !(isRound(e[0]) || (E(e[0]).type == EntityType::Ellipse && c.type == ConstraintType::Radius))) bad();
        r.push_back((c.type == ConstraintType::Diameter ? 2 : 1) * E(e[0]).radius - c.value);
        return;
      case ConstraintType::Angle: {
        if (e.size() != 2) bad();
        if (space_) {
          // The angle between the directions in space, turning the way it
          // is seen from above the sketch plane (lines in the plane: the
          // flat angle exactly).
          double x1, y1, z1, x2, y2, z2;
          dir3(e[0], x1, y1, z1);
          dir3(e[1], x2, y2, z2);
          const double cx = y1 * z2 - z1 * y2, cy = z1 * x2 - x1 * z2, cz = x1 * y2 - y1 * x2;
          r.push_back(wrapAngle(std::atan2(std::copysign(std::hypot(cx, cy, cz), cz), x1 * x2 + y1 * y2 + z1 * z2) - c.value));
          return;
        }
        double x1, y1, x2, y2;
        dir(e[0], x1, y1);
        dir(e[1], x2, y2);
        r.push_back(wrapAngle(std::atan2(x1 * y2 - y1 * x2, x1 * x2 + y1 * y2) - c.value));
        return;
      }
      case ConstraintType::Offset: {
        if (e.size() < 2 || e.size() % 2) bad();
        for (size_t k = 0; k + 1 < e.size(); k += 2) {
          const int o = e[k], cp = e[k + 1];
          if (!isRound(o) && !isRound(cp)) {
            r.push_back(std::abs(pointLineDistance(E(cp).a, o)) - c.value);
            r.push_back(std::abs(pointLineDistance(E(cp).b, o)) - c.value);
          } else if (isRound(o) && isRound(cp)) {
            r.push_back(std::abs(E(cp).radius - E(o).radius) - c.value);
          } else {
            bad();
          }
        }
        return;
      }
    }
    bad();
  }

  const Sketch& s_;
  bool space_ = false;
};

bool denseOnly = false;   // setSolverDense(): every group with dense matrices

struct System {
  Sketch& s;
  Layout L;
  bool space = s.isSpace();   // read once per solve (the palette is JSON)

  Eigen::VectorXd residual(const Eigen::VectorXd& q) {
    unpack(s, L, q);
    const auto r = Residuals(s, space)();
    return Eigen::Map<const Eigen::VectorXd>(r.data(), static_cast<Eigen::Index>(r.size()));
  }

  // Central differences, filled block by block: a block of residuals (an
  // arc's, a constraint's) changes only with the unknowns of the points and
  // curves it names, so only those columns are tried for it. (Trying every
  // unknown against every residual grows with the square of the sketch.)
  Eigen::MatrixXd jacobian(const Eigen::VectorXd& q, Eigen::Index m) {
    unpack(s, L, q);
    if (!plan(m)) return denseJacobian(q, m);
    Eigen::MatrixXd J = Eigen::MatrixXd::Zero(m, L.n);
    const Residuals res(s, space);
    std::vector<double> rp, rm;
    for (const BlockPlan& b : blocks_) {
      for (int j : b.unknowns) {
        double& x = *slot_[j];
        const double x0 = x, h = 1e-7 * std::max(1.0, std::abs(x0));
        rp.clear();
        rm.clear();
        x = x0 + h;
        res.evaluate(b.block, rp);
        x = x0 - h;
        res.evaluate(b.block, rm);
        x = x0;
        if (static_cast<int>(rp.size()) != b.rows || static_cast<int>(rm.size()) != b.rows) return denseJacobian(q, m);
        for (int k = 0; k < b.rows; ++k) J(b.row + k, j) = (rp[k] - rm[k]) / (2 * h);
      }
    }
    // TSR_CHECK_JACOBIAN=1 (tests): the block-wise matrix must equal the one
    // found by trying every unknown against every residual.
    static const bool check = std::getenv("TSR_CHECK_JACOBIAN") != nullptr;
    if (check) {
      const Eigen::MatrixXd D = denseJacobian(q, m);
      if ((D - J).cwiseAbs().maxCoeff() > 1e-5 * std::max(1.0, D.cwiseAbs().maxCoeff()))
        throw SketchError("solver self-check: a constraint reads geometry it does not name");
    }
    return J;
  }

  Eigen::MatrixXd denseJacobian(const Eigen::VectorXd& q, Eigen::Index m) {
    Eigen::MatrixXd J(m, L.n);
    Eigen::VectorXd qq = q;
    for (int j = 0; j < L.n; ++j) {
      const double h = 1e-7 * std::max(1.0, std::abs(q[j]));
      qq[j] = q[j] + h;
      const Eigen::VectorXd rp = residual(qq);
      qq[j] = q[j] - h;
      const Eigen::VectorXd rm = residual(qq);
      qq[j] = q[j];
      J.col(j) = (rp - rm) / (2 * h);
    }
    unpack(s, L, q);
    return J;
  }

  // (An aggregate: no private section.)
  struct BlockPlan {
    Residuals::Block block;
    int row = 0, rows = 0;
    std::vector<int> unknowns;
  };
  std::vector<BlockPlan> blocks_;
  std::vector<double*> slot_;   // each unknown's place in the sketch
  bool planned_ = false, planOk_ = false;

  // Works out, once per solve, each block's rows and unknowns. False when the
  // blocks do not add up to the residual (then the dense way is used).
  bool plan(Eigen::Index m) {
    if (planned_) return planOk_;
    planned_ = true;
    slot_.assign(L.n, nullptr);
    for (size_t i = 0; i < s.points.size(); ++i) {
      if (L.px[i] >= 0) slot_[L.px[i]] = &s.points[i].x;
      if (L.py[i] >= 0) slot_[L.py[i]] = &s.points[i].y;
      if (L.pz[i] >= 0) slot_[L.pz[i]] = &s.points[i].z;
    }
    for (size_t i = 0; i < s.entities.size(); ++i)
      if (L.rad[i] >= 0) slot_[L.rad[i]] = &s.entities[i].radius;
    for (double* p : slot_)
      if (!p) return false;
    const Residuals res(s, space);
    const int np = static_cast<int>(s.points.size()), ne = static_cast<int>(s.entities.size());
    int row = 0;
    std::vector<double> r;
    for (const auto& blk : res.blocks()) {
      BlockPlan b;
      b.block = blk;
      b.row = row;
      r.clear();
      res.evaluate(blk, r);
      b.rows = static_cast<int>(r.size());
      row += b.rows;
      std::set<int> vars;
      auto point = [&](int p) {
        if (p < 0 || p >= np) return;
        for (int v : {L.px[p], L.py[p], L.pz[p]})
          if (v >= 0) vars.insert(v);
      };
      auto entity = [&](int e) {
        if (e < 0 || e >= ne) return;
        for (int p : s.entityPoints(e)) point(p);
        if (L.rad[e] >= 0) vars.insert(L.rad[e]);
      };
      if (blk.kind == Residuals::Block::Rule) {
        const Constraint& c = s.constraints[blk.index];
        for (int p : c.points) point(p);
        for (int e : c.entities) entity(e);
        // A point on a spline reads the whole curve, which also takes its end
        // directions from the curves it is tangent or curvature-held to.
        if (c.type == ConstraintType::PointOnEntity && c.entities.size() == 1 && c.entities[0] >= 0 &&
            c.entities[0] < ne && s.entities[c.entities[0]].type == EntityType::Spline)
          for (const Constraint& k : s.constraints)
            if ((k.type == ConstraintType::Tangent || k.type == ConstraintType::Curvature) &&
                std::find(k.entities.begin(), k.entities.end(), c.entities[0]) != k.entities.end())
              for (int e : k.entities) entity(e);
      } else {
        entity(blk.index);
      }
      b.unknowns.assign(vars.begin(), vars.end());
      if (b.rows > 0) blocks_.push_back(std::move(b));
    }
    planOk_ = row == m;
    return planOk_;
  }

  // Geometry that no constraint ties together can be solved apart: the
  // unknowns fall into groups that share no block, each with its own small
  // matrix (one big matrix for a sketch of many separate shapes grows with
  // the square of the sketch, and solving it with the cube).
  struct Group {
    std::vector<int> unknowns;   // global unknown of each column
    std::vector<int> rows;       // global residual row of each row
    std::vector<int> blocks;     // indices into blocks_
  };
  std::vector<Group> groups_;
  std::vector<int> column_;      // unknown -> its column in its group (-1: in none)
  std::vector<int> groupOf_;     // unknown -> its group (-1: in none)
  std::vector<int> localRow_;    // residual row -> its row in its group (-1: in none)
  bool grouped_ = false, groupsOk_ = false;

  bool group(Eigen::Index m) {
    if (grouped_) return groupsOk_;
    grouped_ = true;
    if (!plan(m)) return false;
    std::vector<int> parent(L.n);
    for (int i = 0; i < L.n; ++i) parent[i] = i;
    auto find = [&](int x) {
      while (parent[x] != x) x = parent[x] = parent[parent[x]];
      return x;
    };
    for (const BlockPlan& b : blocks_)
      for (size_t k = 1; k < b.unknowns.size(); ++k) parent[find(b.unknowns[k])] = find(b.unknowns[0]);
    std::vector<bool> used(L.n, false);
    for (const BlockPlan& b : blocks_)
      for (int j : b.unknowns) used[j] = true;
    std::vector<int> index(L.n, -1);
    groupOf_.assign(L.n, -1);
    column_.assign(L.n, -1);
    localRow_.assign(static_cast<size_t>(m), -1);
    for (int j = 0; j < L.n; ++j) {
      if (!used[j]) continue;
      const int root = find(j);
      if (index[root] < 0) {
        index[root] = static_cast<int>(groups_.size());
        groups_.emplace_back();
      }
      Group& g = groups_[index[root]];
      groupOf_[j] = index[root];
      column_[j] = static_cast<int>(g.unknowns.size());
      g.unknowns.push_back(j);
    }
    for (size_t bi = 0; bi < blocks_.size(); ++bi) {
      const BlockPlan& b = blocks_[bi];
      if (b.unknowns.empty()) continue;   // nothing in it can move
      Group& g = groups_[groupOf_[b.unknowns[0]]];
      g.blocks.push_back(static_cast<int>(bi));
      for (int k = 0; k < b.rows; ++k) {
        localRow_[b.row + k] = static_cast<int>(g.rows.size());
        g.rows.push_back(b.row + k);
      }
    }
    groupsOk_ = true;
    return true;
  }

  // One group's matrix (central differences, block by block), entry by
  // entry. False when a block's size changed under the probe: the caller
  // falls back to one matrix.
  template <typename Put>
  bool fillGroup(const Group& g, Put&& put) {
    const Residuals res(s, space);
    std::vector<double> rp, rm;
    for (int bi : g.blocks) {
      const BlockPlan& b = blocks_[bi];
      for (int j : b.unknowns) {
        double& x = *slot_[j];
        const double x0 = x, h = 1e-7 * std::max(1.0, std::abs(x0));
        rp.clear();
        rm.clear();
        x = x0 + h;
        res.evaluate(b.block, rp);
        x = x0 - h;
        res.evaluate(b.block, rm);
        x = x0;
        if (static_cast<int>(rp.size()) != b.rows || static_cast<int>(rm.size()) != b.rows) return false;
        for (int k = 0; k < b.rows; ++k)
          if (const double v = (rp[k] - rm[k]) / (2 * h); v != 0) put(localRow_[b.row + k], column_[j], v);
      }
    }
    return true;
  }
  bool groupJacobian(const Group& g, Eigen::MatrixXd& J) {
    J.setZero(static_cast<Eigen::Index>(g.rows.size()), static_cast<Eigen::Index>(g.unknowns.size()));
    return fillGroup(g, [&](int r, int c, double v) { J(r, c) = v; });
  }
  using Sparse = Eigen::SparseMatrix<double>;
  bool groupSparse(const Group& g, Sparse& J) {
    std::vector<Eigen::Triplet<double>> t;
    if (!fillGroup(g, [&](int r, int c, double v) { t.emplace_back(r, c, v); })) return false;
    J.resize(static_cast<Eigen::Index>(g.rows.size()), static_cast<Eigen::Index>(g.unknowns.size()));
    J.setFromTriplets(t.begin(), t.end());
    return true;
  }
  // A group this large is solved with sparse matrices (one shape tied to the
  // next across a whole sketch: each constraint still names only a few
  // unknowns). TSR_SOLVER_DENSE=1 keeps every group dense (tests compare).
  static bool large(const Group& g) {
    static const bool dense = std::getenv("TSR_SOLVER_DENSE") != nullptr;
    return !dense && !denseOnly && g.unknowns.size() > 300;
  }
  // The least-change step of a large group: J^T (J J^T)^-1 (-r), with a
  // whisper of damping so constraints that repeat each other do not make
  // the matrix singular. Empty when it could not be factored.
  static Eigen::VectorXd sparseStep(const Sparse& J, const Eigen::VectorXd& r) {
    Sparse A = J * Sparse(J.transpose());
    double top = 0;
    for (Eigen::Index i = 0; i < A.rows(); ++i) top = std::max(top, std::abs(A.coeff(i, i)));
    Sparse I(A.rows(), A.cols());
    I.setIdentity();
    A += I * (1e-11 * std::max(top, 1.0));
    Eigen::SimplicialLDLT<Sparse> ldlt(A);
    if (ldlt.info() != Eigen::Success) return {};
    const Eigen::VectorXd y = ldlt.solve(-r);
    if (ldlt.info() != Eigen::Success || !y.allFinite()) return {};
    return J.transpose() * y;
  }

  // The least-change step that brings the residual to zero (to first order).
  Eigen::VectorXd step(const Eigen::VectorXd& q, const Eigen::VectorXd& r) {
    const Eigen::Index m = r.size();
    static const bool check = std::getenv("TSR_CHECK_JACOBIAN") != nullptr;
    if (group(m) && (groups_.size() > 1 || (groups_.size() == 1 && large(groups_[0])))) {
      unpack(s, L, q);
      if (check) (void)jacobian(q, m);   // the blocks against the full matrix
      Eigen::VectorXd out = Eigen::VectorXd::Zero(L.n);
      Eigen::MatrixXd J;
      Sparse Js;
      bool ok = true;
      for (const Group& g : groups_) {
        Eigen::VectorXd rg(static_cast<Eigen::Index>(g.rows.size()));
        for (size_t k = 0; k < g.rows.size(); ++k) rg[static_cast<Eigen::Index>(k)] = r[g.rows[k]];
        if (rg.lpNorm<Eigen::Infinity>() == 0) continue;   // already met: no step
        Eigen::VectorXd sg;
        if (large(g)) {
          if (!groupSparse(g, Js)) {
            ok = false;
            break;
          }
          sg = sparseStep(Js, rg);
        }
        if (sg.size() == 0) {
          if (!groupJacobian(g, J)) {
            ok = false;
            break;
          }
          sg = J.completeOrthogonalDecomposition().solve(-rg);
        }
        for (size_t k = 0; k < g.unknowns.size(); ++k) out[g.unknowns[k]] = sg[static_cast<Eigen::Index>(k)];
      }
      if (ok) return out;
    }
    const Eigen::MatrixXd J = jacobian(q, m);
    return J.completeOrthogonalDecomposition().solve(-r);
  }

  // Which unknowns are fully determined, and how many freedoms are left.
  // Rank and null space from a pivoted QR of J's transpose (J^T = Q R P^T:
  // Q's columns past the rank span J's null space). Far faster than an SVD
  // on large sketches, with the same answer.
  static int freedoms(const Eigen::MatrixXd& J, std::vector<bool>& free, const std::vector<int>* unknowns) {
    Eigen::ColPivHouseholderQR<Eigen::MatrixXd> qr(J.transpose());
    qr.setThreshold(kRankTol / std::max(1.0, qr.maxPivot()));
    const int n = static_cast<int>(J.cols()), dof = n - static_cast<int>(qr.rank());
    if (dof == 0) return 0;
    const Eigen::MatrixXd Q = qr.householderQ();
    const Eigen::MatrixXd null = Q.rightCols(dof);
    for (int j = 0; j < n; ++j)
      if (null.row(j).norm() >= 1e-6) free[unknowns ? (*unknowns)[j] : j] = true;
    return dof;
  }
  // The same for a large group, without a dense matrix: an unknown is free
  // by as much as its own direction lies outside what the constraints span,
  // 1 - e^T J^T (J J^T)^-1 J e (0: fully held, 1: nothing holds it). Those
  // add up to the freedoms left. -1: could not be factored (the dense way
  // is used).
  static int sparseFreedoms(const Sparse& J, std::vector<bool>& free, const std::vector<int>& unknowns) {
    Sparse A = J * Sparse(J.transpose());
    double top = 0;
    for (Eigen::Index i = 0; i < A.rows(); ++i) top = std::max(top, std::abs(A.coeff(i, i)));
    Sparse I(A.rows(), A.cols());
    I.setIdentity();
    A += I * (1e-11 * std::max(top, 1.0));
    Eigen::SimplicialLDLT<Sparse> ldlt(A);
    if (ldlt.info() != Eigen::Success) return -1;
    const int n = static_cast<int>(J.cols());
    double total = 0;
    Eigen::VectorXd col(J.rows());
    for (int j = 0; j < n; ++j) {
      col.setZero();
      for (Sparse::InnerIterator it(J, j); it; ++it) col[it.row()] = it.value();
      const double left = 1 - col.dot(ldlt.solve(col));
      if (!std::isfinite(left)) return -1;
      total += std::clamp(left, 0.0, 1.0);
      if (left >= 1e-8) free[unknowns[j]] = true;
    }
    return static_cast<int>(std::lround(total));
  }
  int analyse(const Eigen::VectorXd& q, Eigen::Index m, std::vector<bool>& free) {
    free.assign(L.n, false);
    if (m > 0 && group(m) && (groups_.size() > 1 || (groups_.size() == 1 && large(groups_[0])))) {
      unpack(s, L, q);
      int dof = 0;
      bool ok = true;
      Eigen::MatrixXd J;
      Sparse Js;
      for (const Group& g : groups_) {
        if (large(g) && groupSparse(g, Js)) {
          if (const int d = sparseFreedoms(Js, free, g.unknowns); d >= 0) {
            dof += d;
            continue;
          }
        }
        if (!groupJacobian(g, J)) {
          ok = false;
          break;
        }
        dof += freedoms(J, free, &g.unknowns);
      }
      if (ok) {
        // An unknown in no block: nothing holds it.
        for (int j = 0; j < L.n; ++j)
          if (groupOf_[j] < 0) {
            free[j] = true;
            ++dof;
          }
        return dof;
      }
      free.assign(L.n, false);
    }
    const Eigen::MatrixXd J = m ? jacobian(q, m) : Eigen::MatrixXd::Zero(1, L.n);
    return freedoms(J, free, nullptr);
  }
};

} // namespace

namespace {
SolveResult solveOnce(Sketch& s, const std::vector<int>& lockedList);
}

void setSolverDense(bool on) { denseOnly = on; }

SolveResult solve(Sketch& s, const std::vector<int>& lockedList) {
  // Offset copies of splines and ellipses follow their originals: they are
  // rebuilt, the rest solved with them held, and again if the originals moved.
  std::vector<int> locked = lockedList;
  bool any = false;
  for (const auto& c : s.constraints)
    if (c.type == ConstraintType::Offset && !c.driven && isCurveOffset(s, c)) {
      any = true;
      for (int p : s.entities[c.entities[1]].fit) locked.push_back(p);
    }
  bool handles = false;
  for (const auto& c : s.constraints) handles = handles || c.type == ConstraintType::TangentHandle;
  if (handles && !any) {
    // Constrained tangent handles turn with the geometry they follow; a
    // spline that then changed may hold a point, so solve once more.
    const Sketch original = s;
    SolveResult res;
    for (int pass = 0; pass < 4; ++pass) {
      refreshHandles(s);
      res = solveOnce(s, lockedList);
      if (!res.ok) {
        s = original;
        return res;
      }
      if (!refreshHandles(s)) break;
    }
    return res;
  }
  if (!any) return solveOnce(s, lockedList);
  const Sketch original = s;
  SolveResult res;
  for (int pass = 0; pass < 4; ++pass) {
    if (handles) refreshHandles(s);
    refreshCurveOffsets(s);
    res = solveOnce(s, locked);
    if (!res.ok) {
      s = original;
      return res;
    }
    const bool turned = handles && refreshHandles(s);
    if (!refreshCurveOffsets(s) && !turned) break;
  }
  // Inside an ellipse an offset folds over once it passes the tightest
  // curve (the short half axis squared over the long one).
  for (const auto& c : s.constraints)
    if (c.type == ConstraintType::Offset && !c.driven && isCurveOffset(s, c) && c.value2 < 0) {
      const Entity& o = s.entities[c.entities[0]];
      if (o.type != EntityType::Ellipse) continue;
      const double A = std::hypot(s.points[o.a].x - s.points[o.center].x, s.points[o.a].y - s.points[o.center].y);
      const double B = std::abs(o.radius);
      if (std::abs(c.value) >= std::min(A, B) * std::min(A, B) / std::max(std::max(A, B), 1e-12) - 1e-9) {
        s = original;
        res = {};
        res.message = "The offset is larger than the ellipse's tightest curve.";
        return res;
      }
    }
  // A copy is as determined as the curve it follows.
  for (const auto& c : s.constraints)
    if (c.type == ConstraintType::Offset && !c.driven && isCurveOffset(s, c)) {
      const size_t o = static_cast<size_t>(c.entities[0]), cp = static_cast<size_t>(c.entities[1]);
      if (o >= res.entityFixed.size() || cp >= res.entityFixed.size()) continue;
      res.entityFixed[cp] = res.entityFixed[o];
      for (int p : s.entities[cp].fit)
        if (static_cast<size_t>(p) < res.pointFixed.size()) res.pointFixed[p] = res.entityFixed[o];
    }
  return res;
}

namespace {
SolveResult solveOnce(Sketch& s, const std::vector<int>& lockedList) {
  SolveResult res;
  s.checkIndices();
  const Sketch original = s;
  System sys{s, makeLayout(s, std::set<int>(lockedList.begin(), lockedList.end()))};
  Eigen::VectorXd q = pack(s, sys.L);

  Eigen::VectorXd r;
  try {
    r = sys.residual(q);
  } catch (const SketchError& e) {
    s = original;
    res.message = e.what();
    return res;
  }
  const Eigen::Index m = r.size();

  for (res.iterations = 0; res.iterations < 100; ++res.iterations) {
    if (m == 0 || r.lpNorm<Eigen::Infinity>() < kTol) break;
    const Eigen::VectorXd step = sys.step(q, r);
    // Backtracking: accept the first step length that reduces the residual.
    double t = 1.0;
    Eigen::VectorXd qn, rn;
    for (;;) {
      qn = q + t * step;
      rn = sys.residual(qn);
      if (rn.norm() < r.norm() || t < 1e-6) break;
      t /= 2;
    }
    if (rn.norm() >= r.norm()) break; // stalled
    q = qn;
    r = rn;
  }

  res.residual = m ? r.lpNorm<Eigen::Infinity>() : 0.0;
  if (res.residual > 1e-8) {
    s = original;
    res.message = "The sketch constraints conflict; they cannot all be met.";
    return res;
  }
  unpack(s, sys.L, q);
  // Keep radii positive (a negative radius solves the equations too).
  for (auto& e : s.entities) e.radius = std::abs(e.radius);
  res.ok = true;

  // Degrees of freedom and which items are fully determined.
  res.pointFixed.assign(s.points.size(), true);
  res.entityFixed.assign(s.entities.size(), true);
  if (sys.L.n == 0) return res;
  std::vector<bool> free;
  res.dof = sys.analyse(q, m, free);
  auto determined = [&](int param) { return param < 0 || !free[param]; };
  for (size_t i = 0; i < s.points.size(); ++i)
    res.pointFixed[i] = determined(sys.L.px[i]) && determined(sys.L.py[i]) && determined(sys.L.pz[i]);
  for (size_t i = 0; i < s.entities.size(); ++i) {
    bool fixed = determined(sys.L.rad[i]);
    for (int p : s.entityPoints(static_cast<int>(i))) fixed = fixed && res.pointFixed[p];
    res.entityFixed[i] = fixed;
  }
  return res;
}
} // namespace

std::string addConstraintChecked(Sketch& s, const Constraint& c) {
  if (c.driven) {   // constrains nothing: always fits
    s.constraints.push_back(c);
    return {};
  }
  Sketch trial = s;
  const SolveResult before = solve(trial);
  if (!before.ok) return before.message;
  trial.constraints.push_back(c);
  const SolveResult after = solve(trial);
  if (!after.ok) return "That would over-constrain the sketch (it conflicts with existing constraints).";
  // Curvature shapes the spline where it is built, not through the points the
  // solver moves: it may take no freedom from them (ends already joined).
  const auto onSpline = [&](const Constraint& k) {
    if (k.type != ConstraintType::Tangent) return false;
    for (int e : k.entities)
      if (e >= 0 && e < static_cast<int>(s.entities.size()) && s.entities[e].type == EntityType::Spline) return true;
    return false;
  };
  if (c.type == ConstraintType::TangentHandle) {
    if (!isHandleRule(s, c)) return "A tangent handle constraint needs a fit point spline's handle (and a line).";
    const Entity& sp = s.entities[c.entities[0]];
    for (const auto& k : s.constraints) {
      if (k.type == ConstraintType::TangentHandle && !k.entities.empty() && k.entities[0] == c.entities[0] &&
          k.points == c.points)
        return "That tangent handle is already constrained.";
      // An end that leaves in another curve's direction has no handle of its own.
      const bool end = c.points[0] == sp.fit.front() || c.points[0] == sp.fit.back();
      if (end && sp.fit.front() != sp.fit.back() && (k.type == ConstraintType::Tangent || k.type == ConstraintType::Curvature) &&
          std::find(k.entities.begin(), k.entities.end(), c.entities[0]) != k.entities.end())
        for (int o : k.entities) {
          if (o == c.entities[0] || o < 0 || o >= static_cast<int>(s.entities.size())) continue;
          const auto [o0, o1] = s.entities[o].ends();
          for (int q : {o0, o1})
            if (q >= 0 && std::hypot(s.points[q].x - s.points[c.points[0]].x, s.points[q].y - s.points[c.points[0]].y) < 1e-6)
              return "That end already follows the curve it is tangent to.";
        }
    }
  } else if (c.type == ConstraintType::Curvature) {
    for (const auto& k : s.constraints)
      if (k.type == ConstraintType::Curvature && k.entities == c.entities && k.points == c.points)
        return "That joint already has a Curvature constraint.";
  } else if (onSpline(c)) {
    for (const auto& k : s.constraints)
      if (onSpline(k) && std::set<int>(k.entities.begin(), k.entities.end()) == std::set<int>(c.entities.begin(), c.entities.end()))
        return "Those curves are already tangent.";
  } else if (after.dof >= before.dof) {
    return "That constraint is already implied by the existing ones.";
  }
  s = std::move(trial);
  return {};
}

} // namespace tsr::sketch
