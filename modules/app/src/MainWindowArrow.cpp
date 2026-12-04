// MainWindow: the in-canvas drag arrow for the open command panel. Extrude
// (sketch profiles or body faces), Press Pull, Fillet and Chamfer get an
// arrow at the geometry they act on; dragging it sets their distance or
// radius live, and the box beside it takes typed values and expressions.
#include "ProfileCache.h"
#include "CommandDialog.h"
#include "MainWindow.h"
#include "ParameterCompleter.h"
#include "SketchEditor.h"
#include "Viewport.h"

#include "tsr/doc/DocCommands.h"
#include "tsr/kernel/Kernel.h"
#include "tsr/sketch/Sketch.h"
#include "tsr/sketch/SketchGeometry.h"

#include <BRepAdaptor_Surface.hxx>
#include <BRepGProp.hxx>
#include <gp_Cylinder.hxx>
#include <BRepTools.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_CompCurve.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <GCPnts_AbscissaPoint.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_ListOfShape.hxx>
#include <BRepBndLib.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <TopoDS.hxx>
#include <BRep_Tool.hxx>
#include <BRepLProp_SLProps.hxx>
#include <GeomAPI_ProjectPointOnSurf.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopExp.hxx>
#include <QLineEdit>

#include <algorithm>
#include <cmath>

namespace tsr::app {

namespace {

struct ArrowPlacement {
  gp_Pnt base;
  gp_Dir dir;
};

// Centre and common outward normal of flat faces.
std::optional<ArrowPlacement> facesPlacement(const std::vector<TopoDS_Shape>& faces) {
  GProp_GProps all;
  std::optional<gp_Dir> normal;
  for (const auto& f : faces) {
    if (f.IsNull() || f.ShapeType() != TopAbs_FACE) continue;
    BRepAdaptor_Surface s(TopoDS::Face(f), true);
    if (s.GetType() != GeomAbs_Plane) continue;
    gp_Dir n = s.Plane().Axis().Direction();
    if (f.Orientation() == TopAbs_REVERSED) n.Reverse();
    if (!normal) normal = n;
    GProp_GProps g;
    BRepGProp::SurfaceProperties(f, g);
    all.Add(g);
  }
  if (!normal || all.Mass() <= 0) return std::nullopt;
  return ArrowPlacement{all.CentreOfMass(), *normal};
}

// Midpoint of an edge and the direction into its body, across the edge
// (where a fillet or chamfer grows).
std::optional<ArrowPlacement> edgePlacement(const TopoDS_Shape& edge, const TopoDS_Shape& body) {
  if (edge.IsNull() || edge.ShapeType() != TopAbs_EDGE || body.IsNull()) return std::nullopt;
  BRepAdaptor_Curve c(TopoDS::Edge(edge));
  const double t = (c.FirstParameter() + c.LastParameter()) / 2;
  gp_Pnt mid;
  gp_Vec tangent;
  c.D1(t, mid, tangent);
  Bnd_Box box;
  BRepBndLib::Add(body, box);
  if (box.IsVoid()) return std::nullopt;
  double x0, y0, z0, x1, y1, z1;
  box.Get(x0, y0, z0, x1, y1, z1);
  gp_Vec in(mid, gp_Pnt((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2));
  if (tangent.Magnitude() > 1e-12) {
    const gp_Vec u = tangent.Normalized();
    in -= u * in.Dot(u);
  }
  if (in.Magnitude() < 1e-9) return std::nullopt;
  // Better: along the corner's bisector, between the two faces' normals
  // there (where the fillet's middle is), when the edge is a sharp one.
  TopTools_IndexedDataMapOfShapeListOfShape owners;
  TopExp::MapShapesAndAncestors(body, TopAbs_EDGE, TopAbs_FACE, owners);
  if (const int i = owners.FindIndex(edge); i > 0 && owners(i).Extent() == 2) {
    gp_Vec sum;
    bool ok = true;
    for (const TopoDS_Shape& fs : owners(i)) {
      const TopoDS_Face f = TopoDS::Face(fs);
      GeomAPI_ProjectPointOnSurf proj(mid, BRep_Tool::Surface(f));
      if (proj.NbPoints() == 0) {
        ok = false;
        break;
      }
      double u = 0, v = 0;
      proj.LowerDistanceParameters(u, v);
      BRepAdaptor_Surface s(f);
      BRepLProp_SLProps props(s, u, v, 1, 1e-7);
      if (!props.IsNormalDefined()) {
        ok = false;
        break;
      }
      gp_Vec n(props.Normal());
      if (f.Orientation() == TopAbs_REVERSED) n.Reverse();
      sum += n;
    }
    if (ok && sum.Magnitude() > 1e-6 && gp_Vec(gp_Dir(-sum)).Dot(in) > 0) return ArrowPlacement{mid, gp_Dir(-sum)};
  }
  return ArrowPlacement{mid, gp_Dir(in)};
}

} // namespace

// The faces picked in the canvas, else the panel's face references resolved
// on the body (editing an existing feature).
std::vector<TopoDS_Shape> MainWindow::pickedFaces() const {
  std::vector<TopoDS_Shape> out;
  for (const auto& s : pickedEdges_)
    if (!s.IsNull() && s.ShapeType() == TopAbs_FACE) out.push_back(s);
  if (!out.empty() || !active_) return out;
  try {
    const TopoDS_Shape body = viewport_->bodyShape(active_->currentBody());
    if (!body.IsNull()) out = kernel::resolveFaces(body, active_->currentFaces().toStdString());
  } catch (const std::exception&) {
  }
  return out;
}

// Centre of what the open pattern copies: the geometry the picked features
// added or removed, else the body.
std::optional<gp_Pnt> MainWindow::patternCentre() {
  if (!active_) return std::nullopt;
  auto& doc = session_.document();
  auto centreOf = [](const TopoDS_Shape& s) -> std::optional<gp_Pnt> {
    if (s.IsNull()) return std::nullopt;
    Bnd_Box box;
    BRepBndLib::Add(s, box);
    if (box.IsVoid()) return std::nullopt;
    double x0, y0, z0, x1, y1, z1;
    box.Get(x0, y0, z0, x1, y1, z1);
    return gp_Pnt((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2);
  };
  if (active_->textInput(QStringLiteral("patternType")) == QLatin1String("Features")) {
    const QString first = active_->currentFeatures().section(QLatin1Char(';'), 0, 0);
    if (first.isEmpty()) return std::nullopt;
    if (auto it = patternCentres_.find(first); it != patternCentres_.end()) return it->second;
    for (const auto& f : doc.features())
      if (QString::fromStdString(f.name) == first)
        if (const auto* e = doc.featureEffect(f.id))
          for (const auto& [body, change] : e->bodies) {
            const auto& [before, after] = change;
            if (after.IsNull()) continue;
            TopoDS_Shape part = after;
            if (!before.IsNull()) {
              try {
                part = kernel::boolean(kernel::BooleanOp::Cut, after, before);
              } catch (const std::exception&) {
                try {
                  part = kernel::boolean(kernel::BooleanOp::Cut, before, after);   // a cut feature
                } catch (const std::exception&) {
                  part = after;
                }
              }
            }
            if (const auto c = centreOf(part)) {
              patternCentres_[first] = *c;
              return c;
            }
          }
    return std::nullopt;
  }
  QString body = active_->currentBody();
  if (body.isEmpty() && !doc.bodies().empty()) body = QString::fromStdString(doc.bodies().back().name);
  // The body as it was before the command: its preview already holds the copies.
  if (auto it = shapesBeforeCommand_.find(body.toStdString()); it != shapesBeforeCommand_.end()) return centreOf(it->second);
  return centreOf(viewport_->bodyShape(body));
}

const char* const kMoveInputs[6] = {"x", "y", "z", "xAngle", "yAngle", "zAngle"};

void MainWindow::updateDragArrow() {
  if (sectionPanel_) return;   // Section Analysis drives the arrow itself
  auto off = [this] {
    arrowInput_.clear();
    arrowInput2_.clear();
    if (!active_) patternCentres_.clear();
    viewport_->clearDragArrow();
  };
  // The instruction beside the cursor, as in the familiar tools.
  QString hint;
  if (active_) {
    const QString cid = active_->commandId();
    if (cid == QLatin1String(doc::kCmdExtrude))
      hint = active_->waitingForSelection() ? tr("Select sketch profiles or planar faces to extrude")
                                            : tr("Specify distance and taper angle");
    else if (cid == QLatin1String(doc::kCmdFillet) || cid == QLatin1String(doc::kCmdChamfer))
      hint = active_->currentEdges().isEmpty() ? tr("Select edges") : tr("Specify size, or select more edges");
    else if (cid == QLatin1String(doc::kCmdPressPull))
      hint = active_->currentFaces().isEmpty() ? tr("Select faces to push or pull") : tr("Specify distance");
    else if (cid == QLatin1String(doc::kCmdThread))
      hint = active_->currentFaces().isEmpty() ? tr("Select a cylindrical face") : QString();
    else if (cid == QLatin1String(doc::kCmdCircPattern))
      hint = tr("Drag the ring to set the total angle");
    else if (cid == QLatin1String(doc::kCmdRevolve))
      hint = tr("Drag the ring or type the angle");
    else if (cid == QLatin1String(doc::kCmdDraft))
      hint = active_->currentFaces().isEmpty() ? tr("Select faces to draft") : tr("Drag the ring or type the angle");
    else if (cid == QLatin1String(doc::kCmdShell))
      hint = active_->currentFaces().isEmpty() ? tr("Select faces to remove, or set the thickness") : tr("Specify thickness");
    else if (cid == QLatin1String(doc::kCmdOffsetFace))
      hint = active_->currentFaces().isEmpty() ? tr("Select faces to offset") : tr("Specify distance");
    else if (cid == QLatin1String(doc::kCmdSweep))
      hint = tr("Drag the arrow to sweep part of the path");
    else if (cid == QLatin1String(doc::kCmdLoft))
      hint = tr("Drag a handle to make the loft leave that profile square to it");
  }
  viewport_->setCursorHint(hint);
  if ((!active_ || active_->commandId() != QLatin1String(doc::kCmdMove)) && !(formOpen() && formSelected_ >= 0))
    viewport_->clearTriad();
  if (!active_) return off();
  if (active_->waitingForSelection()) return off();
  const QString id = active_->commandId();
  const auto& doc = session_.document();
  if (id == QLatin1String(doc::kCmdMove)) {
    // Move/Copy: the triad at the bodies' centre, carried along by the move
    // (Free Move and Translate; the other move types have no triad).
    viewport_->clearDragArrow();
    arrowInput_.clear();
    arrowInput2_.clear();
    const QString type = active_->textInput(QStringLiteral("moveType"));
    if (!type.isEmpty() && type != QLatin1String("Free Move") && type != QLatin1String("Translate")) {
      viewport_->clearTriad();
      return;
    }
    QStringList bodies = active_->currentTools().split(QLatin1Char(';'), Qt::SkipEmptyParts);
    if (bodies.isEmpty() && !active_->currentBody().isEmpty()) bodies << active_->currentBody();
    if (bodies.isEmpty() && !doc.bodies().empty()) bodies << QString::fromStdString(doc.bodies().back().name);
    Bnd_Box box;
    for (const QString& body : bodies) {
      TopoDS_Shape shape;
      if (auto it = shapesBeforeCommand_.find(body.toStdString()); it != shapesBeforeCommand_.end()) shape = it->second;
      else shape = viewport_->bodyShape(body);
      if (!shape.IsNull()) BRepBndLib::Add(shape, box);
    }
    if (box.IsVoid()) {
      viewport_->clearTriad();
      return;
    }
    double x0, y0, z0, x1, y1, z1;
    box.Get(x0, y0, z0, x1, y1, z1);
    const kernel::BoundingBox bb{{x0, y0, z0}, {x1, y1, z1}};
    std::array<double, 6> v{};
    QStringList texts;
    for (int i = 0; i < 6; ++i) {
      const QString in = QString::fromLatin1(kMoveInputs[i]);
      v[i] = active_->realInput(in).value_or(0.0);
      texts << active_->displayText(in);
    }
    gp_Pnt centre((bb.min.x + bb.max.x) / 2, (bb.min.y + bb.max.y) / 2, (bb.min.z + bb.max.z) / 2);
    // Set Pivot: the triad sits on the picked point.
    if (type != QLatin1String("Translate")) {
      const QStringList xyz = active_->textInput(QStringLiteral("pivot")).section(QLatin1Char(';'), 0, 0).split(QLatin1Char(','));
      if (xyz.size() == 3) centre = gp_Pnt(xyz[0].toDouble(), xyz[1].toDouble(), xyz[2].toDouble());
    }
    const gp_Pnt origin(centre.X() + v[0], centre.Y() + v[1], centre.Z() + v[2]);
    viewport_->setTriad(origin, v, texts);
    return;
  }
  std::optional<ArrowPlacement> place;
  QString input;

  if ((id == QLatin1String(doc::kCmdBox) || id == QLatin1String(doc::kCmdCylinder) ||
       id == QLatin1String(doc::kCmdCone)) && !active_->textInput(QStringLiteral("plane")).isEmpty()) {
    // Drawn on a plane: once the base is set, the height from its middle.
    if (drawingPrimitive()) return off();
    try {
      const gp_Ax3 frame = doc.planeFrame(active_->textInput(QStringLiteral("plane")).toStdString());
      double u = active_->realInput(QStringLiteral("x")).value_or(0);
      double v = active_->realInput(QStringLiteral("y")).value_or(0);
      if (id == QLatin1String(doc::kCmdBox)) {
        u += active_->realInput(QStringLiteral("length")).value_or(0) / 2;
        v += active_->realInput(QStringLiteral("width")).value_or(0) / 2;
      }
      const gp_Pnt base = frame.Location()
                              .Translated(gp_Vec(frame.XDirection()) * u)
                              .Translated(gp_Vec(frame.YDirection()) * v)
                              .Translated(gp_Vec(frame.Direction()) * active_->realInput(QStringLiteral("z")).value_or(0));
      place = ArrowPlacement{base, frame.Direction()};
      input = QStringLiteral("height");
    } catch (const std::exception&) {
      return off();
    }
  } else if (id == QLatin1String(doc::kCmdExtrude)) {
    if (active_->textInput(QStringLiteral("extent")) != QLatin1String("Distance")) return off();
    input = QStringLiteral("distance");
    const QString faces = active_->currentFaces();
    if (!faces.isEmpty()) {
      place = facesPlacement(pickedFaces());
    } else {
      QString sketchName = active_->currentSketch();
      if (sketchName.isEmpty() && !doc.sketches().empty()) sketchName = QString::fromStdString(doc.sketches().back().name);
      const auto rec = doc.sketch(sketchName.toStdString());
      if (!rec) return off();
      try {
        const gp_Ax3 frame = doc.planeFrame(rec->plane, rec->offset);
        const auto profiles = cachedProfiles(sketch::Sketch::fromJson(rec->data), frame);
        std::vector<int> picked;
        for (const QString& item : active_->currentProfiles().split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
          const auto xy = item.split(QLatin1Char(','));
          if (xy.size() == 2) picked.push_back(sketch::profileAt(profiles, frame, xy[0].toDouble(), xy[1].toDouble()));
        }
        GProp_GProps all;
        for (int i = 0; i < static_cast<int>(profiles.size()); ++i) {
          if (!picked.empty() && std::find(picked.begin(), picked.end(), i) == picked.end()) continue;
          GProp_GProps g;
          BRepGProp::SurfaceProperties(profiles[i].face, g);
          all.Add(g);
        }
        if (all.Mass() <= 0) return off();
        place = ArrowPlacement{all.CentreOfMass(), frame.Direction()};
      } catch (const std::exception&) {
        return off();
      }
    }
    if (place && active_->textInput(QStringLiteral("start")) == QLatin1String("Offset"))
      place->base.Translate(gp_Vec(place->dir) * active_->realInput(QStringLiteral("startOffset")).value_or(0));
  } else if (id == QLatin1String(doc::kCmdRectPattern)) {
    // An arrow along each direction from what is being patterned; the second
    // only when there is more than one row.
    const auto centre = patternCentre();
    if (!centre) return off();
    gp_Dir d1, d2;
    try {
      d1 = doc.axisFrame(active_->textInput(QStringLiteral("direction1")).toStdString()).Direction();
      d2 = doc.axisFrame(active_->textInput(QStringLiteral("direction2")).toStdString()).Direction();
    } catch (const std::exception&) {
      return off();
    }
    const auto v1 = active_->realInput(QStringLiteral("distance1"));
    const auto v2 = active_->realInput(QStringLiteral("distance2"));
    if (!v1) return off();
    arrowInput_ = QStringLiteral("distance1");
    viewport_->setDragArrow(*centre, d1, *v1, active_->displayText(arrowInput_));
    attachArrowCompleters();
    if (v2 && active_->intInput(QStringLiteral("quantity2")).value_or(1) > 1) {
      arrowInput2_ = QStringLiteral("distance2");
      viewport_->setDragArrow(*centre, d2, *v2, active_->displayText(arrowInput2_), 1);
    } else {
      arrowInput2_.clear();
      viewport_->clearSecondArrow();
    }
    return;
  } else if (id == QLatin1String(doc::kCmdEmboss)) {
    // Emboss: arrows along the sketch's X and Y from the profiles' middle for
    // the Horizontal and Vertical Distance.
    QString sketchName = active_->currentSketch();
    if (sketchName.isEmpty() && !doc.sketches().empty()) sketchName = QString::fromStdString(doc.sketches().back().name);
    const auto rec = doc.sketch(sketchName.toStdString());
    if (!rec) return off();
    try {
      const gp_Ax3 frame = doc.planeFrame(rec->plane, rec->offset);
      const auto profiles = cachedProfiles(sketch::Sketch::fromJson(rec->data), frame);
      std::vector<int> picked;
      for (const QString& item : active_->currentProfiles().split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
        const auto xy = item.split(QLatin1Char(','));
        if (xy.size() == 2) picked.push_back(sketch::profileAt(profiles, frame, xy[0].toDouble(), xy[1].toDouble()));
      }
      Bnd_Box box;
      for (int i = 0; i < static_cast<int>(profiles.size()); ++i)
        if (picked.empty() || std::find(picked.begin(), picked.end(), i) != picked.end())
          BRepBndLib::Add(profiles[i].face, box);
      if (box.IsVoid()) return off();
      double x0, y0, z0, x1, y1, z1;
      box.Get(x0, y0, z0, x1, y1, z1);
      const gp_Pnt mid((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2);
      const auto h = active_->realInput(QStringLiteral("horizontal"));
      const auto v = active_->realInput(QStringLiteral("vertical"));
      if (!h || !v) return off();
      arrowInput_ = QStringLiteral("horizontal");
      viewport_->setDragArrow(mid, frame.XDirection(), *h, active_->displayText(arrowInput_));
      arrowInput2_ = QStringLiteral("vertical");
      viewport_->setDragArrow(mid, frame.YDirection(), *v, active_->displayText(arrowInput2_), 1);
      attachArrowCompleters();
    } catch (const std::exception&) {
      return off();
    }
    return;
  } else if (id == QLatin1String(doc::kCmdThread)) {
    // Full Length off: an arrow for the offset from the face's end and one for
    // the threaded length from there, both along the cylinder.
    if (active_->textInput(QStringLiteral("fullLength")) != QLatin1String("No")) return off();
    const auto faces = pickedFaces();
    if (faces.empty() || faces.front().ShapeType() != TopAbs_FACE) return off();
    const TopoDS_Face face = TopoDS::Face(faces.front());
    BRepAdaptor_Surface s(face, true);
    if (s.GetType() != GeomAbs_Cylinder) return off();
    const gp_Cylinder cyl = s.Cylinder();
    double u0, u1, v0, v1;
    BRepTools::UVBounds(face, u0, u1, v0, v1);
    const gp_Dir z = cyl.Axis().Direction();
    // On the face, on the side the face's middle is.
    const gp_Pnt mid = s.Value((u0 + u1) / 2, (v0 + v1) / 2);
    gp_Vec radial(cyl.Axis().Location(), mid);
    radial -= gp_Vec(z) * radial.Dot(gp_Vec(z));
    const gp_Pnt end = cyl.Axis().Location().Translated(gp_Vec(z) * v0 + radial);
    const auto offset = active_->realInput(QStringLiteral("offset"));
    const auto length = active_->realInput(QStringLiteral("length"));
    if (!offset || !length) return off();
    arrowInput_ = QStringLiteral("length");
    viewport_->setDragArrow(end.Translated(gp_Vec(z) * *offset), z, *length, active_->displayText(arrowInput_));
    arrowInput2_ = QStringLiteral("offset");
    viewport_->setDragArrow(end, z, *offset, active_->displayText(arrowInput2_), 1);
    attachArrowCompleters();
    return;
  } else if (id == QLatin1String(doc::kCmdPressPull) || id == QLatin1String(doc::kCmdOffsetFace) ||
             id == QLatin1String(doc::kCmdSurfOffset)) {
    input = QStringLiteral("distance");
    place = facesPlacement(pickedFaces());
  } else if (id == QLatin1String(doc::kCmdSurfExtrude)) {
    // Surface Extrude: from the middle of the sketch's curves, along its normal.
    QString sketchName = active_->currentSketch();
    if (sketchName.isEmpty() && !doc.sketches().empty()) sketchName = QString::fromStdString(doc.sketches().back().name);
    const auto rec = doc.sketch(sketchName.toStdString());
    if (!rec) return off();
    try {
      const gp_Ax3 frame = doc.planeFrame(rec->plane, rec->offset);
      const auto bb = kernel::boundingBox(sketch::curves(sketch::Sketch::fromJson(rec->data), frame));
      place = ArrowPlacement{gp_Pnt((bb.min.x + bb.max.x) / 2, (bb.min.y + bb.max.y) / 2, (bb.min.z + bb.max.z) / 2),
                             frame.Direction()};
    } catch (const std::exception&) {
      return off();
    }
    input = QStringLiteral("distance");
  } else if (id == QLatin1String(doc::kCmdCircPattern)) {
    // A ring round the pattern's axis through what is patterned; its ball sets
    // the total angle.
    const auto centre = patternCentre();
    const auto angle = active_->realInput(QStringLiteral("angle"));
    if (!centre || !angle) return off();
    try {
      const gp_Ax1 axis = doc.axisFrame(active_->textInput(QStringLiteral("axis")).toStdString());
      const gp_Vec w(axis.Location(), *centre);
      const gp_Pnt foot = axis.Location().Translated(gp_Vec(axis.Direction()) * w.Dot(gp_Vec(axis.Direction())));
      const gp_Vec out(foot, *centre);
      if (out.Magnitude() < 1e-9) return off();
      arrowInput_ = QStringLiteral("angle");
      arrowInput2_.clear();
      viewport_->clearSecondArrow();
      viewport_->setDragRing(gp_Ax1(foot, axis.Direction()), gp_Dir(out),
                             std::max(out.Magnitude(), viewport_->modelPerPixel() * 60), *angle, active_->displayText(arrowInput_));
      attachArrowCompleters();
      return;
    } catch (const std::exception&) {
      return off();
    }
  } else if (id == QLatin1String(doc::kCmdRevolve)) {
    // A ring round the axis through the middle of the profiles; its ball
    // sets the angle, as in the familiar tool.
    QString sketchName = active_->currentSketch();
    if (sketchName.isEmpty() && !doc.sketches().empty()) sketchName = QString::fromStdString(doc.sketches().back().name);
    const auto rec = doc.sketch(sketchName.toStdString());
    const auto angle = active_->realInput(QStringLiteral("angle"));
    if (!rec || !angle) return off();
    try {
      const gp_Ax1 axis = doc::revolveAxis(doc, sketchName.toStdString(), active_->textInput(QStringLiteral("axis")).toStdString(),
                                           active_->textInput(QStringLiteral("constructionAxis")).toStdString(),
                                           static_cast<int>(active_->intInput(QStringLiteral("axisLine")).value_or(1)));
      const gp_Ax3 frame = doc.planeFrame(rec->plane, rec->offset);
      const auto profiles = cachedProfiles(sketch::Sketch::fromJson(rec->data), frame);
      GProp_GProps all;
      for (const auto& pr : profiles) {
        GProp_GProps g;
        BRepGProp::SurfaceProperties(pr.face, g);
        all.Add(g);
      }
      if (all.Mass() <= 0) return off();
      const gp_Pnt c = all.CentreOfMass();
      // The centre's foot on the axis, and the way out to it.
      const gp_Vec w(axis.Location(), c);
      const gp_Pnt foot = axis.Location().Translated(gp_Vec(axis.Direction()) * w.Dot(gp_Vec(axis.Direction())));
      const gp_Vec out(foot, c);
      if (out.Magnitude() < 1e-9) return off();
      // The symmetric revolve turns half each way: the ring starts half back.
      gp_Dir ref(out);
      const bool symmetric = active_->textInput(QStringLiteral("direction")) == QLatin1String("Symmetric");
      const double shown = symmetric ? *angle / 2 : *angle;
      arrowInput_ = QStringLiteral("angle");
      arrowInput2_.clear();
      viewport_->clearSecondArrow();
      viewport_->setDragRing(gp_Ax1(foot, axis.Direction()), ref, std::max(out.Magnitude() * 1.25, viewport_->modelPerPixel() * 60),
                             shown, active_->displayText(arrowInput_));
      attachArrowCompleters();
      return;
    } catch (const std::exception&) {
      return off();
    }
  } else if (id == QLatin1String(doc::kCmdDraft)) {
    // A ring on the first face, round a line through it square to the pull:
    // its ball tilts from the pull direction by the draft angle.
    const auto angle = active_->realInput(QStringLiteral("angle"));
    const auto face = facesPlacement(pickedFaces());
    if (!angle || !face) return off();
    try {
      gp_Dir pull = doc.planeFrame(active_->textInput(QStringLiteral("plane")).toStdString()).Direction();
      if (active_->textInput(QStringLiteral("flip")) == QLatin1String("Flipped")) pull.Reverse();
      const gp_Vec across = gp_Vec(face->dir).Crossed(gp_Vec(pull));
      if (across.Magnitude() < 1e-6) return off();   // a face square to the pull: no draft to show
      arrowInput_ = QStringLiteral("angle");
      arrowInput2_.clear();
      viewport_->clearSecondArrow();
      viewport_->setDragRing(gp_Ax1(face->base, gp_Dir(across)), pull, viewport_->modelPerPixel() * 70, *angle,
                             active_->displayText(arrowInput_));
      attachArrowCompleters();
      return;
    } catch (const std::exception&) {
      return off();
    }
  } else if (id == QLatin1String(doc::kCmdShell)) {
    // Thickness: from the open face, into the body.
    input = QStringLiteral("thickness");
    place = facesPlacement(pickedFaces());
    if (place) {
      place->dir.Reverse();
      if (active_->textInput(QStringLiteral("direction")) == QLatin1String("Outside")) place->dir.Reverse();
    }
  } else if (id == QLatin1String(doc::kCmdHole)) {
    // Depth: at the first position, along the hole into the face.
    if (active_->textInput(QStringLiteral("placement")) != QLatin1String("On Face") ||
        active_->textInput(QStringLiteral("extent")) == QLatin1String("All"))
      return off();
    const QStringList pts = active_->textInput(QStringLiteral("points")).split(QLatin1Char(';'), Qt::SkipEmptyParts);
    if (pts.isEmpty()) return off();
    const QStringList xyz = pts.front().split(QLatin1Char(','));
    if (xyz.size() != 3) return off();
    const TopoDS_Shape body = viewport_->bodyShape(active_->currentBody());
    const auto at = body.IsNull() ? std::nullopt
                                  : kernel::pointOnBody(body, {xyz[0].toDouble(), xyz[1].toDouble(), xyz[2].toDouble()});
    if (!at) return off();
    input = QStringLiteral("depth");
    place = ArrowPlacement{gp_Pnt(at->point.x, at->point.y, at->point.z), gp_Dir(-at->normal.x, -at->normal.y, -at->normal.z)};
  } else if (id == QLatin1String(doc::kCmdSweep)) {
    // Sweep along a sketch path: an arrow at the end of the swept part, along
    // the path there; dragging it sets Distance (how much of the path, 0 - 1).
    if (active_->textInput(QStringLiteral("pathType")) == QLatin1String("Edges") ||
        active_->textInput(QStringLiteral("sweepType")) == QLatin1String("Path + Guide Rail"))
      return off();
    const auto& all = doc.sketches();
    std::string pathName = active_->textInput(QStringLiteral("path")).toStdString();
    std::string profName = active_->textInput(QStringLiteral("sketch")).toStdString();
    if (pathName.empty() && !all.empty()) pathName = all.back().name;
    if (profName.empty())
      for (auto it = all.rbegin(); it != all.rend(); ++it)
        if (it->name != pathName) {
          profName = it->name;
          break;
        }
    const auto pathRec = doc.sketch(pathName);
    const auto profRec = doc.sketch(profName);
    const auto fraction = active_->realInput(QStringLiteral("distance"));
    if (!pathRec || !profRec || !fraction) return off();
    try {
      const TopoDS_Shape curves = sketch::curves(sketch::Sketch::fromJson(pathRec->data),
                                                 doc.planeFrame(pathRec->plane, pathRec->offset), false);
      TopTools_ListOfShape edges;
      for (TopExp_Explorer it(curves, TopAbs_EDGE); it.More(); it.Next()) edges.Append(it.Current());
      BRepBuilderAPI_MakeWire mw;
      mw.Add(edges);
      if (!mw.IsDone()) return off();
      BRepAdaptor_CompCurve cc(mw.Wire());
      const double length = GCPnts_AbscissaPoint::Length(cc);
      if (length < 1e-9) return off();
      const auto bb = kernel::boundingBox(sketch::curves(sketch::Sketch::fromJson(profRec->data),
                                                         doc.planeFrame(profRec->plane, profRec->offset)));
      const gp_Pnt centre((bb.min.x + bb.max.x) / 2, (bb.min.y + bb.max.y) / 2, (bb.min.z + bb.max.z) / 2);
      // The sweep starts at the path's end nearer the profile.
      const bool forward = cc.Value(cc.FirstParameter()).Distance(centre) <= cc.Value(cc.LastParameter()).Distance(centre);
      const double d = std::clamp(*fraction, 0.0, 1.0);
      const GCPnts_AbscissaPoint at(cc, forward ? d * length : -d * length,
                                    forward ? cc.FirstParameter() : cc.LastParameter());
      if (!at.IsDone()) return off();
      gp_Pnt tip;
      gp_Vec tangent;
      cc.D1(at.Parameter(), tip, tangent);
      if (!forward) tangent.Reverse();
      if (tangent.Magnitude() < 1e-12) return off();
      const gp_Dir dir(tangent);
      sweepLength_ = length;
      arrowInput_ = QStringLiteral("distance");
      arrowInput2_.clear();
      viewport_->clearSecondArrow();
      viewport_->setDragArrow(tip.Translated(gp_Vec(dir) * (-d * length)), dir, d * length,
                              active_->displayText(arrowInput_));
    } catch (const std::exception&) {
      return off();
    }
    return;
  } else if (id == QLatin1String(doc::kCmdLoft)) {
    // Loft: a handle on the first and on the last profile, along its normal
    // toward the other; dragging one sets that end's takeoff.
    if (active_->textInput(QStringLiteral("guide")) != QLatin1String("None") ||
        active_->textInput(QStringLiteral("transition")) == QLatin1String("Ruled"))
      return off();
    QStringList names = active_->textInput(QStringLiteral("sections")).split(QLatin1Char(';'), Qt::SkipEmptyParts);
    if (names.isEmpty())
      for (const auto& sk : doc.sketches()) names << QString::fromStdString(sk.name);
    if (names.size() < 2) return off();
    auto frameOf = [&](const QString& n) -> std::optional<std::pair<gp_Pnt, gp_Dir>> {
      const auto rec = doc.sketch(n.trimmed().toStdString());
      if (!rec) return std::nullopt;
      try {
        const gp_Ax3 fr = doc.planeFrame(rec->plane, rec->offset);
        const TopoDS_Shape curves = sketch::curves(sketch::Sketch::fromJson(rec->data), fr);
        if (curves.IsNull() || !TopExp_Explorer(curves, TopAbs_EDGE).More()) return std::nullopt;
        const auto bb = kernel::boundingBox(curves);
        return std::pair{gp_Pnt((bb.min.x + bb.max.x) / 2, (bb.min.y + bb.max.y) / 2, (bb.min.z + bb.max.z) / 2), fr.Direction()};
      } catch (const std::exception&) {
        return std::nullopt;
      }
    };
    const auto a = frameOf(names.front()), b = frameOf(names.back());
    const auto v0 = active_->realInput(QStringLiteral("startTakeoff")), v1 = active_->realInput(QStringLiteral("endTakeoff"));
    if (!a || !b || !v0 || !v1) return off();
    gp_Dir d0 = a->second, d1 = b->second;
    if (gp_Vec(a->first, b->first).Dot(gp_Vec(d0)) < 0) d0.Reverse();
    if (gp_Vec(b->first, a->first).Dot(gp_Vec(d1)) < 0) d1.Reverse();
    arrowInput_ = QStringLiteral("startTakeoff");
    arrowInput2_ = QStringLiteral("endTakeoff");
    viewport_->setDragArrow(a->first, d0, *v0, active_->displayText(arrowInput_));
    viewport_->setDragArrow(b->first, d1, *v1, active_->displayText(arrowInput2_), 1);
    attachArrowCompleters();
    return;
  } else if (id == QLatin1String(doc::kCmdFillet) || id == QLatin1String(doc::kCmdChamfer)) {
    input = id != QLatin1String(doc::kCmdFillet) ? QStringLiteral("distance")
            : active_->textInput(QStringLiteral("radiusType")) == QLatin1String("Chord Length") ? QStringLiteral("chord")
                                                                                                : QStringLiteral("radius");
    for (const auto& e : pickedEdges_)
      if (!e.IsNull()) {
        place = edgePlacement(e, viewport_->bodyShape(active_->currentBody()));
        break;
      }
  }
  const auto value = input.isEmpty() ? std::nullopt : active_->realInput(input);
  if (!place || !value) return off();
  arrowInput_ = input;
  viewport_->setDragArrow(place->base, place->dir, *value, active_->displayText(input));
  attachArrowCompleters();
  // Two Sides: a second arrow pointing the other way sets side 2's distance.
  const auto value2 = (id == QLatin1String(doc::kCmdExtrude) || id == QLatin1String(doc::kCmdSurfExtrude)) &&
                              active_->textInput(QStringLiteral("direction")) == QLatin1String("Two Sides")
                          ? active_->realInput(QStringLiteral("distance2"))
                          : std::nullopt;
  if (value2) {
    arrowInput2_ = QStringLiteral("distance2");
    viewport_->setDragArrow(place->base, place->dir.Reversed(), *value2, active_->displayText(arrowInput2_), 1);
  } else {
    arrowInput2_.clear();
    viewport_->clearSecondArrow();
  }
}

void MainWindow::attachArrowCompleters() {
  for (int i = 0; i < 2; ++i)
    if (QLineEdit* box = viewport_->dragArrowBox(i))
      ParameterCompleter::attach(box, [this] {
        QStringList n;
        for (const auto& prm : session_.document().userParameters()) n << QString::fromStdString(prm.name);
        return n;
      });
}

void MainWindow::onDragArrow(double value) {
  if (sectionPanel_ && !sectionPicking_) {
    emit sectionArrowMoved(value);
    return;
  }
  if (!active_ || arrowInput_.isEmpty()) return;
  const QString id = active_->commandId();
  // Fillet and chamfer sizes, and pattern distances, stay positive.
  if (id == QLatin1String(doc::kCmdRectPattern) || id == QLatin1String(doc::kCmdThread))
    value = std::max(value, viewport_->modelPerPixel());
  if (id == QLatin1String(doc::kCmdFillet) || id == QLatin1String(doc::kCmdChamfer) ||
      id == QLatin1String(doc::kCmdShell) || id == QLatin1String(doc::kCmdHole))
    value = std::max(value, viewport_->modelPerPixel());   // sizes and depths stay positive
  // Extruding body faces: pulling out joins, pushing in cuts (as Fusion does).
  if (id == QLatin1String(doc::kCmdExtrude) && !active_->currentFaces().isEmpty()) {
    const QString op = active_->textInput(QStringLiteral("operation"));
    if (value < 0 && op == QLatin1String("Join")) active_->setInputForTest(QStringLiteral("operation"), QStringLiteral("Cut"));
    if (value > 0 && op == QLatin1String("Cut")) active_->setInputForTest(QStringLiteral("operation"), QStringLiteral("Join"));
  }
  if (id == QLatin1String(doc::kCmdCircPattern)) value = std::clamp(value, 1e-3, 2 * M_PI);
  if (id == QLatin1String(doc::kCmdRevolve)) {
    // The ring's angle: within (0, 360 deg] (twice that shown when symmetric).
    if (active_->textInput(QStringLiteral("direction")) == QLatin1String("Symmetric")) value *= 2;
    value = std::clamp(value, 1e-3, 2 * M_PI);
  }
  if (id == QLatin1String(doc::kCmdLoft)) {   // a takeoff is never negative; zero is "free"
    active_->setRealInput(arrowInput_, std::max(value, 0.0));
    return;
  }
  // Sweep: the arrow's length is that much of the path.
  if (id == QLatin1String(doc::kCmdSweep)) value = std::clamp(value / std::max(sweepLength_, 1e-9), 0.01, 1.0);
  if (std::abs(value) < 1e-9) return;   // zero is never valid for these inputs
  active_->setRealInput(arrowInput_, value);
}

} // namespace tsr::app
