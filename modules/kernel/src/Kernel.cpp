#include "tsr/kernel/Kernel.h"

#include <BRepBndLib.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCone.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepPrimAPI_MakeSphere.hxx>
#include <BRepPrimAPI_MakeTorus.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <LocOpe_DPrism.hxx>
#include <BRepOffsetAPI_MakePipe.hxx>
#include <BRepOffsetAPI_MakePipeShell.hxx>
#include <TopoDS_Vertex.hxx>
#include <BRepOffsetAPI_MakeOffset.hxx>
#include <BRepOffsetAPI_ThruSections.hxx>
#include <BRepTools.hxx>
#include <ShapeAnalysis_FreeBounds.hxx>
#include <TopTools_HSequenceOfShape.hxx>
#include <TopoDS_Wire.hxx>
#include <BRepPrimAPI_MakeRevol.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepFilletAPI_MakeChamfer.hxx>
#include <BRepFilletAPI_MakeFillet.hxx>
#include <TopoDS.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepLProp_SLProps.hxx>
#include <BRep_Tool.hxx>
#include <Geom_Surface.hxx>
#include <ShapeAnalysis_Surface.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <BRepAdaptor_Curve2d.hxx>
#include <Contap_Contour.hxx>
#include <Contap_Line.hxx>
#include <BRepTopAdaptor_TopolTool.hxx>
#include <BRepAlgo_NormalProjection.hxx>
#include <BRepFeat_SplitShape.hxx>
#include <Geom2dAPI_PointsToBSpline.hxx>
#include <BRepLib.hxx>
#include <TColgp_Array1OfPnt2d.hxx>

#include <gp_Pnt2d.hxx>

#include <cstdio>
#include <cmath>

#include <BRepAlgoAPI_Splitter.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeSolid.hxx>
#include <BRepClass_FaceClassifier.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRepOffsetAPI_MakeOffsetShape.hxx>
#include <BRepOffsetAPI_DraftAngle.hxx>
#include <BRepOffset_MakeOffset.hxx>
#include <BRep_Builder.hxx>
#include <ElSLib.hxx>
#include <BRepLib_FindSurface.hxx>
#include <TopoDS_Compound.hxx>
#include <TopTools_ListOfShape.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <BRepAlgoAPI_Splitter.hxx>
#include <BRepAlgoAPI_Defeaturing.hxx>
#include <BRepAlgoAPI_Section.hxx>
#include <BRepFeat_SplitShape.hxx>
#include <BRepTools.hxx>
#include <gp_Cylinder.hxx>
#include <BRepOffsetAPI_MakeThickSolid.hxx>
#include <Poly_Triangulation.hxx>
#include <TopoDS_Shell.hxx>
#include <gp_Pln.hxx>
#include <gp_Trsf.hxx>
#include <BRepBuilderAPI_GTransform.hxx>
#include <BRepBuilderAPI_NurbsConvert.hxx>
#include <gp_GTrsf.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <ShapeUpgrade_UnifySameDomain.hxx>
#include <TopExp_Explorer.hxx>
#include <gp_Ax2.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopExp.hxx>
#include <optional>
#include <GeomAPI_ProjectPointOnSurf.hxx>
#include <ShapeFix_Solid.hxx>
#include <TColStd_Array1OfReal.hxx>
#include <TColgp_Array1OfPnt.hxx>
#include <TColStd_Array2OfReal.hxx>
#include <TColgp_Array2OfPnt.hxx>
#include <Geom_BSplineSurface.hxx>
#include <BRepBuilderAPI_MakeShell.hxx>
#include <TColStd_Array1OfInteger.hxx>
#include <TColStd_Array1OfReal.hxx>
#include <Geom_BezierCurve.hxx>
#include <Geom_BezierSurface.hxx>
#include <BRepBuilderAPI_Sewing.hxx>
#include <BRepTools_WireExplorer.hxx>
#include <GeomAPI_ProjectPointOnCurve.hxx>
#include <TopLoc_Location.hxx>
#include <functional>
#include <BRepAdaptor_CompCurve.hxx>
#include <GCPnts_UniformAbscissa.hxx>
#include <GCPnts_AbscissaPoint.hxx>
#include <GeomAPI_Interpolate.hxx>
#include <TColgp_HArray1OfPnt.hxx>
#include <BRepPrimAPI_MakeHalfSpace.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <TopoDS_Solid.hxx>
#include <gp_Pln.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepLib.hxx>
#include <Geom2d_Line.hxx>
#include <Geom_ConicalSurface.hxx>
#include <Geom_CylindricalSurface.hxx>
#include <gp_Ax3.hxx>
#include <gp_Circ.hxx>
#include <gp_Vec2d.hxx>
#include <sstream>

#include <memory>
#include <Geom2dConvert.hxx>
#include <Geom2d_BSplineCurve.hxx>
#include <Geom2d_TrimmedCurve.hxx>
#include <Geom_Plane.hxx>
#include <ShapeFix_Face.hxx>
#include <ShapeFix_Wire.hxx>
#include <BOPAlgo_MakerVolume.hxx>
#include <GeomLib.hxx>
#include <Precision.hxx>
#include <Geom_BoundedSurface.hxx>
#include <Geom_RectangularTrimmedSurface.hxx>
#include <array>
#include <map>
#include <set>

namespace tsr::kernel {

namespace {
gp_Pnt pnt(Vec3 v) { return gp_Pnt(v.x, v.y, v.z); }

gp_Ax2 frame(Vec3 origin, Axis axis) {
  switch (axis) {
    case Axis::X: return gp_Ax2(pnt(origin), gp::DX(), gp::DY());
    case Axis::Y: return gp_Ax2(pnt(origin), gp::DY(), gp::DZ());
    case Axis::Z: break;
  }
  return gp_Ax2(pnt(origin), gp::DZ(), gp::DX());
}

template <class F>
TopoDS_Shape guarded(const char* what, F&& build) {
  try {
    TopoDS_Shape s = build();
    if (s.IsNull()) throw KernelError(std::string(what) + " failed");
    return s;
  } catch (const Standard_Failure& f) {
    throw KernelError(std::string(what) + ": " + f.GetMessageString());
  }
}

void requirePositive(double v, const char* what) {
  if (!(v > 0)) throw KernelError(std::string(what) + " must be positive");
}
} // namespace

TopoDS_Shape makeBox(double dx, double dy, double dz, Vec3 corner) {
  if (!(dx > 0 && dy > 0 && dz > 0)) throw KernelError("box dimensions must be positive");
  return guarded("Box", [&] { return BRepPrimAPI_MakeBox(pnt(corner), dx, dy, dz).Shape(); });
}

TopoDS_Shape makeCylinder(double radius, double height, Vec3 base, Axis axis) {
  requirePositive(radius, "cylinder radius");
  requirePositive(height, "cylinder height");
  return guarded("Cylinder", [&] { return BRepPrimAPI_MakeCylinder(frame(base, axis), radius, height).Shape(); });
}

TopoDS_Shape makeSphere(double radius, Vec3 center) {
  requirePositive(radius, "sphere radius");
  return guarded("Sphere", [&] { return BRepPrimAPI_MakeSphere(pnt(center), radius).Shape(); });
}

TopoDS_Shape makeTorus(double major, double minor, Vec3 center, Axis axis) {
  requirePositive(major, "torus radius");
  requirePositive(minor, "torus section radius");
  if (minor >= major) throw KernelError("torus section radius must be smaller than the torus radius");
  return guarded("Torus", [&] { return BRepPrimAPI_MakeTorus(frame(center, axis), major, minor).Shape(); });
}

TopoDS_Shape makeCone(double r1, double r2, double height, Vec3 base, Axis axis) {
  requirePositive(height, "cone height");
  if (r1 < 0 || r2 < 0 || (r1 == 0 && r2 == 0)) throw KernelError("cone radii must be >= 0 and not both 0");
  if (r1 == r2) throw KernelError("cone radii must differ (use a cylinder)");
  return guarded("Cone", [&] { return BRepPrimAPI_MakeCone(frame(base, axis), r1, r2, height).Shape(); });
}

TopoDS_Shape extrude(const std::vector<TopoDS_Shape>& faces, Vec3 dir, double distance, bool symmetric) {
  if (faces.empty()) throw KernelError("nothing to extrude: no profile selected");
  if (!(std::abs(distance) > 1e-9)) throw KernelError("extrude distance must not be zero");
  const gp_Vec d = gp_Vec(dir.x, dir.y, dir.z).Normalized() * distance;
  TopoDS_Shape result;
  for (const TopoDS_Shape& f : faces) {
    TopoDS_Shape prism = guarded("Extrude", [&]() -> TopoDS_Shape {
      TopoDS_Shape base = f;
      gp_Vec v = d;
      if (symmetric) {
        gp_Trsf t;
        t.SetTranslation(-d);
        base = BRepBuilderAPI_Transform(f, t, true).Shape();
        v = d * 2;
      }
      BRepPrimAPI_MakePrism mk(base, v);
      return mk.IsDone() ? mk.Shape() : TopoDS_Shape();
    });
    result = result.IsNull() ? prism : boolean(BooleanOp::Join, result, prism);
  }
  return result;
}

TopoDS_Shape revolve(const std::vector<TopoDS_Shape>& faces, Vec3 origin, Vec3 dir, double angle, bool symmetric) {
  if (faces.empty()) throw KernelError("nothing to revolve: no profile selected");
  if (!(std::abs(angle) > 1e-9)) throw KernelError("revolve angle must not be zero");
  const gp_Ax1 axis(pnt(origin), gp_Dir(dir.x, dir.y, dir.z));
  TopoDS_Shape result;
  for (const TopoDS_Shape& f : faces) {
    TopoDS_Shape solid;
    try {
      solid = guarded("Revolve", [&]() -> TopoDS_Shape {
      TopoDS_Shape base = f;
      if (symmetric) {
        gp_Trsf t;
        t.SetRotation(axis, -angle / 2);
        base = BRepBuilderAPI_Transform(f, t, true).Shape();
      }
      BRepPrimAPI_MakeRevol mk(base, axis, angle, true);
      return mk.IsDone() ? mk.Shape() : TopoDS_Shape();
      });
    } catch (const KernelError&) {
      solid.Nullify();
    }
    if (solid.IsNull() || !isValid(solid))
      throw KernelError("Revolve: the profile crosses the axis (a profile may touch the axis but not cross it)");
    result = result.IsNull() ? solid : boolean(BooleanOp::Join, result, solid);
  }
  return result;
}

std::vector<TopoDS_Shape> edgesNear(const TopoDS_Shape& shape, const std::vector<Vec3>& points, double tolerance) {
  TopTools_IndexedMapOfShape edges;
  TopExp::MapShapes(shape, TopAbs_EDGE, edges);
  std::vector<TopoDS_Shape> out;
  for (const Vec3& p : points) {
    const TopoDS_Shape v = BRepBuilderAPI_MakeVertex(pnt(p)).Shape();
    int best = 0;
    double bestD = tolerance;
    for (int i = 1; i <= edges.Extent(); ++i) {
      BRepExtrema_DistShapeShape d(v, edges(i));
      if (d.IsDone() && d.Value() < bestD) {
        bestD = d.Value();
        best = i;
      }
    }
    if (best == 0) throw KernelError("a selected edge no longer exists (the body changed too much)");
    bool dup = false;
    for (const auto& e : out) dup = dup || e.IsSame(edges(best));
    if (!dup) out.push_back(edges(best));
  }
  return out;
}

std::string vertexReference(const TopoDS_Shape& vertex) {
  if (vertex.IsNull() || vertex.ShapeType() != TopAbs_VERTEX) throw KernelError("not a vertex");
  const gp_Pnt p = BRep_Tool::Pnt(TopoDS::Vertex(vertex));
  std::ostringstream os;
  os.precision(12);
  os << p.X() << ',' << p.Y() << ',' << p.Z();
  return os.str();
}

std::vector<TopoDS_Shape> resolveVertices(const TopoDS_Shape& body, const std::string& refs) {
  TopTools_IndexedMapOfShape vertices;
  TopExp::MapShapes(body, TopAbs_VERTEX, vertices);
  Bnd_Box box;
  BRepBndLib::Add(body, box);
  double tol = 0.05;
  if (!box.IsVoid()) {
    double x0, y0, z0, x1, y1, z1;
    box.Get(x0, y0, z0, x1, y1, z1);
    tol = std::max(tol, 0.2 * std::hypot(x1 - x0, y1 - y0, z1 - z0));
  }
  std::vector<TopoDS_Shape> out;
  std::stringstream all(refs);
  std::string item;
  while (std::getline(all, item, ';')) {
    if (item.empty()) continue;
    std::vector<double> v;
    std::stringstream ss(item);
    std::string tok;
    while (std::getline(ss, tok, ',')) {
      try {
        v.push_back(std::stod(tok));
      } catch (...) {
        throw KernelError("bad vertex reference '" + item + "'");
      }
    }
    if (v.size() != 3) throw KernelError("bad vertex reference '" + item + "'");
    const gp_Pnt want(v[0], v[1], v[2]);
    int best = 0;
    double bestD = tol;
    for (int i = 1; i <= vertices.Extent(); ++i) {
      const double d = BRep_Tool::Pnt(TopoDS::Vertex(vertices(i))).Distance(want);
      if (d < bestD) {
        bestD = d;
        best = i;
      }
    }
    if (best == 0) throw KernelError("a selected vertex no longer exists (the body changed too much)");
    out.push_back(vertices(best));
  }
  if (out.empty()) throw KernelError("select at least one vertex");
  return out;
}

Vec3 edgeMidpoint(const TopoDS_Shape& edge) {
  BRepAdaptor_Curve c(TopoDS::Edge(edge));
  const gp_Pnt p = c.Value((c.FirstParameter() + c.LastParameter()) / 2);
  return {p.X(), p.Y(), p.Z()};
}


// ---------------------------------------------------------------------------
// Edge references

namespace {
struct EdgeSig {
  Vec3 point;
  std::string name;   // its lasting name, if it had one
  bool full = false;
  int type = 0;
  Vec3 rel, tangent;
  std::vector<Vec3> normals;
};

gp_Vec vec(Vec3 v) { return gp_Vec(v.x, v.y, v.z); }

struct BodyFrame {
  double x0, y0, z0, dx, dy, dz, diag;
  explicit BodyFrame(const TopoDS_Shape& s) {
    const BoundingBox b = boundingBox(s);
    x0 = b.min.x, y0 = b.min.y, z0 = b.min.z;
    dx = b.max.x - b.min.x, dy = b.max.y - b.min.y, dz = b.max.z - b.min.z;
    diag = std::max(std::sqrt(dx * dx + dy * dy + dz * dz), 1e-6);
  }
  Vec3 rel(const gp_Pnt& p) const {
    auto r = [](double v, double o, double d) { return d > 1e-9 ? (v - o) / d : 0.5; };
    return {r(p.X(), x0, dx), r(p.Y(), y0, dy), r(p.Z(), z0, dz)};
  }
};

EdgeSig signature(const TopoDS_Shape& body, const TopoDS_Edge& edge, const TopTools_IndexedDataMapOfShapeListOfShape& faces,
                  const BodyFrame& frame) {
  EdgeSig s;
  s.full = true;
  BRepAdaptor_Curve c(edge);
  const double mid = (c.FirstParameter() + c.LastParameter()) / 2;
  gp_Pnt p;
  gp_Vec t;
  c.D1(mid, p, t);
  s.point = {p.X(), p.Y(), p.Z()};
  s.type = static_cast<int>(c.GetType());
  s.rel = frame.rel(p);
  if (t.Magnitude() > 1e-12) t.Normalize();
  s.tangent = {t.X(), t.Y(), t.Z()};
  if (const TopTools_ListOfShape* adj = faces.Seek(edge)) {
    for (const TopoDS_Shape& fs : *adj) {
      const TopoDS_Face& f = TopoDS::Face(fs);
      const Handle(Geom_Surface) surf = BRep_Tool::Surface(f);
      if (surf.IsNull()) continue;
      ShapeAnalysis_Surface sas(surf);
      const gp_Pnt2d uv = sas.ValueOfUV(p, 1e-7);
      BRepAdaptor_Surface bs(f, false);
      BRepLProp_SLProps props(bs, uv.X(), uv.Y(), 1, 1e-7);
      if (!props.IsNormalDefined()) continue;
      gp_Dir n = props.Normal();
      if (f.Orientation() == TopAbs_REVERSED) n.Reverse();
      bool dup = false;
      for (const auto& m : s.normals) dup = dup || std::abs(m.x - n.X()) + std::abs(m.y - n.Y()) + std::abs(m.z - n.Z()) < 1e-9;
      if (!dup && s.normals.size() < 2) s.normals.push_back({n.X(), n.Y(), n.Z()});
    }
  }
  (void)body;
  return s;
}

std::string fmt(double v) {
  char buf[32];
  std::snprintf(buf, sizeof buf, "%.9g", std::abs(v) < 1e-12 ? 0.0 : v);
  return buf;
}
std::string fmt(Vec3 v) { return fmt(v.x) + "," + fmt(v.y) + "," + fmt(v.z); }

std::string encode(const EdgeSig& s) {
  std::string out = fmt(s.point);
  if (s.full) {
    out += "@" + std::to_string(s.type) + ":" + fmt(s.rel) + ":" + fmt(s.tangent);
    for (const auto& n : s.normals) out += ":" + fmt(n);
  }
  if (!s.name.empty()) out += "~" + s.name;
  return out;
}

Vec3 parseVec(const std::string& text) {
  double v[3] = {0, 0, 0};
  size_t pos = 0;
  for (int k = 0; k < 3; ++k) {
    const size_t end = k < 2 ? text.find(',', pos) : text.size();
    if (end == std::string::npos) throw KernelError("bad edge reference '" + text + "'");
    try {
      v[k] = std::stod(text.substr(pos, end - pos));
    } catch (const std::exception&) {
      throw KernelError("bad edge reference '" + text + "'");
    }
    pos = end + 1;
  }
  return {v[0], v[1], v[2]};
}

std::vector<EdgeSig> decode(const std::string& refs) {
  std::vector<EdgeSig> out;
  size_t start = 0;
  while (start < refs.size()) {
    size_t end = refs.find(';', start);
    if (end == std::string::npos) end = refs.size();
    const std::string itemIn = refs.substr(start, end - start);
    start = end + 1;
    if (itemIn.empty()) continue;
    EdgeSig s;
    std::string item = itemIn;
    if (const size_t tilde = item.find('~'); tilde != std::string::npos) {
      s.name = item.substr(tilde + 1);
      item.resize(tilde);
    }
    const size_t at = item.find('@');
    s.point = parseVec(item.substr(0, at));
    if (at != std::string::npos) {
      std::vector<std::string> parts;
      size_t p = at + 1;
      while (p <= item.size()) {
        size_t q = item.find(':', p);
        if (q == std::string::npos) q = item.size();
        parts.push_back(item.substr(p, q - p));
        p = q + 1;
      }
      if (parts.size() < 3) throw KernelError("bad edge reference '" + item + "'");
      s.full = true;
      s.type = std::stoi(parts[0]);
      s.rel = parseVec(parts[1]);
      s.tangent = parseVec(parts[2]);
      for (size_t i = 3; i < parts.size(); ++i) s.normals.push_back(parseVec(parts[i]));
    }
    out.push_back(s);
  }
  return out;
}

double dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

// Lower is better.
double score(const EdgeSig& want, const EdgeSig& have, double diag) {
  const double absDist = (vec(want.point) - vec(have.point)).Magnitude() / diag;
  if (!want.full) return absDist;
  double s = 0;
  if (want.type != have.type) s += 10;
  s += 5 * (1 - std::abs(dot(want.tangent, have.tangent)));
  if (!want.normals.empty()) {
    double best = 1e9;
    // Match face normals as an unordered set.
    auto cost = [&](const std::vector<Vec3>& a, const std::vector<Vec3>& b) {
      double c = 0;
      for (size_t i = 0; i < a.size(); ++i) c += i < b.size() ? 1 - dot(a[i], b[i]) : 2;
      return c;
    };
    best = cost(want.normals, have.normals);
    if (have.normals.size() == 2) best = std::min(best, cost(want.normals, {have.normals[1], have.normals[0]}));
    s += 3 * best;
  }
  s += 4 * (vec(want.rel) - vec(have.rel)).Magnitude();
  s += absDist;
  return s;
}
} // namespace

namespace {
const ElementNamer* g_namer = nullptr;
}  // namespace
int partialEdgeMatch(const std::string& want, const std::vector<std::string>& names);
namespace {

// Names of all the edges of `body` (index order of `edges`): the two faces'
// names, sorted, joined by '&'; edges between the same two faces numbered
// by position ("#2").
std::vector<std::string> edgeNames(const TopTools_IndexedMapOfShape& edges,
                                   const TopTools_IndexedDataMapOfShapeListOfShape& faces) {
  std::vector<std::string> out(static_cast<size_t>(edges.Extent()));
  if (!g_namer) return out;
  std::map<std::string, std::vector<std::pair<std::array<double, 3>, int>>> byPair;
  for (int i = 1; i <= edges.Extent(); ++i) {
    const TopoDS_Edge& e = TopoDS::Edge(edges(i));
    if (BRep_Tool::Degenerated(e)) continue;
    std::vector<std::string> fn;
    if (const int fi = faces.FindIndex(e); fi > 0)
      for (const auto& f : faces(fi)) {
        const std::string n = g_namer->faceName(f);
        if (n.empty()) {
          fn.clear();
          break;
        }
        if (std::find(fn.begin(), fn.end(), n) == fn.end() || fn.size() == 1) fn.push_back(n);
      }
    if (fn.empty()) continue;
    if (fn.size() == 1) fn.push_back(fn.front());   // a seam: the face against itself
    std::sort(fn.begin(), fn.end());
    std::string key = fn[0];
    for (size_t k = 1; k < fn.size(); ++k) key += "&" + fn[k];
    const gp_Pnt m = BRep_Tool::Pnt(TopExp::FirstVertex(e)).XYZ().Added(BRep_Tool::Pnt(TopExp::LastVertex(e)).XYZ()) / 2;
    auto r = [](double v) { return std::round(v * 1e5) / 1e5; };
    byPair[key].push_back({{r(m.X()), r(m.Y()), r(m.Z())}, i});
  }
  for (auto& [key, list] : byPair) {
    std::sort(list.begin(), list.end());
    for (size_t k = 0; k < list.size(); ++k)
      out[static_cast<size_t>(list[k].second - 1)] = k == 0 ? key : key + "#" + std::to_string(k + 1);
  }
  return out;
}
}  // namespace

namespace {
// "f2:p+x/2'" -> "p+x": the kind and direction a face name records.
// Drops a trailing ".2" count (after a letter or ')', never inside numbers).
std::string dropCount(std::string n) {
  const size_t dot = n.rfind('.');
  if (dot != std::string::npos && dot + 1 < n.size() && dot > 0 && !std::isdigit(static_cast<unsigned char>(n[dot - 1])) &&
      n.find_first_not_of("0123456789", dot + 1) == std::string::npos)
    n.resize(dot);
  return n;
}
std::string kindOf(const std::string& faceName) {
  const size_t colon = faceName.find(':');
  std::string k = colon == std::string::npos ? faceName : faceName.substr(colon + 1);
  std::erase(k, '\'');
  if (const size_t slash = k.find('/'); slash != std::string::npos) k.resize(slash);   // a piece of a split face
  return dropCount(k);
}
std::pair<std::string, std::string> facesOf(const std::string& edgeName) {
  const size_t amp = edgeName.find('&');
  if (amp == std::string::npos) return {};
  // "#2" numbering of edges between the same two faces ends the second name.
  std::string b = edgeName.substr(amp + 1);
  if (const size_t hash = b.find('#'); hash != std::string::npos) b.resize(hash);
  return {edgeName.substr(0, amp), b};
}
}  // namespace

int partialEdgeMatch(const std::string& want, const std::vector<std::string>& names) {
  const auto [a, b] = facesOf(want);
  if (a.empty() || b.empty()) return -1;
  // Only when exactly one of its two faces is gone (merged into another):
  // with both still there, the edge itself is gone (rounded off, say).
  std::set<std::string> present;
  for (const auto& n : names) {
    const auto [x, y] = facesOf(n);
    if (!x.empty()) present.insert(x), present.insert(y);
  }
  const bool hasA = present.count(a) > 0, hasB = present.count(b) > 0;
  if (hasA == hasB) return -1;
  const std::string& kept = hasA ? a : b;
  const std::string& lost = hasA ? b : a;
  int found = -1;
  for (size_t i = 0; i < names.size(); ++i) {
    const auto [x, y] = facesOf(names[i]);
    if (x.empty()) continue;
    const bool hit = (x == kept && kindOf(y) == kindOf(lost)) || (y == kept && kindOf(x) == kindOf(lost));
    if (!hit) continue;
    if (found >= 0) return -1;   // more than one: no guess
    found = static_cast<int>(i);
  }
  return found;
}

void setElementNamer(const ElementNamer* namer) { g_namer = namer; }
const ElementNamer* elementNamer() { return g_namer; }

std::string faceName(const TopoDS_Shape& face) { return g_namer ? g_namer->faceName(face) : std::string(); }

std::string edgeName(const TopoDS_Shape& body, const TopoDS_Shape& edge) {
  if (!g_namer) return {};
  TopTools_IndexedMapOfShape edges;
  TopExp::MapShapes(body, TopAbs_EDGE, edges);
  TopTools_IndexedDataMapOfShapeListOfShape faces;
  TopExp::MapShapesAndAncestors(body, TopAbs_EDGE, TopAbs_FACE, faces);
  const int i = edges.FindIndex(edge);
  if (i <= 0) return {};
  return edgeNames(edges, faces)[static_cast<size_t>(i - 1)];
}

std::string edgeReference(const TopoDS_Shape& body, const TopoDS_Shape& edge) {
  TopTools_IndexedDataMapOfShapeListOfShape faces;
  TopExp::MapShapesAndAncestors(body, TopAbs_EDGE, TopAbs_FACE, faces);
  EdgeSig s = signature(body, TopoDS::Edge(edge), faces, BodyFrame(body));
  s.name = edgeName(body, edge);
  return encode(s);
}

std::string completeEdgeReferences(const TopoDS_Shape& body, const std::string& refs) {
  const auto sigs = decode(refs);
  std::string out;
  const BodyFrame frame(body);
  for (const auto& s : sigs) {
    std::string item = encode(s);
    if (!s.full || s.name.empty()) {
      // The same rule as resolving a plain point (one rule everywhere: a
      // point on a vertex prefers the edge it lies inside of, not a seam).
      const auto e = resolveEdges(body, encode(s));
      EdgeSig full = s;
      if (!s.full) {
        TopTools_IndexedDataMapOfShapeListOfShape faces;
        TopExp::MapShapesAndAncestors(body, TopAbs_EDGE, TopAbs_FACE, faces);
        full = signature(body, TopoDS::Edge(e.front()), faces, frame);
        full.point = s.point;   // keep the picked point (the signature midpoint may differ)
      }
      if (full.name.empty()) full.name = edgeName(body, e.front());
      item = encode(full);
    }
    out += (out.empty() ? "" : ";") + item;
  }
  return out;
}

std::vector<TopoDS_Shape> resolveEdges(const TopoDS_Shape& body, const std::string& refs) {
  const auto wants = decode(refs);
  if (wants.empty()) throw KernelError("select at least one edge");
  TopTools_IndexedMapOfShape edges;
  TopExp::MapShapes(body, TopAbs_EDGE, edges);
  TopTools_IndexedDataMapOfShapeListOfShape faces;
  TopExp::MapShapesAndAncestors(body, TopAbs_EDGE, TopAbs_FACE, faces);
  const BodyFrame frame(body);
  bool anyName = false;
  for (const auto& w : wants) anyName = anyName || !w.name.empty();
  const std::vector<std::string> names = anyName ? edgeNames(edges, faces) : std::vector<std::string>();
  std::vector<EdgeSig> have;
  for (int i = 1; i <= edges.Extent(); ++i) {
    const TopoDS_Edge& e = TopoDS::Edge(edges(i));
    if (BRep_Tool::Degenerated(e)) {
      have.push_back({});
      have.back().point = {1e30, 1e30, 1e30};
      continue;
    }
    have.push_back(signature(body, e, faces, frame));
  }
  std::vector<TopoDS_Shape> out;
  for (const auto& w : wants) {
    // By its lasting name first: the one edge that has it.
    if (!w.name.empty() && g_namer) {
      int found = -1, count = 0;
      for (size_t i = 0; i < names.size(); ++i)
        if (names[i] == w.name) found = static_cast<int>(i), ++count;
      g_namer->fellBack(count == 1 ? std::string() : w.name);
      // One of its two faces gone (merged into a neighbour, say): the edge
      // still on the other one whose other face is of the same kind.
      if (count != 1) {
        found = partialEdgeMatch(w.name, names);
        count = found >= 0 ? 1 : 0;
      }
      if (count == 1) {
        bool dup = false;
        for (const auto& e : out) dup = dup || e.IsSame(edges(found + 1));
        if (!dup) out.push_back(edges(found + 1));
        continue;
      }
    }
    int best = -1;
    double bestScore = 1e300;
    for (int i = 0; i < static_cast<int>(have.size()); ++i) {
      double sc;
      if (!w.full) {
        // Plain point: true distance to the edge.
        const TopoDS_Shape v = BRepBuilderAPI_MakeVertex(pnt(w.point)).Shape();
        BRepExtrema_DistShapeShape d(v, edges(i + 1));
        sc = d.IsDone() ? d.Value() / frame.diag : 1e300;
        // A point at an edge's end vertex also touches the edges meeting
        // there (on a cylinder: the seam). Prefer an edge the point lies
        // inside of, then a non-seam edge.
        if (d.IsDone() && d.NbSolution() > 0 && d.SupportTypeShape2(1) == BRepExtrema_IsVertex) sc += 1e-7;
        if (const int fi = faces.FindIndex(edges(i + 1)); fi > 0)
          for (const auto& f : faces(fi))
            if (BRep_Tool::IsClosed(TopoDS::Edge(edges(i + 1)), TopoDS::Face(f))) {
              sc += 1e-7;
              break;
            }
      } else {
        sc = score(w, have[i], frame.diag);
      }
      if (sc < bestScore) {
        bestScore = sc;
        best = i;
      }
    }
    const double limit = w.full ? 3.0 : 0.2;
    if (best < 0 || bestScore > limit) throw KernelError("a selected edge no longer exists (the body changed too much)");
    bool dup = false;
    for (const auto& e : out) dup = dup || e.IsSame(edges(best + 1));
    if (!dup) out.push_back(edges(best + 1));
  }
  return out;
}

// ---------------------------------------------------------------------------
// Face references

namespace {
struct FaceSig {
  Vec3 point;
  std::string name;
  bool full = false;
  int type = 0;
  Vec3 rel, normal;
  double area = 0;
};

// A point inside the face: the UV centre if it lies on the face, else the
// centroid of its largest mesh triangle.
gp_Pnt pointOnFace(const TopoDS_Face& f) {
  BRepAdaptor_Surface s(f);
  const double u = (s.FirstUParameter() + s.LastUParameter()) / 2;
  const double v = (s.FirstVParameter() + s.LastVParameter()) / 2;
  BRepClass_FaceClassifier cls(f, gp_Pnt2d(u, v), 1e-7);
  if (cls.State() == TopAbs_IN) return s.Value(u, v);
  BRepMesh_IncrementalMesh mesh(f, 0.05, false, 0.5, false);
  TopLoc_Location loc;
  const Handle(Poly_Triangulation) tri = BRep_Tool::Triangulation(f, loc);
  if (tri.IsNull() || tri->NbTriangles() == 0) return s.Value(u, v);
  double best = -1;
  gp_Pnt bestP = s.Value(u, v);
  for (int i = 1; i <= tri->NbTriangles(); ++i) {
    int n1, n2, n3;
    tri->Triangle(i).Get(n1, n2, n3);
    const gp_Pnt a = tri->Node(n1).Transformed(loc), b = tri->Node(n2).Transformed(loc),
                 c = tri->Node(n3).Transformed(loc);
    const double ar = gp_Vec(a, b).Crossed(gp_Vec(a, c)).Magnitude();
    if (ar > best) {
      best = ar;
      bestP = gp_Pnt((a.XYZ() + b.XYZ() + c.XYZ()) / 3);
    }
  }
  return bestP;
}

gp_Dir faceNormalAt(const TopoDS_Face& f, const gp_Pnt& p) {
  const Handle(Geom_Surface) surf = BRep_Tool::Surface(f);
  ShapeAnalysis_Surface sas(surf);
  const gp_Pnt2d uv = sas.ValueOfUV(p, 1e-7);
  BRepAdaptor_Surface bs(f, false);
  BRepLProp_SLProps props(bs, uv.X(), uv.Y(), 1, 1e-7);
  gp_Dir n = props.IsNormalDefined() ? props.Normal() : gp_Dir(0, 0, 1);
  if (f.Orientation() == TopAbs_REVERSED) n.Reverse();
  return n;
}

FaceSig faceSignature(const TopoDS_Face& f, const BodyFrame& frame) {
  FaceSig s;
  s.full = true;
  const gp_Pnt p = pointOnFace(f);
  s.point = {p.X(), p.Y(), p.Z()};
  s.type = static_cast<int>(BRepAdaptor_Surface(f).GetType());
  s.rel = frame.rel(p);
  const gp_Dir n = faceNormalAt(f, p);
  s.normal = {n.X(), n.Y(), n.Z()};
  GProp_GProps g;
  BRepGProp::SurfaceProperties(f, g);
  s.area = g.Mass();
  return s;
}

std::string encodeFace(const FaceSig& s) {
  std::string out = fmt(s.point);
  if (s.full) out += "@" + std::to_string(s.type) + ":" + fmt(s.rel) + ":" + fmt(s.normal) + ":" + fmt(s.area);
  if (!s.name.empty()) out += "~" + s.name;
  return out;
}

std::vector<FaceSig> decodeFaces(const std::string& refs) {
  std::vector<FaceSig> out;
  size_t start = 0;
  while (start < refs.size()) {
    size_t end = refs.find(';', start);
    if (end == std::string::npos) end = refs.size();
    std::string item = refs.substr(start, end - start);
    start = end + 1;
    if (item.empty()) continue;
    FaceSig s;
    if (const size_t tilde = item.find('~'); tilde != std::string::npos) {
      s.name = item.substr(tilde + 1);
      item.resize(tilde);
    }
    const size_t at = item.find('@');
    s.point = parseVec(item.substr(0, at));
    if (at != std::string::npos) {
      std::vector<std::string> parts;
      size_t p = at + 1;
      while (p <= item.size()) {
        size_t q = item.find(':', p);
        if (q == std::string::npos) q = item.size();
        parts.push_back(item.substr(p, q - p));
        p = q + 1;
      }
      if (parts.size() != 4) throw KernelError("bad face reference '" + item + "'");
      s.full = true;
      s.type = std::stoi(parts[0]);
      s.rel = parseVec(parts[1]);
      s.normal = parseVec(parts[2]);
      s.area = std::stod(parts[3]);
    }
    out.push_back(s);
  }
  return out;
}

double faceScore(const FaceSig& want, const FaceSig& have, double diag) {
  const double absDist = (vec(want.point) - vec(have.point)).Magnitude() / diag;
  if (!want.full) return absDist;
  double s = 0;
  if (want.type != have.type) s += 10;
  s += 5 * (1 - dot(want.normal, have.normal));
  s += 4 * (vec(want.rel) - vec(have.rel)).Magnitude();
  if (want.area > 0 && have.area > 0) s += 0.5 * std::abs(std::log(have.area / want.area));
  s += absDist;
  return s;
}

TopoDS_Shape nearestFace(const TopoDS_Shape& body, const gp_Pnt& p, double tol) {
  const TopoDS_Shape v = BRepBuilderAPI_MakeVertex(p).Shape();
  TopoDS_Shape best;
  double bestD = tol;
  for (TopExp_Explorer it(body, TopAbs_FACE); it.More(); it.Next()) {
    BRepExtrema_DistShapeShape d(v, it.Current());
    if (d.IsDone() && d.Value() < bestD) {
      bestD = d.Value();
      best = it.Current();
    }
  }
  return best;
}
} // namespace

std::string faceReference(const TopoDS_Shape& body, const TopoDS_Shape& face) {
  FaceSig s = faceSignature(TopoDS::Face(face), BodyFrame(body));
  s.name = faceName(face);
  return encodeFace(s);
}

std::string completeFaceReferences(const TopoDS_Shape& body, const std::string& refs) {
  const BodyFrame frame(body);
  std::string out;
  for (const auto& s : decodeFaces(refs)) {
    std::string item = encodeFace(s);
    if (!s.full) {
      const TopoDS_Shape f = nearestFace(body, pnt(s.point), std::max(0.05, 0.2 * frame.diag));
      if (f.IsNull()) throw KernelError("no face near the given point");
      FaceSig full = faceSignature(TopoDS::Face(f), frame);
      full.point = s.point;
      full.name = s.name.empty() ? faceName(f) : s.name;
      item = encodeFace(full);
    } else if (s.name.empty() && g_namer) {
      const auto found = resolveFaces(body, item);
      FaceSig named = s;
      if (!found.empty()) named.name = faceName(found.front());
      item = encodeFace(named);
    }
    out += (out.empty() ? "" : ";") + item;
  }
  return out;
}

std::vector<TopoDS_Shape> resolveFaces(const TopoDS_Shape& body, const std::string& refs) {
  const auto wants = decodeFaces(refs);
  const BodyFrame frame(body);
  std::vector<TopoDS_Shape> faces;
  std::vector<FaceSig> have;
  for (TopExp_Explorer it(body, TopAbs_FACE); it.More(); it.Next()) {
    faces.push_back(it.Current());
    have.push_back(faceSignature(TopoDS::Face(it.Current()), frame));
  }
  std::vector<TopoDS_Shape> out;
  for (const auto& w : wants) {
    if (!w.name.empty() && g_namer) {
      int found = -1, count = 0;
      for (size_t i = 0; i < faces.size(); ++i)
        if (g_namer->faceName(faces[i]) == w.name) found = static_cast<int>(i), ++count;
      if (count == 1) {
        bool dup = false;
        for (const auto& f : out) dup = dup || f.IsSame(faces[found]);
        if (!dup) out.push_back(faces[found]);
        continue;
      }
      g_namer->fellBack(w.name);
    }
    int best = -1;
    double bestScore = 1e300;
    for (int i = 0; i < static_cast<int>(faces.size()); ++i) {
      double sc;
      if (!w.full) {
        const TopoDS_Shape v = BRepBuilderAPI_MakeVertex(pnt(w.point)).Shape();
        BRepExtrema_DistShapeShape d(v, faces[i]);
        sc = d.IsDone() ? d.Value() / frame.diag : 1e300;
      } else {
        sc = faceScore(w, have[i], frame.diag);
      }
      if (sc < bestScore) {
        bestScore = sc;
        best = i;
      }
    }
    if (best < 0 || bestScore > (w.full ? 3.0 : 0.2))
      throw KernelError("a selected face no longer exists (the body changed too much)");
    bool dup = false;
    for (const auto& f : out) dup = dup || f.IsSame(faces[best]);
    if (!dup) out.push_back(faces[best]);
  }
  return out;
}

// ---------------------------------------------------------------------------
// Shell, split

namespace {
TopoDS_Shape asSolid(const TopoDS_Shape& s) {
  if (s.ShapeType() == TopAbs_SOLID) return s;
  TopExp_Explorer solid(s, TopAbs_SOLID);
  if (solid.More()) return solid.Current();
  TopExp_Explorer shellIt(s, TopAbs_SHELL);
  if (shellIt.More()) return BRepBuilderAPI_MakeSolid(TopoDS::Shell(shellIt.Current())).Solid();
  return {};
}
} // namespace

TopoDS_Shape shell(const TopoDS_Shape& body, const std::vector<TopoDS_Shape>& openFaces, double thickness, bool outside) {
  requirePositive(thickness, "shell thickness");
  // Walls meet with sharp corners, as in the familiar tool: the offset faces
  // are extended until they intersect (GeomAbs_Intersection). Rounded joins
  // (GeomAbs_Arc) are the fallback for shapes where that cannot be solved.
  auto attempt = [&](GeomAbs_JoinType join) -> TopoDS_Shape {
    TopoDS_Shape out;
    try {
      if (!openFaces.empty()) {
        TopTools_ListOfShape faces;
        for (const auto& f : openFaces) faces.Append(f);
        BRepOffsetAPI_MakeThickSolid mk;
        mk.MakeThickSolidByJoin(body, faces, outside ? thickness : -thickness, 1e-4, BRepOffset_Skin, join == GeomAbs_Intersection,
                                false, join);
        if (mk.IsDone()) out = mk.Shape();
      } else {
        // Closed hollow: offset the whole body and subtract.
        BRepOffsetAPI_MakeOffsetShape off;
        off.PerformByJoin(body, outside ? thickness : -thickness, 1e-4, BRepOffset_Skin, join == GeomAbs_Intersection, false,
                          join);
        if (off.IsDone()) {
          const TopoDS_Shape other = asSolid(off.Shape());
          if (!other.IsNull()) out = outside ? boolean(BooleanOp::Cut, other, body) : boolean(BooleanOp::Cut, body, other);
        }
      }
    } catch (const Standard_Failure&) {
      out.Nullify();
    } catch (const KernelError&) {
      out.Nullify();
    }
    if (!out.IsNull() && !isValid(out)) out.Nullify();
    return out;
  };
  TopoDS_Shape r = attempt(GeomAbs_Intersection);
  if (r.IsNull()) r = attempt(GeomAbs_Arc);
  if (r.IsNull() || !isValid(r))
    throw KernelError("Shell: could not hollow the body with that thickness (try a smaller thickness)");
  return r;
}

std::vector<TopoDS_Shape> splitByPlane(const TopoDS_Shape& body, Vec3 origin, Vec3 normal) {
  const BoundingBox bb = boundingBox(body);
  const double diag = std::sqrt(std::pow(bb.max.x - bb.min.x, 2) + std::pow(bb.max.y - bb.min.y, 2) +
                                std::pow(bb.max.z - bb.min.z, 2));
  const double half = std::max(1.0, diag) * 2;
  const gp_Dir n(normal.x, normal.y, normal.z);
  // Centre the cutting face where the body is.
  const gp_Pnt c((bb.min.x + bb.max.x) / 2, (bb.min.y + bb.max.y) / 2, (bb.min.z + bb.max.z) / 2);
  const gp_Pnt o = pnt(origin);
  const gp_Pnt onPlane = c.Translated(-gp_Vec(n) * gp_Vec(o, c).Dot(gp_Vec(n)));
  const gp_Pln pln(onPlane, n);
  std::vector<TopoDS_Shape> out;
  try {
    const TopoDS_Face tool = BRepBuilderAPI_MakeFace(pln, -half, half, -half, half).Face();
    BRepAlgoAPI_Splitter split;
    TopTools_ListOfShape args, tools;
    args.Append(body);
    tools.Append(tool);
    split.SetArguments(args);
    split.SetTools(tools);
    split.Build();
    if (!split.IsDone() || split.HasErrors()) throw KernelError("Split: the operation failed");
    for (TopExp_Explorer it(split.Shape(), TopAbs_SOLID); it.More(); it.Next()) out.push_back(it.Current());
  } catch (const Standard_Failure& f) {
    throw KernelError(std::string("Split: ") + f.GetMessageString());
  }
  if (out.size() < 2) throw KernelError("Split: the plane does not cross the body");
  return out;
}

// ---------------------------------------------------------------------------
// Transforms

TopoDS_Shape moved(const TopoDS_Shape& s, Vec3 offset, Vec3 pivot, Vec3 axisDir, double angle) {
  gp_Trsf rot, tr;
  if (std::abs(angle) > 1e-12) rot.SetRotation(gp_Ax1(pnt(pivot), gp_Dir(axisDir.x, axisDir.y, axisDir.z)), angle);
  tr.SetTranslation(gp_Vec(offset.x, offset.y, offset.z));
  return guarded("Move", [&] { return BRepBuilderAPI_Transform(s, tr * rot, true).Shape(); });
}

TopoDS_Shape mirrored(const TopoDS_Shape& s, Vec3 origin, Vec3 normal) {
  gp_Trsf t;
  t.SetMirror(gp_Ax2(pnt(origin), gp_Dir(normal.x, normal.y, normal.z)));
  return guarded("Mirror", [&] { return BRepBuilderAPI_Transform(s, t, true).Shape(); });
}

TopoDS_Shape scaledXYZ(const TopoDS_Shape& s, Vec3 f, Vec3 c) {
  if (f.x <= 0 || f.y <= 0 || f.z <= 0) throw KernelError("Scale: every factor must be more than zero");
  TopoDS_Shape r = guarded("Scale", [&]() -> TopoDS_Shape {
    gp_GTrsf g;
    g.SetValue(1, 1, f.x);
    g.SetValue(2, 2, f.y);
    g.SetValue(3, 3, f.z);
    // About the centre: x' = c + F (x - c).
    g.SetTranslationPart(gp_XYZ(c.x * (1 - f.x), c.y * (1 - f.y), c.z * (1 - f.z)));
    // As exact NURBS first: an uneven scale of their control points is exact.
    BRepBuilderAPI_NurbsConvert nurbs(s, true);
    BRepBuilderAPI_GTransform t(nurbs.IsDone() ? nurbs.Shape() : s, g, true);
    return t.IsDone() ? t.Shape() : TopoDS_Shape();
  });
  if (r.IsNull() || !isValid(r)) throw KernelError("Scale: the kernel could not scale this body unevenly");
  return r;
}

TopoDS_Shape scaled(const TopoDS_Shape& s, double factor, Vec3 center) {
  requirePositive(factor, "scale factor");
  gp_Trsf t;
  t.SetScale(pnt(center), factor);
  return guarded("Scale", [&] { return BRepBuilderAPI_Transform(s, t, true).Shape(); });
}

// ---------------------------------------------------------------------------
// Measure

Measurement measure(const std::vector<TopoDS_Shape>& picks) {
  using K = Measurement::Kind;
  Measurement m;
  auto add = [&](const std::string& name, double v, K k) { m.values.push_back({name, v, k}); };
  auto describe = [&](const TopoDS_Shape& s, const std::string& prefix) {
    switch (s.ShapeType()) {
      case TopAbs_VERTEX: {
        const gp_Pnt p = BRep_Tool::Pnt(TopoDS::Vertex(s));
        add(prefix + "X", p.X(), K::Length);
        add(prefix + "Y", p.Y(), K::Length);
        add(prefix + "Z", p.Z(), K::Length);
        break;
      }
      case TopAbs_EDGE: {
        GProp_GProps g;
        BRepGProp::LinearProperties(s, g);
        add(prefix + "Length", g.Mass(), K::Length);
        BRepAdaptor_Curve c(TopoDS::Edge(s));
        if (c.GetType() == GeomAbs_Circle) add(prefix + "Radius", c.Circle().Radius(), K::Length);
        break;
      }
      case TopAbs_FACE: {
        GProp_GProps g;
        BRepGProp::SurfaceProperties(s, g);
        add(prefix + "Area", g.Mass(), K::Area);
        BRepAdaptor_Surface a(TopoDS::Face(s));
        if (a.GetType() == GeomAbs_Cylinder) add(prefix + "Radius", a.Cylinder().Radius(), K::Length);
        if (a.GetType() == GeomAbs_Sphere) add(prefix + "Radius", a.Sphere().Radius(), K::Length);
        break;
      }
      default: {
        const MassProperties mp = massProperties(s);
        add(prefix + "Volume", mp.volume, K::Volume);
        add(prefix + "Area", mp.area, K::Area);
        break;
      }
    }
  };
  if (picks.empty()) return m;
  if (picks.size() == 1) {
    describe(picks[0], "");
    return m;
  }
  const TopoDS_Shape& a = picks[0];
  const TopoDS_Shape& b = picks[1];
  BRepExtrema_DistShapeShape d(a, b);
  if (d.IsDone() && d.NbSolution() > 0) {
    const gp_Pnt p = d.PointOnShape1(1), q = d.PointOnShape2(1);
    add("Distance", d.Value(), K::Length);
    add("dX", std::abs(q.X() - p.X()), K::Length);
    add("dY", std::abs(q.Y() - p.Y()), K::Length);
    add("dZ", std::abs(q.Z() - p.Z()), K::Length);
    m.hasLine = d.Value() > 1e-9;
    m.from = {p.X(), p.Y(), p.Z()};
    m.to = {q.X(), q.Y(), q.Z()};
  }
  // Angle between two flat faces or two straight edges.
  auto direction = [](const TopoDS_Shape& s, gp_Dir& out) {
    if (s.ShapeType() == TopAbs_FACE) {
      BRepAdaptor_Surface a(TopoDS::Face(s));
      if (a.GetType() != GeomAbs_Plane) return false;
      out = a.Plane().Axis().Direction();
      if (s.Orientation() == TopAbs_REVERSED) out.Reverse();
      return true;
    }
    if (s.ShapeType() == TopAbs_EDGE) {
      BRepAdaptor_Curve c(TopoDS::Edge(s));
      if (c.GetType() != GeomAbs_Line) return false;
      out = c.Line().Direction();
      return true;
    }
    return false;
  };
  gp_Dir da, db;
  if (direction(a, da) && direction(b, db) && a.ShapeType() == b.ShapeType()) {
    double ang = da.Angle(db);
    if (a.ShapeType() == TopAbs_EDGE && ang > M_PI / 2) ang = M_PI - ang;
    add("Angle", ang, K::Angle);
  }
  return m;
}

TopoDS_Shape fillet(const TopoDS_Shape& shape, const std::vector<TopoDS_Shape>& edges, double radius) {
  requirePositive(radius, "fillet radius");
  if (edges.empty()) throw KernelError("Fillet: select at least one edge");
  TopoDS_Shape r;
  try {
    r = guarded("Fillet", [&]() -> TopoDS_Shape {
    BRepFilletAPI_MakeFillet mk(shape);
    for (const auto& e : edges) mk.Add(radius, TopoDS::Edge(e));
    mk.Build();
    return mk.IsDone() ? mk.Shape() : TopoDS_Shape();
    });
  } catch (const KernelError& e) {
    throw KernelError(std::string("Fillet: the radius is too large for the selected edges, or they cannot be rounded (") + e.what() + ")");
  }
  if (!isValid(r)) throw KernelError("Fillet: the radius is too large for the selected edges");
  return r;
}

std::vector<TopoDS_Shape> sharpEdges(const TopoDS_Shape& shape, bool concave, bool convex) {
  std::vector<TopoDS_Shape> out;
  TopTools_IndexedDataMapOfShapeListOfShape edgeFaces;
  TopExp::MapShapesAndAncestors(shape, TopAbs_EDGE, TopAbs_FACE, edgeFaces);
  Bnd_Box box;
  BRepBndLib::Add(shape, box);
  const double eps = box.IsVoid() ? 1e-4 : std::max(1e-6, 1e-4 * std::sqrt(box.SquareExtent()));
  BRepClass3d_SolidClassifier cls(shape);
  for (int i = 1; i <= edgeFaces.Extent(); ++i) {
    const TopoDS_Edge e = TopoDS::Edge(edgeFaces.FindKey(i));
    if (BRep_Tool::Degenerated(e)) continue;
    const auto& faces = edgeFaces(i);
    if (faces.Extent() != 2) continue;
    const TopoDS_Face f1 = TopoDS::Face(faces.First()), f2 = TopoDS::Face(faces.Last());
    if (f1.IsSame(f2)) continue;   // a seam
    BRepAdaptor_Curve c(e);
    const double t = (c.FirstParameter() + c.LastParameter()) / 2;
    const gp_Pnt m = c.Value(t);
    auto normalAt = [&](const TopoDS_Face& f) -> std::optional<gp_Dir> {
      double a, b;
      const Handle(Geom2d_Curve) pc = BRep_Tool::CurveOnSurface(e, f, a, b);
      if (pc.IsNull()) return std::nullopt;
      const gp_Pnt2d uv = pc->Value(t);
      BRepAdaptor_Surface s(f);
      BRepLProp_SLProps props(s, uv.X(), uv.Y(), 1, 1e-9);
      if (!props.IsNormalDefined()) return std::nullopt;
      gp_Dir n = props.Normal();
      if (f.Orientation() == TopAbs_REVERSED) n.Reverse();
      return n;
    };
    const auto n1 = normalAt(f1), n2 = normalAt(f2);
    if (!n1 || !n2) continue;
    if (n1->Angle(*n2) < 1e-3) continue;   // smooth: nothing to round
    // Just off the edge along n1 - n2: it leaves an outside corner's wedge
    // of material (d.n1 > 0) but stays in an inside corner's (d.n2 < 0).
    gp_Vec d = gp_Vec(*n1) - gp_Vec(*n2);
    if (d.Magnitude() < 1e-9) continue;
    d.Normalize();
    cls.Perform(m.Translated(d * eps), 1e-9);
    const bool inside = cls.State() == TopAbs_IN;
    if ((inside && concave) || (!inside && convex)) out.push_back(e);
  }
  return out;
}

TopoDS_Shape filletSets(const TopoDS_Shape& shape, const std::vector<std::pair<std::vector<TopoDS_Shape>, double>>& sets) {
  size_t n = 0;
  for (const auto& [edges, radius] : sets) {
    requirePositive(radius, "fillet radius");
    n += edges.size();
  }
  if (n == 0) throw KernelError("Fillet: select at least one edge");
  TopoDS_Shape r;
  try {
    r = guarded("Fillet", [&]() -> TopoDS_Shape {
      BRepFilletAPI_MakeFillet mk(shape);
      for (const auto& [edges, radius] : sets)
        for (const auto& e : edges) mk.Add(radius, TopoDS::Edge(e));
      mk.Build();
      return mk.IsDone() ? mk.Shape() : TopoDS_Shape();
    });
  } catch (const KernelError& e) {
    throw KernelError(std::string("Fillet: a radius is too large for its edges, or they cannot be rounded (") + e.what() + ")");
  }
  if (!isValid(r)) throw KernelError("Fillet: a radius is too large for its edges");
  return r;
}

TopoDS_Shape fillet(const TopoDS_Shape& shape, const std::vector<TopoDS_Shape>& edges, double start, double end) {
  requirePositive(start, "fillet start radius");
  requirePositive(end, "fillet end radius");
  if (edges.empty()) throw KernelError("Fillet: select at least one edge");
  TopoDS_Shape r;
  try {
    r = guarded("Fillet", [&]() -> TopoDS_Shape {
      BRepFilletAPI_MakeFillet mk(shape);
      for (const auto& e : edges) mk.Add(start, end, TopoDS::Edge(e));
      mk.Build();
      return mk.IsDone() ? mk.Shape() : TopoDS_Shape();
    });
  } catch (const KernelError& e) {
    throw KernelError(std::string("Fillet: those radii are too large for the selected edges (") + e.what() + ")");
  }
  if (!isValid(r)) throw KernelError("Fillet: those radii are too large for the selected edges");
  return r;
}

TopoDS_Shape filletChord(const TopoDS_Shape& shape, const std::vector<TopoDS_Shape>& edges, double chord) {
  return filletChords(shape, edges, std::vector<double>(edges.size(), chord));
}

TopoDS_Shape filletChords(const TopoDS_Shape& shape, const std::vector<TopoDS_Shape>& edges,
                          const std::vector<double>& chords) {
  for (double chord : chords) requirePositive(chord, "fillet chord length");
  if (edges.empty()) throw KernelError("Fillet: select at least one edge");
  if (chords.size() != edges.size()) throw KernelError("Fillet: a chord length for each edge");
  TopTools_IndexedDataMapOfShapeListOfShape edgeFaces;
  TopExp::MapShapesAndAncestors(shape, TopAbs_EDGE, TopAbs_FACE, edgeFaces);
  std::vector<double> radii;
  for (const auto& e : edges) {
    const TopoDS_Edge edge = TopoDS::Edge(e);
    const int i = edgeFaces.FindIndex(edge);
    if (i == 0 || edgeFaces(i).Extent() != 2) throw KernelError("Fillet: an edge does not join two faces");
    std::vector<gp_Dir> normals;
    for (const auto& fs : edgeFaces(i)) {
      const TopoDS_Face f = TopoDS::Face(fs);
      double a = 0, b = 0;
      Handle(Geom2d_Curve) pc = BRep_Tool::CurveOnSurface(edge, f, a, b);
      if (pc.IsNull()) throw KernelError("Fillet: could not measure the angle at an edge");
      const gp_Pnt2d uv = pc->Value((a + b) / 2);
      BRepAdaptor_Surface s(f);
      BRepLProp_SLProps props(s, uv.X(), uv.Y(), 1, 1e-9);
      if (!props.IsNormalDefined()) throw KernelError("Fillet: could not measure the angle at an edge");
      gp_Dir n = props.Normal();
      if (f.Orientation() == TopAbs_REVERSED) n.Reverse();
      normals.push_back(n);
    }
    const double angle = normals[0].Angle(normals[1]);
    if (angle < 1e-6) throw KernelError("Fillet: an edge between faces that meet flat cannot be rounded");
    radii.push_back(chords[radii.size()] / (2 * std::sin(angle / 2)));
  }
  TopoDS_Shape r;
  try {
    r = guarded("Fillet", [&]() -> TopoDS_Shape {
      BRepFilletAPI_MakeFillet mk(shape);
      for (size_t i = 0; i < edges.size(); ++i) mk.Add(radii[i], TopoDS::Edge(edges[i]));
      mk.Build();
      return mk.IsDone() ? mk.Shape() : TopoDS_Shape();
    });
  } catch (const KernelError& e) {
    throw KernelError(std::string("Fillet: the chord length is too large for the selected edges (") + e.what() + ")");
  }
  if (!isValid(r)) throw KernelError("Fillet: the chord length is too large for the selected edges");
  return r;
}

TopoDS_Shape chamfer(const TopoDS_Shape& shape, const std::vector<TopoDS_Shape>& edges, double distance) {
  requirePositive(distance, "chamfer distance");
  if (edges.empty()) throw KernelError("Chamfer: select at least one edge");
  TopoDS_Shape r;
  try {
    r = guarded("Chamfer", [&]() -> TopoDS_Shape {
    BRepFilletAPI_MakeChamfer mk(shape);
    for (const auto& e : edges) mk.Add(distance, TopoDS::Edge(e));
    mk.Build();
    return mk.IsDone() ? mk.Shape() : TopoDS_Shape();
    });
  } catch (const KernelError& e) {
    throw KernelError(std::string("Chamfer: the distance is too large for the selected edges, or they cannot be bevelled (") + e.what() + ")");
  }
  if (!isValid(r)) throw KernelError("Chamfer: the distance is too large for the selected edges");
  return r;
}

TopoDS_Shape chamferEx(const TopoDS_Shape& shape, const std::vector<TopoDS_Shape>& edges, ChamferType type,
                       double first, double second, bool flip) {
  requirePositive(first, "chamfer distance");
  if (type == ChamferType::TwoDistances) requirePositive(second, "second chamfer distance");
  if (type == ChamferType::DistanceAngle && !(second > 1e-9 && second < M_PI / 2 - 1e-9))
    throw KernelError("Chamfer: the angle must be between 0 and 90 degrees");
  if (edges.empty()) throw KernelError("Chamfer: select at least one edge");
  TopTools_IndexedDataMapOfShapeListOfShape faces;
  TopExp::MapShapesAndAncestors(shape, TopAbs_EDGE, TopAbs_FACE, faces);
  TopoDS_Shape r;
  try {
    r = guarded("Chamfer", [&]() -> TopoDS_Shape {
      BRepFilletAPI_MakeChamfer mk(shape);
      for (const auto& e : edges) {
        const int i = faces.FindIndex(e);
        if (i == 0 || faces(i).Extent() < 2) throw KernelError("Chamfer: an edge is not between two faces");
        const TopoDS_Face f = TopoDS::Face(flip ? faces(i).Last() : faces(i).First());
        if (type == ChamferType::TwoDistances) mk.Add(first, second, TopoDS::Edge(e), f);
        else mk.AddDA(first, second, TopoDS::Edge(e), f);
      }
      mk.Build();
      return mk.IsDone() ? mk.Shape() : TopoDS_Shape();
    });
  } catch (const KernelError& e) {
    throw KernelError(std::string("Chamfer: the size is too large for the selected edges, or they cannot be bevelled (") +
                      e.what() + ")");
  }
  if (!isValid(r)) throw KernelError("Chamfer: the size is too large for the selected edges");
  return r;
}

namespace {
// One loop (a face without holes) offset by d (outward if positive),
// mitred; null if it vanishes.
TopoDS_Shape offsetLoop(const TopoDS_Face& face, double d) {
  if (std::abs(d) < 1e-12) return face;
  // A loop of one closed edge: OCCT's offset crashes on it. A circle is
  // offset exactly; any other closed curve is split in two first.
  TopoDS_Face work = face;
  {
    std::vector<TopoDS_Edge> edges;
    for (TopExp_Explorer e(BRepTools::OuterWire(face), TopAbs_EDGE); e.More(); e.Next()) edges.push_back(TopoDS::Edge(e.Current()));
    if (edges.size() == 1) {
      BRepAdaptor_Curve c(edges.front());
      const gp_Pln pln = BRepAdaptor_Surface(face).Plane();
      if (c.GetType() == GeomAbs_Circle) {
        gp_Circ circ = c.Circle();
        const double r = circ.Radius() + d;
        if (r <= 1e-9) return {};
        circ.SetRadius(r);
        return BRepBuilderAPI_MakeFace(pln, BRepBuilderAPI_MakeWire(BRepBuilderAPI_MakeEdge(circ).Edge()).Wire(), true).Face();
      }
      double a0 = 0, a1 = 0;
      const Handle(Geom_Curve) g = BRep_Tool::Curve(edges.front(), a0, a1);
      if (g.IsNull()) return {};
      const double tm = (a0 + a1) / 2;
      BRepBuilderAPI_MakeWire mw;
      mw.Add(BRepBuilderAPI_MakeEdge(g, a0, tm).Edge());
      mw.Add(BRepBuilderAPI_MakeEdge(g, tm, a1).Edge());
      if (!mw.IsDone()) return {};
      work = BRepBuilderAPI_MakeFace(pln, mw.Wire(), true).Face();
    }
  }
  BRepOffsetAPI_MakeOffset off(work, GeomAbs_Intersection);
  off.Perform(d);
  if (!off.IsDone() || off.Shape().IsNull()) return {};
  // Each loop as a filled face; a loop inside an odd number of others is a
  // hole (loops from one offset never cross).
  const gp_Pln pln = BRepAdaptor_Surface(face).Plane();
  std::vector<TopoDS_Face> loops;
  std::vector<gp_Pnt> onLoop;
  for (TopExp_Explorer w(off.Shape(), TopAbs_WIRE); w.More(); w.Next()) {
    const TopoDS_Wire wire = TopoDS::Wire(w.Current());
    BRepBuilderAPI_MakeFace mf(pln, wire, true);
    if (!mf.IsDone()) continue;
    TopoDS_Face f = mf.Face();
    BRepLib::BuildCurves3d(f);
    GProp_GProps g;
    BRepGProp::SurfaceProperties(f, g);
    if (std::abs(g.Mass()) < 1e-12) continue;
    if (g.Mass() < 0) f.Reverse();
    TopExp_Explorer v(wire, TopAbs_VERTEX);
    if (!v.More()) {   // a single closed curve (circle): a point on it
      BRepAdaptor_Curve c(TopoDS::Edge(TopExp_Explorer(wire, TopAbs_EDGE).Current()));
      onLoop.push_back(c.Value(c.FirstParameter()));
    } else {
      onLoop.push_back(BRep_Tool::Pnt(TopoDS::Vertex(v.Current())));
    }
    loops.push_back(f);
  }
  TopoDS_Shape region;
  std::vector<TopoDS_Shape> holes;
  for (size_t i = 0; i < loops.size(); ++i) {
    int inside = 0;
    for (size_t k = 0; k < loops.size(); ++k)
      if (k != i && BRepClass_FaceClassifier(loops[k], onLoop[i], 1e-7).State() == TopAbs_IN) ++inside;
    if (inside % 2 == 1) holes.push_back(loops[i]);
    else region = region.IsNull() ? TopoDS_Shape(loops[i]) : BRepAlgoAPI_Fuse(region, loops[i]).Shape();
  }
  for (const auto& h : holes)
    if (!region.IsNull()) region = BRepAlgoAPI_Cut(region, h).Shape();
  return region;
}

// A region offset by d: its outer loop grows by d and each hole, taken as a
// filled loop, shrinks by d. (OCCT's offset of a face with holes is not
// reliable, so loops are offset one at a time.)
TopoDS_Shape offsetRegion(const TopoDS_Face& face, double d) {
  if (std::abs(d) < 1e-12) return face;
  const gp_Pln pln = BRepAdaptor_Surface(face).Plane();
  const TopoDS_Wire outerWire = BRepTools::OuterWire(face);
  BRepBuilderAPI_MakeFace of(pln, outerWire, true);
  if (!of.IsDone()) return {};
  TopoDS_Shape region = offsetLoop(of.Face(), d);
  if (region.IsNull()) return {};
  for (TopExp_Explorer w(face, TopAbs_WIRE); w.More(); w.Next()) {
    if (w.Current().IsSame(outerWire)) continue;
    BRepBuilderAPI_MakeFace hf(pln, TopoDS::Wire(w.Current()), true);
    if (!hf.IsDone()) continue;
    TopoDS_Face holeFace = hf.Face();
    GProp_GProps g;
    BRepGProp::SurfaceProperties(holeFace, g);
    if (g.Mass() < 0) holeFace.Reverse();
    const TopoDS_Shape hole = offsetLoop(holeFace, -d);   // null: the hole closed up
    if (!hole.IsNull() && TopExp_Explorer(hole, TopAbs_FACE).More()) region = BRepAlgoAPI_Cut(region, hole).Shape();
  }
  return region;
}
} // namespace

std::vector<TopoDS_Shape> wallBand(const TopoDS_Shape& faceShape, WallSide side, double thickness) {
  requirePositive(thickness, "wall thickness");
  if (faceShape.IsNull() || faceShape.ShapeType() != TopAbs_FACE) throw KernelError("Thin Extrude: needs a flat profile");
  const TopoDS_Face face = TopoDS::Face(faceShape);
  if (BRepAdaptor_Surface(face).GetType() != GeomAbs_Plane) throw KernelError("Thin Extrude: needs a flat profile");
  const double outer = side == WallSide::Side1 ? 0 : side == WallSide::Center ? thickness / 2 : thickness;
  const double inner = side == WallSide::Side2 ? 0 : side == WallSide::Center ? thickness / 2 : thickness;
  TopoDS_Shape band = guarded("Thin Extrude", [&]() -> TopoDS_Shape {
    const TopoDS_Shape big = offsetRegion(face, outer);
    if (big.IsNull()) return {};
    const TopoDS_Shape small = offsetRegion(face, -inner);   // null: the wall fills the region
    if (small.IsNull() || !TopExp_Explorer(small, TopAbs_FACE).More()) return big;
    return BRepAlgoAPI_Cut(big, small).Shape();
  });
  std::vector<TopoDS_Shape> out;
  for (TopExp_Explorer f(band, TopAbs_FACE); f.More(); f.Next()) out.push_back(f.Current());
  if (out.empty()) throw KernelError("Thin Extrude: the wall thickness does not fit this profile");
  return out;
}

namespace {
// An open wire offset by `dist` to the left of its direction (right if
// negative), with mitred corners.
TopoDS_Wire offsetOpenWire(const TopoDS_Wire& w, const gp_Dir& n, double dist) {
  if (std::abs(dist) < 1e-12) return w;
  BRepAdaptor_CompCurve c(w);
  gp_Pnt p0;
  gp_Vec t0;
  c.D1(c.FirstParameter(), p0, t0);
  const gp_Vec left = gp_Vec(n).Crossed(t0).Normalized();
  // A single straight edge: OCCT returns nothing, so move it directly.
  int edges = 0;
  TopoDS_Edge only;
  for (TopExp_Explorer e(w, TopAbs_EDGE); e.More(); e.Next(), ++edges) only = TopoDS::Edge(e.Current());
  // (A composite curve reports "other curve" even for one line: ask the edge.)
  if (edges == 1 && BRepAdaptor_Curve(only).GetType() == GeomAbs_Line) {
    gp_Trsf tr;
    tr.SetTranslation(left * dist);
    return TopoDS::Wire(BRepBuilderAPI_Transform(w, tr, true).Shape());
  }
  for (double s : {dist, -dist}) {
    BRepOffsetAPI_MakeOffset off(w, GeomAbs_Intersection, true);
    off.Perform(s);
    if (!off.IsDone()) continue;
    for (TopExp_Explorer x(off.Shape(), TopAbs_WIRE); x.More(); x.Next()) {
      const TopoDS_Wire r = TopoDS::Wire(x.Current());
      // On the wanted side? Test with the point nearest the start.
      BRepAdaptor_CompCurve rc(r);
      const gp_Pnt a = rc.Value(rc.FirstParameter()), b = rc.Value(rc.LastParameter());
      const gp_Pnt q = a.Distance(p0) < b.Distance(p0) ? a : b;
      if (gp_Vec(p0, q).Dot(left) * dist > 0) return r;
    }
  }
  return {};
}
} // namespace

TopoDS_Shape openWallBand(const TopoDS_Shape& wireShape, Vec3 nv, WallSide side, double thickness) {
  requirePositive(thickness, "wall thickness");
  if (wireShape.IsNull() || wireShape.ShapeType() != TopAbs_WIRE) throw KernelError("Thin Extrude: needs sketch curves");
  const TopoDS_Wire w = TopoDS::Wire(wireShape);
  const gp_Dir n(nv.x, nv.y, nv.z);
  const double l = side == WallSide::Side1 ? thickness : side == WallSide::Center ? thickness / 2 : 0;
  const double r = side == WallSide::Side2 ? thickness : side == WallSide::Center ? thickness / 2 : 0;
  const TopoDS_Shape band = guarded("Thin Extrude", [&]() -> TopoDS_Shape {
    const TopoDS_Wire a = offsetOpenWire(w, n, l), b = offsetOpenWire(w, n, -r);
    if (a.IsNull() || b.IsNull()) return {};
    // The outline: one side, across the end, the other side back, across the start.
    BRepAdaptor_CompCurve ca(a), cb(b);
    const gp_Pnt a0 = ca.Value(ca.FirstParameter()), a1 = ca.Value(ca.LastParameter());
    const gp_Pnt b0 = cb.Value(cb.FirstParameter()), b1 = cb.Value(cb.LastParameter());
    const bool same = a0.Distance(b0) + a1.Distance(b1) <= a0.Distance(b1) + a1.Distance(b0);
    Handle(TopTools_HSequenceOfShape) edges = new TopTools_HSequenceOfShape;
    for (TopExp_Explorer e(a, TopAbs_EDGE); e.More(); e.Next()) edges->Append(e.Current());
    for (TopExp_Explorer e(b, TopAbs_EDGE); e.More(); e.Next()) edges->Append(e.Current());
    edges->Append(BRepBuilderAPI_MakeEdge(a0, same ? b0 : b1).Edge());
    edges->Append(BRepBuilderAPI_MakeEdge(a1, same ? b1 : b0).Edge());
    Handle(TopTools_HSequenceOfShape) wires;
    ShapeAnalysis_FreeBounds::ConnectEdgesToWires(edges, 1e-6, false, wires);
    if (wires->Length() != 1) return {};
    const TopoDS_Wire outline = TopoDS::Wire(wires->Value(1));
    BRepBuilderAPI_MakeFace mf(gp_Pln(a0, n), outline, true);
    if (!mf.IsDone()) return {};
    TopoDS_Face f = mf.Face();
    GProp_GProps g;
    BRepGProp::SurfaceProperties(f, g);
    if (g.Mass() < 0) f.Reverse();
    return f;
  });
  if (band.IsNull() || !isValid(band)) throw KernelError("Thin Extrude: could not make a wall along these curves");
  return band;
}

namespace {

// A wire's free ends run on straight by `length` (lines and the tangent of
// curves), so a wall drawn short of a face still reaches it.
TopoDS_Wire extendedWire(const TopoDS_Wire& w, double length) {
  TopoDS_Vertex v1, v2;
  TopExp::Vertices(w, v1, v2);
  if (v1.IsNull() || v2.IsNull() || BRep_Tool::Pnt(v1).Distance(BRep_Tool::Pnt(v2)) < 1e-9) return w;   // closed
  auto outward = [&](const TopoDS_Vertex& v, gp_Pnt& p, gp_Vec& d) {
    for (TopExp_Explorer x(w, TopAbs_EDGE); x.More(); x.Next()) {
      const TopoDS_Edge e = TopoDS::Edge(x.Current());
      TopoDS_Vertex a, b;
      TopExp::Vertices(e, a, b);
      if (!a.IsSame(v) && !b.IsSame(v)) continue;
      BRepAdaptor_Curve c(e);
      const double t = BRep_Tool::Parameter(v, e);
      c.D1(t, p, d);
      if (d.Magnitude() < 1e-12) return false;
      d.Normalize();
      if (std::abs(t - c.FirstParameter()) < std::abs(t - c.LastParameter())) d.Reverse();   // away from the edge
      return true;
    }
    return false;
  };
  gp_Pnt p1, p2;
  gp_Vec d1, d2;
  if (!outward(v1, p1, d1) || !outward(v2, p2, d2)) return w;
  // One straight edge: one longer edge (three collinear edges leave the
  // plane of an offset undefined).
  int count = 0;
  TopoDS_Edge only;
  for (TopExp_Explorer x(w, TopAbs_EDGE); x.More(); x.Next(), ++count) only = TopoDS::Edge(x.Current());
  if (count == 1 && BRepAdaptor_Curve(only).GetType() == GeomAbs_Line)
    return BRepBuilderAPI_MakeWire(BRepBuilderAPI_MakeEdge(p1.Translated(d1 * length), p2.Translated(d2 * length)).Edge()).Wire();
  BRepBuilderAPI_MakeWire mw;
  mw.Add(BRepBuilderAPI_MakeEdge(p1.Translated(d1 * length), p1).Edge());
  mw.Add(w);
  mw.Add(BRepBuilderAPI_MakeEdge(p2, p2.Translated(d2 * length)).Edge());
  return mw.IsDone() ? mw.Wire() : w;
}

double reachOf(const TopoDS_Shape& body, const std::vector<TopoDS_Shape>& wires) {
  Bnd_Box b;
  BRepBndLib::Add(body, b);
  for (const auto& w : wires) BRepBndLib::Add(w, b);
  if (b.IsVoid()) return 100;
  return 2 * std::sqrt(b.SquareExtent()) + 1;
}

// The pieces of `tool` outside `body` that hold `probe`, joined to body.
TopoDS_Shape joinReaching(const TopoDS_Shape& body, const TopoDS_Shape& tool, const std::vector<gp_Pnt>& probes,
                          const char* what) {
  BRepAlgoAPI_Cut cut(tool, body);
  if (!cut.IsDone()) throw KernelError(std::string(what) + ": could not fit the walls to the body");
  TopTools_ListOfShape keep;
  for (TopExp_Explorer x(cut.Shape(), TopAbs_SOLID); x.More(); x.Next()) {
    bool hit = false;
    for (const auto& p : probes) {
      BRepClass3d_SolidClassifier cls(x.Current(), p, 1e-6);
      hit = hit || cls.State() == TopAbs_IN || cls.State() == TopAbs_ON;
    }
    if (hit) keep.Append(x.Current());
  }
  if (keep.IsEmpty()) throw KernelError(std::string(what) + ": the curves do not lead to the body (draw them inside it)");
  TopTools_ListOfShape args;
  args.Append(body);
  BRepAlgoAPI_Fuse fuse;
  fuse.SetArguments(args);
  fuse.SetTools(keep);
  fuse.Build();
  if (!fuse.IsDone()) throw KernelError(std::string(what) + ": could not join the walls to the body");
  ShapeUpgrade_UnifySameDomain unify(fuse.Shape(), true, true, false);
  unify.Build();
  return unify.Shape();
}

// Points along the middle of each original curve (before extending).
std::vector<gp_Pnt> curveMiddles(const std::vector<TopoDS_Shape>& wires) {
  std::vector<gp_Pnt> out;
  for (const auto& w : wires)
    for (TopExp_Explorer x(w, TopAbs_EDGE); x.More(); x.Next()) {
      BRepAdaptor_Curve c(TopoDS::Edge(x.Current()));
      out.push_back(c.Value((c.FirstParameter() + c.LastParameter()) / 2));
    }
  return out;
}

} // namespace

TopoDS_Shape web(const TopoDS_Shape& body, const std::vector<TopoDS_Shape>& wires, Vec3 nv, WallSide side,
                 double thickness, double depth, bool flip) {
  requirePositive(thickness, "web thickness");
  if (wires.empty()) throw KernelError("Web: the sketch has no open curves");
  const double reach = reachOf(body, wires);
  gp_Dir n(nv.x, nv.y, nv.z);
  if (flip) n.Reverse();
  const double up = depth > 0 ? depth : reach;
  TopoDS_Compound walls;
  BRep_Builder bb;
  bb.MakeCompound(walls);
  for (const auto& w : wires) {
    const TopoDS_Shape band = openWallBand(extendedWire(TopoDS::Wire(w), reach), nv, side, thickness);
    bb.Add(walls, BRepPrimAPI_MakePrism(band, gp_Vec(n) * up).Shape());
  }
  // Probes: just above each curve's middle, across the wall's middle.
  const gp_Dir nUp(nv.x, nv.y, nv.z);
  std::vector<gp_Pnt> probes;
  for (const auto& w : wires) {
    for (TopExp_Explorer x(w, TopAbs_EDGE); x.More(); x.Next()) {
      BRepAdaptor_Curve c(TopoDS::Edge(x.Current()));
      gp_Pnt p;
      gp_Vec d;
      c.D1((c.FirstParameter() + c.LastParameter()) / 2, p, d);
      if (d.Magnitude() < 1e-12) continue;
      // Side 1 is left of the direction (n up): across = n x d.
      gp_Vec across = gp_Vec(nUp).Crossed(d).Normalized();
      const double off = side == WallSide::Side1 ? thickness / 2 : side == WallSide::Side2 ? -thickness / 2 : 0;
      probes.push_back(p.Translated(across * off + gp_Vec(n) * std::min(up / 2, thickness / 4 + 1e-4)));
    }
  }
  return joinReaching(body, walls, probes, "Web");
}

TopoDS_Shape rib(const TopoDS_Shape& body, const std::vector<TopoDS_Shape>& wires, Vec3 nv, double thickness,
                 double depth, bool flip) {
  requirePositive(thickness, "rib thickness");
  if (wires.empty()) throw KernelError("Rib: the sketch has no open curves");
  const double reach = reachOf(body, wires);
  const gp_Dir n(nv.x, nv.y, nv.z);
  TopoDS_Compound slabs;
  BRep_Builder bb;
  bb.MakeCompound(slabs);
  std::vector<gp_Pnt> probes;
  for (const auto& wShape : wires) {
    const TopoDS_Wire w = TopoDS::Wire(wShape);
    TopoDS_Vertex v1, v2;
    TopExp::Vertices(w, v1, v2);
    const gp_Vec chord(BRep_Tool::Pnt(v1), BRep_Tool::Pnt(v2));
    if (chord.Magnitude() < 1e-9) throw KernelError("Rib: draw an open curve (its ends apart)");
    // In the plane, away from the curve: left of its direction (right with flip).
    gp_Vec grow = gp_Vec(n).Crossed(chord).Normalized();
    if (flip) grow.Reverse();
    const double along = depth > 0 ? depth : reach;
    const TopoDS_Shape sheet = BRepPrimAPI_MakePrism(extendedWire(w, reach), grow * along).Shape();
    TopoDS_Shape slab = BRepPrimAPI_MakePrism(sheet, gp_Vec(n) * thickness).Shape();
    gp_Trsf down;
    down.SetTranslation(gp_Vec(n) * (-thickness / 2));
    slab = BRepBuilderAPI_Transform(slab, down, true).Shape();
    bb.Add(slabs, slab);
    for (const auto& p : curveMiddles({wShape})) probes.push_back(p.Translated(grow * std::min(along / 2, 1e-3)));
  }
  return joinReaching(body, slabs, probes, "Rib");
}

namespace {
// One closed outline lofted to itself offset by `grow` (sharp corners) a
// signed `length` along n: the exact frustum the familiar tool makes.
TopoDS_Shape frustum(const TopoDS_Wire& outline, const gp_Vec& n, double length, double grow) {
  BRepBuilderAPI_MakeFace mf(outline, true);
  if (!mf.IsDone()) return {};
  const TopoDS_Face face = mf.Face();
  const TopoDS_Shape grown = offsetLoop(face, grow);
  if (grown.IsNull() || !TopExp_Explorer(grown, TopAbs_FACE).More()) return {};
  TopoDS_Wire top = BRepTools::OuterWire(TopoDS::Face(TopExp_Explorer(grown, TopAbs_FACE).Current()));
  if (top.IsNull()) return {};
  gp_Trsf up;
  up.SetTranslation(n * length);
  top = TopoDS::Wire(BRepBuilderAPI_Transform(top, up, true).Shape());
  BRepOffsetAPI_ThruSections loft(true, true);
  loft.AddWire(BRepTools::OuterWire(face));
  loft.AddWire(top);
  loft.CheckCompatibility(false);
  loft.Build();
  if (!loft.IsDone() || !isValid(loft.Shape())) return {};
  return loft.Shape();
}

// A flat face swept a signed `length` along n, its sides leaning by `taper`
// (positive: the profile grows, so its holes close up).
TopoDS_Shape taperedPrism(const TopoDS_Face& face, const gp_Vec& n, double length, double taper) {
  const double grow = std::abs(length) * std::tan(taper);
  const TopoDS_Wire outer = BRepTools::OuterWire(face);
  TopoDS_Shape solid = frustum(outer, n, length, grow);
  if (!solid.IsNull()) {
    for (TopExp_Explorer w(face, TopAbs_WIRE); w.More() && !solid.IsNull(); w.Next()) {
      if (w.Current().IsSame(outer)) continue;
      const TopoDS_Shape hole = frustum(TopoDS::Wire(w.Current()), n, length, -grow);
      solid = hole.IsNull() ? TopoDS_Shape() : boolean(BooleanOp::Cut, solid, hole);
    }
    if (!solid.IsNull() && isValid(solid)) return solid;
  }
  // LocOpe_DPrism sweeps along the face normal; flip for negative lengths.
  // Its height runs along the slanted side: divide by cos so the extrude is
  // `length` tall, measured along the profile normal.
  gp_Dir fn = BRepAdaptor_Surface(face).Plane().Axis().Direction();
  if (face.Orientation() == TopAbs_REVERSED) fn.Reverse();
  const bool along = gp_Vec(fn).Dot(n * length) > 0;
  LocOpe_DPrism dp(face, std::abs(length) / std::cos(taper), -taper);
  TopoDS_Shape s = dp.Shape();
  if (!along) {
    gp_Trsf m;
    m.SetMirror(gp_Ax2(BRepAdaptor_Surface(face).Plane().Location(), fn));
    s = BRepBuilderAPI_Transform(s, m, true).Shape();
  }
  return s;
}
}  // namespace

TopoDS_Shape extrudeEx(const std::vector<TopoDS_Shape>& faces, Vec3 dir, double forward, double back, double taper,
                       double startOffset) {
  if (faces.empty()) throw KernelError("nothing to extrude: no profile selected");
  if (!(std::abs(forward + back) > 1e-9)) throw KernelError("extrude distance must not be zero");
  if (back > 0 && forward + back <= 1e-9) throw KernelError("Extrude: the two sides overlap (side 1 goes past side 2)");
  const gp_Vec n = gp_Vec(dir.x, dir.y, dir.z).Normalized();
  TopoDS_Shape result;
  for (const TopoDS_Shape& f : faces) {
    TopoDS_Shape solid = guarded("Extrude", [&]() -> TopoDS_Shape {
      gp_Trsf t;
      t.SetTranslation(n * (startOffset - back));
      const TopoDS_Shape base = BRepBuilderAPI_Transform(f, t, true).Shape();
      const double length = forward + back;
      if (std::abs(taper) > 1e-9) {
        // Two sides: each side tapers away from the profile plane.
        if (back != 0) {
          if (!(forward > 1e-9 && back > 1e-9)) throw KernelError("taper needs both sides to leave the profile plane");
          gp_Trsf t0;
          t0.SetTranslation(n * startOffset);
          const TopoDS_Face at = TopoDS::Face(BRepBuilderAPI_Transform(f, t0, true).Shape());
          const TopoDS_Shape a = taperedPrism(at, n, forward, taper);
          const TopoDS_Shape b2 = taperedPrism(at, n, -back, taper);
          if (!isValid(a) || !isValid(b2)) return TopoDS_Shape();
          return boolean(BooleanOp::Join, a, b2);
        }
        return taperedPrism(TopoDS::Face(base), n, length, taper);
      }
      BRepPrimAPI_MakePrism mk(base, n * length);
      return mk.IsDone() ? mk.Shape() : TopoDS_Shape();
    });
    if (!isValid(solid))
      throw KernelError(std::abs(taper) > 1e-9 ? "Extrude: the taper angle is too steep for this profile and distance"
                                               : "Extrude: could not build a solid from this profile");
    result = result.IsNull() ? solid : boolean(BooleanOp::Join, result, solid);
  }
  return result;
}

namespace {
// One closed wire swept along the path into a solid (rounded at sharp corners).
TopoDS_Shape sweepWire(const TopoDS_Wire& path, const TopoDS_Wire& profile) {
  BRepOffsetAPI_MakePipeShell pipe(path);
  pipe.SetMode(false);   // corrected Frenet
  pipe.SetTransitionMode(BRepBuilderAPI_RoundCorner);
  pipe.Add(profile, false, false);
  pipe.Build();
  if (!pipe.IsDone() || !pipe.MakeSolid()) return {};
  return pipe.Shape();
}
// A profile carried along the path as a loft through copies of it: each copy
// moved with the path's frame (turned the least from one to the next), turned
// about the path by its share of `twist` and scaled about the path.
TopoDS_Shape sweepSections(const TopoDS_Wire& path, const TopoDS_Wire& profile, double twist, double scaleEnd,
                           double distance) {
  BRepAdaptor_CompCurve c(path);
  const double u0 = c.FirstParameter(), u1 = c.FirstParameter() + (c.LastParameter() - c.FirstParameter()) * distance;
  const int n = std::clamp(static_cast<int>(std::ceil(std::abs(twist) / (std::numbers::pi / 12))) + 1, 9, 97);
  BRepOffsetAPI_ThruSections loft(true, false, 1e-6);
  loft.CheckCompatibility(false);
  gp_Pnt p0;
  gp_Vec t0;
  c.D1(u0, p0, t0);
  if (t0.Magnitude() < 1e-12) return {};
  gp_Dir tPrev(t0);
  // A normal for the start frame: any direction square to the tangent.
  gp_Dir nPrev = std::abs(tPrev.Z()) < 0.9 ? tPrev.Crossed(gp::DZ()) : tPrev.Crossed(gp::DX());
  const gp_Ax3 start(p0, tPrev, nPrev);
  for (int i = 0; i < n; ++i) {
    const double s = static_cast<double>(i) / (n - 1);
    const double u = u0 + (u1 - u0) * s;
    gp_Pnt p;
    gp_Vec tv;
    c.D1(u, p, tv);
    if (tv.Magnitude() < 1e-12) continue;
    const gp_Dir t(tv);
    // Turn the previous frame the least way onto the new tangent.
    if (!t.IsParallel(tPrev, 1e-12)) {
      const gp_Dir axis = tPrev.Crossed(t);
      const double ang = tPrev.Angle(t);
      nPrev = nPrev.Rotated(gp_Ax1(gp::Origin(), axis), ang);
    }
    tPrev = t;
    const gp_Ax3 here(p, t, nPrev);
    gp_Trsf move;
    move.SetDisplacement(start, here);
    gp_Trsf turn;
    turn.SetRotation(gp_Ax1(p, t), twist * s);
    gp_Trsf grow;
    grow.SetScale(p, 1 + (scaleEnd - 1) * s);
    const gp_Trsf all = grow * turn * move;
    loft.AddWire(TopoDS::Wire(BRepBuilderAPI_Transform(profile, all, true).Shape()));
  }
  loft.Build();
  if (!loft.IsDone()) return {};
  return loft.Shape();
}

} // namespace

namespace {
// Connected edges as one wire, started at the end nearest `near`.
TopoDS_Wire chainFrom(const std::vector<TopoDS_Shape>& edgesIn, const gp_Pnt& near, const char* what) {
  Handle(TopTools_HSequenceOfShape) edges = new TopTools_HSequenceOfShape;
  for (const auto& e : edgesIn) edges->Append(e);
  Handle(TopTools_HSequenceOfShape) wires;
  ShapeAnalysis_FreeBounds::ConnectEdgesToWires(edges, 1e-6, false, wires);
  if (wires.IsNull() || wires->Length() != 1)
    throw KernelError(std::string("Sweep: the ") + what + " must be one connected chain of curves");
  TopoDS_Wire w = TopoDS::Wire(wires->Value(1));
  TopoDS_Vertex v1, v2;
  TopExp::Vertices(w, v1, v2);
  if (!v1.IsNull() && !v2.IsNull() && near.Distance(BRep_Tool::Pnt(v2)) < near.Distance(BRep_Tool::Pnt(v1)))
    w = TopoDS::Wire(w.Reversed());
  return w;
}
}  // namespace

TopoDS_Shape sweepGuided(const std::vector<TopoDS_Shape>& faces, const std::vector<TopoDS_Shape>& pathEdges,
                         const std::vector<TopoDS_Shape>& railEdges, bool scale) {
  if (faces.empty()) throw KernelError("Sweep: no profile selected");
  if (pathEdges.empty()) throw KernelError("Sweep: the path has no curves");
  if (railEdges.empty()) throw KernelError("Sweep: the guide rail has no curves");
  GProp_GProps g;
  BRepGProp::SurfaceProperties(faces.front(), g);
  const TopoDS_Wire path = chainFrom(pathEdges, g.CentreOfMass(), "path");
  TopoDS_Vertex p1, p2;
  TopExp::Vertices(path, p1, p2);
  const TopoDS_Wire rail = chainFrom(railEdges, p1.IsNull() ? g.CentreOfMass() : BRep_Tool::Pnt(p1), "guide rail");
  auto along = [&](const TopoDS_Wire& w) -> TopoDS_Shape {
    BRepOffsetAPI_MakePipeShell pipe(path);
    pipe.SetMode(rail, true, scale ? BRepFill_ContactOnBorder : BRepFill_NoContact);
    pipe.Add(w, false, false);
    pipe.Build();
    if (!pipe.IsDone() || !pipe.MakeSolid()) return {};
    return pipe.Shape();
  };
  TopoDS_Shape result;
  for (const auto& fs : faces) {
    const TopoDS_Face& f = TopoDS::Face(fs);
    TopoDS_Shape s = guarded("Sweep", [&]() -> TopoDS_Shape {
      const TopoDS_Wire outer = BRepTools::OuterWire(f);
      TopoDS_Shape solid = along(outer);
      if (solid.IsNull())
        throw KernelError(scale ? "Sweep: the profile cannot follow that rail (it must touch the rail where it starts)"
                                : "Sweep: the profile cannot follow that rail");
      for (TopExp_Explorer x(f, TopAbs_WIRE); x.More(); x.Next()) {
        const TopoDS_Wire inner = TopoDS::Wire(x.Current());
        if (inner.IsSame(outer)) continue;
        const TopoDS_Shape hole = along(inner);
        if (hole.IsNull()) throw KernelError("Sweep: a hole in the profile cannot follow the guide rail");
        solid = boolean(BooleanOp::Cut, solid, hole);
      }
      return solid;
    });
    if (!isValid(s)) throw KernelError("Sweep: the result is not a valid solid");
    result = result.IsNull() ? s : boolean(BooleanOp::Join, result, s);
  }
  return result;
}

namespace {
// Path + Guide Rail with Stretch, for one wire: copies of it at stations along
// the path, each turned to face the rail and stretched toward it only.
// `mode`: Stretch scales toward the rail only, Scale both ways across the
// path, None neither (the copies only turn to face the rail).
TopoDS_Shape stretchAlong(const TopoDS_Wire& profile, const TopoDS_Wire& path, const TopoDS_Wire& railW, bool solid,
                          RailScaling mode = RailScaling::Stretch) {
  if (path.Closed() && mode == RailScaling::Stretch) throw KernelError("Sweep: Stretch needs an open path (use Scale on a closed one)");
  BRepAdaptor_CompCurve pc(path), rc(railW);
  // Where the rail crosses the plane square to the path at a point: the rail
  // point (scanned, then halved down) whose offset is square to the tangent.
  const double r0 = rc.FirstParameter(), r1 = rc.LastParameter();
  auto railAt = [&](const gp_Pnt& p, const gp_Vec& t) -> std::optional<gp_Pnt> {
    const int n = 200;
    auto f = [&](double u) { return gp_Vec(p, rc.Value(u)).Dot(t); };
    std::optional<gp_Pnt> best;
    double bestD = 1e300, prev = f(r0);
    for (int i = 1; i <= n; ++i) {
      double a = r0 + (r1 - r0) * (i - 1) / n, b = r0 + (r1 - r0) * i / n, fb = f(b);
      if ((prev <= 0) != (fb <= 0) || std::abs(fb) < 1e-12) {
        double fa = prev;
        for (int k = 0; k < 60; ++k) {
          const double m = (a + b) / 2, fm = f(m);
          if ((fa <= 0) != (fm <= 0)) b = m;
          else a = m, fa = fm;
        }
        const gp_Pnt q = rc.Value((a + b) / 2);
        if (const double d = q.Distance(p); d < bestD) bestD = d, best = q;
      }
      prev = fb;
    }
    return best;
  };
  // Stations along the path, each with its frame: Z the tangent, X toward the rail.
  struct Station { gp_Pnt p; gp_Dir x, y, z; double reach; };
  std::vector<Station> st;
  const int n = 24;
  const double u0 = pc.FirstParameter(), u1 = pc.LastParameter();
  for (int i = 0; i <= n; ++i) {
    const double u = u0 + (u1 - u0) * i / n;
    gp_Pnt p;
    gp_Vec t;
    pc.D1(u, p, t);
    if (t.Magnitude() < 1e-12) throw KernelError("Sweep: the path has a cusp");
    const auto q = railAt(p, t.Normalized());
    if (!q) throw KernelError("Sweep: the guide rail does not run beside the whole path");
    gp_Vec x(p, *q);
    x -= t.Normalized() * x.Dot(t.Normalized());
    if (x.Magnitude() < 1e-7) throw KernelError("Sweep: the guide rail touches the path");
    const gp_Dir z(t), xd(x);
    st.push_back({p, xd, z.Crossed(xd), z, x.Magnitude()});
  }
  // A section: the profile's wire carried from the first frame to station i,
  // stretched along X by how far the rail is there to how far it was.
  auto section = [&](const TopoDS_Wire& w, const Station& s) -> TopoDS_Wire {
    const Station& a = st.front();
    const double k = mode == RailScaling::None ? 1.0 : s.reach / a.reach;
    gp_Mat to(s.x.XYZ() * k, s.y.XYZ() * (mode == RailScaling::Scale ? k : 1.0), s.z.XYZ());   // columns: X, Y, Z
    gp_Mat from(a.x.XYZ(), a.y.XYZ(), a.z.XYZ());
    from.Transpose();                                      // world to the first frame
    gp_Mat m = to.Multiplied(from);
    gp_GTrsf gt;
    gt.SetVectorialPart(m);
    gp_XYZ ap = a.p.XYZ();
    ap.Multiply(m);
    gt.SetTranslationPart(s.p.XYZ() - ap);
    BRepBuilderAPI_GTransform tr(w, gt, true);
    return TopoDS::Wire(tr.Shape());
  };
  auto along = [&](const TopoDS_Wire& w) -> TopoDS_Shape {
    BRepOffsetAPI_ThruSections ts(solid, false, 1e-6);
    ts.CheckCompatibility(false);
    for (const auto& s : st) ts.AddWire(section(w, s));
    ts.Build();
    return ts.IsDone() ? ts.Shape() : TopoDS_Shape();
  };
  return along(profile);
}
}  // namespace

TopoDS_Shape sweepWireAlongRail(const TopoDS_Shape& profile, const std::vector<TopoDS_Shape>& pathEdges,
                                const std::vector<TopoDS_Shape>& railEdges, RailScaling mode, bool solid) {
  if (pathEdges.empty()) throw KernelError("Sweep: the path has no curves");
  if (railEdges.empty()) throw KernelError("Sweep: the guide rail has no curves");
  TopoDS_Wire w;
  if (profile.ShapeType() == TopAbs_WIRE) {
    w = TopoDS::Wire(profile);
  } else {
    BRepBuilderAPI_MakeWire mw;
    for (TopExp_Explorer x(profile, TopAbs_EDGE); x.More(); x.Next()) mw.Add(TopoDS::Edge(x.Current()));
    if (!mw.IsDone()) throw KernelError("Sweep: the profile curves must join end to end");
    w = mw.Wire();
  }
  Bnd_Box bb;
  BRepBndLib::Add(w, bb);
  double x0, y0, z0, x1, y1, z1;
  bb.Get(x0, y0, z0, x1, y1, z1);
  const TopoDS_Wire path = chainFrom(pathEdges, gp_Pnt((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2), "path");
  TopoDS_Vertex p1, p2;
  TopExp::Vertices(path, p1, p2);
  const TopoDS_Wire rail = chainFrom(railEdges, BRep_Tool::Pnt(p1), "guide rail");
  // Stretch, and any open profile (the pipe sweep needs a plane for the
  // profile, which a straight or open curve does not give): copies along the path.
  if (mode == RailScaling::Stretch || !solid) {
    if (path.Closed()) throw KernelError("Sweep: a guide rail sweep of open curves needs an open path");
    TopoDS_Shape r = stretchAlong(w, path, rail, solid, mode);
    if (r.IsNull()) throw KernelError("Sweep: the profile cannot stretch along that rail");
    return r;
  }
  BRepOffsetAPI_MakePipeShell pipe(path);
  pipe.SetMode(rail, true, mode == RailScaling::Scale ? BRepFill_ContactOnBorder : BRepFill_NoContact);
  pipe.Add(w, false, false);
  pipe.Build();
  if (!pipe.IsDone() || (solid && !pipe.MakeSolid()))
    throw KernelError(mode == RailScaling::Scale ? "Sweep: the profile cannot follow that rail (it must touch the rail where it starts)"
                                                 : "Sweep: the profile cannot follow that rail");
  return pipe.Shape();
}

TopoDS_Shape sweepStretched(const std::vector<TopoDS_Shape>& faces, const std::vector<TopoDS_Shape>& pathEdges,
                            const std::vector<TopoDS_Shape>& railEdges) {
  if (faces.empty()) throw KernelError("Sweep: no profile selected");
  if (pathEdges.empty()) throw KernelError("Sweep: the path has no curves");
  if (railEdges.empty()) throw KernelError("Sweep: the guide rail has no curves");
  GProp_GProps g;
  BRepGProp::SurfaceProperties(faces.front(), g);
  const TopoDS_Wire path = chainFrom(pathEdges, g.CentreOfMass(), "path");
  TopoDS_Vertex p1, p2;
  TopExp::Vertices(path, p1, p2);
  const TopoDS_Wire railW = chainFrom(railEdges, BRep_Tool::Pnt(p1), "guide rail");
  auto along = [&](const TopoDS_Wire& w) { return stretchAlong(w, path, railW, true); };
  TopoDS_Shape result;
  for (const auto& fs : faces) {
    const TopoDS_Face& f = TopoDS::Face(fs);
    TopoDS_Shape s = guarded("Sweep", [&]() -> TopoDS_Shape {
      const TopoDS_Wire outer = BRepTools::OuterWire(f);
      TopoDS_Shape solid = along(outer);
      if (solid.IsNull()) throw KernelError("Sweep: the profile cannot stretch along that rail");
      for (TopExp_Explorer x(f, TopAbs_WIRE); x.More(); x.Next()) {
        const TopoDS_Wire inner = TopoDS::Wire(x.Current());
        if (inner.IsSame(outer)) continue;
        const TopoDS_Shape hole = along(inner);
        if (hole.IsNull()) throw KernelError("Sweep: a hole in the profile cannot stretch along the guide rail");
        solid = boolean(BooleanOp::Cut, solid, hole);
      }
      return solid;
    });
    if (!isValid(s)) throw KernelError("Sweep: the result is not a valid solid");
    result = result.IsNull() ? s : boolean(BooleanOp::Join, result, s);
  }
  return result;
}

TopoDS_Shape sweep(const std::vector<TopoDS_Shape>& faces, const std::vector<TopoDS_Shape>& pathEdges, double twist,
                   double taper, double distance) {
  if (faces.empty()) throw KernelError("Sweep: no profile selected");
  if (pathEdges.empty()) throw KernelError("Sweep: the path has no curves");
  Handle(TopTools_HSequenceOfShape) edges = new TopTools_HSequenceOfShape;
  for (const auto& e : pathEdges) edges->Append(e);
  Handle(TopTools_HSequenceOfShape) wires;
  ShapeAnalysis_FreeBounds::ConnectEdgesToWires(edges, 1e-6, false, wires);
  if (wires.IsNull() || wires->Length() != 1) throw KernelError("Sweep: the path must be one connected chain of curves");
  TopoDS_Wire path = TopoDS::Wire(wires->Value(1));
  // Start the path at the end nearest the first profile.
  {
    TopoDS_Vertex v1, v2;
    TopExp::Vertices(path, v1, v2);
    if (!v1.IsNull() && !v2.IsNull()) {
      GProp_GProps g;
      BRepGProp::SurfaceProperties(faces.front(), g);
      const gp_Pnt c = g.CentreOfMass();
      if (c.Distance(BRep_Tool::Pnt(v2)) < c.Distance(BRep_Tool::Pnt(v1))) path = TopoDS::Wire(path.Reversed());
    }
  }
  if (distance <= 1e-9 || distance > 1 + 1e-9) throw KernelError("Sweep: the distance must be more than 0 and at most 1");
  // A profile partway along the path (its middle on the path, away from
  // both ends): swept both ways from there, along the path's two parts.
  if (std::abs(twist) < 1e-12 && std::abs(taper) < 1e-12 && distance > 1 - 1e-12) {
    GProp_GProps g;
    BRepGProp::SurfaceProperties(faces.front(), g);
    const gp_Pnt c = g.CentreOfMass();
    TopoDS_Vertex v1, v2;
    TopExp::Vertices(path, v1, v2);
    const double tol = 1e-5;
    if (!v1.IsNull() && !v2.IsNull() && c.Distance(BRep_Tool::Pnt(v1)) > tol && c.Distance(BRep_Tool::Pnt(v2)) > tol) {
      // The edge and parameter where the path passes through the middle.
      std::vector<TopoDS_Edge> es;
      for (BRepTools_WireExplorer x(path); x.More(); x.Next()) es.push_back(x.Current());
      int hit = -1;
      double at = 0;
      for (size_t i = 0; i < es.size() && hit < 0; ++i) {
        double f0, f1;
        const Handle(Geom_Curve) cu = BRep_Tool::Curve(es[i], f0, f1);
        if (cu.IsNull()) continue;
        GeomAPI_ProjectPointOnCurve pr(c, cu, f0, f1);
        if (pr.NbPoints() > 0 && pr.LowerDistance() < tol) {
          const double t = pr.LowerDistanceParameter();
          if (t > f0 + 1e-9 && t < f1 - 1e-9) hit = static_cast<int>(i), at = t;
        }
      }
      if (hit >= 0) {
        double f0, f1;
        const Handle(Geom_Curve) cu = BRep_Tool::Curve(es[hit], f0, f1);
        const bool rev = es[hit].Orientation() == TopAbs_REVERSED;
        TopoDS_Edge a = BRepBuilderAPI_MakeEdge(cu, f0, at).Edge(), b = BRepBuilderAPI_MakeEdge(cu, at, f1).Edge();
        if (rev) std::swap(a, b), a.Reverse(), b.Reverse();
        BRepBuilderAPI_MakeWire before, after;
        for (int i = 0; i < hit; ++i) before.Add(es[i]);
        before.Add(a);
        after.Add(b);
        for (size_t i = hit + 1; i < es.size(); ++i) after.Add(es[i]);
        if (before.IsDone() && after.IsDone()) {
          const TopoDS_Wire back = TopoDS::Wire(before.Wire().Reversed()), ahead = after.Wire();
          TopoDS_Shape result;
          for (const auto& fs : faces) {
            const TopoDS_Face& f = TopoDS::Face(fs);
            TopoDS_Shape s = guarded("Sweep", [&]() -> TopoDS_Shape {
              TopoDS_Shape both;
              for (const TopoDS_Wire& w : {ahead, back}) {
                const TopoDS_Wire outer = BRepTools::OuterWire(f);
                TopoDS_Shape solid = sweepWire(w, outer);
                if (solid.IsNull()) return solid;
                for (TopExp_Explorer x(f, TopAbs_WIRE); x.More(); x.Next()) {
                  const TopoDS_Wire inner = TopoDS::Wire(x.Current());
                  if (inner.IsSame(outer)) continue;
                  const TopoDS_Shape hole = sweepWire(w, inner);
                  if (!hole.IsNull()) solid = boolean(BooleanOp::Cut, solid, hole);
                }
                both = both.IsNull() ? solid : boolean(BooleanOp::Join, both, solid);
              }
              return both;
            });
            if (!isValid(s)) throw KernelError("Sweep: the result is not a valid solid");
            result = result.IsNull() ? s : boolean(BooleanOp::Join, result, s);
          }
          return result;
        }
      }
    }
  }
  if (std::abs(taper) >= std::numbers::pi / 2 - 1e-6) throw KernelError("Sweep: the taper angle must be under 90 deg");
  const bool plain = std::abs(twist) < 1e-12 && std::abs(taper) < 1e-12 && distance > 1 - 1e-12;
  double pathLength = 0;
  if (!plain) {
    GProp_GProps g;
    BRepGProp::LinearProperties(path, g);
    pathLength = g.Mass() * distance;
  }
  TopoDS_Shape result;
  for (const auto& fs : faces) {
    const TopoDS_Face& f = TopoDS::Face(fs);
    // Taper: the outline moves out by length * tan(angle) by the end; as a
    // scale about the path, using the profile's equivalent radius.
    double scaleEnd = 1;
    if (std::abs(taper) > 1e-12) {
      GProp_GProps g;
      BRepGProp::SurfaceProperties(f, g);
      const double r = std::sqrt(std::abs(g.Mass()) / std::numbers::pi);
      scaleEnd = 1 + pathLength * std::tan(taper) / std::max(r, 1e-9);
      if (scaleEnd <= 0.01) throw KernelError("Sweep: the taper closes the profile before the end of the path");
    }
    auto one = [&](const TopoDS_Wire& w) {
      return plain ? sweepWire(path, w) : sweepSections(path, w, twist, scaleEnd, distance);
    };
    TopoDS_Shape s = guarded("Sweep", [&]() -> TopoDS_Shape {
      const TopoDS_Wire outer = BRepTools::OuterWire(f);
      TopoDS_Shape solid = one(outer);
      if (solid.IsNull()) return solid;
      // Holes in the profile are swept too and taken away.
      for (TopExp_Explorer w(f, TopAbs_WIRE); w.More(); w.Next()) {
        const TopoDS_Wire inner = TopoDS::Wire(w.Current());
        if (inner.IsSame(outer)) continue;
        const TopoDS_Shape hole = one(inner);
        if (!hole.IsNull()) solid = boolean(BooleanOp::Cut, solid, hole);
      }
      return solid;
    });
    if (!isValid(s)) throw KernelError("Sweep: the result is not a valid solid (is the profile at the start of the path?)");
    result = result.IsNull() ? s : boolean(BooleanOp::Join, result, s);
  }
  return result;
}

TopoDS_Shape extrudeToBody(const std::vector<TopoDS_Shape>& faces, Vec3 dirv, const TopoDS_Shape& body) {
  if (faces.empty()) throw KernelError("Extrude: no profile");
  const gp_Dir dir(dirv.x, dirv.y, dirv.z);
  Bnd_Box box;
  BRepBndLib::Add(body, box);
  for (const auto& f : faces) BRepBndLib::Add(f, box);
  const double reach = 2 * std::sqrt(box.SquareExtent()) + 1;
  TopoDS_Compound prisms;
  BRep_Builder bb;
  bb.MakeCompound(prisms);
  double full = 0;
  std::vector<gp_Pnt> probes;
  for (const auto& f : faces) {
    const TopoDS_Shape p = BRepPrimAPI_MakePrism(f, gp_Vec(dir) * reach).Shape();
    bb.Add(prisms, p);
    GProp_GProps g;
    BRepGProp::VolumeProperties(p, g);
    full += g.Mass();
    // A point inside the profile (centre of its largest mesh triangle), a hair along.
    BRepMesh_IncrementalMesh mesh(f, 0.01, false, 0.5, false);
    TopLoc_Location loc;
    const Handle(Poly_Triangulation) tri = BRep_Tool::Triangulation(TopoDS::Face(f), loc);
    if (tri.IsNull()) continue;
    double best = -1;
    gp_Pnt c;
    for (int t = 1; t <= tri->NbTriangles(); ++t) {
      int a, b2, d;
      tri->Triangle(t).Get(a, b2, d);
      const gp_Pnt A = tri->Node(a).Transformed(loc), B = tri->Node(b2).Transformed(loc), D = tri->Node(d).Transformed(loc);
      const double area = gp_Vec(A, B).Crossed(gp_Vec(A, D)).Magnitude();
      if (area > best) best = area, c = gp_Pnt((A.XYZ() + B.XYZ() + D.XYZ()) / 3);
    }
    probes.push_back(c.Translated(gp_Vec(dir) * 1e-4));
  }
  BRepAlgoAPI_Cut cut(prisms, body);
  if (!cut.IsDone()) throw KernelError("Extrude: could not run up to that body");
  TopTools_ListOfShape keep;
  double kept = 0;
  for (TopExp_Explorer x(cut.Shape(), TopAbs_SOLID); x.More(); x.Next()) {
    bool hit = false;
    for (const auto& p : probes) {
      BRepClass3d_SolidClassifier cls(x.Current(), p, 1e-6);
      hit = hit || cls.State() == TopAbs_IN;
    }
    if (!hit) continue;
    keep.Append(x.Current());
    GProp_GProps g;
    BRepGProp::VolumeProperties(x.Current(), g);
    kept += g.Mass();
  }
  if (keep.IsEmpty()) throw KernelError("Extrude: the profile starts inside that body");
  if (kept > full * (1 - 1e-9)) throw KernelError("Extrude: the profile does not reach that body in that direction");
  TopoDS_Compound out;
  bb.MakeCompound(out);
  for (const auto& s2 : keep) bb.Add(out, s2);
  return out;
}

TopoDS_Shape extrudeToPlane(const std::vector<TopoDS_Shape>& faces, Vec3 dirV, Vec3 originV, Vec3 normalV) {
  if (faces.empty()) throw KernelError("Extrude: no profile selected");
  gp_Dir dir(dirV.x, dirV.y, dirV.z);
  const gp_Pnt p0(originV.x, originV.y, originV.z);
  const gp_Dir np(normalV.x, normalV.y, normalV.z);
  GProp_GProps g;
  for (const auto& f : faces) {
    GProp_GProps one;
    BRepGProp::SurfaceProperties(f, one);
    g.Add(one);
  }
  const gp_Pnt c = g.CentreOfMass();
  const double along = gp_Vec(dir).Dot(gp_Vec(np));
  if (std::abs(along) < 1e-9) throw KernelError("Extrude: the object is parallel to the extrude direction");
  double t = gp_Vec(c, p0).Dot(gp_Vec(np)) / along;   // distance along dir to the plane
  if (std::abs(t) < 1e-9) throw KernelError("Extrude: the profile already lies on that object");
  if (t < 0) {
    dir.Reverse();
    t = -t;
  }
  Bnd_Box box;
  for (const auto& f : faces) BRepBndLib::Add(f, box);
  double x0, y0, z0, x1, y1, z1;
  box.Get(x0, y0, z0, x1, y1, z1);
  const double reach = t + 2 * std::hypot(x1 - x0, y1 - y0, z1 - z0) + 1.0;
  TopoDS_Shape result = guarded("Extrude", [&]() -> TopoDS_Shape {
    const TopoDS_Shape prism = extrudeEx(faces, {dir.X(), dir.Y(), dir.Z()}, reach, 0, 0, 0);
    // Keep what lies on the profile's side of the plane.
    const double big = reach * 4 + 10;
    const TopoDS_Face cutter = BRepBuilderAPI_MakeFace(gp_Pln(p0, np), -big, big, -big, big).Face();
    const TopoDS_Solid half = BRepPrimAPI_MakeHalfSpace(cutter, c).Solid();
    return boolean(BooleanOp::Intersect, prism, half);
  });
  if (!isValid(result)) throw KernelError("Extrude: could not reach that object");
  return result;
}

namespace {
// A closed section wire centred at p, in the plane normal to t; `u` (in that
// plane) is where a square's side faces and a triangle's tip points.
TopoDS_Wire sectionWire(Section section, double size, const gp_Pnt& p, const gp_Dir& t, const gp_Dir& u) {
  const gp_Dir v = t.Crossed(u);
  if (section == Section::Circular)
    return BRepBuilderAPI_MakeWire(BRepBuilderAPI_MakeEdge(gp_Circ(gp_Ax2(p, t, u), size / 2)).Edge()).Wire();
  BRepBuilderAPI_MakePolygon poly;
  if (section == Section::Square) {
    const double h = size / 2;
    for (auto [a, b] : {std::pair{h, h}, {-h, h}, {-h, -h}, {h, -h}})
      poly.Add(p.Translated(gp_Vec(u) * a + gp_Vec(v) * b));
  } else {
    // Equilateral triangle of side `size`, tip along u.
    const double r = size / std::sqrt(3.0);
    for (int k = 0; k < 3; ++k) {
      const double ang = 2 * 3.14159265358979323846 * k / 3;
      poly.Add(p.Translated(gp_Vec(u) * (r * std::cos(ang)) + gp_Vec(v) * (r * std::sin(ang))));
    }
  }
  poly.Close();
  return poly.Wire();
}

gp_Dir anyPerpendicular(const gp_Dir& t) {
  const gp_Vec a = std::abs(t.Z()) < 0.9 ? gp_Vec(0, 0, 1) : gp_Vec(1, 0, 0);
  return gp_Dir(gp_Vec(t).Crossed(a));
}

TopoDS_Shape solidSweep(const TopoDS_Wire& path, const TopoDS_Wire& profile, const gp_Dir* binormal) {
  BRepOffsetAPI_MakePipeShell pipe(path);
  if (binormal) pipe.SetMode(*binormal);   // helices: keep the section's orientation about the axis
  else pipe.SetMode(false);
  pipe.SetTransitionMode(BRepBuilderAPI_RoundCorner);
  pipe.Add(profile, false, false);
  pipe.Build();
  if (!pipe.IsDone() || !pipe.MakeSolid()) return {};
  return pipe.Shape();
}
} // namespace

TopoDS_Shape pipe(const std::vector<TopoDS_Shape>& pathEdges, Section section, double size, double wall) {
  if (pathEdges.empty()) throw KernelError("Pipe: the path has no curves");
  if (!(size > 0)) throw KernelError("Pipe: the section size must be greater than zero");
  if (wall > 0 && 2 * wall >= size) throw KernelError("Pipe: the wall is too thick for the section size");
  Handle(TopTools_HSequenceOfShape) edges = new TopTools_HSequenceOfShape;
  for (const auto& e : pathEdges) edges->Append(e);
  Handle(TopTools_HSequenceOfShape) wires;
  ShapeAnalysis_FreeBounds::ConnectEdgesToWires(edges, 1e-6, false, wires);
  if (wires.IsNull() || wires->Length() != 1) throw KernelError("Pipe: the path must be one connected chain of curves");
  const TopoDS_Wire path = TopoDS::Wire(wires->Value(1));
  TopoDS_Shape result = guarded("Pipe", [&]() -> TopoDS_Shape {
    BRepAdaptor_CompCurve c(path);
    gp_Pnt p;
    gp_Vec t;
    c.D1(c.FirstParameter(), p, t);
    if (t.Magnitude() < 1e-12) return {};
    const gp_Dir td(t);
    const gp_Dir u = anyPerpendicular(td);
    TopoDS_Shape solid = solidSweep(path, sectionWire(section, size, p, td, u), nullptr);
    if (solid.IsNull() || wall <= 0) return solid;
    const TopoDS_Shape inner = solidSweep(path, sectionWire(section, size - 2 * wall, p, td, u), nullptr);
    return inner.IsNull() ? TopoDS_Shape() : boolean(BooleanOp::Cut, solid, inner);
  });
  if (!isValid(result)) throw KernelError("Pipe: could not build a valid solid (is the section too big for the path's bends?)");
  return result;
}

TopoDS_Shape coil(Vec3 origin, Vec3 axis, Vec3 xdir, double diameter, double turns, double height, double taper,
                  Section section, double size, int position) {
  if (!(diameter > 0) || !(turns > 0) || !(size > 0)) throw KernelError("Coil: diameter, revolutions and section size must be greater than zero");
  if (!(std::abs(height) > 1e-9)) throw KernelError("Coil: the height must not be zero");
  if (std::abs(taper) >= 1.5) throw KernelError("Coil: the angle must be between -85 and 85 degrees");
  const double pitch = std::abs(height) / turns;
  if (pitch < size * (section == Section::Triangular ? 0.866 : 1.0) * 1.0001)
    throw KernelError("Coil: the turns would overlap; make the pitch larger than the section size");
  double r = diameter / 2 + (position == 1 ? -size / 2 : position == 2 ? size / 2 : 0.0);
  if (r <= size / 2) throw KernelError("Coil: the diameter is too small for the section");
  TopoDS_Shape result = guarded("Coil", [&]() -> TopoDS_Shape {
    const gp_Dir z(axis.x, axis.y, axis.z);
    gp_Vec xv(xdir.x, xdir.y, xdir.z);
    xv -= gp_Vec(z) * xv.Dot(gp_Vec(z));
    const gp_Ax3 frame(gp_Pnt(origin.x, origin.y, origin.z), z, gp_Dir(xv));
    // The helix as a straight 2D line on a cylinder (or cone, when tapered).
    Handle(Geom_Surface) surf;
    double vLen = height;
    if (std::abs(taper) > 1e-9) {
      surf = new Geom_ConicalSurface(frame, taper, r);
      vLen = height / std::cos(taper);
    } else {
      surf = new Geom_CylindricalSurface(frame, r);
    }
    const gp_Vec2d d(2 * 3.14159265358979323846 * turns, vLen);
    Handle(Geom2d_Line) line = new Geom2d_Line(gp_Pnt2d(0, 0), gp_Dir2d(d));
    TopoDS_Edge helix = BRepBuilderAPI_MakeEdge(line, surf, 0.0, d.Magnitude()).Edge();
    BRepLib::BuildCurves3d(helix);
    const TopoDS_Wire path = BRepBuilderAPI_MakeWire(helix).Wire();
    BRepAdaptor_Curve c(helix);
    gp_Pnt p;
    gp_Vec t;
    c.D1(c.FirstParameter(), p, t);
    gp_Vec radial(frame.Location(), p);
    radial -= gp_Vec(z) * radial.Dot(gp_Vec(z));
    gp_Vec u = radial - t.Normalized() * radial.Dot(t.Normalized());
    if (u.Magnitude() < 1e-12) u = gp_Vec(anyPerpendicular(gp_Dir(t)));
    return solidSweep(path, sectionWire(section, size, p, gp_Dir(t), gp_Dir(u)), &z);
  });
  if (!isValid(result)) throw KernelError("Coil: could not build a valid solid from these values");
  return result;
}

namespace {
// A loft from a straight-sided polygon to a circle on its axis, built exactly: the circle
// is split at the directions of the polygon's corners (seen from the
// polygon's centre) and each side is ruled onto its arc,
//   S(u, t) = (1 - t) L(u) + t C(u),
// with L the side (linear in u) and C the arc as a rational quadratic Bezier
// (weights 1, cos(D/2), 1). Written over C's weight function W(u) both rows
// are degree 3 with the same weights, so each side is one exact rational
// Bezier patch. Returns a null shape when the sections are not of this kind.
TopoDS_Shape polygonToCircleLoft(const TopoDS_Wire& poly, const TopoDS_Edge& circleEdge) {
  BRepAdaptor_Curve cc(circleEdge);
  if (cc.GetType() != GeomAbs_Circle || !BRep_Tool::IsClosed(circleEdge)) return {};
  const gp_Circ circ = cc.Circle();
  const gp_Dir n = circ.Axis().Direction();
  std::vector<gp_Pnt> corners;
  for (BRepTools_WireExplorer x(poly); x.More(); x.Next()) {
    BRepAdaptor_Curve c(x.Current());
    if (c.GetType() != GeomAbs_Line) return {};
    corners.push_back(BRep_Tool::Pnt(x.CurrentVertex()));
  }
  const size_t N = corners.size();
  if (N < 3) return {};
  gp_XYZ g(0, 0, 0);
  for (const auto& p : corners) g += p.XYZ();
  g /= static_cast<double>(N);
  // The polygon must lie in a plane parallel to the circle, centred on the
  // circle's axis: only then do the corner directions, seen from the common
  // centre, say where the circle splits. Offset circles use the general loft.
  for (const auto& p : corners)
    if (std::abs(gp_Vec(gp_Pnt(g), p).Dot(gp_Vec(n))) > 1e-7) return {};
  {
    gp_Vec off(circ.Location(), gp_Pnt(g));
    off -= gp_Vec(n) * off.Dot(gp_Vec(n));
    if (off.Magnitude() > 1e-7) return {};
  }
  const gp_Dir xd = circ.XAxis().Direction(), yd = circ.YAxis().Direction();
  std::vector<double> ang(N);
  for (size_t i = 0; i < N; ++i) {
    const gp_Vec d(gp_Pnt(g), corners[i]);
    ang[i] = std::atan2(d.Dot(gp_Vec(yd)), d.Dot(gp_Vec(xd)));
  }
  // Corners must go round the same way as the circle; reverse them if not.
  double turn = 0;
  for (size_t i = 0; i < N; ++i) {
    double dA = ang[(i + 1) % N] - ang[i];
    while (dA <= -M_PI) dA += 2 * M_PI;
    while (dA > M_PI) dA -= 2 * M_PI;
    turn += dA;
  }
  if (turn < 0) {
    std::reverse(corners.begin(), corners.end());
    std::reverse(ang.begin(), ang.end());
  }
  const double r = circ.Radius();
  const gp_Pnt c = circ.Location();
  auto onCircle = [&](double a) { return c.Translated(gp_Vec(xd) * (r * std::cos(a)) + gp_Vec(yd) * (r * std::sin(a))); };
  BRepBuilderAPI_Sewing sew(1e-6);
  BRepBuilderAPI_MakeWire top;
  for (size_t i = 0; i < N; ++i) {
    const double a0 = ang[i];
    double D = ang[(i + 1) % N] - a0;
    while (D <= 0) D += 2 * M_PI;
    if (D >= M_PI - 1e-9) return {};   // one rational quadratic arc spans less than half a turn
    const double w = std::cos(D / 2);
    const gp_Pnt Q0 = onCircle(a0), Q2 = onCircle(a0 + D);
    const gp_Pnt Q1 = c.Translated((gp_Vec(xd) * std::cos(a0 + D / 2) + gp_Vec(yd) * std::sin(a0 + D / 2)) * (r / w));
    const gp_Pnt A = corners[i], B = corners[(i + 1) % N];
    // Degree-3 weights (W elevated) and homogeneous rows.
    const double om[4] = {1, (1 + 2 * w) / 3, (2 * w + 1) / 3, 1};
    const gp_XYZ h0[4] = {A.XYZ(), (A.XYZ() * (2 * w) + B.XYZ()) / 3, (A.XYZ() + B.XYZ() * (2 * w)) / 3, B.XYZ()};
    const gp_XYZ h1[4] = {Q0.XYZ(), (Q0.XYZ() + Q1.XYZ() * (2 * w)) / 3, (Q1.XYZ() * (2 * w) + Q2.XYZ()) / 3, Q2.XYZ()};
    TColgp_Array2OfPnt poles(1, 4, 1, 2);
    TColStd_Array2OfReal weights(1, 4, 1, 2);
    for (int k = 0; k < 4; ++k) {
      poles(k + 1, 1) = gp_Pnt(h0[k] / om[k]);
      poles(k + 1, 2) = gp_Pnt(h1[k] / om[k]);
      weights(k + 1, 1) = weights(k + 1, 2) = om[k];
    }
    Handle(Geom_BezierSurface) patch = new Geom_BezierSurface(poles, weights);
    BRepBuilderAPI_MakeFace side(patch, 1e-7);
    if (!side.IsDone()) return {};
    sew.Add(side.Face());
    // The same arc as an edge of the top face.
    TColgp_Array1OfPnt ap(1, 3);
    TColStd_Array1OfReal aw(1, 3);
    ap(1) = Q0, ap(2) = Q1, ap(3) = Q2;
    aw(1) = 1, aw(2) = w, aw(3) = 1;
    top.Add(BRepBuilderAPI_MakeEdge(Handle(Geom_BezierCurve)(new Geom_BezierCurve(ap, aw))).Edge());
  }
  if (!top.IsDone()) return {};
  sew.Add(BRepBuilderAPI_MakeFace(poly, true).Face());
  sew.Add(BRepBuilderAPI_MakeFace(top.Wire(), true).Face());
  sew.Perform();
  TopoDS_Shell shell;
  for (TopExp_Explorer x(sew.SewedShape(), TopAbs_SHELL); x.More(); x.Next()) shell = TopoDS::Shell(x.Current());
  if (shell.IsNull()) return {};
  BRepBuilderAPI_MakeSolid ms(shell);
  if (!ms.IsDone()) return {};
  Handle(ShapeFix_Solid) fix = new ShapeFix_Solid(ms.Solid());
  fix->Perform();
  const TopoDS_Shape solid = fix->Solid();
  if (!isValid(solid) || massProperties(solid).volume <= 0) return {};
  return solid;
}
} // namespace

TopoDS_Shape loftAlong(const std::vector<TopoDS_Shape>& sections, const std::vector<TopoDS_Shape>& pathEdges) {
  if (sections.size() < 2) throw KernelError("Loft: pick at least two profiles");
  if (pathEdges.empty()) throw KernelError("Loft: the centre line has no curves");
  Handle(TopTools_HSequenceOfShape) edges = new TopTools_HSequenceOfShape;
  for (const auto& e : pathEdges) edges->Append(e);
  Handle(TopTools_HSequenceOfShape) wires;
  ShapeAnalysis_FreeBounds::ConnectEdgesToWires(edges, 1e-6, false, wires);
  if (wires.IsNull() || wires->Length() != 1) throw KernelError("Loft: the centre line must be one connected chain of curves");
  TopoDS_Wire path = TopoDS::Wire(wires->Value(1));
  for (const auto& s : sections)
    if (s.ShapeType() != TopAbs_FACE) throw KernelError("Loft: with a centre line every profile must be a closed shape");
  // Start the centre line at the end nearest the first profile.
  {
    TopoDS_Vertex v1, v2;
    TopExp::Vertices(path, v1, v2);
    if (!v1.IsNull() && !v2.IsNull()) {
      GProp_GProps g;
      BRepGProp::SurfaceProperties(sections.front(), g);
      const gp_Pnt c = g.CentreOfMass();
      if (c.Distance(BRep_Tool::Pnt(v2)) < c.Distance(BRep_Tool::Pnt(v1))) path = TopoDS::Wire(path.Reversed());
    }
  }
  TopoDS_Shape r = guarded("Loft", [&]() -> TopoDS_Shape {
    BRepOffsetAPI_MakePipeShell pipe(path);
    pipe.SetMode(false);   // corrected Frenet
    for (const auto& s : sections) pipe.Add(BRepTools::OuterWire(TopoDS::Face(s)), false, false);
    pipe.Build();
    if (!pipe.IsDone() || !pipe.MakeSolid()) return {};
    return pipe.Shape();
  });
  if (!isValid(r)) throw KernelError("Loft: the profiles could not be carried along the centre line (do they sit on it, in order?)");
  return r;
}

namespace {
// `n` points evenly along a closed wire (not repeating the first).
std::vector<gp_Pnt> resample(const TopoDS_Wire& w, int n) {
  BRepAdaptor_CompCurve c(w);
  GCPnts_UniformAbscissa u(c, n + 1);
  std::vector<gp_Pnt> out;
  if (!u.IsDone()) return out;
  for (int i = 1; i <= u.NbPoints() && static_cast<int>(out.size()) < n; ++i) out.push_back(c.Value(u.Parameter(i)));
  return out;
}
gp_Pnt centre(const std::vector<gp_Pnt>& pts) {
  gp_XYZ s(0, 0, 0);
  for (const auto& p : pts) s += p.XYZ();
  return gp_Pnt(s / static_cast<double>(pts.size()));
}
}  // namespace

TopoDS_Shape loftRails(const TopoDS_Shape& first, const TopoDS_Shape& last,
                       const std::vector<std::vector<TopoDS_Shape>>& railEdges) {
  if (first.ShapeType() != TopAbs_FACE || last.ShapeType() != TopAbs_FACE)
    throw KernelError("Loft: with rails both profiles must be closed shapes");
  if (railEdges.empty() || railEdges.size() > 2) throw KernelError("Loft: one or two rails");
  const TopoDS_Wire w0 = BRepTools::OuterWire(TopoDS::Face(first)), w1 = BRepTools::OuterWire(TopoDS::Face(last));
  const int n = 96;
  std::vector<gp_Pnt> p0 = resample(w0, n), p1 = resample(w1, n);
  if (static_cast<int>(p0.size()) != n || static_cast<int>(p1.size()) != n) throw KernelError("Loft: a profile is too small");
  const gp_Pnt c0 = centre(p0), c1 = centre(p1);
  // Line the second profile's points up with the first's: the same way
  // round, starting at the point most like the first's start.
  {
    auto cost = [&](const std::vector<gp_Pnt>& q, int shift) {
      double s = 0;
      for (int i = 0; i < n; i += 4)
        s += (p0[i].XYZ() - c0.XYZ()).Subtracted(q[(i + shift) % n].XYZ() - c1.XYZ()).SquareModulus();
      return s;
    };
    std::vector<gp_Pnt> rev(p1.rbegin(), p1.rend());
    double best = 1e300;
    std::vector<gp_Pnt> pick;
    for (const auto* q : {&p1, &rev})
      for (int sh = 0; sh < n; ++sh)
        if (const double c = cost(*q, sh); c < best) {
          best = c;
          pick.resize(n);
          for (int i = 0; i < n; ++i) pick[i] = (*q)[(i + sh) % n];
        }
    p1 = pick;
  }
  // The rails, each from the first profile to the second.
  std::vector<TopoDS_Wire> rails;
  for (const auto& edgesIn : railEdges) rails.push_back(chainFrom(edgesIn, c0, "rail"));
  // Where each rail meets the profiles: the index of the nearest point.
  std::vector<int> touch;
  std::vector<BRepAdaptor_CompCurve> curves;
  for (const auto& r : rails) {
    curves.emplace_back(r);
    const gp_Pnt a = curves.back().Value(curves.back().FirstParameter());
    int bi = 0;
    for (int i = 1; i < n; ++i)
      if (p0[i].Distance(a) < p0[bi].Distance(a)) bi = i;
    touch.push_back(bi);
    // It must run from the first profile to the second (its ends on them).
    Bnd_Box bb;
    BRepBndLib::Add(w0, bb);
    BRepBndLib::Add(w1, bb);
    const double tol = std::max(1e-4, 0.01 * std::sqrt(bb.SquareExtent()));
    const gp_Pnt b = curves.back().Value(curves.back().LastParameter());
    auto off = [](const gp_Pnt& p, const TopoDS_Wire& w) {
      BRepExtrema_DistShapeShape d(BRepBuilderAPI_MakeVertex(p).Vertex(), w);
      return d.IsDone() ? d.Value() : 1e300;
    };
    if (off(a, w0) > tol || off(b, w1) > tol)
      throw KernelError("Loft: each rail must run from the first profile to the second (its ends on them)");
  }
  auto railAt = [&](size_t k, double t) {
    BRepAdaptor_CompCurve& c = curves[k];
    const double len = GCPnts_AbscissaPoint::Length(c);
    GCPnts_AbscissaPoint ap(c, t * len, c.FirstParameter());
    return c.Value(ap.IsDone() ? ap.Parameter() : c.FirstParameter() + t * (c.LastParameter() - c.FirstParameter()));
  };
  TopoDS_Shape r = guarded("Loft", [&]() -> TopoDS_Shape {
    BRepOffsetAPI_ThruSections ts(true, false, 1e-6);
    ts.CheckCompatibility(true);
    ts.AddWire(w0);
    const int steps = 12;
    for (int k = 1; k < steps; ++k) {
      const double t = static_cast<double>(k) / steps;
      std::vector<gp_Pnt> q(n);
      for (int i = 0; i < n; ++i) q[i] = gp_Pnt(p0[i].XYZ() * (1 - t) + p1[i].XYZ() * t);
      const gp_Pnt m = centre(q);
      if (rails.size() == 1) {
        // Scaled about its middle, so its rail point lands on the rail.
        const gp_Pnt want = railAt(0, t);
        const double have = m.Distance(q[touch[0]]);
        if (have > 1e-9) {
          const double s = m.Distance(want) / have;
          for (auto& p : q) p = gp_Pnt(m.XYZ() + (p.XYZ() - m.XYZ()) * s);
        }
      } else {
        // Stretched along the line between its two rail points, its middle on the rails' middle.
        const gp_Pnt a = q[touch[0]], b = q[touch[1]], ra = railAt(0, t), rb = railAt(1, t);
        const gp_Vec ab(a, b);
        if (ab.Magnitude() > 1e-9) {
          const gp_Dir u(ab);
          const double s = ra.Distance(rb) / ab.Magnitude();
          const gp_XYZ mid = (a.XYZ() + b.XYZ()) / 2, rmid = (ra.XYZ() + rb.XYZ()) / 2;
          for (auto& p : q) {
            const gp_XYZ d = p.XYZ() - mid;
            const double along = d.Dot(u.XYZ());
            p = gp_Pnt(rmid + d + u.XYZ() * (along * (s - 1)));
          }
        }
      }
      Handle(TColgp_HArray1OfPnt) arr = new TColgp_HArray1OfPnt(1, n);
      for (int i = 0; i < n; ++i) arr->SetValue(i + 1, q[i]);
      GeomAPI_Interpolate fit(arr, true, 1e-7);
      fit.Perform();
      if (!fit.IsDone()) return {};
      ts.AddWire(BRepBuilderAPI_MakeWire(BRepBuilderAPI_MakeEdge(fit.Curve()).Edge()).Wire());
    }
    ts.AddWire(w1);
    ts.Build();
    return ts.IsDone() ? ts.Shape() : TopoDS_Shape();
  });
  if (!isValid(r)) throw KernelError("Loft: the profiles could not follow the rails (do the rails run from one profile to the other?)");
  return r;
}

TopoDS_Shape surfaceLoftRails(const TopoDS_Shape& firstIn, const TopoDS_Shape& lastIn,
                              const std::vector<std::vector<TopoDS_Shape>>& railEdges) {
  if (railEdges.empty() || railEdges.size() > 2) throw KernelError("Loft: one or two rails");
  auto wireOf = [](const TopoDS_Shape& s) -> TopoDS_Wire {
    if (s.ShapeType() == TopAbs_WIRE) return TopoDS::Wire(s);
    if (s.ShapeType() == TopAbs_FACE) return BRepTools::OuterWire(TopoDS::Face(s));
    std::vector<TopoDS_Shape> es;
    for (TopExp_Explorer x(s, TopAbs_EDGE); x.More(); x.Next()) es.push_back(x.Current());
    if (es.empty()) throw KernelError("Loft: a profile has no curves");
    return chainFrom(es, gp_Pnt(0, 0, 0), "profile");
  };
  const TopoDS_Wire w0 = wireOf(firstIn);
  TopoDS_Wire w1 = wireOf(lastIn);
  const bool closed = BRep_Tool::IsClosed(w0);
  if (closed != BRep_Tool::IsClosed(w1)) throw KernelError("Loft: with rails both profiles must be open, or both closed");
  if (closed) {
    // As the solid loft does it, then its side faces alone.
    const TopoDS_Shape solid = loftRails(BRepBuilderAPI_MakeFace(w0, true).Face(), BRepBuilderAPI_MakeFace(w1, true).Face(), railEdges);
    BRepBuilderAPI_Sewing sew(1e-6);
    for (TopExp_Explorer x(solid, TopAbs_FACE); x.More(); x.Next()) {
      BRepAdaptor_Surface su(TopoDS::Face(x.Current()));
      if (su.GetType() == GeomAbs_Plane) continue;   // the end caps
      sew.Add(x.Current());
    }
    sew.Perform();
    return sew.SewedShape();
  }
  const int n = 64;
  auto sample = [&](const TopoDS_Wire& w) {
    BRepAdaptor_CompCurve c(w);
    GCPnts_UniformAbscissa u(c, n);
    std::vector<gp_Pnt> out;
    if (u.IsDone())
      for (int i = 1; i <= u.NbPoints(); ++i) out.push_back(c.Value(u.Parameter(i)));
    return out;
  };
  std::vector<gp_Pnt> p0 = sample(w0), p1 = sample(w1);
  if (static_cast<int>(p0.size()) != n || static_cast<int>(p1.size()) != n) throw KernelError("Loft: a profile is too small");
  // The second curve the same way round as the first.
  if (p0.front().Distance(p1.front()) + p0.back().Distance(p1.back()) >
      p0.front().Distance(p1.back()) + p0.back().Distance(p1.front())) {
    std::reverse(p1.begin(), p1.end());
    w1 = TopoDS::Wire(w1.Reversed());
  }
  const gp_Pnt c0 = centre(p0);
  std::vector<BRepAdaptor_CompCurve> curves;
  std::vector<int> touch;
  for (const auto& edgesIn : railEdges) {
    curves.emplace_back(chainFrom(edgesIn, c0, "rail"));
    const gp_Pnt a = curves.back().Value(curves.back().FirstParameter());
    int bi = 0;
    for (int i = 1; i < n; ++i)
      if (p0[i].Distance(a) < p0[bi].Distance(a)) bi = i;
    touch.push_back(bi);
    // It must run from the first curve to the last: ends on them (within a
    // hundredth of the curves' size), or the steps would be scaled wildly.
    Bnd_Box bb;
    BRepBndLib::Add(w0, bb);
    BRepBndLib::Add(w1, bb);
    const double tol = std::max(1e-4, 0.01 * std::sqrt(bb.SquareExtent()));
    const gp_Pnt b = curves.back().Value(curves.back().LastParameter());
    auto off = [](const gp_Pnt& p, const TopoDS_Wire& w) {
      BRepExtrema_DistShapeShape d(BRepBuilderAPI_MakeVertex(p).Vertex(), w);
      return d.IsDone() ? d.Value() : 1e300;
    };
    if (off(a, w0) > tol || off(b, w1) > tol)
      throw KernelError("Loft: each rail must run from the first curve to the second (its ends on them)");
  }
  if (touch.size() == 2 && touch[0] == touch[1]) throw KernelError("Loft: the two rails start at the same point of the profile");
  auto railAt = [&](size_t k, double t) {
    BRepAdaptor_CompCurve& c = curves[k];
    const double len = GCPnts_AbscissaPoint::Length(c);
    GCPnts_AbscissaPoint ap(c, t * len, c.FirstParameter());
    return c.Value(ap.IsDone() ? ap.Parameter() : c.FirstParameter() + t * (c.LastParameter() - c.FirstParameter()));
  };
  TopoDS_Shape r = guarded("Loft", [&]() -> TopoDS_Shape {
    BRepOffsetAPI_ThruSections ts(false, false, 1e-6);
    ts.CheckCompatibility(false);
    ts.AddWire(w0);
    const int steps = 12;
    for (int k = 1; k < steps; ++k) {
      const double t = static_cast<double>(k) / steps;
      std::vector<gp_Pnt> q(n);
      for (int i = 0; i < n; ++i) q[i] = gp_Pnt(p0[i].XYZ() * (1 - t) + p1[i].XYZ() * t);
      if (curves.size() == 1) {
        // Scaled about its middle so its rail point lands on the rail.
        const gp_Pnt m = centre(q), want = railAt(0, t);
        const double have = m.Distance(q[touch[0]]);
        if (have > 1e-9) {
          const double s = m.Distance(want) / have;
          for (auto& p : q) p = gp_Pnt(m.XYZ() + (p.XYZ() - m.XYZ()) * s);
        }
      } else {
        // Stretched along the line between its two rail points onto the rails.
        const gp_Pnt a = q[touch[0]], b = q[touch[1]], ra = railAt(0, t), rb = railAt(1, t);
        const gp_Vec ab(a, b);
        if (ab.Magnitude() > 1e-9) {
          const gp_Dir u(ab);
          const double s = ra.Distance(rb) / ab.Magnitude();
          const gp_XYZ mid = (a.XYZ() + b.XYZ()) / 2, rmid = (ra.XYZ() + rb.XYZ()) / 2;
          for (auto& p : q) {
            const gp_XYZ d = p.XYZ() - mid;
            p = gp_Pnt(rmid + d + u.XYZ() * (d.Dot(u.XYZ()) * (s - 1)));
          }
        }
      }
      Handle(TColgp_HArray1OfPnt) arr = new TColgp_HArray1OfPnt(1, n);
      for (int i = 0; i < n; ++i) arr->SetValue(i + 1, q[i]);
      GeomAPI_Interpolate fit(arr, false, 1e-7);
      fit.Perform();
      if (!fit.IsDone()) return {};
      ts.AddWire(BRepBuilderAPI_MakeWire(BRepBuilderAPI_MakeEdge(fit.Curve()).Edge()).Wire());
    }
    ts.AddWire(w1);
    ts.Build();
    return ts.IsDone() ? ts.Shape() : TopoDS_Shape();
  });
  if (r.IsNull()) throw KernelError("Loft: the curves could not follow the rails (do the rails run from one curve to the other?)");
  return r;
}

TopoDS_Shape formSurface(const std::vector<Vec3>& points, int rows, int cols, bool closedU) {
  if (rows < 2 || cols < 2 || static_cast<int>(points.size()) != rows * cols)
    throw KernelError("Form: the control grid must have rows x columns points");
  if (closedU && cols < 4) throw KernelError("Form: a closed form needs at least 4 points round");
  // U runs along a row (cols points), V down the columns (rows points).
  auto knots = [](int n, int degree, bool periodic, TColStd_Array1OfReal& k, TColStd_Array1OfInteger& m) {
    if (periodic) {   // n distinct poles, uniform knots, all multiplicity 1
      k.Resize(1, n + 1, false);
      m.Resize(1, n + 1, false);
      for (int i = 1; i <= n + 1; ++i) {
        k(i) = i - 1;
        m(i) = 1;
      }
      return;
    }
    const int inner = n - degree - 1;   // clamped: ends repeated degree + 1 times
    k.Resize(1, inner + 2, false);
    m.Resize(1, inner + 2, false);
    for (int i = 1; i <= inner + 2; ++i) {
      k(i) = i - 1;
      m(i) = (i == 1 || i == inner + 2) ? degree + 1 : 1;
    }
  };
  const int du = closedU ? 3 : std::min(3, cols - 1), dv = std::min(3, rows - 1);
  TColgp_Array2OfPnt poles(1, cols, 1, rows);
  for (int r = 0; r < rows; ++r)
    for (int c = 0; c < cols; ++c) {
      const Vec3& p = points[static_cast<size_t>(r * cols + c)];
      poles(c + 1, r + 1) = gp_Pnt(p.x, p.y, p.z);
    }
  TColStd_Array1OfReal uk(1, 2), vk(1, 2);
  TColStd_Array1OfInteger um(1, 2), vm(1, 2);
  knots(cols, du, closedU, uk, um);
  knots(rows, dv, false, vk, vm);
  return guarded("Form", [&]() -> TopoDS_Shape {
    Handle(Geom_BSplineSurface) surf = new Geom_BSplineSurface(poles, uk, vk, um, vm, du, dv, closedU, false);
    return BRepBuilderAPI_MakeFace(surf, 1e-7).Face();
  });
}

TopoDS_Shape formSolid(const std::vector<Vec3>& pointsIn, int rows, int cols) {
  if (rows < 3 || cols < 4 || static_cast<int>(pointsIn.size()) != rows * cols)
    throw KernelError("Form: a closed form needs at least 3 rows of 4 points");
  // Pinch the end rows to their middles (a pole each), so it closes exactly.
  std::vector<Vec3> points = pointsIn;
  for (int r : {0, rows - 1}) {
    Vec3 m{0, 0, 0};
    for (int c = 0; c < cols; ++c) {
      const Vec3& p = points[static_cast<size_t>(r * cols + c)];
      m.x += p.x / cols, m.y += p.y / cols, m.z += p.z / cols;
    }
    for (int c = 0; c < cols; ++c) points[static_cast<size_t>(r * cols + c)] = m;
  }
  const TopoDS_Shape face = formSurface(points, rows, cols, true);
  TopoDS_Shape r = guarded("Form", [&]() -> TopoDS_Shape {
    Handle(Geom_Surface) surf = BRep_Tool::Surface(TopoDS::Face(face));
    BRepBuilderAPI_MakeShell ms(surf, false);
    if (!ms.IsDone()) return {};
    BRepBuilderAPI_MakeSolid solid(ms.Shell());
    if (!solid.IsDone()) return {};
    TopoDS_Solid so = solid.Solid();
    BRepLib::OrientClosedSolid(so);
    ShapeFix_Solid fix(so);
    fix.Perform();
    return fix.Solid();
  });
  if (!isValid(r)) throw KernelError("Form: the closed form folds through itself (move its points apart)");
  return r;
}

TopoDS_Shape loft(const std::vector<TopoDS_Shape>& sections, bool ruled) {
  if (sections.size() < 2) throw KernelError("Loft: pick at least two profiles");
  // Two sections, a polygon and a circle: the exact construction.
  if (sections.size() == 2 && sections[0].ShapeType() != TopAbs_VERTEX && sections[1].ShapeType() != TopAbs_VERTEX) {
    auto wireOf = [](const TopoDS_Shape& s) {
      return s.ShapeType() == TopAbs_FACE ? BRepTools::OuterWire(TopoDS::Face(s)) : TopoDS::Wire(s);
    };
    const TopoDS_Wire w0 = wireOf(sections[0]), w1 = wireOf(sections[1]);
    auto single = [](const TopoDS_Wire& w) {
      TopoDS_Edge only;
      int n = 0;
      for (TopExp_Explorer x(w, TopAbs_EDGE); x.More(); x.Next(), ++n) only = TopoDS::Edge(x.Current());
      return n == 1 ? only : TopoDS_Edge();
    };
    TopoDS_Shape exact;
    try {
      if (const TopoDS_Edge e = single(w1); !e.IsNull()) exact = polygonToCircleLoft(w0, e);
      else if (const TopoDS_Edge e0 = single(w0); !e0.IsNull()) exact = polygonToCircleLoft(w1, e0);
    } catch (const Standard_Failure&) {
      exact.Nullify();
    }
    if (!exact.IsNull()) return exact;
  }
  TopoDS_Shape r = guarded("Loft", [&]() -> TopoDS_Shape {
    BRepOffsetAPI_ThruSections ts(true, ruled, 1e-6);
    ts.CheckCompatibility(true);   // match up sections with different numbers of edges
    for (size_t i = 0; i < sections.size(); ++i) {
      const TopoDS_Shape& s = sections[i];
      if (s.ShapeType() == TopAbs_VERTEX) {   // loft to a point: first or last only
        if (i != 0 && i + 1 != sections.size()) throw KernelError("Loft: a point can be only the first or last profile");
        ts.AddVertex(TopoDS::Vertex(s));
        continue;
      }
      ts.AddWire(s.ShapeType() == TopAbs_FACE ? BRepTools::OuterWire(TopoDS::Face(s)) : TopoDS::Wire(s));
    }
    ts.Build();
    return ts.IsDone() ? ts.Shape() : TopoDS_Shape();
  });
  if (!isValid(r)) throw KernelError("Loft: the profiles could not be joined into a valid solid");
  return r;
}

double isoCoarsePitch(double diameter) {
  // ISO 261 coarse series, (nominal mm, pitch mm).
  static const double table[][2] = {{1, 0.25},   {1.2, 0.25}, {1.6, 0.35}, {2, 0.4},   {2.5, 0.45}, {3, 0.5},
                                    {3.5, 0.6},  {4, 0.7},    {5, 0.8},    {6, 1.0},   {8, 1.25},   {10, 1.5},
                                    {12, 1.75},  {14, 2.0},   {16, 2.0},   {18, 2.5},  {20, 2.5},   {22, 2.5},
                                    {24, 3.0},   {27, 3.0},   {30, 3.5},   {36, 4.0},  {42, 4.5},   {48, 5.0},
                                    {56, 5.5},   {64, 6.0}};
  const double mm = diameter * 10;
  double best = table[0][1], bestD = 1e300;
  for (const auto& row : table)
    if (std::abs(row[0] - mm) < bestD) {
      bestD = std::abs(row[0] - mm);
      best = row[1];
    }
  return best / 10;
}

TopoDS_Shape threadTool(Vec3 start, Vec3 axisDir, Vec3 xDir, double radius, double length, double pitch, bool rightHand,
                        bool internal) {
  if (!(radius > 0) || !(pitch > 0) || length < pitch) throw KernelError("Thread: the face is shorter than one pitch");
  return guarded("Thread", [&]() -> TopoDS_Shape {
    const gp_Pnt o(start.x, start.y, start.z);
    const gp_Dir z(axisDir.x, axisDir.y, axisDir.z);
    gp_Vec xv(xDir.x, xDir.y, xDir.z);
    xv -= gp_Vec(z) * xv.Dot(gp_Vec(z));   // across the axis
    if (xv.Magnitude() < 1e-12) throw KernelError("Thread: no direction across the axis");
    const gp_Dir x(xv);
    const gp_Ax3 frame(o, z, x);
    // ISO depths: external 17H/24 (0.61343 P), internal 5H/8 (0.54127 P), H = 0.86603 P.
    const double h = (internal ? 0.54127 : 0.61343) * pitch;
    const double e = 0.15 * pitch;   // the tool reaches past the surface
    const double turns = length / pitch;
    // Helix on the cylinder.
    Handle(Geom_Surface) surf = new Geom_CylindricalSurface(frame, radius);
    const gp_Vec2d d((rightHand ? 1.0 : -1.0) * 2 * 3.14159265358979323846 * turns, length);
    Handle(Geom2d_Line) line = new Geom2d_Line(gp_Pnt2d(0, 0), gp_Dir2d(d));
    TopoDS_Edge helix = BRepBuilderAPI_MakeEdge(line, surf, 0.0, d.Magnitude()).Edge();
    BRepLib::BuildCurves3d(helix);
    const TopoDS_Wire path = BRepBuilderAPI_MakeWire(helix).Wire();
    // 60 degree V in the axial plane at the helix start, tip into the material.
    const double tipR = internal ? radius + h : radius - h;
    const double baseR = internal ? radius - e : radius + e;
    const double half = std::abs(baseR - tipR) * std::tan(30.0 * 3.14159265358979323846 / 180.0);
    auto at = [&](double rr, double zz) { return o.Translated(gp_Vec(x) * rr + gp_Vec(z) * zz); };
    BRepBuilderAPI_MakePolygon tri(at(tipR, 0), at(baseR, half), at(baseR, -half), true);
    return solidSweep(path, tri.Wire(), &z);
  });
}

TopoDS_Shape thread(const TopoDS_Shape& body, const TopoDS_Shape& faceShape, double pitch, double offset, double length,
                    bool rightHand, ThreadInfo* info) {
  if (faceShape.IsNull() || faceShape.ShapeType() != TopAbs_FACE) throw KernelError("Thread: select a cylindrical face");
  const TopoDS_Face face = TopoDS::Face(faceShape);
  BRepAdaptor_Surface s(face, true);
  if (s.GetType() != GeomAbs_Cylinder) throw KernelError("Thread: select a cylindrical face (a shaft or a hole)");
  const gp_Cylinder cyl = s.Cylinder();
  const double r = cyl.Radius();
  if (pitch <= 0) pitch = isoCoarsePitch(2 * r);
  double u0, u1, v0, v1;
  BRepTools::UVBounds(face, u0, u1, v0, v1);
  const gp_Ax1 axis = cyl.Axis();
  // Shaft or hole: does the face's outward normal point away from the axis?
  gp_Pnt p;
  gp_Vec du, dv;
  s.D1((u0 + u1) / 2, (v0 + v1) / 2, p, du, dv);
  gp_Vec radial(axis.Location(), p);
  radial -= gp_Vec(axis.Direction()) * radial.Dot(gp_Vec(axis.Direction()));
  if (radial.Magnitude() < 1e-12) throw KernelError("Thread: select a cylindrical face");
  // A hole (internal thread) has the material outside the face, a shaft
  // inside: ask the solid, not the face's orientation (which depends on how
  // the face was reached).
  const gp_Pnt beyond = p.Translated(radial.Normalized() * std::max(1e-3 * r, 1e-5));
  // (Per solid: a boolean's result is a compound, which the classifier
  // does not see into.)
  bool internal = false;
  for (TopExp_Explorer sx(body, TopAbs_SOLID); sx.More() && !internal; sx.Next()) {
    BRepClass3d_SolidClassifier cls(sx.Current(), beyond, 1e-7);
    internal = cls.State() == TopAbs_IN;
  }
  (void)du;
  (void)dv;
  const double faceLen = v1 - v0;
  if (offset < 0 || offset >= faceLen) throw KernelError("Thread: the offset is outside the face");
  if (length <= 0 || offset + length > faceLen) length = faceLen - offset;
  if (length < pitch) throw KernelError("Thread: the face is shorter than one pitch");
  if (info) *info = {2 * r, pitch, internal};

  TopoDS_Shape result = guarded("Thread", [&]() -> TopoDS_Shape {
    // Frame on the axis where the thread starts, X towards the face point.
    const gp_Dir z = axis.Direction();
    const gp_Pnt start = axis.Location().Translated(gp_Vec(z) * (v0 + offset));
    // Some pitches leave the cut doing nothing (the tool's ends meet the
    // face's seam or ends just so): the thread then starts further round
    // the face, or as a last resort the tool runs a quarter pitch past both
    // ends (or stops a quarter pitch short of them).
    const double before = massProperties(body).volume;
    static const double tries[][2] = {{0, 0}, {0.7, 0}, {2.1, 0}, {3.9, 0}, {0, 1}, {0.7, 1}, {0, -1}, {0.7, -1}};
    for (const auto& t : tries) {
      const double grow = t[1] * 0.25 * pitch;
      if (length + 2 * grow < pitch) continue;
      const gp_Pnt from = start.Translated(gp_Vec(z) * -grow);
      gp_Vec x = radial;
      x.Rotate(gp_Ax1(gp_Pnt(0, 0, 0), z), t[0]);
      try {
        const TopoDS_Shape tool = threadTool({from.X(), from.Y(), from.Z()}, {z.X(), z.Y(), z.Z()}, {x.X(), x.Y(), x.Z()}, r,
                                             length + 2 * grow, pitch, rightHand, internal);
        const TopoDS_Shape cut = boolean(BooleanOp::Cut, body, tool);
        if (!cut.IsNull() && isValid(cut) && std::abs(before - massProperties(cut).volume) > 1e-9 * std::max(before, 1.0))
          return cut;
      } catch (const KernelError&) {
      } catch (const Standard_Failure&) {
      }
    }
    return TopoDS_Shape();
  });
  if (!isValid(result)) throw KernelError("Thread: could not cut the thread into this face");
  return result;
}

TopoDS_Shape offsetFaces(const TopoDS_Shape& body, const std::vector<TopoDS_Shape>& faces, double distance) {
  if (faces.empty()) throw KernelError("Offset Face: select a face");
  if (std::abs(distance) < 1e-9) throw KernelError("Offset Face: the distance must not be zero");
  TopoDS_Shape result = guarded("Offset Face", [&]() -> TopoDS_Shape {
    BRepOffset_MakeOffset mo;
    mo.Initialize(body, 0.0, 1e-6, BRepOffset_Skin, Standard_False, Standard_False, GeomAbs_Intersection);
    for (const auto& f : faces) mo.SetOffsetOnFace(TopoDS::Face(f), distance);
    mo.MakeOffsetShape();
    if (!mo.IsDone()) return TopoDS_Shape();
    TopoDS_Shape s = mo.Shape();
    ShapeUpgrade_UnifySameDomain unify(s, true, true, false);
    unify.Build();
    return unify.Shape();
  });
  if (!isValid(result) || !TopExp_Explorer(result, TopAbs_SOLID).More())
    throw KernelError("Offset Face: could not move those faces that far (try a smaller distance)");
  return result;
}

TopoDS_Shape thicken(const std::vector<TopoDS_Shape>& faces, double thickness, bool symmetric) {
  if (faces.empty()) throw KernelError("Thicken: select the faces to thicken");
  if (std::abs(thickness) < 1e-9) throw KernelError("Thicken: the thickness must not be zero");
  TopoDS_Shape result = guarded("Thicken", [&]() -> TopoDS_Shape {
    // One shell of the faces (copies: the body they belong to stays as it is).
    BRepBuilderAPI_Sewing sew(1e-6);
    for (const auto& f : faces) sew.Add(BRepBuilderAPI_Copy(f).Shape());
    sew.Perform();
    // One face stays as it is: sewing would lose which way it faces.
    TopoDS_Shape shell = faces.size() == 1 ? BRepBuilderAPI_Copy(faces.front()).Shape() : sew.SewedShape();
    double t = thickness;
    if (symmetric) {
      // Moved back by half, then thickened the whole way.
      BRepOffsetAPI_MakeOffsetShape back;
      back.PerformByJoin(shell, -thickness / 2, 1e-6, BRepOffset_Skin, false, false, GeomAbs_Intersection);
      if (!back.IsDone()) return TopoDS_Shape();
      shell = back.Shape();
    }
    BRepOffset_MakeOffset mo;
    mo.Initialize(shell, t, 1e-6, BRepOffset_Skin, Standard_False, Standard_False, GeomAbs_Intersection,
                  Standard_True /*thickening*/);
    mo.MakeOffsetShape();
    if (!mo.IsDone()) return TopoDS_Shape();
    return mo.Shape();
  });
  if (!isValid(result) || !TopExp_Explorer(result, TopAbs_SOLID).More())
    throw KernelError("Thicken: those faces cannot be thickened that much (try less)");
  return result;
}

namespace {

// A flat profile face rolled onto a cylinder: each point of the profile's
// plane goes to the cylinder point at the same height along the axis, and as
// far round it as it is across, from where the plane faces the cylinder. The
// map is affine in the parameters, so the profile's curves (as B-splines in
// the plane) map exactly. Null when the plane is not parallel to the axis.
TopoDS_Face wrapOntoCylinder(const TopoDS_Face& profile, const gp_Cylinder& cyl) {
  TopLoc_Location loc;
  Handle(Geom_Plane) plane = Handle(Geom_Plane)::DownCast(BRep_Tool::Surface(profile, loc));
  if (plane.IsNull()) return {};
  gp_Ax3 pf = plane->Position();
  if (!loc.IsIdentity()) pf.Transform(loc.Transformation());
  const gp_Ax3 ca = cyl.Position();
  const gp_Dir a = ca.Direction();
  const gp_Dir n = pf.Direction();
  if (std::abs(n.Dot(a)) > 1e-6) return {};
  const gp_Pnt O = pf.Location(), L = ca.Location();
  const double R = cyl.Radius();
  const gp_Vec toO(L, O);
  // The radial direction facing the profile's plane.
  const gp_Dir d = toO.Dot(gp_Vec(n)) >= 0 ? n : n.Reversed();
  const double u0 = std::atan2(gp_Vec(d).Dot(gp_Vec(ca.YDirection())), gp_Vec(d).Dot(gp_Vec(ca.XDirection())));
  const gp_Vec t = gp_Vec(a).Crossed(gp_Vec(d));   // increasing u at u0
  const gp_Vec px(pf.XDirection()), py(pf.YDirection());
  // (x, y) in the plane -> (u, v) on the cylinder.
  const double cu = u0 + toO.Dot(t) / R, ux = px.Dot(t) / R, uy = py.Dot(t) / R;
  const double cv = toO.Dot(gp_Vec(a)), vx = px.Dot(gp_Vec(a)), vy = py.Dot(gp_Vec(a));
  auto map = [&](const gp_Pnt2d& p) { return gp_Pnt2d(cu + ux * p.X() + uy * p.Y(), cv + vx * p.X() + vy * p.Y()); };
  Handle(Geom_CylindricalSurface) surf = new Geom_CylindricalSurface(cyl);
  std::optional<BRepBuilderAPI_MakeFace> mf;
  for (TopExp_Explorer wx(profile, TopAbs_WIRE); wx.More(); wx.Next()) {
    const TopoDS_Wire w = TopoDS::Wire(wx.Current());
    BRepBuilderAPI_MakeWire mw;
    for (BRepTools_WireExplorer ex(w, profile); ex.More(); ex.Next()) {
      const TopoDS_Edge& e = ex.Current();
      double f = 0, l = 0;
      Handle(Geom2d_Curve) c2 = BRep_Tool::CurveOnSurface(e, profile, f, l);
      if (c2.IsNull()) return {};
      Handle(Geom2d_BSplineCurve) bs = Geom2dConvert::CurveToBSplineCurve(new Geom2d_TrimmedCurve(c2, f, l));
      for (int i = 1; i <= bs->NbPoles(); ++i) bs->SetPole(i, map(bs->Pole(i)));
      TopoDS_Edge me = BRepBuilderAPI_MakeEdge(bs, surf, bs->FirstParameter(), bs->LastParameter());
      BRepLib::BuildCurve3d(me);
      if (e.Orientation() == TopAbs_REVERSED) me.Reverse();
      mw.Add(me);
      if (!mw.IsDone()) return {};
    }
    if (!mw.IsDone()) return {};
    if (!mf) mf.emplace(surf, mw.Wire(), true);
    else mf->Add(mw.Wire());
    if (!mf->IsDone()) return {};
  }
  if (!mf) return {};
  ShapeFix_Face fix(mf->Face());
  fix.FixOrientation();
  fix.Perform();
  return TopoDS::Face(fix.Face());
}

} // namespace

static TopoDS_Face extendedFace(const TopoDS_Face& tf, double reach);

TopoDS_Shape replaceFaces(const TopoDS_Shape& body, const std::vector<TopoDS_Shape>& faces, const TopoDS_Shape& target) {
  if (faces.empty()) throw KernelError("Replace Face: select the faces to replace");
  if (target.IsNull() || target.ShapeType() != TopAbs_FACE) throw KernelError("Replace Face: select the target face or plane");
  Bnd_Box box;
  BRepBndLib::Add(body, box);
  const double reach = 2 * std::sqrt(box.SquareExtent()) + 1;
  // Which way the source faces look out of the body (their mean normal).
  gp_Vec out(0, 0, 0);
  for (const auto& f : faces) {
    const TopoDS_Face face = TopoDS::Face(f);
    BRepAdaptor_Surface s(face);
    double u0 = 0, u1 = 0, v0 = 0, v1 = 0;
    BRepTools::UVBounds(face, u0, u1, v0, v1);
    BRepLProp_SLProps p(s, (u0 + u1) / 2, (v0 + v1) / 2, 1, 1e-9);
    if (!p.IsNormalDefined()) continue;
    gp_Dir n = p.Normal();
    if (face.Orientation() == TopAbs_REVERSED) n.Reverse();
    out += gp_Vec(n);
  }
  if (out.Magnitude() < 1e-9) throw KernelError("Replace Face: the faces look different ways");
  const gp_Dir dir(out);
  const TopoDS_Face big = extendedFace(TopoDS::Face(target), reach);
  BRepAdaptor_Surface tsurf(big);
  TopoDS_Shape result = guarded("Replace Face", [&]() -> TopoDS_Shape {
    // The body grown out through the source faces, then cut by the target's
    // surface: what lies behind it (looking out of the faces) is kept.
    TopoDS_Shape grown = body;
    for (const auto& f : faces) grown = boolean(BooleanOp::Join, grown, BRepPrimAPI_MakePrism(f, gp_Vec(dir) * reach).Shape());
    BRepAlgoAPI_Splitter split;
    TopTools_ListOfShape objects, tools;
    objects.Append(grown);
    tools.Append(big);
    split.SetArguments(objects);
    split.SetTools(tools);
    split.Build();
    if (!split.IsDone()) return TopoDS_Shape();
    TopoDS_Shape kept;
    for (TopExp_Explorer ex(split.Shape(), TopAbs_SOLID); ex.More(); ex.Next()) {
      const Vec3 c = interiorPoint(ex.Current());
      GeomAPI_ProjectPointOnSurf proj(pnt(c), BRep_Tool::Surface(big));
      if (proj.NbPoints() == 0) continue;
      double pu = 0, pv = 0;
      proj.LowerDistanceParameters(pu, pv);
      BRepLProp_SLProps p(tsurf, pu, pv, 1, 1e-9);
      if (!p.IsNormalDefined()) continue;
      const gp_Vec side(proj.NearestPoint(), pnt(c));
      const double s = side.Dot(gp_Vec(p.Normal())) * gp_Vec(p.Normal()).Dot(gp_Vec(dir));
      if (s > 0) continue;   // beyond the target
      kept = kept.IsNull() ? ex.Current() : boolean(BooleanOp::Join, kept, ex.Current());
    }
    if (kept.IsNull()) return TopoDS_Shape();
    ShapeUpgrade_UnifySameDomain unify(kept, true, true, false);
    unify.Build();
    return unify.Shape();
  });
  if (!isValid(result) || massProperties(result).volume < 1e-12)
    throw KernelError("Replace Face: the target does not meet the body there");
  return result;
}

TopoDS_Shape silhouetteSplitFace(const TopoDS_Shape& body, const TopoDS_Shape& faceShape, Vec3 dirv) {
  if (faceShape.IsNull() || faceShape.ShapeType() != TopAbs_FACE) throw KernelError("Silhouette Split: select a face");
  const gp_Vec d(dirv.x, dirv.y, dirv.z);
  if (d.Magnitude() < 1e-12) throw KernelError("Silhouette Split: no view direction");
  const TopoDS_Face face = TopoDS::Face(faceShape);
  return guarded("Silhouette Split", [&]() -> TopoDS_Shape {
    Handle(BRepAdaptor_Surface) surf = new BRepAdaptor_Surface(face, true);
    Handle(Adaptor3d_TopolTool) domain = new BRepTopAdaptor_TopolTool(surf);
    Contap_Contour contour(d);
    contour.Perform(surf, domain);
    if (!contour.IsDone() || contour.NbLines() == 0)
      throw KernelError("Silhouette Split: the face's outline does not cross it from that direction");
    const Handle(Geom_Surface) gs = BRep_Tool::Surface(face);
    double u0, u1, v0, v1;
    BRepTools::UVBounds(face, u0, u1, v0, v1);
    BRepFeat_SplitShape split(body);
    int added = 0;
    for (int i = 1; i <= contour.NbLines(); ++i) {
      const Contap_Line& line = contour.Line(i);
      if (line.TypeContour() != Contap_Walking || line.NbPnts() < 3) continue;
      // Points of the line as (u, v) on the face, a smooth curve through them.
      TColgp_Array1OfPnt2d uv(1, line.NbPnts());
      int n = 0;
      for (int k = 1; k <= line.NbPnts(); ++k) {
        GeomAPI_ProjectPointOnSurf proj(line.Point(k).Value(), gs, u0, u1, v0, v1);
        if (proj.NbPoints() == 0) continue;
        double u, v;
        proj.LowerDistanceParameters(u, v);
        if (n > 0 && uv(n).Distance(gp_Pnt2d(u, v)) < 1e-9) continue;
        uv.SetValue(++n, gp_Pnt2d(u, v));
      }
      if (n < 3) continue;
      TColgp_Array1OfPnt2d pts(1, n);
      for (int k = 1; k <= n; ++k) pts.SetValue(k, uv(k));
      Geom2dAPI_PointsToBSpline fit(pts, 3, 8, GeomAbs_C2, 1e-7);
      if (!fit.IsDone()) continue;
      TopoDS_Edge e = BRepBuilderAPI_MakeEdge(fit.Curve(), gs).Edge();
      BRepLib::BuildCurves3d(e);
      split.Add(e, face);
      ++added;
    }
    if (added == 0) throw KernelError("Silhouette Split: the face's outline does not cross it from that direction");
    split.Build();
    if (!split.IsDone()) throw KernelError("Silhouette Split: could not split the face along its outline");
    return split.Shape();
  });
}

std::pair<Vec3, Vec3> silhouettePlane(const TopoDS_Shape& face, Vec3 dirv) {
  if (face.IsNull() || face.ShapeType() != TopAbs_FACE) throw KernelError("Silhouette Split: select a face");
  const gp_Vec d(dirv.x, dirv.y, dirv.z);
  if (d.Magnitude() < 1e-12) throw KernelError("Silhouette Split: no view direction");
  BRepAdaptor_Surface s(TopoDS::Face(face), true);
  auto vec = [](const gp_XYZ& v) { return Vec3{v.X(), v.Y(), v.Z()}; };
  if (s.GetType() == GeomAbs_Sphere) {
    const gp_Dir n(d);
    return {vec(s.Sphere().Location().XYZ()), vec(n.XYZ())};
  }
  if (s.GetType() == GeomAbs_Cylinder) {
    const gp_Ax1 ax = s.Cylinder().Axis();
    const gp_Vec a(ax.Direction());
    const gp_Vec across = d - a * d.Dot(a);   // the view direction, square to the axis
    if (across.Magnitude() < 1e-9 * d.Magnitude())
      throw KernelError("Silhouette Split: seen straight along the cylinder's axis, it has no outline on its side");
    return {vec(ax.Location().XYZ()), vec(gp_Dir(across).XYZ())};
  }
  if (s.GetType() == GeomAbs_Cone) {
    // The outline is two lines through the apex where the surface's normal is
    // square to the view; both lie in one plane through the apex.
    const gp_Cone cone = s.Cone();
    gp_Vec a(cone.Axis().Direction());
    const gp_Pnt apex = cone.Apex();
    // The axis pointing from the apex into the cone.
    if (gp_Vec(apex, cone.Location()).Dot(a) < 0) a.Reverse();
    const double alpha = std::abs(cone.SemiAngle());
    const gp_Vec dn = d.Normalized();
    const gp_Vec across = dn - a * dn.Dot(a);
    const double m = across.Magnitude();
    if (m < 1e-9) throw KernelError("Silhouette Split: seen straight along the cone's axis, it has no outline on its side");
    const gp_Vec u = across / m;
    const double c = std::tan(alpha) * dn.Dot(a) / m;
    if (std::abs(c) >= 1) throw KernelError("Silhouette Split: seen from inside the cone's angle, it has no outline");
    const gp_Vec v = a.Crossed(u);
    const gp_Vec w = a * std::cos(alpha) + u * (std::sin(alpha) * c);
    const gp_Vec n = v.Crossed(w);
    return {vec(apex.XYZ()), vec(gp_Dir(n).XYZ())};
  }
  if (s.GetType() == GeomAbs_Torus) {
    // Seen along its axis, a torus's outline is its two equator circles, in
    // the plane through its centre square to the axis. From any other side
    // the outline does not lie in a plane.
    const gp_Ax1 ax = s.Torus().Axis();
    const gp_Vec a(ax.Direction());
    if (std::abs(d.Normalized().Dot(a)) < 1 - 1e-6)
      throw KernelError("Silhouette Split: a torus has a flat outline only when seen along its axis; pick that direction");
    return {vec(ax.Location().XYZ()), vec(ax.Direction().XYZ())};
  }
  throw KernelError("Silhouette Split: works on cylinders, cones, spheres and tori (along their axis) so far");
}

bool touching(const TopoDS_Shape& a, const TopoDS_Shape& b) {
  BRepExtrema_DistShapeShape d(a, b);
  return d.IsDone() && d.Value() < 1e-7;
}

// A face's surface as a face reaching `reach` past the face's edges (a
// cylinder all the way round and along, a plane without end, a free-form
// face grown at its sides).
static TopoDS_Face extendedFace(const TopoDS_Face& tf, double reach) {
  TopLoc_Location loc;
  Handle(Geom_Surface) s = BRep_Tool::Surface(tf, loc);
  if (auto t = Handle(Geom_RectangularTrimmedSurface)::DownCast(s); !t.IsNull()) s = t->BasisSurface();
  double u0 = 0, u1 = 0, v0 = 0, v1 = 0;
  s->Bounds(u0, u1, v0, v1);
  double fu0 = 0, fu1 = 0, fv0 = 0, fv1 = 0;
  BRepTools::UVBounds(tf, fu0, fu1, fv0, fv1);
  auto finite = [&](double& lo, double& hi, double flo, double fhi) {
    if (Precision::IsInfinite(lo)) lo = flo - reach;
    if (Precision::IsInfinite(hi)) hi = fhi + reach;
  };
  finite(u0, u1, fu0, fu1);
  finite(v0, v1, fv0, fv1);
  if (auto bs = Handle(Geom_BoundedSurface)::DownCast(s); !bs.IsNull() && !s->IsUPeriodic() && !s->IsVPeriodic()) {
    // Free-form: grown by the reach at each side.
    Handle(Geom_BoundedSurface) grown = Handle(Geom_BoundedSurface)::DownCast(bs->Copy());
    for (bool inU : {true, false})
      for (bool after : {true, false}) GeomLib::ExtendSurfByLength(grown, reach, 1, inU, after);
    s = grown;
    s->Bounds(u0, u1, v0, v1);
  }
  TopoDS_Face big = BRepBuilderAPI_MakeFace(s, u0, u1, v0, v1, 1e-7).Face();
  if (!loc.IsIdentity()) big.Move(loc);
  return big;
}

TopoDS_Shape extrudeToFace(const std::vector<TopoDS_Shape>& faces, Vec3 dirv, const TopoDS_Shape& target, bool extend) {
  if (faces.empty()) throw KernelError("Extrude: no profile");
  if (target.IsNull() || target.ShapeType() != TopAbs_FACE) throw KernelError("Extrude: pick the face to extrude up to");
  const gp_Dir dir(dirv.x, dirv.y, dirv.z);
  Bnd_Box box;
  BRepBndLib::Add(target, box);
  for (const auto& f : faces) BRepBndLib::Add(f, box);
  const double reach = 2 * std::sqrt(box.SquareExtent()) + 1;
  // The face's surface, extended past its edges (or the face as it is).
  const TopoDS_Face big = extend ? extendedFace(TopoDS::Face(target), reach) : TopoDS::Face(target);
  TopoDS_Shape result = guarded("Extrude", [&]() -> TopoDS_Shape {
    TopoDS_Compound prisms;
    BRep_Builder bb;
    bb.MakeCompound(prisms);
    std::vector<gp_Pnt> probes;
    double full = 0;
    for (const auto& f : faces) {
      const TopoDS_Shape p = BRepPrimAPI_MakePrism(f, gp_Vec(dir) * reach).Shape();
      bb.Add(prisms, p);
      full += massProperties(p).volume;
      // A point inside the profile, a hair along: the start of its prism.
      const Vec3 c = interiorPoint(BRepPrimAPI_MakePrism(f, gp_Vec(dir) * 1e-3).Shape());
      probes.push_back(pnt(c));
    }
    BRepAlgoAPI_Splitter split;
    TopTools_ListOfShape objects, tools;
    objects.Append(prisms);
    tools.Append(big);
    split.SetArguments(objects);
    split.SetTools(tools);
    split.Build();
    if (!split.IsDone()) return TopoDS_Shape();
    TopoDS_Compound out;
    bb.MakeCompound(out);
    double kept = 0;
    for (TopExp_Explorer x(split.Shape(), TopAbs_SOLID); x.More(); x.Next()) {
      bool hit = false;
      for (const auto& p : probes) hit = hit || BRepClass3d_SolidClassifier(x.Current(), p, 1e-7).State() == TopAbs_IN;
      if (!hit) continue;
      bb.Add(out, x.Current());
      kept += massProperties(x.Current()).volume;
    }
    if (kept < 1e-12) return TopoDS_Shape();
    if (kept > full * (1 - 1e-9))
      throw KernelError(extend ? "Extrude: that face's surface is not in the way of the profile"
                               : "Extrude: that face does not cover the profile (turn Extend Faces on)");
    return out;
  });
  return result;
}

std::vector<TopoDS_Shape> boundaryCells(const std::vector<TopoDS_Shape>& tools) {
  if (tools.empty()) throw KernelError("Boundary Fill: select the tools (bodies, planes)");
  std::vector<TopoDS_Shape> cells;
  guarded("Boundary Fill", [&]() -> TopoDS_Shape {
    BOPAlgo_MakerVolume mv;
    TopTools_ListOfShape args;
    for (const auto& t : tools) args.Append(t);
    mv.SetArguments(args);
    mv.SetIntersect(true);
    mv.SetRunParallel(false);
    mv.Perform();
    if (mv.HasErrors()) return TopoDS_Shape();
    for (TopExp_Explorer ex(mv.Shape(), TopAbs_SOLID); ex.More(); ex.Next())
      if (massProperties(ex.Current()).volume > 1e-9) cells.push_back(ex.Current());
    return mv.Shape();
  });
  if (cells.empty()) throw KernelError("Boundary Fill: the tools enclose no space");
  struct Keyed {
    MassProperties m;
    TopoDS_Shape cell;
  };
  std::vector<Keyed> keyed;
  for (const auto& c : cells) keyed.push_back({massProperties(c), c});
  std::stable_sort(keyed.begin(), keyed.end(), [](const Keyed& a, const Keyed& b) {
    const Vec3 &p = a.m.centerOfMass, &q = b.m.centerOfMass;
    if (std::abs(p.x - q.x) > 1e-6) return p.x < q.x;
    if (std::abs(p.y - q.y) > 1e-6) return p.y < q.y;
    if (std::abs(p.z - q.z) > 1e-6) return p.z < q.z;
    return a.m.volume < b.m.volume;   // one inside another (a tube and its hole): the smaller first
  });
  cells.clear();
  for (auto& k : keyed) cells.push_back(k.cell);
  return cells;
}

bool containsPoint(const TopoDS_Shape& solid, Vec3 p) {
  BRepClass3d_SolidClassifier cls(solid, pnt(p), 1e-7);
  return cls.State() == TopAbs_IN;
}

Vec3 interiorPoint(const TopoDS_Shape& solid) {
  const Vec3 c = massProperties(solid).centerOfMass;
  if (containsPoint(solid, c)) return c;
  // Not convex (a ring): step in from the middle of each face in turn.
  Bnd_Box box;
  BRepBndLib::Add(solid, box);
  const double step = std::sqrt(box.SquareExtent()) * 1e-3;
  for (TopExp_Explorer ex(solid, TopAbs_FACE); ex.More(); ex.Next()) {
    const TopoDS_Face f = TopoDS::Face(ex.Current());
    BRepAdaptor_Surface s(f);
    double u0 = 0, u1 = 0, v0 = 0, v1 = 0;
    BRepTools::UVBounds(f, u0, u1, v0, v1);
    BRepLProp_SLProps props(s, (u0 + u1) / 2, (v0 + v1) / 2, 1, 1e-9);
    if (!props.IsNormalDefined()) continue;
    gp_Dir n = props.Normal();
    if (f.Orientation() == TopAbs_REVERSED) n.Reverse();
    for (double k : {1.0, 10.0, 100.0}) {
      const gp_Pnt q = props.Value().Translated(gp_Vec(n) * (-step * k));
      const Vec3 v{q.X(), q.Y(), q.Z()};
      if (containsPoint(solid, v)) return v;
    }
  }
  throw KernelError("Boundary Fill: could not find a point inside a cell");
}

TopoDS_Shape faceFeature(const TopoDS_Shape& body, const std::vector<TopoDS_Shape>& faces, bool& added) {
  if (faces.empty()) throw KernelError("Faces: click the faces to pattern");
  // The faces' free outlines (where they meet faces not picked).
  BRepBuilderAPI_Sewing sew(1e-6);
  for (const auto& f : faces) sew.Add(BRepBuilderAPI_Copy(f).Shape());
  sew.Perform();
  TopoDS_Shape open = sew.SewedShape();
  if (open.ShapeType() == TopAbs_FACE) {   // one face (a hole's wall): its outlines come from a shell
    TopoDS_Shell sh;
    BRep_Builder b;
    b.MakeShell(sh);
    b.Add(sh, open);
    open = sh;
  }
  ShapeAnalysis_FreeBounds fb(open, 1e-6, false, false);
  if (TopExp_Explorer(fb.GetOpenWires(), TopAbs_EDGE).More())
    throw KernelError("Faces: the picked faces do not close up into a feature (pick all its faces)");
  BRepBuilderAPI_Sewing all(1e-6);
  all.Add(open);
  int caps = 0;
  for (TopExp_Explorer ex(fb.GetClosedWires(), TopAbs_WIRE); ex.More(); ex.Next()) {
    BRepBuilderAPI_MakeFace cap(TopoDS::Wire(ex.Current()), true);
    if (!cap.IsDone())
      throw KernelError("Faces: they must meet the rest of the body along flat outlines (a boss, pocket or hole)");
    // A cap lying on a picked face (a body's whole top picked with a hole's
    // wall) closes nothing.
    const gp_Pln cp = BRepAdaptor_Surface(cap.Face()).Plane();
    for (const auto& f : faces) {
      BRepAdaptor_Surface fs(TopoDS::Face(f));
      if (fs.GetType() == GeomAbs_Plane && fs.Plane().Axis().IsParallel(cp.Axis(), 1e-9) &&
          cp.Distance(fs.Plane().Location()) < 1e-7)
        throw KernelError("Faces: the picked faces do not enclose a feature (pick the faces of one boss, pocket or hole)");
    }
    all.Add(cap.Face());
    ++caps;
  }
  TopoDS_Shape solid = guarded("Faces", [&]() -> TopoDS_Shape {
    all.Perform();
    TopoDS_Shell shell;
    int shells = 0;
    for (TopExp_Explorer ex(all.SewedShape(), TopAbs_SHELL); ex.More(); ex.Next(), ++shells) shell = TopoDS::Shell(ex.Current());
    if (shells != 1) return TopoDS_Shape();
    BRepBuilderAPI_MakeSolid ms(shell);
    if (!ms.IsDone()) return TopoDS_Shape();
    TopoDS_Solid s = ms.Solid();
    BRepLib::OrientClosedSolid(s);
    return s;
  });
  const double v = massProperties(solid).volume;
  if (!(v > 1e-12) || (caps == 0 && faces.size() < 2) || !isValid(solid))
    throw KernelError("Faces: the picked faces do not enclose a feature (pick the faces of one boss, pocket or hole)");
  // Mostly inside the body: it was added (a boss); else cut (a pocket, a hole).
  double inside = 0;
  try {
    inside = massProperties(boolean(BooleanOp::Intersect, body, solid)).volume;
  } catch (const KernelError&) {   // nothing in common
  }
  added = inside > v / 2;
  return solid;
}

TopoDS_Shape embossTool(const std::vector<TopoDS_Shape>& profiles, const TopoDS_Shape& face, double depth, bool wrap) {
  if (profiles.empty()) throw KernelError("Emboss: select the sketch profiles to emboss");
  if (face.IsNull() || face.ShapeType() != TopAbs_FACE) throw KernelError("Emboss: select the face to emboss on");
  if (std::abs(depth) < 1e-9) throw KernelError("Emboss: the depth must not be zero");
  const TopoDS_Face target = TopoDS::Face(face);
  BRepAdaptor_Surface s(target, true);
  if (wrap && s.GetType() == GeomAbs_Cylinder) {
    const gp_Cylinder cyl = s.Cylinder();
    std::vector<TopoDS_Shape> wrapped;
    for (const auto& p : profiles) {
      TopoDS_Face w = wrapOntoCylinder(TopoDS::Face(p), cyl);
      if (w.IsNull())
        throw KernelError("Emboss: to wrap onto a cylinder, sketch on a plane parallel to its axis "
                          "(or turn off Wrap to Face)");
      // Out of the body: the way the picked face looks.
      if (target.Orientation() == TopAbs_REVERSED) w.Reverse();
      wrapped.push_back(w);
    }
    // Wider than once round: the ends would overlap.
    double umin = 1e100, umax = -1e100;
    for (const auto& w : wrapped) {
      double u0 = 0, u1 = 0, v0 = 0, v1 = 0;
      BRepTools::UVBounds(TopoDS::Face(w), u0, u1, v0, v1);
      umin = std::min(umin, u0);
      umax = std::max(umax, u1);
    }
    if (umax - umin > 2 * M_PI - 1e-6) throw KernelError("Emboss: the profiles are longer than once round the cylinder");
    TopoDS_Compound all;
    BRep_Builder bb;
    bb.MakeCompound(all);
    for (const auto& w : wrapped) bb.Add(all, thicken({w}, depth, false));
    return all;
  }
  // Projected: the face's slab of the given depth, where the profiles,
  // swept along their normal through it, cross it.
  const TopoDS_Shape slab = thicken({face}, depth, false);
  Bnd_Box box;
  BRepBndLib::Add(slab, box);
  for (const auto& p : profiles) BRepBndLib::Add(p, box);
  const double reach = std::sqrt(box.SquareExtent()) + 1;
  TopoDS_Shape result = guarded("Emboss", [&]() -> TopoDS_Shape {
    TopoDS_Compound all;
    BRep_Builder bb;
    bb.MakeCompound(all);
    for (const auto& p : profiles) {
      BRepAdaptor_Surface ps(TopoDS::Face(p), true);
      if (ps.GetType() != GeomAbs_Plane) return TopoDS_Shape();
      const gp_Vec n(ps.Plane().Axis().Direction());
      gp_Trsf back;
      back.SetTranslation(n * -reach);
      const TopoDS_Shape start = BRepBuilderAPI_Transform(p, back, true).Shape();
      const TopoDS_Shape prism = BRepPrimAPI_MakePrism(start, n * (2 * reach)).Shape();
      BRepAlgoAPI_Common common(slab, prism);
      if (!common.IsDone()) return TopoDS_Shape();
      // Only what faces the sketch: a piece hidden behind a nearer one
      // (the far side of a cylinder or sphere) is dropped. Ties (a sketch
      // through the middle) keep the side the plane's normal points to.
      struct Piece {
        TopoDS_Shape shape;
        double s;
        double x0, x1, y0, y1;
      };
      const gp_Ax3 pf = ps.Plane().Position();
      const gp_Vec px(pf.XDirection()), py(pf.YDirection());
      std::vector<Piece> pieces;
      for (TopExp_Explorer ex(common.Shape(), TopAbs_SOLID); ex.More(); ex.Next()) {
        Piece pc{ex.Current(), 0, 1e100, -1e100, 1e100, -1e100};
        const gp_Vec c(pf.Location(), pnt(massProperties(ex.Current()).centerOfMass));
        pc.s = c.Dot(n);
        Bnd_Box bx;
        BRepBndLib::Add(ex.Current(), bx);
        double a[6];
        bx.Get(a[0], a[1], a[2], a[3], a[4], a[5]);
        for (int k = 0; k < 8; ++k) {
          const gp_Vec v(pf.Location(), gp_Pnt(a[(k & 1) ? 3 : 0], a[(k & 2) ? 4 : 1], a[(k & 4) ? 5 : 2]));
          pc.x0 = std::min(pc.x0, v.Dot(px));
          pc.x1 = std::max(pc.x1, v.Dot(px));
          pc.y0 = std::min(pc.y0, v.Dot(py));
          pc.y1 = std::max(pc.y1, v.Dot(py));
        }
        pieces.push_back(pc);
      }
      auto nearer = [](const Piece& a, const Piece& b) {
        if (std::abs(std::abs(a.s) - std::abs(b.s)) > 1e-7) return std::abs(a.s) < std::abs(b.s);
        return a.s > b.s + 1e-7;
      };
      for (const auto& pc : pieces) {
        const bool hidden = std::any_of(pieces.begin(), pieces.end(), [&](const Piece& o) {
          const double m = 1e-6;
          return &o != &pc && nearer(o, pc) && o.x0 < pc.x1 - m && pc.x0 < o.x1 - m && o.y0 < pc.y1 - m &&
                 pc.y0 < o.y1 - m;
        });
        if (!hidden) bb.Add(all, pc.shape);
      }
    }
    return all;
  });
  if (result.IsNull() || massProperties(result).volume < 1e-12)
    throw KernelError("Emboss: the profiles do not lie over the face (move the sketch or pick another face)");
  return result;
}

TopoDS_Shape deleteFaces(const TopoDS_Shape& body, const std::vector<TopoDS_Shape>& faces) {
  if (faces.empty()) throw KernelError("Delete: select the faces to remove");
  TopoDS_Shape result = guarded("Delete", [&]() -> TopoDS_Shape {
    BRepAlgoAPI_Defeaturing df;
    df.SetShape(body);
    for (const auto& f : faces) df.AddFaceToRemove(f);
    df.SetRunParallel(false);
    df.SetToFillHistory(false);
    df.Build();
    if (!df.IsDone() || df.HasErrors()) return TopoDS_Shape();
    ShapeUpgrade_UnifySameDomain unify(df.Shape(), true, true, false);
    unify.Build();
    return unify.Shape();
  });
  if (!isValid(result) || !TopExp_Explorer(result, TopAbs_SOLID).More())
    throw KernelError("Delete: the faces around those cannot close the gap (try deleting the whole feature's faces)");
  return result;
}

namespace {
// The picked faces split where `tool` (faces or a surface) crosses them. The
// cuts come from one section of all the faces together, so cuts that meet on
// an edge two faces share end at the same point there (cut face by face, a
// face next to one already cut was left whole). `pieces`: what the picked
// faces became; `cutEdges`: the new edges.
struct FaceSplit {
  TopoDS_Shape shape;
  std::vector<TopoDS_Shape> pieces;
  TopoDS_Compound cutEdges;
  int cuts = 0;
};
FaceSplit splitFacesAlong(const TopoDS_Shape& body, const std::vector<TopoDS_Shape>& faces, const TopoDS_Shape& tool,
                          const char* what) {
  FaceSplit out;
  BRep_Builder bb;
  bb.MakeCompound(out.cutEdges);
  out.shape = guarded(what, [&]() -> TopoDS_Shape {
    TopoDS_Compound all;
    bb.MakeCompound(all);
    for (const auto& f : faces) bb.Add(all, f);
    BRepAlgoAPI_Section sec(all, tool, false);
    sec.Approximation(true);
    sec.ComputePCurveOn1(true);
    sec.Build();
    if (!sec.IsDone()) return body;
    BRepFeat_SplitShape split(body);
    for (TopExp_Explorer e(sec.Shape(), TopAbs_EDGE); e.More(); e.Next()) {
      TopoDS_Shape face;
      if (!sec.HasAncestorFaceOn1(e.Current(), face)) continue;
      split.Add(TopoDS::Edge(e.Current()), TopoDS::Face(face));
      bb.Add(out.cutEdges, e.Current());
      ++out.cuts;
    }
    if (out.cuts == 0) return body;
    split.Build();
    if (!split.IsDone()) return TopoDS_Shape();
    for (const auto& f : faces) {
      const TopTools_ListOfShape& now = split.Modified(f);
      if (now.IsEmpty()) out.pieces.push_back(f);
      for (const auto& g : now) out.pieces.push_back(g);
    }
    return split.Shape();
  });
  if (out.cuts == 0) out.pieces = faces;
  return out;
}

// A face as big as the body (and more), on a plane.
TopoDS_Shape planeFaceOver(const TopoDS_Shape& body, const gp_Pln& pln) {
  Bnd_Box box;
  BRepBndLib::Add(body, box);
  const double r = 2 * std::sqrt(box.SquareExtent()) + 1;
  double u, v;
  ElSLib::Parameters(pln, gp_Pnt((gp_XYZ(box.CornerMin().XYZ()) + box.CornerMax().XYZ()) / 2), u, v);
  return BRepBuilderAPI_MakeFace(pln, u - r, u + r, v - r, v + r).Face();
}

// Curves carried along `dir` right through the body: surfaces to split with.
TopoDS_Shape sweptThrough(const TopoDS_Shape& body, const TopoDS_Shape& curves, const gp_Dir& dir) {
  Bnd_Box box;
  BRepBndLib::Add(body, box);
  BRepBndLib::Add(curves, box);
  const double reach = std::sqrt(box.SquareExtent()) + 1;
  TopoDS_Compound tool;
  BRep_Builder bb;
  bb.MakeCompound(tool);
  gp_Trsf back;
  back.SetTranslation(gp_Vec(dir) * -reach);
  for (TopExp_Explorer e(curves, TopAbs_EDGE); e.More(); e.Next())
    bb.Add(tool, BRepPrimAPI_MakePrism(BRepBuilderAPI_Transform(e.Current(), back, true).Shape(), gp_Vec(dir) * (2 * reach)).Shape());
  return tool;
}
}  // namespace

TopoDS_Shape splitFaces(const TopoDS_Shape& body, const std::vector<TopoDS_Shape>& faces, Vec3 normal, Vec3 planeOrigin) {
  if (faces.empty()) throw KernelError("Split Face: select the faces to split");
  const gp_Pln pln(gp_Pnt(planeOrigin.x, planeOrigin.y, planeOrigin.z), gp_Dir(normal.x, normal.y, normal.z));
  const FaceSplit split = splitFacesAlong(body, faces, planeFaceOver(body, pln), "Split Face");
  if (split.cuts == 0) throw KernelError("Split Face: the plane does not cross those faces");
  if (!isValid(split.shape)) throw KernelError("Split Face: the faces could not be split there");
  return split.shape;
}

TopoDS_Shape draftTwoSides(const TopoDS_Shape& body, const std::vector<TopoDS_Shape>& faces, Vec3 pullDir, Vec3 planeOrigin,
                           double angle, double angle2) {
  if (faces.empty()) throw KernelError("Draft: select the faces to tilt");
  for (double a : {angle, angle2}) {
    if (std::abs(a) < 1e-9) throw KernelError("Draft: the angles must not be zero");
    if (std::abs(a) >= 1.5) throw KernelError("Draft: the angles must be less than 85 degrees");
  }
  const gp_Dir dir(pullDir.x, pullDir.y, pullDir.z);
  const gp_Pnt origin(planeOrigin.x, planeOrigin.y, planeOrigin.z);
  // The whole faces drafted each way (pulled along the direction by `angle`,
  // against it by `angle2`); the first kept above the neutral plane, the
  // second below it, and the halves joined.
  const TopoDS_Shape up = draft(body, faces, pullDir, planeOrigin, angle);
  const TopoDS_Shape down = draft(body, faces, {-pullDir.x, -pullDir.y, -pullDir.z}, planeOrigin, angle2);
  Bnd_Box box;
  BRepBndLib::Add(up, box);
  BRepBndLib::Add(down, box);
  const double r = 2 * std::sqrt(box.SquareExtent()) + 1;
  const gp_Ax2 frame(origin, dir);
  auto half = [&](bool above) {
    gp_Ax2 corner = frame;
    corner.Translate(gp_Vec(frame.XDirection()) * -r + gp_Vec(frame.YDirection()) * -r +
                     gp_Vec(dir) * (above ? 0.0 : -r));
    return BRepPrimAPI_MakeBox(corner, 2 * r, 2 * r, r).Shape();
  };
  TopoDS_Shape result;
  try {
    result = boolean(BooleanOp::Join, boolean(BooleanOp::Intersect, up, half(true)),
                     boolean(BooleanOp::Intersect, down, half(false)));
  } catch (const KernelError&) {
    throw KernelError("Draft: could not join the two drafted sides");
  }
  if (!isValid(result)) throw KernelError("Draft: could not tilt those faces by those angles");
  return result;
}

TopoDS_Shape splitFacesByBody(const TopoDS_Shape& body, const std::vector<TopoDS_Shape>& faces, const TopoDS_Shape& toolIn,
                              bool extend) {
  if (faces.empty()) throw KernelError("Split Face: select the faces to split");
  if (toolIn.IsNull()) throw KernelError("Split Face: pick the body to split with");
  TopoDS_Shape tool = toolIn;
  if (extend) {
    // Extend Splitting Tool: each of its faces carried on past its edges, over
    // the whole body (a plane as far as needed; a curved face over twice its
    // own span, a closed direction kept to its period).
    Bnd_Box box;
    BRepBndLib::Add(body, box);
    const double reach = std::sqrt(box.SquareExtent()) + 1;
    TopoDS_Compound c;
    BRep_Builder bb;
    bb.MakeCompound(c);
    for (TopExp_Explorer fx(toolIn, TopAbs_FACE); fx.More(); fx.Next()) {
      const TopoDS_Face f = TopoDS::Face(fx.Current());
      const Handle(Geom_Surface) s = BRep_Tool::Surface(f);
      double u0, u1, v0, v1;
      BRepTools::UVBounds(f, u0, u1, v0, v1);
      BRepAdaptor_Surface sa(f, false);
      if (sa.GetType() == GeomAbs_Plane) {
        const double cu = (u0 + u1) / 2, cv = (v0 + v1) / 2, h = reach + std::max(u1 - u0, v1 - v0);
        u0 = cu - h, u1 = cu + h, v0 = cv - h, v1 = cv + h;
      } else {
        const double du = (u1 - u0) / 2, dv = (v1 - v0) / 2;
        double su0, su1, sv0, sv1;
        s->Bounds(su0, su1, sv0, sv1);
        if (s->IsUPeriodic()) u0 = su0, u1 = su1;
        else u0 -= du, u1 += du;
        if (s->IsVPeriodic()) v0 = sv0, v1 = sv1;
        else if (sa.GetType() == GeomAbs_Cylinder || sa.GetType() == GeomAbs_Cone) {
          const double mid = (v0 + v1) / 2;
          v0 = mid - reach, v1 = mid + reach;   // straight along: as far as needed
        } else v0 -= dv, v1 += dv;
      }
      BRepBuilderAPI_MakeFace mf(s, u0, u1, v0, v1, 1e-7);
      bb.Add(c, mf.IsDone() ? TopoDS_Shape(mf.Face()) : TopoDS_Shape(f));
    }
    tool = c;
  }
  const FaceSplit split = splitFacesAlong(body, faces, tool, "Split Face");
  if (split.cuts == 0) throw KernelError("Split Face: that body does not cross those faces");
  if (!isValid(split.shape)) throw KernelError("Split Face: the faces could not be split where that body crosses them");
  return split.shape;
}

TopoDS_Shape splitFacesByCurves(const TopoDS_Shape& body, const std::vector<TopoDS_Shape>& faces, const TopoDS_Shape& curves,
                                Vec3 dirv) {
  if (faces.empty()) throw KernelError("Split Face: select the faces to split");
  if (curves.IsNull() || !TopExp_Explorer(curves, TopAbs_EDGE).More())
    throw KernelError("Split Face: the sketch has no curves to split with");
  // The curves swept through the body: the splitting surfaces.
  const FaceSplit split =
      splitFacesAlong(body, faces, sweptThrough(body, curves, gp_Dir(dirv.x, dirv.y, dirv.z)), "Split Face");
  if (split.cuts == 0) throw KernelError("Split Face: the sketch's curves do not cross those faces");
  if (!isValid(split.shape)) throw KernelError("Split Face: the faces could not be split along those curves");
  return split.shape;
}

TopoDS_Shape splitFacesByCurvesClosest(const TopoDS_Shape& body, const std::vector<TopoDS_Shape>& faces,
                                       const TopoDS_Shape& curves) {
  if (faces.empty()) throw KernelError("Split Face: select the faces to split");
  if (curves.IsNull() || !TopExp_Explorer(curves, TopAbs_EDGE).More())
    throw KernelError("Split Face: the sketch has no curves to split with");
  int cuts = 0;
  TopoDS_Shape result = guarded("Split Face", [&]() -> TopoDS_Shape {
    BRepFeat_SplitShape split(body);
    for (const auto& f : faces) {
      BRepAlgo_NormalProjection proj(f);
      for (TopExp_Explorer e(curves, TopAbs_EDGE); e.More(); e.Next()) proj.Add(e.Current());
      proj.SetParams(1e-6, 1e-6, GeomAbs_C1, 14, 16);
      proj.Build();
      if (!proj.IsDone()) continue;
      for (TopExp_Explorer e(proj.Projection(), TopAbs_EDGE); e.More(); e.Next()) {
        split.Add(TopoDS::Edge(e.Current()), TopoDS::Face(f));
        ++cuts;
      }
    }
    if (cuts == 0) return body;
    split.Build();
    if (!split.IsDone()) return TopoDS_Shape();
    return split.Shape();
  });
  if (cuts == 0) throw KernelError("Split Face: the sketch's curves do not land on those faces");
  if (!isValid(result)) throw KernelError("Split Face: the faces could not be split along those curves");
  return result;
}

TopoDS_Shape draft(const TopoDS_Shape& body, const std::vector<TopoDS_Shape>& faces, Vec3 pullDir, Vec3 planeOrigin,
                   double angle, bool withTangentFaces, int fixedEdge) {
  if (faces.empty()) throw KernelError("Draft: select the faces to tilt");
  if (std::abs(angle) < 1e-9) throw KernelError("Draft: the angle must not be zero");
  if (std::abs(angle) >= 1.5) throw KernelError("Draft: the angle must be less than 85 degrees");
  const gp_Dir dir(pullDir.x, pullDir.y, pullDir.z);
  const gp_Pln neutral(gp_Pnt(planeOrigin.x, planeOrigin.y, planeOrigin.z), dir);
  TopoDS_Shape result = guarded("Draft", [&]() -> TopoDS_Shape {
    BRepOffsetAPI_DraftAngle d(body);
    for (const auto& f : faces) {
      gp_Pln own = neutral;
      if (fixedEdge != 0) {
        // The face's own lowest (or highest) point along the pull: its plane.
        double lo = 1e300, hi = -1e300;
        for (TopExp_Explorer v(f, TopAbs_VERTEX); v.More(); v.Next()) {
          const double h = gp_Vec(BRep_Tool::Pnt(TopoDS::Vertex(v.Current())).XYZ()).Dot(gp_Vec(dir));
          lo = std::min(lo, h);
          hi = std::max(hi, h);
        }
        if (lo > hi) throw KernelError("Draft: a face has no corners to keep");
        own = gp_Pln(gp_Pnt((gp_Vec(dir) * (fixedEdge == 1 ? lo : hi)).XYZ()), dir);
      }
      d.Add(TopoDS::Face(f), dir, angle, own, withTangentFaces);
      if (!d.AddDone()) throw KernelError("Draft: a face cannot be drafted in that direction (is it parallel to the plane?)");
    }
    d.Build();
    return d.IsDone() ? d.Shape() : TopoDS_Shape();
  });
  if (!isValid(result)) throw KernelError("Draft: could not tilt those faces by that angle");
  return result;
}

TopoDS_Shape draftPartingLine(const TopoDS_Shape& body, const std::vector<TopoDS_Shape>& facesIn, const TopoDS_Shape& parting,
                              std::optional<Vec3> carry, Vec3 pullDir, double angle, double angle2, bool bothSides) {
  if (parting.IsNull() || !TopExp_Explorer(parting, TopAbs_EDGE).More())
    throw KernelError("Draft: pick the parting line (edges, or a sketch)");
  for (double a : {angle, angle2}) {
    if (std::abs(a) < 1e-9) throw KernelError("Draft: the angles must not be zero");
    if (std::abs(a) >= 1.5) throw KernelError("Draft: the angles must be less than 85 degrees");
  }
  const gp_Dir dir(pullDir.x, pullDir.y, pullDir.z);
  std::vector<TopoDS_Shape> faces = facesIn;
  if (faces.empty()) {
    if (carry) throw KernelError("Draft: select the faces the parting line crosses");
    // No faces picked: the faces along the parting edges (not those square to the pull).
    TopTools_IndexedDataMapOfShapeListOfShape owners;
    TopExp::MapShapesAndAncestors(body, TopAbs_EDGE, TopAbs_FACE, owners);
    TopTools_MapOfShape seen;
    for (TopExp_Explorer e(parting, TopAbs_EDGE); e.More(); e.Next()) {
      const int i = owners.FindIndex(e.Current());
      if (i == 0) continue;
      for (const auto& f : owners(i)) {
        BRepAdaptor_Surface sa(TopoDS::Face(f));
        if (sa.GetType() == GeomAbs_Plane && std::abs(sa.Plane().Axis().Direction().Dot(dir)) > 0.999) continue;
        if (seen.Add(f)) faces.push_back(f);
      }
    }
    if (faces.empty()) throw KernelError("Draft: the parting edges are not on this body");
  }
  // The parting surface, right through the body: a sketch's curves carried
  // along its normal, or the plane the picked edges lie in.
  TopoDS_Shape tool;
  if (carry) {
    tool = sweptThrough(body, parting, gp_Dir(carry->x, carry->y, carry->z));
  } else {
    Bnd_Box pb;
    BRepBndLib::Add(parting, pb);
    const double ptol = std::max(1e-6, 1e-6 * std::sqrt(pb.SquareExtent())) * 100;
    // Edges all in one straight line lie in many planes: the one leaning
    // with the line, as near square to the pull as it can be.
    std::vector<gp_Pnt> pts;
    for (TopExp_Explorer e(parting, TopAbs_EDGE); e.More(); e.Next()) {
      BRepAdaptor_Curve c(TopoDS::Edge(e.Current()));
      for (int k = 0; k <= 4; ++k) pts.push_back(c.Value(c.FirstParameter() + (c.LastParameter() - c.FirstParameter()) * k / 4));
    }
    gp_Vec span(pts.front(), pts.back());
    for (const auto& q : pts)
      if (gp_Vec(pts.front(), q).Magnitude() > span.Magnitude()) span = gp_Vec(pts.front(), q);
    bool straight = span.Magnitude() > ptol;
    for (const auto& q : pts)
      straight = straight && gp_Vec(pts.front(), q).Crossed(span.Normalized()).Magnitude() < ptol;
    gp_Pln pln;
    if (straight) {
      const gp_Vec t = span.Normalized();
      const gp_Vec lean = gp_Vec(dir) - t * gp_Vec(dir).Dot(t);
      if (lean.Magnitude() < 1e-6) throw KernelError("Draft: the parting line runs along the pull direction");
      pln = gp_Pln(pts.front(), gp_Dir(lean));
    } else {
      BRepLib_FindSurface fs(parting, ptol, true);
      if (!fs.Found()) throw KernelError("Draft: the parting edges must lie in one plane (or use a sketch)");
      pln = Handle(Geom_Plane)::DownCast(fs.Surface())->Pln();
    }
    if (std::abs(pln.Axis().Direction().Dot(dir)) < 0.1)
      throw KernelError("Draft: the parting edges' plane must not run along the pull direction");
    tool = planeFaceOver(body, pln);
  }
  // The body cut into its parts there (a mould's halves): each face then
  // meets the cut, not its other half, at the line (tilting one half of a
  // flat face would tilt the other half with it).
  TopoDS_Shape parts;
  std::vector<TopoDS_Shape> pieces;
  guarded("Draft", [&]() -> TopoDS_Shape {
    BRepAlgoAPI_Splitter sp;
    TopTools_ListOfShape args, tools;
    args.Append(body);
    tools.Append(tool);
    sp.SetArguments(args);
    sp.SetTools(tools);
    sp.Build();
    if (sp.HasErrors()) return TopoDS_Shape();
    parts = sp.Shape();
    for (const auto& f : faces) {
      const TopTools_ListOfShape& now = sp.Modified(f);
      if (!now.IsEmpty()) for (const auto& g : now) pieces.push_back(g);
      else if (!sp.IsDeleted(f)) pieces.push_back(f);
    }
    return parts;
  });
  int solids = 0;
  for (TopExp_Explorer x(parts, TopAbs_SOLID); x.More(); x.Next()) ++solids;
  if (solids < 2) throw KernelError("Draft: the parting line does not cut the body in two");
  Bnd_Box box;
  BRepBndLib::Add(body, box);
  const double tol = std::max(1e-6, 1e-6 * std::sqrt(box.SquareExtent()));
  // A piece's stretch of the line: its edges lying on the parting surface.
  auto onTool = [&](const TopoDS_Edge& e) {
    BRepAdaptor_Curve c(e);
    for (double t : {c.FirstParameter(), (c.FirstParameter() + c.LastParameter()) / 2, c.LastParameter()}) {
      BRepExtrema_DistShapeShape d(BRepBuilderAPI_MakeVertex(c.Value(t)).Vertex(), tool);
      if (!d.IsDone() || d.Value() > tol * 100) return false;
    }
    return true;
  };
  struct Tilt {
    TopoDS_Face face;
    gp_Dir dir;
    double angle;
    gp_Pln neutral;
  };
  std::vector<Tilt> tilts;
  int above = 0;
  for (const auto& fs : pieces) {
    const TopoDS_Face f = TopoDS::Face(fs);
    TopoDS_Compound own;
    BRep_Builder bb;
    bb.MakeCompound(own);
    std::vector<gp_Pnt> pts;
    for (TopExp_Explorer e(f, TopAbs_EDGE); e.More(); e.Next())
      if (onTool(TopoDS::Edge(e.Current()))) {
        bb.Add(own, e.Current());
        BRepAdaptor_Curve c(TopoDS::Edge(e.Current()));
        for (int k = 0; k <= 4; ++k) pts.push_back(c.Value(c.FirstParameter() + (c.LastParameter() - c.FirstParameter()) * k / 4));
      }
    if (pts.empty()) throw KernelError("Draft: a face does not meet the parting line");
    // The plane of its stretch of the line (leaning with a straight stretch,
    // as near square to the pull as it can be).
    gp_Vec span(pts.front(), pts.back());
    for (const auto& q : pts)
      if (gp_Vec(pts.front(), q).Magnitude() > span.Magnitude()) span = gp_Vec(pts.front(), q);
    if (span.Magnitude() < tol) throw KernelError("Draft: a face's parting line is too short");
    const gp_Dir t(span);
    bool straight = true;
    for (const auto& q : pts) straight = straight && gp_Vec(pts.front(), q).Crossed(gp_Vec(t)).Magnitude() < tol * 100;
    gp_Dir m;
    if (straight) {
      const gp_Vec lean = gp_Vec(dir) - gp_Vec(t) * gp_Vec(dir).Dot(gp_Vec(t));
      if (lean.Magnitude() < 1e-6) throw KernelError("Draft: a face's parting line runs along the pull direction");
      m = gp_Dir(lean);
    } else {
      BRepLib_FindSurface fs2(own, tol * 100, true);
      if (!fs2.Found()) throw KernelError("Draft: a face's stretch of the parting line must lie in one plane");
      m = Handle(Geom_Plane)::DownCast(fs2.Surface())->Axis().Direction();
      if (std::abs(gp_Vec(m).Dot(gp_Vec(dir))) < 0.1)
        throw KernelError("Draft: a face's parting line must not run along the pull direction");
    }
    if (gp_Vec(m).Dot(gp_Vec(dir)) < 0) m.Reverse();
    GProp_GProps g;
    BRepGProp::SurfaceProperties(f, g);
    if (gp_Vec(pts.front(), g.CentreOfMass()).Dot(gp_Vec(m)) > 0) {
      tilts.push_back({f, dir, angle, gp_Pln(pts.front(), m)});
      ++above;
    } else if (bothSides) {
      tilts.push_back({f, dir.Reversed(), angle2, gp_Pln(pts.front(), m.Reversed())});
    }
  }
  if (above == 0 && !bothSides) throw KernelError("Draft: no face lies on the pull side of the parting line");
  // Each part drafted on its own, then the parts joined again.
  TopoDS_Shape result;
  for (TopExp_Explorer x(parts, TopAbs_SOLID); x.More(); x.Next()) {
    const TopoDS_Shape part = x.Current();
    TopTools_IndexedMapOfShape mine;
    TopExp::MapShapes(part, TopAbs_FACE, mine);
    TopoDS_Shape drafted = part;
    if (std::any_of(tilts.begin(), tilts.end(), [&](const Tilt& t) { return mine.Contains(t.face); })) {
      drafted = guarded("Draft", [&]() -> TopoDS_Shape {
        BRepOffsetAPI_DraftAngle d(part);
        for (const auto& t : tilts) {
          if (!mine.Contains(t.face)) continue;
          d.Add(t.face, t.dir, t.angle, t.neutral, false);
          if (!d.AddDone()) return TopoDS_Shape();
        }
        d.Build();
        return d.IsDone() ? d.Shape() : TopoDS_Shape();
      });
      if (drafted.IsNull() || !isValid(drafted))
        throw KernelError("Draft: a face cannot be tilted about the parting line by that angle");
    }
    result = result.IsNull() ? drafted : boolean(BooleanOp::Join, result, drafted);
  }
  if (!isValid(result)) throw KernelError("Draft: could not tilt those faces by that angle about the parting line");
  return result;
}

TopoDS_Shape pressPull(const TopoDS_Shape& body, const std::vector<TopoDS_Shape>& faces, double distance) {
  if (faces.empty()) throw KernelError("Press Pull: select a face");
  if (std::abs(distance) < 1e-9) throw KernelError("Press Pull: the distance must not be zero");
  // Curved faces are offset (as Offset Face does); flat ones are pushed or pulled.
  for (const auto& fs : faces)
    if (BRepAdaptor_Surface(TopoDS::Face(fs)).GetType() != GeomAbs_Plane) return offsetFaces(body, faces, distance);
  TopoDS_Shape result = body;
  for (const auto& fs : faces) {
    const TopoDS_Face& f = TopoDS::Face(fs);
    BRepAdaptor_Surface surf(f);
    gp_Dir n = surf.Plane().Axis().Direction();
    if (f.Orientation() == TopAbs_REVERSED) n.Reverse();
    const TopoDS_Shape prism = guarded("Press Pull", [&] { return BRepPrimAPI_MakePrism(f, gp_Vec(n) * distance).Shape(); });
    result = boolean(distance > 0 ? BooleanOp::Join : BooleanOp::Cut, result, prism);
  }
  return result;
}

bool overlaps(const TopoDS_Shape& a, const TopoDS_Shape& b) {
  if (a.IsNull() || b.IsNull()) return false;
  Bnd_Box ba, bb;
  BRepBndLib::Add(a, ba);
  BRepBndLib::Add(b, bb);
  if (ba.IsOut(bb)) return false;
  try {
    BRepAlgoAPI_Common common(a, b);
    if (!common.IsDone()) return false;
    GProp_GProps g;
    BRepGProp::VolumeProperties(common.Shape(), g);
    return g.Mass() > 1e-6;
  } catch (const Standard_Failure&) {
    return false;
  }
}

TopoDS_Shape boolean(BooleanOp op, const TopoDS_Shape& target, const TopoDS_Shape& tool) {
  if (target.IsNull() || tool.IsNull()) throw KernelError("boolean needs two bodies");
  const char* what = op == BooleanOp::Join ? "Join" : op == BooleanOp::Cut ? "Cut" : "Intersect";
  TopoDS_Shape result = guarded(what, [&]() -> TopoDS_Shape {
    std::unique_ptr<BRepAlgoAPI_BooleanOperation> algo;
    switch (op) {
      case BooleanOp::Join: algo = std::make_unique<BRepAlgoAPI_Fuse>(target, tool); break;
      case BooleanOp::Cut: algo = std::make_unique<BRepAlgoAPI_Cut>(target, tool); break;
      case BooleanOp::Intersect: algo = std::make_unique<BRepAlgoAPI_Common>(target, tool); break;
    }
    if (!algo->IsDone() || algo->HasErrors()) return TopoDS_Shape();
    ShapeUpgrade_UnifySameDomain unify(algo->Shape(), true, true, false);
    unify.Build();
    return unify.Shape();
  });
  if (!TopExp_Explorer(result, TopAbs_SOLID).More())
    throw KernelError(std::string(what) + " leaves no solid");
  return result;
}

bool isValid(const TopoDS_Shape& s) {
  if (s.IsNull()) return false;
  BRepCheck_Analyzer a(s);
  return a.IsValid();
}

namespace {
// A flat face's area from its boundary (Green's theorem, four Gauss points
// on each of many steps along every edge); -1 when the face is not flat.
double flatFaceArea(const TopoDS_Face& f) {
  const BRepAdaptor_Surface surf(f, false);
  if (surf.GetType() != GeomAbs_Plane) return -1;
  const gp_Pln pl = surf.Plane();
  const gp_Pnt o = pl.Location();
  const gp_Vec n(pl.Axis().Direction());
  static const double gx[4] = {-0.8611363115940526, -0.3399810435848563, 0.3399810435848563, 0.8611363115940526};
  static const double gw[4] = {0.3478548451374538, 0.6521451548625461, 0.6521451548625461, 0.3478548451374538};
  double total = 0;
  for (TopExp_Explorer ex(f, TopAbs_EDGE); ex.More(); ex.Next()) {
    const TopoDS_Edge e = TopoDS::Edge(ex.Current());
    if (BRep_Tool::Degenerated(e)) continue;
    const BRepAdaptor_Curve c(e);
    const double t0 = c.FirstParameter(), t1 = c.LastParameter();
    if (!std::isfinite(t0) || !std::isfinite(t1)) return -1;
    const GeomAbs_CurveType type = c.GetType();
    const int steps = type == GeomAbs_Line ? 1 : type == GeomAbs_Circle || type == GeomAbs_Ellipse ? 64 : 512;
    double sum = 0;
    for (int k = 0; k < steps; ++k) {
      const double a = t0 + (t1 - t0) * k / steps, b = t0 + (t1 - t0) * (k + 1) / steps;
      for (int g = 0; g < 4; ++g) {
        gp_Pnt p;
        gp_Vec d;
        c.D1((a + b) / 2 + gx[g] * (b - a) / 2, p, d);
        sum += gw[g] * (b - a) / 2 * gp_Vec(o, p).Crossed(d).Dot(n);
      }
    }
    total += e.Orientation() == TopAbs_REVERSED ? -sum : sum;
  }
  return std::abs(total) / 2;
}
} // namespace

MassProperties massProperties(const TopoDS_Shape& s) {
  MassProperties m;
  if (s.IsNull()) return m;
  GProp_GProps vol, surf;
  BRepGProp::SurfaceProperties(s, surf);
  m.area = surf.Mass();
  // Free-form (B-spline, Bezier) faces: the adaptive integration, which the
  // fixed-order one is not accurate enough for on rational surfaces.
  bool freeForm = false;
  for (TopExp_Explorer fx(s, TopAbs_FACE); fx.More() && !freeForm; fx.Next()) {
    const GeomAbs_SurfaceType t = BRepAdaptor_Surface(TopoDS::Face(fx.Current()), false).GetType();
    freeForm = t == GeomAbs_BSplineSurface || t == GeomAbs_BezierSurface;
  }
  // Edges that are free-form curves (a spline profile's sides and caps): the
  // fixed-order integration takes each edge whole and can be 1% off; the
  // Gauss-Kronrod one goes span by span.
  bool splineEdges = false;
  if (!freeForm)
    for (TopExp_Explorer ex(s, TopAbs_EDGE); ex.More() && !splineEdges; ex.Next()) {
      const TopoDS_Edge e = TopoDS::Edge(ex.Current());
      if (BRep_Tool::Degenerated(e)) continue;
      const GeomAbs_CurveType t = BRepAdaptor_Curve(e).GetType();
      splineEdges = t == GeomAbs_BSplineCurve || t == GeomAbs_BezierCurve || t == GeomAbs_OtherCurve || t == GeomAbs_OffsetCurve;
    }
  // The area too: a flat face bounded by spline edges is integrated round
  // its boundary in small steps (the fixed-order integration over the face
  // can be 0.1% off there, and the adaptive one is worse).
  if (splineEdges) {
    double area = 0;
    for (TopExp_Explorer fx(s, TopAbs_FACE); fx.More(); fx.Next()) {
      const TopoDS_Face f = TopoDS::Face(fx.Current());
      const double flat = flatFaceArea(f);
      if (flat >= 0) {
        area += flat;
        continue;
      }
      // A swept spline (the side of an extruded or revolved spline profile)
      // is integrated span by span once it is a B-spline surface.
      TopoDS_Shape face = f;
      const GeomAbs_SurfaceType t = BRepAdaptor_Surface(f, false).GetType();
      if (t == GeomAbs_SurfaceOfExtrusion || t == GeomAbs_SurfaceOfRevolution || t == GeomAbs_OffsetSurface ||
          t == GeomAbs_OtherSurface) {
        try {
          BRepBuilderAPI_NurbsConvert conv(f, true);
          if (conv.IsDone() && !conv.Shape().IsNull()) face = conv.Shape();
        } catch (const Standard_Failure&) {
        }
      }
      GProp_GProps g;
      BRepGProp::SurfaceProperties(face, g);
      area += g.Mass();
    }
    m.area = area;
  }
  // A surface body (no solid) has no volume; its centre is the area's.
  if (!TopExp_Explorer(s, TopAbs_SOLID).More()) {
    const gp_Pnt c = surf.CentreOfMass();
    m.centerOfMass = {c.X(), c.Y(), c.Z()};
    return m;
  }
  if (freeForm) BRepGProp::VolumeProperties(s, vol, 1e-9, true);
  else if (splineEdges) BRepGProp::VolumePropertiesGK(s, vol, 1e-10, false, true, true);   // (and the centre of mass)
  else BRepGProp::VolumeProperties(s, vol);
  m.volume = vol.Mass();
  const gp_Pnt c = vol.CentreOfMass();
  m.centerOfMass = {c.X(), c.Y(), c.Z()};
  return m;
}

BoundingBox boundingBox(const TopoDS_Shape& s) {
  BoundingBox b;
  if (s.IsNull()) return b;
  Bnd_Box box;
  BRepBndLib::AddOptimal(s, box, /*useTriangulation=*/false, /*useShapeTolerance=*/false);
  double x0, y0, z0, x1, y1, z1;
  box.Get(x0, y0, z0, x1, y1, z1);
  b.min = {x0, y0, z0};
  b.max = {x1, y1, z1};
  return b;
}

std::optional<SurfacePoint> pointOnBody(const TopoDS_Shape& body, Vec3 p) {
  const TopoDS_Vertex v = BRepBuilderAPI_MakeVertex(pnt(p)).Vertex();
  TopoDS_Face best;
  double bestD = 1e300;
  for (TopExp_Explorer f(body, TopAbs_FACE); f.More(); f.Next()) {
    BRepExtrema_DistShapeShape d(v, f.Current());
    if (d.IsDone() && d.NbSolution() > 0 && d.Value() < bestD) {
      bestD = d.Value();
      best = TopoDS::Face(f.Current());
    }
  }
  if (best.IsNull()) return std::nullopt;
  BRepAdaptor_Surface s(best, true);
  GeomAPI_ProjectPointOnSurf proj(pnt(p), BRep_Tool::Surface(best));
  if (proj.NbPoints() == 0) return std::nullopt;
  double u = 0, w = 0;
  proj.LowerDistanceParameters(u, w);
  BRepLProp_SLProps props(s, u, w, 1, 1e-7);
  if (!props.IsNormalDefined()) return std::nullopt;
  gp_Dir n = props.Normal();
  if (best.Orientation() == TopAbs_REVERSED) n.Reverse();
  const gp_Pnt q = props.Value();
  return SurfacePoint{{q.X(), q.Y(), q.Z()}, {n.X(), n.Y(), n.Z()}};
}

int smoothPatchCount(const TopoDS_Shape& s) {
  TopTools_IndexedMapOfShape faces;
  TopExp::MapShapes(s, TopAbs_FACE, faces);
  const int n = faces.Extent();
  std::vector<int> parent(n + 1);
  for (int i = 0; i <= n; ++i) parent[i] = i;
  std::function<int(int)> root = [&](int i) { return parent[i] == i ? i : parent[i] = root(parent[i]); };
  // Same surface: the same geometry object at the same placement.
  auto sameSurface = [&](int a, int b) {
    TopLoc_Location la, lb;
    const Handle(Geom_Surface) sa = BRep_Tool::Surface(TopoDS::Face(faces(a)), la);
    const Handle(Geom_Surface) sb = BRep_Tool::Surface(TopoDS::Face(faces(b)), lb);
    return !sa.IsNull() && sa == sb && la.IsEqual(lb);
  };
  TopTools_IndexedDataMapOfShapeListOfShape edgeFaces;
  TopExp::MapShapesAndAncestors(s, TopAbs_EDGE, TopAbs_FACE, edgeFaces);
  for (int e = 1; e <= edgeFaces.Extent(); ++e) {
    std::vector<int> fs;
    for (const auto& f : edgeFaces(e)) {
      const int k = faces.FindIndex(f);
      if (k > 0 && std::find(fs.begin(), fs.end(), k) == fs.end()) fs.push_back(k);
    }
    for (size_t a = 0; a < fs.size(); ++a)
      for (size_t b = a + 1; b < fs.size(); ++b)
        if (sameSurface(fs[a], fs[b])) parent[root(fs[a])] = root(fs[b]);
  }
  int count = 0;
  for (int i = 1; i <= n; ++i) count += root(i) == i;
  return count;
}

std::vector<TopoDS_Shape> tangentFaces(const TopoDS_Shape& body, const std::vector<TopoDS_Shape>& faces, double angleTol) {
  TopTools_IndexedDataMapOfShapeListOfShape edgeFaces;
  TopExp::MapShapesAndAncestors(body, TopAbs_EDGE, TopAbs_FACE, edgeFaces);
  // The outward normal of `face` at the middle of `edge` (on it).
  auto normalAt = [](const TopoDS_Face& face, const TopoDS_Edge& edge) -> std::optional<gp_Dir> {
    try {
      BRepAdaptor_Curve2d c2(edge, face);
      const gp_Pnt2d uv = c2.Value((c2.FirstParameter() + c2.LastParameter()) / 2);
      BRepAdaptor_Surface s(face, false);
      BRepLProp_SLProps p(s, uv.X(), uv.Y(), 1, 1e-9);
      if (!p.IsNormalDefined()) return std::nullopt;
      gp_Dir n = p.Normal();
      if (face.Orientation() == TopAbs_REVERSED) n.Reverse();
      return n;
    } catch (const Standard_Failure&) {
      return std::nullopt;
    }
  };
  TopTools_IndexedMapOfShape seen;
  std::vector<TopoDS_Shape> out, todo;
  for (const auto& f : faces)
    if (!f.IsNull() && seen.Add(f)) {
      out.push_back(f);
      todo.push_back(f);
    }
  while (!todo.empty()) {
    const TopoDS_Face f = TopoDS::Face(todo.back());
    todo.pop_back();
    for (TopExp_Explorer ex(f, TopAbs_EDGE); ex.More(); ex.Next()) {
      const TopoDS_Edge e = TopoDS::Edge(ex.Current());
      if (BRep_Tool::Degenerated(e)) continue;
      const int i = edgeFaces.FindIndex(e);
      if (i == 0) continue;
      for (TopTools_ListIteratorOfListOfShape it(edgeFaces(i)); it.More(); it.Next()) {
        const TopoDS_Face g = TopoDS::Face(it.Value());
        if (g.IsSame(f) || seen.Contains(g)) continue;
        const auto na = normalAt(f, e), nb = normalAt(g, e);
        if (!na || !nb || na->Angle(*nb) > angleTol) continue;
        seen.Add(g);
        out.push_back(g);
        todo.push_back(g);
      }
    }
  }
  return out;
}

std::vector<TopoDS_Shape> tangentChain(const TopoDS_Shape& body, const TopoDS_Shape& edge, double angleTol) {
  std::vector<TopoDS_Shape> chain;
  if (body.IsNull() || edge.IsNull() || edge.ShapeType() != TopAbs_EDGE) return chain;
  TopTools_IndexedDataMapOfShapeListOfShape vertexEdges;
  TopExp::MapShapesAndAncestors(body, TopAbs_VERTEX, TopAbs_EDGE, vertexEdges);
  // The unit tangent of e at its end on v, pointing along e away from v.
  auto awayTangent = [](const TopoDS_Edge& e, const TopoDS_Vertex& v, gp_Vec& t) {
    BRepAdaptor_Curve c(e);
    const double f = c.FirstParameter(), l = c.LastParameter();
    const gp_Pnt pv = BRep_Tool::Pnt(v);
    const bool atStart = c.Value(f).SquareDistance(pv) <= c.Value(l).SquareDistance(pv);
    gp_Pnt p;
    gp_Vec d;
    c.D1(atStart ? f : l, p, d);
    if (d.Magnitude() < 1e-12) return false;
    t = (atStart ? d : d.Reversed()).Normalized();
    return true;
  };
  const double cosTol = std::cos(angleTol);
  TopTools_IndexedMapOfShape seen;
  seen.Add(edge);
  chain.push_back(edge);
  for (size_t k = 0; k < chain.size(); ++k) {
    const TopoDS_Edge e = TopoDS::Edge(chain[k]);
    for (TopExp_Explorer vx(e, TopAbs_VERTEX); vx.More(); vx.Next()) {
      const TopoDS_Vertex v = TopoDS::Vertex(vx.Current());
      if (!vertexEdges.Contains(v)) continue;
      gp_Vec t1;
      if (!awayTangent(e, v, t1)) continue;
      for (const TopoDS_Shape& n : vertexEdges.FindFromKey(v)) {
        if (seen.Contains(n) || BRep_Tool::Degenerated(TopoDS::Edge(n))) continue;
        gp_Vec t2;
        if (!awayTangent(TopoDS::Edge(n), v, t2)) continue;
        // Smooth: leaving v along n continues straight on from arriving along e.
        if (t1.Dot(t2) <= -cosTol) {
          seen.Add(n);
          chain.push_back(n);
        }
      }
    }
  }
  return chain;
}

TopologyCounts topologyCounts(const TopoDS_Shape& s) {
  TopologyCounts t;
  if (s.IsNull()) return t;
  auto count = [&](TopAbs_ShapeEnum type) {
    TopTools_IndexedMapOfShape map;
    TopExp::MapShapes(s, type, map);
    return map.Extent();
  };
  t.solids = count(TopAbs_SOLID);
  t.shells = count(TopAbs_SHELL);
  t.faces = count(TopAbs_FACE);
  t.edges = count(TopAbs_EDGE);
  t.vertices = count(TopAbs_VERTEX);
  return t;
}

} // namespace tsr::kernel
