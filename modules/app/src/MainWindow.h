#pragma once
#include "tsr/api/PythonHost.h"
#include "tsr/doc/Session.h"

#include <QDialog>
#include <QMainWindow>
#include <nlohmann/json.hpp>
#include <gp_Pnt.hxx>
#include <array>
#include <QUuid>
#include <QMap>
#include <QPointF>
#include <QVector>
#include <QSet>
#include <QTimer>
#include <QPointer>

#include <TopAbs_ShapeEnum.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shape.hxx>
#include <gp_Ax3.hxx>
#include <gp_Pln.hxx>

#include "tsr/core/Units.h"

#include <functional>

#include <map>
#include <memory>
#include <optional>
#include <set>
#include <vector>

class QTabWidget;
class QTreeWidget;
class QScrollArea;
class QTreeWidgetItem;
class QMenu;
class QFrame;
class QListWidget;
class QToolButton;
class QAction;
class QLineEdit;
class QWidget;
class QShortcut;
class QAbstractButton;
class QDialog;
class QLabel;

class QFileSystemWatcher;
namespace tsr::app {
class TimelineBar;
class PrimitiveDrawer;

// Move/Copy's inputs in triad order: the X / Y / Z distances and angles.
extern const char* const kMoveInputs[6];

class CommandDialog;

class DrawingWindow;
class ParametersDialog;
class SketchEditor;
class SketchPalette;
class MarkingMenu;
class Viewport;

// Layout (familiar to users of mainstream parametric CAD):
//   top     application bar (file, save, undo/redo, command search) and the
//           ribbon: workspace selector, tabs, panels of commands
//   left    browser: document settings, origin, bodies (visibility), parameters
//   centre  3D viewport with ViewCube and a navigation bar
//   bottom  timeline of features; double-click to edit, right-click for more
class MainWindow : public QMainWindow {
  Q_OBJECT
public:
  MainWindow(doc::Session& session, api::PythonHost& python, QWidget* parent = nullptr);
  ~MainWindow() override;

  // Opens the generated dialog for a command (non-modal). Returns it so
  // scripted GUI tests can drive it; nullptr if it cannot start.
  CommandDialog* startCommand(const QString& commandId);
  // Opens the dialog to edit an existing feature from the timeline.
  CommandDialog* editFeature(int featureId);

  // Sketch mode. beginSketch() asks for a plane in the canvas; startSketch()
  // starts on a given plane spec ("XY", "custom:..."); editSketch() reopens a
  // sketch feature. Finish commits one undo step.
  void beginSketch();
  SketchEditor* startSketch(const QString& planeSpec);
  SketchEditor* editSketch(int featureId);
  bool finishSketch();
  void cancelSketch();

  // Modify > Change Parameters (non-modal; reuses an open one).
  ParametersDialog* showParameters();
  SketchEditor* sketchEditor() const { return editor_; }
  // A face / edge clicked in the canvas, as the viewport reports it (tests).
  void clickSubShapeForTest(const QString& body, const TopoDS_Shape& s) { onEdgeClicked(body, s); }
  SketchPalette* sketchPalette() const;
  // The right-click marking menu (also for tests).
  MarkingMenu* openMarkingMenu(const QPoint& globalPos);
  // Section Analysis (tests): the panel, and picking a plane as a click would.
  QDialog* sectionPanel() const { return sectionPanel_; }
  void openSectionAnalysis() { openSection(); }
  bool sectionActive() const { return section_.active; }
  double sectionOffset() const { return section_.offset; }
  double sectionAngle() const { return section_.angle; }

  QTabWidget* ribbon() const { return ribbon_; }
  QTreeWidget* browser() const { return browser_; }
  // For tests: the Selection Filters menu, and Copy / Paste New of a component.
  QMenu* selectionFiltersForTest() { return selectionFilterMenu(this); }
  bool componentPriority() const { return componentPriority_; }
  QString pasteNewForTest(const QString& component) {
    componentClipboard_ = component;
    return pasteNewComponent();
  }
  CommandDialog* activeCommandForTest() const;
  TimelineBar* timeline() const { return timeline_; }
  // V: shows or hides the selected bodies, else the Browser's current item.
  void toggleSelectedVisibility();
  Viewport* viewport() const { return viewport_; }

signals:
  void combEdgesChanged();
  void sectionPlanePicked(const QString& spec, const QString& label);
  void sectionArrowMoved(double value);
  void sectionRingMoved(double angle);   // the Section Analysis ring dragged (rad)

protected:
  void closeEvent(QCloseEvent* e) override;
  bool eventFilter(QObject* watched, QEvent* e) override;

private:
  void buildAppBar();
  void buildRibbon();
  QWidget* ribbonPage(QWidget* page);
  void fitRibbon(QScrollArea* scroll);   // wraps a ribbon tab so it scrolls when the window is narrow
  void buildNavBar();
  void buildShortcuts();
  CommandDialog* showDialog(std::unique_ptr<CommandSession> cmd);
  void placeDialog(QWidget* dlg);
  void refresh();
  void refreshBrowser(const QString& docName);
  // Browser > Named Views: the standard views and the design's own.
  bool componentPriority_ = false;   // Selection Filters > Components: a click takes the whole component
  QString componentClipboard_;       // the component copied in the Browser (Paste New)
  bool componentColors_ = false;   // Inspect > Display Component Colors
  QMap<QString, bool> isolated_;
  QString calibratingCanvas_;          // Calibrate: the canvas waiting for clicks
  QVector<QPointF> calibrationClicks_;
  bool calibrationClick(const QPointF& widgetPos);   // Isolate: every body's visibility before it (empty: not isolated)
public:
  void isolateBody(const QString& body);   // empty: Unisolate
  // Selection Sets: the selection kept under a name (empty: done, else why
  // not), and a set selected again (how many items were found).
  QString createSelectionSet();   // in a sketch: its selected curves
  QString addSelectionSet(const nlohmann::json& items);
  // 3D Sketch: the move triad on the one selected point; dragging it (the
  // six triad values: x, y, z moves in cm, then angles, which do nothing)
  // moves the point in space.
  void updateSketchTriad();
  void sketchTriadDrag(const QVector<double>& values);
  int selectSelectionSet(const QString& name);
  // What a selection set holds now: whole bodies (a component's: its bodies
  // as they are now) and faces / edges / vertices.
  std::pair<QStringList, std::vector<std::pair<QString, TopoDS_Shape>>> selectionSetItems(const QString& name) const;
private:
  bool namedViewsOpen_ = false;
  void goToNamedView(const QString& name);
  void newNamedView();
  void refreshTimeline();
  void showContextMenu(const QPoint& globalPos);
  void showTimelineMenu(int index, const QPoint& globalPos);
  void focusSearch();
  void styleNavBar();
  // Tools (MainWindowTools.cpp)
  void buildUiCommands();
  void setSelectionFilter(const std::vector<TopAbs_ShapeEnum>& types);
  void chooseUnits(const QPoint& globalPos);
  void exportDesign();
public:
  // A feature value as a configuration cell shows it ("<id>:<input>" -> "10 mm").
  std::string featureValueText(const std::string& target) const;
  // File > New Drawing from Design: a new drawing (Drawing1, Drawing2 ...)
  // kept with the design; with a name, that drawing opened again.
  DrawingWindow* openDrawing(const QString& name = {});
  // The design's drawings: (name, state) in order.
  std::vector<std::pair<QString, QString>> drawings() const;
  QString setDrawings(const std::vector<std::pair<QString, QString>>& all);
  void keepDrawing(const QString& name, const QString& state);
  // Hidden bodies and canvases: kept with the design when it is saved, and
  // shown that way again when it is opened.
  void keepViewState();
  void applyViewState();
  // Copy / paste bodies (Ctrl+C / Ctrl+V); empty on success, else why not.
  // A primitive being made: placed on a body's face at `at` (and joined to it).
  void placePrimitive(const QString& body, const gp_Pnt& at);
  bool drawingPrimitive() const;   // a primitive's base is being drawn in the canvas
  // A plane (origin, construction, "face:" reference) clicked at a canvas
  // point while a primitive is open: drawn there.
  void placePrimitiveOn(const QString& planeSpec, const QPointF& canvasPos);
  static bool isPrimitiveCommand(const QString& commandId);
  bool isPreviewBody(const std::string& name) const;   // made by the open command's preview
  // The S toolbox (MainWindowToolbox.cpp): search, pinned and recent commands.
  QWidget* showToolbox();
  void updateSelectionReadout();   // the status bar's measurement of the selection
  QString selectionReadout() const;
  // Version history (MainWindowVersions.cpp). A null note asks for one.
  bool saveVersion(const QString& note = QString());
  QDialog* showVersions();
  // A component's bodies saved as a design of their own (empty: done, else why not).
  QString saveComponentAs(const QString& component, const QString& path);
  struct Tool {
    QString name, icon, shortcut;
    std::function<void()> run;
  };
  std::vector<Tool> allTools();
  // Pin to Toolbar: whether a tool's button shows on the ribbon.
  bool ribbonPinned(const QString& id) const;
  bool ribbonPinned(const QString& id, bool fallback) const;
  void setRibbonPinned(const QString& id, bool on);
  QStringList toolboxPinned() const;
  void setToolboxPinned(const QStringList& names);
  void noteToolUsed(const QString& name);
  QString copyBodies(QStringList names);
  QString pasteBodies();
  QString pasteNewComponent();   // Browser > Paste New: the copied component again, on its own
  void addActivateRadio(QTreeWidgetItem* item, const QString& component, bool isActive);
  QMenu* selectionFilterMenu(QWidget* parent);   // Select > Selection Filters: check items
  // A body's physical properties in a window of their own (Browser: right-click, Properties).
  QDialog* showBodyProperties(const QString& body);
  // The feature that last changed a body, selected in the timeline; its id (0: none).
  int findInTimeline(const QString& body);
private:
  void print3d();
  void insertFile();
  void captureImage();
  void applyPreferences();
  void showPreferences();
  void gridSettings();
  void openMeasure();
  void measurePick(const TopoDS_Shape& s);
  void updateMeasure();
  void openSection();
  void applySection();
  gp_Pln sectionPlane() const;
  void showCenterOfMass();
  void driveJoints();
public:
  QDialog* openConfigurations();   // CONFIGURE > Configurations
  QDialog* openMotionLink();       // ASSEMBLE > Motion Link
  QDialog* openMotionStudy();      // ASSEMBLE > Motion Study
  QDialog* openContactSets();      // ASSEMBLE > Contact Sets
  void insertCanvas();             // INSERT > Canvas
  void insertDecal();              // INSERT > Decal (a flat face selected first)
  // Insert into this design: another .tsr design's bodies as a component;
  // empty on success, else why not.
  QString insertDesign(const QString& path);
  // An Insert feature read again from its file; empty on success, else why not.
  QString updateInsertFromFile(int featureId);
  // An inserted file changed on disk: the Inserts from it are read again
  // (Preferences: on by default) or flagged. Returns the features updated.
  int insertFileChanged(const QString& path);
  // A decal (image) on a flat face; empty on success, else why not.
  // On a curved face the decal wraps round it, centred on `at` (else the
  // middle of the face's parameters).
  QString addDecal(const TopoDS_Face& face, const QByteArray& image, std::optional<gp_Pnt> at = std::nullopt);
  // A decal's frame on its face as the body is now (nothing if the face is gone).
  std::optional<gp_Ax3> decalFrame(const std::string& faceRef) const;
  struct DecalWrap {
    TopoDS_Face face;
    double origin[2] = {0, 0}, repeat[2] = {1, 1};
  };
  // A decal on a curved face: where its image goes in the face's parameters
  // (nothing for a flat face, or one that is gone).
  std::optional<DecalWrap> decalWrap(const std::string& faceRef, double x, double y, double width, double height) const;
  void editCanvas(const QString& name);
  // Canvas calibration (from Edit Canvas): scales the canvas about `a` so `a`
  // and `b` (its plane's coordinates, cm) are `realCm` apart; empty or why not.
  QString calibrateCanvas(const QString& name, QPointF a, QPointF b, double realCm);
  // Autosave every few minutes (Preferences); offerRecovery: ask about copies
  // left by a Tessera that did not close.
  void enableAutosave(bool offer);
  void autosaveNow();
  static QString recoveryDir();
private:
public:
  // Inspect > Zebra / Draft / Curvature Map / Curvature Comb (0..3).
  QDialog* openAnalysis(int kind);
  QDialog* analysisPanel() const { return analysisPanel_; }
private:
  void checkInterference();
  Unit lengthUnit() const;
  QString formatLength(double cm) const;
  void rememberViewBeforeSketch();
  void enterSketchMode();
  void exitSketchMode();
  QWidget* buildSketchTab();
  void syncSketchTools();
  void syncConstraintButtons();
  void updateProfilePicking();
  // Pre-selection, as in the familiar tool: what is selected before a command
  // starts (profiles, faces, edges, bodies) goes into it.
  void clearPreSelection();
  void applyPreSelection(CommandDialog* dlg, const QString& sketch, const QStringList& profiles,
                         const std::vector<std::pair<QString, TopoDS_Shape>>& subs, const QStringList& bodies);
  std::optional<std::array<double, 6>> viewBeforeSketch_;   // the view when the sketch was opened: towards the eye, up
  QString preSketch_;          // profiles clicked with no command running
  QStringList preProfiles_;    // their inside points "x,y" (sketch cm)
  bool skipAutoProfile_ = false;
  void onProfileClicked(const QString& sketch, int index);
  // Revolve with Axis set to Sketch line: a click on a line of the sketch
  // makes it the axis. True when the click was used.
  bool pickAxisLine(const QPointF& widgetPos);
  void onEdgeClicked(const QString& body, const TopoDS_Shape& edge);
  void updateEdgePicking();
  // In-canvas drag arrow for the open panel (MainWindowArrow.cpp).
  void updateDragArrow();
  void attachArrowCompleters();
  void showBrowserMenu(const QPoint& pos);
  // Timeline drops and the history marker dragged (live) or played.
  void applyTimelineMove(const QList<int>& indices, int slot);
  void timelineHover(int featureId);
  void setTimelinePlaying(bool on);
  // Primitives drawn in the canvas (MainWindowPrimitive.cpp).
  void startPrimitiveDraw(const gp_Ax3& frame, double u0, double v0);
  void placeOnPlane(const QString& spec, const gp_Ax3& frame, const gp_Pnt& at);
  void endPrimitiveDraw();
  std::shared_ptr<PrimitiveDrawer> drawer_;
  QTimer* playTimer_ = nullptr;
  QPointer<QWidget> toolbox_;
  QPointer<QDialog> versions_;
  QLabel* readoutLabel_ = nullptr;
  // Hole, On Face: a placed hole dragged across its face (MainWindowPrimitive.cpp).
  double sweepLength_ = 1;   // Sweep's drag arrow: the path's length
  bool holeDrag(QEvent* e);
  std::optional<gp_Pnt> circleCentreNear(const TopoDS_Shape& shape, const QPointF& pos, const gp_Ax3* plane = nullptr) const;
  // Edit Form: the open Create Form panel's control grid, a point picked,
  // and moved with the triad (MainWindowPrimitive.cpp).
  bool formOpen() const;
  void refreshFormNet();
  bool formPick(QEvent* e);
  void formTriadDrag(const QVector<double>& values);
  std::vector<gp_Pnt> formNet_;
  std::vector<kernel::Vec3> formLocal_;
  gp_Ax3 formFrame_;
  int formRows_ = 0, formCols_ = 0, formSelected_ = -1;
  bool formClosed_ = false, formPinched_ = false;
  gp_Pnt formTriadStart_;
  std::array<double, 6> formTriadValues_{};
  int holeDragIndex_ = -1;
  gp_Ax3 holeDragPlane_;
  QStringList recentTools_;   // the toolbox's recent commands, latest first
  QToolButton* playButton_ = nullptr;
  std::optional<gp_Pnt> patternCentre();
  std::map<QString, gp_Pnt> patternCentres_;   // per feature name, while a pattern is open
  void onDragArrow(double value);
  QString arrowInput_;
  QString arrowInput2_;   // the second arrow's input (Two Sides extrude)
  std::vector<std::string> bodiesBeforeCommand_;   // real bodies when the open panel started
  // Each body as it was before the open command (for an edited feature: before
  // that feature). Edge and face picks are made on these, never on the preview.
  std::map<std::string, TopoDS_Shape> shapesBeforeCommand_;
  std::map<std::string, std::pair<TopoDS_Shape, double>> bodyVolumes_;   // Browser tooltips: shape and its volume (mm³)
  int editingFeature_ = -1;
  TopoDS_Shape originalShape(const QString& body) const;
  TopoDS_Shape toOriginal(const QString& body, const TopoDS_Shape& picked) const;
  void syncPickedShapes();                   // highlight = what the panel holds
  void setShowOriginal(bool on);             // Ctrl held: the bodies without the preview
  bool ctrlFilter(QEvent* e);
  bool showingOriginal_ = false;
  std::vector<TopoDS_Shape> pickedFaces() const;   // the Real input the arrow drives, empty when none
  bool sketchVisible(const std::string& name) const;
  std::set<std::string> usedSketches() const;
  mutable std::optional<std::set<std::string>> usedSketchesNow_;
  std::map<std::string, std::pair<size_t, bool>> sketchLocked_;   // Browser lock icons: sketch data hash, fully defined
  struct UsedSketchesScope {
    explicit UsedSketchesScope(const MainWindow& w);
    ~UsedSketchesScope();
    UsedSketchesScope(const UsedSketchesScope&) = delete;
    UsedSketchesScope& operator=(const UsedSketchesScope&) = delete;
    const MainWindow& w_;
    bool outer_;
  };
  bool maybeSave();
  bool saveAs();
  bool saveTo(const QString& path);
  void openFile();
  void openPath(const QString& path);
  void noteRecent(const QString& path);
  void fillRecentMenu(QMenu* menu);
  void saveSketchDxf(const QString& sketchName);
  void insertDxf(bool svg = false);
  std::vector<std::string> lookTargets() const;
  void editAppearance();
  // The Appearance panel: Apply To Bodies or Faces; the swatch picked paints
  // what is clicked (and the selection when it is picked).
  void paintBody(const QString& body);
  void paintFace(const QString& body, const TopoDS_Shape& face);
  void editMaterial();
  void runScript();

  doc::Session& session_;
  api::PythonHost& python_;
  int listener_ = 0;
  QTabWidget* ribbon_ = nullptr;
  QTreeWidget* browser_ = nullptr;
  TimelineBar* timeline_ = nullptr;
  QSet<QString> expandedGroups_;
  QSet<QString> hiddenCanvases_;
  QTimer* autosave_ = nullptr;
  QString recoveryFile_;
  void removeRecovery();
  void offerRecovery();   // canvases hidden in the Browser (view state)   // timeline groups shown open (view state only)
  Viewport* viewport_ = nullptr;
  QWidget* navBar_ = nullptr;
  QLineEdit* search_ = nullptr;
  QAction* undo_ = nullptr;
  QAction* redo_ = nullptr;
  QPointer<CommandDialog> active_;
  QPointer<SketchEditor> editor_;
  int sketchTriadPoint_ = -1;           // 3D Sketch: the point the triad moves
  gp_Pnt sketchTriadStart_;             // where it was when the triad came up
  std::array<double, 6> sketchTriadValues_{};
  bool sketchTriadMoving_ = false;
  qint64 sketchTriadLast_ = 0;          // when it was last dragged (a pause starts a new undo step)
  QWidget* sketchTab_ = nullptr;
  QPointer<SketchPalette> palette_;
  std::vector<std::pair<int, QAbstractButton*>> toolButtons_;
  QAbstractButton* constructionButton_ = nullptr;
  std::vector<QShortcut*> sketchShortcuts_;
  // Window-wide shortcuts; those on a sketch tool's key are off in sketch
  // mode (two live shortcuts on one key make Qt run neither).
  std::vector<QShortcut*> globalShortcuts_;
  std::map<std::string, bool> sketchVisibility_;   // user overrides from the browser
  std::vector<TopoDS_Shape> pickedEdges_;          // shown highlighted while picking
  std::map<std::string, bool> constructionVisibility_;
  QString lastCommand_;

  struct UiCommand {
    std::string tab, panel, id, name, tooltip, icon, shortcut;
    bool enabled = true;
    std::function<void()> run;
  };
  std::vector<UiCommand> uiCommands_;
  QPointer<QDialog> measure_;
  QPointer<QDialog> appearancePanel_;
  QString appearanceColour_;          // "#rrggbb", "" for the default; null: no swatch picked
  bool appearanceFaces_ = false;      // Apply To: Faces
  QString appearanceFinish_;          // "", "matte", "glossy", "metal"
  QPointer<QDialog> analysisPanel_;
  std::vector<TopoDS_Shape> combEdges_;
  double combScale_ = 1.0;
  bool combPicking_ = false;
  QPointer<ParametersDialog> parameters_;
  QLabel* measureLabel_ = nullptr;
  std::vector<TopoDS_Shape> measurePicks_;
  struct SectionState {
    bool active = false;
    bool visible = true;
    QString plane = QStringLiteral("XZ");   // origin plane, construction plane or custom:... (a picked face)
    double offset = 0;                      // along the plane's normal
    double angle = 0;                       // turned about the plane's X axis
    bool flip = false;
  } section_;
  QPointer<QDialog> sectionPanel_;         // open Section Analysis panel
  std::string sectionKept_;                // the section as the design keeps it (JSON), last seen
  void keepSection();                      // the section state into the design
  void followKeptSection();                // the design's section into the view (undo, open)
  bool sectionPicking_ = false;            // waiting for a plane or face click
  void updateSectionArrow();
  gp_Ax3 sectionFrame() const;
  bool comShown_ = false;
  QLabel* unitsLabel_ = nullptr;
  QFileSystemWatcher* insertWatcher_ = nullptr;   // the files Insert features came from
  void watchInsertedFiles();
  // Which design a clipboard copy came from (this window's own, per newly
  // opened design).
  QString clipboardDesign_ = QUuid::createUuid().toString();
};

} // namespace tsr::app
