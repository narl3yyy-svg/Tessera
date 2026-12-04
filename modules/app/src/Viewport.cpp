#include "Viewport.h"
#include <gp_Lin.hxx>
#include <IntCurvesFace_ShapeIntersector.hxx>
#include <BRepTools.hxx>
#include <TopExp_Explorer.hxx>
#include <gp_Pnt2d.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <Poly_Triangulation.hxx>
#include <cstring>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <Image_PixMap.hxx>
#include <Graphic3d_Texture2D.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <AIS_TexturedShape.hxx>
#include "Theme.h"

#include <AIS_AnimationCamera.hxx>
#include <AIS_ColoredShape.hxx>
#include "tsr/kernel/Kernel.h"
#include <AIS_ViewCube.hxx>
#include <V3d_AmbientLight.hxx>
#include <V3d_DirectionalLight.hxx>
#include <Aspect_DisplayConnection.hxx>
#include <Aspect_Grid.hxx>
#include <Aspect_NeutralWindow.hxx>
#include <Graphic3d_Camera.hxx>
#include <Graphic3d_TransformPers.hxx>
#include <OpenGl_Context.hxx>
#include <OpenGl_FrameBuffer.hxx>
#include <OpenGl_GraphicDriver.hxx>
#include <Prs3d_LineAspect.hxx>
#include <gp_Ax3.hxx>
#include <HLRAlgo_Projector.hxx>
#include <HLRBRep_PolyHLRToShape.hxx>
#include <HLRBRep_PolyAlgo.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <chrono>
#include <cstdio>
#include <TopLoc_Location.hxx>
#include <Bnd_Box.hxx>
#include <BRepBndLib.hxx>
#include <Prs3d_IsoAspect.hxx>
#include <V3d_Viewer.hxx>
#include <Graphic3d_ZLayerSettings.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS.hxx>
#include <TopExp.hxx>
#include <BRep_Tool.hxx>
#include <BRep_Builder.hxx>
#include <Prs3d_PointAspect.hxx>
#include <Prs3d_ShadingAspect.hxx>
#include <Standard_Failure.hxx>
#include <SelectMgr_ViewerSelector.hxx>
#include <StdSelect_BRepOwner.hxx>

#include <QGuiApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QOpenGLContext>
#include <QPainter>
#include <QSurfaceFormat>
#include <QLabel>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QTimer>
#include <QToolTip>
#include <QWheelEvent>

#include <cmath>

namespace tsr::app {

unsigned long glxWindowForCurrentContext();  // GlxSurface.cpp

namespace {

// QOpenGLWidget renders into its own FBO; OCCT must draw into that one
// (wrapped below) and must not treat it as sRGB.
class QtFrameBuffer : public OpenGl_FrameBuffer {
  DEFINE_STANDARD_RTTI_INLINE(QtFrameBuffer, OpenGl_FrameBuffer)
public:
  void BindBuffer(const Handle(OpenGl_Context)& ctx) override {
    OpenGl_FrameBuffer::BindBuffer(ctx);
    ctx->SetFrameBufferSRGB(true, false);
  }
  void BindDrawBuffer(const Handle(OpenGl_Context)& ctx) override {
    OpenGl_FrameBuffer::BindDrawBuffer(ctx);
    ctx->SetFrameBufferSRGB(true, false);
  }
};

// OCCT's mouse/modifier constants are separate unnamed enums; combine as ints.
constexpr unsigned keys(unsigned mouse, unsigned flags = 0) { return mouse | flags; }

Quantity_Color rgb(int r, int g, int b) { return Quantity_Color(r / 255.0, g / 255.0, b / 255.0, Quantity_TOC_sRGB); }
Quantity_Color qc(const QColor& c) { return rgb(c.red(), c.green(), c.blue()); }

Aspect_VKeyMouse toVKeys(Qt::MouseButtons b) {
  Aspect_VKeyMouse k = Aspect_VKeyMouse_NONE;
  if (b & Qt::LeftButton) k |= Aspect_VKeyMouse_LeftButton;
  if (b & Qt::MiddleButton) k |= Aspect_VKeyMouse_MiddleButton;
  // Right button is reserved for the context menu.
  return k;
}

Aspect_VKeyFlags toVKeys(Qt::KeyboardModifiers m) {
  Aspect_VKeyFlags f = Aspect_VKeyFlags_NONE;
  if (m & Qt::ShiftModifier) f |= Aspect_VKeyFlags_SHIFT;
  if (m & Qt::ControlModifier) f |= Aspect_VKeyFlags_CTRL;
  if (m & Qt::AltModifier) f |= Aspect_VKeyFlags_ALT;
  if (m & Qt::MetaModifier) f |= Aspect_VKeyFlags_META;
  return f;
}

} // namespace

// Light grey satin, similar in spirit to the neutral body colour CAD tools use
// so that faces read clearly under the key/fill lights.
Graphic3d_MaterialAspect Viewport::bodyMaterial() {
  Graphic3d_MaterialAspect m(Graphic3d_NameOfMaterial_UserDefined);
  const Quantity_Color base = rgb(188, 194, 202);
  m.SetDiffuseColor(base);
  m.SetAmbientColor(Quantity_Color(base.Rgb() * 0.45f));
  m.SetSpecularColor(Quantity_Color(0.22, 0.22, 0.22, Quantity_TOC_RGB));
  m.SetEmissiveColor(Quantity_Color(Quantity_NOC_BLACK));
  m.SetShininess(0.35f);
  return m;
}

// An appearance "#rrggbb[;finish]": the colour, with the finish's sheen
// (matte, glossy, metal; satin when none is given). False if it is no colour.
bool Viewport::appearanceMaterial(const std::string& spec, Graphic3d_MaterialAspect& m) {
  const QString s = QString::fromStdString(spec);
  const QString hex = s.section(QLatin1Char(';'), 0, 0), finish = s.section(QLatin1Char(';'), 1, 1).trimmed().toLower();
  const QColor q(hex);
  if (!q.isValid()) return false;
  m = bodyMaterial();
  const Quantity_Color base(q.redF(), q.greenF(), q.blueF(), Quantity_TOC_sRGB);
  m.SetDiffuseColor(base);
  m.SetAmbientColor(Quantity_Color(base.Rgb() * 0.45f));
  if (finish == QLatin1String("matte")) {
    m.SetSpecularColor(Quantity_Color(0.04, 0.04, 0.04, Quantity_TOC_RGB));
    m.SetShininess(0.08f);
  } else if (finish == QLatin1String("glossy")) {
    m.SetSpecularColor(Quantity_Color(0.75, 0.75, 0.75, Quantity_TOC_RGB));
    m.SetShininess(0.9f);
  } else if (finish == QLatin1String("metal")) {
    // Metals reflect in their own colour, with little of it diffuse.
    m.SetDiffuseColor(Quantity_Color(base.Rgb() * 0.55f));
    m.SetSpecularColor(Quantity_Color(base.Rgb() * 0.95f + NCollection_Vec3<float>(0.05f, 0.05f, 0.05f)));
    m.SetShininess(0.75f);
  }
  return true;
}

Viewport::Viewport(QWidget* parent) : QOpenGLWidget(parent) {
  setObjectName(QStringLiteral("viewport"));
  setMouseTracking(true);
  setFocusPolicy(Qt::StrongFocus);
  setUpdateBehavior(QOpenGLWidget::NoPartialUpdate);
  setMinimumSize(200, 150);

  QSurfaceFormat fmt;
  fmt.setDepthBufferSize(24);
  fmt.setStencilBufferSize(8);
  fmt.setSamples(4);
  // A compatibility context, as OCCT's own Qt sample uses on Linux: a core
  // profile draws every line one pixel wide (Mesa and others), so picked and
  // hovered edges would not stand out.
  fmt.setProfile(QSurfaceFormat::CompatibilityProfile);
  setFormat(fmt);

  // TKOpenGl on Kubuntu is built for GLX, so it needs the X11 (xcb) platform;
  // main() selects XWayland on a Wayland desktop.
  const QString platform = QGuiApplication::platformName();
  if (platform != QLatin1String("xcb")) {
    reason_ = tr("3D view unavailable on the '%1' platform (needs xcb/X11).").arg(platform);
    return;
  }

  try {
    Handle(Aspect_DisplayConnection) display = new Aspect_DisplayConnection();
    Handle(OpenGl_GraphicDriver) driver = new OpenGl_GraphicDriver(display, false);
    driver->ChangeOptions().buffersNoSwap = true;      // Qt swaps
    driver->ChangeOptions().contextCompatible = true;  // matches the context above
    driver->ChangeOptions().buffersOpaqueAlpha = true;
    driver->ChangeOptions().useSystemBuffer = false;   // always render to an FBO

    viewer_ = new V3d_Viewer(driver);
    // Key light from upper left, softer fill from the right, both fixed to the
    // camera so the model is always lit from the viewer's side.
    Handle(V3d_DirectionalLight) key = new V3d_DirectionalLight(gp_Dir(0.45, -0.55, -1.0), Quantity_NOC_WHITE, true);
    key->SetIntensity(0.9);
    Handle(V3d_DirectionalLight) fill = new V3d_DirectionalLight(gp_Dir(-0.7, 0.25, -0.6), Quantity_NOC_WHITE, true);
    fill->SetIntensity(0.45);
    Handle(V3d_AmbientLight) ambient = new V3d_AmbientLight(Quantity_NOC_WHITE);
    ambient->SetIntensity(0.38);
    viewer_->AddLight(key);
    viewer_->AddLight(fill);
    viewer_->AddLight(ambient);
    keyLight_ = key;
    fillLight_ = fill;
    ambientLight_ = ambient;
    viewer_->SetLightOn();
    viewer_->SetRectangularGridValues(0, 0, 1.0, 1.0, 0);     // 10 mm cells
    viewer_->SetRectangularGridGraphicValues(25.0, 25.0, 0);  // 500 mm across
    viewer_->ActivateGrid(Aspect_GT_Rectangular, Aspect_GDM_Lines);


    context_ = new AIS_InteractiveContext(viewer_);
    // Edges and points are picked within a few pixels, as in the familiar tool
    // (OCCT's default of 2 makes thin edges hard to hit).
    context_->SetPixelTolerance(6);
    context_->SetAutomaticHilight(true);
    {
      // Hover: light blue; selected: strong blue.
      Handle(Prs3d_Drawer) hover = context_->HighlightStyle(Prs3d_TypeOfHighlight_Dynamic);
      hover->SetColor(rgb(110, 170, 235));
      hover->SetTransparency(0.2f);
      Handle(Prs3d_Drawer) sel = context_->HighlightStyle(Prs3d_TypeOfHighlight_Selected);
      sel->SetColor(rgb(30, 120, 220));
      sel->SetTransparency(0.0f);
      // Faces, edges and vertices under the cursor or picked: edges drawn
      // thick, as in the familiar tool, so the one about to be picked is
      // easy to see.
      auto subStyle = [](const Handle(Prs3d_Drawer)& d, const Quantity_Color& c, double width) {
        d->SetColor(c);
        d->SetTransparency(0.0f);
        for (auto set : {&Prs3d_Drawer::SetWireAspect, &Prs3d_Drawer::SetLineAspect, &Prs3d_Drawer::SetFreeBoundaryAspect,
                         &Prs3d_Drawer::SetUnFreeBoundaryAspect, &Prs3d_Drawer::SetSeenLineAspect})
          (d.get()->*set)(new Prs3d_LineAspect(c, Aspect_TOL_SOLID, width));
        d->SetPointAspect(new Prs3d_PointAspect(Aspect_TOM_BALL, c, 3.0));
      };
      subStyle(context_->HighlightStyle(Prs3d_TypeOfHighlight_LocalDynamic), rgb(110, 170, 235), 4.0);
      subStyle(context_->HighlightStyle(Prs3d_TypeOfHighlight_LocalSelected), rgb(30, 120, 220), 4.0);
    }

    view_ = viewer_->CreateView();
    view_->SetImmediateUpdate(false);
    view_->SetLightOn();
    view_->SetShadingModel(Graphic3d_TypeOfShadingModel_Phong);
    view_->ChangeRenderingParams().NbMsaaSamples = 4;
    view_->ChangeRenderingParams().IsAntialiasingEnabled = true;

    view_->TriedronDisplay(Aspect_TOTP_LEFT_LOWER, Quantity_NOC_GRAY40, 0.08, V3d_ZBUFFER);
    view_->SetProj(oriented(V3d_TypeOfOrientation_Zup_AxoRight));

    cube_ = new AIS_ViewCube();
    cube_->SetYup(yUp_);
    cube_->SetSize(55);

    cube_->SetFontHeight(12);
    cube_->SetDrawAxes(false);
    cube_->SetViewAnimation(ViewAnimation());
    cube_->SetFixedAnimationLoop(false);
    cube_->SetAutoStartAnimation(true);
    cube_->SetDuration(0.35);
    // A click turns to that side with Z up again, as the familiar cube does
    // (otherwise a corner reached from TOP would come out rolled).
    cube_->SetResetCamera(true);
    cube_->SetTransformPersistence(
        new Graphic3d_TransformPers(Graphic3d_TMF_TriedronPers, Aspect_TOTP_RIGHT_UPPER, Graphic3d_Vec2i(85, 85)));
  } catch (const Standard_Failure& f) {
    reason_ = tr("3D view unavailable: %1").arg(QString::fromUtf8(f.GetMessageString()));
    viewer_.Nullify();
    view_.Nullify();
    context_.Nullify();
    return;
  }

  // Resting the pointer on a body shows its name, as in the familiar tool.
  hoverTimer_ = new QTimer(this);
  hoverTimer_->setSingleShot(true);
  hoverTimer_->setInterval(600);
  connect(hoverTimer_, &QTimer::timeout, this, [this] {
    if (interactor_ || !pickTypes_.empty() || planePicking_ || leftDown_ || !underMouse()) return;
    const QString name = bodyNameAt(hoverPos_);
    if (name.isEmpty()) QToolTip::hideText();
    else QToolTip::showText(mapToGlobal(hoverPos_.toPoint() + QPoint(14, 18)), name, this);
  });
  // Click and hold still: the Select Other list.
  holdTimer_ = new QTimer(this);
  holdTimer_->setSingleShot(true);
  holdTimer_->setInterval(550);
  connect(holdTimer_, &QTimer::timeout, this, [this] {
    if (leftDown_ && !boxDrag_ && ownsLeftButton()) showSelectOther(pressPos_);
  });
  pickHint_ = new QLabel(tr("Select a plane or planar face"), this);
  pickHint_->setObjectName(QStringLiteral("pickHint"));
  pickHint_->setStyleSheet(QStringLiteral("QLabel { background: rgba(40,44,52,225); color: #e8eaee; border: 1px solid #5b6472;"
                                          " padding: 2px 6px; }"));
  pickHint_->setAttribute(Qt::WA_TransparentForMouseEvents);
  pickHint_->hide();

  applyTheme();
  connect(&Theme::instance(), &Theme::changed, this, [this] {
    applyTheme();
    if (glReady_) rebuild();
  });

  // Mouse bindings (gesture = what a drag does, scheme = what a click selects).
  bindNavigation();
  AIS_MouseSelectionSchemeMap& s = ChangeMouseSelectionSchemes();
  s.Clear();
  s.Bind(Aspect_VKeyMouse_LeftButton, AIS_SelectionScheme_Replace);
  s.Bind(keys(Aspect_VKeyMouse_LeftButton, Aspect_VKeyFlags_SHIFT), AIS_SelectionScheme_XOR);
  s.Bind(keys(Aspect_VKeyMouse_LeftButton, Aspect_VKeyFlags_CTRL), AIS_SelectionScheme_XOR);
  SetStickToRayOnZoom(true);
}

Viewport::~Viewport() {
  // Release GL resources while Qt's context is current. The view itself is
  // not Remove()d: that re-binds OCCT's window after Qt has torn it down.
  if (glReady_) {
    makeCurrent();
    context_->RemoveAll(false);
    doneCurrent();
  }
}

void Viewport::bindNavigation() {
  AIS_MouseGestureMap& g = ChangeMouseGestureMap();
  g.Clear();
  switch (navPreset_) {
    case NavPreset::Fusion:   // middle pans, Shift+middle orbits
      g.Bind(Aspect_VKeyMouse_MiddleButton, AIS_MouseGesture_Pan);
      g.Bind(keys(Aspect_VKeyMouse_MiddleButton, Aspect_VKeyFlags_SHIFT), AIS_MouseGesture_RotateOrbit);
      g.Bind(keys(Aspect_VKeyMouse_MiddleButton, Aspect_VKeyFlags_CTRL), AIS_MouseGesture_Zoom);
      break;
    case NavPreset::SolidWorks:   // middle orbits, Ctrl+middle pans, Shift+middle zooms
      g.Bind(Aspect_VKeyMouse_MiddleButton, AIS_MouseGesture_RotateOrbit);
      g.Bind(keys(Aspect_VKeyMouse_MiddleButton, Aspect_VKeyFlags_CTRL), AIS_MouseGesture_Pan);
      g.Bind(keys(Aspect_VKeyMouse_MiddleButton, Aspect_VKeyFlags_SHIFT), AIS_MouseGesture_Zoom);
      break;
    case NavPreset::Tinkercad:   // right orbits, middle pans
      g.Bind(Aspect_VKeyMouse_RightButton, AIS_MouseGesture_RotateOrbit);
      g.Bind(Aspect_VKeyMouse_MiddleButton, AIS_MouseGesture_Pan);
      g.Bind(keys(Aspect_VKeyMouse_RightButton, Aspect_VKeyFlags_SHIFT), AIS_MouseGesture_Pan);
      break;
  }
  bindLeftButton();
}

void Viewport::setNavigation(NavPreset preset, bool reverseZoom, bool constrainedOrbit, bool perspective) {
  navPreset_ = preset;
  reverseZoom_ = reverseZoom;
  SetLockOrbitZUp(constrainedOrbit);
  perspective_ = perspective;
  bindNavigation();
  if (!view_.IsNull()) {
    view_->Camera()->SetProjectionType(perspective ? Graphic3d_Camera::Projection_Perspective
                                                   : Graphic3d_Camera::Projection_Orthographic);
    redrawAll();
  }
}

void Viewport::setGridSpacing(double cm) {
  gridSpacing_ = std::max(cm, 1e-4);
  updateGridStep();
}

void Viewport::setAdaptiveGrid(bool on) {
  adaptiveGrid_ = on;
  updateGridStep();
}

double Viewport::gridSpacing() const {
  if (!adaptiveGrid_ || view_.IsNull() || !glReady_) return gridSpacing_;
  // About 24 pixels per cell, rounded up to 1, 2 or 5 times a power of ten.
  double want = 0;
  try {
    want = modelPerPixel() * 24;
  } catch (const Standard_Failure&) {   // the window is not mapped yet
    return gridSpacing_;
  }
  if (!(want > 0)) return gridSpacing_;
  const double p = std::pow(10.0, std::floor(std::log10(want)));
  for (double m : {1.0, 2.0, 5.0, 10.0})
    if (m * p >= want * 0.999) return m * p;
  return 10 * p;
}

void Viewport::updateGridStep() {
  if (viewer_.IsNull() || !glReady_) return;
  const double step = gridSpacing();
  if (std::abs(step - appliedGridStep_) <= 1e-12 * std::max(1.0, step)) return;
  appliedGridStep_ = step;
  viewer_->SetRectangularGridValues(0, 0, step, step, 0);
  // Fixed: 25 cells each way; adaptive: enough to fill the view.
  const double half = step * (adaptiveGrid_ ? 120 : 25);
  viewer_->SetRectangularGridGraphicValues(half, half, 0);
  redrawAll();
}

void Viewport::setSelectionFilter(const std::vector<TopAbs_ShapeEnum>& types) {
  selectFilter_ = types;
  if (!context_.IsNull()) context_->ClearSelected(false);
  applyPickModes();
  redrawAll();
}

QImage Viewport::capture() {
  if (glReady_) return grabFramebuffer();
  return grab().toImage();
}

void Viewport::bindLeftButton() {
  AIS_MouseGestureMap& g = ChangeMouseGestureMap();
  const AIS_MouseGesture left = orbitTool_ ? AIS_MouseGesture_RotateOrbit
                              : panTool_   ? AIS_MouseGesture_Pan
                                           : AIS_MouseGesture_SelectRectangle;
  g.Bind(Aspect_VKeyMouse_LeftButton, left);
  g.Bind(keys(Aspect_VKeyMouse_LeftButton, Aspect_VKeyFlags_SHIFT), AIS_MouseGesture_SelectRectangle);
  g.Bind(keys(Aspect_VKeyMouse_LeftButton, Aspect_VKeyFlags_CTRL), AIS_MouseGesture_SelectRectangle);
}

void Viewport::setOrbitCentre(const std::optional<gp_Pnt>& p) {
  orbitCentre_ = p;
  if (context_.IsNull()) return;
  if (!orbitMark_.IsNull()) context_->Remove(orbitMark_, false);
  orbitMark_.Nullify();
  if (p) {
    // A green dot marks the point the view turns about.
    orbitMark_ = new AIS_Shape(BRepBuilderAPI_MakeVertex(*p).Vertex());
    orbitMark_->Attributes()->SetPointAspect(new Prs3d_PointAspect(Aspect_TOM_O_POINT, rgb(60, 200, 90), 2.0));
    orbitMark_->SetZLayer(Graphic3d_ZLayerId_Topmost);
    context_->Display(orbitMark_, 0, -1, false);
  }
  if (!view_.IsNull()) view_->Invalidate();
  update();
}

void Viewport::handleOrbitRotation(const Handle(V3d_View)& view, const gp_Pnt& pnt, bool lockZUp) {
  AIS_ViewController::handleOrbitRotation(view, orbitCentre_ ? *orbitCentre_ : pnt, lockZUp);
}

void Viewport::setOrbitTool(bool on) {
  orbitTool_ = on;
  if (on) panTool_ = false;
  bindLeftButton();
  setCursor(on ? Qt::SizeAllCursor : Qt::ArrowCursor);
}

void Viewport::setPanTool(bool on) {
  panTool_ = on;
  if (on) orbitTool_ = false;
  bindLeftButton();
  setCursor(on ? Qt::OpenHandCursor : Qt::ArrowCursor);
}

Aspect_Drawable Viewport::nativeDrawable() {
  // A hidden window made from the current context's own config (see
  // GlxSurface.cpp). Not this widget's winId(): its visual need not match the
  // context, which Mesa tolerates and the NVIDIA driver crashes on.
  return static_cast<Aspect_Drawable>(glxWindowForCurrentContext());
}

Graphic3d_Vec2i Viewport::toPixels(const QPointF& p) const {
  const qreal r = devicePixelRatioF();
  return Graphic3d_Vec2i(static_cast<int>(p.x() * r), static_cast<int>(p.y() * r));
}

void Viewport::initializeGL() {
  if (view_.IsNull()) return;
  if (QOpenGLContext* c = QOpenGLContext::currentContext()) {
    QOpenGLFunctions* f = c->functions();
    auto str = [f](GLenum e) {
      const auto* t = reinterpret_cast<const char*>(f->glGetString(e));
      return t ? QString::fromUtf8(t) : QString();
    };
    glInfo_ = str(GL_RENDERER) + QStringLiteral(" | OpenGL ") + str(GL_VERSION) + QStringLiteral(" | ") + str(GL_VENDOR) +
              QStringLiteral(" | ") + QGuiApplication::platformName();
  }
  const bool core = context() && context()->format().profile() == QSurfaceFormat::CoreProfile;
  Handle(OpenGl_Context) gl = new OpenGl_Context();
  if (!gl->Init(core)) {
    reason_ = tr("3D view unavailable: OCCT could not use the OpenGL context.");
    return;
  }
  if (nativeDrawable() == 0) {
    reason_ = tr("3D view unavailable: no X window matches the OpenGL context.");
    return;
  }
  Handle(Aspect_NeutralWindow) win = Handle(Aspect_NeutralWindow)::DownCast(view_->Window());
  const bool first = win.IsNull();
  if (first) {
    win = new Aspect_NeutralWindow();
    win->SetVirtual(true);
  }
  win->SetNativeHandle(nativeDrawable());
  const Graphic3d_Vec2i sz = toPixels(QPointF(width(), height()));
  win->SetSize(sz.x(), sz.y());
  try {
    view_->SetWindow(win, gl->RenderingContext());
  } catch (const Standard_Failure& f) {
    reason_ = tr("3D view unavailable: %1").arg(QString::fromUtf8(f.GetMessageString()));
    return;
  }
  glReady_ = true;
  if (!canvases_.empty()) showCanvases();
  if (qEnvironmentVariableIsSet("TSR_VIEW_DEBUG")) {
    int n = 0;
    for (V3d_ListOfLightIterator it(view_->ActiveLightIterator()); it.More(); it.Next(), ++n)
      qInfo("light %d type %d enabled %d headlight %d intensity %f", n, int(it.Value()->Type()),
            int(it.Value()->IsEnabled()), int(it.Value()->Headlight()), it.Value()->Intensity());
    qInfo("lights %d, shading model %d, gl %s", n, int(view_->ShadingModel()),
          gl->Vendor().ToCString());
  }
  if (first) {
    context_->Display(cube_, 0, 0, false);
    rebuild();
    rebuildSketches();
    home();
    if (pendingLook_) {
      lookAt(pendingLook_->frame, pendingLook_->size, pendingLook_->center);
      pendingLook_.reset();
    }
  }
}

void Viewport::paintGL() {
  if (!glReady_) return;
  if (view_->Window()->NativeHandle() != nativeDrawable()) {
    // Qt moved the context to another surface (e.g. the window was re-parented).
    initializeGL();
    return;
  }

  Handle(OpenGl_GraphicDriver) driver = Handle(OpenGl_GraphicDriver)::DownCast(viewer_->Driver());
  const Handle(OpenGl_Context)& gl = driver->GetSharedContext();
  Handle(OpenGl_FrameBuffer) fbo = gl->DefaultFrameBuffer();
  if (fbo.IsNull()) {
    fbo = new QtFrameBuffer();
    gl->SetDefaultFrameBuffer(fbo);
  }
  if (!fbo->InitWrapper(gl)) {
    glReady_ = false;
    reason_ = tr("3D view unavailable: cannot wrap the Qt framebuffer.");
    return;
  }

  Handle(Aspect_NeutralWindow) win = Handle(Aspect_NeutralWindow)::DownCast(view_->Window());
  Graphic3d_Vec2i oldSize;
  win->Size(oldSize.x(), oldSize.y());
  const Graphic3d_Vec2i newSize = fbo->GetVPSize();
  if (newSize != oldSize) {
    win->SetSize(newSize.x(), newSize.y());
    view_->MustBeResized();
    view_->Invalidate();
  }
  view_->InvalidateImmediate();
  FlushViewEvents(context_, view_, true);
  // The camera may have moved: keep the drag arrow's value box beside it.
  if (anyArrow()) QTimer::singleShot(0, this, [this] { placeArrowBoxes(); });
  if (triad_) QTimer::singleShot(0, this, [this] { rebuildTriad(); });
}

void Viewport::paintEvent(QPaintEvent* e) {
  if (!view_.IsNull() && reason_.isEmpty()) {
    QOpenGLWidget::paintEvent(e);
    return;
  }
  // No GL view: plain placeholder so the window is still usable.
  QPainter p(this);
  QLinearGradient bg(0, 0, 0, height());
  bg.setColorAt(0, themeColors().viewTop);
  bg.setColorAt(1, themeColors().viewBottom);
  p.fillRect(rect(), bg);
  p.setPen(themeColors().overlayText);
  p.drawText(rect(), Qt::AlignCenter | Qt::TextWordWrap, reason_);
}

void Viewport::handleViewRedraw(const Handle(AIS_InteractiveContext)& ctx, const Handle(V3d_View)& view) {
  updateHlr();   // the view may have turned
  AIS_ViewController::handleViewRedraw(ctx, view);
  if (adaptiveGrid_) updateGridStep();   // the zoom may have changed
  if (toAskNextFrame()) updateView(); // animation (ViewCube) in progress
}

Aspect_VKeyMouse Viewport::aisButtons(Qt::MouseButtons b) const {
  // While an interactor (sketch editor) is active it owns the left button;
  // in select mode the left button is handled here (clickSelect / boxSelect).
  Aspect_VKeyMouse k = toVKeys((interactor_ || ownsLeftButton()) ? (b & ~Qt::LeftButton) : b);
  if (navPreset_ == NavPreset::Tinkercad && (b & Qt::RightButton)) k |= Aspect_VKeyMouse_RightButton;
  return k;
}

void Viewport::mousePressEvent(QMouseEvent* e) {
  QOpenGLWidget::mousePressEvent(e);
  hoverTimer_->stop();
  QToolTip::hideText();
  pressPos_ = e->position();
  if (triadMousePress(e)) return;
  if (arrowMousePress(e)) return;
  if (interactor_ && e->button() == Qt::LeftButton) {
    interactor_->mousePress(e);
    return;
  }
  if (e->button() == Qt::LeftButton && ownsLeftButton()) {
    leftDown_ = true;
    boxDrag_ = false;
    cubePress_ = glReady_ && onViewCube(e->position());
    if (cubePress_) return;   // a click or an orbit: decided when it moves
    holdTimer_->start();
  }
  if (!glReady_) return;
  if (UpdateMouseButtons(toPixels(e->position()), aisButtons(e->buttons()), toVKeys(e->modifiers()), false))
    updateView();
}

void Viewport::mouseDoubleClickEvent(QMouseEvent* e) {
  if (interactor_ && e->button() == Qt::LeftButton) {
    interactor_->mouseDoubleClick(e);
    return;
  }
  if (e->button() == Qt::LeftButton && !orbitTool_ && !panTool_ && selectEdgeLoop(e->position())) return;
  QOpenGLWidget::mouseDoubleClickEvent(e);
}

void Viewport::setCursorHint(const QString& text) {
  cursorHint_ = text;
  if (!pickHint_ || planePicking_) return;
  if (text.isEmpty()) {
    pickHint_->hide();
  } else if (pickHint_->isVisible() && pickHint_->text() != text) {
    pickHint_->setText(text);   // change it in place; it moves with the next mouse move
    pickHint_->adjustSize();
  }
}

bool Viewport::focusNextPrevChild(bool next) {
  if (interactor_) return false;   // keyPressEvent then gets the Tab
  return QOpenGLWidget::focusNextPrevChild(next);
}

void Viewport::leaveEvent(QEvent* e) {
  hoverTimer_->stop();
  showIdleHover({});
  if (pickHint_) pickHint_->hide();
  clearHoverHighlight();
  QOpenGLWidget::leaveEvent(e);
}

void Viewport::keyPressEvent(QKeyEvent* e) {
  if (interactor_ && interactor_->keyPress(e)) return;
  QOpenGLWidget::keyPressEvent(e);
}

void Viewport::mouseReleaseEvent(QMouseEvent* e) {
  QOpenGLWidget::mouseReleaseEvent(e);
  if (triadMouseRelease(e)) return;
  if (arrowMouseRelease(e)) return;
  if (e->button() == Qt::RightButton && (e->position() - pressPos_).manhattanLength() < 6) {
    emit contextMenuRequested(e->globalPosition().toPoint());
    return;
  }
  if (interactor_ && e->button() == Qt::LeftButton) {
    interactor_->mouseRelease(e);
    return;
  }
  if (e->button() == Qt::LeftButton) holdTimer_->stop();
  if (e->button() == Qt::LeftButton && cubeDrag_) {
    cubeDrag_ = cubePress_ = false;
    if (glReady_) UpdateMouseButtons(toPixels(e->position()), Aspect_VKeyMouse_NONE, Aspect_VKeyFlags_NONE, false);
    bindLeftButton();
    updateView();
    return;
  }
  if (e->button() == Qt::LeftButton) cubePress_ = false;
  if (e->button() == Qt::LeftButton && leftDown_) {
    leftDown_ = false;
    const bool box = boxDrag_;
    boxDrag_ = false;
    QPolygonF lasso = lasso_;
    hideSelectionBox();
    if (glReady_) {
      if (box && paint_) afterAreaSelect(AIS_SelectionScheme_Add);
      else if (box && freeform_ && lasso.size() >= 3) polygonSelect(lasso << e->position(), e->modifiers());
      else if (box) boxSelect(pressPos_, e->position(), e->modifiers());
      else if (clickFilter_ && e->modifiers() == Qt::NoModifier && clickFilter_(e->position())) updateView();
      else clickSelect(e->position(), e->modifiers());
    }
    return;
  }
  if (!glReady_) return;
  if (UpdateMouseButtons(toPixels(e->position()), aisButtons(e->buttons()), toVKeys(e->modifiers()), false))
    updateView();
}

void Viewport::mouseMoveEvent(QMouseEvent* e) {
  QOpenGLWidget::mouseMoveEvent(e);
  if (triadMouseMove(e)) return;
  if (arrowMouseMove(e)) return;
  if (e->buttons() == Qt::NoButton && !interactor_ && pickTypes_.empty()) {
    if ((e->position() - hoverPos_).manhattanLength() > 4) QToolTip::hideText();
    hoverPos_ = e->position();
    hoverTimer_->start();
  }
  if (cubePress_ && !cubeDrag_ && (e->buttons() & Qt::LeftButton) &&
      (e->position() - pressPos_).manhattanLength() >= 5) {
    // A drag that starts on the ViewCube orbits the view.
    cubeDrag_ = true;
    leftDown_ = false;
    ChangeMouseGestureMap().Bind(Aspect_VKeyMouse_LeftButton, AIS_MouseGesture_RotateOrbit);
    UpdateMouseButtons(toPixels(pressPos_), Aspect_VKeyMouse_LeftButton, Aspect_VKeyFlags_NONE, false);
  }
  if (leftDown_ && !cubePress_ && (e->buttons() & Qt::LeftButton) && ownsLeftButton() &&
      (boxDrag_ || (e->position() - pressPos_).manhattanLength() >= 5)) {
    holdTimer_->stop();
    if (paint_) {
      if (!boxDrag_) {
        // A new stroke replaces the selection unless Shift is held.
        if (!(e->modifiers() & Qt::ShiftModifier) && pickTypes_.empty()) context_->ClearSelected(false);
        paintAt(pressPos_);
      }
      boxDrag_ = true;
      paintAt(e->position());
    } else {
      boxDrag_ = true;
      showSelectionBox(pressPos_, e->position());
    }
  }
  if (!interactor_ && !pickTypes_.empty()) updateHoverHighlight(e->position());
  if (planePicking_ && e->buttons() == Qt::NoButton) updatePlaneGridPreview(e->position());
  if (pickHint_) {
    const QString hint = planePicking_ ? tr("Select a plane or planar face") : cursorHint_;
    if (pickHint_->text() != hint) pickHint_->setText(hint);
    pickHint_->setVisible(!hint.isEmpty());
    if (!hint.isEmpty()) {
      pickHint_->adjustSize();
      pickHint_->move(e->position().toPoint() + QPoint(18, 14));
      pickHint_->raise();
    }
  }
  if (interactor_) interactor_->mouseMove(e);
  if (!glReady_) return;
  if (UpdateMousePosition(toPixels(e->position()), aisButtons(e->buttons()), toVKeys(e->modifiers()), false))
    updateView();
}

void Viewport::wheelEvent(QWheelEvent* e) {
  QOpenGLWidget::wheelEvent(e);
  if (!glReady_) return;
  const double delta = (reverseZoom_ ? -1.0 : 1.0) * e->angleDelta().y() / 8.0;
  if (UpdateZoom(Aspect_ScrollDelta(toPixels(e->position()), delta))) updateView();
  // The arrow keeps its size on screen; rebuild once the zoom has applied.
  if (anyArrow()) QTimer::singleShot(0, this, [this] { rebuildArrows(); });
  if (triad_) QTimer::singleShot(0, this, [this] { rebuildTriad(); });
}

void Viewport::OnSelectionChanged(const Handle(AIS_InteractiveContext)&, const Handle(V3d_View)&) {
  refreshSelectionOverlay();
  if (handlePickSelection()) return;
  const QStringList sel = selectedBodies();
  if (sel.size() == 1) emit bodyClicked(sel.first());
  emit selectionChanged();
}

QStringList Viewport::selectedBodies() const {
  QStringList out;
  if (context_.IsNull()) return out;
  for (context_->InitSelected(); context_->MoreSelected(); context_->NextSelected()) {
    const Handle(AIS_InteractiveObject) obj = context_->SelectedInteractive();
    for (const auto& [name, shape] : shapes_)
      if (shape == obj) out << QString::fromStdString(name);
  }
  return out;
}

namespace {
// The window / crossing box drawn over the canvas.
class SelectionBox : public QWidget {
public:
  explicit SelectionBox(QWidget* parent) : QWidget(parent) {
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAttribute(Qt::WA_NoSystemBackground);
    setObjectName(QStringLiteral("selectionBox"));
  }
  bool crossing = false;
  QPolygonF lasso;   // freeform: the outline drawn so far (own coordinates); empty: a box

protected:
  void paintEvent(QPaintEvent*) override {
    QPainter p(this);
    if (!lasso.isEmpty()) {
      p.setRenderHint(QPainter::Antialiasing);
      const QColor c(47, 143, 232);
      QColor fill = c;
      fill.setAlpha(40);
      p.setBrush(fill);
      p.setPen(QPen(c, 1.5));
      p.drawPolygon(lasso);
      return;
    }
    const QColor c = crossing ? QColor(60, 176, 67) : QColor(47, 143, 232);
    QColor fill = c;
    fill.setAlpha(40);
    p.fillRect(rect(), fill);
    QPen pen(c, 1, crossing ? Qt::DashLine : Qt::SolidLine);
    p.setPen(pen);
    p.drawRect(rect().adjusted(0, 0, -1, -1));
  }
};
} // namespace

void Viewport::showSelectionBox(const QPointF& from, const QPointF& to) {
  auto* box = static_cast<SelectionBox*>(selectionBox_);
  if (!box) selectionBox_ = box = new SelectionBox(this);
  box->crossing = to.x() < from.x();
  if (freeform_) {
    // The lasso covers the whole canvas and draws the outline so far.
    if (lasso_.isEmpty()) lasso_ << from;
    if ((lasso_.back() - to).manhattanLength() >= 3) lasso_ << to;
    box->lasso = lasso_;
    box->setGeometry(rect());
    box->show();
    box->raise();
    box->update();
    return;
  }
  box->lasso.clear();
  box->setGeometry(QRectF(from, to).normalized().toAlignedRect());
  box->show();
  box->raise();
  box->update();
}

void Viewport::hideSelectionBox() {
  if (selectionBox_) selectionBox_->hide();
  lasso_.clear();
}

// The edge or vertex picked at the last MoveTo that lies on the frontmost
// surface (within a few pixels of depth), if any.
Handle(SelectMgr_EntityOwner) Viewport::frontEdgeOwner() const {
  const Handle(SelectMgr_ViewerSelector)& sel = context_->MainSelector();
  if (sel->NbPicked() == 0) return {};
  const double front = sel->PickedData(1).Depth;
  const double tol = 8.0 * modelPerPixel();
  for (int i = 1; i <= sel->NbPicked(); ++i) {
    if (sel->PickedData(i).Depth > front + tol) break;
    const Handle(StdSelect_BRepOwner) o = Handle(StdSelect_BRepOwner)::DownCast(sel->Picked(i));
    if (!o.IsNull() && o->HasShape() &&
        (o->Shape().ShapeType() == TopAbs_EDGE || o->Shape().ShapeType() == TopAbs_VERTEX))
      return o;
  }
  return {};
}

void Viewport::handleDynamicHighlight(const Handle(AIS_InteractiveContext)& ctx, const Handle(V3d_View)& view) {
  AIS_ViewController::handleDynamicHighlight(ctx, view);
  if (interactor_ || !pickTypes_.empty() || planePicking_ || !ctx->HasDetected()) {
    showIdleHover({});
    return;
  }
  const Handle(SelectMgr_EntityOwner) edge = frontEdgeOwner();
  if (!edge.IsNull() && ctx->DetectedOwner() != edge)
    for (int guard = 0; guard < 16 && ctx->HasNextDetected() && ctx->DetectedOwner() != edge; ++guard)
      ctx->HilightNextDetected(view, false);
  const Handle(StdSelect_BRepOwner) o = Handle(StdSelect_BRepOwner)::DownCast(ctx->DetectedOwner());
  const bool thin = !o.IsNull() && o->HasShape() &&
                    (o->Shape().ShapeType() == TopAbs_EDGE || o->Shape().ShapeType() == TopAbs_VERTEX);
  showIdleHover(thin ? o->Shape() : TopoDS_Shape());
}

bool Viewport::onViewCube(const QPointF& pos) {
  const Graphic3d_Vec2i p = toPixels(pos);
  context_->MoveTo(p.x(), p.y(), view_, false);
  return context_->HasDetected() && !Handle(AIS_ViewCubeOwner)::DownCast(context_->DetectedOwner()).IsNull();
}

// Paint selection: what is under the cursor joins the selection (the edge
// of the front face when the cursor is near one, else the face).
void Viewport::paintAt(const QPointF& pos) {
  if (!glReady_ || context_.IsNull()) return;
  const Graphic3d_Vec2i p = toPixels(pos);
  context_->MoveTo(p.x(), p.y(), view_, false);
  Handle(SelectMgr_EntityOwner) owner = frontEdgeOwner();
  if (owner.IsNull() && context_->HasDetected()) owner = context_->DetectedOwner();
  if (owner.IsNull() || owner->IsSelected()) return;
  AIS_NArray1OfEntityOwner owners(1, 1);
  owners.SetValue(1, owner);
  context_->Select(owners, AIS_SelectionScheme_Add);
  updateView();
}

void Viewport::selectUnder(const QPointF& pos) {
  if (!glReady_ || context_.IsNull() || interactor_ || !pickTypes_.empty() || planePicking_) return;
  if (!selectedBodies().isEmpty() || !selectedSubShapes().empty()) return;
  clickSelect(pos, Qt::NoModifier);
  refreshSelectionOverlay();
}

void Viewport::clickSelect(const QPointF& pos, Qt::KeyboardModifiers mods) {
  const Graphic3d_Vec2i p = toPixels(pos);
  context_->MoveTo(p.x(), p.y(), view_, false);
  // Nothing under the cursor: where the line of sight meets the ground.
  if (!context_->HasDetected())
    if (const auto ray = rayAt(pos)) {
      const gp_Dir up = yUp_ ? gp::DY() : gp::DZ();
      const double denom = gp_Vec(ray->Direction()).Dot(gp_Vec(up));
      if (std::abs(denom) > 1e-9) {
        const double t = -gp_Vec(ray->Location().XYZ()).Dot(gp_Vec(up)) / denom;
        emit groundClicked(ray->Location().Translated(gp_Vec(ray->Direction()) * t));
      }
    }
  const AIS_SelectionScheme scheme =
      (mods & (Qt::ShiftModifier | Qt::ControlModifier)) ? AIS_SelectionScheme_XOR : AIS_SelectionScheme_Replace;
  // Near an edge (or vertex) of the frontmost face, the edge wins, as in the
  // familiar tool; one behind the face (deeper by more than a few pixels) does not.
  const Handle(SelectMgr_EntityOwner) edge = frontEdgeOwner();
  if (!edge.IsNull()) {
    AIS_NArray1OfEntityOwner owners(1, 1);
    owners.SetValue(1, edge);
    context_->Select(owners, scheme);
  } else {
    context_->SelectDetected(scheme);
  }
  OnSelectionChanged(context_, view_);
  updateView();
}

void Viewport::boxSelect(const QPointF& from, const QPointF& to, Qt::KeyboardModifiers mods) {
  const Graphic3d_Vec2i a = toPixels(from), b = toPixels(to);
  const AIS_SelectionScheme scheme = (mods & Qt::ShiftModifier)     ? AIS_SelectionScheme_Add
                                     : (mods & Qt::ControlModifier) ? AIS_SelectionScheme_Remove
                                                                    : AIS_SelectionScheme_Replace;
  // Right to left: a crossing box (anything touched); else wholly inside.
  context_->MainSelector()->AllowOverlapDetection(to.x() < from.x());
  context_->SelectRectangle(Graphic3d_Vec2i(std::min(a.x(), b.x()), std::min(a.y(), b.y())),
                            Graphic3d_Vec2i(std::max(a.x(), b.x()), std::max(a.y(), b.y())), view_, scheme);
  context_->MainSelector()->AllowOverlapDetection(false);
  afterAreaSelect(scheme);
}

// Whether a face, edge or vertex is the frontmost thing at a point of it on
// screen (its middle; a face: the middle of its parameter range).
bool Viewport::visibleOnScreen(const TopoDS_Shape& s) {
  gp_Pnt p;
  try {
    if (s.ShapeType() == TopAbs_VERTEX) {
      p = BRep_Tool::Pnt(TopoDS::Vertex(s));
    } else if (s.ShapeType() == TopAbs_EDGE) {
      BRepAdaptor_Curve c(TopoDS::Edge(s));
      p = c.Value((c.FirstParameter() + c.LastParameter()) / 2);
    } else if (s.ShapeType() == TopAbs_FACE) {
      BRepAdaptor_Surface f(TopoDS::Face(s));
      double u0, u1, v0, v1;
      BRepTools::UVBounds(TopoDS::Face(s), u0, u1, v0, v1);
      p = f.Value((u0 + u1) / 2, (v0 + v1) / 2);
    } else {
      return true;
    }
  } catch (const Standard_Failure&) {
    return true;
  }
  // A ray from the eye through that point: hidden if any visible body is hit
  // in front of it (a hair's margin for the point's own faces).
  const Graphic3d_Vec2i px = toPixels(toWidget(p));
  Standard_Real x, y, z, vx, vy, vz;
  view_->ConvertWithProj(px.x(), px.y(), x, y, z, vx, vy, vz);
  const gp_Pnt eye(x, y, z);
  const gp_Dir dir(vx, vy, vz);
  const double depth = gp_Vec(eye, p).Dot(gp_Vec(dir));
  const double margin = std::max(1e-6, modelPerPixel() * 1.5);
  for (const auto& b : bodies_) {
    if (hidden_[b.name]) continue;
    IntCurvesFace_ShapeIntersector hit;
    hit.Load(b.shape, 1e-7);
    hit.Perform(gp_Lin(eye, dir), -1e100, depth - margin);
    if (hit.IsDone() && hit.NbPnt() > 0) return false;
  }
  return true;
}

std::optional<gp_Lin> Viewport::rayAt(QPointF widgetPos) const {
  if (view_.IsNull()) return std::nullopt;
  const Graphic3d_Vec2i px = toPixels(widgetPos);
  Standard_Real x, y, z, vx, vy, vz;
  view_->ConvertWithProj(px.x(), px.y(), x, y, z, vx, vy, vz);
  if (std::abs(vx) + std::abs(vy) + std::abs(vz) < 1e-12) return std::nullopt;
  return gp_Lin(gp_Pnt(x, y, z), gp_Dir(vx, vy, vz));
}

void Viewport::polygonSelect(const QPolygonF& poly, Qt::KeyboardModifiers mods) {
  if (!glReady_ || context_.IsNull() || poly.size() < 3) return;
  const AIS_SelectionScheme scheme = (mods & Qt::ShiftModifier)     ? AIS_SelectionScheme_Add
                                     : (mods & Qt::ControlModifier) ? AIS_SelectionScheme_Remove
                                                                    : AIS_SelectionScheme_Replace;
  TColgp_Array1OfPnt2d pts(1, static_cast<int>(poly.size()));
  for (int i = 0; i < poly.size(); ++i) {
    const Graphic3d_Vec2i p = toPixels(poly[i]);
    pts.SetValue(i + 1, gp_Pnt2d(p.x(), p.y()));
  }
  context_->SelectPolygon(pts, view_, scheme);
  afterAreaSelect(scheme);
}

void Viewport::afterAreaSelect(AIS_SelectionScheme scheme) {
  // While a command picks profiles, faces or edges, each one boxed is
  // reported as a pick (adding to the command's selection).
  std::vector<std::pair<QString, int>> profiles;
  std::vector<std::pair<QString, TopoDS_Shape>> subs;
  for (context_->InitSelected(); context_->MoreSelected(); context_->NextSelected()) {
    const Handle(AIS_InteractiveObject) obj = context_->SelectedInteractive();
    bool isProfile = false;
    for (const auto& pr : profileObjects_)
      if (pr.shape == obj) {
        profiles.emplace_back(QString::fromStdString(pr.sketch), pr.index);
        isProfile = true;
      }
    if (isProfile || pickTypes_.empty() || planePicking_) continue;
    const Handle(StdSelect_BRepOwner) brep = Handle(StdSelect_BRepOwner)::DownCast(context_->SelectedOwner());
    if (brep.IsNull() || !brep->HasShape()) continue;
    for (const auto& [name, shape] : shapes_)
      if (shape == obj) subs.emplace_back(QString::fromStdString(name), brep->Shape());
  }
  // Select Through off: only what can be seen (the front face or edge where
  // a point of it shows on screen).
  if (!selectThrough_ && !subs.empty()) {
    std::erase_if(subs, [&](const auto& sub) { return !visibleOnScreen(sub.second); });
  }
  if (!profiles.empty() || !subs.empty() || !pickTypes_.empty() || planePicking_) {
    context_->ClearSelected(false);
    // No command and no Shift / Ctrl: the box replaces what was selected.
    if (pickTypes_.empty() && !planePicking_ && scheme == AIS_SelectionScheme_Replace) emit selectionChanged();
    boxPicking_ = true;
    for (const auto& [sketch, index] : profiles) emit profileClicked(sketch, index);
    for (const auto& [body, shape] : subs) emit subShapeClicked(body, shape);
    boxPicking_ = false;
  } else {
    const QStringList sel = selectedBodies();
    if (sel.size() == 1) emit bodyClicked(sel.first());
    emit selectionChanged();
  }
  refreshSelectionOverlay();
  updateView();
}

void Viewport::clearPlaneGrid() {
  if (!gridPreview_.IsNull() && !context_.IsNull()) context_->Remove(gridPreview_, false);
  gridPreview_.Nullify();
  gridPreviewKey_.clear();
}

void Viewport::showPlaneGrid(const std::string& key, const gp_Ax3& frame, const gp_Pnt& centre, double size) {
  if (key == gridPreviewKey_ && !gridPreview_.IsNull()) return;
  clearPlaneGrid();
  if (context_.IsNull() || size <= 0) return;
  // Ten cells each way, centred where the plane (or face) is shown.
  BRep_Builder bb;
  TopoDS_Compound lines;
  bb.MakeCompound(lines);
  const gp_Vec x(frame.XDirection()), y(frame.YDirection());
  const int n = 10;
  for (int i = 0; i <= n; ++i) {
    const double t = -size / 2 + size * i / n;
    bb.Add(lines, BRepBuilderAPI_MakeEdge(centre.Translated(x * t - y * (size / 2)), centre.Translated(x * t + y * (size / 2))).Edge());
    bb.Add(lines, BRepBuilderAPI_MakeEdge(centre.Translated(y * t - x * (size / 2)), centre.Translated(y * t + x * (size / 2))).Edge());
  }
  gridPreview_ = new AIS_Shape(lines);
  gridPreview_->SetColor(rgb(235, 235, 235));
  gridPreview_->SetWidth(1.0);
  gridPreview_->SetTransparency(0.3);
  context_->Display(gridPreview_, AIS_WireFrame, -1, false);
  context_->Deactivate(gridPreview_);
  context_->SetZLayer(gridPreview_, Graphic3d_ZLayerId_Topmost);
  gridPreviewKey_ = key;
}

void Viewport::updatePlaneGridPreview(const QPointF& pos) {
  if (!glReady_ || context_.IsNull()) return;
  const Graphic3d_Vec2i p = toPixels(pos);
  context_->MoveTo(p.x(), p.y(), view_, false);
  Standard_Real vw = 10, vh = 10;
  view_->Size(vw, vh);
  const double size = std::max(1.0, std::min(vw, vh) * 0.2);
  if (context_->HasDetected()) {
    const Handle(AIS_InteractiveObject) obj = context_->DetectedInteractive();
    for (const auto& [o, spec] : planeObjects_)
      if (o == obj && !spec.empty()) {
        for (const auto& [s, c] : planeCentres_)
          if (s == spec) return showPlaneGrid(spec, sketch::planeFrame(spec), c, size);
      }
    for (const auto& [o, name] : constructionObjects_)
      if (o == obj && !name.empty())
        for (const auto& [n, frame] : constructionPlanes_)
          if (n == name) return showPlaneGrid(name, frame, frame.Location(), size * 2);
    // A flat face of a body: the grid round where the cursor is on it.
    const Handle(StdSelect_BRepOwner) brep = Handle(StdSelect_BRepOwner)::DownCast(context_->DetectedOwner());
    if (!brep.IsNull() && brep->Shape().ShapeType() == TopAbs_FACE) {
      BRepAdaptor_Surface surf(TopoDS::Face(brep->Shape()), true);
      if (surf.GetType() == GeomAbs_Plane) {
        GProp_GProps g;
        BRepGProp::SurfaceProperties(brep->Shape(), g);
        const gp_Ax3 frame = surf.Plane().Position();
        Bnd_Box box;
        BRepBndLib::Add(brep->Shape(), box);
        const double extent = box.IsVoid() ? size : std::sqrt(box.SquareExtent());
        char key[96];
        std::snprintf(key, sizeof key, "face:%p", static_cast<const void*>(brep->Shape().TShape().get()));
        return showPlaneGrid(key, frame, g.CentreOfMass(), std::max(size * 0.5, extent * 0.8));
      }
    }
  }
  if (!gridPreview_.IsNull()) {
    clearPlaneGrid();
    updateView();
  }
}

QString Viewport::bodyNameAt(const QPointF& pos) {
  if (!glReady_ || context_.IsNull()) return {};
  const Graphic3d_Vec2i p = toPixels(pos);
  context_->MoveTo(p.x(), p.y(), view_, true);
  if (!context_->HasDetected()) return {};
  const Handle(AIS_InteractiveObject) obj = context_->DetectedInteractive();
  for (const auto& [name, shape] : shapes_)
    if (shape == obj) {
      for (const auto& b : bodies_)
        if (b.name == name) return QString::fromStdString(b.display.empty() ? b.name : b.display);
      return QString::fromStdString(name);
    }
  return {};
}

std::vector<std::pair<QString, TopoDS_Shape>> Viewport::selectedSubShapes() const {
  std::vector<std::pair<QString, TopoDS_Shape>> out;
  if (context_.IsNull()) return out;
  for (context_->InitSelected(); context_->MoreSelected(); context_->NextSelected()) {
    const Handle(StdSelect_BRepOwner) brep = Handle(StdSelect_BRepOwner)::DownCast(context_->SelectedOwner());
    if (brep.IsNull() || !brep->HasShape()) continue;
    const TopAbs_ShapeEnum t = brep->Shape().ShapeType();
    if (t != TopAbs_FACE && t != TopAbs_EDGE && t != TopAbs_VERTEX) continue;
    const Handle(AIS_InteractiveObject) obj = context_->SelectedInteractive();
    for (const auto& [name, shape] : shapes_)
      if (shape == obj) out.emplace_back(QString::fromStdString(name), brep->Shape());
  }
  return out;
}

int Viewport::selectItems(const QStringList& bodies, const std::vector<std::pair<QString, TopoDS_Shape>>& subs) {
  if (context_.IsNull()) return 0;
  context_->ClearSelected(false);
  int n = 0;
  for (const auto& [name, obj] : shapes_) {
    const QString qn = QString::fromStdString(name);
    if (bodies.contains(qn)) {
      context_->AddOrRemoveSelected(obj, false);
      ++n;
    }
    for (const auto& [body, sub] : subs) {
      if (body != qn) continue;
      // The owner of that face / edge / vertex among the object's selections.
      bool found = false;
      for (const TopAbs_ShapeEnum t : {TopAbs_FACE, TopAbs_EDGE, TopAbs_VERTEX}) {
        const int mode = AIS_Shape::SelectionMode(t);
        if (found || !obj->HasSelection(mode)) continue;
        for (const auto& ent : obj->Selection(mode)->Entities()) {
          const Handle(StdSelect_BRepOwner) owner =
              Handle(StdSelect_BRepOwner)::DownCast(ent->BaseSensitive()->OwnerId());
          if (owner.IsNull() || !owner->HasShape() || !owner->Shape().IsSame(sub)) continue;
          if (!owner->IsSelected()) context_->AddOrRemoveSelected(owner, false);
          found = true;
          ++n;
          break;
        }
      }
    }
  }
  refreshSelectionOverlay();
  redrawAll();
  emit selectionChanged();
  return n;
}

void Viewport::selectBodies(const QStringList& names) {
  if (context_.IsNull()) return;
  context_->ClearSelected(false);
  for (const auto& [name, obj] : shapes_)
    if (names.contains(QString::fromStdString(name)) && context_->IsDisplayed(obj)) context_->AddOrRemoveSelected(obj, false);
  refreshSelectionOverlay();
  redrawAll();
  emit selectionChanged();
}

void Viewport::clearSelection() {
  if (context_.IsNull()) return;
  context_->ClearSelected(false);
  refreshSelectionOverlay();
  redrawAll();
}

void Viewport::setCanvases(std::vector<CanvasView> canvases) {
  canvases_ = std::move(canvases);
  if (glReady_) showCanvases();
}

void Viewport::showCanvases() {
  if (context_.IsNull()) return;
  for (auto& o : canvasObjects_) context_->Remove(o, false);
  canvasObjects_.clear();
  wrappedDecals_ = 0;
  for (const auto& c : canvases_) {
    if (!c.visible || c.image.isNull()) continue;
    // The image as RGBA, top row first.
    const QImage img = c.image.convertToFormat(QImage::Format_RGBA8888);
    Handle(Image_PixMap) pix = new Image_PixMap();
    if (!pix->InitTrash(Image_Format_RGBA, static_cast<Standard_Size>(img.width()), static_cast<Standard_Size>(img.height())))
      continue;
    pix->SetTopDown(true);
    for (int r = 0; r < img.height(); ++r)
      std::memcpy(pix->ChangeRow(static_cast<Standard_Size>(r)), img.constScanLine(r), static_cast<size_t>(img.width()) * 4);
    if (!c.wrapFace.IsNull()) {
      // Wrapped: a piece of the face's own surface, the decal's (u, v)
      // rectangle (within the face's), with the image over it once.
      double u0, u1, v0, v1;
      BRepTools::UVBounds(c.wrapFace, u0, u1, v0, v1);
      // texel = repeat * (u - u0) / (u1 - u0) - origin, 0..1 across the decal.
      const double du = (u1 - u0) / c.uvRepeat[0], dv = (v1 - v0) / c.uvRepeat[1];
      const double a0 = u0 + c.uvOrigin[0] * du, b0 = v0 + c.uvOrigin[1] * dv;
      const double a1 = std::min(a0 + du, u1), b1 = std::min(b0 + dv, v1);
      const double s0 = std::max(a0, u0), t0 = std::max(b0, v0);
      if (a1 - s0 < 1e-9 || b1 - t0 < 1e-9) continue;
      TopoDS_Face piece;
      try {
        BRepBuilderAPI_MakeFace mf(BRep_Tool::Surface(c.wrapFace), s0, a1, t0, b1, 1e-7);
        if (!mf.IsDone()) continue;
        piece = mf.Face();
        if (c.wrapFace.Orientation() == TopAbs_REVERSED) piece.Reverse();
      } catch (const Standard_Failure&) {
        continue;
      }
      // The image as the body textures take it (rows from the top).
      Handle(Image_PixMap) decalPix = new Image_PixMap();
      if (!decalPix->InitTrash(Image_Format_RGBA, static_cast<Standard_Size>(img.width()),
                               static_cast<Standard_Size>(img.height())))
        continue;
      for (int r = 0; r < img.height(); ++r)
        std::memcpy(decalPix->ChangeRow(static_cast<Standard_Size>(r)), img.constScanLine(r),
                    static_cast<size_t>(img.width()) * 4);
      Handle(Graphic3d_Texture2D) tex = new Graphic3d_Texture2D(decalPix);
      tex->DisableRepeat();
      tex->EnableModulate();
      Handle(AIS_Shape) shape = new AIS_Shape(piece);
      // Only part of the decal may lie on the face: that part of the image.
      shape->SetTextureRepeatUV(gp_Pnt2d((a1 - s0) / du, (b1 - t0) / dv));
      shape->SetTextureOriginUV(gp_Pnt2d((a0 - s0) / du, (b0 - t0) / dv));
      shape->SetTextureScaleUV(gp_Pnt2d(1, 1));
      Graphic3d_MaterialAspect white = bodyMaterial();
      white.SetColor(Quantity_NOC_WHITE);
      shape->SetMaterial(white);
      shape->Attributes()->SetupOwnShadingAspect();
      shape->Attributes()->SetFaceBoundaryDraw(false);
      const Handle(Graphic3d_AspectFillArea3d)& fill = shape->Attributes()->ShadingAspect()->Aspect();
      fill->SetTextureMap(tex);
      fill->SetTextureMapOn();
      fill->SetPolygonOffsets(Aspect_POM_Fill, -1.0f, -2.0f);   // over the body's own face
      context_->Display(shape, AIS_Shaded, -1, false);
      context_->Deactivate(shape);
      canvasObjects_.push_back(shape);
      ++wrappedDecals_;
      continue;
    }
    const gp_Pln pl(c.frame);
    const TopoDS_Face face = BRepBuilderAPI_MakeFace(pl, -c.width / 2, c.width / 2, -c.height / 2, c.height / 2).Face();
    Handle(AIS_TexturedShape) shape = new AIS_TexturedShape(face);
    shape->SetTexturePixMap(pix);
    shape->SetTextureMapOn();
    shape->SetTextureRepeat(false, 1, 1);
    shape->SetTextureScale(true, 1, 1);
    shape->DisableTextureModulate();
    shape->SetDisplayMode(3);   // textured
    shape->SetTransparency(1.0 - std::clamp(c.opacity, 0.05, 1.0));
    context_->Display(shape, 3, -1, false);
    context_->Deactivate(shape);
    canvasObjects_.push_back(shape);
  }
  context_->UpdateCurrentViewer();
}

void Viewport::setBodyOpacity(const QString& name, double opacity) {
  opacity = std::clamp(opacity, 0.05, 1.0);
  if (opacity >= 1) opacity_.erase(name.toStdString());
  else opacity_[name.toStdString()] = opacity;
  if (glReady_) rebuild();
}

double Viewport::bodyOpacity(const QString& name) const {
  const auto it = opacity_.find(name.toStdString());
  return it == opacity_.end() ? 1.0 : it->second;
}

void Viewport::setDimmedBodies(const std::set<std::string>& names) {
  if (names == dimmed_) return;
  dimmed_ = names;
  if (glReady_) rebuild();
}

void Viewport::setBodies(const std::vector<doc::Body>& bodies) {
  bodies_ = bodies;
  if (glReady_) rebuild();
}

void Viewport::ensureEdgeLayers() {
  if (hiddenLayer_ != Graphic3d_ZLayerId_UNKNOWN || viewer_.IsNull()) return;
  // Hidden: no depth test, so edges behind faces still draw (dashed).
  Graphic3d_ZLayerSettings hidden;
  hidden.SetName("hidden edges");
  hidden.SetEnableDepthTest(false);
  hidden.SetEnableDepthWrite(false);
  hidden.SetClearDepth(false);
  viewer_->InsertLayerAfter(hiddenLayer_, hidden, Graphic3d_ZLayerId_Default);
  // Visible: tested against the bodies' depth, drawn over the dashes.
  Graphic3d_ZLayerSettings edges;
  edges.SetName("visible edges");
  edges.SetClearDepth(false);
  viewer_->InsertLayerAfter(edgeLayer_, edges, hiddenLayer_);
  // Hidden-line results: flat lines already sorted, drawn over everything else.
  Graphic3d_ZLayerSettings lines = hidden;
  lines.SetName("hidden-line view");
  viewer_->InsertLayerAfter(lineLayer_, lines, edgeLayer_);
}

// The model edges a person reads as edges: no seams of round faces, no
// degenerate poles, each edge once.
static TopoDS_Shape sharpEdges(const TopoDS_Shape& shape) {
  TopTools_IndexedDataMapOfShapeListOfShape map;
  TopExp::MapShapesAndAncestors(shape, TopAbs_EDGE, TopAbs_FACE, map);
  BRep_Builder b;
  TopoDS_Compound c;
  b.MakeCompound(c);
  for (int i = 1; i <= map.Extent(); ++i) {
    const TopoDS_Edge& e = TopoDS::Edge(map.FindKey(i));
    if (BRep_Tool::Degenerated(e)) continue;
    const auto& faces = map.FindFromIndex(i);
    bool seam = false;
    for (const auto& f : faces) seam = seam || BRep_Tool::IsClosed(e, TopoDS::Face(f));
    if (seam) continue;
    // Smooth (tangent) joins are not drawn, as with the face boundaries.
    if (faces.Extent() == 2 &&
        BRep_Tool::Continuity(e, TopoDS::Face(faces.First()), TopoDS::Face(faces.Last())) >= GeomAbs_G1)
      continue;
    b.Add(c, e);
  }
  return c;
}

// Edge colours that read on the canvas: the model edge colour on shaded
// faces; on the bare background of the wireframe styles, a colour that
// stands out from it. Hidden edges sit halfway to the background.
static QColor wireColour(Viewport::Style style) {
  const Theme::Colors& c = themeColors();
  if (style == Viewport::Style::Shaded || style == Viewport::Style::ShadedHidden ||
      style == Viewport::Style::ShadedEdges)
    return c.edges;
  return c.viewTop.lightnessF() < 0.5 ? QColor(214, 220, 228) : c.edges;
}

static QColor hiddenColour(Viewport::Style style) {
  const QColor e = style == Viewport::Style::ShadedHidden ? QColor(150, 156, 166) : wireColour(style);
  const QColor b = style == Viewport::Style::ShadedHidden ? QColor(150, 156, 166) : themeColors().viewTop;
  return QColor::fromRgbF((e.redF() * 0.6 + b.redF() * 0.4), (e.greenF() * 0.6 + b.greenF() * 0.4),
                          (e.blueF() * 0.6 + b.blueF() * 0.4));
}

void Viewport::clearHlr() {
  for (auto& o : hlrObjects_) context_->Remove(o, false);
  hlrObjects_.clear();
  hlrValid_ = false;
}

void Viewport::updateHlr() {
  if (context_.IsNull() || view_.IsNull()) return;
  const Handle(Graphic3d_Camera)& cam = view_->Camera();
  // Perspective views keep the depth-tested overlays (addEdgeOverlays).
  if (!hlrStyle() || !cam->IsOrthographic()) {
    if (!hlrObjects_.empty()) clearHlr();
    return;
  }
  const gp_Dir d = cam->Direction(), up = cam->Up();
  if (hlrValid_ && d.IsEqual(hlrDir_, 1e-9) && up.IsEqual(hlrUp_, 1e-9)) return;
  clearHlr();
  hlrValid_ = true;
  hlrDir_ = d;
  hlrUp_ = up;
  ensureEdgeLayers();
  // The projector looks along the camera; its plane passes through the
  // models, so the flat result lies where the edges are on screen.
  Bnd_Box box;
  std::vector<TopoDS_Shape> shapes;
  for (const auto& b : bodies_) {
    if (hidden_[b.name]) continue;
    const auto ov = overrides_.find(b.name);
    shapes.push_back(ov != overrides_.end() ? ov->second : b.shape);
    BRepBndLib::Add(shapes.back(), box);
  }
  if (shapes.empty() || box.IsVoid()) return;
  double x0, y0, z0, x1, y1, z1;
  box.Get(x0, y0, z0, x1, y1, z1);
  const gp_Pnt centre((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2);
  // HLR gives the lines in the projector's axes, measured from the world
  // origin; they go back onto the plane through the models' centre.
  const gp_Dir toEye = d.Reversed();
  const gp_Ax2 ax(gp::Origin(), toEye, d.Crossed(up));
  const gp_Pnt onPlane = gp::Origin().Translated(gp_Vec(toEye) * gp_Vec(toEye).Dot(gp_Vec(centre.XYZ())));
  gp_Trsf toWorld;
  toWorld.SetTransformation(gp_Ax3(onPlane, toEye, ax.XDirection()));
  toWorld.Invert();
  const bool hidden = style_ == Style::WireframeHidden;
  auto show = [&](const TopoDS_Shape& lines, const QColor& col, Aspect_TypeOfLine type, double width,
                  Graphic3d_ZLayerId layer) {
    if (lines.IsNull()) return;
    // Moved, not copied: the HLR edges are polygons, which a copy drops.
    Handle(AIS_Shape) a = new AIS_Shape(lines.Moved(TopLoc_Location(toWorld)));
    const Handle(Prs3d_Drawer)& dr = a->Attributes();
    dr->SetWireAspect(new Prs3d_LineAspect(qc(col), type, width));
    dr->SetFreeBoundaryAspect(new Prs3d_LineAspect(qc(col), type, width));
    dr->SetUnFreeBoundaryAspect(new Prs3d_LineAspect(qc(col), type, width));
    context_->Display(a, AIS_WireFrame, -1, false);   // never picked: the bodies are
    context_->SetZLayer(a, layer);
    hlrObjects_.push_back(a);
  };
  for (const TopoDS_Shape& shape : shapes) {
    try {
      BRepMesh_IncrementalMesh(shape, 0.01, false, 0.35);
      Handle(HLRBRep_PolyAlgo) algo = new HLRBRep_PolyAlgo(shape);
      algo->Projector(HLRAlgo_Projector(ax));
      algo->Update();
      HLRBRep_PolyHLRToShape out;
      out.Update(algo);
      if (hidden) {
        show(out.HCompound(), hiddenColour(style_), Aspect_TOL_DASH, 1.0, hiddenLayer_);
        show(out.OutLineHCompound(), hiddenColour(style_), Aspect_TOL_DASH, 1.0, hiddenLayer_);
      }
      // Visible lines over the dashes: both layers ignore depth.
      show(out.VCompound(), wireColour(style_), Aspect_TOL_SOLID, 1.2, lineLayer_);
      show(out.OutLineVCompound(), wireColour(style_), Aspect_TOL_SOLID, 1.2, lineLayer_);
    } catch (const Standard_Failure&) {
      // A body HLR cannot take keeps its plain display.
    }
  }
}

void Viewport::addEdgeOverlays(const TopoDS_Shape& shape) {
  const bool hidden = style_ == Style::ShadedHidden || style_ == Style::WireframeHidden;
  const bool edgesOnTop = hidden || style_ == Style::WireframeVisible;
  if (!edgesOnTop) return;
  if (hlrStyle() && view_->Camera()->IsOrthographic()) return;   // updateHlr draws these
  ensureEdgeLayers();
  const TopoDS_Shape edges = sharpEdges(shape);
  auto overlay = [&](const QColor& col, double width, Aspect_TypeOfLine type, Graphic3d_ZLayerId layer) {
    Handle(AIS_Shape) a = new AIS_Shape(edges);
    // Barely transparent: OCCT draws transparent things after all opaque
    // ones (the faces' depth is only complete then), layer by layer.
    Quantity_ColorRGBA rgba(qc(col));
    rgba.SetAlpha(0.99f);
    const Handle(Prs3d_Drawer)& d = a->Attributes();
    auto make = [&] {
      Handle(Prs3d_LineAspect) la = new Prs3d_LineAspect(qc(col), type, width);
      la->Aspect()->SetInteriorColor(rgba);
      return la;
    };
    d->SetWireAspect(make());
    d->SetFreeBoundaryAspect(make());
    d->SetUnFreeBoundaryAspect(make());
    d->SetLineAspect(make());
    if (sectionOn_ && !clip_.IsNull()) a->AddClipPlane(clip_);
    context_->Display(a, AIS_WireFrame, -1, false);   // -1: never picked, the body is
    context_->SetZLayer(a, layer);
    edgeOverlays_.push_back(a);
  };
  if (hidden) overlay(hiddenColour(style_), 1.0, Aspect_TOL_DASH, hiddenLayer_);
  overlay(wireColour(style_), style_ == Style::ShadedHidden ? 1.0 : 1.2, Aspect_TOL_SOLID, edgeLayer_);
}

void Viewport::applyStyle(const Handle(AIS_Shape)& s) {
  const Handle(Prs3d_Drawer)& d = s->Attributes();
  // Visible edges come from the faces' boundaries, or from the overlay
  // layer when hidden edges must be drawn first.
  d->SetFaceBoundaryDraw(style_ == Style::ShadedEdges);
  if (style_ == Style::WireframeHidden || style_ == Style::WireframeVisible) {
    // The faces only hide what lies behind them: drawn but not seen.
    s->SetTransparency(0.995);
  }
  if (style_ == Style::Wireframe) {
    // Every edge in the wire colour, no isolines on the faces.
    d->SetUIsoAspect(new Prs3d_IsoAspect(qc(wireColour(style_)), Aspect_TOL_SOLID, 1.0, 0));
    d->SetVIsoAspect(new Prs3d_IsoAspect(qc(wireColour(style_)), Aspect_TOL_SOLID, 1.0, 0));
    d->SetWireAspect(new Prs3d_LineAspect(qc(wireColour(style_)), Aspect_TOL_SOLID, 1.2));
    d->SetFreeBoundaryAspect(new Prs3d_LineAspect(qc(wireColour(style_)), Aspect_TOL_SOLID, 1.2));
    d->SetUnFreeBoundaryAspect(new Prs3d_LineAspect(qc(wireColour(style_)), Aspect_TOL_SOLID, 1.2));
  }
  d->SetFaceBoundaryUpperContinuity(GeomAbs_C0); // sharp edges only, no seams on round faces
  d->SetFaceBoundaryAspect(new Prs3d_LineAspect(qc(themeColors().edges), Aspect_TOL_SOLID, 1.0));
  context_->SetDisplayMode(s, isWireframe(style_) ? AIS_WireFrame : AIS_Shaded, false);
}

void Viewport::setBodyOverrides(const std::map<std::string, TopoDS_Shape>& shapes) {
  overrides_ = shapes;
  if (!context_.IsNull()) rebuild();
}

// What a body's display object depends on besides its shape: when neither
// changed, rebuild() keeps the object (its triangulation, presentation and
// selection structures) instead of making it again.
std::string Viewport::bodyLook(const doc::Body& b) const {
  std::string k;
  k.reserve(96);
  k += std::to_string(static_cast<int>(style_));
  k += ghosted_ ? 'g' : '-';
  k += dimmed_.count(b.name) ? 'd' : '-';
  if (auto o = opacity_.find(b.name); o != opacity_.end()) k += "o" + std::to_string(o->second);
  if (sectionOn_ && !clip_.IsNull()) k += "c" + std::to_string(reinterpret_cast<std::uintptr_t>(clip_.get()));
  k += "|" + b.color;
  for (const auto& [ref, colour] : b.faceColors) k += "|" + ref + "=" + colour;
  if (auto t = textures_.find(b.name); t != textures_.end() && !t->second.image.isNull())
    k += "t" + std::to_string(t->second.image.cacheKey()) + ":" + std::to_string(t->second.repeat);
  k += "e" + std::to_string(themeColors().edges.rgba()) + "w" + std::to_string(wireColour(style_).rgba());
  return k;
}

void Viewport::rebuild() {
  static const bool profile = std::getenv("TSR_PROFILE") != nullptr;
  const auto started = std::chrono::steady_clock::now();
  // Keep selection by name across rebuilds. Sub-shape picks are dropped, as
  // they were when every object was made anew.
  const QStringList selected = selectedBodies();
  context_->ClearSelected(false);
  for (auto& o : edgeOverlays_) context_->Remove(o, false);
  edgeOverlays_.clear();
  clearHlr();
  texturedShown_ = 0;

  // The objects of bodies gone, or whose shape or look changed, are removed;
  // the rest are kept as they are.
  std::map<std::string, Handle(AIS_Shape)> kept;
  std::map<std::string, std::string> looks;
  for (const auto& b : bodies_) {
    const auto ov = overrides_.find(b.name);
    const TopoDS_Shape& shown = ov != overrides_.end() ? ov->second : b.shape;
    auto it = shapes_.find(b.name);
    auto was = shownLooks_.find(b.name);
    std::string look = bodyLook(b);
    if (it != shapes_.end() && was != shownLooks_.end() && was->second.first.IsEqual(shown) &&
        was->second.second == look && !kept.count(b.name)) {
      kept[b.name] = it->second;
      shapes_.erase(it);
    }
    looks[b.name] = std::move(look);
  }
  for (auto& [name, shape] : shapes_) context_->Remove(shape, false);
  shapes_.clear();
  shownLooks_.clear();

  size_t made = 0;
  for (const auto& b : bodies_) {
    const auto ov = overrides_.find(b.name);
    const TopoDS_Shape shown = ov != overrides_.end() ? ov->second : b.shape;
    Handle(AIS_Shape) s;
    if (auto k = kept.find(b.name); k != kept.end()) {
      s = k->second;
      if (auto t = textures_.find(b.name); t != textures_.end() && !t->second.image.isNull()) ++texturedShown_;
    } else {
      s = makeBodyObject(b, shown);
      ++made;
    }
    shapes_[b.name] = s;
    shownLooks_[b.name] = {shown, looks[b.name]};
    // Under a surface analysis the coloured meshes stand in for the bodies.
    if (!hidden_[b.name] && (analysis_.kind == AnalysisKind::None || analysis_.kind == AnalysisKind::Isocurve)) {
      if (!context_->IsDisplayed(s)) context_->Display(s, isWireframe(style_) ? AIS_WireFrame : AIS_Shaded, 0, false);
      if (selected.contains(QString::fromStdString(b.name))) context_->AddOrRemoveSelected(s, false);
      addEdgeOverlays(shown);
    } else if (context_->IsDisplayed(s)) {
      context_->Erase(s, false);
    }
  }
  updateHlr();
  buildAnalysis();
  applyPickModes();
  rebuildShadow();
  if (!fittedOnce_ && !bodies_.empty()) {
    fittedOnce_ = true;
    fitAll();
  }
  redrawAll();
  if (profile)
    std::fprintf(stderr, "viewport rebuild %.1f ms (%zu bodies, %zu made)\n",
                 std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count(),
                 bodies_.size(), made);
}

// A body's display object: its material, appearance, transparency, section
// clip, style, texture and face colours.
Handle(AIS_Shape) Viewport::makeBodyObject(const doc::Body& b, const TopoDS_Shape& shown) {
  // Bodies with coloured faces draw through AIS_ColoredShape; the rest as before.
  Handle(AIS_ColoredShape) coloured = b.faceColors.empty() ? Handle(AIS_ColoredShape)() : new AIS_ColoredShape(shown);
  Handle(AIS_Shape) s = coloured.IsNull() ? new AIS_Shape(shown) : Handle(AIS_Shape)(coloured);
  s->SetMaterial(bodyMaterial());
  if (!b.color.empty()) {
    // Appearance: the body's own colour and finish.
    Graphic3d_MaterialAspect m;
    if (appearanceMaterial(b.color, m)) s->SetMaterial(m);
  }
  if (ghosted_) s->SetTransparency(0.78);
  else if (dimmed_.count(b.name)) s->SetTransparency(0.7);
  else if (auto o = opacity_.find(b.name); o != opacity_.end() && o->second < 1) s->SetTransparency(1 - o->second);
  if (sectionOn_ && !clip_.IsNull()) s->AddClipPlane(clip_);
  applyStyle(s);
  // A texture: the image over each face (on a white base so its colours stay true).
  if (auto t = textures_.find(b.name); t != textures_.end() && !t->second.image.isNull()) {
    const QImage img = t->second.image.convertToFormat(QImage::Format_RGBA8888);
    Handle(Image_PixMap) pix = new Image_PixMap();
    if (pix->InitTrash(Image_Format_RGBA, img.width(), img.height())) {
      for (int y = 0; y < img.height(); ++y)
        std::memcpy(pix->ChangeRow(y), img.constScanLine(y), static_cast<size_t>(img.width()) * 4);
      Handle(Graphic3d_Texture2D) tex = new Graphic3d_Texture2D(pix);
      tex->EnableModulate();
      tex->EnableRepeat();
      Graphic3d_MaterialAspect white = s->Attributes()->ShadingAspect()->Material();
      white.SetColor(Quantity_NOC_WHITE);
      s->SetMaterial(white);
      s->Attributes()->SetupOwnShadingAspect();
      const Handle(Graphic3d_AspectFillArea3d)& fill = s->Attributes()->ShadingAspect()->Aspect();
      fill->SetTextureMap(tex);
      fill->SetTextureMapOn();
      s->SetTextureRepeatUV(gp_Pnt2d(t->second.repeat, t->second.repeat));
      ++texturedShown_;
    }
  }
  // Appearance on single faces, over the body's own (same finish, edges kept).
  if (!coloured.IsNull())
    for (const auto& [ref, colour] : b.faceColors) {
      Graphic3d_MaterialAspect m;
      if (!appearanceMaterial(colour, m)) continue;
      const Quantity_Color base = m.DiffuseColor();
      try {
        for (const auto& f : kernel::resolveFaces(shown, ref)) {
          Handle(AIS_ColoredDrawer) dr = coloured->CustomAspects(f);
          dr->SetShadingAspect(new Prs3d_ShadingAspect());
          dr->ShadingAspect()->SetMaterial(m);
          dr->ShadingAspect()->SetColor(base);
          dr->SetFaceBoundaryDraw(s->Attributes()->FaceBoundaryDraw());
          if (s->Attributes()->HasOwnFaceBoundaryAspect()) dr->SetFaceBoundaryAspect(s->Attributes()->FaceBoundaryAspect());
        }
      } catch (const std::exception&) {   // the face is not there (a preview changed it)
      }
    }
  return s;
}

void Viewport::setBodyVisible(const QString& name, bool visible) {
  const std::string n = name.toStdString();
  hidden_[n] = !visible;
  auto it = shapes_.find(n);
  if (it == shapes_.end() || context_.IsNull()) return;
  // The edge overlays belong to all bodies: rebuild to keep them in step.
  (void)it;
  rebuild();
}

bool Viewport::isBodyVisible(const QString& name) const {
  auto it = hidden_.find(name.toStdString());
  return it == hidden_.end() || !it->second;
}

void Viewport::fitAll() {
  if (view_.IsNull()) return;
  bool any = false;
  for (const auto& [name, shape] : shapes_) any = any || context_->IsDisplayed(shape);
  if (any) {
    view_->FitAll(0.15, false); // objects with transform persistence (ViewCube) are ignored
    view_->ZFitAll();
  } else {
    view_->SetSize(30.0); // empty design: show about 300 mm of the grid
  }
  redrawAll();
}

// Y up (Preferences): the standard views and the ViewCube as if Y were up,
// and the ground grid in the XZ plane.
V3d_TypeOfOrientation Viewport::oriented(V3d_TypeOfOrientation o) const {
  if (!yUp_) return o;
  switch (o) {
    case V3d_TypeOfOrientation_Zup_Front: return V3d_TypeOfOrientation_Yup_Front;
    case V3d_TypeOfOrientation_Zup_Back: return V3d_TypeOfOrientation_Yup_Back;
    case V3d_TypeOfOrientation_Zup_Top: return V3d_TypeOfOrientation_Yup_Top;
    case V3d_TypeOfOrientation_Zup_Bottom: return V3d_TypeOfOrientation_Yup_Bottom;
    case V3d_TypeOfOrientation_Zup_Left: return V3d_TypeOfOrientation_Yup_Left;
    case V3d_TypeOfOrientation_Zup_Right: return V3d_TypeOfOrientation_Yup_Right;
    case V3d_TypeOfOrientation_Zup_AxoRight: return V3d_TypeOfOrientation_Yup_AxoRight;
    case V3d_TypeOfOrientation_Zup_AxoLeft: return V3d_TypeOfOrientation_Yup_AxoLeft;
    default: return o;
  }
}

void Viewport::setYUp(bool on) {
  if (yUp_ == on) return;
  yUp_ = on;
  if (viewer_.IsNull() || view_.IsNull()) return;
  viewer_->SetPrivilegedPlane(gp_Ax3(gp::Origin(), on ? gp::DY() : gp::DZ(), gp::DX()));
  if (!cube_.IsNull()) {
    cube_->SetYup(on);
    if (!context_.IsNull()) context_->Redisplay(cube_, false);
  }
  rebuildShadow();
  home();
}

void Viewport::home() {
  if (view_.IsNull()) return;
  AbortViewAnimation();
  view_->SetProj(oriented(V3d_TypeOfOrientation_Zup_AxoRight));
  fitAll();
}

void Viewport::viewFrom(V3d_TypeOfOrientation o) {
  if (view_.IsNull()) return;
  AbortViewAnimation();
  view_->SetProj(o);
  fitAll();
}

Viewport::ViewCamera Viewport::camera() const {
  ViewCamera v;
  if (view_.IsNull()) return v;
  const Handle(Graphic3d_Camera)& cam = view_->Camera();
  v.eye = cam->Eye();
  v.target = cam->Center();
  v.up = cam->Up();
  double w = 0, h = 0;
  view_->Size(w, h);
  v.size = w;
  return v;
}

// The familiar tool moves the camera to a named view, not jumps.
static void glide(Viewport& vp, const Handle(V3d_View)& view, const Handle(Graphic3d_Camera)& start,
                  const Handle(Graphic3d_Camera)& end) {
  view->Camera()->Copy(start);
  vp.AbortViewAnimation();
  const Handle(AIS_AnimationCamera)& a = vp.ViewAnimation();
  a->SetView(view);
  a->SetCameraStart(start);
  a->SetCameraEnd(end);
  a->SetOwnDuration(0.4);
  a->StartTimer(0, 1.0, true, false);
}

void Viewport::glideTo(const ViewCamera& v) {
  if (view_.IsNull()) return;
  Handle(Graphic3d_Camera) start = new Graphic3d_Camera(view_->Camera());
  Handle(Graphic3d_Camera) end = new Graphic3d_Camera(view_->Camera());
  end->SetEyeAndCenter(v.eye, v.target);
  end->SetUp(v.up);
  double w = 0, h = 0;
  view_->Size(w, h);
  if (w > 1e-12 && v.size > 1e-12) end->SetScale(start->Scale() * v.size / w);
  glide(*this, view_, start, end);
  updateView();
}

void Viewport::glideTo(V3d_TypeOfOrientation o) {
  if (view_.IsNull()) return;
  Handle(Graphic3d_Camera) start = new Graphic3d_Camera(view_->Camera());
  AbortViewAnimation();
  view_->SetProj(oriented(o));
  bool any = false;
  for (const auto& [name, shape] : shapes_) any = any || context_->IsDisplayed(shape);
  if (any) {
    view_->FitAll(0.15, false);
    view_->ZFitAll();
  } else {
    view_->SetSize(30.0);
  }
  Handle(Graphic3d_Camera) end = new Graphic3d_Camera(view_->Camera());
  glide(*this, view_, start, end);
  updateView();
}

void Viewport::setStyle(Style s) {
  style_ = s;
  if (glReady_) rebuild();
}

void Viewport::setGroundShadow(bool on) {
  if (groundShadow_ == on) return;
  groundShadow_ = on;
  if (glReady_) {
    rebuildShadow();
    redrawAll();
  }
}

// Ground shadow: the visible bodies' outline seen from above (its convex
// hull), laid just under the lowest point, in a few translucent layers that
// grow outward so the edge looks soft. Not pickable.
void Viewport::rebuildShadow() {
  if (context_.IsNull()) return;
  for (auto& o : shadowObjects_) context_->Remove(o, false);
  shadowObjects_.clear();
  if (!groundShadow_) return;
  // The ground's frame: e1, e2 across it, `up` out of it (Z, or Y with Y up).
  const gp_Vec up = yUp_ ? gp_Vec(0, 1, 0) : gp_Vec(0, 0, 1);
  const gp_Vec e1(1, 0, 0), e2 = up.Crossed(e1);   // Z up: (0,1,0); Y up: (0,0,-1)
  std::vector<gp_Pnt> nodes;
  double zMin = 1e300, size = 0;
  for (const auto& b : bodies_) {
    if (hidden_[b.name]) continue;
    BRepMesh_IncrementalMesh(b.shape, 0.05, false, 0.5, false);
    for (TopExp_Explorer fx(b.shape, TopAbs_FACE); fx.More(); fx.Next()) {
      TopLoc_Location loc;
      const Handle(Poly_Triangulation) tri = BRep_Tool::Triangulation(TopoDS::Face(fx.Current()), loc);
      if (tri.IsNull()) continue;
      for (int i = 1; i <= tri->NbNodes(); ++i) {
        const gp_Pnt w = tri->Node(i).Transformed(loc.Transformation());
        // In the ground's frame: (along e1, along e2, height).
        nodes.emplace_back(gp_Vec(w.XYZ()).Dot(e1), gp_Vec(w.XYZ()).Dot(e2), gp_Vec(w.XYZ()).Dot(up));
        zMin = std::min(zMin, nodes.back().Z());
      }
    }
  }
  if (nodes.size() < 3) return;
  // Cast by a light high up behind the viewer's left: each point slides down
  // that way onto the ground (z = the lowest point).
  const gp_Vec light(0.35, 0.45, -1.0);
  std::vector<gp_Pnt2d> pts;
  for (const auto& p : nodes) {
    const double drop = (p.Z() - zMin) / -light.Z();
    pts.emplace_back(p.X() + light.X() * drop, p.Y() + light.Y() * drop);
  }
  std::sort(pts.begin(), pts.end(), [](const gp_Pnt2d& a, const gp_Pnt2d& b) {
    return a.X() < b.X() || (a.X() == b.X() && a.Y() < b.Y());
  });
  auto cross = [](const gp_Pnt2d& o, const gp_Pnt2d& a, const gp_Pnt2d& b) {
    return (a.X() - o.X()) * (b.Y() - o.Y()) - (a.Y() - o.Y()) * (b.X() - o.X());
  };
  std::vector<gp_Pnt2d> hull(2 * pts.size());
  size_t k = 0;
  for (size_t i = 0; i < pts.size(); ++i) {
    while (k >= 2 && cross(hull[k - 2], hull[k - 1], pts[i]) <= 0) --k;
    hull[k++] = pts[i];
  }
  for (size_t i = pts.size() - 1, t = k + 1; i > 0; --i) {
    while (k >= t && cross(hull[k - 2], hull[k - 1], pts[i - 1]) <= 0) --k;
    hull[k++] = pts[i - 1];
  }
  hull.resize(k > 0 ? k - 1 : 0);
  if (hull.size() < 3) return;
  gp_XY centre(0, 0);
  for (const auto& p : hull) centre += p.XY();
  centre /= static_cast<double>(hull.size());
  for (const auto& p : hull) size = std::max(size, (p.XY() - centre).Modulus());
  // Layers: the core darkest, wider ones fainter.
  const double grow[] = {0.0, 0.04, 0.09};
  const float clear[] = {0.62f, 0.78f, 0.88f};
  for (int layer = 0; layer < 3; ++layer) {
    BRepBuilderAPI_MakePolygon poly;
    for (const auto& p : hull) {
      gp_XY d = p.XY() - centre;
      const double len = d.Modulus();
      if (len > 1e-12) d *= (len + size * grow[layer]) / len;
      const double a = centre.X() + d.X(), b = centre.Y() + d.Y(), h = zMin - size * 0.002 * (layer + 1);
      poly.Add(gp_Pnt((e1 * a + e2 * b + up * h).XYZ()));
    }
    poly.Close();
    BRepBuilderAPI_MakeFace face(poly.Wire(), true);
    if (!face.IsDone()) continue;
    Handle(AIS_Shape) s = new AIS_Shape(face.Face());
    s->SetColor(Quantity_NOC_BLACK);
    s->SetTransparency(clear[layer]);
    s->Attributes()->SetFaceBoundaryDraw(false);
    context_->Display(s, AIS_Shaded, -1, false);
    context_->Deactivate(s);
    shadowObjects_.push_back(s);
  }
}

void Viewport::setBodiesGhosted(bool on) {
  if (ghosted_ == on) return;
  ghosted_ = on;
  if (glReady_) rebuild();
}

QStringList Viewport::environmentNames() {
  return {tr("Theme (default)"), tr("Grey Room"), tr("Dark Sky"), tr("White Studio"), tr("Warm Light")};
}

void Viewport::setEnvironment(int index) {
  environment_ = std::clamp(index, 0, static_cast<int>(environmentNames().size()) - 1);
  applyTheme();
}

void Viewport::applyTheme() {
  if (view_.IsNull()) {
    update();
    return;
  }
  const auto& c = themeColors();
  // Backgrounds (top, bottom) and light strengths (key, fill, ambient) per
  // environment; the light colour warms for Warm Light.
  struct Env {
    QColor top, bottom;
    double key, fill, ambient;
    Quantity_Color tint;
  };
  const Env envs[] = {
      {c.viewTop, c.viewBottom, 0.9, 0.45, 0.38, Quantity_Color(Quantity_NOC_WHITE)},
      {QColor(150, 154, 160), QColor(92, 96, 104), 0.85, 0.5, 0.42, Quantity_Color(Quantity_NOC_WHITE)},
      {QColor(18, 24, 40), QColor(52, 62, 84), 1.0, 0.35, 0.25, Quantity_Color(0.85, 0.9, 1.0, Quantity_TOC_sRGB)},
      {QColor(250, 250, 252), QColor(214, 218, 224), 0.75, 0.55, 0.5, Quantity_Color(Quantity_NOC_WHITE)},
      {QColor(255, 226, 190), QColor(150, 108, 80), 0.95, 0.4, 0.35, Quantity_Color(1.0, 0.88, 0.72, Quantity_TOC_sRGB)},
  };
  const Env& e = envs[std::clamp(environment_, 0, 4)];
  view_->SetBgGradientColors(qc(e.top), qc(e.bottom), Aspect_GradientFillMethod_Vertical);
  if (!keyLight_.IsNull()) {
    keyLight_->SetIntensity(static_cast<float>(e.key));
    keyLight_->SetColor(e.tint);
    fillLight_->SetIntensity(static_cast<float>(e.fill));
    ambientLight_->SetIntensity(static_cast<float>(e.ambient));
    viewer_->UpdateLights();
  }
  viewer_->Grid()->SetColors(qc(c.grid), qc(c.gridMajor));
  cube_->SetBoxColor(qc(c.cubeBox));
  cube_->SetTextColor(qc(c.cubeText));
  cube_->SetInnerColor(qc(c.cubeText));
  if (!context_.IsNull() && context_->IsDisplayed(cube_)) context_->Redisplay(cube_, false);
  view_->TriedronErase();
  view_->TriedronDisplay(Aspect_TOTP_LEFT_LOWER, qc(c.overlayText), 0.08, V3d_ZBUFFER);
  redrawAll();
}

void Viewport::setGridVisible(bool visible) {
  grid_ = visible;
  if (viewer_.IsNull()) return;
  if (visible) viewer_->ActivateGrid(Aspect_GT_Rectangular, Aspect_GDM_Lines);
  else viewer_->DeactivateGrid();
  redrawAll();
}

} // namespace tsr::app
