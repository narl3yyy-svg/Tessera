// Drawings: exact hidden-line projections of bodies onto a view plane, as
// polylines (the Drawing workspace draws and exports them).
#include "tsr/kernel/Kernel.h"

#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepBndLib.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepTools_WireExplorer.hxx>
#include <Bnd_Box.hxx>
#include <TopoDS_Compound.hxx>
#include <BRep_Builder.hxx>
#include <GCPnts_TangentialDeflection.hxx>
#include <HLRAlgo_Projector.hxx>
#include <HLRBRep_Algo.hxx>
#include <HLRBRep_HLRToShape.hxx>
#include <Standard_Failure.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <gp_Ax2.hxx>

#include <algorithm>
#include <limits>

namespace tsr::kernel {

namespace {

void addPolylines(const TopoDS_Shape& compound, std::vector<Polyline2D>& out, double deflection) {
  if (compound.IsNull()) return;
  for (TopExp_Explorer ex(compound, TopAbs_EDGE); ex.More(); ex.Next()) {
    const TopoDS_Edge e = TopoDS::Edge(ex.Current());
    BRepAdaptor_Curve c(e);
    Polyline2D line;
    if (c.GetType() == GeomAbs_Line) {
      const gp_Pnt a = c.Value(c.FirstParameter()), b = c.Value(c.LastParameter());
      line.points = {{a.X(), a.Y()}, {b.X(), b.Y()}};
    } else {
      GCPnts_TangentialDeflection d(c, 0.1, deflection, 2);
      for (int i = 1; i <= d.NbPoints(); ++i) {
        const gp_Pnt p = d.Value(i);
        line.points.push_back({p.X(), p.Y()});
      }
    }
    if (c.GetType() == GeomAbs_Circle) {
      const gp_Circ ci = c.Circle();
      line.circle = true;
      line.cx = ci.Location().X();
      line.cy = ci.Location().Y();
      line.r = ci.Radius();
      // A circle seen square on stays a circle; seen at a slant it is an ellipse
      // (then the polyline is used).
      line.circle = std::abs(std::abs(ci.Axis().Direction().Z()) - 1) < 1e-9;
      line.a0 = c.FirstParameter();
      line.a1 = c.LastParameter();
      if (ci.Axis().Direction().Z() < 0) {
        // Seen from behind the circle's plane: angles run the other way.
        line.a0 = -c.LastParameter();
        line.a1 = -c.FirstParameter();
      }
      const gp_Dir xd = ci.XAxis().Direction();
      const double rot = std::atan2(xd.Y(), xd.X());
      line.a0 += rot;
      line.a1 += rot;
    }
    if (line.points.size() >= 2) out.push_back(std::move(line));
  }
}

}  // namespace

Projection2D projectView(const std::vector<TopoDS_Shape>& shapes, Vec3 towardViewer, Vec3 right, bool withHidden,
                         double deflection) {
  Projection2D out;
  try {
    const gp_Ax2 frame(gp_Pnt(0, 0, 0), gp_Dir(towardViewer.x, towardViewer.y, towardViewer.z),
                       gp_Dir(right.x, right.y, right.z));
    Handle(HLRBRep_Algo) algo = new HLRBRep_Algo();
    int n = 0;
    for (const auto& s : shapes)
      if (!s.IsNull()) {
        algo->Add(s);
        ++n;
      }
    if (n == 0) return out;
    algo->Projector(HLRAlgo_Projector(frame));
    algo->Update();
    algo->Hide();
    HLRBRep_HLRToShape hlr(algo);
    addPolylines(hlr.VCompound(), out.visible, deflection);
    addPolylines(hlr.OutLineVCompound(), out.visible, deflection);
    addPolylines(hlr.Rg1LineVCompound(), out.tangent, deflection);
    if (withHidden) {
      addPolylines(hlr.HCompound(), out.hidden, deflection);
      addPolylines(hlr.OutLineHCompound(), out.hidden, deflection);
    }
  } catch (const Standard_Failure& e) {
    throw KernelError(std::string("Drawing view failed: ") + (e.GetMessageString() ? e.GetMessageString() : "kernel error"));
  }
  double x0 = std::numeric_limits<double>::max(), y0 = x0, x1 = -x0, y1 = -x0;
  for (const auto* set : {&out.visible, &out.tangent, &out.hidden})
    for (const auto& l : *set)
      for (const auto& [x, y] : l.points) {
        x0 = std::min(x0, x);
        y0 = std::min(y0, y);
        x1 = std::max(x1, x);
        y1 = std::max(y1, y);
      }
  if (x0 <= x1) out.box = {x0, y0, x1, y1};
  return out;
}

Projection2D sectionView(const std::vector<TopoDS_Shape>& shapes, Vec3 towardViewer, Vec3 right, Vec3 planePoint,
                         bool withHidden, double deflection, bool half) {
  std::vector<TopoDS_Shape> kept;
  const gp_Dir n(towardViewer.x, towardViewer.y, towardViewer.z);
  const gp_Dir r(right.x, right.y, right.z);
  const gp_Dir up = n.Crossed(r);
  const gp_Pnt o(planePoint.x, planePoint.y, planePoint.z);
  std::vector<std::vector<std::vector<std::pair<double, double>>>> cuts;
  std::vector<int> cutBodies;
  try {
    Bnd_Box all;
    for (const auto& s : shapes)
      if (!s.IsNull()) BRepBndLib::Add(s, all);
    if (all.IsVoid()) return {};
    const double size = 2 * std::sqrt(all.SquareExtent()) + o.Distance(all.CornerMin()) + 1;
    // The box on the viewer's side of the plane.
    const gp_Ax2 frame(o.Translated(gp_Vec(r) * (half ? 0.0 : -size) + gp_Vec(up) * -size), n, r);
    const TopoDS_Shape away = BRepPrimAPI_MakeBox(frame, half ? size : 2 * size, 2 * size, size).Shape();
    for (size_t si = 0; si < shapes.size(); ++si) {
      const TopoDS_Shape& s = shapes[si];
      if (s.IsNull()) continue;
      BRepAlgoAPI_Cut cut(s, away);
      if (!cut.IsDone()) throw KernelError("Section view: the kernel could not cut a body");
      const TopoDS_Shape left = cut.Shape();
      kept.push_back(left);
      // The faces lying in the cutting plane are the cut faces.
      for (TopExp_Explorer fx(left, TopAbs_FACE); fx.More(); fx.Next()) {
        const TopoDS_Face f = TopoDS::Face(fx.Current());
        BRepAdaptor_Surface sa(f, false);
        if (sa.GetType() != GeomAbs_Plane) continue;
        const gp_Pln pl = sa.Plane();
        if (!pl.Axis().Direction().IsParallel(n, 1e-9) || pl.Distance(o) > 1e-7) continue;
        std::vector<std::vector<std::pair<double, double>>> loops;
        for (TopExp_Explorer wx(f, TopAbs_WIRE); wx.More(); wx.Next()) {
          std::vector<std::pair<double, double>> loop;
          for (BRepTools_WireExplorer ex(TopoDS::Wire(wx.Current()), f); ex.More(); ex.Next()) {
            BRepAdaptor_Curve c(ex.Current());
            std::vector<gp_Pnt> pts;
            if (c.GetType() == GeomAbs_Line) {
              pts = {c.Value(c.FirstParameter()), c.Value(c.LastParameter())};
            } else {
              GCPnts_TangentialDeflection d(c, 0.1, deflection, 2);
              for (int i = 1; i <= d.NbPoints(); ++i) pts.push_back(d.Value(i));
            }
            if (ex.Current().Orientation() == TopAbs_REVERSED) std::reverse(pts.begin(), pts.end());
            for (size_t i = loop.empty() ? 0 : 1; i < pts.size(); ++i) {
              loop.push_back({gp_Vec(pts[i].XYZ()).Dot(gp_Vec(r)), gp_Vec(pts[i].XYZ()).Dot(gp_Vec(up))});
            }
          }
          if (loop.size() >= 3) loops.push_back(std::move(loop));
        }
        if (!loops.empty()) {
          cuts.push_back(std::move(loops));
          cutBodies.push_back(static_cast<int>(si));
        }
      }
    }
  } catch (const Standard_Failure& e) {
    throw KernelError(std::string("Section view failed: ") + (e.GetMessageString() ? e.GetMessageString() : "kernel error"));
  }
  Projection2D p = projectView(kept, towardViewer, right, withHidden, deflection);
  p.cutFaces = std::move(cuts);
  p.cutBodies = std::move(cutBodies);
  return p;
}

}  // namespace tsr::kernel
