#pragma once
#include "tsr/core/CommandRegistry.h"
#include "tsr/doc/Document.h"

#include <filesystem>
#include <functional>
#include <map>
#include <set>
#include <memory>
#include <optional>

namespace tsr::doc {

// The running application minus the UI: command registry + active document.
// The Qt shell, the Python API and headless tests all drive this one object,
// and listeners let the UI refresh when a script changes the document.
class Session {
public:
  Session();

  CommandRegistry& commands() { return commands_; }
  const CommandRegistry& commands() const { return commands_; }
  Document& document() { return *doc_; }

  void newDocument();
  void open(const std::filesystem::path& path);   // throws DocumentError
  void save(const std::filesystem::path& path);   // throws DocumentError
  const std::optional<std::filesystem::path>& path() const { return path_; }
  // Where Save writes (a design opened from recovery keeps its own file's path).
  void setPath(std::optional<std::filesystem::path> p) { path_ = std::move(p); }
  // Version history: save the design with a version recorded (it must have
  // a file already); restore a version as the design (unsaved, its history
  // kept: saving it makes it the latest).
  std::string saveVersion(const std::string& note);
  std::string restoreVersion(int number);
  // The design as an open archive (a plain ZIP): the design file, its bodies
  // as STEP, the history as a Python script and a manifest that says what is
  // what. Readable without this program. Empty on success, else the error.
  std::string exportArchive(const std::filesystem::path& path) const;
  // A copy of the design (autosave): the path and the unsaved state stay.
  void saveCopy(const std::filesystem::path& path) { doc_->save(path, false); }

  // Run a command start to finish. Returns empty on success, else the error.
  std::string run(const std::string& commandId, const Inputs& inputs = {});

  // Start an interactive run (dialog). Returns nullptr for an unknown id.
  // The caller calls notifyChanged() after preview/execute/cancel.
  std::unique_ptr<CommandSession> begin(const std::string& commandId);

  // Editing the design history. editFeature() starts an interactive edit of a
  // feature's inputs (the dialog's preview/OK/cancel drive it like a new
  // command); OK replaces the inputs and replays the timeline as one undo step.
  std::unique_ptr<CommandSession> editFeature(int featureId);
  std::string editFeature(int featureId, const Inputs& changes);   // non-interactive
  std::string deleteFeature(int featureId);
  // Timeline: feature order (ids) and the history marker (features before it
  // are replayed). Refused if a feature would break. rollHistory keeps the order.
  std::string setTimeline(const std::vector<int>& order, int marker);
  std::string rollHistory(int marker);
  // Dragging the history marker: the design follows it live, all in one
  // transaction. endHistoryScrub(true) keeps where it ended as one undo step
  // (nothing if it ended where it began); false puts everything back.
  std::string beginHistoryScrub();
  std::string scrubHistory(int marker);
  void endHistoryScrub(bool keep);
  bool historyScrubbing() const { return scrubStart_ >= 0; }
  // What each feature uses (feature id -> ids of the features it needs before
  // it): a feature whose name its inputs mention, or that made a body they
  // mention. The timeline does not let a feature be dragged past these.
  std::map<int, std::set<int>> featureUses();
  // Compute All: replays every feature from the start (nothing reused).
  std::string computeAll();
  // Renames (one undo step each); empty on success, else why not.
  std::string renameBody(const std::string& name, const std::string& newName);
  // Appearance / Physical Material of bodies: one undo step each call.
  std::string setBodyLooks(const std::vector<std::string>& bodies, const std::string* color, const std::string* material);
  // Appearance on single faces of `body` ("" colour: back to the body's own).
  std::string setFaceColor(const std::string& body, const std::string& faces, const std::string& color);
  std::string renameSketch(const std::string& name, const std::string& newName);
  std::string renameFeature(int featureId, const std::string& newName);
  // Activate Component (empty: the design itself); one undo step, no replay.
  std::string activateComponent(const std::string& name);
  std::string setFeatureSuppressed(int featureId, bool suppressed);

  // User parameters (Change Parameters). Each call is one undo step that
  // re-evaluates the parameters and replays the timeline.
  std::string setParameter(const std::string& name, const std::string& expression, const std::string& comment);
  std::string deleteParameter(const std::string& name);
  // Any parameter, user or model (d1 ... or a feature's value); expressions follow.
  std::string renameParameter(const std::string& name, const std::string& newName);
  // Gives a sketch dimension (d1, d2 ...) a new value or expression, as
  // typing it in the sketch would; the sketch and what follows rebuild.
  std::string setSketchDimension(const std::string& name, const std::string& expression);
  std::string setParameterFavorite(const std::string& name, bool favorite);

  // Named views: one undo step each, no replay (a view is not history).
  std::string addNamedView(const NamedView& v);
  std::string renameNamedView(const std::string& name, const std::string& newName);
  std::string deleteNamedView(const std::string& name);
  // Timeline groups: neighbouring features (in timeline order) under a name
  // (empty: Group<n>); each is one undo step.
  std::string groupFeatures(const std::vector<int>& ids, const std::string& name = {});
  std::string ungroup(const std::string& group);
  std::string renameGroup(const std::string& group, const std::string& newName);
  // Ground / unground a component (one undo step; the joints replay).
  std::string setGrounded(const std::string& component, bool grounded);
  // Configurations: replace the table (one undo step), or make a row the
  // design's state (its parameter values and suppressions; one undo step).
  std::string setConfigurations(const ConfigTable& t);
  // Keeps the drawing's state with the design (one undo step; nothing when unchanged).
  std::string setDrawing(const std::string& json);
  // The motion study kept with the design (checked: joints exist, steps in
  // time order); one undo step.
  std::string setMotionStudy(const std::string& json);
  // Section Analysis kept with the design (one undo step; nothing when unchanged).
  std::string setSectionAnalysis(const std::string& json);
  std::string setSelectionSets(const std::string& json);
  std::string setViewState(const std::string& json);
  // A body's texture: an image (base64 of the file) repeated `repeat` times
  // across each face; an empty image takes it off. One undo step.
  std::string setBodyTexture(const std::string& body, const std::string& imageBase64, double repeat = 1);
  // The design's history as a Python script that builds it again from an
  // empty design: its user parameters, then every feature in timeline order
  // (suppressed ones suppressed). Looks (colours, materials) are not included.
  std::string historyScript() const;
  // Contact Sets: which components, and whether they are on (one undo step).
  std::string setContactSet(bool enabled, const std::vector<std::string>& components);
  // With contact sets on: the first two of their components whose bodies
  // overlap as the design stands now ("Block meets Plate"), else empty.
  std::string contactCollision() const;
  // The bodies as they stand `t` (0..1) of the way through the motion study:
  // each joint's value interpolated between the steps either side. The design
  // itself is not changed. Throws DocumentError.
  // `study`: a study to use instead of the one kept (the same JSON).
  // `contact`, when given: set to what collides in that frame (Contact Sets
  // on), else emptied.
  std::vector<Body> motionStudyFrame(double t, const std::string& study = {}, std::string* contact = nullptr);
  std::string activateConfiguration(const std::string& row);
  // Every configuration exported in turn (one file per row, named
  // <design>_<row><extension> in `folder`: STEP, IGES, STL ...), the design
  // left as it was. `written` gets the files.
  std::string exportConfigurations(const std::filesystem::path& folder, const std::string& extension,
                                   std::vector<std::filesystem::path>* written = nullptr);
  // Motion Link: joint 2's motion follows joint 1's (amount1 of joint 1 moves
  // joint 2 by amount2, e.g. "360 deg" and "10 mm"), as an expression of joint
  // 1's motion parameter. Empty amounts remove the link (joint 2 keeps its value).
  std::string linkMotion(int joint1, int joint2, const std::string& amount1, const std::string& amount2,
                         bool reverse);
  // The motion input a joint is driven by ("rotation" or "slide").
  static std::string jointMotionInput(const Feature& joint);
  // Canvases: add (name empty: Canvas<n>), change (by name) or remove one;
  // each is one undo step.
  std::string addCanvas(Canvas c);
  std::string updateCanvas(const std::string& name, const Canvas& c);
  std::string removeCanvas(const std::string& name);

  bool undo();
  bool redo();

  using Listener = std::function<void()>;
  int addListener(Listener l);
  void removeListener(int id);
  void notifyChanged();

private:
  CommandRegistry commands_;
  std::unique_ptr<Document> doc_;
  std::optional<std::filesystem::path> path_;
  std::map<int, Listener> listeners_;
  int nextListener_ = 1;
  int scrubStart_ = -1;   // the marker when a scrub began (-1: none)
};

} // namespace tsr::doc
