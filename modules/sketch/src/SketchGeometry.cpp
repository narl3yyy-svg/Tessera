#include "tsr/sketch/SketchGeometry.h"

#include <BOPAlgo_Builder.hxx>
#include <BOPAlgo_Tools.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <NCollection_String.hxx>
#include <Font_BRepTextBuilder.hxx>
#include <Font_BRepFont.hxx>
#include <BRepClass_FaceClassifier.hxx>
#include <BRepGProp.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <GC_MakeArcOfCircle.hxx>
#include <GC_MakeArcOfEllipse.hxx>
#include <TColStd_HArray1OfBoolean.hxx>
#include <TColgp_Array1OfVec.hxx>
#include <GeomAPI_ProjectPointOnCurve.hxx>
#include <GeomAPI_Interpolate.hxx>
#include <Eigen/Dense>
#include <math_Matrix.hxx>
#include <BSplCLib.hxx>
#include <NCollection_UtfIterator.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <GCPnts_AbscissaPoint.hxx>
#include <Font_TextFormatter.hxx>
#include <TColStd_Array1OfInteger.hxx>
#include <TColStd_Array1OfReal.hxx>
#include <TColgp_Array1OfPnt.hxx>
#include <Geom_BSplineCurve.hxx>
#include <Geom_BezierCurve.hxx>
#include <TColgp_HArray1OfPnt.hxx>
#include <GProp_GProps.hxx>
#include <Poly_Triangulation.hxx>
#include <Standard_Failure.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS_Vertex.hxx>
#include <TopExp.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <gp_Circ.hxx>
#include <gp_Elips.hxx>

#include <algorithm>
#include <optional>
#include <array>
#include <map>
#include <cmath>
#include <sstream>

namespace tsr::sketch {

gp_Ax3 planeFrame(const std::string& spec, double offset) {
  gp_Ax3 f;
  if (spec == "XY" || spec.empty()) f = gp_Ax3(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1), gp_Dir(1, 0, 0));
  else if (spec == "XZ") f = gp_Ax3(gp_Pnt(0, 0, 0), gp_Dir(0, -1, 0), gp_Dir(1, 0, 0));
  else if (spec == "YZ") f = gp_Ax3(gp_Pnt(0, 0, 0), gp_Dir(1, 0, 0), gp_Dir(0, 1, 0));
  else if (spec.rfind("custom:", 0) == 0) {
    std::vector<double> v;
    std::stringstream ss(spec.substr(7));
    std::string tok;
    while (std::getline(ss, tok, ',')) {
      try {
        v.push_back(std::stod(tok));
      } catch (...) {
        throw SketchError("bad plane '" + spec + "'");
      }
    }
    if (v.size() != 9) throw SketchError("bad plane '" + spec + "'");
    try {
      f = gp_Ax3(gp_Pnt(v[0], v[1], v[2]), gp_Dir(v[3], v[4], v[5]), gp_Dir(v[6], v[7], v[8]));
    } catch (const Standard_Failure&) {
      throw SketchError("bad plane '" + spec + "' (degenerate directions)");
    }
  } else {
    throw SketchError("unknown sketch plane '" + spec + "'");
  }
  if (offset != 0) f.Translate(gp_Vec(f.Direction()) * offset);
  return f;
}

std::string customPlaneSpec(const gp_Ax3& f) {
  std::ostringstream os;
  os.precision(12);
  const gp_Pnt o = f.Location();
  const gp_Dir n = f.Direction(), x = f.XDirection();
  os << "custom:" << o.X() << ',' << o.Y() << ',' << o.Z() << ',' << n.X() << ',' << n.Y() << ',' << n.Z() << ','
     << x.X() << ',' << x.Y() << ',' << x.Z();
  return os.str();
}

gp_Pnt toWorld(const gp_Ax3& f, double x, double y) {
  return f.Location().Translated(gp_Vec(f.XDirection()) * x + gp_Vec(f.YDirection()) * y);
}

void toSketch(const gp_Ax3& f, const gp_Pnt& p, double& x, double& y) {
  const gp_Vec d(f.Location(), p);
  x = d.Dot(gp_Vec(f.XDirection()));
  y = d.Dot(gp_Vec(f.YDirection()));
}

namespace {

// Signed curvature travelling with velocity v (acceleration a).
double signedCurvature(const gp_Vec& v, const gp_Vec& a) {
  const double sp = v.Magnitude();
  return sp < 1e-12 ? 0 : (v.X() * a.Y() - v.Y() * a.X()) / (sp * sp * sp);
}

// A spline end held to another curve (Curvature, G2): the first and second
// derivatives it must have there, in the spline's own direction (unit speed).
struct G2End {
  bool set = false;
  bool g2 = true;   // false: Tangent (G1), only the direction is held
  gp_Vec d1, d2;
};

// The spline and the other curve of a Tangent constraint on a spline ({-1, -1} otherwise).
std::pair<int, int> splineTangent(const Sketch& s, const Constraint& c, int id) {
  if (c.type != ConstraintType::Tangent || c.entities.size() != 2) return {-1, -1};
  if (c.entities[0] == id && c.entities[1] != id) return {id, c.entities[1]};
  if (c.entities[1] == id && c.entities[0] != id) return {id, c.entities[0]};
  (void)s;
  return {-1, -1};
}

std::pair<G2End, G2End> g2Ends(const Sketch& s, int id) {
  const Entity& e = s.entities.at(id);
  std::pair<G2End, G2End> out;
  if (e.type != EntityType::Spline || e.kind != SplineKind::Fit || e.fit.size() < 2 || e.fit.front() == e.fit.back())
    return out;
  bool any = false;
  for (const auto& c : s.constraints)
    any = any || (c.type == ConstraintType::Curvature && c.entities.size() == 2 && c.entities[0] == id) ||
          splineTangent(s, c, id).first >= 0;
  if (!any) return out;
  // The other curves as they are, without these constraints (no loops when
  // two splines are joined to each other).
  Sketch plain = s;
  std::erase_if(plain.constraints, [&](const Constraint& c) {
    if (c.type == ConstraintType::Curvature) return true;
    if (c.type != ConstraintType::Tangent) return false;
    for (int k : c.entities)
      if (k >= 0 && k < static_cast<int>(s.entities.size()) && s.entities[k].type == EntityType::Spline) return true;
    return false;
  });
  const gp_Ax3 flat(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1), gp_Dir(1, 0, 0));
  for (const auto& c : s.constraints) {
    bool atStart = false;
    int other = -1, joint = -1;
    bool g2 = true;
    if (c.type == ConstraintType::Curvature && c.entities.size() == 2 && c.points.size() == 2 && c.entities[0] == id) {
      atStart = c.points[0] == e.fit.front();
      if (!atStart && c.points[0] != e.fit.back()) continue;
      other = c.entities[1];
      joint = c.points[1];
    } else if (const auto [sp, o] = splineTangent(s, c, id); sp >= 0 && o >= 0 && o < static_cast<int>(s.entities.size())) {
      // Tangent (G1): at whichever end the two curves share.
      // (sharing the point, or at the same place: ends joined by a Coincident constraint).
      const auto [o0, o1] = s.entities[o].ends();
      if (o0 < 0) continue;
      const auto meets = [&](int p) {
        for (int q : {o0, o1})
          if (p == q || std::hypot(s.points.at(p).x - s.points.at(q).x, s.points.at(p).y - s.points.at(q).y) < 1e-6)
            return true;
        return false;
      };
      if (meets(e.fit.front())) atStart = true;
      else if (!meets(e.fit.back())) continue;
      other = o;
      joint = atStart ? e.fit.front() : e.fit.back();
      g2 = false;
    } else {
      continue;
    }
    if (other < 0 || other >= static_cast<int>(s.entities.size()) || other == id) continue;
    const TopoDS_Shape os = curve(plain, flat, other);
    if (os.IsNull()) continue;
    BRepAdaptor_Curve oc(TopoDS::Edge(os));
    const gp_Pnt jp(s.points.at(joint).x, s.points.at(joint).y, 0);
    const bool atOtherEnd = oc.Value(oc.LastParameter()).Distance(jp) < oc.Value(oc.FirstParameter()).Distance(jp);
    gp_Pnt q;
    gp_Vec d1, d2;
    oc.D2(atOtherEnd ? oc.LastParameter() : oc.FirstParameter(), q, d1, d2);
    if (d1.Magnitude() < 1e-12) continue;
    // Travelling along the other curve into the joint, then on into the spline.
    const gp_Vec arrive = atOtherEnd ? d1 : -d1;
    const double k = signedCurvature(arrive, d2);
    const gp_Vec u = arrive.Normalized();
    const gp_Vec left(-u.Y(), u.X(), 0);
    G2End g;
    g.set = true;
    g.g2 = g2;
    g.d1 = atStart ? u : -u;   // the spline's own direction
    g.d2 = left * k;           // the same whichever way it is run
    (atStart ? out.first : out.second) = g;
  }
  return out;
}

// A cubic spline through the fit points (chord-length parameters) that meets
// every condition exactly: handles fix the derivative at their points, G2
// ends fix the first and second derivatives, free ends are natural. Each
// condition past one per end gets a knot of its own, so the system is square.
Handle(Geom_BSplineCurve) conditionedSpline(const Sketch& s, const gp_Ax3& f, const Entity& e, const G2End& g0,
                                            const G2End& g1) {
  std::vector<gp_Vec> pts, hand;
  for (size_t i = 0; i < e.fit.size(); ++i) {
    const gp_Vec p(s.points.at(e.fit[i]).x, s.points.at(e.fit[i]).y, 0);
    if (!pts.empty() && (pts.back() - p).Magnitude() < 1e-7) continue;
    pts.push_back(p);
    hand.push_back(i < e.handles.size() ? gp_Vec(e.handles[i].x, e.handles[i].y, 0) : gp_Vec(0, 0, 0));
  }
  const int n = static_cast<int>(pts.size());
  if (n < 2) return nullptr;
  std::vector<double> u(n, 0);
  for (int i = 1; i < n; ++i) u[i] = u[i - 1] + (pts[i] - pts[i - 1]).Magnitude();
  struct Cond {
    double t;
    int order;
    gp_Vec v;
  };
  std::vector<Cond> conds;
  std::vector<int> extraInSpan(n - 1, 0);
  for (int i = 0; i < n; ++i) conds.push_back({u[i], 0, pts[i]});
  // The ends.
  for (int end = 0; end < 2; ++end) {
    const G2End& g = end == 0 ? g0 : g1;
    const int i = end == 0 ? 0 : n - 1;
    if (g.set) {
      conds.push_back({u[i], 1, g.d1});
      if (g.g2) {
        conds.push_back({u[i], 2, g.d2});
        ++extraInSpan[end == 0 ? 0 : n - 2];
      }
    } else if (hand[i].Magnitude() > 1e-9) {
      conds.push_back({u[i], 1, hand[i]});
    } else {
      conds.push_back({u[i], 2, gp_Vec(0, 0, 0)});   // natural
    }
  }
  // Handles inside.
  for (int i = 1; i < n - 1; ++i)
    if (hand[i].Magnitude() > 1e-9) {
      conds.push_back({u[i], 1, hand[i]});
      ++extraInSpan[i];
    }
  std::vector<double> flat = {u[0], u[0], u[0], u[0]};
  for (int i = 0; i < n - 1; ++i) {
    if (i > 0) flat.push_back(u[i]);
    for (int k = 1; k <= extraInSpan[i]; ++k) flat.push_back(u[i] + (u[i + 1] - u[i]) * k / (extraInSpan[i] + 1));
  }
  for (int k = 0; k < 4; ++k) flat.push_back(u[n - 1]);
  const int np = static_cast<int>(flat.size()) - 4;
  if (np != static_cast<int>(conds.size())) return nullptr;
  TColStd_Array1OfReal fk(1, static_cast<int>(flat.size()));
  for (size_t i = 0; i < flat.size(); ++i) fk.SetValue(static_cast<int>(i) + 1, flat[i]);
  Eigen::MatrixXd A = Eigen::MatrixXd::Zero(np, np);
  Eigen::MatrixXd b(np, 2);
  for (int r = 0; r < np; ++r) {
    const Cond& c = conds[r];
    math_Matrix basis(1, 3, 1, 4);
    int first = 0;
    if (BSplCLib::EvalBsplineBasis(2, 4, fk, c.t, first, basis) != 0) return nullptr;
    for (int k = 0; k < 4; ++k) {
      const int col = first - 1 + k;
      if (col >= 0 && col < np) A(r, col) = basis(c.order + 1, k + 1);
    }
    b(r, 0) = c.v.X();
    b(r, 1) = c.v.Y();
  }
  const Eigen::FullPivLU<Eigen::MatrixXd> lu(A);
  if (!lu.isInvertible()) return nullptr;
  const Eigen::MatrixXd x = lu.solve(b);
  // Knots and their multiplicities from the flat list.
  std::vector<double> kv;
  std::vector<int> km;
  for (double k : flat) {
    if (!kv.empty() && std::abs(k - kv.back()) < 1e-12) ++km.back();
    else {
      kv.push_back(k);
      km.push_back(1);
    }
  }
  TColgp_Array1OfPnt poles(1, np);
  for (int i = 0; i < np; ++i) poles.SetValue(i + 1, toWorld(f, x(i, 0), x(i, 1)));
  TColStd_Array1OfReal knots(1, static_cast<int>(kv.size()));
  TColStd_Array1OfInteger mults(1, static_cast<int>(km.size()));
  for (size_t i = 0; i < kv.size(); ++i) {
    knots.SetValue(static_cast<int>(i) + 1, kv[i]);
    mults.SetValue(static_cast<int>(i) + 1, km[i]);
  }
  return new Geom_BSplineCurve(poles, knots, mults, 3);
}

} // namespace

TopoDS_Shape curve(const Sketch& s, const gp_Ax3& f, int id) {
  const Entity& e = s.entities.at(id);
  // Included 3D geometry stands `z` above the plane.
  auto P = [&](int i) {
    const Point& q = s.points.at(i);
    return toWorld(f, q.x, q.y).Translated(gp_Vec(f.Direction()) * q.z);
  };
  try {
    switch (e.type) {
      case EntityType::Line: {
        const gp_Pnt a = P(e.a), b = P(e.b);
        if (a.Distance(b) < 1e-7) return {};
        return BRepBuilderAPI_MakeEdge(a, b).Edge();
      }
      case EntityType::Circle: {
        if (e.radius < 1e-7) return {};
        return BRepBuilderAPI_MakeEdge(gp_Circ(gp_Ax2(P(e.center), f.Direction(), f.XDirection()), e.radius)).Edge();
      }
      case EntityType::Arc: {
        if (e.radius < 1e-7 || P(e.a).Distance(P(e.b)) < 1e-7) return {};
        const gp_Circ c(gp_Ax2(P(e.center), f.Direction(), f.XDirection()), e.radius);
        GC_MakeArcOfCircle arc(c, P(e.a), P(e.b), true);
        if (!arc.IsDone()) return {};
        return BRepBuilderAPI_MakeEdge(arc.Value()).Edge();
      }
      case EntityType::Ellipse: {
        const gp_Pnt c = P(e.center), a = P(e.a);
        const double A = c.Distance(a), B = std::abs(e.radius);
        if (A < 1e-7 || B < 1e-7) return {};
        // OCCT wants the major radius first: if the drawn axis is the short
        // one, the long axis runs across it.
        gp_Dir major(gp_Vec(c, a));
        if (A < B) major = f.Direction().Crossed(major);
        const gp_Elips el(gp_Ax2(c, f.Direction(), major), std::max(A, B), std::min(A, B));
        if (e.isEllipticalArc()) {
          if (P(e.fit[0]).Distance(P(e.fit[1])) < 1e-7) return {};
          GC_MakeArcOfEllipse arc(el, P(e.fit[0]), P(e.fit[1]), true);
          if (!arc.IsDone()) return {};
          return BRepBuilderAPI_MakeEdge(arc.Value()).Edge();
        }
        return BRepBuilderAPI_MakeEdge(el).Edge();
      }
      case EntityType::Spline: {
        if (e.kind == SplineKind::Conic) {
          // A rational quadratic Bezier: start, vertex, end; the vertex's
          // weight rho / (1 - rho) gives the conic its rho.
          const double rho = e.radius;
          if (e.fit.size() != 3 || !(rho > 0 && rho < 1)) return {};
          TColgp_Array1OfPnt poles(1, 3);
          TColStd_Array1OfReal weights(1, 3);
          for (int i = 0; i < 3; ++i) poles.SetValue(i + 1, P(e.fit[i]));
          if (poles(1).Distance(poles(3)) < 1e-7) return {};
          weights.SetValue(1, 1);
          weights.SetValue(2, rho / (1 - rho));
          weights.SetValue(3, 1);
          return BRepBuilderAPI_MakeEdge(Handle(Geom_BezierCurve)(new Geom_BezierCurve(poles, weights))).Edge();
        }
        if (e.kind == SplineKind::Control) {
          // A clamped B-spline of degree 3 (less with fewer points) on its
          // control frame: it starts and ends on the frame's ends.
          std::vector<gp_Pnt> pts;
          for (int i : e.fit) pts.push_back(P(i));
          // Closed (the frame's last point is its first): a periodic B-spline
          // round the frame, smooth everywhere.
          if (e.fit.size() > 3 && e.fit.front() == e.fit.back()) {
            pts.pop_back();
            const int n = static_cast<int>(pts.size());
            for (int i = 0; i < n; ++i)
              if (pts[i].Distance(pts[(i + 1) % n]) < 1e-7) return {};
            const int deg = std::min(3, n - 1);
            TColgp_Array1OfPnt poles(1, n);
            for (int i = 0; i < n; ++i) poles.SetValue(i + 1, pts[i]);
            TColStd_Array1OfReal knots(1, n + 1);
            TColStd_Array1OfInteger mults(1, n + 1);
            for (int i = 1; i <= n + 1; ++i) {
              knots.SetValue(i, static_cast<double>(i - 1));
              mults.SetValue(i, 1);
            }
            return BRepBuilderAPI_MakeEdge(Handle(Geom_BSplineCurve)(new Geom_BSplineCurve(poles, knots, mults, deg, true))).Edge();
          }
          const int n = static_cast<int>(pts.size());
          if (n < 2 || (n < 4 && pts.front().Distance(pts.back()) < 1e-7)) return {};
          const int deg = std::min(3, n - 1);
          TColgp_Array1OfPnt poles(1, n);
          for (int i = 0; i < n; ++i) poles.SetValue(i + 1, pts[i]);
          const int nk = n - deg + 1;
          TColStd_Array1OfReal knots(1, nk);
          TColStd_Array1OfInteger mults(1, nk);
          for (int i = 1; i <= nk; ++i) {
            knots.SetValue(i, static_cast<double>(i - 1));
            mults.SetValue(i, (i == 1 || i == nk) ? deg + 1 : 1);
          }
          return BRepBuilderAPI_MakeEdge(Handle(Geom_BSplineCurve)(new Geom_BSplineCurve(poles, knots, mults, deg))).Edge();
        }
        // Fit points, without repeats; a closed spline is periodic. Tangent
        // handles that are set fix the derivative there (chord-length
        // parameters, so length 1 is the natural speed). An end held by a
        // Curvature (G2) constraint matches the curve it joins exactly; one held
        // by a Tangent constraint leaves in that curve's direction (G1).
        if (const auto [g0, g1] = g2Ends(s, id); g0.set || g1.set)
          if (const Handle(Geom_BSplineCurve) g = conditionedSpline(s, f, e, g0, g1); !g.IsNull())
            return BRepBuilderAPI_MakeEdge(g).Edge();
        const std::vector<Point>& handles = e.handles;
        const bool closed = e.fit.size() > 2 && e.fit.front() == e.fit.back();
        std::vector<gp_Pnt> pts;
        std::vector<gp_Vec> tans;
        bool anyTangent = false;
        for (size_t i = 0; i < e.fit.size() - (closed ? 1 : 0); ++i) {
          const gp_Pnt p = P(e.fit[i]);
          gp_Vec t(0, 0, 0);
          if (i < handles.size()) t = gp_Vec(f.XDirection()) * handles[i].x + gp_Vec(f.YDirection()) * handles[i].y;
          if (pts.empty() || pts.back().Distance(p) > 1e-7) {
            pts.push_back(p);
            tans.push_back(t);
            anyTangent = anyTangent || t.Magnitude() > 1e-9;
          }
        }
        if (closed && pts.size() > 1 && pts.back().Distance(pts.front()) < 1e-7) {
          pts.pop_back();
          tans.pop_back();
        }
        if (pts.size() < 2) return {};
        if (pts.size() == 2 && !closed && !anyTangent) return BRepBuilderAPI_MakeEdge(pts[0], pts[1]).Edge();
        if (closed && pts.size() < 3) return {};
        const int n = static_cast<int>(pts.size());
        Handle(TColgp_HArray1OfPnt) arr = new TColgp_HArray1OfPnt(1, n);
        for (int i = 0; i < n; ++i) arr->SetValue(i + 1, pts[i]);
        if (anyTangent) {
          TColgp_Array1OfVec tv(1, n);
          Handle(TColStd_HArray1OfBoolean) flags = new TColStd_HArray1OfBoolean(1, n);
          for (int i = 0; i < n; ++i) {
            const bool set = tans[i].Magnitude() > 1e-9;
            tv.SetValue(i + 1, set ? tans[i] : gp_Vec(1, 0, 0));
            flags->SetValue(i + 1, set);
          }
          GeomAPI_Interpolate withTangents(arr, closed, 1e-7);
          withTangents.Load(tv, flags, false);
          withTangents.Perform();
          if (withTangents.IsDone()) return BRepBuilderAPI_MakeEdge(withTangents.Curve()).Edge();
        }
        GeomAPI_Interpolate interp(arr, closed, 1e-7);
        interp.Perform();
        if (!interp.IsDone()) return {};
        return BRepBuilderAPI_MakeEdge(interp.Curve()).Edge();
      }
    }
  } catch (const Standard_Failure&) {
  }
  return {};
}

namespace {
// A curve with a point off the sketch plane (3D sketch, included geometry).
bool offPlane(const Sketch& s, int i) {
  for (int p : s.entityPoints(i))
    if (p >= 0 && std::abs(s.points.at(p).z) > 1e-9) return true;
  return false;
}

TopoDS_Shape entityCurves(const Sketch& s, const gp_Ax3& f, bool construction, bool planarOnly = false) {
  TopoDS_Compound c;
  BRep_Builder b;
  b.MakeCompound(c);
  for (int i = 0; i < static_cast<int>(s.entities.size()); ++i) {
    if (s.entities[i].construction != construction) continue;
    if (planarOnly && (s.entities[i].included || offPlane(s, i))) continue;   // 3D curves bound no profile
    const TopoDS_Shape e = curve(s, f, i);
    if (!e.IsNull()) b.Add(c, e);
  }
  return c;
}
} // namespace

TopoDS_Shape textShape(const Sketch& s, const gp_Ax3& f, int id) {
  const Text& t = s.texts.at(id);
  if (t.text.empty() || !(t.height > 0)) return {};
  try {
    Font_BRepFont font;
    const TCollection_AsciiString family(t.font.empty() ? "sans-serif" : t.font.c_str());
    const Font_FontAspect aspect = t.bold && t.italic ? Font_FontAspect_BoldItalic
                                   : t.bold           ? Font_FontAspect_Bold
                                   : t.italic         ? Font_FontAspect_Italic
                                                      : Font_FontAspect_Regular;
    if (!font.FindAndInit(family, aspect, t.height, Font_StrictLevel_Any) &&
        !font.FindAndInit(family, Font_FontAspect_Regular, t.height, Font_StrictLevel_Any))
      return {};
    const Point& p = s.points.at(t.point);
    Font_BRepTextBuilder builder;
    if (t.path >= 0) {
      // Text on a path: each letter stands on the curve, upright to it.
      const TopoDS_Shape c = curve(s, f, t.path);
      if (c.IsNull()) return {};
      BRepAdaptor_Curve ac(TopoDS::Edge(c));
      const double L = GCPnts_AbscissaPoint::Length(ac);
      // Letters and their advances.
      std::vector<Standard_Utf32Char> chars;
      for (NCollection_Utf8Iter it(t.text.c_str()); *it != 0; ++it) chars.push_back(*it);
      std::vector<double> adv(chars.size());
      double width = 0;
      for (size_t i = 0; i < chars.size(); ++i) {
        adv[i] = font.AdvanceX(chars[i], i + 1 < chars.size() ? chars[i + 1] : 0) + t.spacing;
        width += adv[i];
      }
      // Longer than the path: the letters drawn closer together so they fit on it.
      if (width > L && width > 1e-12) {
        const double k = L / width;
        for (double& a : adv) a *= k;
        width = L;
      }
      double at = t.hAlign == "center" ? (L - width) / 2 : t.hAlign == "right" ? L - width : 0;
      TopoDS_Compound out;
      BRep_Builder bb;
      bb.MakeCompound(out);
      for (size_t i = 0; i < chars.size(); ++i) {
        const double s0 = std::clamp(at, 0.0, L);
        const double along = t.flip ? L - s0 : s0;
        GCPnts_AbscissaPoint ap(ac, along, ac.FirstParameter());
        if (!ap.IsDone()) break;
        gp_Pnt q;
        gp_Vec d;
        ac.D1(ap.Parameter(), q, d);
        if (d.Magnitude() < 1e-12) break;
        if (t.flip) d.Reverse();
        if (chars[i] != ' ') {
          char32_t one[2] = {chars[i], 0};
          const NCollection_String letter(reinterpret_cast<const Standard_Utf32Char*>(one));
          const TopoDS_Shape g = builder.Perform(font, letter, gp_Ax3(q, f.Direction(), gp_Dir(d)), Graphic3d_HTA_LEFT,
                                                 Graphic3d_VTA_BOTTOM);
          if (!g.IsNull()) bb.Add(out, g);
        }
        at += adv[i];
      }
      return out;
    }
    gp_Dir x = f.XDirection();
    x.Rotate(gp_Ax1(f.Location(), f.Direction()), t.angle);
    const gp_Dir y = f.Direction().Crossed(x);
    if (t.corner >= 0) {
      // A text box: the lines aligned between its corners (in the text's
      // own, possibly turned, frame).
      const Point& c = s.points.at(t.corner);
      const gp_Vec d(toWorld(f, p.x, p.y), toWorld(f, c.x, c.y));
      const double u = d.Dot(gp_Vec(x)), v = d.Dot(gp_Vec(y));
      const double u0 = std::min(0.0, u), u1 = std::max(0.0, u), v0 = std::min(0.0, v), v1 = std::max(0.0, v);
      const double au = t.hAlign == "center" ? (u0 + u1) / 2 : t.hAlign == "right" ? u1 : u0;
      const double av = t.vAlign == "middle" ? (v0 + v1) / 2 : t.vAlign == "top" ? v1 : v0;
      const gp_Pnt anchor = toWorld(f, p.x, p.y).Translated(gp_Vec(x) * au + gp_Vec(y) * av);
      if (t.spacing != 0) {
        // Character spacing: laid out here, letter by letter - words wrapped
        // to the box's width, each line aligned, the block aligned on the anchor.
        std::vector<std::vector<Standard_Utf32Char>> lines(1);
        std::vector<Standard_Utf32Char> chars;
        for (NCollection_Utf8Iter it(t.text.c_str()); *it != 0; ++it) chars.push_back(*it);
        auto widthOf = [&](const std::vector<Standard_Utf32Char>& l) {
          double w = 0;
          for (size_t i = 0; i < l.size(); ++i) w += font.AdvanceX(l[i], i + 1 < l.size() ? l[i + 1] : 0) + t.spacing;
          return l.empty() ? 0.0 : w - t.spacing;
        };
        const double boxW = u1 - u0;
        std::vector<Standard_Utf32Char> word;
        auto flushWord = [&] {
          auto& line = lines.back();
          std::vector<Standard_Utf32Char> joined = line;
          if (!joined.empty()) joined.push_back(' ');
          joined.insert(joined.end(), word.begin(), word.end());
          if (!line.empty() && boxW > 1e-9 && widthOf(joined) > boxW) lines.push_back(word);
          else line = joined;
          word.clear();
        };
        for (Standard_Utf32Char ch : chars) {
          if (ch == '\n') {
            flushWord();
            lines.emplace_back();
          } else if (ch == ' ') {
            flushWord();
          } else {
            word.push_back(ch);
          }
        }
        flushWord();
        const double lineH = font.LineSpacing(), ascent = font.Ascender(), descent = -font.Descender();
        const double n = static_cast<double>(lines.size());
        // Baseline of the first line, so the block meets the anchor as aligned.
        const double top = t.vAlign == "top" ? 0 : t.vAlign == "middle" ? ((n - 1) * lineH + ascent + descent) / 2
                                                                        : (n - 1) * lineH + ascent + descent;
        // Letters are placed by the bottom of their line (below the baseline).
        TopoDS_Compound out;
        BRep_Builder bb;
        bb.MakeCompound(out);
        for (size_t li = 0; li < lines.size(); ++li) {
          const auto& line = lines[li];
          const double w = widthOf(line);
          double at = t.hAlign == "center" ? -w / 2 : t.hAlign == "right" ? -w : 0;
          const double yb = top - (ascent + descent) - static_cast<double>(li) * lineH;
          for (size_t i = 0; i < line.size(); ++i) {
            if (line[i] != ' ') {
              char32_t one[2] = {line[i], 0};
              const NCollection_String letter(reinterpret_cast<const Standard_Utf32Char*>(one));
              const gp_Ax3 here(anchor.Translated(gp_Vec(x) * at + gp_Vec(y) * yb), f.Direction(), x);
              const TopoDS_Shape g = builder.Perform(font, letter, here, Graphic3d_HTA_LEFT, Graphic3d_VTA_BOTTOM);
              if (!g.IsNull()) bb.Add(out, g);
            }
            at += font.AdvanceX(line[i], i + 1 < line.size() ? line[i + 1] : 0) + t.spacing;
          }
        }
        return out;
      }
      Handle(Font_TextFormatter) fmt = new Font_TextFormatter();
      fmt->SetupAlignment(t.hAlign == "center" ? Graphic3d_HTA_CENTER : t.hAlign == "right" ? Graphic3d_HTA_RIGHT
                                                                                            : Graphic3d_HTA_LEFT,
                         t.vAlign == "middle" ? Graphic3d_VTA_CENTER : t.vAlign == "top" ? Graphic3d_VTA_TOP
                                                                                        : Graphic3d_VTA_BOTTOM);
      // Lines longer than the box wrap at a word (the box's width).
      if (u1 - u0 > 1e-9 && font.Scale() > 0) {
        // In the font's own units (the builder scales them to the model).
        fmt->SetWrapping(static_cast<Standard_ShortReal>((u1 - u0) / font.Scale()));
        fmt->SetWordWrapping(true);
      }
      fmt->Append(NCollection_String(t.text.c_str()), *font.FTFont());
      fmt->Format();
      return builder.Perform(font, fmt, gp_Ax3(anchor, f.Direction(), x));
    }
    const gp_Ax3 pen(toWorld(f, p.x, p.y), f.Direction(), x);
    if (t.spacing != 0) {
      // Letter by letter, each advance plus the extra space.
      std::vector<Standard_Utf32Char> chars;
      for (NCollection_Utf8Iter it(t.text.c_str()); *it != 0; ++it) chars.push_back(*it);
      TopoDS_Compound out;
      BRep_Builder bb;
      bb.MakeCompound(out);
      double at = 0;
      for (size_t i = 0; i < chars.size(); ++i) {
        if (chars[i] != ' ') {
          char32_t one[2] = {chars[i], 0};
          const NCollection_String letter(reinterpret_cast<const Standard_Utf32Char*>(one));
          const gp_Ax3 here(pen.Location().Translated(gp_Vec(x) * at), f.Direction(), x);
          const TopoDS_Shape g = builder.Perform(font, letter, here, Graphic3d_HTA_LEFT, Graphic3d_VTA_BOTTOM);
          if (!g.IsNull()) bb.Add(out, g);
        }
        at += font.AdvanceX(chars[i], i + 1 < chars.size() ? chars[i + 1] : 0) + t.spacing;
      }
      return out;
    }
    return builder.Perform(font, NCollection_String(t.text.c_str()), pen, Graphic3d_HTA_LEFT, Graphic3d_VTA_BOTTOM);
  } catch (const Standard_Failure&) {
    return {};
  }
}

TopoDS_Shape curves(const Sketch& s, const gp_Ax3& f, bool construction) {
  const TopoDS_Shape base = entityCurves(s, f, construction);
  if (construction || s.texts.empty()) return base;
  TopoDS_Compound c;
  BRep_Builder b;
  b.MakeCompound(c);
  if (!base.IsNull())
    for (TopExp_Explorer it(base, TopAbs_EDGE); it.More(); it.Next()) b.Add(c, it.Current());
  for (int i = 0; i < static_cast<int>(s.texts.size()); ++i)
    if (const TopoDS_Shape ts = textShape(s, f, i); !ts.IsNull())
      for (TopExp_Explorer it(ts, TopAbs_EDGE); it.More(); it.Next()) b.Add(c, it.Current());
  return c;
}

namespace {
// A point inside the face: the centroid of one of its mesh triangles.
bool interiorPoint(const TopoDS_Face& face, const gp_Ax3& f, double& x, double& y) {
  BRepMesh_IncrementalMesh mesh(face, 0.01, false, 0.5, false);
  TopLoc_Location loc;
  const Handle(Poly_Triangulation) tri = BRep_Tool::Triangulation(face, loc);
  if (tri.IsNull() || tri->NbTriangles() == 0) return false;
  // Largest triangle: its centroid is far from the boundary.
  double best = -1;
  gp_Pnt bestP;
  for (int i = 1; i <= tri->NbTriangles(); ++i) {
    int n1, n2, n3;
    tri->Triangle(i).Get(n1, n2, n3);
    const gp_Pnt a = tri->Node(n1).Transformed(loc), b = tri->Node(n2).Transformed(loc),
                 c = tri->Node(n3).Transformed(loc);
    const double area = gp_Vec(a, b).Crossed(gp_Vec(a, c)).Magnitude();
    if (area > best) {
      best = area;
      bestP = gp_Pnt((a.XYZ() + b.XYZ() + c.XYZ()) / 3);
    }
  }
  toSketch(f, bestP, x, y);
  return true;
}
} // namespace

std::vector<Profile> profiles(const Sketch& s, const gp_Ax3& f) {
  std::vector<Profile> out;
  // Text: each letter's face (with its holes) is a profile of its own.
  for (int i = 0; i < static_cast<int>(s.texts.size()); ++i) {
    const TopoDS_Shape ts = textShape(s, f, i);
    if (ts.IsNull()) continue;
    for (TopExp_Explorer it(ts, TopAbs_FACE); it.More(); it.Next()) {
      Profile p;
      p.face = TopoDS::Face(it.Current());
      GProp_GProps g;
      BRepGProp::SurfaceProperties(p.face, g);
      p.area = g.Mass();
      if (p.area > 1e-9 && interiorPoint(p.face, f, p.x, p.y)) out.push_back(p);
    }
  }
  const TopoDS_Shape edges = entityCurves(s, f, false, true);
  if (!TopExp_Explorer(edges, TopAbs_EDGE).More()) {
    std::stable_sort(out.begin(), out.end(), [](const Profile& a, const Profile& b) { return a.area > b.area; });
    return out;
  }
  try {
    // Split the curves at every crossing, chain them into wires, and let
    // OCCT build the faces of the planar arrangement.
    int count = 0;
    for (TopExp_Explorer it(edges, TopAbs_EDGE); it.More(); it.Next()) ++count;
    TopoDS_Shape splitEdges = edges;
    if (count > 1) {
      BOPAlgo_Builder split;
      for (TopExp_Explorer it(edges, TopAbs_EDGE); it.More(); it.Next()) split.AddArgument(it.Current());
      split.SetRunParallel(false);
      split.Perform();
      if (split.HasErrors()) return out;
      splitEdges = split.Shape();
    }
    // Dangling pieces bound no region (a line ending inside a circle, the
    // tail of a line past a corner): drop edges with a free end, again and
    // again, so only closed loops remain.
    std::vector<TopoDS_Edge> kept;
    for (TopExp_Explorer it(splitEdges, TopAbs_EDGE); it.More(); it.Next()) kept.push_back(TopoDS::Edge(it.Current()));
    for (bool changed = true; changed;) {
      changed = false;
      std::vector<TopoDS_Edge> next;
      for (const auto& e : kept) {
        TopoDS_Vertex v0, v1;
        TopExp::Vertices(e, v0, v1);
        auto degree = [&](const TopoDS_Vertex& v) {
          int d = 0;
          for (const auto& k : kept)
            for (TopExp_Explorer vx(k, TopAbs_VERTEX); vx.More(); vx.Next())
              if (vx.Current().IsSame(v)) ++d;
          return d;
        };
        const bool closed = !v0.IsNull() && v0.IsSame(v1);
        if (!closed && (v0.IsNull() || v1.IsNull() || degree(v0) < 2 || degree(v1) < 2)) {
          changed = true;
          continue;
        }
        next.push_back(e);
      }
      kept.swap(next);
    }
    if (kept.empty()) return out;
    TopoDS_Compound loops;
    BRep_Builder lb;
    lb.MakeCompound(loops);
    for (const auto& e : kept) lb.Add(loops, e);
    splitEdges = loops;
    TopoDS_Shape wires, faces;
    BOPAlgo_Tools::EdgesToWires(splitEdges, wires, /*shared=*/true);
    if (!BOPAlgo_Tools::WiresToFaces(wires, faces)) return out;
    for (TopExp_Explorer it(faces, TopAbs_FACE); it.More(); it.Next()) {
      Profile p;
      p.face = TopoDS::Face(it.Current());
      GProp_GProps g;
      BRepGProp::SurfaceProperties(p.face, g);
      p.area = g.Mass();
      if (p.area < 1e-9 || !interiorPoint(p.face, f, p.x, p.y)) continue;
      out.push_back(p);
    }
  } catch (const Standard_Failure&) {
    return {};
  }
  std::stable_sort(out.begin(), out.end(), [](const Profile& a, const Profile& b) { return a.area > b.area; });
  return out;
}

int profileAt(const std::vector<Profile>& ps, const gp_Ax3& f, double x, double y) {
  const gp_Pnt p = toWorld(f, x, y);
  // Smallest region containing the point (regions do not overlap, but be safe).
  int best = -1;
  for (int i = 0; i < static_cast<int>(ps.size()); ++i) {
    BRepClass_FaceClassifier cls(ps[i].face, p, 1e-6);
    if (cls.State() == TopAbs_IN && (best < 0 || ps[i].area < ps[best].area)) best = i;
  }
  return best;
}

std::vector<SplineHandle> splineHandles(const Sketch& s, int entity) {
  std::vector<SplineHandle> out;
  if (entity < 0 || entity >= static_cast<int>(s.entities.size())) return out;
  const Entity& e = s.entities[entity];
  if (e.type != EntityType::Spline || e.kind != SplineKind::Fit) return out;
  const gp_Ax3 xy(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1), gp_Dir(1, 0, 0));
  const TopoDS_Shape sh = curve(s, xy, entity);
  if (sh.IsNull()) return out;
  double t0 = 0, t1 = 0;
  const Handle(Geom_Curve) gc = BRep_Tool::Curve(TopoDS::Edge(sh), t0, t1);
  if (gc.IsNull()) return out;
  const bool closed = e.fit.size() > 2 && e.fit.front() == e.fit.back();
  const int n = static_cast<int>(e.fit.size()) - (closed ? 1 : 0);
  for (int i = 0; i < n; ++i) {
    SplineHandle h;
    h.index = i;
    const Point& q = s.points.at(e.fit[i]);
    h.x = q.x;
    h.y = q.y;
    // Drawn a third of the shorter neighbouring chord long, as a Bezier handle.
    double arm = 1e300;
    for (int j : {i - 1, i + 1}) {
      const int k = closed ? (j + n) % n : j;
      if (k < 0 || k >= static_cast<int>(e.fit.size())) continue;
      const Point& o = s.points.at(e.fit[k]);
      const double d = std::hypot(o.x - q.x, o.y - q.y);
      if (d > 1e-9) arm = std::min(arm, d / 3);
    }
    h.arm = arm < 1e299 ? arm : 1.0;
    h.set = i < static_cast<int>(e.handles.size()) && std::hypot(e.handles[i].x, e.handles[i].y) > 1e-9;
    if (h.set) {
      h.tx = e.handles[i].x;
      h.ty = e.handles[i].y;
    } else {
      // The direction the curve runs there.
      try {
        GeomAPI_ProjectPointOnCurve proj(gp_Pnt(q.x, q.y, 0), gc, t0, t1);
        if (proj.NbPoints() > 0) {
          gp_Pnt p;
          gp_Vec d;
          gc->D1(proj.LowerDistanceParameter(), p, d);
          const double m = d.Magnitude();
          if (m > 1e-12) {
            h.tx = d.X() / m;
            h.ty = d.Y() / m;
          }
        }
      } catch (const Standard_Failure&) {
      }
    }
    out.push_back(h);
  }
  return out;
}

std::string toDxf(const Sketch& s, bool construction) {
  const double mm = 10.0;   // internal cm
  std::ostringstream o;
  o.precision(10);
  auto pair = [&](int code, const std::string& v) { o << code << '\n' << v << '\n'; };
  auto num = [&](int code, double v) { o << code << '\n' << v << '\n'; };
  pair(0, "SECTION");
  pair(2, "HEADER");
  pair(9, "$ACADVER");
  pair(1, "AC1009");
  pair(9, "$INSUNITS");
  pair(70, "4");   // millimetres
  pair(0, "ENDSEC");
  pair(0, "SECTION");
  pair(2, "ENTITIES");
  const gp_Ax3 xy(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1), gp_Dir(1, 0, 0));
  auto P = [&](int i) { return s.points.at(i); };
  auto polyline = [&](const std::vector<std::pair<double, double>>& pts, const char* layer, bool closed) {
    if (pts.size() < 2) return;
    pair(0, "POLYLINE");
    pair(8, layer);
    pair(66, "1");
    pair(70, closed ? "1" : "0");
    for (const auto& [x, y] : pts) {
      pair(0, "VERTEX");
      pair(8, layer);
      num(10, x * mm);
      num(20, y * mm);
      num(30, 0);
    }
    pair(0, "SEQEND");
    pair(8, layer);
  };
  auto sampled = [&](const TopoDS_Shape& edge, std::vector<std::pair<double, double>>& pts) {
    BRepAdaptor_Curve c(TopoDS::Edge(edge));
    const double a = c.FirstParameter(), b = c.LastParameter();
    const int n = 96;
    for (int k = 0; k <= n; ++k) {
      const gp_Pnt q = c.Value(a + (b - a) * k / n);
      pts.emplace_back(q.X(), q.Y());
    }
  };
  for (int i = 0; i < static_cast<int>(s.entities.size()); ++i) {
    const Entity& e = s.entities[i];
    if (e.construction && !construction) continue;
    if (e.included || offPlane(s, i)) continue;   // 3D curves are not part of a flat drawing
    const char* layer = e.construction ? "CONSTRUCTION" : "0";
    switch (e.type) {
      case EntityType::Line:
        pair(0, "LINE");
        pair(8, layer);
        num(10, P(e.a).x * mm);
        num(20, P(e.a).y * mm);
        num(30, 0);
        num(11, P(e.b).x * mm);
        num(21, P(e.b).y * mm);
        num(31, 0);
        break;
      case EntityType::Circle:
        pair(0, "CIRCLE");
        pair(8, layer);
        num(10, P(e.center).x * mm);
        num(20, P(e.center).y * mm);
        num(30, 0);
        num(40, e.radius * mm);
        break;
      case EntityType::Arc: {
        const Point c = P(e.center);
        const double deg = 180.0 / 3.14159265358979323846;
        pair(0, "ARC");
        pair(8, layer);
        num(10, c.x * mm);
        num(20, c.y * mm);
        num(30, 0);
        num(40, e.radius * mm);
        num(50, std::atan2(P(e.a).y - c.y, P(e.a).x - c.x) * deg);   // anticlockwise from start to end
        num(51, std::atan2(P(e.b).y - c.y, P(e.b).x - c.x) * deg);
        break;
      }
      default: {
        const TopoDS_Shape edge = curve(s, xy, i);
        if (edge.IsNull()) break;
        std::vector<std::pair<double, double>> pts;
        sampled(edge, pts);
        const bool closed = pts.size() > 2 && std::hypot(pts.front().first - pts.back().first,
                                                         pts.front().second - pts.back().second) < 1e-9;
        if (closed) pts.pop_back();
        polyline(pts, layer, closed);
      }
    }
  }
  for (int i = 0; i < static_cast<int>(s.texts.size()); ++i) {
    const TopoDS_Shape t = textShape(s, xy, i);
    if (t.IsNull()) continue;
    for (TopExp_Explorer x(t, TopAbs_EDGE); x.More(); x.Next()) {
      std::vector<std::pair<double, double>> pts;
      sampled(x.Current(), pts);
      polyline(pts, "TEXT", false);
    }
  }
  pair(0, "ENDSEC");
  pair(0, "EOF");
  return o.str();
}

Sketch fromDxf(const std::string& text, double scale) {
  // Group code / value pairs.
  std::vector<std::pair<int, std::string>> g;
  {
    std::istringstream in(text);
    std::string code, value;
    auto trim = [](std::string& t) {
      while (!t.empty() && (t.back() == '\r' || t.back() == ' ' || t.back() == '\t')) t.pop_back();
      size_t a = 0;
      while (a < t.size() && (t[a] == ' ' || t[a] == '\t')) ++a;
      t.erase(0, a);
    };
    while (std::getline(in, code) && std::getline(in, value)) {
      trim(code);
      trim(value);
      try {
        g.emplace_back(std::stoi(code), value);
      } catch (...) {
        throw SketchError("not a DXF file (bad group code '" + code + "')");
      }
    }
  }
  auto real = [](const std::string& v) {
    try {
      return std::stod(v);
    } catch (...) {
      return 0.0;
    }
  };
  // Units: $INSUNITS 1 inch, 2 feet, 4 mm, 5 cm, 6 m; anything else mm.
  double unit = 0.1;   // cm per drawing unit
  for (size_t i = 0; i + 1 < g.size(); ++i)
    if (g[i].first == 9 && g[i].second == "$INSUNITS" && g[i + 1].first == 70) {
      const int u = static_cast<int>(real(g[i + 1].second));
      unit = u == 1 ? 2.54 : u == 2 ? 30.48 : u == 5 ? 1.0 : u == 6 ? 100.0 : 0.1;
    }
  const double k = unit * scale;
  Sketch s;
  std::map<std::pair<long long, long long>, int> byPlace;   // shared ends
  auto point = [&](double x, double y) {
    x *= k;
    y *= k;
    const auto key = std::make_pair(std::llround(x * 1e6), std::llround(y * 1e6));
    if (auto it = byPlace.find(key); it != byPlace.end()) return it->second;
    return byPlace[key] = s.addPoint(x, y);
  };
  const double pi = 3.14159265358979323846;
  auto arcThrough = [&](double cx, double cy, double r, double a0, double a1) {   // anticlockwise, radians
    if (r * k < 1e-9) return;
    const int c = s.addPoint(cx * k, cy * k);
    const int p0 = point(cx + r * std::cos(a0), cy + r * std::sin(a0));
    const int p1 = point(cx + r * std::cos(a1), cy + r * std::sin(a1));
    if (p0 == p1) {
      s.addCircleAt(c, r * k);
      return;
    }
    const int e = s.addArc(c, p0, p1);
    s.entities[e].radius = r * k;
  };
  // A polyline's segment, straight or (bulge = tan(angle / 4)) an arc.
  auto segment = [&](double x0, double y0, double x1, double y1, double bulge) {
    if (std::abs(bulge) < 1e-12) {
      const int a = point(x0, y0), b = point(x1, y1);
      if (a != b) s.addLine(a, b);
      return;
    }
    // Sagitta form: the centre lies left of p0 -> p1 (bulge > 0: anticlockwise)
    // at (chord / 2) (1 - b^2) / (2 b); the radius is (chord / 2) (1 + b^2) / (2 |b|).
    const double chord = std::hypot(x1 - x0, y1 - y0);
    if (chord < 1e-12) return;
    const double nx = -(y1 - y0) / chord, ny = (x1 - x0) / chord;
    const double d = chord / 2 * (1 - bulge * bulge) / (2 * bulge);
    const double r = chord / 2 * (1 + bulge * bulge) / (2 * std::abs(bulge));
    const double cx = (x0 + x1) / 2 + nx * d, cy = (y0 + y1) / 2 + ny * d;
    double a0 = std::atan2(y0 - cy, x0 - cx), a1 = std::atan2(y1 - cy, x1 - cx);
    if (bulge < 0) std::swap(a0, a1);   // clockwise: the same arc from the other end
    arcThrough(cx, cy, r, a0, a1);
  };

  bool inEntities = false;
  for (size_t i = 0; i < g.size(); ++i) {
    if (g[i].first == 2 && g[i].second == "ENTITIES") inEntities = true;
    if (g[i].first == 0 && g[i].second == "ENDSEC") inEntities = false;
    if (!inEntities || g[i].first != 0) continue;
    const std::string type = g[i].second;
    // This entity's pairs, up to the next 0 code.
    size_t j = i + 1;
    while (j < g.size() && g[j].first != 0) ++j;
    auto get = [&](int code, double def = 0) {
      for (size_t q = i + 1; q < j; ++q)
        if (g[q].first == code) return real(g[q].second);
      return def;
    };
    auto all = [&](int code) {
      std::vector<double> v;
      for (size_t q = i + 1; q < j; ++q)
        if (g[q].first == code) v.push_back(real(g[q].second));
      return v;
    };
    if (type == "LINE") {
      const int a = point(get(10), get(20)), b = point(get(11), get(21));
      if (a != b) s.addLine(a, b);
    } else if (type == "CIRCLE") {
      if (get(40) * k > 1e-9) s.addCircle(get(10) * k, get(20) * k, get(40) * k);
    } else if (type == "ARC") {
      arcThrough(get(10), get(20), get(40), get(50) * pi / 180, get(51) * pi / 180);
    } else if (type == "LWPOLYLINE") {
      // Vertices in order: 10/20, with an optional 42 bulge after each.
      std::vector<std::array<double, 3>> v;
      for (size_t q = i + 1; q < j; ++q) {
        if (g[q].first == 10) v.push_back({real(g[q].second), 0, 0});
        else if (g[q].first == 20 && !v.empty()) v.back()[1] = real(g[q].second);
        else if (g[q].first == 42 && !v.empty()) v.back()[2] = real(g[q].second);
      }
      const bool closed = static_cast<int>(get(70)) & 1;
      for (size_t q = 0; q + 1 < v.size(); ++q) segment(v[q][0], v[q][1], v[q + 1][0], v[q + 1][1], v[q][2]);
      if (closed && v.size() > 2) segment(v.back()[0], v.back()[1], v[0][0], v[0][1], v.back()[2]);
    } else if (type == "POLYLINE") {
      const bool closed = static_cast<int>(get(70)) & 1;
      std::vector<std::array<double, 3>> v;
      size_t q = j;
      while (q < g.size() && !(g[q].first == 0 && g[q].second == "SEQEND")) {
        if (g[q].first == 0 && g[q].second == "VERTEX") v.push_back({0, 0, 0});
        else if (!v.empty() && g[q].first == 10) v.back()[0] = real(g[q].second);
        else if (!v.empty() && g[q].first == 20) v.back()[1] = real(g[q].second);
        else if (!v.empty() && g[q].first == 42) v.back()[2] = real(g[q].second);
        ++q;
      }
      for (size_t a = 0; a + 1 < v.size(); ++a) segment(v[a][0], v[a][1], v[a + 1][0], v[a + 1][1], v[a][2]);
      if (closed && v.size() > 2) segment(v.back()[0], v.back()[1], v[0][0], v[0][1], v.back()[2]);
      i = q;
      continue;
    } else if (type == "SPLINE") {
      const auto fx = all(11), fy = all(21), cxs = all(10), cys = all(20);
      const bool fit = fx.size() >= 2 && fx.size() == fy.size();
      const auto& xs = fit ? fx : cxs;
      const auto& ys = fit ? fy : cys;
      if (xs.size() < 2 || xs.size() != ys.size()) continue;
      std::vector<int> pts;
      for (size_t q = 0; q < xs.size(); ++q) {
        const int p = (q == 0 || q + 1 == xs.size()) ? point(xs[q], ys[q]) : s.addPoint(xs[q] * k, ys[q] * k);
        if (pts.empty() || pts.back() != p) pts.push_back(p);
      }
      if (pts.size() >= 2) s.addSpline(pts, false, fit ? SplineKind::Fit : SplineKind::Control);
    } else if (type == "ELLIPSE") {
      const double cx = get(10), cy = get(20), mx = get(11), my = get(21), ratio = get(40, 1);
      const double t0 = get(41, 0), t1 = get(42, 2 * pi);
      const double A = std::hypot(mx, my);
      if (A * k < 1e-9) continue;
      const int c = s.addPoint(cx * k, cy * k), ax = s.addPoint((cx + mx) * k, (cy + my) * k);
      const bool full = std::abs(std::abs(t1 - t0) - 2 * pi) < 1e-9;
      if (full) {
        s.addEllipse(c, ax, A * ratio * k);
      } else {
        const double ux = mx / A, uy = my / A, B = A * ratio;
        auto at = [&](double t) {
          return point(cx + A * std::cos(t) * ux - B * std::sin(t) * uy, cy + A * std::cos(t) * uy + B * std::sin(t) * ux);
        };
        s.addEllipticalArc(c, ax, B * k, at(t0), at(t1));
      }
    }
  }
  if (s.entities.empty()) throw SketchError("nothing in that DXF file could be read (lines, arcs, circles, polylines, splines, ellipses)");
  return s;
}

} // namespace tsr::sketch
