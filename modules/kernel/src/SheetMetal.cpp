// Sheet metal (SHEET METAL tab): walls of one thickness joined by round bends.
// The folded body is built directly; the document keeps the flat pattern
// beside it, grown strip by strip as flanges are added (see DocCommands).
#include "tsr/kernel/Kernel.h"

#include <BRepAdaptor_Surface.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <Bnd_Box.hxx>
#include <BRepBndLib.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepAlgoAPI_Splitter.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <GC_MakeArcOfCircle.hxx>
#include <Geom_TrimmedCurve.hxx>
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
                      double angle, double height, bool flip, double offsetStart, double offsetEnd) {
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
    gp_Pnt p0 = c.Value(c.FirstParameter()), p1 = c.Value(c.LastParameter());
    // Partial width: the flange starts and stops short of the edge's ends.
    // Negative offsets carry the flange on past the edge's end (a closed corner).
    if (offsetStart + offsetEnd >= p0.Distance(p1) - 1e-7)
      throw KernelError("Flange: the offsets leave no flange (they add up to the edge's length or more)");
    {
      const gp_Vec u(p0, p1);
      const double len = u.Magnitude();
      p0.Translate(u * (offsetStart / len));
      p1.Translate(-u * (offsetEnd / len));
    }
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

TopoDS_Shape cornerRelief(Vec3 corner, Vec3 normal, Vec3 along, double size, double reach, bool square) {
  if (size <= 1e-9) throw KernelError("Corner relief: the size must be more than 0");
  try {
    const gp_Dir n(normal.x, normal.y, normal.z);
    gp_Vec a(along.x, along.y, along.z);
    a -= gp_Vec(n) * a.Dot(gp_Vec(n));
    if (a.Magnitude() < 1e-9) throw KernelError("Corner relief: the edge runs along the normal");
    const gp_Dir x(a);
    const gp_Dir y = n.Crossed(x);
    const gp_Pnt c(corner.x, corner.y, corner.z);
    if (square) {
      const gp_Pnt o = c.Translated(-gp_Vec(x) * (size / 2) - gp_Vec(y) * (size / 2) - gp_Vec(n) * reach);
      return BRepPrimAPI_MakeBox(gp_Ax2(o, n, x), size, size, 2 * reach).Shape();
    }
    return BRepPrimAPI_MakeCylinder(gp_Ax2(c.Translated(-gp_Vec(n) * reach), n, x), size / 2, 2 * reach).Shape();
  } catch (const Standard_Failure& e) {
    throw KernelError(std::string("Corner relief failed: ") + (e.GetMessageString() ? e.GetMessageString() : "kernel error"));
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

ContourFlange contourFlange(const std::vector<Vec3>& points, Vec3 normal, double thickness, double radius,
                            double kFactor, double distance, bool right, bool flip) {
  if (points.size() < 2) throw KernelError("Contour Flange: the profile needs at least one line");
  if (thickness <= 0) throw KernelError("Contour Flange: the thickness must be more than zero");
  if (std::abs(distance) < 1e-9) throw KernelError("Contour Flange: the distance must not be zero");
  try {
    const gp_Dir Z(normal.x, normal.y, normal.z);
    const gp_Pnt O(points[0].x, points[0].y, points[0].z);
    gp_Vec first(O, gp_Pnt(points[1].x, points[1].y, points[1].z));
    first -= gp_Vec(Z) * first.Dot(gp_Vec(Z));
    if (first.Magnitude() < 1e-9) throw KernelError("Contour Flange: the first line has no length");
    const gp_Ax3 frame(O, Z, gp_Dir(first));
    const gp_Dir X = frame.XDirection(), Y = frame.YDirection();
    // The chain in the profile plane (x along the first line).
    std::vector<gp_XY> p;
    for (const auto& v : points) {
      const gp_Vec d(O, gp_Pnt(v.x, v.y, v.z));
      const gp_XY q(d.Dot(gp_Vec(X)), d.Dot(gp_Vec(Y)));
      if (!p.empty() && (q - p.back()).Modulus() < 1e-9) continue;
      p.push_back(q);
    }
    const size_t n = p.size();
    if (n < 2) throw KernelError("Contour Flange: the profile needs at least one line");
    auto world = [&](const gp_XY& q) { return O.Translated(gp_Vec(X) * q.X() + gp_Vec(Y) * q.Y()); };
    auto worldDir = [&](const gp_XY& d) { return gp_Vec(X) * d.X() + gp_Vec(Y) * d.Y(); };
    const double s = right ? -1 : 1;   // material side: left (+) or right (-) of the chain
    std::vector<gp_XY> u(n - 1), nl(n - 1);
    for (size_t i = 0; i + 1 < n; ++i) {
      gp_XY d = p[i + 1] - p[i];
      d /= d.Modulus();
      u[i] = d;
      nl[i] = gp_XY(-d.Y(), d.X());
    }
    // Corners: the turn, the radius of each face, the tangent points on the
    // profile face (A) and the offset face (B).
    struct Corner {
      double turn = 0;
      gp_XY t1A, t2A, t1B, t2B, centre;
      double rhoA = 0, rhoB = 0;
      bool bend = false;
    };
    std::vector<Corner> corners(n);   // corners[i]: at p[i], 0 < i < n - 1
    for (size_t i = 1; i + 1 < n; ++i) {
      Corner& c = corners[i];
      c.turn = std::atan2(u[i - 1].Crossed(u[i]), u[i - 1].Dot(u[i]));
      if (std::abs(c.turn) < 1e-9) continue;   // straight on: no bend
      if (std::abs(c.turn) > std::numbers::pi - 1e-6)
        throw KernelError("Contour Flange: a corner folds the profile back on itself");
      c.bend = true;
      const bool inside = (c.turn > 0) == (s > 0);   // the material on the inside of the turn
      c.rhoA = inside ? radius + thickness : radius;
      c.rhoB = inside ? radius : radius + thickness;
      const double d = c.rhoA * std::tan(std::abs(c.turn) / 2);
      c.t1A = p[i] - u[i - 1] * d;
      c.t2A = p[i] + u[i] * d;
      c.centre = c.t1A + nl[i - 1] * ((c.turn > 0 ? 1 : -1) * c.rhoA);
      c.t1B = c.t1A + nl[i - 1] * (s * thickness);
      c.t2B = c.t2A + nl[i] * (s * thickness);
    }
    // Straight parts of each wall on face A.
    std::vector<gp_XY> startA(n - 1), endA(n - 1);
    for (size_t i = 0; i + 1 < n; ++i) {
      startA[i] = i > 0 && corners[i].bend ? corners[i].t2A : p[i];
      endA[i] = i + 2 < n && corners[i + 1].bend ? corners[i + 1].t1A : p[i + 1];
      if ((endA[i] - startA[i]).Dot(u[i]) < -1e-9)
        throw KernelError("Contour Flange: a line is too short for the bends at its ends");
    }
    // The outline: face A along the chain, across the end, face B back, across the start.
    BRepBuilderAPI_MakeWire wire;
    auto line = [&](const gp_XY& a, const gp_XY& b) {
      if ((b - a).Modulus() > 1e-9) wire.Add(BRepBuilderAPI_MakeEdge(world(a), world(b)).Edge());
    };
    auto arc = [&](const gp_XY& a, const gp_XY& b, const gp_XY& centre, double rho) {
      gp_XY mid = (a - centre) + (b - centre);
      mid /= mid.Modulus();
      const Handle(Geom_TrimmedCurve) c = GC_MakeArcOfCircle(world(a), world(centre + mid * rho), world(b)).Value();
      wire.Add(BRepBuilderAPI_MakeEdge(c).Edge());
    };
    gp_XY at = p[0];
    for (size_t i = 1; i + 1 < n; ++i) {
      const Corner& c = corners[i];
      if (!c.bend) continue;
      line(at, c.t1A);
      arc(c.t1A, c.t2A, c.centre, c.rhoA);
      at = c.t2A;
    }
    line(at, p[n - 1]);
    const gp_XY endB = p[n - 1] + nl[n - 2] * (s * thickness), startB = p[0] + nl[0] * (s * thickness);
    line(p[n - 1], endB);
    at = endB;
    for (size_t i = n - 2; i >= 1; --i) {
      const Corner& c = corners[i];
      if (c.bend) {
        line(at, c.t2B);
        arc(c.t2B, c.t1B, c.centre, c.rhoB);
        at = c.t1B;
      }
      if (i == 1) break;
    }
    line(at, startB);
    line(startB, p[0]);
    if (!wire.IsDone()) throw KernelError("Contour Flange: the profile could not be joined into an outline");
    BRepBuilderAPI_MakeFace face(wire.Wire(), true);
    if (!face.IsDone()) throw KernelError("Contour Flange: the outline does not make a face");
    const gp_Vec along = gp_Vec(Z) * (flip ? -distance : distance);
    BRepPrimAPI_MakePrism prism(face.Face(), along, true);
    if (!prism.IsDone()) throw KernelError("Contour Flange: the kernel could not extrude the profile");

    ContourFlange out;
    out.folded = prism.Shape();
    // Flat: the walls one after another along X, each bend its length on the
    // neutral layer.
    double x = 0, phi = 0;
    ContourWall pending;   // the bend for the next wall
    for (size_t i = 0; i + 1 < n; ++i) {
      if (i > 0) phi += corners[i].turn;
      const double len = (endA[i] - startA[i]).Modulus();
      ContourWall w = pending;
      pending = ContourWall{};
      const gp_Vec wn = worldDir(nl[i]);
      w.normal = {wn.X(), wn.Y(), wn.Z()};
      const gp_Pnt c = world((startA[i] + endA[i]) / 2 + nl[i] * (s * thickness / 2)).Translated(along / 2);
      w.centre = {c.X(), c.Y(), c.Z()};
      gp_Trsf rot, move;
      rot.SetRotation(gp_Ax1(world(startA[i]), Z), -phi);
      move.SetTranslation(world(startA[i]), O.Translated(gp_Vec(X) * x));
      const gp_Trsf m = move * rot;
      for (int r = 1, k = 0; r <= 3; ++r)
        for (int col = 1; col <= 4; ++col) w.toFlat[k++] = m.Value(r, col);
      out.walls.push_back(w);
      x += len;
      if (i + 2 < n && corners[i + 1].bend) {
        const double ba = std::abs(corners[i + 1].turn) * (radius + kFactor * thickness);
        {
          const gp_Pnt a = O.Translated(gp_Vec(X) * x), b = a.Translated(along);
          const gp_Pnt ap = world(corners[i + 1].centre).Transformed(m);
          const gp_Dir ad = Z.Transformed(m);
          pending.bendA = v3(a.XYZ());
          pending.bendB = v3(b.XYZ());
          pending.bendS = v3(X.XYZ());
          pending.bendN = v3(Y.XYZ());
          pending.bendAxisPoint = v3(ap.XYZ());
          pending.bendAxisDir = v3(ad.XYZ());
          pending.bendLength = ba;
          pending.bendTurn = corners[i + 1].turn;
        }
        const gp_Pnt b0 = O.Translated(gp_Vec(X) * (x + ba / 2));
        const gp_Pnt b1 = b0.Translated(along);
        out.bendLines.push_back({{b0.X(), b0.Y(), b0.Z()}, {b1.X(), b1.Y(), b1.Z()}});
        x += ba;
      }
    }
    // The flat sheet: x long, the thickness to the material side.
    const gp_Pnt f0 = O, f1 = O.Translated(gp_Vec(X) * x);
    const gp_Vec off = gp_Vec(Y) * (s * thickness);
    BRepBuilderAPI_MakePolygon rect(f0, f1, f1.Translated(off), f0.Translated(off), true);
    out.flat = BRepPrimAPI_MakePrism(BRepBuilderAPI_MakeFace(rect.Wire(), true).Face(), along, true).Shape();
    if (!BRepCheck_Analyzer(out.folded).IsValid()) throw KernelError("Contour Flange: the result is not a valid solid");
    return out;
  } catch (const Standard_Failure& e) {
    throw KernelError(std::string("Contour Flange failed: ") + (e.GetMessageString() ? e.GetMessageString() : "kernel error"));
  }
}

SheetBend bendSheet(const TopoDS_Shape& body, Vec3 point, Vec3 direction, Vec3 faceNormal, double thickness,
                    double radius, double kFactor, double angle, bool flip, bool otherSide) {
  if (angle <= 1e-6 || angle >= std::numbers::pi - 1e-6) throw KernelError("Bend: the angle must be between 0 and 180 deg");
  try {
    const gp_Pnt P(point.x, point.y, point.z);
    const gp_Dir L(direction.x, direction.y, direction.z), nF(faceNormal.x, faceNormal.y, faceNormal.z);
    if (std::abs(gp_Vec(L).Dot(gp_Vec(nF))) > 1e-6) throw KernelError("Bend: the line must lie on a face of the sheet");
    gp_Dir A = L.Crossed(nF);
    if (otherSide) A.Reverse();
    const double ba = angle * (radius + kFactor * thickness);
    Bnd_Box box;
    BRepBndLib::Add(body, box);
    const double size = 4 * std::sqrt(box.SquareExtent()) + 1;
    // Slabs either side of the bend zone (along A), reaching well past the sheet.
    auto slab = [&](double a0, double a1) {
      const gp_Pnt o = P.Translated(gp_Vec(A) * a0 - gp_Vec(L) * size - gp_Vec(nF) * size);
      const gp_Ax2 frame(o, A, L);   // X along L, Z along A, Y = A x L (+nF or -nF)
      gp_Pnt base = o;
      const gp_Dir y = frame.YDirection();
      if (gp_Vec(y).Dot(gp_Vec(nF)) < 0) base = o.Translated(gp_Vec(nF) * (2 * size));
      return BRepPrimAPI_MakeBox(gp_Ax2(base, A, L), 2 * size, 2 * size, a1 - a0).Shape();
    };
    const TopoDS_Shape fixedZone = slab(-size, -ba / 2), movingZone = slab(ba / 2, size);
    BRepAlgoAPI_Common fixedCut(body, fixedZone), movingCut(body, movingZone);
    if (!fixedCut.IsDone() || !movingCut.IsDone()) throw KernelError("Bend: the kernel could not cut the sheet at the line");
    const TopoDS_Shape fixed = fixedCut.Shape(), moving = movingCut.Shape();
    if (area(fixed) < 1e-12 || area(moving) < 1e-12) throw KernelError("Bend: the line must cross the sheet");
    // The faces of the fixed part on the bend zone's edge: what the bend sweeps.
    std::vector<TopoDS_Face> sides;
    const gp_Pnt edgePoint = P.Translated(-gp_Vec(A) * (ba / 2));
    for (TopExp_Explorer fx(fixed, TopAbs_FACE); fx.More(); fx.Next()) {
      BRepAdaptor_Surface sf(TopoDS::Face(fx.Current()), true);
      if (sf.GetType() != GeomAbs_Plane) continue;
      const gp_Pln pl = sf.Plane();
      if (!pl.Axis().Direction().IsParallel(A, 1e-9) || pl.Distance(edgePoint) > 1e-7) continue;
      TopoDS_Face f = TopoDS::Face(fx.Current());
      // Outward along A (toward the moving side).
      gp_Dir n = pl.Axis().Direction();
      if (f.Orientation() == TopAbs_REVERSED) n.Reverse();
      if (n.Dot(A) < 0) f.Reverse();
      sides.push_back(f);
    }
    if (sides.empty()) throw KernelError("Bend: the sheet has no section at the line");
    const gp_Vec toward = flip ? gp_Vec(nF) : -gp_Vec(nF);
    const double axisDepth = flip ? radius : thickness + radius;
    const gp_Ax1 axis(edgePoint.Translated(toward * axisDepth), L);
    const double sign = gp_Vec(L).Crossed(-toward).Dot(gp_Vec(A)) > 0 ? 1.0 : -1.0;
    const double turn = sign * angle;
    TopoDS_Shape result = fixed;
    for (const auto& f : sides) {
      BRepPrimAPI_MakeRevol rev(f, axis, turn, true);
      if (!rev.IsDone()) throw KernelError("Bend: the kernel could not make the bend");
      result = fuseClean(result, rev.Shape());
    }
    gp_Trsf back, rot;
    back.SetTranslation(-gp_Vec(A) * ba);
    rot.SetRotation(axis, turn);
    const gp_Trsf move = rot * back;
    result = fuseClean(result, BRepBuilderAPI_Transform(moving, move, true).Shape());
    if (!BRepCheck_Analyzer(result).IsValid()) throw KernelError("Bend: the result is not a valid solid");
    SheetBend out;
    out.folded = result;
    for (int r = 1, k = 0; r <= 3; ++r)
      for (int c = 1; c <= 4; ++c) out.move[k++] = move.Value(r, c);
    out.across = v3(A.XYZ());
    out.allowance = ba;
    out.axisPoint = v3(axis.Location().XYZ());
    out.axisDir = v3(L.XYZ());
    out.edgePoint = v3(edgePoint.XYZ());
    out.lineDir = v3(L.XYZ());
    out.turn = turn;
    return out;
  } catch (const Standard_Failure& e) {
    throw KernelError(std::string("Bend failed: ") + (e.GetMessageString() ? e.GetMessageString() : "kernel error"));
  }
}

}  // namespace tsr::kernel
