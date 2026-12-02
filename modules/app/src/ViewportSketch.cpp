// Viewport: sketches, profiles, plane picking and the sketch-editor hooks.
#include "Viewport.h"
#include "tsr/kernel/Kernel.h"

#include <QTimer>
#include <AIS_InteractiveContext.hxx>
#include <QMenu>

#include <limits>

#include <gp_Lin.hxx>

#include <IntCurvesFace_ShapeIntersector.hxx>
#include "Theme.h"

#include <AIS_Point.hxx>
#include <AIS_TextLabel.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopExp_Explorer.hxx>
#include <TopExp.hxx>
#include <ShapeAnalysis_Surface.hxx>
#include <SelectMgr_ViewerSelector.hxx>
#include <SelectMgr_SensitiveEntity.hxx>
#include <SelectMgr_Selection.hxx>
#include <BRep_Tool.hxx>
#include <BRepGProp_Face.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <Geom_CartesianPoint.hxx>
#include <Prs3d_PointAspect.hxx>
#include <Graphic3d_Camera.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <Prs3d_LineAspect.hxx>
#include <TopoDS_Compound.hxx>
#include <BRep_Builder.hxx>
#include <Prs3d_ShadingAspect.hxx>
#include <StdSelect_BRepOwner.hxx>
#include <TopoDS.hxx>
#include <gp_Pln.hxx>

#include <QMouseEvent>

#include <algorithm>

namespace tsr::app {

namespace {
Quantity_Color rgb(int r, int g, int b) { return Quantity_Color(r / 255.0, g / 255.0, b / 255.0, Quantity_TOC_sRGB); }

void lineStyle(const Handle(AIS_Shape)& s, const Quantity_Color& c, double width, Aspect_TypeOfLine type) {
  s->SetColor(c);
  s->SetWidth(width);
  s->Attributes()->SetWireAspect(new Prs3d_LineAspect(c, type, width));
  s->Attributes()->SetLineAspect(new Prs3d_LineAspect(c, type, width));
}

void faceStyle(const Handle(AIS_Shape)& s, const Quantity_Color& c, double transparency) {
  Graphic3d_MaterialAspect m(Graphic3d_NameOfMaterial_UserDefined);
  m.SetDiffuseColor(c);
  m.SetAmbientColor(c);
  m.SetSpecularColor(Quantity_Color(Quantity_NOC_BLACK));
  m.SetEmissiveColor(Quantity_Color(c.Rgb() * 0.3f));
  s->SetMaterial(m);
  s->SetTransparency(transparency);
  s->Attributes()->SetFaceBoundaryDraw(false);
}
} // namespace

void Viewport::setInteractor(ViewInteractor* interactor) {
  interactor_ = interactor;
  if (interactor_ && !context_.IsNull()) context_->ClearSelected(false);
  redrawAll();
}

bool Viewport::planePoint(const QPointF& pos, const gp_Ax3& frame, gp_Pnt& out) const {
  if (view_.IsNull()) return false;
  const Graphic3d_Vec2i px = toPixels(pos);
  Standard_Real x, y, z, vx, vy, vz;
  view_->ConvertWithProj(px.x(), px.y(), x, y, z, vx, vy, vz);
  const gp_Pnt p(x, y, z);
  const gp_Vec d(vx, vy, vz);
  const gp_Vec n(frame.Direction());
  const double denom = d.Dot(n);
  if (std::abs(denom) < 1e-12) return false;
  const double t = gp_Vec(p, frame.Location()).Dot(n) / denom;
  out = p.Translated(d * t);
  return true;
}

QPointF Viewport::toWidget(const gp_Pnt& p) const {
  if (view_.IsNull()) return QPointF(width() / 2.0, height() / 2.0);
  Standard_Integer x = 0, y = 0;
  view_->Convert(p.X(), p.Y(), p.Z(), x, y);
  const qreal r = devicePixelRatioF();
  return QPointF(x / r, y / r);
}

double Viewport::modelPerPixel() const {
  if (view_.IsNull()) return 0.01;
  try {
    return view_->Convert(100) / 100.0 * devicePixelRatioF();
  } catch (const Standard_Failure&) {
    return 0.01;   // the window is not mapped yet
  }
}

void Viewport::lookAt(const gp_Ax3& frame, double size, std::optional<gp_Pnt> center) {
  if (view_.IsNull()) return;
  if (!glReady_) {
    pendingLook_ = PendingLook{frame, size, center};
    return;
  }
  AbortViewAnimation();
  // Look straight at the plane: eye on its normal, sketch Y up.
  const Handle(Graphic3d_Camera)& cam = view_->Camera();
  const gp_Pnt c = center.value_or(frame.Location());
  const double dist = std::max(cam->Distance(), 1.0);
  cam->SetEyeAndCenter(c.Translated(gp_Vec(frame.Direction()) * dist), c);
  cam->SetUp(frame.YDirection());
  if (size > 0) view_->SetSize(size);
  view_->ZFitAll();
  redrawAll();
}

void Viewport::setGridPlane(const gp_Ax3& frame) {
  if (viewer_.IsNull()) return;
  viewer_->SetPrivilegedPlane(frame);
  if (grid_) viewer_->ActivateGrid(Aspect_GT_Rectangular, Aspect_GDM_Lines);
  redrawAll();
}

// ---------------------------------------------------------------------------
void Viewport::setSketches(std::vector<SketchDisplay> sketches) {
  sketches_ = std::move(sketches);
  if (glReady_) rebuildSketches();
}

void Viewport::rebuildSketches() {
  if (context_.IsNull()) return;
  for (auto& s : sketchCurves_) context_->Remove(s, false);
  for (auto& p : profileObjects_) context_->Remove(p.shape, false);
  sketchCurves_.clear();
  profileObjects_.clear();

  for (const auto& sk : sketches_) {
    if (!sk.visible) continue;
    if (!sk.curves.IsNull()) {
      Handle(AIS_Shape) c = new AIS_Shape(sk.curves);
      const QColor sc = themeColors().sketchFinished;
      lineStyle(c, rgb(sc.red(), sc.green(), sc.blue()), 2.0, Aspect_TOL_SOLID);
      context_->Display(c, AIS_WireFrame, -1, false);
      sketchCurves_.push_back(c);
    }
    if (!sk.fixedCurves.IsNull()) {
      Handle(AIS_Shape) c = new AIS_Shape(sk.fixedCurves);
      const QColor fc = themeColors().sketchFixed;
      lineStyle(c, rgb(fc.red(), fc.green(), fc.blue()), 2.0, Aspect_TOL_SOLID);
      context_->Display(c, AIS_WireFrame, -1, false);
      sketchCurves_.push_back(c);
    }
    if (!sk.construction.IsNull()) {
      Handle(AIS_Shape) c = new AIS_Shape(sk.construction);
      lineStyle(c, rgb(230, 130, 40), 1.2, Aspect_TOL_DASH);
      context_->Display(c, AIS_WireFrame, -1, false);
      sketchCurves_.push_back(c);
    }
    for (int i = 0; i < static_cast<int>(sk.profiles.size()); ++i) {
      Handle(AIS_Shape) f = new AIS_Shape(sk.profiles[i].face);
      const bool picked = sk.name == pickedSketch_ &&
                          std::find(pickedProfiles_.begin(), pickedProfiles_.end(), i) != pickedProfiles_.end();
      faceStyle(f, picked ? rgb(40, 120, 230) : rgb(150, 190, 240), picked ? 0.35 : (profilePicking_ ? 0.6 : 0.82));
      context_->Display(f, AIS_Shaded, 0, false);
      profileObjects_.push_back({f, sk.name, i});
    }
  }
  applyPickModes();
  redrawAll();
}

void Viewport::setProfilePicking(bool on) {
  if (profilePicking_ == on) return;
  profilePicking_ = on;
  if (!on) {
    pickedSketch_.clear();
    pickedProfiles_.clear();
  }
  if (glReady_) rebuildSketches();
}

void Viewport::setPickedProfiles(const std::string& sketch, const std::vector<int>& indices) {
  pickedSketch_ = sketch;
  pickedProfiles_ = indices;
  if (glReady_) rebuildSketches();
}

void Viewport::setConstructionPlanes(const std::vector<std::pair<std::string, gp_Ax3>>& planes) {
  constructionPlanes_ = planes;
  rebuildConstruction();
}

void Viewport::setConstructionAxesPoints(const std::vector<std::pair<std::string, gp_Ax1>>& axes,
                                         const std::vector<std::pair<std::string, gp_Pnt>>& points) {
  constructionAxes_ = axes;
  constructionPoints_ = points;
  rebuildConstruction();
}

void Viewport::setJointOrigins(const std::vector<std::pair<std::string, gp_Ax3>>& origins) {
  jointOrigins_ = origins;
  rebuildConstruction();
}

void Viewport::setConstructionPicking(bool on) {
  constructionPicking_ = on;
  if (context_.IsNull()) return;
  for (auto& [o, spec] : constructionPicks_) {
    if (on) context_->Activate(o, 0);
    else context_->Deactivate(o);
  }
}

void Viewport::rebuildConstruction() {
  if (context_.IsNull()) return;
  constructionPicks_.clear();
  for (auto& [o, n] : constructionObjects_) context_->Remove(o, false);
  constructionObjects_.clear();
  Standard_Real vw = 10, vh = 10;
  if (!view_.IsNull()) view_->Size(vw, vh);
  const double half = std::max(2.0, std::min(vw, vh) * 0.22);
  for (const auto& [name, frame] : constructionPlanes_) {
    const TopoDS_Face face = BRepBuilderAPI_MakeFace(gp_Pln(frame), -half, half, -half, half).Face();
    Handle(AIS_Shape) s = new AIS_Shape(face);
    faceStyle(s, rgb(240, 160, 60), 0.75);
    s->Attributes()->SetFaceBoundaryDraw(true);
    s->Attributes()->SetFaceBoundaryAspect(new Prs3d_LineAspect(rgb(240, 160, 60), Aspect_TOL_SOLID, 1.5));
    context_->Display(s, AIS_Shaded, 0, false);
    if (!planePicking_) context_->Deactivate(s);
    constructionObjects_.emplace_back(s, name);
    Handle(AIS_TextLabel) t = new AIS_TextLabel();
    t->SetText(TCollection_ExtendedString(name.c_str()));
    t->SetPosition(frame.Location().Translated(gp_Vec(frame.XDirection()) * half + gp_Vec(frame.YDirection()) * half));
    t->SetHeight(12);
    t->SetColor(rgb(240, 170, 80));
    context_->Display(t, 0, -1, false);
    constructionObjects_.emplace_back(t, std::string());
  }
  const Quantity_Color orange = rgb(240, 160, 60);
  auto label = [&](const std::string& name, const gp_Pnt& at) {
    Handle(AIS_TextLabel) t = new AIS_TextLabel();
    t->SetText(TCollection_ExtendedString(name.c_str()));
    t->SetPosition(at);
    t->SetHeight(12);
    t->SetColor(rgb(240, 170, 80));
    context_->Display(t, 0, -1, false);
    constructionObjects_.emplace_back(t, std::string());
  };
  // Axes: long dashed lines through their origin.
  const double reach = half * 2.5;
  for (const auto& [name, ax] : constructionAxes_) {
    const gp_Vec d(ax.Direction());
    const gp_Pnt a = ax.Location().Translated(-d * reach), b = ax.Location().Translated(d * reach);
    Handle(AIS_Shape) l = new AIS_Shape(BRepBuilderAPI_MakeEdge(a, b).Shape());
    lineStyle(l, orange, 2.0, Aspect_TOL_DASH);
    context_->Display(l, AIS_WireFrame, 0, false);
    if (!constructionPicking_) context_->Deactivate(l);
    constructionObjects_.emplace_back(l, std::string());
    constructionPicks_.emplace_back(l, "axis:" + name);
    label(name, b);
  }
  // Points: small rings, drawn over the bodies.
  for (const auto& [name, p] : constructionPoints_) {
    Handle(AIS_Point) pt = new AIS_Point(new Geom_CartesianPoint(p));
    pt->Attributes()->SetPointAspect(new Prs3d_PointAspect(Aspect_TOM_O_POINT, orange, 2.5));
    context_->Display(pt, 0, 0, false);
    if (!constructionPicking_) context_->Deactivate(pt);
    context_->SetZLayer(pt, Graphic3d_ZLayerId_Topmost);
    constructionObjects_.emplace_back(pt, std::string());
    constructionPicks_.emplace_back(pt, "point:" + name);
    label(name, p.Translated(gp_Vec(0, 0, modelPerPixel() * 12)));
  }
  // Joint origins: X red, Y green, Z blue, drawn over the bodies; the Z arm
  // (the joint's axis) is the one that answers clicks.
  // (The scale is only asked for when there is something to draw: an
  // unmapped view cannot answer.)
  const double arm = jointOrigins_.empty() ? 0.0 : modelPerPixel() * 40;
  for (const auto& [name, f] : jointOrigins_) {
    const gp_Pnt o = f.Location();
    const std::pair<gp_Dir, Quantity_Color> arms[] = {{f.XDirection(), rgb(220, 60, 60)},
                                                      {f.YDirection(), rgb(60, 170, 60)},
                                                      {f.Direction(), rgb(60, 110, 230)}};
    for (const auto& [d, col] : arms) {
      Handle(AIS_Shape) l = new AIS_Shape(BRepBuilderAPI_MakeEdge(o, o.Translated(gp_Vec(d) * arm)).Shape());
      lineStyle(l, col, 3.0, Aspect_TOL_SOLID);
      context_->Display(l, AIS_WireFrame, 0, false);
      context_->SetZLayer(l, Graphic3d_ZLayerId_Topmost);
      if (!constructionPicking_) context_->Deactivate(l);
      constructionObjects_.emplace_back(l, std::string());
      constructionPicks_.emplace_back(l, "jointOrigin:" + name);
    }
    label(name, o.Translated(gp_Vec(f.Direction()) * arm * 1.1));
  }
  redrawAll();
}

void Viewport::setPlanePicking(bool on) {
  planePicking_ = on;
  if (context_.IsNull()) return;
  clearPlaneGrid();
  for (auto& [shape, spec] : planeObjects_) context_->Remove(shape, false);
  planeObjects_.clear();
  planeCentres_.clear();
  if (on) {
    // Origin planes as small translucent squares in the positive quadrants
    // (sized to the view), the origin axes and the origin point. The plane
    // under the cursor lights up before it is clicked.
    Standard_Real vw = 10, vh = 10;
    if (!view_.IsNull()) view_->Size(vw, vh);
    const double size = std::max(1.0, std::min(vw, vh) * 0.2);
    const double gap = size * 0.08;
    const Quantity_Color beige = rgb(226, 170, 140);
    Handle(Prs3d_Drawer) hover = new Prs3d_Drawer();
    hover->SetColor(rgb(235, 235, 235));
    hover->SetTransparency(0.15f);
    hover->SetDisplayMode(AIS_Shaded);
    hover->SetZLayer(Graphic3d_ZLayerId_Top);
    for (const char* spec : {"XY", "XZ", "YZ"}) {
      const gp_Ax3 frame = sketch::planeFrame(spec);
      // XZ's sketch Y is world Z and its X is world X; YZ's are world Y/Z.
      const TopoDS_Face face = BRepBuilderAPI_MakeFace(gp_Pln(frame), gap, gap + size, gap, gap + size).Face();
      Handle(AIS_Shape) s = new AIS_Shape(face);
      faceStyle(s, beige, 0.5);
      s->Attributes()->SetFaceBoundaryDraw(true);
      s->Attributes()->SetFaceBoundaryAspect(new Prs3d_LineAspect(rgb(200, 140, 110), Aspect_TOL_SOLID, 1.0));
      s->SetDynamicHilightAttributes(hover);
      context_->Display(s, AIS_Shaded, 0, false);
      planeObjects_.emplace_back(s, spec);
      planeCentres_.emplace_back(spec, sketch::toWorld(frame, gap + size / 2, gap + size / 2));
    }
    const struct { gp_Dir d; Quantity_Color c; } axes[] = {
        {gp::DX(), rgb(220, 60, 60)}, {gp::DY(), rgb(70, 200, 80)}, {gp::DZ(), rgb(60, 110, 235)}};
    for (const auto& a : axes) {
      Handle(AIS_Shape) l = new AIS_Shape(BRepBuilderAPI_MakeEdge(gp::Origin(), gp::Origin().Translated(gp_Vec(a.d) * size * 1.25)).Shape());
      lineStyle(l, a.c, 3.0, Aspect_TOL_SOLID);
      context_->Display(l, AIS_WireFrame, -1, false);
      planeObjects_.emplace_back(l, std::string());
    }
    Handle(AIS_Point) origin = new AIS_Point(new Geom_CartesianPoint(gp::Origin()));
    origin->Attributes()->SetPointAspect(new Prs3d_PointAspect(Aspect_TOM_BALL, rgb(240, 240, 240), 2.5));
    context_->Display(origin, 0, -1, false);
    context_->SetZLayer(origin, Graphic3d_ZLayerId_Topmost);
    planeObjects_.emplace_back(origin, std::string());
  }
  for (auto& [o, n] : constructionObjects_) {
    if (n.empty()) continue;
    context_->Deactivate(o);
    if (on) context_->Activate(o, 0);
  }
  applyPickModes();
  redrawAll();
}

void Viewport::clearHoverHighlight() {
  if (!hoverObject_.IsNull() && !context_.IsNull()) {
    context_->Remove(hoverObject_, false);
    redrawAll();
  }
  hoverObject_.Nullify();
  hoverShape_.Nullify();
}

void Viewport::showIdleHover(const TopoDS_Shape& s) {
  if (context_.IsNull()) return;
  if (s.IsNull()) {
    if (!idleHover_.IsNull()) {
      context_->Remove(idleHover_, false);
      idleHover_.Nullify();
      idleHoverShape_.Nullify();
      QTimer::singleShot(0, this, [this] { redrawAll(); });
    }
    return;
  }
  if (!idleHoverShape_.IsNull() && s.IsSame(idleHoverShape_)) return;
  if (!idleHover_.IsNull()) context_->Remove(idleHover_, false);
  Handle(AIS_Shape) a = new AIS_Shape(s);
  const Quantity_Color c = rgb(110, 170, 235);
  if (s.ShapeType() == TopAbs_FACE) {
    faceStyle(a, c, 0.35);
    context_->Display(a, AIS_Shaded, -1, false);
  } else {
    lineStyle(a, c, 4.0, Aspect_TOL_SOLID);
    a->Attributes()->SetPointAspect(new Prs3d_PointAspect(Aspect_TOM_BALL, c, 4.0));
    context_->Display(a, AIS_WireFrame, -1, false);   // -1: not pickable itself
  }
  context_->SetZLayer(a, Graphic3d_ZLayerId_Topmost);
  idleHover_ = a;
  idleHoverShape_ = s;
  // Shown while the view is mid-frame: draw a full frame next.
  QTimer::singleShot(0, this, [this] { redrawAll(); });
}

void Viewport::setControlNet(const std::vector<gp_Pnt>& points, int rows, int cols, bool closedU, int selected) {
  if (context_.IsNull()) return;
  for (auto& o : controlNet_) context_->Remove(o, false);
  controlNet_.clear();
  if (!points.empty() && static_cast<int>(points.size()) == rows * cols) {
    BRep_Builder b;
    TopoDS_Compound lines;
    b.MakeCompound(lines);
    auto at = [&](int r, int c) { return points[static_cast<size_t>(r * cols + c)]; };
    auto seg = [&](const gp_Pnt& p, const gp_Pnt& q) {
      if (p.Distance(q) > 1e-9) b.Add(lines, BRepBuilderAPI_MakeEdge(p, q).Edge());
    };
    for (int r = 0; r < rows; ++r)
      for (int c = 0; c < cols; ++c) {
        if (c + 1 < cols) seg(at(r, c), at(r, c + 1));
        else if (closedU) seg(at(r, c), at(r, 0));
        if (r + 1 < rows) seg(at(r, c), at(r + 1, c));
      }
    Handle(AIS_Shape) net = new AIS_Shape(lines);
    lineStyle(net, rgb(110, 170, 235), 1.5, Aspect_TOL_DASH);
    context_->Display(net, AIS_WireFrame, -1, false);
    context_->SetZLayer(net, Graphic3d_ZLayerId_Topmost);
    controlNet_.push_back(net);
    for (size_t i = 0; i < points.size(); ++i) {
      Handle(AIS_Point) pt = new AIS_Point(new Geom_CartesianPoint(points[i]));
      const bool on = static_cast<int>(i) == selected;
      pt->Attributes()->SetPointAspect(
          new Prs3d_PointAspect(Aspect_TOM_BALL, on ? rgb(246, 116, 0) : rgb(40, 120, 230), on ? 6.0 : 4.0));
      context_->Display(pt, 0, -1, false);
      context_->SetZLayer(pt, Graphic3d_ZLayerId_Topmost);
      controlNet_.push_back(pt);
    }
  }
  QTimer::singleShot(0, this, [this] { redrawAll(); });
}

void Viewport::showFeatureHighlight(const TopoDS_Shape& s) {
  if (context_.IsNull()) return;
  if (!featureHover_.IsNull()) {
    context_->Remove(featureHover_, false);
    featureHover_.Nullify();
  }
  if (!s.IsNull()) {
    Handle(AIS_Shape) a = new AIS_Shape(s);
    faceStyle(a, rgb(110, 170, 235), 0.45);
    lineStyle(a, rgb(110, 170, 235), 2.0, Aspect_TOL_SOLID);
    a->Attributes()->SetFaceBoundaryDraw(true);
    a->Attributes()->SetFaceBoundaryAspect(new Prs3d_LineAspect(rgb(70, 140, 225), Aspect_TOL_SOLID, 2.0));
    context_->Display(a, AIS_Shaded, -1, false);   // -1: not pickable
    context_->SetZLayer(a, Graphic3d_ZLayerId_Topmost);
    featureHover_ = a;
  }
  QTimer::singleShot(0, this, [this] { redrawAll(); });
}

bool Viewport::selectEdgeLoop(const QPointF& pos) {
  if (context_.IsNull() || !glReady_ || planePicking_) return false;
  const bool picking = std::find(pickTypes_.begin(), pickTypes_.end(), TopAbs_EDGE) != pickTypes_.end();
  const bool idle = pickTypes_.empty() && std::find(selectFilter_.begin(), selectFilter_.end(), TopAbs_EDGE) != selectFilter_.end();
  if (!picking && !idle) return false;
  const Graphic3d_Vec2i px = toPixels(pos);
  context_->MoveTo(px.x(), px.y(), view_, false);
  const Handle(StdSelect_BRepOwner) eo = Handle(StdSelect_BRepOwner)::DownCast(frontEdgeOwner());
  if (eo.IsNull() || !eo->HasShape() || eo->Shape().ShapeType() != TopAbs_EDGE) return false;
  const TopoDS_Edge edge = TopoDS::Edge(eo->Shape());
  Handle(AIS_Shape) obj;
  std::string body;
  for (const auto& [name, shape] : shapes_)
    if (shape == eo->Selectable()) {
      obj = shape;
      body = name;
    }
  if (obj.IsNull()) return false;
  TopTools_IndexedDataMapOfShapeListOfShape edgeFaces;
  TopExp::MapShapesAndAncestors(obj->Shape(), TopAbs_EDGE, TopAbs_FACE, edgeFaces);
  if (!edgeFaces.Contains(edge)) return false;
  const TopTools_ListOfShape& adjacent = edgeFaces.FindFromKey(edge);
  auto isAdjacent = [&](const TopoDS_Shape& f) {
    for (const TopoDS_Shape& a : adjacent)
      if (a.IsSame(f)) return true;
    return false;
  };
  // The face: the one the cursor is on (a ray through its pixel), else one
  // picked near the cursor, else the adjacent face turned most to the viewer.
  TopoDS_Face face;
  if (const TopoDS_Face under = faceAt(pos); !under.IsNull() && isAdjacent(under)) face = under;
  const Handle(SelectMgr_ViewerSelector)& sel = context_->MainSelector();
  for (int i = 1; i <= sel->NbPicked() && face.IsNull(); ++i) {
    const Handle(StdSelect_BRepOwner) o = Handle(StdSelect_BRepOwner)::DownCast(sel->Picked(i));
    if (!o.IsNull() && o->HasShape() && o->Shape().ShapeType() == TopAbs_FACE && isAdjacent(o->Shape()))
      face = TopoDS::Face(o->Shape());
  }
  if (face.IsNull()) {
    BRepAdaptor_Curve c(edge);
    const gp_Pnt mid = c.Value((c.FirstParameter() + c.LastParameter()) / 2);
    const gp_Dir toEye = view_->Camera()->Direction().Reversed();
    double best = -2;
    for (const TopoDS_Shape& f : adjacent) {
      const TopoDS_Face ff = TopoDS::Face(f);
      ShapeAnalysis_Surface sa(BRep_Tool::Surface(ff));
      const gp_Pnt2d uv = sa.ValueOfUV(mid, 1e-7);
      gp_Pnt p;
      gp_Vec n;
      BRepGProp_Face(ff).Normal(uv.X(), uv.Y(), p, n);
      if (n.Magnitude() < 1e-12) continue;
      const double d = gp_Dir(n).Dot(toEye);
      if (d > best) {
        best = d;
        face = ff;
      }
    }
  }
  if (face.IsNull()) return false;
  // The wire of that face through the edge.
  std::vector<TopoDS_Shape> loop;
  for (TopExp_Explorer w(face, TopAbs_WIRE); w.More() && loop.empty(); w.Next()) {
    TopTools_IndexedMapOfShape edges;
    TopExp::MapShapes(w.Current(), TopAbs_EDGE, edges);
    if (!edges.Contains(edge)) continue;
    for (int i = 1; i <= edges.Extent(); ++i)
      if (!BRep_Tool::Degenerated(TopoDS::Edge(edges(i)))) loop.push_back(edges(i));
  }
  if (loop.empty()) return false;
  if (picking) {
    // A command picking edges: each one of the loop is added.
    boxPicking_ = true;
    for (const TopoDS_Shape& e : loop) emit subShapeClicked(QString::fromStdString(body), e);
    boxPicking_ = false;
  } else {
    const Handle(SelectMgr_Selection)& edgeSel = obj->Selection(AIS_Shape::SelectionMode(TopAbs_EDGE));
    if (edgeSel.IsNull()) return false;
    std::vector<Handle(SelectMgr_EntityOwner)> owners;
    for (const Handle(SelectMgr_SensitiveEntity)& ent : edgeSel->Entities()) {
      const Handle(StdSelect_BRepOwner) o = Handle(StdSelect_BRepOwner)::DownCast(ent->BaseSensitive()->OwnerId());
      if (o.IsNull() || !o->HasShape()) continue;
      for (const TopoDS_Shape& e : loop)
        if (o->Shape().IsSame(e) && std::find(owners.begin(), owners.end(), o) == owners.end()) owners.push_back(o);
    }
    for (const auto& o : owners)
      if (!context_->IsSelected(o)) context_->AddOrRemoveSelected(o, false);
    refreshSelectionOverlay();
    emit selectionChanged();
  }
  updateView();
  return true;
}

void Viewport::showSelectOther(const QPointF& pos) {
  if (context_.IsNull() || !glReady_) return;
  const Graphic3d_Vec2i px = toPixels(pos);
  context_->MoveTo(px.x(), px.y(), view_, false);
  const Handle(SelectMgr_ViewerSelector)& sel = context_->MainSelector();
  struct Entry {
    Handle(SelectMgr_EntityOwner) owner;
    QString text;
    TopoDS_Shape shape;
  };
  std::vector<Entry> entries;
  for (int i = 1; i <= sel->NbPicked(); ++i) {
    const Handle(SelectMgr_EntityOwner) owner = sel->Picked(i);
    if (owner.IsNull() || std::any_of(entries.begin(), entries.end(), [&](const Entry& e) { return e.owner == owner; }))
      continue;
    QString text;
    TopoDS_Shape shape;
    for (const auto& p : profileObjects_)
      if (p.shape == owner->Selectable()) text = tr("Profile (%1)").arg(QString::fromStdString(p.sketch));
    for (const auto& [name, obj] : shapes_) {
      if (obj != owner->Selectable()) continue;
      QString body = QString::fromStdString(name);
      for (const auto& b : bodies_)
        if (b.name == name && !b.display.empty()) body = QString::fromStdString(b.display);
      const Handle(StdSelect_BRepOwner) brep = Handle(StdSelect_BRepOwner)::DownCast(owner);
      const TopAbs_ShapeEnum t = (!brep.IsNull() && brep->HasShape()) ? brep->Shape().ShapeType() : TopAbs_SOLID;
      if (!brep.IsNull() && brep->HasShape()) shape = brep->Shape();
      const QString kind = t == TopAbs_FACE ? tr("Face") : t == TopAbs_EDGE ? tr("Edge") : t == TopAbs_VERTEX ? tr("Vertex") : tr("Body");
      text = kind == tr("Body") ? body : QStringLiteral("%1 (%2)").arg(kind, body);
    }
    if (text.isEmpty()) continue;   // origin planes, arrows and the like
    entries.push_back({owner, text, shape});
  }
  if (entries.size() < 2) return;   // nothing hidden under the first: a plain click
  holdTimer_->stop();
  leftDown_ = false;   // the release ends the hold, not a click
  boxDrag_ = false;
  auto* menu = new QMenu(this);
  menu->setObjectName(QStringLiteral("selectOther"));
  menu->setAttribute(Qt::WA_DeleteOnClose);
  menu->addSection(tr("Select Other"));
  int n = 0;
  for (const Entry& e : entries) {
    QAction* a = menu->addAction(e.text);
    a->setObjectName(QStringLiteral("selectOther.%1").arg(++n));
    connect(a, &QAction::hovered, this, [this, shape = e.shape] { showIdleHover(shape); });
    connect(a, &QAction::triggered, this, [this, owner = e.owner] {
      showIdleHover({});
      // As a click on that item: a command takes it as a pick.
      AIS_NArray1OfEntityOwner owners(1, 1);
      owners.SetValue(1, owner);
      context_->Select(owners, AIS_SelectionScheme_Replace);
      OnSelectionChanged(context_, view_);
      updateView();
    });
  }
  connect(menu, &QMenu::aboutToHide, this, [this] { showIdleHover({}); });
  menu->popup(mapToGlobal(pos.toPoint() + QPoint(8, 8)));
}

void Viewport::refreshSelectionOverlay() {
  if (context_.IsNull()) return;
  for (auto& o : selectionOverlay_) context_->Remove(o, false);
  selectionOverlay_.clear();
  const Quantity_Color c = rgb(30, 120, 220);
  for (const auto& [body, s] : selectedSubShapes()) {
    if (s.ShapeType() == TopAbs_FACE) continue;   // faces show the view's own fill
    Handle(AIS_Shape) a = new AIS_Shape(s);
    lineStyle(a, c, 4.0, Aspect_TOL_SOLID);
    a->Attributes()->SetPointAspect(new Prs3d_PointAspect(Aspect_TOM_BALL, c, 4.0));
    context_->Display(a, AIS_WireFrame, -1, false);
    context_->SetZLayer(a, Graphic3d_ZLayerId_Topmost);
    selectionOverlay_.push_back(a);
  }
}

void Viewport::updateHoverHighlight(const QPointF& pos) {
  if (context_.IsNull() || view_.IsNull() || !glReady_) return;
  const Graphic3d_Vec2i px = toPixels(pos);
  context_->MoveTo(px.x(), px.y(), view_, false);
  TopoDS_Shape s;
  if (context_->HasDetected()) {
    const Handle(StdSelect_BRepOwner) owner = Handle(StdSelect_BRepOwner)::DownCast(context_->DetectedOwner());
    if (!owner.IsNull() && owner->HasShape()) {
      const TopAbs_ShapeEnum t = owner->Shape().ShapeType();
      if (std::find(pickTypes_.begin(), pickTypes_.end(), t) != pickTypes_.end()) s = owner->Shape();
    }
  }
  if (s.IsNull()) {
    if (!hoverObject_.IsNull()) clearHoverHighlight();
    return;
  }
  if (!hoverShape_.IsNull() && s.IsSame(hoverShape_)) return;
  if (!hoverObject_.IsNull()) context_->Remove(hoverObject_, false);
  hoverShape_ = s;
  Handle(AIS_Shape) a = new AIS_Shape(s);
  const Quantity_Color c = rgb(255, 196, 64);   // warm, distinct from the blue of picked items
  if (s.ShapeType() == TopAbs_FACE) {
    faceStyle(a, rgb(90, 150, 230), 0.45);
    context_->Display(a, AIS_Shaded, -1, false);
  } else {
    lineStyle(a, c, 5.0, Aspect_TOL_SOLID);
    a->Attributes()->SetPointAspect(new Prs3d_PointAspect(Aspect_TOM_BALL, c, 4.0));
    context_->Display(a, AIS_WireFrame, -1, false);
  }
  context_->SetZLayer(a, Graphic3d_ZLayerId_Topmost);
  hoverObject_ = a;
  redrawAll();
}

void Viewport::setSubShapePicking(const std::vector<TopAbs_ShapeEnum>& types) {
  if (pickTypes_ == types) return;
  pickTypes_ = types;
  if (types.empty()) clearHoverHighlight();
  if (types.empty()) setPickedShapes({});
  applyPickModes();
}

void Viewport::setPickedShapes(const std::vector<TopoDS_Shape>& shapes) {
  if (context_.IsNull()) return;
  for (auto& e : pickedObjects_) context_->Remove(e, false);
  pickedObjects_.clear();
  for (const auto& s : shapes) {
    if (s.IsNull()) continue;
    Handle(AIS_Shape) a = new AIS_Shape(s);
    const Quantity_Color blue = rgb(0, 150, 255);
    if (s.ShapeType() == TopAbs_FACE) {
      faceStyle(a, blue, 0.35);
      context_->Display(a, AIS_Shaded, -1, false);
      context_->SetZLayer(a, Graphic3d_ZLayerId_Top);
    } else {
      // Picked edges: thick, bright and drawn over everything, so it is
      // obvious which ones the command will use.
      lineStyle(a, blue, 6.0, Aspect_TOL_SOLID);
      a->Attributes()->SetPointAspect(new Prs3d_PointAspect(Aspect_TOM_BALL, blue, 4.0));
      context_->Display(a, AIS_WireFrame, -1, false);
      context_->SetZLayer(a, Graphic3d_ZLayerId_Topmost);
    }
    pickedObjects_.push_back(a);
  }
  redrawAll();
}

void Viewport::setSection(bool on, const gp_Pln& plane) {
  sectionOn_ = on;
  if (on) {
    if (clip_.IsNull()) {
      clip_ = new Graphic3d_ClipPlane();
      clip_->SetCapping(true);
      clip_->SetCappingHatch(Aspect_HS_DIAGONAL_45);
      clip_->SetCappingHatchOn();
      clip_->SetUseObjectMaterial(false);
      Graphic3d_MaterialAspect m(Graphic3d_NameOfMaterial_UserDefined);
      m.SetDiffuseColor(rgb(214, 96, 70));
      m.SetAmbientColor(rgb(214, 96, 70));
      clip_->SetCappingMaterial(m);
    }
    // Graphic3d keeps the side the equation's normal points to, so give it
    // the reversed normal: what lies in the direction of `plane`'s normal
    // (the way the section arrow points) is cut away.
    clip_->SetEquation(gp_Pln(plane.Location(), plane.Axis().Direction().Reversed()));
    clip_->SetOn(true);
  }
  if (glReady_) rebuild();
}

void Viewport::setMeasureLine(bool on, const gp_Pnt& from, const gp_Pnt& to, const QString& label) {
  if (context_.IsNull()) return;
  for (auto& o : measureObjects_) context_->Remove(o, false);
  measureObjects_.clear();
  if (on && from.Distance(to) > 1e-9) {
    Handle(AIS_Shape) l = new AIS_Shape(BRepBuilderAPI_MakeEdge(from, to).Shape());
    lineStyle(l, rgb(255, 200, 40), 2.5, Aspect_TOL_DASH);
    context_->Display(l, AIS_WireFrame, -1, false);
    context_->SetZLayer(l, Graphic3d_ZLayerId_Topmost);
    measureObjects_.push_back(l);
    Handle(AIS_TextLabel) t = new AIS_TextLabel();
    t->SetText(TCollection_ExtendedString(label.toUtf8().constData(), true));
    t->SetPosition(gp_Pnt((from.XYZ() + to.XYZ()) / 2));
    t->SetHeight(15);
    t->SetColor(rgb(255, 214, 90));
    context_->Display(t, 0, -1, false);
    context_->SetZLayer(t, Graphic3d_ZLayerId_Topmost);
    measureObjects_.push_back(t);
  }
  redrawAll();
}

void Viewport::setMarker(bool on, const gp_Pnt& at, const QString& label) {
  if (context_.IsNull()) return;
  for (auto& o : markerObjects_) context_->Remove(o, false);
  markerObjects_.clear();
  if (on) {
    Handle(AIS_Point) p = new AIS_Point(new Geom_CartesianPoint(at));
    p->Attributes()->SetPointAspect(new Prs3d_PointAspect(Aspect_TOM_RING3, rgb(255, 200, 40), 3.0));
    context_->Display(p, 0, -1, false);
    context_->SetZLayer(p, Graphic3d_ZLayerId_Topmost);
    markerObjects_.push_back(p);
    Handle(AIS_TextLabel) t = new AIS_TextLabel();
    t->SetText(TCollection_ExtendedString(label.toUtf8().constData(), true));
    t->SetPosition(at);
    t->SetHeight(14);
    t->SetColor(rgb(255, 214, 90));
    context_->Display(t, 0, -1, false);
    context_->SetZLayer(t, Graphic3d_ZLayerId_Topmost);
    markerObjects_.push_back(t);
  }
  redrawAll();
}

TopoDS_Shape Viewport::bodyShape(const QString& name) const {
  for (const auto& b : bodies_)
    if (b.name == name.toStdString()) return b.shape;
  return {};
}

void Viewport::applyPickModes() {
  if (context_.IsNull()) return;
  const int faceMode = AIS_Shape::SelectionMode(TopAbs_FACE);
  for (const auto& [name, shape] : shapes_) {
    if (!context_->IsDisplayed(shape)) continue;
    context_->Deactivate(shape);
    if (planePicking_) context_->Activate(shape, faceMode);
    else if (!pickTypes_.empty())
      for (TopAbs_ShapeEnum t : pickTypes_) context_->Activate(shape, AIS_Shape::SelectionMode(t));
    else if (!selectFilter_.empty())
      for (TopAbs_ShapeEnum t : selectFilter_) context_->Activate(shape, AIS_Shape::SelectionMode(t));
    else context_->Activate(shape, 0);
  }
  for (auto& s : sketchCurves_) context_->Deactivate(s);
  for (auto& p : profileObjects_) {
    context_->Deactivate(p.shape);
    if (profilePicking_) context_->Activate(p.shape, 0);
  }
}

bool Viewport::handlePickSelection() {
  if (context_.IsNull()) return false;
  context_->InitSelected();
  if (!context_->MoreSelected()) return false;
  const Handle(AIS_InteractiveObject) obj = context_->SelectedInteractive();
  const Handle(SelectMgr_EntityOwner) owner = context_->SelectedOwner();

  for (const auto& p : profileObjects_)
    if (p.shape == obj) {
      context_->ClearSelected(false);
      emit profileClicked(QString::fromStdString(p.sketch), p.index);
      return true;
    }
  // A construction axis or point, for a command that takes one.
  if (constructionPicking_)
    for (const auto& [o, spec] : constructionPicks_)
      if (o == obj) {
        context_->ClearSelected(false);
        // A point on the axis, under the cursor, wins over the axis.
        std::string picked = spec;
        if (spec.rfind("axis:", 0) == 0)
          for (const auto& [name, p] : constructionPoints_) {
            const QPointF w = toWidget(p);
            if (std::hypot(w.x() - pressPos_.x(), w.y() - pressPos_.y()) < 8) picked = "point:" + name;
          }
        emit constructionPicked(QString::fromStdString(picked));
        return true;
      }
  if (!pickTypes_.empty() && !planePicking_) {
    const Handle(StdSelect_BRepOwner) brep = Handle(StdSelect_BRepOwner)::DownCast(owner);
    if (!brep.IsNull() && brep->HasShape()) {
      for (const auto& [name, shape] : shapes_)
        if (shape == obj) {
          const TopoDS_Shape picked = brep->Shape();
          context_->ClearSelected(false);
          emit subShapeClicked(QString::fromStdString(name), picked);
          return true;
        }
    }
  }
  if (!planePicking_) return false;
  for (const auto& [o, name] : constructionObjects_)
    if (o == obj && !name.empty()) {
      context_->ClearSelected(false);
      emit planePicked(QString::fromStdString(name), QString::fromStdString(name));
      return true;
    }
  for (const auto& [shape, spec] : planeObjects_)
    if (shape == obj && !spec.empty()) {
      context_->ClearSelected(false);
      emit planePicked(QString::fromStdString(spec), tr("%1 plane").arg(QString::fromStdString(spec)));
      return true;
    }
  // A flat face of a body.
  const Handle(StdSelect_BRepOwner) brep = Handle(StdSelect_BRepOwner)::DownCast(owner);
  if (!brep.IsNull() && brep->Shape().ShapeType() == TopAbs_FACE) {
    const TopoDS_Face face = TopoDS::Face(brep->Shape());
    BRepAdaptor_Surface surf(face, true);
    context_->ClearSelected(false);
    if (surf.GetType() != GeomAbs_Plane) {
      // Extrude To Object: up to the curved face (its surface extended past
      // its edges), as in the familiar tool.
      if (bodyPlanePicks_)
        for (const auto& b : bodies_)
          for (TopExp_Explorer x(b.shape, TopAbs_FACE); x.More(); x.Next())
            if (x.Current().IsSame(face)) {
              emit planePicked(QStringLiteral("face:") + QString::fromStdString(b.name) + QLatin1Char('|') +
                                   QString::fromStdString(tsr::kernel::faceReference(b.shape, x.Current())),
                               tr("face of %1").arg(QString::fromStdString(b.display)));
              return true;
            }
      emit statusMessage(tr("That face is not flat; pick a flat face or an origin plane."));
      return true;
    }
    if (facePlaneRefs_)
      for (const auto& b : bodies_)
        for (TopExp_Explorer x(b.shape, TopAbs_FACE); x.More(); x.Next())
          if (x.Current().IsSame(face)) {
            emit planePicked(QStringLiteral("face:") + QString::fromStdString(b.name) + QLatin1Char('|') +
                                 QString::fromStdString(tsr::kernel::faceReference(b.shape, x.Current())),
                             tr("face of %1").arg(QString::fromStdString(b.display)));
            return true;
          }
    emit planePicked(faceSketchSpec(face), tr("face"));
    return true;
  }
  return false;
}

// The sketch plane of a flat face: outward normal, origin where the world
// origin projects onto it. Empty for a curved face.
QString Viewport::faceSketchSpec(const TopoDS_Face& face) {
  BRepAdaptor_Surface surf(face, true);
  if (surf.GetType() != GeomAbs_Plane) return {};
  gp_Ax3 frame = surf.Plane().Position();
  if (face.Orientation() == TopAbs_REVERSED) frame = gp_Ax3(frame.Location(), frame.Direction().Reversed(), frame.XDirection());
  const gp_Pnt o(0, 0, 0);
  const gp_Vec d(frame.Location(), o);
  frame.SetLocation(o.Translated(-gp_Vec(frame.Direction()) * d.Dot(gp_Vec(frame.Direction()))));
  return QString::fromStdString(sketch::customPlaneSpec(frame));
}

// The nearest face of a shown body under a widget position (a ray cast, so it
// works whatever the selection mode).
TopoDS_Face Viewport::faceAt(const QPointF& pos) const {
  if (view_.IsNull()) return {};
  const Graphic3d_Vec2i px = toPixels(pos);
  Standard_Real x, y, z, vx, vy, vz;
  view_->ConvertWithProj(px.x(), px.y(), x, y, z, vx, vy, vz);
  const gp_Lin ray(gp_Pnt(x, y, z), gp_Dir(vx, vy, vz));
  TopoDS_Face best;
  double bestW = std::numeric_limits<double>::max();
  for (const auto& b : bodies_) {
    if (auto h = hidden_.find(b.name); h != hidden_.end() && h->second) continue;
    IntCurvesFace_ShapeIntersector hit;
    hit.Load(b.shape, 1e-6);
    hit.Perform(ray, -1e9, 1e9);
    if (!hit.IsDone()) continue;
    for (int i = 1; i <= hit.NbPnt(); ++i)
      if (hit.WParameter(i) < bestW) {
        bestW = hit.WParameter(i);
        best = hit.Face(i);
      }
  }
  return best;
}

std::optional<gp_Pnt> Viewport::pointAt(const QPointF& pos) const {
  if (view_.IsNull()) return std::nullopt;
  const Graphic3d_Vec2i px = toPixels(pos);
  Standard_Real x, y, z, vx, vy, vz;
  view_->ConvertWithProj(px.x(), px.y(), x, y, z, vx, vy, vz);
  const gp_Lin ray(gp_Pnt(x, y, z), gp_Dir(vx, vy, vz));
  std::optional<gp_Pnt> best;
  double bestW = std::numeric_limits<double>::max();
  for (const auto& b : bodies_) {
    if (auto h = hidden_.find(b.name); h != hidden_.end() && h->second) continue;
    IntCurvesFace_ShapeIntersector hit;
    hit.Load(b.shape, 1e-6);
    hit.Perform(ray, -1e9, 1e9);
    if (!hit.IsDone()) continue;
    for (int i = 1; i <= hit.NbPnt(); ++i)
      if (hit.WParameter(i) < bestW) {
        bestW = hit.WParameter(i);
        best = hit.Pnt(i);
      }
  }
  return best;
}

QString Viewport::sketchPlaneAt(const QPointF& pos) const {
  const TopoDS_Face f = faceAt(pos);
  return f.IsNull() ? QString() : faceSketchSpec(f);
}

} // namespace tsr::app
