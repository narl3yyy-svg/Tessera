// Surface modelling (the SURFACE tab): results are faces and open shells
// (surface bodies), never solids, except Stitch closing a watertight shell.
#include "tsr/kernel/Kernel.h"

#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepGProp_Face.hxx>
#include <TopoDS_Iterator.hxx>
#include <GeomAPI_PointsToBSpline.hxx>
#include <Geom_BSplineCurve.hxx>
#include <Geom_Surface.hxx>
#include <TColgp_Array1OfPnt.hxx>
#include <BRepAlgoAPI_Splitter.hxx>
#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeSolid.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepBuilderAPI_Sewing.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepLib.hxx>
#include <BRepOffsetAPI_MakeFilling.hxx>
#include <BRepOffsetAPI_MakeOffsetShape.hxx>
#include <BRepOffsetAPI_MakePipe.hxx>
#include <BRepOffsetAPI_ThruSections.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRepPrimAPI_MakeRevol.hxx>
#include <BRepTools.hxx>
#include <GeomAPI_ProjectPointOnSurf.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <Geom2d_Curve.hxx>
#include <ShapeAnalysis_FreeBounds.hxx>
#include <ShapeFix_Shape.hxx>
#include <ShapeFix_Solid.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_HSequenceOfShape.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Shell.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Ax1.hxx>
#include <gp_Lin.hxx>
#include <Precision.hxx>
#include <gp_Pln.hxx>
#include <gp_Trsf.hxx>

#include <algorithm>
#include <array>
#include <numbers>
#include <cmath>
#include <map>

namespace tsr::kernel {

namespace {

gp_Vec vec(Vec3 v) { return gp_Vec(v.x, v.y, v.z); }

TopoDS_Wire asWire(const TopoDS_Shape& s) {
  if (s.ShapeType() == TopAbs_WIRE) return TopoDS::Wire(s);
  if (s.ShapeType() == TopAbs_EDGE) return BRepBuilderAPI_MakeWire(TopoDS::Edge(s)).Wire();
  if (s.ShapeType() == TopAbs_FACE) return BRepTools::OuterWire(TopoDS::Face(s));
  throw KernelError("expected a curve or a profile");
}

// The faces of `shapes` in one compound (a sewn shell when they share edges).
TopoDS_Shape joinFaces(const std::vector<TopoDS_Shape>& shapes) {
  std::vector<TopoDS_Shape> faces;
  for (const auto& s : shapes)
    for (TopExp_Explorer ex(s, TopAbs_FACE); ex.More(); ex.Next()) faces.push_back(ex.Current());
  if (faces.empty()) throw KernelError("no surface was made");
  if (faces.size() == 1) return faces.front();
  BRepBuilderAPI_Sewing sew(1e-6);
  for (const auto& f : faces) sew.Add(f);
  sew.Perform();
  TopoDS_Shape r = sew.SewedShape();
  if (r.IsNull()) {
    BRep_Builder b;
    TopoDS_Compound c;
    b.MakeCompound(c);
    for (const auto& f : faces) b.Add(c, f);
    return c;
  }
  return r;
}

template <class F>
TopoDS_Shape guarded(const char* what, F&& f) {
  try {
    return f();
  } catch (const KernelError&) {
    throw;
  } catch (const Standard_Failure& e) {
    throw KernelError(std::string(what) + " failed: " + (e.GetMessageString() ? e.GetMessageString() : "kernel error"));
  }
}

}  // namespace

bool isSurfaceBody(const TopoDS_Shape& s) {
  if (s.IsNull()) return false;
  TopExp_Explorer solids(s, TopAbs_SOLID);
  TopExp_Explorer faces(s, TopAbs_FACE);
  return !solids.More() && faces.More();
}

TopoDS_Shape surfaceExtrude(const std::vector<TopoDS_Shape>& curves, Vec3 dir, double forward, double back) {
  return guarded("Extrude", [&] {
    if (curves.empty()) throw KernelError("Extrude: no curves to extrude");
    gp_Vec d = vec(dir);
    if (d.Magnitude() < 1e-12) throw KernelError("Extrude: no direction");
    d.Normalize();
    if (std::abs(forward + back) < 1e-9) throw KernelError("Extrude: the distance must not be zero");
    std::vector<TopoDS_Shape> parts;
    for (const auto& c : curves) {
      TopoDS_Shape w = asWire(c);
      if (std::abs(back) > 1e-12) {
        gp_Trsf t;
        t.SetTranslation(-d * back);
        w = BRepBuilderAPI_Transform(w, t, true).Shape();
      }
      BRepPrimAPI_MakePrism prism(w, d * (forward + back), true);
      if (!prism.IsDone()) throw KernelError("Extrude: the kernel could not extrude a curve");
      parts.push_back(prism.Shape());
    }
    return joinFaces(parts);
  });
}

TopoDS_Shape surfaceRevolve(const std::vector<TopoDS_Shape>& curves, Vec3 origin, Vec3 dir, double angle, bool symmetric) {
  return guarded("Revolve", [&] {
    if (curves.empty()) throw KernelError("Revolve: no curves to revolve");
    if (std::abs(angle) < 1e-9) throw KernelError("Revolve: the angle must not be zero");
    const double full = 2 * std::numbers::pi;
    const double a = std::clamp(angle, -full, full);
    const gp_Ax1 ax(gp_Pnt(origin.x, origin.y, origin.z), gp_Dir(dir.x, dir.y, dir.z));
    std::vector<TopoDS_Shape> parts;
    for (const auto& c : curves) {
      TopoDS_Shape w = asWire(c);
      if (symmetric && std::abs(std::abs(a) - full) > 1e-9) {
        gp_Trsf t;
        t.SetRotation(ax, -a / 2);
        w = BRepBuilderAPI_Transform(w, t, true).Shape();
      }
      BRepPrimAPI_MakeRevol rev(w, ax, a, true);
      if (!rev.IsDone()) throw KernelError("Revolve: the kernel could not revolve a curve");
      parts.push_back(rev.Shape());
    }
    return joinFaces(parts);
  });
}

TopoDS_Shape surfaceLoft(const std::vector<TopoDS_Shape>& sections, bool ruled, bool closed) {
  return guarded("Loft", [&] {
    if (sections.size() < 2) throw KernelError("Loft: needs at least two sections");
    BRepOffsetAPI_ThruSections loft(false, ruled, 1e-6);
    loft.CheckCompatibility(true);
    for (const auto& s : sections) {
      if (s.ShapeType() == TopAbs_VERTEX) loft.AddVertex(TopoDS::Vertex(s));
      else loft.AddWire(asWire(s));
    }
    if (closed) loft.AddWire(asWire(sections.front()));
    loft.Build();
    if (!loft.IsDone()) throw KernelError("Loft: the kernel could not loft these sections");
    return loft.Shape();
  });
}

TopoDS_Shape surfaceSweep(const std::vector<TopoDS_Shape>& curves, const std::vector<TopoDS_Shape>& pathEdges) {
  return guarded("Sweep", [&] {
    if (curves.empty()) throw KernelError("Sweep: no profile curves");
    if (pathEdges.empty()) throw KernelError("Sweep: no path");
    Handle(TopTools_HSequenceOfShape) seq = new TopTools_HSequenceOfShape;
    for (const auto& e : pathEdges) seq->Append(e);
    Handle(TopTools_HSequenceOfShape) wires;
    ShapeAnalysis_FreeBounds::ConnectEdgesToWires(seq, 1e-6, false, wires);
    if (wires->Length() != 1) throw KernelError("Sweep: the path must be one connected chain of curves");
    const TopoDS_Wire path = TopoDS::Wire(wires->Value(1));
    std::vector<TopoDS_Shape> parts;
    for (const auto& c : curves) {
      BRepOffsetAPI_MakePipe pipe(path, asWire(c));
      pipe.Build();
      if (!pipe.IsDone()) throw KernelError("Sweep: the kernel could not sweep a curve along the path");
      parts.push_back(pipe.Shape());
    }
    return joinFaces(parts);
  });
}

TopoDS_Shape surfaceSweepRail(const std::vector<TopoDS_Shape>& curves, const std::vector<TopoDS_Shape>& pathEdges,
                              const std::vector<TopoDS_Shape>& railEdges, RailScaling mode) {
  return guarded("Sweep", [&] {
    if (curves.empty()) throw KernelError("Sweep: no profile curves");
    std::vector<TopoDS_Shape> parts;
    for (const auto& c : curves) parts.push_back(sweepWireAlongRail(asWire(c), pathEdges, railEdges, mode, false));
    return joinFaces(parts);
  });
}

TopoDS_Shape patch(const std::vector<TopoDS_Shape>& boundary, const std::vector<TopoDS_Shape>& guides) {
  return guarded("Patch", [&] {
    if (boundary.empty()) throw KernelError("Patch: click the edges round the opening (or pick a sketch profile)");
    Handle(TopTools_HSequenceOfShape) seq = new TopTools_HSequenceOfShape;
    for (const auto& e : boundary)
      for (TopExp_Explorer ex(e, TopAbs_EDGE); ex.More(); ex.Next()) seq->Append(ex.Current());
    Handle(TopTools_HSequenceOfShape) wires;
    ShapeAnalysis_FreeBounds::ConnectEdgesToWires(seq, 1e-4, false, wires);
    if (wires->Length() != 1 || !BRep_Tool::IsClosed(TopoDS::Wire(wires->Value(1))))
      throw KernelError("Patch: the edges must form one closed loop");
    const TopoDS_Wire w = TopoDS::Wire(wires->Value(1));
    // A flat loop (and no guides): an exact plane.
    if (guides.empty()) {
      BRepBuilderAPI_MakeFace flat(w, true);
      if (flat.IsDone()) return TopoDS_Shape(flat.Face());
    }
    BRepOffsetAPI_MakeFilling fill;
    for (TopExp_Explorer ex(w, TopAbs_EDGE); ex.More(); ex.Next()) fill.Add(TopoDS::Edge(ex.Current()), GeomAbs_C0);
    for (const auto& g : guides)
      for (TopExp_Explorer ex(g, TopAbs_EDGE); ex.More(); ex.Next())
        fill.Add(TopoDS::Edge(ex.Current()), GeomAbs_C0, false);   // inside: passed through, not a boundary
    fill.Build();
    if (!fill.IsDone()) throw KernelError("Patch: the kernel could not fill this loop");
    return fill.Shape();
  });
}

TopoDS_Shape patchTangent(const TopoDS_Shape& body, const std::vector<TopoDS_Shape>& edges,
                          const std::vector<TopoDS_Shape>& guides) {
  return guarded("Patch", [&] {
    if (edges.empty()) throw KernelError("Patch: click the edges round the opening");
    TopTools_IndexedDataMapOfShapeListOfShape edgeFaces;
    TopExp::MapShapesAndAncestors(body, TopAbs_EDGE, TopAbs_FACE, edgeFaces);
    // More iterations and a higher degree than the defaults: the tangency to
    // the faces round the opening is what this patch is for.
    BRepOffsetAPI_MakeFilling fill(3, 25, 8, false, 1e-5, 1e-4, 1e-3, 0.1, 12, 16);
    for (const auto& e : edges) {
      const int i = edgeFaces.FindIndex(e);
      if (i == 0 || edgeFaces(i).IsEmpty()) throw KernelError("Patch: an edge is not on the body");
      fill.Add(TopoDS::Edge(e), TopoDS::Face(edgeFaces(i).First()), GeomAbs_G1);
    }
    for (const auto& g : guides)
      for (TopExp_Explorer ex(g, TopAbs_EDGE); ex.More(); ex.Next())
        fill.Add(TopoDS::Edge(ex.Current()), GeomAbs_C0, false);
    fill.Build();
    if (!fill.IsDone()) throw KernelError("Patch: the kernel could not fill this loop smoothly");
    return fill.Shape();
  });
}

TopoDS_Shape offsetSurface(const std::vector<TopoDS_Shape>& faces, double distance) {
  return guarded("Offset", [&] {
    if (faces.empty()) throw KernelError("Offset: click the faces to offset");
    if (std::abs(distance) < 1e-9) throw KernelError("Offset: the distance must not be zero");
    const TopoDS_Shape src = joinFaces(faces);
    BRepOffsetAPI_MakeOffsetShape off;
    off.PerformByJoin(src, distance, 1e-6, BRepOffset_Skin, false, false, GeomAbs_Arc);
    if (!off.IsDone()) {
      // Faces one by one (they may not share edges).
      std::vector<TopoDS_Shape> parts;
      for (TopExp_Explorer ex(src, TopAbs_FACE); ex.More(); ex.Next()) {
        BRepOffsetAPI_MakeOffsetShape one;
        one.PerformBySimple(ex.Current(), distance);
        if (!one.IsDone()) throw KernelError("Offset: the kernel could not offset a face");
        parts.push_back(one.Shape());
      }
      return joinFaces(parts);
    }
    return off.Shape();
  });
}

TopoDS_Shape stitch(const std::vector<TopoDS_Shape>& bodies, double tolerance, bool* solid) {
  return guarded("Stitch", [&] {
    if (bodies.empty()) throw KernelError("Stitch: click the surface bodies to stitch");
    BRepBuilderAPI_Sewing sew(std::max(tolerance, 1e-7));
    int faces = 0;
    for (const auto& b : bodies)
      for (TopExp_Explorer ex(b, TopAbs_FACE); ex.More(); ex.Next()) {
        sew.Add(ex.Current());
        ++faces;
      }
    if (faces == 0) throw KernelError("Stitch: the bodies have no faces");
    sew.Perform();
    TopoDS_Shape r = sew.SewedShape();
    if (r.IsNull()) throw KernelError("Stitch: the kernel could not stitch these surfaces");
    if (solid) *solid = false;
    // A watertight shell becomes a solid, as in the familiar tool.
    if (r.ShapeType() == TopAbs_SHELL && sew.NbFreeEdges() == 0) {
      BRepBuilderAPI_MakeSolid ms(TopoDS::Shell(r));
      if (ms.IsDone()) {
        ShapeFix_Solid fix(ms.Solid());
        fix.Perform();
        const TopoDS_Shape s = fix.Solid();
        if (!s.IsNull() && BRepCheck_Analyzer(s).IsValid()) {
          if (solid) *solid = true;
          return s;
        }
      }
    }
    return r;
  });
}

std::vector<TopoDS_Shape> unstitch(const TopoDS_Shape& body) {
  std::vector<TopoDS_Shape> out;
  TopTools_IndexedMapOfShape faces;
  TopExp::MapShapes(body, TopAbs_FACE, faces);
  for (int i = 1; i <= faces.Extent(); ++i) out.push_back(faces(i));
  if (out.empty()) throw KernelError("Unstitch: the body has no faces");
  return out;
}

TopoDS_Shape trimSurface(const TopoDS_Shape& surface, const TopoDS_Shape& tool, const std::vector<Vec3>& removeAt) {
  return guarded("Trim", [&] {
    if (removeAt.empty()) throw KernelError("Trim: click the pieces of the surface to remove");
    TopTools_ListOfShape args, tools;
    args.Append(surface);
    tools.Append(tool);
    BRepAlgoAPI_Splitter split;
    split.SetArguments(args);
    split.SetTools(tools);
    split.Build();
    if (!split.IsDone()) throw KernelError("Trim: the kernel could not split the surface with this tool");
    const TopoDS_Shape pieces = split.Shape();
    // Faces next to each other, across the trimming line, are told apart by
    // which side of it they are; each click removes the face it lies on.
    std::vector<TopoDS_Shape> keep;
    int removed = 0;
    for (TopExp_Explorer ex(pieces, TopAbs_FACE); ex.More(); ex.Next()) {
      bool hit = false;
      for (const Vec3& p : removeAt) {
        BRepExtrema_DistShapeShape d(ex.Current(), BRepBuilderAPI_MakeVertex(gp_Pnt(p.x, p.y, p.z)).Vertex());
        if (d.IsDone() && d.Value() < 1e-4) {
          hit = true;
          break;
        }
      }
      if (hit) ++removed;
      else keep.push_back(ex.Current());
    }
    if (removed == 0) throw KernelError("Trim: none of the clicked points is on a piece of the surface");
    if (keep.empty()) throw KernelError("Trim: that would remove the whole surface");
    return joinFaces(keep);
  });
}

// A big flat face for the plane through `origin` square to `normal`, large
// enough to cut through `around`.
TopoDS_Shape planeTool(Vec3 origin, Vec3 normal, const TopoDS_Shape& around) {
  Bnd_Box box;
  BRepBndLib::Add(around, box);
  double size = 100;
  if (!box.IsVoid()) {
    double x0, y0, z0, x1, y1, z1;
    box.Get(x0, y0, z0, x1, y1, z1);
    const gp_Pnt c((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2);
    size = 4 * (std::hypot(x1 - x0, y1 - y0, z1 - z0) + c.Distance(gp_Pnt(origin.x, origin.y, origin.z))) + 1;
  }
  const gp_Pln pl(gp_Pnt(origin.x, origin.y, origin.z), gp_Dir(normal.x, normal.y, normal.z));
  return BRepBuilderAPI_MakeFace(pl, -size, size, -size, size).Face();
}

TopoDS_Shape extendSurface(const TopoDS_Shape& body, const std::vector<TopoDS_Shape>& edges, double distance) {
  return guarded("Extend", [&] {
    if (edges.empty()) throw KernelError("Extend: click the open edges to extend");
    if (distance <= 0) throw KernelError("Extend: the distance must be more than zero");
    TopTools_IndexedDataMapOfShapeListOfShape edgeFaces;
    TopExp::MapShapesAndAncestors(body, TopAbs_EDGE, TopAbs_FACE, edgeFaces);
    // Per face: which of its four parameter sides to extend.
    std::map<int, std::array<bool, 4>> sides;   // face index -> uMin, uMax, vMin, vMax
    TopTools_IndexedMapOfShape faceMap;
    TopExp::MapShapes(body, TopAbs_FACE, faceMap);
    for (const auto& e : edges) {
      const int ei = edgeFaces.FindIndex(e);
      if (ei == 0) throw KernelError("Extend: an edge is not on this body");
      const auto& owners = edgeFaces(ei);
      if (owners.Extent() != 1) throw KernelError("Extend: only open edges (on one face) can be extended");
      const TopoDS_Face f = TopoDS::Face(owners.First());
      double u0, u1, v0, v1;
      BRepTools::UVBounds(f, u0, u1, v0, v1);
      double a, b;
      const Handle(Geom2d_Curve) pc = BRep_Tool::CurveOnSurface(TopoDS::Edge(e), f, a, b);
      if (pc.IsNull()) throw KernelError("Extend: an edge has no curve on its face");
      const gp_Pnt2d m = pc->Value((a + b) / 2);
      const double du = std::max(u1 - u0, 1e-12), dv = std::max(v1 - v0, 1e-12);
      const double gaps[4] = {(m.X() - u0) / du, (u1 - m.X()) / du, (m.Y() - v0) / dv, (v1 - m.Y()) / dv};
      const int side = static_cast<int>(std::min_element(gaps, gaps + 4) - gaps);
      sides[faceMap.FindIndex(f)][side] = true;
    }
    std::vector<TopoDS_Shape> faces;
    for (int i = 1; i <= faceMap.Extent(); ++i) {
      const auto it = sides.find(i);
      if (it == sides.end()) {
        faces.push_back(faceMap(i));
        continue;
      }
      TopoDS_Face extended;
      BRepLib::ExtendFace(TopoDS::Face(faceMap(i)), distance, it->second[0], it->second[1], it->second[2],
                          it->second[3], extended);
      if (extended.IsNull()) throw KernelError("Extend: the kernel could not extend a face");
      faces.push_back(extended);
    }
    return joinFaces(faces);
  });
}

TopoDS_Shape ruledSurface(const TopoDS_Shape& body, const std::vector<TopoDS_Shape>& edges, double distance,
                          double angle, bool normal, bool flip, const Vec3* direction) {
  return guarded("Ruled", [&] {
    gp_Vec fixed;
    if (direction) {
      fixed = gp_Vec(direction->x, direction->y, direction->z);
      if (fixed.Magnitude() < 1e-12) throw KernelError("Ruled: no direction");
      fixed.Normalize();
    }
    if (edges.empty()) throw KernelError("Ruled: click the edges to start from");
    if (std::abs(distance) < 1e-9) throw KernelError("Ruled: the distance must not be zero");
    TopTools_IndexedDataMapOfShapeListOfShape edgeFaces;
    TopExp::MapShapesAndAncestors(body, TopAbs_EDGE, TopAbs_FACE, edgeFaces);
    std::vector<TopoDS_Shape> strips;
    for (const auto& picked : edges) {
      const int ei = edgeFaces.FindIndex(picked);
      if (ei == 0 || edgeFaces(ei).IsEmpty()) throw KernelError("Ruled: an edge is not on this body");
      const TopoDS_Face face = TopoDS::Face(edgeFaces(ei).First());
      // The edge as the face uses it: the face lies on its left.
      TopoDS_Edge e = TopoDS::Edge(picked);
      for (TopExp_Explorer x(face, TopAbs_EDGE); x.More(); x.Next())
        if (x.Current().IsSame(picked)) {
          e = TopoDS::Edge(x.Current());
          break;
        }
      double a, b;
      const Handle(Geom2d_Curve) pc = BRep_Tool::CurveOnSurface(e, face, a, b);
      if (pc.IsNull()) throw KernelError("Ruled: an edge has no curve on its face");
      const BRepAdaptor_Curve curve(e);
      BRepGProp_Face prop(face);
      const bool reversed = e.Orientation() == TopAbs_REVERSED;
      const int n = 33;
      TColgp_Array1OfPnt pts(1, n);
      for (int i = 0; i < n; ++i) {
        const double t = a + (b - a) * i / (n - 1);
        gp_Pnt p;
        gp_Vec tan;
        curve.D1(t, p, tan);
        if (reversed) tan.Reverse();
        const gp_Pnt2d uv = pc->Value(t);
        gp_Pnt sp;
        gp_Vec nrm;
        prop.Normal(uv.X(), uv.Y(), sp, nrm);   // outward, face orientation applied
        if (tan.Magnitude() < 1e-12 || nrm.Magnitude() < 1e-12)
          throw KernelError("Ruled: the edge's direction is undefined at a point");
        tan.Normalize();
        nrm.Normalize();
        const gp_Vec out = tan.Crossed(nrm);   // away from the face, in its tangent plane
        // Tangent: out, turning toward the normal. Normal: the normal, turning outward.
        gp_Vec d = normal ? nrm * std::cos(angle) + out * std::sin(angle)
                          : out * std::cos(angle) + nrm * std::sin(angle);
        if (direction) {
          // Along the direction, tilted away from the face (toward `out`).
          gp_Vec side = out - fixed * out.Dot(fixed);
          if (side.Magnitude() < 1e-9) side = nrm - fixed * nrm.Dot(fixed);
          d = side.Magnitude() < 1e-9 ? fixed : fixed * std::cos(angle) + side.Normalized() * std::sin(angle);
        }
        if (flip) d.Reverse();
        pts.SetValue(i + 1, p.Translated(d * distance));
      }
      // A straight far edge when the points line up (a line on a flat or ruled face).
      bool straight = curve.GetType() == GeomAbs_Line;
      if (straight) {
        const gp_Lin l(pts(1), gp_Dir(gp_Vec(pts(1), pts(n))));
        for (int i = 2; i < n && straight; ++i) straight = l.Distance(pts(i)) < 1e-7;
      }
      TopoDS_Edge far;
      if (straight) {
        far = BRepBuilderAPI_MakeEdge(pts(1), pts(n)).Edge();
      } else {
        GeomAPI_PointsToBSpline fit(pts, 3, 8, GeomAbs_C2, 1e-6);
        if (!fit.IsDone()) throw KernelError("Ruled: could not fit the strip's far edge");
        far = BRepBuilderAPI_MakeEdge(fit.Curve()).Edge();
      }
      // Both edges run the same way (the edge's own parameter direction).
      TopoDS_Edge nearE = TopoDS::Edge(picked);
      nearE.Orientation(TopAbs_FORWARD);
      BRepOffsetAPI_ThruSections ts(false, true, 1e-6);
      ts.AddWire(BRepBuilderAPI_MakeWire(nearE).Wire());
      ts.AddWire(BRepBuilderAPI_MakeWire(far).Wire());
      ts.CheckCompatibility(false);
      ts.Build();
      if (!ts.IsDone()) throw KernelError("Ruled: the kernel could not make the strip");
      strips.push_back(ts.Shape());
    }
    return joinFaces(strips);
  });
}

TopoDS_Shape reverseNormal(const TopoDS_Shape& body, const std::vector<TopoDS_Shape>& faces) {
  return guarded("Reverse Normal", [&] {
    if (!isSurfaceBody(body)) throw KernelError("Reverse Normal: only surface bodies can be turned over");
    // A new container holding the faces turned over: the document keeps shapes
    // by their underlying geometry, so a bare Reversed() would not be stored.
    BRep_Builder b;
    std::vector<TopoDS_Shape> shells;
    for (TopExp_Explorer ex(body, TopAbs_SHELL); ex.More(); ex.Next()) shells.push_back(ex.Current());
    auto turned = [&](const TopoDS_Shape& f) {
      const bool pick = faces.empty() ||
                        std::any_of(faces.begin(), faces.end(), [&](const TopoDS_Shape& t) { return t.IsSame(f); });
      return pick ? f.Reversed() : f;
    };
    TopoDS_Compound out;
    b.MakeCompound(out);
    for (const auto& sh : shells) {
      TopoDS_Shell ns;
      b.MakeShell(ns);
      for (TopExp_Explorer ex(sh, TopAbs_FACE); ex.More(); ex.Next()) b.Add(ns, turned(ex.Current()));
      b.Add(out, ns);
    }
    for (TopExp_Explorer ex(body, TopAbs_FACE, TopAbs_SHELL); ex.More(); ex.Next()) b.Add(out, turned(ex.Current()));
    // One shell stands alone; a lone face stays wrapped (see above).
    int n = 0;
    TopoDS_Shape only;
    for (TopoDS_Iterator it(out); it.More(); it.Next(), ++n) only = it.Value();
    return n == 1 && only.ShapeType() == TopAbs_SHELL ? only : TopoDS_Shape(out);
  });
}

TopoDS_Shape untrim(const TopoDS_Shape& body, const std::vector<TopoDS_Shape>& faces, bool natural) {
  return guarded("Untrim", [&] {
    if (!isSurfaceBody(body)) throw KernelError("Untrim: only surface bodies can be untrimmed");
    std::vector<TopoDS_Shape> targets = faces;
    if (targets.empty())
      for (TopExp_Explorer ex(body, TopAbs_FACE); ex.More(); ex.Next()) targets.push_back(ex.Current());
    std::vector<TopoDS_Shape> out;
    int changed = 0;
    for (TopExp_Explorer ex(body, TopAbs_FACE); ex.More(); ex.Next()) {
      const TopoDS_Face f = TopoDS::Face(ex.Current());
      const bool pick = std::any_of(targets.begin(), targets.end(), [&](const TopoDS_Shape& t) { return t.IsSame(f); });
      if (!pick) {
        out.push_back(f);
        continue;
      }
      const Handle(Geom_Surface) surf = BRep_Tool::Surface(f);
      TopoDS_Face nf;
      if (natural) {
        double u0, u1, v0, v1;
        surf->Bounds(u0, u1, v0, v1);
        if (Precision::IsInfinite(u0) || Precision::IsInfinite(u1) || Precision::IsInfinite(v0) ||
            Precision::IsInfinite(v1) || surf->IsUPeriodic() || surf->IsVPeriodic()) {
          // Unbounded: the face's own parameter box, with periodic directions
          // made whole.
          double fu0, fu1, fv0, fv1;
          BRepTools::UVBounds(f, fu0, fu1, fv0, fv1);
          if (surf->IsUPeriodic()) { fu0 = u0; fu1 = u1; }
          if (surf->IsVPeriodic()) { fv0 = v0; fv1 = v1; }
          if (!Precision::IsInfinite(u0) && !surf->IsUPeriodic()) { fu0 = std::max(fu0, u0); fu1 = std::min(fu1, u1); }
          u0 = fu0; u1 = fu1; v0 = fv0; v1 = fv1;
        }
        nf = BRepBuilderAPI_MakeFace(surf, u0, u1, v0, v1, 1e-6).Face();
      } else {
        const TopoDS_Wire outer = BRepTools::OuterWire(f);
        int wires = 0;
        for (TopExp_Explorer w(f, TopAbs_WIRE); w.More(); w.Next()) ++wires;
        if (wires <= 1) {
          out.push_back(f);
          continue;
        }
        BRepBuilderAPI_MakeFace mf(surf, outer, true);
        if (!mf.IsDone()) throw KernelError("Untrim: the kernel could not rebuild a face");
        nf = mf.Face();
        ShapeFix_Shape fix(nf);
        fix.Perform();
        nf = TopoDS::Face(fix.Shape());
      }
      if (f.Orientation() == TopAbs_REVERSED) nf.Reverse();
      out.push_back(nf);
      ++changed;
    }
    if (changed == 0) throw KernelError("Untrim: the faces have no holes to fill");
    return joinFaces(out);
  });
}

std::pair<double, double> faceOffsets(const TopoDS_Shape& faceShape, Vec3 point) {
  if (faceShape.IsNull() || faceShape.ShapeType() != TopAbs_FACE) throw KernelError("Decal: not a face");
  try {
    const TopoDS_Face face = TopoDS::Face(faceShape);
    BRepAdaptor_Surface surf(face, true);
    double u0, u1, v0, v1;
    BRepTools::UVBounds(face, u0, u1, v0, v1);
    const double uc = (u0 + u1) / 2, vc = (v0 + v1) / 2;
    gp_Pnt p;
    gp_Vec du, dv;
    surf.D1(uc, vc, p, du, dv);
    GeomAPI_ProjectPointOnSurf proj(gp_Pnt(point.x, point.y, point.z), BRep_Tool::Surface(face), u0, u1, v0, v1);
    if (proj.NbPoints() == 0) throw KernelError("Decal: the point is not over the face");
    double u, v;
    proj.LowerDistanceParameters(u, v);
    return {(u - uc) * du.Magnitude(), (v - vc) * dv.Magnitude()};
  } catch (const Standard_Failure& e) {
    throw KernelError(std::string("Decal failed: ") + (e.GetMessageString() ? e.GetMessageString() : "kernel error"));
  }
}

}  // namespace tsr::kernel
