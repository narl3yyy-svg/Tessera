#pragma once
#include "tsr/core/Command.h"
#include "tsr/doc/Session.h"
#include "tsr/doc/DocCommands.h"
#include <gp_Lin.hxx>

#include <QDialog>

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

class QLabel;
class QPushButton;
class QDialogButtonBox;
class QComboBox;
class QFormLayout;
class QListWidget;
class QScrollArea;
class QToolButton;

namespace tsr::app {

// A dialog generated entirely from CommandDef::inputs. Every edit updates the
// CommandSession and re-runs the preview; OK executes, Cancel rolls back.
class CommandDialog : public QDialog {
  Q_OBJECT
public:
  CommandDialog(doc::Session& session, std::unique_ptr<CommandSession> cmd, QWidget* parent = nullptr);
  ~CommandDialog() override;

  // For scripted GUI tests: set an input by id as the user would.
  bool setInputForTest(const QString& id, const QVariant& value);

  // A body was clicked in the 3D view: fill the first body input, if any.
  bool pickBody(const QString& name);

  // Profiles picked in the 3D view (Extrude).
  bool hasProfilesInput() const;
  QString currentSketch() const;
  QString currentProfiles() const;
  void setProfiles(const QString& sketch, const QString& profiles);

  // Edges picked in the 3D view (Fillet, Chamfer).
  bool hasEdgesInput() const;
  QString currentEdges() const;
  QString currentBody() const;
  void setEdges(const QString& edges);

  // Faces (Shell) and tool bodies (Combine) picked in the 3D view.
  bool hasFacesInput() const;
  bool hasVerticesInput() const;   // shown now (Move/Copy: Point to Point only)
  bool hasBodyInput() const { return bodyInput_ != nullptr; }
  // A body (or several) is picked by clicking it, with its field shown now.
  bool picksBodies() const;
  // Joint origins: the next empty one is filled by a click (then the last one is replaced).
  bool hasJointOriginInput() const { return !jointIds_.empty(); }
  void pickJointOrigin(const QString& spec);
  // Boundary Fill: canvas clicks pick cells while "Select cells" is on; a
  // click toggles the first cell of empty space along the line of sight
  // (`anyCell`: the first cell, the tools' own material too).
  bool cellPicking() const;
  bool toggleCellOnRay(const gp_Lin& ray, bool anyCell);
  QString currentVertices() const { return stringInput(verticesId()); }
  // The vertex input clicks go to: the first one shown (Move/Copy has Points
  // for Point to Point and Pivot for Free Move).
  std::string verticesId() const;
  void setVertices(const QString& v);
  bool hasBodiesInput() const;
  QStringList parameterNames() const;   // user parameters, for value suggestions
  // Pattern Type = Features: features are picked by clicking the timeline.
  bool wantsFeatures() const;
  QString currentFeatures() const;
  void toggleFeature(const QString& name);   // adds it, or removes it again
  QString currentFaces() const;
  QString currentTools() const;
  void setFaces(const QString& faces);
  void setTools(const QString& bodies);

  // For the in-canvas drag arrow and other canvas tools.
  QString commandId() const { return QString::fromStdString(cmd_->def().id); }
  const tsr::Inputs& commandInputs() const { return cmd_->inputs(); }
  std::optional<double> realInput(const QString& id) const;
  std::optional<long long> intInput(const QString& id) const;
  QString textInput(const QString& id) const { return stringInput(id.toStdString()); }
  // What the input's field shows: its expression, else the value with unit.
  QString displayText(const QString& id) const;
  // Sets a Real input (internal units) as dragging would: field and preview.
  void setRealInput(const QString& id, double value);
  bool isEditingFeature() const;
  // Started from the ribbon: no preview (and no OK) until profiles or faces
  // are picked, as in the familiar tool. Scripts keep "empty = all".
  void setRequireSelection(bool on);
  bool waitingForSelection() const;

  // Construction axes and points clicked in the canvas: an axis fills the
  // next axis field; a point joins (or leaves) the vertices.
  bool hasAxisInput() const;
  void pickAxis(const QString& name);
  void pickPoint(const QString& name);
  // A plane clicked in the canvas fills the first plane input.
  bool hasPlaneInput() const;
  bool planeInputShown() const;   // the plane input exists and is visible
  void pickPlane(const QString& spec, const QString& label);

signals:
  void inputsChanged();

public slots:
  void accept() override;
  void reject() override;

private:
  void onInputChanged(const std::string& id, const Value& v);
  void refreshPreview();
  void showError(const std::string& err);

  doc::Session& session_;
  std::unique_ptr<CommandSession> cmd_;
  QLabel* error_ = nullptr;
  QDialogButtonBox* buttons_ = nullptr;
  QComboBox* bodyInput_ = nullptr;
  QComboBox* sketchInput_ = nullptr;
  QComboBox* planeInput_ = nullptr;
  QToolButton* planeSelect_ = nullptr;   // beside faces: Select switches clicks to the plane
  QWidget* planeRow_ = nullptr;
  std::vector<QComboBox*> axisInputs_;
  int axisPicks_ = 0;
  QLabel* profilesLabel_ = nullptr;
  // Every selection field: its label (shown as a chip), its clear button,
  // its input and whether something must be picked there.
  struct Chip {
    QLabel* label;
    QPushButton* clear;
    std::string id;
    bool required;
  };
  std::vector<Chip> chips_;
  void updateSelectionLabels();
  void styleChips();
  std::string profilesId_;
  QLabel* edgesLabel_ = nullptr;
  std::string edgesId_;   // the edge set clicks go to
  struct EdgeSet {
    std::string id;
    QLabel* label;
    class QToolButton* select;   // null when the command has one edge set
  };
  std::vector<EdgeSet> edgeSets_;
  void activateEdgeSet(size_t index);
  QLabel* facesLabel_ = nullptr;
  std::string facesId_;
  std::vector<std::pair<std::string, QLabel*>> jointIds_;
  std::vector<std::pair<std::string, QLabel*>> verticesInputs_;
  QLabel* bodiesLabel_ = nullptr;
  std::string bodiesId_;
  QLabel* featuresLabel_ = nullptr;
  std::string featuresId_;
  QLabel* pointsLabel_ = nullptr;   // Hole positions
  std::string pointsId_;
  // Boundary Fill: the cells the tools enclose, ticked to fill.
  QListWidget* cellsList_ = nullptr;
  QToolButton* cellsSelect_ = nullptr;
  std::vector<doc::BoundaryCell> cells_;
  std::string cellsId_;
  bool fillingCells_ = false;
  void refreshCells();
  QString stringInput(const std::string& id) const;
  void updateVisibility();
  void adjustAfterResize();
  void fitToContents();   // the size the fields need, within the canvas
  QScrollArea* scroll_ = nullptr;
  QFormLayout* form_ = nullptr;
  std::vector<std::pair<QWidget*, std::string>> conditional_;
  void updateProfilesLabel();
  std::map<std::string, Value> lastSent_;   // last value each numeric field sent
  bool requireSelection_ = false;
};

} // namespace tsr::app
