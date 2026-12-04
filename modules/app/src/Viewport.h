#pragma once
// The 3D canvas: an OCCT AIS viewer rendered inside a QOpenGLWidget.
//
// Navigation follows the common CAD convention: middle-drag pans,
// Shift+middle-drag orbits, the wheel zooms about the cursor, left click/drag
// selects, right click opens the context menu. The ViewCube (top right)
// snaps to standard views.
#include <functional>
#include <QVector>
#include <array>
#include "tsr/doc/Document.h"
#include "tsr/sketch/SketchGeometry.h"

#include <AIS_InteractiveContext.hxx>
#include <AIS_Shape.hxx>
#include <AIS_ViewController.hxx>
#include <AIS_ViewCube.hxx>
#include <V3d_View.hxx>
#include <V3d_AmbientLight.hxx>
#include <V3d_DirectionalLight.hxx>
#include <V3d_Viewer.hxx>
#include <Graphic3d_ClipPlane.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopoDS_Face.hxx>
#include <gp.hxx>
#include <gp_Ax1.hxx>
#include <gp_Ax3.hxx>
#include <gp_Pln.hxx>
#include <gp_Lin.hxx>

#include <QOpenGLWidget>
#include <QImage>
#include <QStringList>

#include <map>
#include <set>
#include <optional>
#include <string>
#include <vector>

class QKeyEvent;
class QLabel;
class QLineEdit;
class QMouseEvent;
class QTimer;

namespace tsr::app {

// Takes over the left mouse button and keys while active (sketch editing).
// Middle-button navigation and the wheel keep working.
class ViewInteractor {
public:
  virtual ~ViewInteractor() = default;
  virtual void mousePress(QMouseEvent*) {}
  virtual void mouseMove(QMouseEvent*) {}
  virtual void mouseRelease(QMouseEvent*) {}
  virtual void mouseDoubleClick(QMouseEvent*) {}
  virtual bool keyPress(QKeyEvent*) { return false; }
};

// A finished sketch as shown in the canvas.
struct SketchDisplay {
  std::string name;
  gp_Ax3 frame;
  TopoDS_Shape curves;        // under-defined curves (blue, as in the familiar tool)
  TopoDS_Shape fixedCurves;   // fully defined ones (black; white on the dark theme)
  TopoDS_Shape construction;
  std::vector<sketch::Profile> profiles;
  bool visible = true;
};

// Surface analysis shown instead of the plain bodies (Inspect panel).
enum class AnalysisKind { None, Zebra, Draft, CurvatureMap, Accessibility, MinimumRadius, Isocurve };
struct AnalysisSettings {
  AnalysisKind kind = AnalysisKind::None;
  int stripes = 12;                    // Zebra: stripes per half turn of the normal
  gp_Dir stripeAxis = gp::DZ();        // Zebra: stripes run around this direction
  gp_Dir pull = gp::DZ();              // Draft: pull direction
  double draftAngle = 0.0174532925;    // Draft: required angle (rad)
  double curvatureScale = 1.0;         // Curvature Map: colour scale (cm)
  double minRadius = 0.1;              // Minimum Radius: smallest allowed radius (cm)
  int isoLines = 8;                    // Isocurve: lines each way per face
};

class Viewport : public QOpenGLWidget, public AIS_ViewController {
  Q_OBJECT
public:
  // Environments (Display > Environment): background and light presets.
  // 0 follows the theme; 1 Grey Room, 2 Dark Sky, 3 White Studio, 4 Warm Light.
  static QStringList environmentNames();
  void setEnvironment(int index);
  int environment() const { return environment_; }
  // Plane picking may also pick a body by a curved face ("body:<name>").
  void setBodyPlanePicks(bool on) { bodyPlanePicks_ = on; }
  // Flat faces picked as planes by reference ("face:<body>|<ref>"), so what
  // is built on them follows the face (construction planes).
  void setFacePlaneRefs(bool on) { facePlaneRefs_ = on; }

  // The six visual styles of the familiar tool's Display Settings.
  // ShadedEdges is "Shaded with Visible Edges Only", the default.
  enum class Style { Shaded, ShadedHidden, ShadedEdges, Wireframe, WireframeHidden, WireframeVisible };
  static bool isWireframe(Style s) { return s == Style::Wireframe; }

  explicit Viewport(QWidget* parent = nullptr);
  ~Viewport() override;

  // False when no OpenGL view could be created (e.g. QT_QPA_PLATFORM=offscreen).
  // Everything else keeps working; the canvas then shows a message.
  bool available() const { return glReady_; }
  QString unavailableReason() const { return reason_; }
  // The graphics the 3D view runs on ("NVIDIA GeForce ... | OpenGL 4.6 ..."),
  // once it has started; empty before or when it could not.
  QString glInfo() const { return glInfo_; }

  void setBodies(const std::vector<doc::Body>& bodies);
  // Textured appearances by body name: the image over each face, `repeat`
  // times across. Takes effect with the next setBodies().
  struct Texture {
    QImage image;
    double repeat = 1;
  };
  void setTextures(std::map<std::string, Texture> textures) { textures_ = std::move(textures); }
  // Opacity Control: a body drawn see-through (0..1; 1 solid).
  void setBodyOpacity(const QString& name, double opacity);
  double bodyOpacity(const QString& name) const;
  int texturedBodyCount() const { return texturedShown_; }
  // Canvases: reference images on planes (INSERT > Canvas), see-through and
  // never picked. `frame`: the image's centre, its right and its normal.
  struct CanvasView {
    QString name;
    gp_Ax3 frame;
    double width = 10, height = 10;   // cm
    double opacity = 0.5;
    QImage image;
    bool visible = true;
    // A decal wrapped round a curved face: drawn on the face itself, the image
    // over the part of its (u, v) parameters given by origin and repeat.
    TopoDS_Face wrapFace;
    double uvOrigin[2] = {0, 0}, uvRepeat[2] = {1, 1};
  };
  void setCanvases(std::vector<CanvasView> canvases);
  int wrappedDecalCount() const { return wrappedDecals_; }
  void setBodyVisible(const QString& name, bool visible);
  bool isBodyVisible(const QString& name) const;

  void fitAll();
  void home();
  void viewFrom(V3d_TypeOfOrientation orientation);
  // Named views: the camera as eye, target, up and the width shown (cm), and
  // a smooth move to one (or to a standard view, fitted; home: isometric).
  struct ViewCamera {
    gp_Pnt eye, target;
    gp_Dir up;
    double size = 10;
  };
  ViewCamera camera() const;
  void glideTo(const ViewCamera& v);
  void glideTo(V3d_TypeOfOrientation orientation);
  void setStyle(Style s);
  Style style() const { return style_; }
  void setGridVisible(bool visible);
  void applyTheme();   // background, grid and ViewCube colours

  // Layout grid spacing (cm) and snapping sketch points to it.
  void setGridSpacing(double cm);
  // The grid step in use (cm): with the adaptive grid (the default, as in the
  // familiar tool) a 1-2-5 step that follows the zoom, else the fixed spacing.
  // Grid snapping uses the same step.
  double gridSpacing() const;
  double fixedGridSpacing() const { return gridSpacing_; }
  void setAdaptiveGrid(bool on);
  bool adaptiveGrid() const { return adaptiveGrid_; }
  void setGridSnap(bool on) { gridSnap_ = on; }
  bool gridSnap() const { return gridSnap_; }

  // Navigation (Preferences): mouse scheme, zoom direction, orbit, camera.
  enum class NavPreset { Fusion, SolidWorks, Tinkercad };
  void setNavigation(NavPreset preset, bool reverseZoom, bool constrainedOrbit, bool perspective);
  NavPreset navPreset() const { return navPreset_; }
  bool perspective() const { return perspective_; }

  // What a normal click selects: empty = whole bodies; default faces and edges.
  void setSelectionFilter(const std::vector<TopAbs_ShapeEnum>& types);
  const std::vector<TopAbs_ShapeEnum>& selectionFilter() const { return selectFilter_; }

  QImage capture();   // the canvas as an image
  // Bodies drawn see-through (while a sketch is being edited).
  void setBodiesGhosted(bool on);
  // Bodies outside the active component, shown faded (Activate Component).
  void setDimmedBodies(const std::set<std::string>& names);
  // Hovering a feature in the timeline: what it made or changed, highlighted
  // over everything (a null shape takes it away).
  void showFeatureHighlight(const TopoDS_Shape& s);
  // Create Form's control grid drawn over everything: its points (the
  // selected one orange) and the lines joining them; empty clears it.
  void setControlNet(const std::vector<gp_Pnt>& points, int rows, int cols, bool closedU, int selected);
  // Display > Ground Shadow: a soft shadow on the ground under the bodies.
  void setGroundShadow(bool on);
  // Y up: standard views, the ViewCube and the ground grid as if Y were up.
  void setYUp(bool on);
  bool yUp() const { return yUp_; }
  V3d_TypeOfOrientation oriented(V3d_TypeOfOrientation zUp) const;
  bool groundShadow() const { return groundShadow_; }
  bool gridVisible() const { return grid_; }
  void setOrbitTool(bool on);   // left-drag orbits instead of selecting
  void setPanTool(bool on);     // left-drag pans

  QStringList selectedBodies() const;
  // The body under a canvas point (its shown name), empty if none.
  QString bodyNameAt(const QPointF& pos);
  // Faces, edges and vertices selected (with a selection filter), by body.
  std::vector<std::pair<QString, TopoDS_Shape>> selectedSubShapes() const;
  // Right-click with nothing selected: what is under the cursor becomes the
  // selection (a face, edge or body, as a left click would pick it).
  void selectUnder(const QPointF& pos);
  // Whole bodies selected by name (a click on them in the Browser).
  void selectBodies(const QStringList& names);
  // Selects these bodies and these faces / edges / vertices of bodies (as a
  // click would), replacing the selection. Returns how many were found.
  int selectItems(const QStringList& bodies, const std::vector<std::pair<QString, TopoDS_Shape>>& subs);
  void clearSelection();

  // Window / crossing selection, as in the familiar tool: drag left to right
  // for a window (solid blue box, only what is wholly inside), right to left
  // for a crossing (dashed green box, anything it touches). Shift adds,
  // Ctrl removes. The sketch editor draws the same box.
  void showSelectionBox(const QPointF& from, const QPointF& to);
  void hideSelectionBox();
  // True while a box's picks are being reported: they add, never toggle off.
  bool boxPicking() const { return boxPicking_; }
  // Incremental Move: dragged arrows and the move triad go in steps of
  // `linear` (cm) and `angular` (rad); 0 turns that off.
  void setIncrements(double linear, double angular) {
    linearStep_ = linear;
    angularStep_ = angular;
  }
  double snapIncrement(double value, bool angular) const {
    const double step = angular ? angularStep_ : linearStep_;
    return step > 0 ? std::round(value / step) * step : value;
  }
  // Freeform (lasso) selection instead of the window / crossing box.
  void setFreeformSelect(bool on) {
    freeform_ = on;
    if (on) paint_ = false;
  }
  // Paint selection: a drag adds every face or edge the cursor passes over.
  void setPaintSelect(bool on) {
    paint_ = on;
    if (on) freeform_ = false;
  }
  bool paintSelect() const { return paint_; }
  // Select Through (on by default): box and lasso selection take what lies
  // behind too; off, only what can be seen.
  void setSelectThrough(bool on) { selectThrough_ = on; }
  bool selectThrough() const { return selectThrough_; }
  bool freeformSelect() const { return freeform_; }
  // Selects what lies inside a polygon (widget coordinates), as a lasso drag does.
  void polygonSelect(const QPolygonF& poly, Qt::KeyboardModifiers mods);

  // Sketches and their profiles (closed regions).
  void setSketches(std::vector<SketchDisplay> sketches);
  void setProfilePicking(bool on);   // profiles become clickable (Extrude)
  void setPickedProfiles(const std::string& sketch, const std::vector<int>& indices);
  // Origin planes and flat body faces become clickable (Create Sketch).
  void setPlanePicking(bool on);
  bool planePicking() const { return planePicking_; }
  // While plane picking: the centre of each origin plane's square (tests).
  const std::vector<std::pair<std::string, gp_Pnt>>& planeCentres() const { return planeCentres_; }
  bool planeGridShown() const { return !gridPreview_.IsNull(); }
  // Construction planes (name, frame), drawn as translucent squares; they are
  // clickable while plane picking is on.
  void setConstructionPlanes(const std::vector<std::pair<std::string, gp_Ax3>>& planes);
  // Construction axes (dashed lines) and points (small rings), with names.
  // Saved joint origins: small triads, clicked to fill a joint's origin.
  void setJointOrigins(const std::vector<std::pair<std::string, gp_Ax3>>& origins);
  void setConstructionAxesPoints(const std::vector<std::pair<std::string, gp_Ax1>>& axes,
                                 const std::vector<std::pair<std::string, gp_Pnt>>& points);
  // Parts of bodies become clickable (edges for Fillet, faces for Shell,
  // vertices/edges/faces for Measure); picked ones are highlighted.
  void setSubShapePicking(const std::vector<TopAbs_ShapeEnum>& types);
  // Construction axes and points answer clicks (constructionPicked).
  void setConstructionPicking(bool on);
  void setEdgePicking(bool on) { setSubShapePicking(on ? std::vector<TopAbs_ShapeEnum>{TopAbs_EDGE} : std::vector<TopAbs_ShapeEnum>{}); }
  void setPickedShapes(const std::vector<TopoDS_Shape>& shapes);
  void setPickedEdges(const std::vector<TopoDS_Shape>& edges) { setPickedShapes(edges); }

  // Section analysis: bodies are cut by the plane (the side the normal points
  // to is removed) and the cut faces are filled with a hatch.
  void setSection(bool on, const gp_Pln& plane = gp_Pln());

  // Surface analysis (Zebra, Draft, Curvature Map) replaces the shaded
  // bodies until set back to None; the comb draws along the given edges.
  void setAnalysis(const AnalysisSettings& a);
  const AnalysisSettings& analysis() const { return analysis_; }
  void setCurvatureComb(const std::vector<TopoDS_Shape>& edges, double scale);
  bool sectionOn() const { return sectionOn_; }

  // Measure overlay: a line between two points with a label; none to clear.
  void setMeasureLine(bool on, const gp_Pnt& from = gp_Pnt(), const gp_Pnt& to = gp_Pnt(), const QString& label = QString());
  // A marker with a label at a point (Center of Mass); none to clear.
  void setMarker(bool on, const gp_Pnt& at = gp_Pnt(), const QString& label = QString());
  // The current shape of a displayed body (what the user sees and clicks).
  TopoDS_Shape bodyShape(const QString& name) const;

  // For the sketch editor.
  void setInteractor(ViewInteractor* interactor);
  const Handle(AIS_InteractiveContext)& aisContext() const { return context_; }
  bool planePoint(const QPointF& widgetPos, const gp_Ax3& frame, gp_Pnt& out) const;
  double modelPerPixel() const;   // model length of one logical pixel
  QPointF toWidget(const gp_Pnt& p) const;   // where a 3D point appears in the widget
  // Looks straight at the plane, centred on `center` (default: the plane origin).
  void lookAt(const gp_Ax3& frame, double size = 0, std::optional<gp_Pnt> center = std::nullopt);
  void setGridPlane(const gp_Ax3& frame);   // the layout grid follows the active sketch
  void redraw() { update(); }

  // In-canvas drag arrow (Extrude distance, Fillet radius, Press Pull ...):
  // an arrow at base + dir * value. Press and drag it along dir to change the
  // value; the box beside it shows the value and takes typed values or
  // expressions. `text` is what the box shows when it is not being edited.
  // `which` 1 is a second, independent arrow (the other side of a Two Sides
  // extrude); it reports through secondArrowMoved / secondArrowTyped.
  void setDragArrow(const gp_Pnt& base, const gp_Dir& dir, double value, const QString& text, int which = 0);
  // A rotation ring about `axis` (Revolve): the handle sits `radius` from it,
  // `angle` round from `ref`. Dragging it turns the angle; its box takes values.
  void setDragRing(const gp_Ax1& axis, const gp_Dir& ref, double radius, double angle, const QString& text,
                   int which = 0);
  void clearDragArrow();     // both arrows
  void clearSecondArrow();   // arrow 1 only
  bool dragArrowActive(int which = 0) const { return which >= 0 && which < 2 && arrows_[which].has_value(); }
  double dragArrowValue(int which = 0) const { return dragArrowActive(which) ? arrows_[which]->value : 0.0; }
  std::optional<gp_Dir> dragArrowDirection(int which = 0) const {
    return dragArrowActive(which) ? std::optional<gp_Dir>(arrows_[which]->dir) : std::nullopt;
  }
  QLineEdit* dragArrowBox(int which = 0) const { return which >= 0 && which < 2 ? arrowBoxes_[which] : nullptr; }
  // Tests: as if the arrow were dragged to `value` and released.
  void dragArrowForTest(double value, int which = 0);
  // Where to grab the arrow (widget coordinates), when there is one.
  std::optional<QPointF> dragArrowHandle(int which = 0) const;

  // Move/Copy's triad, as in the familiar tool, at `origin`: handles 0-2 the
  // X / Y / Z arrows, 3-5 the rings about them, 6-8 the squares of the YZ,
  // ZX and XY planes. `values` are x, y, z (cm) and the X / Y / Z angles
  // (rad); `texts` how the box shows each of the six.
  void setTriad(const gp_Pnt& origin, const std::array<double, 6>& values, const QStringList& texts);
  void clearTriad();
  bool triadShown() const { return triad_.has_value(); }
  void setTriadActive(int handle);   // whose value the box shows
  std::optional<QPointF> triadHandle(int handle) const;   // where to grab it (widget coordinates)
  // A short instruction that follows the cursor ("Select sketch profiles or
  // planar faces to extrude"); empty hides it.
  void setCursorHint(const QString& text);
  // Draws these shapes instead of the named bodies (empty: back to normal).
  void setBodyOverrides(const std::map<std::string, TopoDS_Shape>& shapes);
  // The nearest shown body face under a widget position (null if none), and
  // the sketch plane spec of a flat one there (empty if none or curved).
  TopoDS_Face faceAt(const QPointF& pos) const;
  QString sketchPlaneAt(const QPointF& pos) const;
  // The point of a shown body under a widget position (ray cast), if any.
  std::optional<gp_Pnt> pointAt(const QPointF& pos) const;
  QPointF lastPressPos() const { return pressPos_; }
  // Orbit turns the view about this point (Set Orbit Center); none: about
  // the middle of what is shown.
  void setOrbitCentre(const std::optional<gp_Pnt>& p);
  std::optional<gp_Pnt> orbitCentre() const { return orbitCentre_; }
  // Asked first on a plain left click (widget position): true means the
  // click was used and nothing is selected by it.
  void setClickFilter(std::function<bool(const QPointF&)> f) { clickFilter_ = std::move(f); }
  // The line of sight through a point of the canvas (widget coordinates).
  std::optional<gp_Lin> rayAt(QPointF widgetPos) const;
  static QString faceSketchSpec(const TopoDS_Face& face);

signals:
  void profileClicked(const QString& sketch, int index);
  void subShapeClicked(const QString& body, const TopoDS_Shape& shape);
  void planePicked(const QString& spec, const QString& label);
  void bodyClicked(const QString& name);
  void selectionChanged();
  void contextMenuRequested(const QPoint& globalPos);
  void statusMessage(const QString& text);
  void dragArrowMoved(double value);      // while the arrow is dragged
  void groundClicked(const gp_Pnt& at);   // a click on empty canvas: where it meets the ground plane
  void dragArrowReleased(double value);   // mouse released
  void dragArrowTyped(const QString& text);   // Enter in the value box
  // Typing in a value box (each change, before Enter): the panel and the
  // preview follow at once, so OK without Enter keeps what was typed.
  void arrowValueEdited(const QString& text, int which);
  void secondArrowMoved(double value);        // the second arrow, while dragged
  void secondArrowTyped(const QString& text); // Enter in the second value box
  void triadDragged(int handle, const QVector<double>& values);   // all six values, while dragged
  void triadTyped(int handle, const QString& text);                // typing in the triad's box
  void constructionPicked(const QString& spec);   // "axis:Axis1", "point:Point1" or "jointOrigin:JointOrigin1"

protected:
  void initializeGL() override;
  void paintGL() override;
  void paintEvent(QPaintEvent* e) override;
  void mousePressEvent(QMouseEvent* e) override;
  void mouseReleaseEvent(QMouseEvent* e) override;
  void mouseMoveEvent(QMouseEvent* e) override;
  void wheelEvent(QWheelEvent* e) override;
  void mouseDoubleClickEvent(QMouseEvent* e) override;
  void keyPressEvent(QKeyEvent* e) override;
  // Tab goes to the sketch editor (size boxes) instead of moving focus.
  bool focusNextPrevChild(bool next) override;
  void leaveEvent(QEvent* e) override;

  // AIS_ViewController
  void OnSelectionChanged(const Handle(AIS_InteractiveContext)& ctx, const Handle(V3d_View)& view) override;
  void handleViewRedraw(const Handle(AIS_InteractiveContext)& ctx, const Handle(V3d_View)& view) override;
  // Hover: near an edge of the face under the cursor, the edge lights up.
  void handleDynamicHighlight(const Handle(AIS_InteractiveContext)& ctx, const Handle(V3d_View)& view) override;
  Handle(SelectMgr_EntityOwner) frontEdgeOwner() const;
  void handleOrbitRotation(const Handle(V3d_View)& view, const gp_Pnt& pnt, bool lockZUp) override;

private:
  int environment_ = 0;
  bool bodyPlanePicks_ = false;
  bool facePlaneRefs_ = false;
  Handle(V3d_DirectionalLight) keyLight_, fillLight_;
  Handle(V3d_AmbientLight) ambientLight_;

  void bindLeftButton();
  void rebuild();
  void rebuildSketches();
  void applyPickModes();
  bool handlePickSelection();   // profile / plane clicks; true if consumed
  Aspect_VKeyMouse aisButtons(Qt::MouseButtons b) const;
  void applyStyle(const Handle(AIS_Shape)& s);
  static Graphic3d_MaterialAspect bodyMaterial();
  static bool appearanceMaterial(const std::string& spec, Graphic3d_MaterialAspect& m);
  Graphic3d_Vec2i toPixels(const QPointF& p) const;
  Aspect_Drawable nativeDrawable();
  void updateView() { update(); }
  // After a programmatic camera or grid change: the main layers must be
  // re-rendered, not just the immediate layer.
  void redrawAll() {
    if (!view_.IsNull()) view_->Invalidate();
    update();
  }

  Handle(V3d_Viewer) viewer_;
  Handle(V3d_View) view_;
  Handle(AIS_InteractiveContext) context_;
  Handle(AIS_ViewCube) cube_;

  std::vector<doc::Body> bodies_;
  std::map<std::string, Texture> textures_;
  std::map<std::string, double> opacity_;
  std::set<std::string> dimmed_;
  int wrappedDecals_ = 0;
  int texturedShown_ = 0;
  std::vector<CanvasView> canvases_;
  std::vector<Handle(AIS_InteractiveObject)> canvasObjects_;
  void showCanvases();
  std::map<std::string, Handle(AIS_Shape)> shapes_;
  // What each object in shapes_ was made from: the shape and bodyLook().
  std::map<std::string, std::pair<TopoDS_Shape, std::string>> shownLooks_;
  std::string bodyLook(const doc::Body& b) const;
  Handle(AIS_Shape) makeBodyObject(const doc::Body& b, const TopoDS_Shape& shown);
  std::map<std::string, bool> hidden_;
  std::map<std::string, TopoDS_Shape> overrides_;

  Style style_ = Style::ShadedEdges;
  // Edge overlays for the hidden-edge styles: dashed hidden edges drawn
  // through the bodies, then the visible edges again on top of them.
  std::vector<Handle(AIS_Shape)> edgeOverlays_;
  Graphic3d_ZLayerId hiddenLayer_ = Graphic3d_ZLayerId_UNKNOWN, edgeLayer_ = Graphic3d_ZLayerId_UNKNOWN,
                     lineLayer_ = Graphic3d_ZLayerId_UNKNOWN;
  void ensureEdgeLayers();
  void addEdgeOverlays(const TopoDS_Shape& shape);
  // Wireframe with Hidden / Visible Edges Only: hidden-line removal for the
  // current view direction, redone when the view turns.
  std::vector<Handle(AIS_Shape)> hlrObjects_;
  bool hlrValid_ = false;
  gp_Dir hlrDir_, hlrUp_;
  bool hlrStyle() const { return style_ == Style::WireframeHidden || style_ == Style::WireframeVisible; }
  void clearHlr();
  void updateHlr();
  bool grid_ = true;
  struct ProfileObject {
    Handle(AIS_Shape) shape;
    std::string sketch;
    int index = 0;
  };
  std::vector<SketchDisplay> sketches_;
  std::vector<Handle(AIS_Shape)> sketchCurves_;
  std::vector<ProfileObject> profileObjects_;
  std::vector<std::pair<Handle(AIS_InteractiveObject), std::string>> planeObjects_;
  std::vector<std::pair<std::string, gp_Pnt>> planeCentres_;
  std::vector<std::pair<std::string, gp_Ax3>> constructionPlanes_;
  // Picking a sketch plane: a light grid on the plane under the cursor.
  Handle(AIS_Shape) gridPreview_;
  std::string gridPreviewKey_;
  void updatePlaneGridPreview(const QPointF& pos);
  void showPlaneGrid(const std::string& key, const gp_Ax3& frame, const gp_Pnt& centre, double size);
  void clearPlaneGrid();
  std::vector<std::pair<std::string, gp_Ax1>> constructionAxes_;
  std::vector<std::pair<std::string, gp_Pnt>> constructionPoints_;
  std::vector<std::pair<std::string, gp_Ax3>> jointOrigins_;
  std::vector<std::pair<Handle(AIS_InteractiveObject), std::string>> constructionObjects_;
  // Construction axes and points ("axis:Axis1", "point:Point1"), clickable
  // while a command takes one.
  std::vector<std::pair<Handle(AIS_InteractiveObject), std::string>> constructionPicks_;
  bool constructionPicking_ = false;
  void rebuildConstruction();
  bool profilePicking_ = false;
  std::function<bool(const QPointF&)> clickFilter_;
  std::vector<TopAbs_ShapeEnum> pickTypes_;
  bool sectionOn_ = false;
  Handle(Graphic3d_ClipPlane) clip_;
  std::vector<Handle(AIS_InteractiveObject)> measureObjects_;
  std::vector<Handle(AIS_InteractiveObject)> markerObjects_;
  AnalysisSettings analysis_;
  std::vector<Handle(AIS_InteractiveObject)> analysisObjects_;
  std::vector<Handle(AIS_InteractiveObject)> combObjects_;
  void buildAnalysis();
  void clearAnalysisObjects();
  bool ghosted_ = false;
  std::vector<Handle(AIS_Shape)> pickedObjects_;
  bool planePicking_ = false;
  std::string pickedSketch_;
  std::vector<int> pickedProfiles_;
  ViewInteractor* interactor_ = nullptr;

  double gridSpacing_ = 1.0;
  bool adaptiveGrid_ = true;
  double appliedGridStep_ = 0;   // what the viewer's grid shows now
  void updateGridStep();
  bool gridSnap_ = false;
  NavPreset navPreset_ = NavPreset::Fusion;
  bool reverseZoom_ = false;
  bool perspective_ = false;
  // As in the familiar tool, a click picks the face or edge under the cursor
  // (empty: whole bodies, the Select Bodies filter).
  std::vector<TopAbs_ShapeEnum> selectFilter_{TopAbs_FACE, TopAbs_EDGE};
  void bindNavigation();

  bool orbitTool_ = false;
  std::optional<gp_Pnt> orbitCentre_;
  Handle(AIS_Shape) orbitMark_;
  bool panTool_ = false;
  // The left button in the default select mode is handled here (click and
  // window / crossing box), not by the view controller.
  bool ownsLeftButton() const { return !interactor_ && !orbitTool_ && !panTool_ && !cubeDrag_; }
  // Dragging the ViewCube orbits, as in the familiar tool; a click on it
  // (face, edge or corner) still turns the view to that side.
  bool cubePress_ = false, cubeDrag_ = false;
  bool onViewCube(const QPointF& pos);
  void clickSelect(const QPointF& pos, Qt::KeyboardModifiers mods);
  void boxSelect(const QPointF& from, const QPointF& to, Qt::KeyboardModifiers mods);
  void afterAreaSelect(AIS_SelectionScheme scheme);
  QWidget* selectionBox_ = nullptr;
  QTimer* hoverTimer_ = nullptr;   // a short rest over a body shows its name
  QPointF hoverPos_;
  bool leftDown_ = false;
  bool boxDrag_ = false;
  bool boxPicking_ = false;
  bool groundShadow_ = false;
  bool yUp_ = false;
  std::vector<Handle(AIS_InteractiveObject)> shadowObjects_;
  void rebuildShadow();
  bool freeform_ = false;
  QPolygonF lasso_;
  double linearStep_ = 0, angularStep_ = 0;   // Incremental Move (0: off)
  bool paint_ = false;
  bool selectThrough_ = true;
  bool visibleOnScreen(const TopoDS_Shape& s);
  void paintAt(const QPointF& pos);
  bool glReady_ = false;
  bool fittedOnce_ = false;
  QString reason_;
  QString glInfo_;
  QPointF pressPos_;
  struct PendingLook {
    gp_Ax3 frame;
    double size;
    std::optional<gp_Pnt> center;
  };
  std::optional<PendingLook> pendingLook_;   // lookAt before GL was ready

  struct DragArrow {
    gp_Pnt base;
    gp_Dir dir;
    double value = 0;
    // A rotation ring (Revolve): base = a point on the axis, dir = the axis,
    // ref = where the angle starts (across the axis), radius = the ring's;
    // value is the angle (rad).
    bool ring = false;
    gp_Dir ref = gp_Dir(1, 0, 0);
    double radius = 0;
    gp_Pnt handle() const;
  };
  struct Triad {
    gp_Pnt origin;
    std::array<double, 6> values{};
    QStringList texts;
  };
  std::optional<Triad> triad_;
  int triadDrag_ = -1, triadHover_ = -1, triadActive_ = 0;
  gp_Pnt triadDragOrigin_;
  std::pair<double, double> triadGrab_{0, 0};
  double triadLastAngle_ = 0;
  std::array<double, 6> triadStart_{};
  std::vector<Handle(AIS_InteractiveObject)> triadObjects_;
  QLineEdit* triadBox_ = nullptr;
  void rebuildTriad();
  void placeTriadBox();
  gp_Pnt triadPoint(int handle) const;
  int triadAt(const QPointF& pos) const;
  std::optional<gp_Pnt> rayOnPlane(const QPointF& pos, const gp_Pnt& p0, const gp_Dir& n) const;
  std::optional<std::pair<double, double>> triadReading(int handle, const QPointF& pos) const;
  bool triadMousePress(QMouseEvent* e);
  bool triadMouseMove(QMouseEvent* e);
  bool triadMouseRelease(QMouseEvent* e);

  std::optional<DragArrow> arrows_[2];   // 0: main arrow, 1: second side
  int arrowDragging_ = -1;                // index of the arrow being dragged
  int arrowHover_ = -1;
  double arrowGrab_ = 0;   // value minus the cursor's position along the arrow at press
  std::vector<Handle(AIS_InteractiveObject)> arrowObjects_[2];
  QLineEdit* arrowBoxes_[2] = {nullptr, nullptr};
  bool anyArrow() const { return arrows_[0].has_value() || arrows_[1].has_value(); }
  void rebuildArrow(int which);
  void rebuildArrows();
  void placeArrowBoxes();
  // Focus the first arrow's value box with its text selected.
  void selectArrowValue();
  void clearArrow(int which);
  void emitArrow(int which, double value, bool released);
  int arrowAt(const QPointF& pos) const;   // the arrow under the cursor, or -1
  std::optional<double> arrowParam(int which, const QPointF& pos) const;
  bool arrowMousePress(QMouseEvent* e);
  bool arrowMouseMove(QMouseEvent* e);
  bool arrowMouseRelease(QMouseEvent* e);
  QLabel* pickHint_ = nullptr;   // "Select a plane or planar face" beside the cursor
  QString cursorHint_;
  // While picking edges/faces/vertices: a bold highlight of the one under the cursor.
  Handle(AIS_InteractiveObject) hoverObject_;
  TopoDS_Shape hoverShape_;
  // With no command running: the edge / vertex under the cursor and the ones
  // selected, drawn thick over everything (the view's own highlight is thin).
  void showIdleHover(const TopoDS_Shape& s);
  // Double-click on an edge: the loop of edges round the face it bounds.
  bool selectEdgeLoop(const QPointF& pos);
  // Click and hold: a list of everything under the cursor (Select Other).
  void showSelectOther(const QPointF& pos);
  QTimer* holdTimer_ = nullptr;
  void refreshSelectionOverlay();
  Handle(AIS_InteractiveObject) idleHover_;
  Handle(AIS_InteractiveObject) featureHover_;
  std::vector<Handle(AIS_InteractiveObject)> controlNet_;
  TopoDS_Shape idleHoverShape_;
  std::vector<Handle(AIS_InteractiveObject)> selectionOverlay_;
  void updateHoverHighlight(const QPointF& pos);
  void clearHoverHighlight();
};

} // namespace tsr::app
