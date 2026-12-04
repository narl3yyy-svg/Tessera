#include "tsr/sketch/SketchOps.h"
#include <set>

#include <algorithm>
#include <cmath>
#include <map>
#include <numbers>

namespace tsr::sketch {

namespace {

constexpr double kPi = std::numbers::pi;

// Points joined by coincident constraints (or at the same place) count as one.
class Joints {
public:
  explicit Joints(const Sketch& s) : parent_(s.points.size()) {
    for (size_t i = 0; i < parent_.size(); ++i) parent_[i] = static_cast<int>(i);
    for (const auto& c : s.constraints)
      if (c.type == ConstraintType::Coincident && c.points.size() == 2) unite(c.points[0], c.points[1]);
  }
  int root(int p) {
    while (parent_[p] != p) p = parent_[p] = parent_[parent_[p]];
    return p;
  }
  bool same(int a, int b) { return root(a) == root(b); }

private:
  void unite(int a, int b) { parent_[root(a)] = root(b); }
  std::vector<int> parent_;
};

struct V {
  double x = 0, y = 0;
};
V operator-(V a, V b) { return {a.x - b.x, a.y - b.y}; }
V operator+(V a, V b) { return {a.x + b.x, a.y + b.y}; }
V operator*(V a, double k) { return {a.x * k, a.y * k}; }
double len(V a) { return std::hypot(a.x, a.y); }
V unit(V a) {
  const double l = len(a);
  return l > 0 ? a * (1 / l) : V{1, 0};
}
double cross(V a, V b) { return a.x * b.y - a.y * b.x; }
double dot(V a, V b) { return a.x * b.x + a.y * b.y; }
V at(const Sketch& s, int p) { return {s.points.at(p).x, s.points.at(p).y}; }

bool isLine(const Sketch& s, int e) {
  return e >= 0 && e < static_cast<int>(s.entities.size()) && s.entities[e].type == EntityType::Line;
}

} // namespace

std::optional<std::pair<int, int>> cornerAt(const Sketch& s, int point) {
  if (point < 0 || point >= static_cast<int>(s.points.size())) return std::nullopt;
  Joints j(s);
  std::vector<int> lines;
  for (int i = 0; i < static_cast<int>(s.entities.size()); ++i) {
    const Entity& e = s.entities[i];
    const auto [a, b] = e.ends();
    if (e.type != EntityType::Circle && a >= 0 && !e.construction && (j.same(a, point) || j.same(b, point)))
      lines.push_back(i);
  }
  if (lines.size() != 2) return std::nullopt;
  return std::make_pair(lines[0], lines[1]);
}

namespace {

// Fillet where a line and an arc, or two arcs, meet: the fillet's centre is
// where the curves' offset copies (lines moved by the radius, circles grown
// or shrunk by it) cross, nearest the corner with both tangent points on
// the curves' sides of the corner.
std::string filletWithArc(Sketch& s, int la, int lb, double radius, int* arcOut) {
  Joints j(s);
  const Entity A = s.entities[la], B = s.entities[lb];
  int ea = -1, eb = -1;
  for (int pa : {A.a, A.b})
    for (int pb : {B.a, B.b})
      if (ea < 0 && j.same(pa, pb)) {
        ea = pa;
        eb = pb;
      }
  if (ea < 0) return "Fillet: the two curves do not meet at a corner";
  const V p = at(s, ea);
  // Offset loci: a line as point + direction, a circle as centre + radius.
  struct Locus {
    bool line;
    V o, d;     // line
    V c;        // circle
    double r;   // circle
  };
  auto loci = [&](const Entity& e) {
    std::vector<Locus> out;
    if (e.type == EntityType::Line) {
      const V a = at(s, e.a), d = unit(at(s, e.b) - a), n{-d.y, d.x};
      for (double sg : {-1.0, 1.0}) out.push_back({true, a + n * (sg * radius), d, {}, 0});
    } else {
      const V c = at(s, e.center);
      out.push_back({false, {}, {}, c, e.radius + radius});
      if (e.radius > radius) out.push_back({false, {}, {}, c, e.radius - radius});
    }
    return out;
  };
  auto meet = [](const Locus& u, const Locus& v) {
    std::vector<V> out;
    if (u.line && v.line) {
      const double den = cross(u.d, v.d);
      if (std::abs(den) > 1e-12) out.push_back(u.o + u.d * (cross(v.o - u.o, v.d) / den));
    } else if (u.line != v.line) {
      const Locus& l = u.line ? u : v;
      const Locus& c = u.line ? v : u;
      const V f = l.o - c.c;
      const double b = dot(f, l.d), cc = dot(f, f) - c.r * c.r, disc = b * b - cc;
      if (disc >= 0)
        for (double sg : {-1.0, 1.0}) out.push_back(l.o + l.d * (-b + sg * std::sqrt(disc)));
    } else {
      const V d = v.c - u.c;
      const double dist = len(d);
      if (dist > 1e-12 && dist <= u.r + v.r && dist >= std::abs(u.r - v.r)) {
        const double a = (u.r * u.r - v.r * v.r + dist * dist) / (2 * dist);
        const double h = std::sqrt(std::max(0.0, u.r * u.r - a * a));
        const V m = u.c + unit(d) * a, n{-d.y / dist, d.x / dist};
        out.push_back(m + n * h);
        out.push_back(m - n * h);
      }
    }
    return out;
  };
  // Where the fillet touches a curve, and whether that lies on the curve on
  // its side of the corner.
  auto touch = [&](const Entity& e, int cornerEnd, V c, V& t) {
    if (e.type == EntityType::Line) {
      const V a = at(s, e.a), d = at(s, e.b) - a;
      const double u = dot(c - a, d) / dot(d, d);
      t = a + d * u;
      const bool fromA = cornerEnd == e.a;
      return u > 1e-9 && u < 1 - 1e-9 && (fromA ? u > 0 : u < 1);
    }
    const V cc = at(s, e.center);
    t = cc + unit(c - cc) * e.radius;
    const double a0 = std::atan2(at(s, e.a).y - cc.y, at(s, e.a).x - cc.x);
    double span = std::atan2(at(s, e.b).y - cc.y, at(s, e.b).x - cc.x) - a0;
    span -= 2 * kPi * std::floor(span / (2 * kPi));
    double u = std::atan2(t.y - cc.y, t.x - cc.x) - a0;
    u -= 2 * kPi * std::floor(u / (2 * kPi));
    return u > 1e-9 && u < span - 1e-9;
  };
  double best = 1e300;
  V c{}, t1{}, t2{};
  for (const auto& u : loci(A))
    for (const auto& v : loci(B))
      for (const V& cand : meet(u, v)) {
        V ta, tb;
        if (!touch(A, ea, cand, ta) || !touch(B, eb, cand, tb))
          continue;
        // Inside the corner: the fillet stays near it, both touch points on the short way round.
        const double score = len(cand - p) + len(ta - p) + len(tb - p);
        if (score < best) {
          best = score;
          c = cand;
          t1 = ta;
          t2 = tb;
        }
      }
  if (best > 1e299) return "Fillet: the radius does not fit that corner";

  const Sketch backup = s;
  int pt1 = ea, pt2 = eb;
  if (ea == eb) {
    pt1 = s.addPoint(t1.x, t1.y);
    pt2 = s.addPoint(t2.x, t2.y);
    Entity& ra = s.entities[la];
    Entity& rb = s.entities[lb];
    (ra.a == ea ? ra.a : ra.b) = pt1;
    (rb.a == eb ? rb.a : rb.b) = pt2;
  } else {
    s.points[ea] = {t1.x, t1.y};
    s.points[eb] = {t2.x, t2.y};
  }
  std::vector<Constraint> kept;
  for (const auto& k : s.constraints) {
    const bool joinsEnds = k.type == ConstraintType::Coincident && k.points.size() == 2 && j.same(k.points[0], ea) &&
                           j.same(k.points[1], ea);
    const bool lengthDim = (k.type == ConstraintType::Distance || k.type == ConstraintType::HorizontalDistance ||
                            k.type == ConstraintType::VerticalDistance) &&
                           k.points.empty() && k.entities.size() == 1 && (k.entities[0] == la || k.entities[0] == lb);
    if (!joinsEnds && !lengthDim) kept.push_back(k);
  }
  s.constraints = std::move(kept);
  const int pc = s.addPoint(c.x, c.y);
  const bool ccw = cross(t1 - c, t2 - c) > 0;
  const int arc = s.addArc(pc, ccw ? pt1 : pt2, ccw ? pt2 : pt1);
  s.entities[arc].radius = radius;
  s.addConstraint({ConstraintType::Tangent, {}, {la, arc}});
  s.addConstraint({ConstraintType::Tangent, {}, {lb, arc}});
  s.addConstraint({ConstraintType::Radius, {}, {arc}, radius});
  if (ea == eb) {
    bool used = false;
    for (int i = 0; i < static_cast<int>(s.entities.size()); ++i)
      for (int q : s.entityPoints(i)) used = used || q == ea;
    if (!used) s.removePoints({ea});
  }
  const SolveResult r = solve(s);
  if (!r.ok) {
    s = backup;
    return "Fillet: " + (r.message.empty() ? std::string("the result cannot be solved") : r.message);
  }
  if (arcOut) *arcOut = arc;
  return {};
}

} // namespace

std::string filletCorner(Sketch& s, int la, int lb, double radius, int* arcOut, const Point* pickA, const Point* pickB) {
  const auto curvy = [&](int e) {
    return e >= 0 && e < static_cast<int>(s.entities.size()) &&
           (s.entities[e].type == EntityType::Spline || s.entities[e].type == EntityType::Ellipse);
  };
  if (curvy(la) || curvy(lb)) return filletCurves(s, la, lb, radius, arcOut, pickA, pickB);
  // Lines and arcs that share no end: rounded where they cross or would meet.
  const int count = static_cast<int>(s.entities.size());
  if (la >= 0 && lb >= 0 && la < count && lb < count && la != lb && radius > 0 && s.entities[la].ends().first >= 0 &&
      s.entities[lb].ends().first >= 0 && s.entities[la].type != EntityType::Circle &&
      s.entities[lb].type != EntityType::Circle) {
    Joints jt(s);
    bool meet = false;
    for (int pa : {s.entities[la].a, s.entities[la].b})
      for (int pb : {s.entities[lb].a, s.entities[lb].b}) meet = meet || jt.same(pa, pb);
    if (!meet) return filletCurves(s, la, lb, radius, arcOut, pickA, pickB);
  }
  const auto isArc = [&](int e) { return e >= 0 && e < static_cast<int>(s.entities.size()) && s.entities[e].type == EntityType::Arc; };
  if (la != lb && radius > 0 && ((isArc(la) && (isArc(lb) || isLine(s, lb))) || (isLine(s, la) && isArc(lb))))
    return filletWithArc(s, la, lb, radius, arcOut);
  if (!isLine(s, la) || !isLine(s, lb) || la == lb) return "Fillet: pick two lines or arcs that meet at a corner";
  if (!(radius > 0)) return "Fillet: the radius must be greater than zero";
  Joints j(s);
  const Entity A = s.entities[la], B = s.entities[lb];
  int ea = -1, eb = -1;
  for (int pa : {A.a, A.b})
    for (int pb : {B.a, B.b})
      if (ea < 0 && j.same(pa, pb)) {
        ea = pa;
        eb = pb;
      }
  if (ea < 0) return "Fillet: the two lines do not meet at a corner";
  const int fa = ea == A.a ? A.b : A.a, fb = eb == B.a ? B.b : B.a;
  const V p = at(s, ea);
  const V u1 = unit(at(s, fa) - p), u2 = unit(at(s, fb) - p);
  const double theta = std::acos(std::clamp(dot(u1, u2), -1.0, 1.0));
  if (theta < 1e-3 || theta > kPi - 1e-3) return "Fillet: the lines are parallel";
  const double t = radius / std::tan(theta / 2);
  if (t >= len(at(s, fa) - p) - 1e-9 || t >= len(at(s, fb) - p) - 1e-9) return "Fillet: the radius is too large for these lines";
  const V t1 = p + u1 * t, t2 = p + u2 * t;
  const V c = p + unit(u1 + u2) * (radius / std::sin(theta / 2));

  const Sketch backup = s;
  int pt1 = ea, pt2 = eb;
  bool dropCorner = false;
  if (ea == eb) {
    // One shared point: give each line its own end at its tangent point.
    pt1 = s.addPoint(t1.x, t1.y);
    pt2 = s.addPoint(t2.x, t2.y);
    Entity& ra = s.entities[la];
    Entity& rb = s.entities[lb];
    (ra.a == ea ? ra.a : ra.b) = pt1;
    (rb.a == eb ? rb.a : rb.b) = pt2;
    dropCorner = true;
  } else {
    s.points[ea] = {t1.x, t1.y};
    s.points[eb] = {t2.x, t2.y};
  }
  // The corner no longer exists: drop what tied the two ends together there
  // and the lines' length dimensions, which measured to it.
  std::vector<Constraint> kept;
  for (const auto& k : s.constraints) {
    const bool joinsEnds = k.type == ConstraintType::Coincident && k.points.size() == 2 &&
                           ((j.same(k.points[0], ea) && j.same(k.points[1], ea)));
    const bool lengthDim = (k.type == ConstraintType::Distance || k.type == ConstraintType::HorizontalDistance ||
                            k.type == ConstraintType::VerticalDistance) &&
                           k.points.empty() && k.entities.size() == 1 && (k.entities[0] == la || k.entities[0] == lb);
    if (!joinsEnds && !lengthDim) kept.push_back(k);
  }
  s.constraints = std::move(kept);

  const int pc = s.addPoint(c.x, c.y);
  const bool ccw = cross(t1 - c, t2 - c) > 0;
  const int arc = s.addArc(pc, ccw ? pt1 : pt2, ccw ? pt2 : pt1);
  s.entities[arc].radius = radius;
  s.addConstraint({ConstraintType::Tangent, {}, {la, arc}});
  s.addConstraint({ConstraintType::Tangent, {}, {lb, arc}});
  s.addConstraint({ConstraintType::Radius, {}, {arc}, radius});
  if (dropCorner) {
    bool used = false;
    for (int i = 0; i < static_cast<int>(s.entities.size()); ++i)
      for (int q : s.entityPoints(i)) used = used || q == ea;
    if (!used) s.removePoints({ea});   // entity indices are unchanged: nothing is built on it now
  }
  const SolveResult r = solve(s);
  if (!r.ok) {
    s = backup;
    return "Fillet: " + (r.message.empty() ? std::string("the result cannot be solved") : r.message);
  }
  if (arcOut) *arcOut = arc;
  return {};
}

std::optional<double> chamferAngleDistance(const Sketch& s, int la, int lb, double distance, double angle) {
  if (!isLine(s, la) || !isLine(s, lb) || la == lb || !(distance > 0)) return std::nullopt;
  Joints j(s);
  const Entity A = s.entities[la], B = s.entities[lb];
  for (int pa : {A.a, A.b})
    for (int pb : {B.a, B.b})
      if (j.same(pa, pb)) {
        const V c = at(s, pa);
        const V u = unit(at(s, pa == A.a ? A.b : A.a) - c), v = unit(at(s, pb == B.a ? B.b : B.a) - c);
        const double theta = std::acos(std::clamp(dot(u, v), -1.0, 1.0));   // the corner's angle
        if (!(angle > 1e-9) || angle + theta >= kPi - 1e-9) return std::nullopt;
        // The triangle corner, cut on A, cut on B: sines over opposite sides.
        return distance * std::sin(angle) / std::sin(theta + angle);
      }
  return std::nullopt;
}

std::string chamferCorner(Sketch& s, int la, int lb, double distance, int* lineOut, double distance2) {
  if (distance2 < 0) distance2 = distance;
  const auto ok = [&](int e) {
    return e >= 0 && e < static_cast<int>(s.entities.size()) &&
           (s.entities[e].type == EntityType::Line || s.entities[e].type == EntityType::Arc);
  };
  if (!ok(la) || !ok(lb) || la == lb) return "Chamfer: pick two lines or arcs that meet at a corner";
  if (!(distance > 0) || !(distance2 > 0)) return "Chamfer: the distance must be greater than zero";
  Joints j(s);
  const Entity A = s.entities[la], B = s.entities[lb];
  int ea = -1, eb = -1;
  for (int pa : {A.a, A.b})
    for (int pb : {B.a, B.b})
      if (ea < 0 && j.same(pa, pb)) {
        ea = pa;
        eb = pb;
      }
  if (ea < 0) return "Chamfer: the two curves do not meet at a corner";
  // Where each curve is cut: `distance` from the corner, straight across
  // (along a line; on an arc, the point that far from the corner).
  const auto cutOn = [&](const Entity& E, int ep, double distance, V& out) {
    const V p = at(s, ep);
    if (E.type == EntityType::Line) {
      const int far = ep == E.a ? E.b : E.a;
      if (distance >= len(at(s, far) - p) - 1e-9) return false;
      out = p + unit(at(s, far) - p) * distance;
      return true;
    }
    const V c = at(s, E.center);
    const double r = len(at(s, E.a) - c);
    if (r < 1e-12 || distance >= 2 * r - 1e-9) return false;
    const double delta = 2 * std::asin(distance / (2 * r));
    const double a0 = std::atan2(at(s, E.a).y - c.y, at(s, E.a).x - c.x);
    const double a1 = std::atan2(at(s, E.b).y - c.y, at(s, E.b).x - c.x);
    double span = a1 - a0;
    while (span <= 0) span += 2 * kPi;
    if (delta >= span - 1e-9) return false;
    const double ang = ep == E.a ? a0 + delta : a1 - delta;   // arcs run anticlockwise a -> b
    out = c + V{r * std::cos(ang), r * std::sin(ang)};
    return true;
  };
  V t1{}, t2{};
  if (!cutOn(A, ea, distance, t1) || !cutOn(B, eb, distance2, t2)) return "Chamfer: the distance is too large for these curves";
  if (len(t1 - t2) < 1e-9) return "Chamfer: the curves run on together there";
  const Sketch backup = s;
  int pt1 = ea, pt2 = eb;
  if (ea == eb) {
    pt1 = s.addPoint(t1.x, t1.y);
    pt2 = s.addPoint(t2.x, t2.y);
    Entity& ra = s.entities[la];
    Entity& rb = s.entities[lb];
    (ra.a == ea ? ra.a : ra.b) = pt1;
    (rb.a == eb ? rb.a : rb.b) = pt2;
  } else {
    s.points[ea] = {t1.x, t1.y};
    s.points[eb] = {t2.x, t2.y};
  }
  std::vector<Constraint> kept;
  for (const auto& k : s.constraints) {
    const bool joinsEnds = k.type == ConstraintType::Coincident && k.points.size() == 2 &&
                           j.same(k.points[0], ea) && j.same(k.points[1], ea);
    const bool lengthDim = (k.type == ConstraintType::Distance || k.type == ConstraintType::HorizontalDistance ||
                            k.type == ConstraintType::VerticalDistance) &&
                           k.points.empty() && k.entities.size() == 1 && (k.entities[0] == la || k.entities[0] == lb);
    // Two curves tangent at the corner no longer touch there.
    const bool cornerTangent = k.type == ConstraintType::Tangent && k.entities.size() == 2 &&
                               ((k.entities[0] == la && k.entities[1] == lb) || (k.entities[0] == lb && k.entities[1] == la));
    if (!joinsEnds && !lengthDim && !cornerTangent) kept.push_back(k);
  }
  s.constraints = std::move(kept);
  const int line = s.addLine(pt1, pt2, A.construction);
  if (ea == eb) {
    bool used = false;
    for (int i = 0; i < static_cast<int>(s.entities.size()); ++i)
      for (int q : s.entityPoints(i)) used = used || q == ea;
    if (!used) s.removePoints({ea});
  }
  const SolveResult r = solve(s);
  if (!r.ok) {
    s = backup;
    return "Chamfer: " + (r.message.empty() ? std::string("the result cannot be solved") : r.message);
  }
  if (lineOut) *lineOut = line;
  return {};
}

std::string extendLine(Sketch& s, int line, double x, double y) {
  if (!isLine(s, line)) return "Extend: click a line near the end to extend";
  const Entity e = s.entities[line];
  const V pa = at(s, e.a), pb = at(s, e.b);
  // The end nearest the click, pointing outward.
  const bool atB = len(V{x, y} - pb) < len(V{x, y} - pa);
  const int endPt = atB ? e.b : e.a;
  for (int i = 0; i < static_cast<int>(s.entities.size()); ++i)
    if (i != line)
      for (int q : s.entityPoints(i))
        if (q == endPt) return "Extend: that end is connected to another curve";
  const V from = atB ? pb : pa, dir = unit(atB ? pb - pa : pa - pb);
  double best = 1e300;
  int target = -1;
  for (int i = 0; i < static_cast<int>(s.entities.size()); ++i) {
    if (i == line) continue;
    const Entity& o = s.entities[i];
    if (o.type == EntityType::Line) {
      const V c = at(s, o.a), d = at(s, o.b) - at(s, o.a);
      const double den = cross(dir, d);
      if (std::abs(den) < 1e-12) continue;
      const double t = cross(c - from, d) / den, u = cross(c - from, dir) / den;
      if (t > 1e-9 && u >= -1e-9 && u <= 1 + 1e-9 && t < best) {
        best = t;
        target = i;
      }
    } else if (isRound(o.type)) {
      const V c = at(s, o.center);
      const V f = from - c;
      const double B = 2 * dot(f, dir), C = dot(f, f) - o.radius * o.radius, disc = B * B - 4 * C;
      if (disc < 0) continue;
      for (double sg : {-1.0, 1.0}) {
        const double t = (-B + sg * std::sqrt(disc)) / 2;
        if (t <= 1e-9 || t >= best) continue;
        if (o.type == EntityType::Arc) {
          const V q = from + dir * t;
          const double ang = std::atan2(q.y - c.y, q.x - c.x);
          const double a0 = std::atan2(at(s, o.a).y - c.y, at(s, o.a).x - c.x);
          double a1 = std::atan2(at(s, o.b).y - c.y, at(s, o.b).x - c.x), aa = ang;
          while (a1 <= a0) a1 += 2 * kPi;
          while (aa < a0) aa += 2 * kPi;
          if (aa > a1 + 1e-9) continue;
        }
        best = t;
        target = i;
      }
    }
  }
  if (target < 0) return "Extend: nothing to extend to in that direction";
  const Sketch backup = s;
  const V to = from + dir * best;
  s.points[endPt] = {to.x, to.y};
  // Remove a length dimension on the line (it changes), keep the end on the target.
  std::erase_if(s.constraints, [&](const Constraint& k) {
    return k.type == ConstraintType::Distance && k.points.empty() && k.entities.size() == 1 && k.entities[0] == line;
  });
  s.addConstraint({ConstraintType::PointOnEntity, {endPt}, {target}});
  const SolveResult r = solve(s);
  if (!r.ok) {
    s = backup;
    return "Extend: " + (r.message.empty() ? std::string("the result cannot be solved") : r.message);
  }
  return {};
}

std::string mirrorEntities(Sketch& s, const std::vector<int>& entities, int mirrorLine, std::vector<int>* created) {
  if (!isLine(s, mirrorLine)) return "Mirror: pick a line to mirror across";
  if (entities.empty()) return "Mirror: pick the curves to mirror";
  const V m0 = at(s, s.entities[mirrorLine].a), md = unit(at(s, s.entities[mirrorLine].b) - m0);
  auto reflect = [&](V p) {
    const V v = p - m0;
    const V along = md * dot(v, md);
    return m0 + along * 2 - v;
  };
  const Sketch backup = s;
  std::map<int, int> twin;   // original point -> mirrored point
  auto mirrored = [&](int p) {
    if (auto it = twin.find(p); it != twin.end()) return it->second;
    const V q = at(s, p);
    const V v = q - m0;
    if (std::abs(cross(md, v)) < 1e-9) return twin[p] = p;   // on the mirror line: shared
    const V r = reflect(q);
    const int n = s.addPoint(r.x, r.y);
    s.addConstraint({ConstraintType::Symmetry, {p, n}, {mirrorLine}});
    return twin[p] = n;
  };
  std::vector<int> made;
  for (int id : entities) {
    if (id == mirrorLine || id < 0 || id >= static_cast<int>(s.entities.size())) continue;
    const Entity e = s.entities[id];
    Entity c = e;
    switch (e.type) {
      case EntityType::Line:
        c.a = mirrored(e.a);
        c.b = mirrored(e.b);
        break;
      case EntityType::Circle:
        c.center = mirrored(e.center);
        break;
      case EntityType::Arc:
        // A mirror turns anticlockwise into clockwise: swap the ends.
        c.center = mirrored(e.center);
        c.a = mirrored(e.b);
        c.b = mirrored(e.a);
        break;
      case EntityType::Spline:
        for (int& f : c.fit) f = mirrored(f);
        c.a = c.fit.front();
        c.b = c.fit.back();
        for (auto& h : c.handles) {   // directions reflect too
          const V t{h.x, h.y};
          const V r = md * (2 * dot(t, md)) - t;
          h = {r.x, r.y};
        }
        break;
      case EntityType::Ellipse:
        c.center = mirrored(e.center);
        c.a = mirrored(e.a);
        if (e.isEllipticalArc()) c.fit = {mirrored(e.fit[1]), mirrored(e.fit[0])};   // anticlockwise again
        break;
    }
    c.projected = false;
    c.included = false;
    s.entities.push_back(c);
    const int ni = static_cast<int>(s.entities.size()) - 1;
    made.push_back(ni);
    if (e.type == EntityType::Circle || e.type == EntityType::Arc)
      s.addConstraint({ConstraintType::Equal, {}, {id, ni}});
  }
  if (made.empty()) return "Mirror: pick the curves to mirror (not the mirror line itself)";
  const SolveResult r = solve(s);
  if (!r.ok) {
    s = backup;
    return "Mirror: " + (r.message.empty() ? std::string("the result cannot be solved") : r.message);
  }
  if (created) *created = made;
  return {};
}

std::vector<ChainSegment> chainOf(const Sketch& s, int entity, bool* closed) {
  if (closed) *closed = false;
  if (entity < 0 || entity >= static_cast<int>(s.entities.size())) return {};
  const Entity& e0 = s.entities[entity];
  if (e0.type == EntityType::Circle) {
    if (closed) *closed = true;
    return {{entity, true}};
  }
  if (e0.type == EntityType::Spline || e0.type == EntityType::Ellipse) return {};
  Joints j(s);
  std::vector<bool> used(s.entities.size(), false);
  used[entity] = true;
  auto eligible = [&](int i) {
    const Entity& e = s.entities[i];
    return !used[i] && (e.type == EntityType::Line || e.type == EntityType::Arc) && e.construction == e0.construction;
  };
  std::vector<ChainSegment> chain = {{entity, true}};
  auto endOf = [&](const ChainSegment& c) { return c.forward ? s.entities[c.entity].b : s.entities[c.entity].a; };
  auto startOf = [&](const ChainSegment& c) { return c.forward ? s.entities[c.entity].a : s.entities[c.entity].b; };
  // Forward from the end, then backward from the start.
  for (bool grew = true; grew;) {
    grew = false;
    const int end = endOf(chain.back());
    if (j.same(end, startOf(chain.front())) && chain.size() > 1) {
      if (closed) *closed = true;
      return chain;
    }
    for (int i = 0; i < static_cast<int>(s.entities.size()) && !grew; ++i)
      if (eligible(i)) {
        if (j.same(s.entities[i].a, end)) chain.push_back({i, true}), used[i] = grew = true;
        else if (j.same(s.entities[i].b, end)) chain.push_back({i, false}), used[i] = grew = true;
      }
  }
  if (j.same(endOf(chain.back()), startOf(chain.front())) && chain.size() > 1) {
    if (closed) *closed = true;
    return chain;
  }
  for (bool grew = true; grew;) {
    grew = false;
    const int start = startOf(chain.front());
    for (int i = 0; i < static_cast<int>(s.entities.size()) && !grew; ++i)
      if (eligible(i)) {
        if (j.same(s.entities[i].b, start)) chain.insert(chain.begin(), {i, true}), used[i] = grew = true;
        else if (j.same(s.entities[i].a, start)) chain.insert(chain.begin(), {i, false}), used[i] = grew = true;
      }
  }
  return chain;
}

std::string offsetChain(Sketch& s, int entity, double distance, std::vector<int>* created, bool wholeChain) {
  if (std::abs(distance) < 1e-9) return "Offset: the distance must not be zero";
  bool closed = false;
  if (entity >= 0 && entity < static_cast<int>(s.entities.size()) &&
      (s.entities[entity].type == EntityType::Spline || s.entities[entity].type == EntityType::Ellipse))
    return offsetCurve(s, entity, distance, created);
  auto chain = chainOf(s, entity, &closed);
  if (chain.empty()) return "Offset: pick a line, arc, circle, ellipse or spline";
  if (!wholeChain && s.entities[entity].type != EntityType::Circle) {   // the picked curve alone
    chain = {{entity, true}};
    closed = false;
  }
  const Sketch backup = s;
  std::vector<int> made;

  if (s.entities[chain[0].entity].type == EntityType::Circle) {
    const Entity c = s.entities[chain[0].entity];
    const double r = c.radius + distance;
    if (r <= 1e-9) return "Offset: the distance is larger than the circle";
    made.push_back(s.addCircleAt(c.center, r, c.construction));
    s.addConstraint({ConstraintType::Offset, {}, {chain[0].entity, made.back()}, std::abs(distance)});
  } else {
    // Each segment in traversal order: start, end, and its offset copy.
    struct Seg {
      int e;
      bool forward;
      bool line;
      V p, q;     // traversal start / end
      V c;        // arc centre
      double r2;  // offset arc radius
      V p2, q2;   // offset ends
      V dir;      // line direction
    };
    std::vector<Seg> segs;
    double area = 0;
    for (const auto& cs : chain) {
      const Entity& e = s.entities[cs.entity];
      Seg g{cs.entity, cs.forward, e.type == EntityType::Line, {}, {}, {}, 0, {}, {}, {}};
      g.p = at(s, cs.forward ? e.a : e.b);
      g.q = at(s, cs.forward ? e.b : e.a);
      if (!g.line) g.c = at(s, e.center);
      segs.push_back(g);
      // Signed area of the outline, arcs sampled.
      const int n = g.line ? 1 : 8;
      V prev = g.p;
      for (int k = 1; k <= n; ++k) {
        V cur = g.q;
        if (!g.line) {
          const double a0 = std::atan2(g.p.y - g.c.y, g.p.x - g.c.x);
          double a1 = std::atan2(g.q.y - g.c.y, g.q.x - g.c.x);
          double sweep = a1 - a0;
          if (g.forward) { while (sweep <= 0) sweep += 2 * kPi; }
          else { while (sweep >= 0) sweep -= 2 * kPi; }
          const double r = len(g.p - g.c);
          cur = g.c + V{std::cos(a0 + sweep * k / n), std::sin(a0 + sweep * k / n)} * r;
        }
        area += cross(prev, cur);
        prev = cur;
      }
    }
    // The right-hand side is outward for an anticlockwise outline.
    const double d = closed && area < 0 ? -distance : distance;
    for (auto& g : segs) {
      if (g.line) {
        g.dir = unit(g.q - g.p);
        const V n{g.dir.y, -g.dir.x};
        g.p2 = g.p + n * d;
        g.q2 = g.q + n * d;
      } else {
        const double r = len(g.p - g.c);
        g.r2 = g.forward ? r + d : r - d;
        if (g.r2 <= 1e-9) return "Offset: the distance is larger than an arc's radius";
        g.p2 = g.c + unit(g.p - g.c) * g.r2;
        g.q2 = g.c + unit(g.q - g.c) * g.r2;
      }
    }
    // Shared points where consecutive offset curves meet.
    const size_t n = segs.size();
    std::vector<int> joins(n + 1, -1);   // joins[i] = start of segment i
    auto meet = [&](const Seg& a, const Seg& b) {
      if (a.line && b.line && std::abs(cross(a.dir, b.dir)) > 1e-9) {
        const double t = cross(b.p2 - a.p2, b.dir) / cross(a.dir, b.dir);
        return a.p2 + a.dir * t;
      }
      return (a.q2 + b.p2) * 0.5;
    };
    for (size_t i = 1; i < n; ++i) {
      const V m = meet(segs[i - 1], segs[i]);
      joins[i] = s.addPoint(m.x, m.y);
    }
    if (closed) {
      const V m = meet(segs[n - 1], segs[0]);
      joins[0] = joins[n] = s.addPoint(m.x, m.y);
    } else {
      joins[0] = s.addPoint(segs[0].p2.x, segs[0].p2.y);
      joins[n] = s.addPoint(segs[n - 1].q2.x, segs[n - 1].q2.y);
    }
    const bool construction = s.entities[entity].construction;
    // One offset constraint holds every copy at the distance from its
    // original (as the familiar tool's offset constraint does): changing the
    // dimension moves the whole copy, and it follows the originals.
    Constraint offset{ConstraintType::Offset, {}, {}, std::abs(distance)};
    for (size_t i = 0; i < n; ++i) {
      const Seg& g = segs[i];
      const int a = joins[i], b = joins[i + 1];
      int made1;
      if (g.line) {
        made1 = s.addLine(a, b, construction);
      } else {
        made1 = s.addArc(s.entities[g.e].center, g.forward ? a : b, g.forward ? b : a, construction);
        s.entities[made1].radius = g.r2;
      }
      made.push_back(made1);
      offset.entities.push_back(g.e);
      offset.entities.push_back(made1);
    }
    s.addConstraint(offset);
  }
  const SolveResult r = solve(s);
  if (!r.ok) {
    s = backup;
    return "Offset: " + (r.message.empty() ? std::string("the result cannot be solved") : r.message);
  }
  if (created) *created = made;
  return {};
}

Point Placement::apply(const Point& p) const {
  const double x = p.x - cx, y = p.y - cy;
  const double c = std::cos(angle), sn = std::sin(angle);
  return {cx + scale * (c * x - sn * y) + dx, cy + scale * (sn * x + c * y) + dy, p.z};
}

namespace {
// Relations that hold whatever the placement (turned, scaled, moved).
bool shapeRelation(ConstraintType t) {
  switch (t) {
    case ConstraintType::Coincident:
    case ConstraintType::Parallel:
    case ConstraintType::Perpendicular:
    case ConstraintType::Equal:
    case ConstraintType::Tangent:
    case ConstraintType::PointOnEntity:
    case ConstraintType::Midpoint:
    case ConstraintType::Concentric:
    case ConstraintType::Collinear:
    case ConstraintType::Symmetry:
    case ConstraintType::Polygon:
    case ConstraintType::Curvature:
    case ConstraintType::Angle:
      return true;
    default:
      return false;
  }
}
bool orientationRelation(ConstraintType t) {
  return t == ConstraintType::Horizontal || t == ConstraintType::Vertical || t == ConstraintType::HorizontalDistance ||
         t == ConstraintType::VerticalDistance;
}
bool sizeDimension(ConstraintType t) {
  return t == ConstraintType::Distance || t == ConstraintType::Radius || t == ConstraintType::Diameter ||
         t == ConstraintType::Offset || t == ConstraintType::HorizontalDistance || t == ConstraintType::VerticalDistance;
}

std::set<int> pointsOf(const Sketch& s, const std::vector<int>& entities) {
  std::set<int> pts;
  for (int id : entities)
    for (int p : s.entityPoints(id)) pts.insert(p);
  return pts;
}

bool validEntities(const Sketch& s, const std::vector<int>& entities) {
  if (entities.empty()) return false;
  for (int id : entities)
    if (id < 0 || id >= static_cast<int>(s.entities.size())) return false;
  return true;
}
} // namespace

std::string copyEntities(Sketch& s, const std::vector<int>& entities, const Placement& place, std::vector<int>* created) {
  if (!validEntities(s, entities)) return "pick the curves first";
  if (!(place.scale > 0)) return "the scale must be greater than zero";
  const Sketch backup = s;
  const std::set<int> ents(entities.begin(), entities.end());
  const std::set<int> pts = pointsOf(s, entities);
  std::map<int, int> pointTwin, entityTwin;
  for (int p : pts) {
    const Point q = place.apply(s.points[p]);
    pointTwin[p] = s.addPoint(q.x, q.y);
  }
  std::vector<int> made;
  for (int id : ents) {
    Entity c = s.entities[id];
    for (int* p : {&c.a, &c.b, &c.center})
      if (*p >= 0) *p = pointTwin.at(*p);
    for (int& f : c.fit) f = pointTwin.at(f);
    c.radius *= place.scale;
    c.projected = false;
    c.included = false;
    for (auto& h : c.handles) {   // tangent handles turn with the copy
      const double cs = std::cos(place.angle), sn = std::sin(place.angle);
      h = {cs * h.x - sn * h.y, sn * h.x + cs * h.y};
    }
    s.entities.push_back(c);
    entityTwin[id] = static_cast<int>(s.entities.size()) - 1;
    made.push_back(entityTwin[id]);
  }
  const bool level = std::abs(std::remainder(place.angle, 2 * std::numbers::pi)) < 1e-12;
  const size_t nc = s.constraints.size();
  for (size_t i = 0; i < nc; ++i) {
    Constraint c = s.constraints[i];
    if (c.driven) continue;
    const bool keep = shapeRelation(c.type) || (level && orientationRelation(c.type)) || sizeDimension(c.type);
    if (!keep || (orientationRelation(c.type) && !level)) continue;
    bool inside = !c.points.empty() || !c.entities.empty();
    for (int p : c.points) inside = inside && pts.count(p);
    for (int e : c.entities) inside = inside && ents.count(e);
    if (!inside) continue;
    for (int& p : c.points) p = pointTwin.at(p);
    for (int& e : c.entities) e = entityTwin.at(e);
    if (sizeDimension(c.type)) c.value *= place.scale;
    c.expression.clear();   // the copy holds its own value
    c.name.clear();
    c.labelX *= place.scale;
    c.labelY *= place.scale;
    s.constraints.push_back(c);
  }
  const SolveResult r = solve(s);
  if (!r.ok) {
    s = backup;
    return r.message.empty() ? std::string("the copies cannot be solved") : r.message;
  }
  if (created) created->insert(created->end(), made.begin(), made.end());
  return {};
}

std::string placeEntities(Sketch& s, const std::vector<int>& entities, const Placement& place) {
  if (!validEntities(s, entities)) return "pick the curves first";
  if (!(place.scale > 0)) return "the scale must be greater than zero";
  const Sketch backup = s;
  const std::set<int> ents(entities.begin(), entities.end());
  std::set<int> pts = pointsOf(s, entities);
  pts.erase(0);   // the origin never moves
  for (int p : pts) s.points[p] = place.apply(s.points[p]);
  for (int id : ents)
    if (s.entities[id].type != EntityType::Line && s.entities[id].type != EntityType::Spline)
      s.entities[id].radius *= place.scale;   // a conic's rho is a shape, not a size
  for (int id : ents)
    for (auto& h : s.entities[id].handles) {   // tangent handles turn with the curve
      const double cs = std::cos(place.angle), sn = std::sin(place.angle);
      h = {cs * h.x - sn * h.y, sn * h.x + cs * h.y};
    }
  const bool level = std::abs(std::remainder(place.angle, 2 * std::numbers::pi)) < 1e-12;
  std::vector<Constraint> kept;
  for (Constraint c : s.constraints) {
    bool anyIn = false, anyOut = false;
    for (int p : c.points) (pts.count(p) ? anyIn : anyOut) = true;
    for (int e : c.entities) (ents.count(e) ? anyIn : anyOut) = true;
    if (anyIn && anyOut) continue;                                   // ties to what stays
    if (anyIn && !level && orientationRelation(c.type)) continue;   // no longer level / upright
    if (anyIn && c.type == ConstraintType::Fix) {
      const Point q = place.apply({c.value, c.value2});
      c.value = q.x, c.value2 = q.y;
    } else if (anyIn && sizeDimension(c.type) && !c.driven) {
      c.value *= place.scale;
      if (place.scale != 1) c.expression.clear();
    }
    kept.push_back(c);
  }
  s.constraints = std::move(kept);
  const SolveResult r = solve(s);
  if (!r.ok) {
    s = backup;
    return r.message.empty() ? std::string("that move cannot be solved") : r.message;
  }
  return {};
}

namespace {

// The pattern's record: its originals and copies tagged (a copy starts with
// its original's tag, so each is given one of its own).
void recordPattern(Sketch& s, Pattern p, const std::vector<int>& entities, const std::vector<int>& made) {
  for (int e : entities) p.sources.push_back(s.tagEntity(e));
  for (int e : made) {
    s.entities[e].id = 0;
    p.copies.push_back(s.tagEntity(e));
  }
  s.patterns.push_back(std::move(p));
}

} // namespace

std::string rectangularPattern(Sketch& s, const std::vector<int>& entities, double angle, int count1, double spacing1,
                               int count2, double spacing2, std::vector<int>* created) {
  if (count1 < 1 || count2 < 1 || count1 * count2 < 2) return "Pattern: at least two copies in all";
  if (static_cast<long long>(count1) * count2 > 1000) return "Pattern: at most 1000 copies in all";
  const Sketch backup = s;
  std::vector<int> made;
  const double ux = std::cos(angle), uy = std::sin(angle), vx = -uy, vy = ux;
  for (int i = 0; i < count1; ++i)
    for (int j = 0; j < count2; ++j) {
      if (i == 0 && j == 0) continue;
      Placement p;
      p.dx = ux * spacing1 * i + vx * spacing2 * j;
      p.dy = uy * spacing1 * i + vy * spacing2 * j;
      if (auto err = copyEntities(s, entities, p, &made); !err.empty()) {
        s = backup;
        return "Pattern: " + err;
      }
    }
  Pattern rec;
  rec.angle = angle;
  rec.count1 = count1;
  rec.spacing1 = spacing1;
  rec.count2 = count2;
  rec.spacing2 = spacing2;
  recordPattern(s, rec, entities, made);
  if (created) created->insert(created->end(), made.begin(), made.end());
  return {};
}

std::string circularPattern(Sketch& s, const std::vector<int>& entities, int center, int count, double totalAngle,
                            std::vector<int>* created) {
  if (count < 2) return "Pattern: at least two copies";
  if (count > 1000) return "Pattern: at most 1000 copies";
  if (center < 0 || center >= static_cast<int>(s.points.size())) return "Pattern: pick the centre point";
  const Sketch backup = s;
  std::vector<int> made;
  const bool full = std::abs(std::abs(totalAngle) - 2 * std::numbers::pi) < 1e-9;
  const double step = full ? totalAngle / count : totalAngle / (count - 1);
  for (int k = 1; k < count; ++k) {
    Placement p;
    p.angle = step * k;
    p.cx = s.points[center].x;
    p.cy = s.points[center].y;
    if (auto err = copyEntities(s, entities, p, &made); !err.empty()) {
      s = backup;
      return "Pattern: " + err;
    }
  }
  Pattern rec;
  rec.circular = true;
  rec.count1 = count;
  rec.totalAngle = totalAngle;
  rec.cx = s.points[center].x;
  rec.cy = s.points[center].y;
  recordPattern(s, rec, entities, made);
  if (created) created->insert(created->end(), made.begin(), made.end());
  return {};
}

int patternOf(const Sketch& s, int entity) {
  if (entity < 0 || entity >= static_cast<int>(s.entities.size())) return -1;
  const int tag = s.entities[entity].id;
  if (tag <= 0) return -1;
  // The newest pattern first: a copy that was patterned again belongs to the later one.
  for (int i = static_cast<int>(s.patterns.size()) - 1; i >= 0; --i) {
    const Pattern& p = s.patterns[i];
    const bool copy = std::find(p.copies.begin(), p.copies.end(), tag) != p.copies.end();
    const bool source = std::find(p.sources.begin(), p.sources.end(), tag) != p.sources.end();
    if (!copy && !source) continue;
    // Still a pattern: an original and a copy are both there.
    const bool hasSource = std::any_of(p.sources.begin(), p.sources.end(), [&](int t) { return s.entityByTag(t) >= 0; });
    const bool hasCopy = std::any_of(p.copies.begin(), p.copies.end(), [&](int t) { return s.entityByTag(t) >= 0; });
    if (hasSource && hasCopy) return i;
  }
  return -1;
}

std::string editPattern(Sketch& s, int pattern, int count1, double spacing1, int count2, double spacing2, double angle) {
  if (pattern < 0 || pattern >= static_cast<int>(s.patterns.size())) return "Pattern: no such pattern";
  const Sketch backup = s;
  const Pattern old = s.patterns[pattern];
  s.patterns.erase(s.patterns.begin() + pattern);
  std::vector<int> gone;
  for (int t : old.copies)
    if (const int e = s.entityByTag(t); e >= 0) gone.push_back(e);
  s.removeEntities(gone);
  std::vector<int> sources;
  for (int t : old.sources)
    if (const int e = s.entityByTag(t); e >= 0) sources.push_back(e);
  if (sources.empty()) {
    s = backup;
    return "Pattern: its original curves are gone";
  }
  std::string err;
  if (old.circular) {
    // The centre: the point still there, else a new one where it was.
    int center = -1;
    for (int i = 0; i < static_cast<int>(s.points.size()) && center < 0; ++i)
      if (std::hypot(s.points[i].x - old.cx, s.points[i].y - old.cy) < 1e-7) center = i;
    if (center < 0) center = s.addPoint(old.cx, old.cy);
    err = circularPattern(s, sources, center, count1, angle);
  } else {
    err = rectangularPattern(s, sources, angle, count1, spacing1, count2, spacing2);
  }
  if (!err.empty()) {
    s = backup;
    return err;
  }
  // Back in its place in the list.
  std::rotate(s.patterns.begin() + pattern, s.patterns.end() - 1, s.patterns.end());
  return {};
}

} // namespace tsr::sketch
