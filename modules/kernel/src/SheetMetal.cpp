// Sheet metal (SHEET METAL tab): walls of one thickness joined by round bends.
// The folded body is built directly; the document keeps the flat pattern
// beside it, grown strip by strip as flanges are added (see DocCommands).
#include <BRepAlgoAPI_Splitter.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <TopTools_ListOfShape.hxx>
#include "tsr/kernel/Kernel.h"

#include <BRepAdaptor_Surface.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRepPrimAPI_MakeRevol.hxx>
#include <BRep_Tool.hxx>
#include <GProp_GProps.hxx>
#include <ShapeUpgrade_UnifySameDomain.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopoDS.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <gp_Ax1.hxx>
#include <gp_Pln.hxx>
#include <gp_Trsf.hxx>

#include <cmath>
#include <numbers>

namespace tsr::kernel {

namespace {

gp_Dir outwardNormal(const TopoDS_Face& f) {
  BRepAdaptor_Surface s(f, true);
  if (s.GetType() != GeomAbs_Plane) throw KernelError("Flange: the faces beside the edge must be flat");
  gp_Dir n = s.Plane().Axis().Direction();
  if (f.Orientation() == TopAbs_REVERSED) n.Reverse();
  return n;
}

double area(const TopoDS_Shape& s) {
  GProp_GProps g;
  BRepGProp::SurfaceProperties(s, g);
  return g.Mass();
}

gp_Pnt centroid(const TopoDS_Shape& s) {
  GProp_GProps g;
  BRepGProp::SurfaceProperties(s, g);
  return g.CentreOfMass();
}

TopoDS_Shape fuseClean(const TopoDS_Shape& a, const TopoDS_Shape& b) {
  BRepAlgoAPI_Fuse fuse(a, b);
  if (!fuse.IsDone()) throw KernelError("Flange: the kernel could not join the flange to the body");
  ShapeUpgrade_UnifySameDomain unify(fuse.Shape(), true, true, false);
  unify.Build();
  return unify.Shape();
}

Vec3 v3(const gp_XYZ& p) { return {p.X(), p.Y(), p.Z()}; }

}  // namespace

TopoDS_Shape sheetBase(const std::vector<TopoDS_Shape>& faces, Vec3 normal, double thickness, bool flip) {
  try {
    if (faces.empty()) throw KernelError("Flange: no profile to make a sheet from");
    if (thickness <= 0) throw KernelError("Flange: the thickness must be more than zero");
    gp_Vec d(normal.x, normal.y, normal.z);
    d.Normalize();
    if (flip) d.Reverse();
    TopoDS_Shape out;
    for (const auto& f : faces) {
      BRepPrimAPI_MakePrism prism(f, d * thickness, true);
      if (!prism.IsDone()) throw KernelError("Flange: the kernel could not thicken a profile");
      out = out.IsNull() ? prism.Shape() : fuseClean(out, prism.Shape());
    }
    return out;
  } catch (const Standard_Failure& e) {
    throw KernelError(std::string("Flange failed: ") + (e.GetMessageString() ? e.GetMessageString() : "kernel error"));
  }
}

EdgeFlange edgeFlange(const TopoDS_Shape& body, const TopoDS_Shape& edgeShape, double thickness, double radius,
                      double angle, double height, bool flip) {
  try {
    if (edgeShape.IsNull() || edgeShape.ShapeType() != TopAbs_EDGE) throw KernelError("Flange: click an edge");
    const TopoDS_Edge edge = TopoDS::Edge(edgeShape);
    BRepAdaptor_Curve c(edge);
    if (c.GetType() != GeomAbs_Line) throw KernelError("Flange: the edge must be straight");
    if (radius < 0) throw KernelError("Flange: the bend radius cannot be negative");
    if (angle <= 1e-6 || angle >= std::numbers::pi - 1e-6) throw KernelError("Flange: the angle must be between 0 and 180 deg");
    if (height < 0) throw KernelError("Flange: the height cannot be negative");

    TopTools_IndexedDataMapOfShapeListOfShape edgeFaces;
    TopExp::MapShapesAndAncestors(body, TopAbs_EDGE, TopAbs_FACE, edgeFaces);
    const int ei = edgeFaces.FindIndex(edge);
    if (ei == 0 || edgeFaces(ei).Extent() != 2) throw KernelError("Flange: the edge must lie between two faces of the body");
    const TopoDS_Face a = TopoDS::Face(edgeFaces(ei).First()), b = TopoDS::Face(edgeFaces(ei).Last());
    const gp_Dir na = outwardNormal(a), nb = outwardNormal(b);
    if (std::abs(na.Dot(nb)) > 1e-4) throw KernelError("Flange: the edge must be a square edge of the sheet");
    // Which face is the sheet's face (F) and which its side (S): going in
    // from F by half the thickness is inside the body, by a little more than
    // the thickness is past it.
    const gp_Pnt mid = c.Value((c.FirstParameter() + c.LastParameter()) / 2);
    BRepClass3d_SolidClassifier cls(body);
    auto inside = [&](const gp_Pnt& p) {
      cls.Perform(p, 1e-7);
      return cls.State() == TopAbs_IN;
    };
    auto fits = [&](const gp_Dir& nF, const gp_Dir& nS) {
      const double eps = std::max(1e-4, 0.05 * thickness);
      const gp_Pnt in = mid.Translated(-gp_Vec(nF) * (thickness / 2) - gp_Vec(nS) * eps);
      const gp_Pnt past = mid.Translated(-gp_Vec(nF) * (thickness + eps) - gp_Vec(nS) * eps);
      return inside(in) && !inside(past);
    };
    const bool aIsFace = fits(na, nb), bIsFace = fits(nb, na);
    if (!aIsFace && !bIsFace)
      throw KernelError("Flange: pick an edge along the top or bottom of the sheet's side (the sheet is not that thick there)");
    const bool useA = aIsFace && (!bIsFace || area(a) >= area(b));
    const gp_Dir nF = useA ? na : nb, nS = useA ? nb : na;
    // The bend's profile: the strip of the side from the edge through the
    // thickness (not the whole side face, which may run on into other bends).
    const gp_Pnt p0 = c.Value(c.FirstParameter()), p1 = c.Value(c.LastParameter());
    const gp_Vec down = -gp_Vec(nF) * thickness;
    BRepBuilderAPI_MakePolygon poly(p0, p1, p1.Translated(down), p0.Translated(down), true);
    BRepBuilderAPI_MakeFace mf(poly.Wire(), true);
    if (!mf.IsDone()) throw KernelError("Flange: the kernel could not make the bend profile");
    TopoDS_Face side = mf.Face();
    // Its normal outward, along nS.
    {
      BRepAdaptor_Surface sf(side, true);
      gp_Dir n = sf.Plane().Axis().Direction();
      if (side.Orientation() == TopAbs_REVERSED) n.Reverse();
      if (n.Dot(nS) < 0) side.Reverse();
    }
    const gp_Dir along = c.Line().Direction();
    const gp_Pnt e0 = c.Value(c.FirstParameter());
    // Bend toward -nF (away from the face the edge is on) unless flipped.
    const gp_Vec toward = flip ? gp_Vec(nF) : -gp_Vec(nF);
    const double axisDepth = flip ? radius : thickness + radius;
    const gp_Pnt axisPoint = e0.Translated(toward * axisDepth);
    const gp_Ax1 axis(axisPoint, along);
    // Turn the side face so it first moves outward (along nS).
    const double sign = gp_Vec(along).Crossed(-toward).Dot(gp_Vec(nS)) > 0 ? 1.0 : -1.0;
    const double turn = sign * angle;

    TopoDS_Shape result = body;
    BRepPrimAPI_MakeRevol rev(side, axis, turn, true);
    if (!rev.IsDone()) throw KernelError("Flange: the kernel could not make the bend");
    result = fuseClean(result, rev.Shape());
    gp_Trsf rot;
    rot.SetRotation(axis, turn);
    const TopoDS_Shape sideTurned = BRepBuilderAPI_Transform(side, rot, true).Shape();
    const gp_Dir wallDir = nS.Transformed(rot);
    if (height > 1e-9) {
      BRepPrimAPI_MakePrism wall(sideTurned, gp_Vec(wallDir) * height, true);
      if (!wall.IsDone()) throw KernelError("Flange: the kernel could not make the wall");
      result = fuseClean(result, wall.Shape());
    }
    if (!BRepCheck_Analyzer(result).IsValid()) throw KernelError("Flange: the result is not a valid solid");

    EdgeFlange out;
    out.folded = result;
    out.side = side;
    out.sideNormal = v3(nS.XYZ());
    out.axisPoint = v3(axisPoint.XYZ());
    out.axisDir = v3(along.XYZ());
    out.turn = turn;
    out.faceNormal = v3(nF.Transformed(rot).XYZ());
    // The new wall's middle, where later flanges on it are matched.
    const gp_Pnt sc = centroid(sideTurned);
    out.wallCentre = v3(sc.Translated(gp_Vec(wallDir) * (height / 2)).XYZ());
    out.parentNormal = v3(nF.XYZ());
    out.parentPoint = v3(mid.XYZ());   // on the edge: the wall it belongs to is the nearest
    return out;
  } catch (const Standard_Failure& e) {
    throw KernelError(std::string("Flange failed: ") + (e.GetMessageString() ? e.GetMessageString() : "kernel error"));
  }
}

TopoDS_Shape flatStrip(const TopoDS_Shape& side, Vec3 dir, double length) {
  try {
    if (length <= 1e-9) return {};
    gp_Vec d(dir.x, dir.y, dir.z);
    d.Normalize();
    BRepPrimAPI_MakePrism p(side, d * length, true);
    if (!p.IsDone()) throw KernelError("Flat Pattern: the kernel could not lay a flange flat");
    return p.Shape();
  } catch (const Standard_Failure& e) {
    throw KernelError(std::string("Flat Pattern failed: ") + (e.GetMessageString() ? e.GetMessageString() : "kernel error"));
  }
}

TopoDS_Shape fuseSheet(const TopoDS_Shape& a, const TopoDS_Shape& b) {
  if (a.IsNull()) return b;
  if (b.IsNull()) return a;
  try {
    return fuseClean(a, b);
  } catch (const Standard_Failure& e) {
    throw KernelError(std::string("Flat Pattern failed: ") + (e.GetMessageString() ? e.GetMessageString() : "kernel error"));
  }
}

TopoDS_Shape imprintLines(const TopoDS_Shape& body, const std::vector<std::pair<Vec3, Vec3>>& lines) {
  if (lines.empty()) return body;
  try {
    TopTools_ListOfShape args, tools;
    args.Append(body);
    for (const auto& [a, b] : lines) {
      const gp_Pnt p(a.x, a.y, a.z), q(b.x, b.y, b.z);
      if (p.Distance(q) < 1e-9) continue;
      tools.Append(BRepBuilderAPI_MakeEdge(p, q).Edge());
    }
    BRepAlgoAPI_Splitter split;
    split.SetArguments(args);
    split.SetTools(tools);
    split.SetFuzzyValue(1e-6);
    split.Build();
    if (!split.IsDone()) throw KernelError("Flat Pattern: the kernel could not draw the bend lines");
    // Only the solid comes back (loose bits of line outside it are dropped).
    for (TopExp_Explorer ex(split.Shape(), TopAbs_SOLID); ex.More(); ex.Next()) return ex.Current();
    return body;
  } catch (const Standard_Failure& e) {
    throw KernelError(std::string("Flat Pattern failed: ") + (e.GetMessageString() ? e.GetMessageString() : "kernel error"));
  }
}

}  // namespace tsr::kernel
