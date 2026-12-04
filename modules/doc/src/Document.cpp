#include "tsr/doc/Document.h"
#include "OcafApp.h"

#include <TDF_ChildIterator.hxx>
#include <TDF_Label.hxx>
#include <TDataStd_Integer.hxx>
#include <TDataStd_Name.hxx>
#include <TDataStd_NamedData.hxx>
#include <TDataStd_DataMapOfStringString.hxx>
#include <TDataStd_DataMapIteratorOfDataMapOfStringString.hxx>
#include <TColStd_DataMapIteratorOfDataMapOfStringInteger.hxx>
#include <TNaming_Builder.hxx>
#include <TNaming_NamedShape.hxx>
#include <Standard_Failure.hxx>
#include <gp.hxx>

#include <nlohmann/json.hpp>

#include "tsr/doc/DocCommands.h"
#include "tsr/kernel/Kernel.h"
#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <chrono>
#include <unordered_map>
#include <mutex>
#include <cstdio>
#include <BRepGProp.hxx>
#include <BRep_Tool.hxx>
#include <GProp_GProps.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <gp_Cone.hxx>
#include <gp_Cylinder.hxx>
#include <gp_Pln.hxx>
#include <gp_Sphere.hxx>
#include <gp_Torus.hxx>
#include <TopoDS.hxx>
#include "tsr/sketch/Sketch.h"
#include "tsr/sketch/SketchGeometry.h"

#include <algorithm>
#include <cstdlib>
#include <cctype>
#include <cmath>
#include <functional>
#include <map>
#include <memory>
#include <sstream>
#include <fstream>
#include <filesystem>
#include <vector>

namespace tsr::doc {

namespace {
constexpr int kParamsTag = 1;
constexpr int kBodiesTag = 2;
constexpr int kFeaturesTag = 3;
constexpr int kSketchesTag = 4;
constexpr int kPlanesTag = 5;
constexpr int kAxesTag = 6;
constexpr int kPointsTag = 7;
constexpr int kComponentsTag = 8;
constexpr int kBodyNamesTag = 9;
constexpr int kNamedViewsTag = 10;
constexpr int kFavoritesTag = 11;   // favourite parameters: "list" = "a,b,c"
constexpr int kDrawingTag = 17;   // name: JSON of the drawing
constexpr int kMotionStudyTag = 18;   // name: JSON of the motion study
constexpr int kContactSetTag = 19;   // name: JSON of the contact set
constexpr int kSectionTag = 20;   // name: JSON of the section analysis
constexpr int kSelectionSetsTag = 21;   // name: JSON of the selection sets
constexpr int kTexturesTag = 22;        // name: JSON of the bodies' image textures
constexpr int kViewStateTag = 23;       // name: JSON of what was hidden when saved
constexpr int kCanvasesTag = 16;   // one child per canvas: Name + NamedData
constexpr int kConfigurationsTag = 15;   // name: JSON of the ConfigTable
constexpr int kGroundedTag = 14;   // NamedData: "<component>" = 1 when grounded
constexpr int kTimelineGroupsTag = 13;   // name: JSON [{"name", "features": [ids]}]
constexpr int kBodyLooksTag = 12;   // "color:<body>" = #rrggbb, "material:<body>" = name

// A feature's model parameter names, stored as "distance=d5;taperAngle=d6".
std::map<std::string, std::string> parseNames(const std::string& s) {
  std::map<std::string, std::string> out;
  std::stringstream ss(s);
  std::string item;
  while (std::getline(ss, item, ';'))
    if (const auto eq = item.find('='); eq != std::string::npos) out[item.substr(0, eq)] = item.substr(eq + 1);
  return out;
}
std::string joinNames(const std::map<std::string, std::string>& names) {
  std::string out;
  for (const auto& [k, v] : names) out += (out.empty() ? "" : ";") + k + "=" + v;
  return out;
}

// `text` with every whole identifier `from` replaced by `to` (numbers and
// longer names that contain it are left alone).
std::string replaceIdentifier(const std::string& text, const std::string& from, const std::string& to) {
  auto start = [](char c) { return std::isalpha(static_cast<unsigned char>(c)) || c == '_'; };
  auto part = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; };
  std::string out;
  size_t i = 0;
  while (i < text.size()) {
    if (start(text[i]) && (i == 0 || !part(text[i - 1]))) {
      size_t j = i;
      while (j < text.size() && part(text[j])) ++j;
      const std::string tok = text.substr(i, j - i);
      out += tok == from ? to : tok;
      i = j;
    } else {
      out += text[i++];
    }
  }
  return out;
}   // body renames: "alias:<name>" -> internal, "show:<internal>" -> shown
// Plan §2 asks for unbounded undo; OCAF needs a number. A million steps is
// unbounded for practical purposes and is recorded in docs/KNOWN_GAPS.md.
constexpr int kUndoLimit = 1'000'000;

TCollection_ExtendedString ext(const std::string& s) {
  return TCollection_ExtendedString(s.c_str(), /*isMultiByte=*/true);
}

std::string utf8(const TCollection_ExtendedString& s) {
  const int len = s.LengthOfCString();
  std::vector<char> buf(static_cast<size_t>(len) + 1, '\0');
  Standard_PCharacter p = buf.data();
  s.ToUTF8CString(p);
  return std::string(buf.data(), static_cast<size_t>(len));
}

std::string nameOf(const TDF_Label& l) {
  Handle(TDataStd_Name) n;
  return l.FindAttribute(TDataStd_Name::GetID(), n) ? utf8(n->Get()) : std::string{};
}

std::string stringOf(const Handle(TDataStd_NamedData)& nd, const char* key) {
  const TCollection_ExtendedString k(key);
  return nd->HasString(k) ? utf8(nd->GetString(k)) : std::string{};
}

nlohmann::json toJson(const Inputs& in) {
  nlohmann::json j = nlohmann::json::object();
  for (const auto& [k, v] : in)
    std::visit([&](const auto& x) {
      using T = std::decay_t<decltype(x)>;
      if constexpr (std::is_same_v<T, std::monostate>) j[k] = nullptr;
      else j[k] = x;
    }, v);
  return j;
}

Inputs fromJson(const std::string& text) {
  Inputs in;
  const auto j = nlohmann::json::parse(text, nullptr, /*allow_exceptions=*/false);
  if (!j.is_object()) return in;
  for (const auto& [k, v] : j.items()) {
    if (v.is_boolean()) in[k] = v.get<bool>();
    else if (v.is_number_integer()) in[k] = v.get<std::int64_t>();
    else if (v.is_number()) in[k] = v.get<double>();
    else if (v.is_string()) in[k] = v.get<std::string>();
    else in[k] = std::monostate{};
  }
  return in;
}

int bodyNumber(const std::string& name) {
  if (name.rfind("Body", 0) != 0 || name.size() == 4 || name.size() > 12) return 0;
  for (size_t i = 4; i < name.size(); ++i)
    if (!std::isdigit(static_cast<unsigned char>(name[i]))) return 0;
  return std::stoi(name.substr(4));
}

std::vector<std::string> splitNames(const std::string& text) {
  std::vector<std::string> out;
  std::stringstream ss(text);
  for (std::string n; std::getline(ss, n, ';');)
    if (!n.empty()) out.push_back(n);
  return out;
}

Handle(TDataStd_NamedData) featureData(const Handle(TDocStd_Document)& doc, int id) {
  const TDF_Label l = doc->Main().FindChild(kFeaturesTag, false).FindChild(id, false);
  Handle(TDataStd_NamedData) nd;
  if (l.IsNull() || !l.FindAttribute(TDataStd_NamedData::GetID(), nd))
    throw DocumentError("no feature with id " + std::to_string(id));
  return nd;
}

TDF_Label findBodyLabel(const Handle(TDocStd_Document)& doc, const std::string& name) {
  for (TDF_ChildIterator it(doc->Main().FindChild(kBodiesTag, false)); it.More(); it.Next()) {
    Handle(TNaming_NamedShape) ns;
    if (it.Value().FindAttribute(TNaming_NamedShape::GetID(), ns) && !ns->IsEmpty() && nameOf(it.Value()) == name)
      return it.Value();
  }
  return {};
}
TDF_Label findParameterLabel(const Handle(TDocStd_Document)& doc, const std::string& name) {
  for (TDF_ChildIterator it(doc->Main().FindChild(kParamsTag, false)); it.More(); it.Next())
    if (it.Value().IsAttribute(TDataStd_NamedData::GetID()) && nameOf(it.Value()) == name) return it.Value();
  return {};
}
} // namespace

namespace {
const char* const kFellBackWarning =
    "A face or edge it uses was not found by name and was matched by its shape instead: check it is the right one.";
}  // namespace

Document::Document() {
  ocafApplication()->NewDocument(TCollection_ExtendedString(kOcafFormat), doc_);
  if (doc_.IsNull()) throw DocumentError("OCAF could not create a document");
  initLayout();
  // A layout version on the root: an empty design still has something to
  // store (OCAF refuses to save a document with no attributes at all).
  TDataStd_Integer::Set(doc_->Main(), 1);
  kernel::setElementNamer(this);
}

Document::Document(FromOcaf, Handle(TDocStd_Document) doc) : doc_(std::move(doc)) { initLayout(); }

Document::~Document() {
  if (kernel::elementNamer() == this) kernel::setElementNamer(nullptr);
  if (doc_.IsNull()) return;
  if (doc_->HasOpenCommand()) doc_->AbortCommand();
  ocafApplication()->Close(doc_);
}

void Document::initLayout() {
  doc_->SetUndoLimit(kUndoLimit);
  // Creating labels is not an undoable modification; attributes are.
  doc_->Main().FindChild(kParamsTag, true);
  doc_->Main().FindChild(kBodiesTag, true);
  doc_->Main().FindChild(kFeaturesTag, true);
  doc_->Main().FindChild(kSketchesTag, true);
  doc_->Main().FindChild(kPlanesTag, true);
  doc_->Main().FindChild(kAxesTag, true);
  doc_->Main().FindChild(kPointsTag, true);
  doc_->Main().FindChild(kComponentsTag, true);
  doc_->Main().FindChild(kBodyNamesTag, true);
  doc_->Main().FindChild(kNamedViewsTag, true);
  doc_->Main().FindChild(kFavoritesTag, true);
  doc_->Main().FindChild(kBodyLooksTag, true);
}

std::vector<Canvas> Document::canvases() const {
  std::vector<Canvas> out;
  const TDF_Label root = doc_->Main().FindChild(kCanvasesTag, false);
  if (root.IsNull()) return out;
  for (TDF_ChildIterator it(root); it.More(); it.Next()) {
    Handle(TDataStd_NamedData) nd;
    if (!it.Value().FindAttribute(TDataStd_NamedData::GetID(), nd)) continue;
    Canvas c;
    c.name = nameOf(it.Value());
    c.plane = stringOf(nd, "plane");
    c.image = stringOf(nd, "image");
    c.face = stringOf(nd, "face");
    auto real = [&](const char* k, double fallback) {
      const TCollection_ExtendedString key(k);
      return nd->HasReal(key) ? nd->GetReal(key) : fallback;
    };
    c.x = real("x", 0);
    c.y = real("y", 0);
    c.width = real("width", 10);
    c.angle = real("angle", 0);
    c.opacity = real("opacity", 0.5);
    c.flip = real("flip", 0) != 0;
    out.push_back(std::move(c));
  }
  return out;
}

void Document::setCanvases(const std::vector<Canvas>& canvases) {
  requireTransaction("setCanvases");
  const TDF_Label root = doc_->Main().FindChild(kCanvasesTag, true);
  for (TDF_ChildIterator it(root); it.More(); it.Next()) it.Value().ForgetAllAttributes(true);
  int tag = 1;
  for (const auto& c : canvases) {
    const TDF_Label l = root.FindChild(tag++, true);
    TDataStd_Name::Set(l, ext(c.name));
    Handle(TDataStd_NamedData) nd = TDataStd_NamedData::Set(l);
    nd->SetString(ext("plane"), ext(c.plane));
    nd->SetString(ext("image"), ext(c.image));
    if (!c.face.empty()) nd->SetString(ext("face"), ext(c.face));
    nd->SetReal(ext("x"), c.x);
    nd->SetReal(ext("y"), c.y);
    nd->SetReal(ext("width"), c.width);
    nd->SetReal(ext("angle"), c.angle);
    nd->SetReal(ext("opacity"), c.opacity);
    nd->SetReal(ext("flip"), c.flip ? 1 : 0);
  }
}

std::string Document::drawing() const {
  const TDF_Label l = doc_->Main().FindChild(kDrawingTag, false);
  Handle(TDataStd_Name) js;
  if (l.IsNull() || !l.FindAttribute(TDataStd_Name::GetID(), js)) return {};
  return utf8(js->Get());
}

void Document::setDrawing(const std::string& json) {
  requireTransaction("setDrawing");
  const TDF_Label l = doc_->Main().FindChild(kDrawingTag, true);
  if (json.empty()) l.ForgetAllAttributes(true);
  else TDataStd_Name::Set(l, ext(json));
}

std::string Document::motionStudy() const {
  const TDF_Label l = doc_->Main().FindChild(kMotionStudyTag, false);
  Handle(TDataStd_Name) js;
  if (l.IsNull() || !l.FindAttribute(TDataStd_Name::GetID(), js)) return {};
  return utf8(js->Get());
}

void Document::setMotionStudy(const std::string& json) {
  requireTransaction("setMotionStudy");
  const TDF_Label l = doc_->Main().FindChild(kMotionStudyTag, true);
  if (json.empty()) l.ForgetAllAttributes(true);
  else TDataStd_Name::Set(l, ext(json));
}

std::string Document::viewState() const {
  const TDF_Label l = doc_->Main().FindChild(kViewStateTag, false);
  Handle(TDataStd_Name) js;
  if (l.IsNull() || !l.FindAttribute(TDataStd_Name::GetID(), js)) return {};
  return utf8(js->Get());
}

void Document::setViewState(const std::string& json) {
  requireTransaction("setViewState");
  const TDF_Label l = doc_->Main().FindChild(kViewStateTag, true);
  if (json.empty()) l.ForgetAllAttributes(true);
  else TDataStd_Name::Set(l, ext(json));
}

std::string Document::textures() const {
  const TDF_Label l = doc_->Main().FindChild(kTexturesTag, false);
  Handle(TDataStd_Name) js;
  if (l.IsNull() || !l.FindAttribute(TDataStd_Name::GetID(), js)) return {};
  return utf8(js->Get());
}

void Document::setTextures(const std::string& json) {
  requireTransaction("setTextures");
  const TDF_Label l = doc_->Main().FindChild(kTexturesTag, true);
  if (json.empty()) l.ForgetAllAttributes(true);
  else TDataStd_Name::Set(l, ext(json));
}

std::string Document::selectionSets() const {
  const TDF_Label l = doc_->Main().FindChild(kSelectionSetsTag, false);
  Handle(TDataStd_Name) js;
  if (l.IsNull() || !l.FindAttribute(TDataStd_Name::GetID(), js)) return {};
  return utf8(js->Get());
}

void Document::setSelectionSets(const std::string& json) {
  requireTransaction("setSelectionSets");
  const TDF_Label l = doc_->Main().FindChild(kSelectionSetsTag, true);
  if (json.empty()) l.ForgetAllAttributes(true);
  else TDataStd_Name::Set(l, ext(json));
}

std::string Document::sectionAnalysis() const {
  const TDF_Label l = doc_->Main().FindChild(kSectionTag, false);
  Handle(TDataStd_Name) js;
  if (l.IsNull() || !l.FindAttribute(TDataStd_Name::GetID(), js)) return {};
  return utf8(js->Get());
}

void Document::setSectionAnalysis(const std::string& json) {
  requireTransaction("setSectionAnalysis");
  const TDF_Label l = doc_->Main().FindChild(kSectionTag, true);
  if (json.empty()) l.ForgetAllAttributes(true);
  else TDataStd_Name::Set(l, ext(json));
}

std::string Document::contactSet() const {
  const TDF_Label l = doc_->Main().FindChild(kContactSetTag, false);
  Handle(TDataStd_Name) js;
  if (l.IsNull() || !l.FindAttribute(TDataStd_Name::GetID(), js)) return {};
  return utf8(js->Get());
}

void Document::setContactSet(const std::string& json) {
  requireTransaction("setContactSet");
  const TDF_Label l = doc_->Main().FindChild(kContactSetTag, true);
  if (json.empty()) l.ForgetAllAttributes(true);
  else TDataStd_Name::Set(l, ext(json));
}

ConfigTable Document::configurations() const {
  ConfigTable t;
  const TDF_Label l = doc_->Main().FindChild(kConfigurationsTag, false);
  Handle(TDataStd_Name) js;
  if (l.IsNull() || !l.FindAttribute(TDataStd_Name::GetID(), js)) return t;
  try {
    const auto j = nlohmann::json::parse(utf8(js->Get()));
    for (const auto& c : j.value("columns", nlohmann::json::array()))
      t.columns.push_back({c.value("kind", std::string()), c.value("target", std::string())});
    for (const auto& r : j.value("rows", nlohmann::json::array())) {
      ConfigRow row{r.value("name", std::string()), r.value("values", std::vector<std::string>())};
      row.values.resize(t.columns.size());
      t.rows.push_back(std::move(row));
    }
    t.active = j.value("active", std::string());
  } catch (const std::exception&) {
    return {};
  }
  return t;
}

void Document::setConfigurations(const ConfigTable& t) {
  requireTransaction("setConfigurations");
  nlohmann::json j;
  j["columns"] = nlohmann::json::array();
  for (const auto& c : t.columns) j["columns"].push_back({{"kind", c.kind}, {"target", c.target}});
  j["rows"] = nlohmann::json::array();
  for (const auto& r : t.rows) j["rows"].push_back({{"name", r.name}, {"values", r.values}});
  j["active"] = t.active;
  TDataStd_Name::Set(doc_->Main().FindChild(kConfigurationsTag, true), ext(j.dump()));
}

bool Document::isGrounded(const std::string& component) const {
  Handle(TDataStd_NamedData) nd;
  const TDF_Label l = doc_->Main().FindChild(kGroundedTag, false);
  if (l.IsNull() || !l.FindAttribute(TDataStd_NamedData::GetID(), nd)) return false;
  const TCollection_ExtendedString k = ext(component);
  return nd->HasInteger(k) && nd->GetInteger(k) != 0;
}

void Document::setGrounded(const std::string& component, bool grounded) {
  requireTransaction("setGrounded");
  const TDF_Label l = doc_->Main().FindChild(kGroundedTag, true);
  Handle(TDataStd_NamedData) nd;
  if (!l.FindAttribute(TDataStd_NamedData::GetID(), nd)) nd = TDataStd_NamedData::Set(l);
  nd->SetInteger(ext(component), grounded ? 1 : 0);
}

std::vector<TimelineGroup> Document::timelineGroups() const {
  std::vector<TimelineGroup> out;
  const TDF_Label l = doc_->Main().FindChild(kTimelineGroupsTag, false);
  Handle(TDataStd_Name) js;
  if (l.IsNull() || !l.FindAttribute(TDataStd_Name::GetID(), js)) return out;
  std::vector<int> order;
  for (const auto& f : features()) order.push_back(f.id);
  try {
    for (const auto& g : nlohmann::json::parse(utf8(js->Get()))) {
      TimelineGroup tg;
      tg.name = g.value("name", std::string());
      for (int id : g.value("features", std::vector<int>()))
        if (std::find(order.begin(), order.end(), id) != order.end()) tg.features.push_back(id);
      std::sort(tg.features.begin(), tg.features.end(), [&](int a, int b) {
        return std::find(order.begin(), order.end(), a) < std::find(order.begin(), order.end(), b);
      });
      if (!tg.name.empty() && !tg.features.empty()) out.push_back(std::move(tg));
    }
  } catch (const std::exception&) {
    return {};
  }
  return out;
}

void Document::setTimelineGroups(const std::vector<TimelineGroup>& groups) {
  requireTransaction("setTimelineGroups");
  nlohmann::json js = nlohmann::json::array();
  for (const auto& g : groups) js.push_back({{"name", g.name}, {"features", g.features}});
  TDataStd_Name::Set(doc_->Main().FindChild(kTimelineGroupsTag, true), ext(js.dump()));
}

std::vector<NamedView> Document::namedViews() const {
  std::vector<NamedView> out;
  for (TDF_ChildIterator it(doc_->Main().FindChild(kNamedViewsTag, true)); it.More(); it.Next()) {
    Handle(TDataStd_NamedData) nd;
    if (!it.Value().FindAttribute(TDataStd_NamedData::GetID(), nd)) continue;   // removed by undo
    NamedView v;
    v.name = nameOf(it.Value());
    const char* axes = "xyz";
    for (int i = 0; i < 3; ++i) {
      const std::string k(1, axes[i]);
      v.eye[i] = nd->GetReal(ext("eye" + k));
      v.target[i] = nd->GetReal(ext("target" + k));
      v.up[i] = nd->GetReal(ext("up" + k));
    }
    v.size = nd->GetReal("size");
    out.push_back(std::move(v));
  }
  return out;
}

static TDF_Label findNamedView(const Handle(TDocStd_Document)& doc, const std::string& name) {
  for (TDF_ChildIterator it(doc->Main().FindChild(kNamedViewsTag, true)); it.More(); it.Next())
    if (it.Value().IsAttribute(TDataStd_NamedData::GetID()) && nameOf(it.Value()) == name) return it.Value();
  return {};
}

static void checkViewName(const std::string& name) {
  if (name.empty() || name.find_first_not_of(' ') == std::string::npos) throw DocumentError("a view needs a name");
  for (const char* fixed : {"TOP", "FRONT", "RIGHT", "HOME"})
    if (name == fixed) throw DocumentError("'" + name + "' is one of the standard views");
}

void Document::addNamedView(const NamedView& v) {
  requireTransaction("addNamedView");
  checkViewName(v.name);
  if (!findNamedView(doc_, v.name).IsNull()) throw DocumentError("a view named '" + v.name + "' already exists");
  const TDF_Label l = doc_->Main().FindChild(kNamedViewsTag, true).NewChild();
  TDataStd_Name::Set(l, ext(v.name));
  Handle(TDataStd_NamedData) nd = TDataStd_NamedData::Set(l);
  const char* axes = "xyz";
  for (int i = 0; i < 3; ++i) {
    const std::string k(1, axes[i]);
    nd->SetReal(ext("eye" + k), v.eye[i]);
    nd->SetReal(ext("target" + k), v.target[i]);
    nd->SetReal(ext("up" + k), v.up[i]);
  }
  nd->SetReal("size", v.size);
}

void Document::renameNamedView(const std::string& name, const std::string& newName) {
  requireTransaction("renameNamedView");
  const TDF_Label l = findNamedView(doc_, name);
  if (l.IsNull()) throw DocumentError("no view named '" + name + "'");
  if (newName == name) return;
  checkViewName(newName);
  if (!findNamedView(doc_, newName).IsNull()) throw DocumentError("a view named '" + newName + "' already exists");
  TDataStd_Name::Set(l, ext(newName));
}

void Document::removeNamedView(const std::string& name) {
  requireTransaction("removeNamedView");
  const TDF_Label l = findNamedView(doc_, name);
  if (l.IsNull()) throw DocumentError("no view named '" + name + "'");
  l.ForgetAllAttributes(true);
}

void Document::requireTransaction(const char* what) const {
  if (!doc_->HasOpenCommand())
    throw DocumentError(std::string(what) + " requires an open transaction");
}

void Document::openTransaction(const std::string& name) {
  if (doc_->HasOpenCommand()) throw DocumentError("a transaction is already open");
  doc_->NewCommand();
  txnBodies_ = bodyShapes();
  pendingTools_.clear();
  txnName_ = name;   // OCAF transaction names are not persisted
  kernel::setElementNamer(this);   // references made or followed now use this design's names
  fellBack_.clear();
}

void Document::rebuildAfterLoad(const CommandRegistry& registry) {
  if (features().empty() || doc_->HasOpenCommand()) return;
  const bool wasModified = modified_;
  openTransaction("Open");
  try {
    recompute(registry, true);
  } catch (...) {
    abortTransaction();
    return;
  }
  doc_->CommitCommand();
  doc_->ClearUndos();
  modified_ = wasModified;
}

void Document::commitTransaction() {
  requireTransaction("commit");
  if (doc_->CommitCommand()) modified_ = true;
}

void Document::abortTransaction() {
  requireTransaction("abort");
  doc_->AbortCommand();
}

bool Document::hasOpenTransaction() const { return doc_->HasOpenCommand(); }

bool Document::canUndo() const { return !doc_->HasOpenCommand() && doc_->GetAvailableUndos() > 0; }
bool Document::canRedo() const { return !doc_->HasOpenCommand() && doc_->GetAvailableRedos() > 0; }

bool Document::undo() {
  if (!canUndo()) return false;
  effects_.clear();   // the history may differ now; replayed when needed
  const bool ok = doc_->Undo();
  modified_ = modified_ || ok;
  return ok;
}

bool Document::redo() {
  if (!canRedo()) return false;
  effects_.clear();
  const bool ok = doc_->Redo();
  modified_ = modified_ || ok;
  return ok;
}

std::vector<UserParameter> Document::userParameters() const {
  std::vector<UserParameter> out;
  for (TDF_ChildIterator it(doc_->Main().FindChild(kParamsTag, false)); it.More(); it.Next()) {
    const TDF_Label l = it.Value();
    Handle(TDataStd_NamedData) nd;
    if (!l.FindAttribute(TDataStd_NamedData::GetID(), nd)) continue; // removed by undo
    UserParameter p;
    p.name = nameOf(l);
    p.expression = stringOf(nd, "expression");
    p.unit = stringOf(nd, "unit");
    p.comment = stringOf(nd, "comment");
    p.value = nd->HasReal("value") ? nd->GetReal("value") : 0.0;
    out.push_back(std::move(p));
  }
  return out;
}

std::optional<UserParameter> Document::userParameter(const std::string& name) const {
  for (auto& p : userParameters())
    if (p.name == name) return p;
  return std::nullopt;
}

void Document::addUserParameter(const UserParameter& p) {
  requireTransaction("addUserParameter");
  if (userParameter(p.name)) throw DocumentError("parameter '" + p.name + "' already exists");
  const TDF_Label l = doc_->Main().FindChild(kParamsTag, false).NewChild();
  TDataStd_Name::Set(l, ext(p.name));
  Handle(TDataStd_NamedData) nd = TDataStd_NamedData::Set(l);
  nd->SetString("expression", ext(p.expression));
  nd->SetString("unit", ext(p.unit));
  nd->SetString("comment", ext(p.comment));
  nd->SetReal("value", p.value);
}

void Document::setUserParameter(const std::string& name, const std::string& expression, const std::string& comment) {
  requireTransaction("setUserParameter");
  const TDF_Label l = findParameterLabel(doc_, name);
  if (l.IsNull()) throw DocumentError("no parameter named '" + name + "'");
  Handle(TDataStd_NamedData) nd;
  l.FindAttribute(TDataStd_NamedData::GetID(), nd);
  nd->SetString("expression", ext(expression));
  nd->SetString("comment", ext(comment));
  reevaluateParameters();
}

void Document::removeUserParameter(const std::string& name) {
  requireTransaction("removeUserParameter");
  const TDF_Label l = findParameterLabel(doc_, name);
  if (l.IsNull()) throw DocumentError("no parameter named '" + name + "'");
  const auto users = parameterUsers(name);
  if (!users.empty()) {
    std::string list;
    for (const auto& u : users) list += (list.empty() ? "" : ", ") + u;
    throw DocumentError("'" + name + "' is still used by " + list);
  }
  l.ForgetAllAttributes(true);
}

std::vector<std::string> Document::parameterUsers(const std::string& name) const {
  auto refersTo = [&](const std::string& text) {
    try {
      const auto refs = expressionReferences(text);
      return std::find(refs.begin(), refs.end(), name) != refs.end();
    } catch (const ExpressionError&) {
      return false;
    }
  };
  std::vector<std::string> out;
  for (const auto& p : userParameters())
    if (p.name != name && refersTo(p.expression)) out.push_back("parameter " + p.name);
  for (const auto& f : features()) {
    bool used = false;
    for (const auto& [k, v] : f.inputs)
      if (auto t = std::get_if<std::string>(&v); t && k.size() > 1 && k[0] == '=') used = used || refersTo(*t);
    if (!used && f.commandId == kCmdSketch)
      if (auto it = f.inputs.find("data"); it != f.inputs.end())
        if (auto data = std::get_if<std::string>(&it->second)) {
          try {
            for (const auto& c : sketch::Sketch::fromJson(*data).constraints)
              used = used || (!c.expression.empty() && refersTo(c.expression));
          } catch (const sketch::SketchError&) {
          }
        }
    if (used) out.push_back(f.name);
  }
  return out;
}

ExpressionEnv Document::expressionEnv() const { return currentParams().env; }

Document::ParamSet Document::paramSet(const std::vector<ModelParameter>& dims, const std::vector<UserParameter>& users,
                                      const std::vector<ModelParameter>& valueParams) const {
  ParamSet out;
  out.env.lengthUnit = parseUnit(lengthUnit()).value_or(Unit::Millimeter);
  // Copy the values so the lookup does not walk OCAF per name.
  auto values = std::make_shared<std::map<std::string, Quantity>>();
  auto text = [](double v) {
    std::ostringstream os;
    os.precision(17);
    os << v;
    return os.str();
  };
  for (const auto& p : users) {
    (*values)[p.name] = quantityOf(p.value, parseUnit(p.unit).value_or(Unit::None));
    out.text[p.name] = text(p.value);
  }
  for (const auto* list : {&dims, &valueParams})
    for (const auto& m : *list)
      if (!values->count(m.name)) {
        (*values)[m.name] = quantityOf(m.value, m.unit);
        out.text[m.name] = text(m.value);
      }
  out.env.lookup = [values](const std::string& n) -> std::optional<Quantity> {
    auto it = values->find(n);
    if (it == values->end()) return std::nullopt;
    return it->second;
  };
  return out;
}

Document::ParamSet Document::currentParams() const {
  return paramSet(sketchDimensions(sketches()), userParameters(), featureValueParameters());
}

double Document::evaluate(const std::string& text, Unit unit) const {
  const ExpressionEnv env = expressionEnv();
  const Unit expected = dimensionOf(unit) == Dimension::Length ? env.lengthUnit : unit;
  try {
    return tsr::evaluateExpression(text, expected, env);
  } catch (const ExpressionError& e) {
    throw DocumentError(e.what());
  }
}

double Document::evaluate(const std::string& text, Unit unit, const std::map<std::string, Quantity>& extra) const {
  ExpressionEnv env = expressionEnv();
  auto base = env.lookup;
  env.lookup = [base, &extra](const std::string& n) -> std::optional<Quantity> {
    if (auto it = extra.find(n); it != extra.end()) return it->second;
    return base(n);
  };
  const Unit expected = dimensionOf(unit) == Dimension::Length ? env.lengthUnit : unit;
  try {
    return tsr::evaluateExpression(text, expected, env);
  } catch (const ExpressionError& e) {
    throw DocumentError(e.what());
  }
}

// Read from the computed sketches (their data holds each dimension's
// evaluated value), so open, undo and redo need nothing extra.
std::vector<ModelParameter> Document::modelParameters() const {
  auto out = sketchDimensions(sketches());
  auto values = featureValueParameters();
  out.insert(out.end(), values.begin(), values.end());
  return out;
}

std::vector<ModelParameter> Document::sketchDimensions(const std::vector<SketchRecord>& sketchList) {
  // A sketch's named dimensions, remembered by its name and data: a replay
  // asks for every sketch's at every step, and parsing them again each time
  // grows with sketches x features.
  static std::mutex mutex;
  static std::unordered_map<std::string, std::vector<ModelParameter>> memo;
  std::vector<ModelParameter> out;
  for (const auto& rec : sketchList) {
    // The key: the name, the data's length and two independent hashes of it
    // (not the data itself, which would keep a copy of every sketch).
    std::uint64_t fnv = 1469598103934665603ull;
    for (unsigned char ch : rec.data) fnv = (fnv ^ ch) * 1099511628211ull;
    std::string key = rec.name + '\0' + std::to_string(rec.data.size()) + ':' +
                      std::to_string(std::hash<std::string>{}(rec.data)) + ':' + std::to_string(fnv);
    {
      std::lock_guard lock(mutex);
      if (const auto it = memo.find(key); it != memo.end()) {
        out.insert(out.end(), it->second.begin(), it->second.end());
        continue;
      }
    }
    std::vector<ModelParameter> mine;
    try {
      for (const auto& c : sketch::Sketch::fromJson(rec.data).constraints)
        if (!c.name.empty() && !c.driven && sketch::isDimension(c.type)) {
          const bool angle = c.type == sketch::ConstraintType::Angle;
          mine.push_back({c.name, c.expression, rec.name, c.value, angle, angle ? Unit::Degree : Unit::Millimeter, {}, {}});
        }
    } catch (const std::exception&) {
    }
    out.insert(out.end(), mine.begin(), mine.end());
    std::lock_guard lock(mutex);
    if (memo.size() > 20000) memo.clear();   // a bound: old sketch versions are not kept forever
    memo.emplace(std::move(key), std::move(mine));
  }
  return out;
}

// Feature values (an extrude's distance, a fillet's radius ...): each shown
// value has its name, as in the familiar Parameters table.
std::vector<ModelParameter> Document::featureValueParameters() const {
  std::vector<ModelParameter> out;
  if (!registry_) return out;
  for (const auto& f : features()) {
    const Command* cmd = registry_->find(f.commandId);
    if (!cmd || f.parameterNames.empty()) continue;
    for (const InputDef& d : cmd->def().inputs) {
      const auto n = f.parameterNames.find(d.id);
      if (n == f.parameterNames.end() || !isInputVisible(d, f.inputs)) continue;
      const auto it = f.inputs.find(d.id);
      if (it == f.inputs.end()) continue;
      double v = 0;
      if (const auto* x = std::get_if<double>(&it->second)) v = *x;
      else if (const auto* i = std::get_if<std::int64_t>(&it->second)) v = static_cast<double>(*i);
      else continue;
      const Unit u = d.type == InputType::Integer ? Unit::None : d.unit;
      out.push_back({n->second, inputExpression(f.inputs, d.id), f.name, v, dimensionOf(u) == Dimension::Angle, u,
                     d.id, d.label});
    }
  }
  return out;
}

void Document::nameFeatureParameters(int featureId, const Command& cmd, const Inputs& inputs) {
  if (cmd.def().id == kCmdSketch) return;   // a sketch's values are its dimensions
  Handle(TDataStd_NamedData) nd = featureData(doc_, featureId);
  auto names = parseNames(stringOf(nd, "params"));
  std::vector<std::string> taken;
  for (const auto& [k, v] : names) taken.push_back(v);
  bool changed = false;
  int next = 0;   // the number of the next free "dN", found once (it reads every sketch)
  for (const InputDef& d : cmd.def().inputs) {
    if (d.type != InputType::Real && d.type != InputType::Integer) continue;
    if (names.count(d.id) || !inputs.count(d.id) || !isInputVisible(d, inputs)) continue;
    if (next == 0) next = std::stoi(nextDimensionName(taken).substr(1));
    names[d.id] = "d" + std::to_string(next++);
    changed = true;
  }
  if (changed) nd->SetString("params", ext(joinNames(names)));
}

void Document::renameParameter(const std::string& name, const std::string& newName) {
  requireTransaction("renameParameter");
  if (newName == name) return;
  if (!isValidParameterName(newName))
    throw DocumentError("'" + newName + "' cannot be a parameter name (letters, digits and underscores; "
                        "not a unit or function name)");
  const auto models = modelParameters();
  auto taken = [&](const std::string& n) {
    if (userParameter(n)) return true;
    for (const auto& m : models)
      if (m.name == n) return true;
    return false;
  };
  if (!taken(name)) throw DocumentError("no parameter named '" + name + "'");
  if (taken(newName)) throw DocumentError("a parameter named '" + newName + "' already exists");
  // The parameter itself.
  if (const TDF_Label l = findParameterLabel(doc_, name); !l.IsNull()) TDataStd_Name::Set(l, ext(newName));
  for (const auto& f : features()) {
    Handle(TDataStd_NamedData) nd = featureData(doc_, f.id);
    auto names = f.parameterNames;
    bool renamed = false;
    for (auto& [k, v] : names)
      if (v == name) {
        v = newName;
        renamed = true;
      }
    if (renamed) nd->SetString("params", ext(joinNames(names)));
    // Expressions that use it, and a sketch dimension of that name.
    Inputs in = f.inputs;
    bool changed = false;
    for (auto& [k, v] : in) {
      auto* text = std::get_if<std::string>(&v);
      if (!text) continue;
      if (k.size() > 1 && k[0] == '=') {
        const std::string t = replaceIdentifier(*text, name, newName);
        changed = changed || t != *text;
        *text = t;
      } else if (k == "data" && f.commandId == kCmdSketch) {
        auto j = nlohmann::json::parse(*text, nullptr, false);
        if (j.is_discarded() || !j.contains("constraints")) continue;
        bool sk = false;
        for (auto& c : j["constraints"]) {
          if (c.contains("name") && c["name"] == name) {
            c["name"] = newName;
            sk = true;
          }
          if (c.contains("expr") && c["expr"].is_string()) {
            const std::string e = c["expr"], t = replaceIdentifier(e, name, newName);
            if (t != e) {
              c["expr"] = t;
              sk = true;
            }
          }
        }
        if (sk) {
          *text = j.dump();
          changed = true;
        }
      }
    }
    if (changed) nd->SetString("inputs", ext(toJson(in).dump()));
  }
  for (const auto& p : userParameters()) {
    const std::string t = replaceIdentifier(p.expression, name, newName);
    if (t == p.expression) continue;
    Handle(TDataStd_NamedData) nd;
    findParameterLabel(doc_, p.name).FindAttribute(TDataStd_NamedData::GetID(), nd);
    nd->SetString("expression", ext(t));
  }
  const auto favs = favoriteParameters();
  if (std::find(favs.begin(), favs.end(), name) != favs.end()) {
    setParameterFavorite(name, false);
    setParameterFavorite(newName, true);
  }
}

std::vector<std::string> Document::favoriteParameters() const {
  Handle(TDataStd_NamedData) nd;
  std::vector<std::string> out;
  if (!doc_->Main().FindChild(kFavoritesTag, true).FindAttribute(TDataStd_NamedData::GetID(), nd)) return out;
  std::stringstream ss(stringOf(nd, "list"));
  std::string item;
  while (std::getline(ss, item, ','))
    if (!item.empty()) out.push_back(item);
  return out;
}

void Document::setParameterFavorite(const std::string& name, bool favorite) {
  requireTransaction("setParameterFavorite");
  auto list = favoriteParameters();
  const auto it = std::find(list.begin(), list.end(), name);
  if (favorite == (it != list.end())) return;
  if (favorite) list.push_back(name);
  else list.erase(it);
  std::string joined;
  for (const auto& n : list) joined += (joined.empty() ? "" : ",") + n;
  const TDF_Label l = doc_->Main().FindChild(kFavoritesTag, true);
  Handle(TDataStd_NamedData) nd;
  if (!l.FindAttribute(TDataStd_NamedData::GetID(), nd)) nd = TDataStd_NamedData::Set(l);
  nd->SetString("list", ext(joined));
}

std::string Document::nextDimensionName(const std::vector<std::string>& alsoTaken) const {
  int top = 0;
  auto take = [&](const std::string& n) {
    if (n.size() < 2 || n.size() > 9 || n[0] != 'd') return;
    for (size_t i = 1; i < n.size(); ++i)
      if (!std::isdigit(static_cast<unsigned char>(n[i]))) return;
    top = std::max(top, std::stoi(n.substr(1)));
  };
  for (const auto& n : alsoTaken) take(n);
  for (const auto& p : userParameters()) take(p.name);
  // Every sketch feature, computed or not (rolled back, failed), keeps its names.
  for (const auto& f : features()) {
    for (const auto& [k, n] : f.parameterNames) take(n);
    if (f.commandId != "tsr.sketch.create") continue;
    const auto it = f.inputs.find("data");
    const auto* data = it == f.inputs.end() ? nullptr : std::get_if<std::string>(&it->second);
    if (!data) continue;
    try {
      for (const auto& c : sketch::Sketch::fromJson(*data).constraints) take(c.name);
    } catch (const std::exception&) {
    }
  }
  return "d" + std::to_string(top + 1);
}

void Document::reevaluateParameters() {
  const auto params = userParameters();
  std::map<std::string, size_t> index;
  for (size_t i = 0; i < params.size(); ++i) index[params[i].name] = i;
  std::vector<int> state(params.size(), 0);   // 0 new, 1 evaluating, 2 done
  std::vector<double> values(params.size(), 0.0);
  const Unit docLength = parseUnit(lengthUnit()).value_or(Unit::Millimeter);
  auto unitOf = [&](size_t i) { return parseUnit(params[i].unit).value_or(Unit::None); };

  std::function<Quantity(size_t)> eval = [&](size_t i) -> Quantity {
    if (state[i] == 2) return quantityOf(values[i], unitOf(i));
    if (state[i] == 1) throw DocumentError("parameter '" + params[i].name + "' refers to itself");
    state[i] = 1;
    ExpressionEnv env;
    env.lengthUnit = docLength;
    env.lookup = [&](const std::string& n) -> std::optional<Quantity> {
      auto it = index.find(n);
      if (it == index.end()) return std::nullopt;
      return eval(it->second);
    };
    try {
      values[i] = tsr::evaluateExpression(params[i].expression, unitOf(i), env);
    } catch (const ExpressionError& e) {
      throw DocumentError(params[i].name + ": " + e.what());
    }
    state[i] = 2;
    return quantityOf(values[i], unitOf(i));
  };
  for (size_t i = 0; i < params.size(); ++i) (void)eval(i);

  for (size_t i = 0; i < params.size(); ++i) {
    if (params[i].value == values[i]) continue;
    Handle(TDataStd_NamedData) nd;
    if (findParameterLabel(doc_, params[i].name).FindAttribute(TDataStd_NamedData::GetID(), nd))
      nd->SetReal("value", values[i]);
  }
}

void Document::evaluateFeatureExpressions(const Command& cmd, Inputs& in, const ExpressionEnv* env) const {
  const Inputs original = in;
  for (const auto& [k, v] : original) {
    if (k.size() < 2 || k[0] != '=') continue;
    const auto* text = std::get_if<std::string>(&v);
    const InputDef* d = cmd.def().input(k.substr(1));
    if (!text || !d || (d->type != InputType::Real && d->type != InputType::Integer)) continue;
    double x = 0;
    try {
      if (env) {
        const Unit expected = dimensionOf(d->unit) == Dimension::Length ? env->lengthUnit : d->unit;
        try {
          x = tsr::evaluateExpression(*text, expected, *env);
        } catch (const ExpressionError& e) {
          throw DocumentError(e.what());
        }
      } else {
        x = evaluate(*text, d->unit);
      }
    } catch (const DocumentError& e) {
      throw DocumentError(d->label + ": " + e.what());
    }
    Value value = x;
    if (d->type == InputType::Integer) {
      const double n = std::round(x);
      if (std::abs(n - x) > 1e-9) throw DocumentError(d->label + ": must be a whole number");
      value = static_cast<std::int64_t>(n);
    }
    if (auto err = checkInputValue(*d, value); !err.empty()) throw DocumentError(err);
    in[d->id] = value;
  }
}

std::vector<Body> Document::bodies() const {
  std::vector<Body> out;
  Handle(TDataStd_NamedData) names;
  doc_->Main().FindChild(kBodyNamesTag, false).FindAttribute(TDataStd_NamedData::GetID(), names);
  Handle(TDataStd_NamedData) looks;
  const TDF_Label looksLabel = doc_->Main().FindChild(kBodyLooksTag, false);
  if (!looksLabel.IsNull()) looksLabel.FindAttribute(TDataStd_NamedData::GetID(), looks);
  for (TDF_ChildIterator it(doc_->Main().FindChild(kBodiesTag, false)); it.More(); it.Next()) {
    Handle(TNaming_NamedShape) ns;
    if (!it.Value().FindAttribute(TNaming_NamedShape::GetID(), ns) || ns->IsEmpty()) continue;
    const std::string n = nameOf(it.Value());
    std::string shown = names.IsNull() ? std::string() : stringOf(names, ("show:" + n).c_str());
    Body b{n, ns->Get(), shown.empty() ? n : shown, {}, {}, {}, {}, {}};
    // Sheet metal: child label 1 holds the rules (name) and the flat shape.
    const TDF_Label sheetLabel = it.Value().FindChild(1, false);
    if (!sheetLabel.IsNull()) {
      Handle(TDataStd_Name) js;
      if (sheetLabel.FindAttribute(TDataStd_Name::GetID(), js)) b.sheet = utf8(js->Get());
      Handle(TNaming_NamedShape) fs;
      if (sheetLabel.FindAttribute(TNaming_NamedShape::GetID(), fs) && !fs->IsEmpty()) b.flat = fs->Get();
      const TDF_Label foldedLabel = sheetLabel.FindChild(1, false);
      Handle(TNaming_NamedShape) ff;
      if (!foldedLabel.IsNull() && foldedLabel.FindAttribute(TNaming_NamedShape::GetID(), ff) && !ff->IsEmpty())
        b.sheetFolded = ff->Get();
    }
    if (!looks.IsNull()) {
      b.color = stringOf(looks, ("color:" + n).c_str());
      b.material = stringOf(looks, ("material:" + n).c_str());
      // "ref<TAB>#rrggbb" lines.
      std::stringstream ss(stringOf(looks, ("faces:" + n).c_str()));
      for (std::string line; std::getline(ss, line);)
        if (const auto tab = line.find('\t'); tab != std::string::npos)
          b.faceColors.emplace_back(line.substr(0, tab), line.substr(tab + 1));
    }
    out.push_back(std::move(b));
  }
  return out;
}

const std::vector<PhysicalMaterial>& physicalMaterials() {
  // Typical values (handbook figures for common grades).
  //  name               density  look       E (GPa) nu    yield  UTS (MPa) k (W/m K)
  static const std::vector<PhysicalMaterial> list = {
      {"Steel", 7.85, "#8c9198", 200, 0.29, 250, 400, 50},
      {"Stainless Steel", 8.00, "#b8bcc2", 193, 0.29, 215, 505, 16},
      {"Aluminum", 2.70, "#c9ced4", 69, 0.33, 276, 310, 167},
      {"Brass", 8.50, "#c8a648", 100, 0.34, 200, 350, 120},
      {"Copper", 8.96, "#c27a4e", 117, 0.34, 70, 220, 390},
      {"Titanium", 4.43, "#8f8a85", 114, 0.34, 880, 950, 7},
      {"Cast Iron", 7.20, "#5d6066", 110, 0.26, 0, 200, 52},
      {"ABS Plastic", 1.04, "#e6e6e0", 2.2, 0.35, 40, 44, 0.17},
      {"PLA", 1.24, "#f2f2ee", 3.5, 0.36, 60, 65, 0.13},
      {"PETG", 1.27, "#d8e8ef", 2.1, 0.38, 50, 53, 0.2},
      {"Nylon", 1.14, "#efe9dc", 2.7, 0.39, 45, 75, 0.25},
      {"Polycarbonate", 1.20, "#dfe8f0", 2.4, 0.37, 62, 70, 0.2},
      {"Rubber", 1.10, "#2e2e30", 0.05, 0.49, 0, 15, 0.16},
      {"Glass", 2.50, "#cfe3ea", 70, 0.22, 0, 45, 1.0},
      {"Oak", 0.75, "#a8763e", 11, 0.35, 0, 90, 0.17},
      {"Pine", 0.50, "#d9b27a", 9, 0.35, 0, 70, 0.12},
      {"Concrete", 2.40, "#a3a29c", 30, 0.2, 0, 3, 1.7},
  };
  return list;
}

const PhysicalMaterial* findMaterial(const std::string& name) {
  for (const auto& m : physicalMaterials())
    if (m.name == name) return &m;
  return nullptr;
}

namespace {
std::string libraryPath() {
  if (const char* p = std::getenv("TESSERA_MATERIALS"); p && *p) return p;
  if (const char* x = std::getenv("XDG_DATA_HOME"); x && *x) return std::string(x) + "/tessera/materials.json";
  const char* home = std::getenv("HOME");
  return std::string(home ? home : ".") + "/.local/share/tessera/materials.json";
}

void checkMaterial(const PhysicalMaterial& m) {
  if (m.name.empty()) throw DocumentError("Material: give it a name");
  if (!(m.density > 0)) throw DocumentError("Material: the density must be more than zero");
  const bool ok = m.color.size() == 7 && m.color[0] == '#' &&
                  std::all_of(m.color.begin() + 1, m.color.end(), [](char c) { return std::isxdigit(static_cast<unsigned char>(c)); });
  if (!ok) throw DocumentError("Material: a colour is written #rrggbb");
  for (double v : {m.youngs, m.yield, m.tensile, m.conductivity})
    if (v < 0) throw DocumentError("Material: a property cannot be negative");
  if (m.poisson < 0 || m.poisson >= 0.5) throw DocumentError("Material: Poisson's ratio is from 0 to under 0.5");
}

void writeLibrary(const std::vector<PhysicalMaterial>& list) {
  nlohmann::json j = nlohmann::json::array();
  for (const auto& m : list)
    j.push_back({{"name", m.name}, {"density", m.density}, {"color", m.color}, {"youngs", m.youngs},
                 {"poisson", m.poisson}, {"yield", m.yield}, {"tensile", m.tensile}, {"conductivity", m.conductivity}});
  const std::filesystem::path p(libraryPath());
  std::error_code ec;
  if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path(), ec);
  std::ofstream out(p);
  if (!out) throw DocumentError("Material library: cannot write " + p.string());
  out << j.dump(2) << '\n';
}
} // namespace

std::vector<PhysicalMaterial> libraryMaterials() {
  std::vector<PhysicalMaterial> out;
  std::ifstream in(libraryPath());
  if (!in) return out;
  try {
    const auto j = nlohmann::json::parse(in);
    for (const auto& e : j)
      out.push_back({e.value("name", std::string()), e.value("density", 1.0), e.value("color", std::string("#b0b4ba")),
                     e.value("youngs", 0.0), e.value("poisson", 0.0), e.value("yield", 0.0), e.value("tensile", 0.0),
                     e.value("conductivity", 0.0)});
  } catch (const std::exception&) {   // an unreadable library: as if empty
  }
  return out;
}

void saveLibraryMaterial(const PhysicalMaterial& m, const std::string& oldName) {
  checkMaterial(m);
  if (findMaterial(m.name)) throw DocumentError("Material: '" + m.name + "' is a built-in material; give yours another name");
  auto list = libraryMaterials();
  std::erase_if(list, [&](const PhysicalMaterial& x) { return x.name == m.name || (!oldName.empty() && x.name == oldName); });
  list.push_back(m);
  writeLibrary(list);
}

void removeLibraryMaterial(const std::string& name) {
  auto list = libraryMaterials();
  const auto before = list.size();
  std::erase_if(list, [&](const PhysicalMaterial& x) { return x.name == name; });
  if (list.size() == before) throw DocumentError("Material: no material named '" + name + "' in the library");
  writeLibrary(list);
}

// "#rrggbb", optionally followed by ";matte", ";glossy" or ";metal".
bool appearanceSpecOk(const std::string& spec) {
  const std::string hex = spec.substr(0, spec.find(';'));
  const std::string finish = spec.find(';') == std::string::npos ? std::string() : spec.substr(spec.find(';') + 1);
  const bool hexOk = hex.size() == 7 && hex[0] == '#' &&
                     std::all_of(hex.begin() + 1, hex.end(), [](char c) { return std::isxdigit(static_cast<unsigned char>(c)); });
  return hexOk && (finish.empty() || finish == "matte" || finish == "glossy" || finish == "metal");
}

void Document::setBodyColor(const std::string& name, const std::string& color) {
  requireTransaction("setBodyColor");
  const std::string internal = bodyName(name);
  if (!body(internal)) throw DocumentError("no body named '" + name + "'");
  if (!color.empty() && !appearanceSpecOk(color))
    throw DocumentError("Appearance: a colour is written #rrggbb, optionally ;matte, ;glossy or ;metal");
  Handle(TDataStd_NamedData) nd;
  const TDF_Label l = doc_->Main().FindChild(kBodyLooksTag, true);
  if (!l.FindAttribute(TDataStd_NamedData::GetID(), nd)) nd = TDataStd_NamedData::Set(l);
  nd->SetString(ext("color:" + internal), ext(color));
}

void Document::setFaceColor(const std::string& name, const std::string& faces, const std::string& color) {
  requireTransaction("setFaceColor");
  const std::string internal = bodyName(name);
  const auto b = body(internal);
  if (!b) throw DocumentError("no body named '" + name + "'");
  if (!color.empty() && !appearanceSpecOk(color))
    throw DocumentError("Appearance: a colour is written #rrggbb, optionally ;matte, ;glossy or ;metal");
  std::vector<TopoDS_Shape> picked;
  try {
    picked = kernel::resolveFaces(b->shape, faces);
  } catch (const kernel::KernelError& e) {
    throw DocumentError(std::string("Appearance: ") + e.what());
  }
  if (picked.empty()) throw DocumentError("Appearance: no face picked");
  // Earlier colours of the same faces give way.
  std::vector<std::pair<std::string, std::string>> kept;
  for (const auto& [ref, c] : b->faceColors) {
    bool same = false;
    try {
      for (const auto& f : kernel::resolveFaces(b->shape, ref))
        same = same || std::any_of(picked.begin(), picked.end(), [&](const TopoDS_Shape& p) { return p.IsSame(f); });
    } catch (const kernel::KernelError&) {   // that face is gone: drop it
      same = true;
    }
    if (!same) kept.emplace_back(ref, c);
  }
  if (!color.empty())
    for (const auto& f : picked) kept.emplace_back(kernel::faceReference(b->shape, f), color);
  std::string text;
  for (const auto& [ref, c] : kept) text += ref + "\t" + c + "\n";
  Handle(TDataStd_NamedData) nd;
  const TDF_Label l = doc_->Main().FindChild(kBodyLooksTag, true);
  if (!l.FindAttribute(TDataStd_NamedData::GetID(), nd)) nd = TDataStd_NamedData::Set(l);
  nd->SetString(ext("faces:" + internal), ext(text));
}

void Document::setBodyMaterial(const std::string& name, const std::string& material) {
  requireTransaction("setBodyMaterial");
  const std::string internal = bodyName(name);
  if (!body(internal)) throw DocumentError("no body named '" + name + "'");
  const auto m = material.empty() ? std::nullopt : this->material(material);
  if (!material.empty() && !m) throw DocumentError("Physical Material: no material named '" + material + "'");
  Handle(TDataStd_NamedData) nd;
  const TDF_Label l = doc_->Main().FindChild(kBodyLooksTag, true);
  if (!l.FindAttribute(TDataStd_NamedData::GetID(), nd)) nd = TDataStd_NamedData::Set(l);
  nd->SetString(ext("material:" + internal), ext(material));
  // A material of your own travels with the design.
  if (m && !findMaterial(m->name)) {
    // "density|colour|E|nu|yield|UTS|k" (older designs: the first two only).
    char text[64];
    std::snprintf(text, sizeof text, "%.17g|", m->density);
    std::string value = std::string(text) + m->color;
    for (double v : {m->youngs, m->poisson, m->yield, m->tensile, m->conductivity}) {
      std::snprintf(text, sizeof text, "|%.17g", v);
      value += text;
    }
    nd->SetString(ext("mat:" + m->name), ext(value));
  }
}

std::vector<PhysicalMaterial> Document::designMaterials() const {
  std::vector<PhysicalMaterial> out;
  Handle(TDataStd_NamedData) nd;
  const TDF_Label l = doc_->Main().FindChild(kBodyLooksTag, false);
  if (l.IsNull() || !l.FindAttribute(TDataStd_NamedData::GetID(), nd) || !nd->HasStrings()) return out;
  for (TDataStd_DataMapIteratorOfDataMapOfStringString it(nd->GetStringsContainer()); it.More(); it.Next()) {
    const std::string key = TCollection_AsciiString(it.Key()).ToCString();
    if (key.rfind("mat:", 0) != 0) continue;
    const std::string value = TCollection_AsciiString(it.Value()).ToCString();
    std::vector<std::string> f;
    std::stringstream ss(value);
    for (std::string part; std::getline(ss, part, '|');) f.push_back(part);
    if (f.size() < 2) continue;
    auto num = [&](size_t i) { return i < f.size() ? std::atof(f[i].c_str()) : 0.0; };
    out.push_back({key.substr(4), num(0), f[1], num(2), num(3), num(4), num(5), num(6)});
  }
  std::sort(out.begin(), out.end(), [](const PhysicalMaterial& a, const PhysicalMaterial& b) { return a.name < b.name; });
  return out;
}

std::optional<PhysicalMaterial> Document::material(const std::string& name) const {
  if (const auto* m = findMaterial(name)) return *m;
  for (const auto& m : designMaterials())
    if (m.name == name) return m;
  for (const auto& m : libraryMaterials())
    if (m.name == name) return m;
  return std::nullopt;
}

std::string Document::bodyName(const std::string& nameOrAlias) const {
  for (const auto& b : bodies())
    if (b.name == nameOrAlias) return b.name;
  Handle(TDataStd_NamedData) names;
  if (doc_->Main().FindChild(kBodyNamesTag, false).FindAttribute(TDataStd_NamedData::GetID(), names)) {
    const std::string internal = stringOf(names, ("alias:" + nameOrAlias).c_str());
    if (!internal.empty()) return internal;
  }
  return nameOrAlias;
}

void Document::renameBody(const std::string& name, const std::string& newName) {
  requireTransaction("renameBody");
  const std::string internal = bodyName(name);
  if (!body(internal)) throw DocumentError("no body named '" + name + "'");
  if (newName.empty()) throw DocumentError("a body needs a name");
  for (const auto& b : bodies())
    if (b.name != internal && (b.name == newName || b.display == newName))
      throw DocumentError("there is already a body named '" + newName + "'");
  const TDF_Label l = doc_->Main().FindChild(kBodyNamesTag, true);
  Handle(TDataStd_NamedData) names;
  if (!l.FindAttribute(TDataStd_NamedData::GetID(), names)) names = TDataStd_NamedData::Set(l);
  names->SetString(ext("show:" + internal), ext(newName));
  names->SetString(ext("alias:" + newName), ext(internal));
}

namespace {
// Replaces `from` by `to` in every string input of every feature: whole
// values and items of ';' lists.
void replaceReferences(Document& doc, const std::string& from, const std::string& to) {
  for (const auto& f : doc.features()) {
    Inputs in = f.inputs;
    bool changed = false;
    for (auto& [k, v] : in) {
      auto* s = std::get_if<std::string>(&v);
      if (!s || s->empty()) continue;
      std::string out;
      size_t start = 0;
      bool hit = false;
      while (start <= s->size()) {
        const size_t end = std::min(s->find(';', start), s->size());
        std::string item = s->substr(start, end - start);
        if (item == from) {
          item = to;
          hit = true;
        }
        out += (start ? ";" : "") + item;
        start = end + 1;
      }
      if (hit) {
        *s = out;
        changed = true;
      }
    }
    if (changed) doc.setFeatureInputs(f.id, in);
  }
}
} // namespace

void Document::renameSketch(const std::string& name, const std::string& newName) {
  requireTransaction("renameSketch");
  if (!sketch(name)) throw DocumentError("no sketch named '" + name + "'");
  if (newName.empty()) throw DocumentError("a sketch needs a name");
  if (sketch(newName)) throw DocumentError("there is already a sketch named '" + newName + "'");
  for (const auto& f : features())
    if (f.name == name && f.commandId == "tsr.sketch.create") {
      Inputs in = f.inputs;
      in["name"] = newName;   // the sketch keeps this name on every replay
      setFeatureInputs(f.id, in);
      TDataStd_Name::Set(doc_->Main().FindChild(kFeaturesTag, false).FindChild(f.id, false), ext(newName));
    }
  replaceReferences(*this, name, newName);
}

void Document::renameFeature(int id, const std::string& newName) {
  requireTransaction("renameFeature");
  const auto f = feature(id);
  if (!f) throw DocumentError("no feature with id " + std::to_string(id));
  if (f->commandId == "tsr.sketch.create") return renameSketch(f->name, newName);
  if (newName.empty()) throw DocumentError("a feature needs a name");
  for (const auto& g : features())
    if (g.id != id && g.name == newName) throw DocumentError("there is already a feature named '" + newName + "'");
  TDataStd_Name::Set(doc_->Main().FindChild(kFeaturesTag, false).FindChild(id, false), ext(newName));
  replaceReferences(*this, f->name, newName);
}

void Document::addBody(const std::string& name, const TopoDS_Shape& shape) {
  requireTransaction("addBody");
  if (shape.IsNull()) throw DocumentError("cannot add a null body");
  const TDF_Label l = doc_->Main().FindChild(kBodiesTag, false).NewChild();
  TDataStd_Name::Set(l, ext(name));
  TNaming_Builder(l).Generated(shape);
}

std::optional<Body> Document::body(const std::string& name) const {
  const std::string internal = bodyName(name);   // a renamed body answers to its new name too
  for (auto& b : bodies())
    if (b.name == internal) return b;
  return std::nullopt;
}

void Document::replaceBody(const std::string& name, const TopoDS_Shape& shape) {
  requireTransaction("replaceBody");
  if (shape.IsNull()) throw DocumentError("cannot set a null body");
  const TDF_Label l = findBodyLabel(doc_, bodyName(name));
  if (l.IsNull()) throw DocumentError("no body named '" + name + "'");
  TNaming_Builder(l).Generated(shape);
}

void Document::removeBody(const std::string& name) {
  requireTransaction("removeBody");
  const TDF_Label l = findBodyLabel(doc_, bodyName(name));
  if (l.IsNull()) throw DocumentError("no body named '" + name + "'");
  l.ForgetAllAttributes(true);
}

void Document::setBodySheet(const std::string& name, const std::string& json, const TopoDS_Shape& flat,
                            const TopoDS_Shape& folded) {
  requireTransaction("setBodySheet");
  const TDF_Label l = findBodyLabel(doc_, bodyName(name));
  if (l.IsNull()) throw DocumentError("no body named '" + name + "'");
  const TDF_Label c = l.FindChild(1, true);
  c.ForgetAllAttributes(true);
  if (json.empty()) return;
  TDataStd_Name::Set(c, ext(json));
  if (!flat.IsNull()) TNaming_Builder(c).Generated(flat);
  if (!folded.IsNull()) TNaming_Builder(c.FindChild(1, true)).Generated(folded);
}

// Names a feature made are kept with it ("made"), so a body keeps its name
// however the timeline is replayed: with features before it suppressed,
// rolled back, reordered or edited. A name once given is not given to another
// feature's body, even after its body is consumed (as in the familiar tool).
std::string Document::nextBodyName() {
  int top = 0;
  std::set<std::string> live;
  for (const auto& b : bodies()) {
    top = std::max(top, bodyNumber(b.name));
    live.insert(b.name);
  }
  Handle(TDataStd_NamedData) mine;
  if (namingFeature_ > 0) {
    mine = featureData(doc_, namingFeature_);
    for (const auto& n : splitNames(stringOf(mine, "made")))
      if (!live.count(n)) return n;
  }
  // Designs from before names were kept: as they were named then.
  if (!(namingFeature_ > 0 && namingLegacy_))
    for (TDF_ChildIterator it(doc_->Main().FindChild(kFeaturesTag, false)); it.More(); it.Next()) {
      Handle(TDataStd_NamedData) nd;
      if (!it.Value().FindAttribute(TDataStd_NamedData::GetID(), nd)) continue;
      for (const auto& n : splitNames(stringOf(nd, "made"))) top = std::max(top, bodyNumber(n));
    }
  const std::string name = "Body" + std::to_string(top + 1);
  if (!mine.IsNull()) {
    const std::string was = stringOf(mine, "made");
    mine->SetString("made", ext(was.empty() ? name : was + ';' + name));
  }
  return name;
}

std::string Document::lengthUnit() const {
  Handle(TDataStd_NamedData) nd;
  if (doc_->Main().FindAttribute(TDataStd_NamedData::GetID(), nd)) {
    const std::string u = stringOf(nd, "lengthUnit");
    if (!u.empty()) return u;
  }
  return "mm";
}

void Document::setLengthUnit(const std::string& unit) {
  requireTransaction("setLengthUnit");
  if (unit != "mm" && unit != "in" && unit != "cm" && unit != "m")
    throw DocumentError("unsupported length unit '" + unit + "'");
  TDataStd_NamedData::Set(doc_->Main())->SetString("lengthUnit", ext(unit));
}

std::vector<SketchRecord> Document::sketches() const {
  std::vector<SketchRecord> out;
  for (TDF_ChildIterator it(doc_->Main().FindChild(kSketchesTag, false)); it.More(); it.Next()) {
    Handle(TDataStd_NamedData) nd;
    if (!it.Value().FindAttribute(TDataStd_NamedData::GetID(), nd)) continue;
    SketchRecord s;
    s.name = nameOf(it.Value());
    s.plane = stringOf(nd, "plane");
    s.offset = nd->HasReal("offset") ? nd->GetReal("offset") : 0.0;
    s.data = stringOf(nd, "data");
    out.push_back(std::move(s));
  }
  return out;
}

std::optional<SketchRecord> Document::sketch(const std::string& name) const {
  for (auto& s : sketches())
    if (s.name == name) return s;
  return std::nullopt;
}

void Document::setSketch(const SketchRecord& s) {
  requireTransaction("setSketch");
  TDF_Label l;
  for (TDF_ChildIterator it(doc_->Main().FindChild(kSketchesTag, false)); it.More(); it.Next())
    if (it.Value().IsAttribute(TDataStd_NamedData::GetID()) && nameOf(it.Value()) == s.name) l = it.Value();
  if (l.IsNull()) l = doc_->Main().FindChild(kSketchesTag, false).NewChild();
  TDataStd_Name::Set(l, ext(s.name));
  Handle(TDataStd_NamedData) nd = TDataStd_NamedData::Set(l);
  nd->SetString("plane", ext(s.plane));
  nd->SetReal("offset", s.offset);
  nd->SetString("data", ext(s.data));
}

std::string Document::nextSketchName() const {
  // Never reuse a name a feature still carries (an extrude may refer to it).
  const auto fs = features();
  for (int n = 1;; ++n) {
    const std::string name = "Sketch" + std::to_string(n);
    if (sketch(name)) continue;
    if (std::any_of(fs.begin(), fs.end(), [&](const Feature& f) { return f.name == name; })) continue;
    return name;
  }
}

std::vector<ConstructionPlane> Document::planes() const {
  std::vector<ConstructionPlane> out;
  for (TDF_ChildIterator it(doc_->Main().FindChild(kPlanesTag, false)); it.More(); it.Next()) {
    Handle(TDataStd_NamedData) nd;
    if (!it.Value().FindAttribute(TDataStd_NamedData::GetID(), nd)) continue;
    out.push_back({nameOf(it.Value()), stringOf(nd, "spec")});
  }
  return out;
}

std::optional<ConstructionPlane> Document::plane(const std::string& name) const {
  for (auto& p : planes())
    if (p.name == name) return p;
  return std::nullopt;
}

void Document::setPlane(const ConstructionPlane& p) {
  requireTransaction("setPlane");
  TDF_Label l;
  for (TDF_ChildIterator it(doc_->Main().FindChild(kPlanesTag, false)); it.More(); it.Next())
    if (it.Value().IsAttribute(TDataStd_NamedData::GetID()) && nameOf(it.Value()) == p.name) l = it.Value();
  if (l.IsNull()) l = doc_->Main().FindChild(kPlanesTag, false).NewChild();
  TDataStd_Name::Set(l, ext(p.name));
  TDataStd_NamedData::Set(l)->SetString("spec", ext(p.spec));
}

std::string Document::nextPlaneName() const {
  const auto fs = features();
  for (int n = 1;; ++n) {
    const std::string name = "Plane" + std::to_string(n);
    if (plane(name)) continue;
    if (std::any_of(fs.begin(), fs.end(), [&](const Feature& f) { return f.name == name; })) continue;
    return name;
  }
}

gp_Ax3 Document::planeFrame(const std::string& spec, double offset) const {
  // A flat body face: "face:<body>|<face reference>", found again on the
  // body as it is now (a plane picked from a face follows it).
  if (spec.rfind("face:", 0) == 0) {
    const auto bar = spec.find('|');
    const auto b = bar == std::string::npos ? std::nullopt : body(spec.substr(5, bar - 5));
    if (!b) throw DocumentError("plane: the body of that face no longer exists");
    std::vector<TopoDS_Shape> faces;
    try {
      faces = kernel::resolveFaces(b->shape, spec.substr(bar + 1));
    } catch (const kernel::KernelError& e) {
      throw DocumentError(std::string("plane: ") + e.what());
    }
    if (faces.empty()) throw DocumentError("plane: that face no longer exists");
    const TopoDS_Face face = TopoDS::Face(faces.front());
    BRepAdaptor_Surface s(face, true);
    if (s.GetType() != GeomAbs_Plane) throw DocumentError("plane: that face is not flat");
    gp_Ax3 frame = s.Plane().Position();
    if (face.Orientation() == TopAbs_REVERSED) frame = gp_Ax3(frame.Location(), frame.Direction().Reversed(), frame.XDirection());
    // Its origin: the world origin's foot on the plane (as a sketch on the face has it).
    const gp_Vec d(frame.Location(), gp_Pnt(0, 0, 0));
    frame.SetLocation(gp_Pnt(0, 0, 0).Translated(-gp_Vec(frame.Direction()) * d.Dot(gp_Vec(frame.Direction()))));
    frame.Translate(gp_Vec(frame.Direction()) * offset);
    return frame;
  }
  try {
    if (const auto p = plane(spec)) return sketch::planeFrame(p->spec, offset);
    return sketch::planeFrame(spec, offset);
  } catch (const sketch::SketchError& e) {
    throw DocumentError(e.what());
  }
}

namespace {
TDF_Label namedChild(const Handle(TDocStd_Document)& doc, int tag, const std::string& name) {
  for (TDF_ChildIterator it(doc->Main().FindChild(tag, false)); it.More(); it.Next())
    if (it.Value().IsAttribute(TDataStd_NamedData::GetID()) && nameOf(it.Value()) == name) return it.Value();
  return {};
}
double realOf(const Handle(TDataStd_NamedData)& nd, const char* key) {
  const TCollection_ExtendedString k(key);
  return nd->HasReal(k) ? nd->GetReal(k) : 0.0;
}
// A free name "<base><n>": not used by an existing item or by a feature.
template <class Exists>
std::string freeName(const std::vector<Feature>& fs, const char* base, Exists exists) {
  for (int n = 1;; ++n) {
    const std::string name = base + std::to_string(n);
    if (exists(name)) continue;
    if (std::any_of(fs.begin(), fs.end(), [&](const Feature& f) { return f.name == name; })) continue;
    return name;
  }
}
} // namespace

std::vector<ConstructionAxis> Document::axes() const {
  std::vector<ConstructionAxis> out;
  for (TDF_ChildIterator it(doc_->Main().FindChild(kAxesTag, false)); it.More(); it.Next()) {
    Handle(TDataStd_NamedData) nd;
    if (!it.Value().FindAttribute(TDataStd_NamedData::GetID(), nd)) continue;
    try {
      out.push_back({nameOf(it.Value()), gp_Ax1(gp_Pnt(realOf(nd, "ox"), realOf(nd, "oy"), realOf(nd, "oz")),
                                                gp_Dir(realOf(nd, "dx"), realOf(nd, "dy"), realOf(nd, "dz")))});
    } catch (const Standard_Failure&) {
    }
  }
  return out;
}

std::optional<ConstructionAxis> Document::axis(const std::string& name) const {
  for (auto& a : axes())
    if (a.name == name) return a;
  return std::nullopt;
}

void Document::setAxis(const ConstructionAxis& a) {
  requireTransaction("setAxis");
  TDF_Label l = namedChild(doc_, kAxesTag, a.name);
  if (l.IsNull()) l = doc_->Main().FindChild(kAxesTag, false).NewChild();
  TDataStd_Name::Set(l, ext(a.name));
  Handle(TDataStd_NamedData) nd = TDataStd_NamedData::Set(l);
  const gp_Pnt o = a.axis.Location();
  const gp_Dir d = a.axis.Direction();
  nd->SetReal("ox", o.X());
  nd->SetReal("oy", o.Y());
  nd->SetReal("oz", o.Z());
  nd->SetReal("dx", d.X());
  nd->SetReal("dy", d.Y());
  nd->SetReal("dz", d.Z());
}

std::string Document::nextAxisName() const {
  return freeName(features(), "Axis", [&](const std::string& n) { return axis(n).has_value(); });
}

gp_Ax1 Document::axisFrame(const std::string& spec) const {
  if (spec == "X") return gp::OX();
  if (spec == "Y") return gp::OY();
  if (spec == "Z" || spec.empty()) return gp::OZ();
  if (const auto a = axis(spec)) return a->axis;
  // A body edge: "edge:<body>|<edge reference>": a straight edge's line, or
  // the axis of a round one.
  if (spec.rfind("edge:", 0) == 0) {
    const auto bar = spec.find('|');
    const auto b = bar == std::string::npos ? std::nullopt : body(spec.substr(5, bar - 5));
    if (!b) throw DocumentError("axis: the body of that edge no longer exists");
    try {
      const auto edges = kernel::resolveEdges(b->shape, spec.substr(bar + 1));
      if (edges.empty()) throw DocumentError("axis: that edge no longer exists");
      BRepAdaptor_Curve c(TopoDS::Edge(edges.front()));
      if (c.GetType() == GeomAbs_Line) return gp_Ax1(c.Value(c.FirstParameter()), c.Line().Direction());
      if (c.GetType() == GeomAbs_Circle) return c.Circle().Axis();
      throw DocumentError("axis: pick a straight or round edge");
    } catch (const kernel::KernelError& e) {
      throw DocumentError(std::string("axis: ") + e.what());
    }
  }
  // A body face: "face:<body>|<face reference>": a cylinder's, cone's or
  // torus's axis (Revolve about a hole, a pattern round a boss).
  if (spec.rfind("face:", 0) == 0) {
    const auto bar = spec.find('|');
    const auto b = bar == std::string::npos ? std::nullopt : body(spec.substr(5, bar - 5));
    if (!b) throw DocumentError("axis: the body of that face no longer exists");
    try {
      const auto faces = kernel::resolveFaces(b->shape, spec.substr(bar + 1));
      if (faces.empty()) throw DocumentError("axis: that face no longer exists");
      BRepAdaptor_Surface s(TopoDS::Face(faces.front()));
      switch (s.GetType()) {
        case GeomAbs_Cylinder: return s.Cylinder().Axis();
        case GeomAbs_Cone: return s.Cone().Axis();
        case GeomAbs_Torus: return s.Torus().Axis();
        case GeomAbs_SurfaceOfRevolution: return s.AxeOfRevolution();
        default: throw DocumentError("axis: pick a round face (cylinder, cone or torus)");
      }
    } catch (const kernel::KernelError& e) {
      throw DocumentError(std::string("axis: ") + e.what());
    }
  }
  throw DocumentError("unknown axis '" + spec + "'");
}

std::vector<Component> Document::components() const {
  std::vector<Component> out;
  for (TDF_ChildIterator it(doc_->Main().FindChild(kComponentsTag, false)); it.More(); it.Next()) {
    Handle(TDataStd_NamedData) nd;
    if (!it.Value().FindAttribute(TDataStd_NamedData::GetID(), nd)) continue;
    Component c;
    c.name = nameOf(it.Value());
    std::stringstream ss(stringOf(nd, "bodies"));
    std::string b;
    while (std::getline(ss, b, ';'))
      if (!b.empty()) c.bodies.push_back(b);
    c.rigid = stringOf(nd, "rigid") == "1";
    out.push_back(std::move(c));
  }
  return out;
}

std::optional<Component> Document::component(const std::string& name) const {
  for (auto& c : components())
    if (c.name == name) return c;
  return std::nullopt;
}

void Document::setComponent(const Component& c) {
  requireTransaction("setComponent");
  TDF_Label l = namedChild(doc_, kComponentsTag, c.name);
  if (l.IsNull()) l = doc_->Main().FindChild(kComponentsTag, false).NewChild();
  TDataStd_Name::Set(l, ext(c.name));
  std::string joined;
  for (const auto& b : c.bodies) joined += (joined.empty() ? "" : ";") + b;
  Handle(TDataStd_NamedData) nd = TDataStd_NamedData::Set(l);
  nd->SetString("bodies", ext(joined));
  nd->SetString("rigid", ext(c.rigid ? "1" : ""));
}

std::string Document::nextComponentName() const {
  return freeName(features(), "Component", [&](const std::string& n) { return component(n).has_value(); });
}

std::optional<std::string> Document::componentOfBody(const std::string& body) const {
  for (const auto& c : components())
    if (!c.rigid && std::find(c.bodies.begin(), c.bodies.end(), body) != c.bodies.end()) return c.name;
  return std::nullopt;
}

std::vector<std::string> Document::lockedWith(const std::string& component) const {
  std::vector<std::string> out = {component};
  const auto all = components();
  auto has = [&](const std::string& n) { return std::find(out.begin(), out.end(), n) != out.end(); };
  for (bool grew = true; grew;) {
    grew = false;
    for (const auto& g : all) {
      if (!g.rigid || std::none_of(g.bodies.begin(), g.bodies.end(), has)) continue;
      for (const auto& m : g.bodies)
        if (!has(m)) out.push_back(m), grew = true;
    }
  }
  return out;
}

std::vector<ConstructionPoint> Document::points() const {
  std::vector<ConstructionPoint> out;
  for (TDF_ChildIterator it(doc_->Main().FindChild(kPointsTag, false)); it.More(); it.Next()) {
    Handle(TDataStd_NamedData) nd;
    if (!it.Value().FindAttribute(TDataStd_NamedData::GetID(), nd)) continue;
    out.push_back({nameOf(it.Value()), gp_Pnt(realOf(nd, "x"), realOf(nd, "y"), realOf(nd, "z"))});
  }
  return out;
}

std::optional<ConstructionPoint> Document::point(const std::string& name) const {
  for (auto& p : points())
    if (p.name == name) return p;
  return std::nullopt;
}

void Document::setPoint(const ConstructionPoint& p) {
  requireTransaction("setPoint");
  TDF_Label l = namedChild(doc_, kPointsTag, p.name);
  if (l.IsNull()) l = doc_->Main().FindChild(kPointsTag, false).NewChild();
  TDataStd_Name::Set(l, ext(p.name));
  Handle(TDataStd_NamedData) nd = TDataStd_NamedData::Set(l);
  nd->SetReal("x", p.point.X());
  nd->SetReal("y", p.point.Y());
  nd->SetReal("z", p.point.Z());
}

std::string Document::nextPointName() const {
  return freeName(features(), "Point", [&](const std::string& n) { return point(n).has_value(); });
}

namespace {
// Timeline order and marker, kept on the features label.
Handle(TDataStd_NamedData) timelineData(const Handle(TDocStd_Document)& doc, bool create) {
  const TDF_Label l = doc->Main().FindChild(kFeaturesTag, false);
  Handle(TDataStd_NamedData) nd;
  if (!l.FindAttribute(TDataStd_NamedData::GetID(), nd) && create) nd = TDataStd_NamedData::Set(l);
  return nd;
}
} // namespace

std::string Document::activeComponent() const {
  const Handle(TDataStd_NamedData) nd = timelineData(doc_, false);
  if (nd.IsNull()) return {};
  const std::string name = stringOf(nd, "activeComponent");
  return component(name) ? name : std::string();   // a component since removed: the design
}

void Document::setActiveComponent(const std::string& name) {
  requireTransaction("setActiveComponent");
  if (!name.empty() && !component(name)) throw DocumentError("no component named '" + name + "'");
  timelineData(doc_, true)->SetString("activeComponent", ext(name));
}

void Document::addNewBodiesTo(const std::string& name, const std::map<std::string, TopoDS_Shape>& before) {
  auto c = component(name);
  if (!c || c->rigid) return;
  bool changed = false;
  for (const auto& b : bodies())
    // Not one its feature put in a component of its own (Operation: New Component).
    if (!before.count(b.name) && std::find(c->bodies.begin(), c->bodies.end(), b.name) == c->bodies.end() &&
        !componentOfBody(b.name)) {
      c->bodies.push_back(b.name);
      changed = true;
    }
  if (changed) setComponent(*c);
}

int Document::historyMarker() const {
  const auto all = features();
  int n = static_cast<int>(all.size());
  const Handle(TDataStd_NamedData) nd = timelineData(doc_, false);
  // -1 (or nothing stored): at the end.
  if (!nd.IsNull() && nd->HasInteger("marker") && nd->GetInteger("marker") >= 0) n = std::min(nd->GetInteger("marker"), n);
  return n;
}

void Document::setTimeline(const std::vector<int>& order, int marker) {
  requireTransaction("setTimeline");
  std::string s;
  for (int id : order) s += (s.empty() ? "" : ",") + std::to_string(id);
  const Handle(TDataStd_NamedData) nd = timelineData(doc_, true);
  nd->SetString("order", ext(s));
  nd->SetInteger("marker", marker >= static_cast<int>(order.size()) ? -1 : std::max(0, marker));
}

std::vector<Feature> Document::features() const {
  std::vector<Feature> out;
  for (TDF_ChildIterator it(doc_->Main().FindChild(kFeaturesTag, false)); it.More(); it.Next()) {
    Handle(TDataStd_NamedData) nd;
    if (!it.Value().FindAttribute(TDataStd_NamedData::GetID(), nd)) continue; // removed
    Feature f;
    f.id = it.Value().Tag();
    f.name = nameOf(it.Value());
    f.commandId = stringOf(nd, "command");
    f.inputs = fromJson(stringOf(nd, "inputs"));
    f.error = stringOf(nd, "error");
    f.suppressed = nd->HasInteger("suppressed") && nd->GetInteger("suppressed") != 0;
  f.component = stringOf(nd, "component");
    f.warning = stringOf(nd, "warning");
    f.parameterNames = parseNames(stringOf(nd, "params"));
    out.push_back(std::move(f));
  }
  // The saved order (features made since come after, in the order made).
  const Handle(TDataStd_NamedData) tl = timelineData(doc_, false);
  if (!tl.IsNull() && tl->HasString("order")) {
    std::vector<int> order;
    std::stringstream ss(stringOf(tl, "order"));
    std::string item;
    while (std::getline(ss, item, ','))
      if (!item.empty()) order.push_back(std::stoi(item));
    auto rank = [&](int id) {
      const auto it = std::find(order.begin(), order.end(), id);
      return it == order.end() ? static_cast<long>(order.size()) + id : static_cast<long>(it - order.begin());
    };
    std::stable_sort(out.begin(), out.end(), [&](const Feature& a, const Feature& b) { return rank(a.id) < rank(b.id); });
  }
  int marker = static_cast<int>(out.size());
  if (!tl.IsNull() && tl->HasInteger("marker") && tl->GetInteger("marker") >= 0)
    marker = std::min(marker, tl->GetInteger("marker"));
  for (int i = marker; i < static_cast<int>(out.size()); ++i) out[i].rolledBack = true;
  return out;
}

std::optional<Feature> Document::feature(int id) const {
  for (auto& f : features())
    if (f.id == id) return f;
  return std::nullopt;
}

void Document::recordFeature(const Command& cmd, const Inputs& inputs) {
  requireTransaction("recordFeature");
  const CommandDef& d = cmd.def();
  int n = 1;
  for (const auto& f : features())
    if (f.commandId == d.id) ++n;
  std::string base = d.name;
  base.erase(std::remove(base.begin(), base.end(), ' '), base.end());
  if (const auto slash = base.find('/'); slash != std::string::npos) base.resize(slash);   // "Move/Copy" -> "Move"
  std::string name = base + std::to_string(n);
  if (!d.nameInput.empty())
    if (auto it = inputs.find(d.nameInput); it != inputs.end())
      if (auto s = std::get_if<std::string>(&it->second); s && !s->empty()) name = *s;
  // Rolled back: the new feature goes in at the history marker.
  std::vector<int> order;
  int marker = -1;
  {
    const auto before = features();
    const int m = historyMarker();
    if (m < static_cast<int>(before.size())) {
      for (const auto& f : before) order.push_back(f.id);
      marker = m;
    }
  }
  const TDF_Label l = doc_->Main().FindChild(kFeaturesTag, false).NewChild();
  TDataStd_Name::Set(l, ext(name));
  Handle(TDataStd_NamedData) nd = TDataStd_NamedData::Set(l);
  nd->SetString("command", ext(d.id));
  nd->SetString("inputs", ext(toJson(inputs).dump()));
  nd->SetString("error", ext(""));
  nd->SetInteger("suppressed", 0);
  // Made with a component active: it belongs there, and so do its new bodies.
  if (const std::string ac = activeComponent(); !ac.empty() && component(ac) && d.id != std::string("tsr.assemble.newComponent")) {
    nd->SetString("component", ext(ac));
    addNewBodiesTo(ac, txnBodies_);
  }
  {
    // The bodies it made, in the order they were named.
    std::vector<std::string> made;
    for (const auto& b : bodies())
      if (!txnBodies_.count(b.name)) made.push_back(b.name);
    std::sort(made.begin(), made.end(), [](const std::string& a, const std::string& b) {
      return std::make_pair(bodyNumber(a), a) < std::make_pair(bodyNumber(b), b);
    });
    std::string text;
    for (const auto& n : made) text += (text.empty() ? "" : ";") + n;
    nd->SetString("made", ext(text));
  }
  nameFeatureParameters(l.Tag(), cmd, inputs);
  nameFaces(l.Tag(), txnBodies_);
  nd->SetString("warning", ext(fellBack_.empty() ? std::string() : kFellBackWarning));
  effects_[l.Tag()] = effectOf(txnBodies_, bodyShapes());
  effects_[l.Tag()].tools = pendingTools_;
  // Added at the end of a timeline whose replay is remembered: remember this
  // step too, so editing any feature later restores everything before it.
  if (marker < 0 && registry_) {
    const auto all = features();
    const std::string context = replayContext();
    if (!all.empty() && all.back().id == l.Tag() && replaySteps_.size() + 1 == all.size() &&
        (replaySteps_.empty() || context == replayContext_)) {
      replayContext_ = context;
      std::optional<Inputs> evaluated;
      std::string early;
      ReplayStep step = captureStep();
      step.key = replayKey(all.back(), currentParams(), evaluated, early);
      step.effect = effects_[l.Tag()];
      if (early.empty()) replaySteps_.push_back(std::move(step));
    }
  }
  if (marker >= 0) {
    order.insert(order.begin() + marker, l.Tag());
    setTimeline(order, marker + 1);
  }
}

std::map<std::string, TopoDS_Shape> Document::bodyShapes() const {
  std::map<std::string, TopoDS_Shape> out;
  for (const auto& b : bodies()) out[b.name] = b.shape;
  return out;
}

Document::FeatureEffect Document::effectOf(const std::map<std::string, TopoDS_Shape>& before,
                                           const std::map<std::string, TopoDS_Shape>& after) {
  FeatureEffect e;
  for (const auto& [name, shape] : after) {
    const auto it = before.find(name);
    if (it == before.end()) e.bodies[name] = {TopoDS_Shape(), shape};
    else if (!it->second.IsSame(shape)) e.bodies[name] = {it->second, shape};
  }
  for (const auto& [name, shape] : before)
    if (!after.count(name)) e.bodies[name] = {shape, TopoDS_Shape()};
  return e;
}

const Document::FeatureEffect* Document::featureEffect(int id) {
  if (auto it = effects_.find(id); it != effects_.end()) return it->second.bodies.empty() ? nullptr : &it->second;
  if (replaying_ || !registry_ || !hasOpenTransaction()) return nullptr;
  recompute(*registry_);   // fills effects_ for every feature
  if (auto it = effects_.find(id); it != effects_.end() && !it->second.bodies.empty()) return &it->second;
  return nullptr;
}

void Document::setFeatureInputs(int id, const Inputs& inputs) {
  requireTransaction("setFeatureInputs");
  featureData(doc_, id)->SetString("inputs", ext(toJson(inputs).dump()));
  // A value shown only now (Extent changed to Distance ...) gets its name.
  if (registry_)
    if (const auto f = feature(id))
      if (const Command* cmd = registry_->find(f->commandId)) nameFeatureParameters(id, *cmd, inputs);
}

void Document::setFeatureSuppressed(int id, bool suppressed) {
  requireTransaction("setFeatureSuppressed");
  featureData(doc_, id)->SetInteger("suppressed", suppressed ? 1 : 0);
}

void Document::removeFeature(int id) {
  requireTransaction("removeFeature");
  {
    const auto all = features();
    const int m = historyMarker();
    std::vector<int> order;
    int pos = -1;
    for (size_t i = 0; i < all.size(); ++i) {
      if (all[i].id == id) pos = static_cast<int>(i);
      else order.push_back(all[i].id);
    }
    if (pos >= 0 && m < static_cast<int>(all.size())) setTimeline(order, pos < m ? m - 1 : m);
  }
  (void)featureData(doc_, id);
  doc_->Main().FindChild(kFeaturesTag, false).FindChild(id, false).ForgetAllAttributes(true);
}

// What a feature is replayed with: its place, command, state, evaluated
// inputs, and the values of every parameter its inputs name (sketch
// dimension expressions read parameters directly, not through the inputs).
std::string Document::replayKey(const Feature& f, const ParamSet& paramSet, std::optional<Inputs>& evaluated,
                                std::string& early) const {
  const auto& params = paramSet.text;
  std::string k = std::to_string(f.id) + '|' + f.name + '|' + f.commandId + '|' + (f.suppressed ? 's' : '-') +
                  (f.rolledBack ? 'r' : '-') + '|';
  if (f.rolledBack || f.suppressed) return k;
  const std::string raw = toJson(f.inputs).dump();
  for (size_t a = 0; a < raw.size();) {
    if (!(std::isalpha(static_cast<unsigned char>(raw[a])) || raw[a] == '_')) {
      ++a;
      continue;
    }
    size_t b = a;
    while (b < raw.size() && (std::isalnum(static_cast<unsigned char>(raw[b])) || raw[b] == '_')) ++b;
    if (auto it = params.find(raw.substr(a, b - a)); it != params.end()) k += it->first + '=' + it->second + ';';
    a = b;
  }
  k += '|';
  const Command* cmd = registry_ ? registry_->find(f.commandId) : nullptr;
  if (!cmd) {
    early = "unknown command '" + f.commandId + "'";
  } else {
    try {
      Inputs in = f.inputs;
      evaluateFeatureExpressions(*cmd, in, &paramSet.env);
      k += toJson(in).dump();
      evaluated = std::move(in);
    } catch (const std::exception& e) {
      early = e.what();
    } catch (const Standard_Failure& e) {
      early = std::string("geometry kernel failure: ") + e.GetMessageString();
    }
  }
  return k + '!' + early;
}

// Everything a replay reads besides what the keys hold and what earlier
// features made: the units and body names.
std::string Document::replayContext() const {
  std::ostringstream os;
  os.precision(17);
  os << lengthUnit() << '\n';
  Handle(TDataStd_NamedData) names;
  if (doc_->Main().FindChild(kBodyNamesTag, false).FindAttribute(TDataStd_NamedData::GetID(), names)) {
    std::map<std::string, std::string> sorted;
    for (TDataStd_DataMapIteratorOfDataMapOfStringString it(names->GetStringsContainer()); it.More(); it.Next())
      sorted[utf8(it.Key())] = utf8(it.Value());
    for (const auto& [k, v] : sorted) os << "n " << k << '=' << v << '\n';
  }
  {
    Handle(TDataStd_NamedData) g;
    const TDF_Label gl = doc_->Main().FindChild(kGroundedTag, false);
    if (!gl.IsNull() && gl.FindAttribute(TDataStd_NamedData::GetID(), g)) {
      std::map<std::string, int> sorted;
      for (TColStd_DataMapIteratorOfDataMapOfStringInteger it(g->GetIntegersContainer()); it.More(); it.Next())
        sorted[utf8(it.Key())] = it.Value();
      for (const auto& [k, v] : sorted) os << "g " << k << '=' << v << '\n';
    }
  }
  return os.str();
}

Document::ReplayStep Document::captureStep() const {
  ReplayStep s;
  for (const auto& b : bodies()) s.bodies.push_back({b.name, b.shape, b.sheet, b.flat, b.sheetFolded});
  {
    std::map<std::string, const std::shared_ptr<const SketchRecord>*> was;
    if (!replaySteps_.empty())
      for (const auto& r : replaySteps_.back().sketches) was[r->name] = &r;
    for (auto& rec : sketches()) {
      const auto it = was.find(rec.name);
      if (it != was.end() && (*it->second)->data == rec.data && (*it->second)->plane == rec.plane &&
          (*it->second)->offset == rec.offset)
        s.sketches.push_back(*it->second);
      else
        s.sketches.push_back(std::make_shared<const SketchRecord>(std::move(rec)));
    }
  }
  s.planes = planes();
  s.axes = axes();
  s.points = points();
  s.components = components();
  {
    std::vector<SketchRecord> recs;
    recs.reserve(s.sketches.size());
    for (const auto& r : s.sketches) recs.push_back(*r);
    s.dims = sketchDimensions(recs);
  }
  return s;
}

namespace {
bool mentions(const std::string& text, const std::string& name) {
  if (name.empty()) return false;
  auto word = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; };
  for (size_t at = text.find(name); at != std::string::npos; at = text.find(name, at + 1)) {
    const size_t end = at + name.size();
    if ((at == 0 || !word(text[at - 1])) && (end >= text.size() || !word(text[end]))) return true;
  }
  return false;
}
}  // namespace

bool Document::unaffected(const Feature& f, const std::string& key, const ReplayStep& beforeThen,
                          const ReplayStep& afterThen, const std::set<std::string>& rebuilt) const {
  if (afterThen.key != key || !afterThen.error.empty() || afterThen.effect.bodies.empty()) return false;
  // It made bodies only: no sketch, plane, axis, point or component changed.
  auto names = [](const auto& v) {
    std::vector<std::string> n;
    for (const auto& x : v) n.push_back(x.name);
    return n;
  };
  auto sketchNames = [](const auto& v) {
    std::vector<std::string> n;
    for (const auto& x : v) n.push_back(x->name);
    return n;
  };
  if (sketchNames(afterThen.sketches) != sketchNames(beforeThen.sketches) || names(afterThen.planes) != names(beforeThen.planes) ||
      names(afterThen.axes) != names(beforeThen.axes) || names(afterThen.points) != names(beforeThen.points))
    return false;
  if (afterThen.components.size() != beforeThen.components.size()) return false;
  for (size_t k = 0; k < afterThen.components.size(); ++k)
    if (afterThen.components[k].name != beforeThen.components[k].name ||
        afterThen.components[k].bodies != beforeThen.components[k].bodies)
      return false;
  // The bodies it changed are as they were before it last time.
  const auto now = bodyShapes();
  for (const auto& [name, change] : afterThen.effect.bodies) {
    const auto it = now.find(name);
    if (change.first.IsNull() != (it == now.end())) return false;
    if (!change.first.IsNull() && !it->second.IsSame(change.first)) return false;
  }
  // Everything its inputs name is as it was then: bodies, sketches, planes;
  // an axis or point it names is not compared, so it is rebuilt.
  std::string text;
  for (const auto& [k, v] : f.inputs)
    if (const auto* str = std::get_if<std::string>(&v)) text += *str + '\n';
  // A feature it names (a sketch, a plane, a joint origin ...) was rebuilt.
  for (const auto& name : rebuilt)
    if (mentions(text, name)) return false;
  for (const auto& b : beforeThen.bodies)
    if (mentions(text, b.name)) {
      const auto it = now.find(b.name);
      if (it == now.end() || !it->second.IsSame(b.shape)) return false;
    }
  for (const auto& [name, shape] : now)   // a body there now that was not then
    if (mentions(text, name) &&
        std::none_of(beforeThen.bodies.begin(), beforeThen.bodies.end(), [&](const auto& b) { return b.name == name; }))
      return false;
  for (const auto& r : beforeThen.sketches)
    if (mentions(text, r->name)) {
      const auto cur = sketch(r->name);
      if (!cur || cur->data != r->data || cur->plane != r->plane || cur->offset != r->offset) return false;
    }
  for (const auto& p : beforeThen.planes)
    if (mentions(text, p.name)) {
      const auto cur = plane(p.name);
      if (!cur || cur->spec != p.spec) return false;
    }
  for (const auto& a : beforeThen.axes)
    if (mentions(text, a.name)) return false;
  for (const auto& p : beforeThen.points)
    if (mentions(text, p.name)) return false;
  // A body it falls back to when none is named ("the latest body") is not
  // in its text: only skipped when every body it read is named.
  auto empty = [&](const char* id) {
    const auto it = f.inputs.find(id);
    const auto* str = it == f.inputs.end() ? nullptr : std::get_if<std::string>(&it->second);
    return str && str->empty();
  };
  auto text_ = [&](const char* id) {
    const auto it = f.inputs.find(id);
    const auto* str = it == f.inputs.end() ? nullptr : std::get_if<std::string>(&it->second);
    return str ? *str : std::string();
  };
  if (empty("body")) return false;
  if (f.inputs.count("operation") && text_("operation") != "New Body" && text_("operation") != "New Component" && empty("target")) return false;
  return true;
}

void Document::restoreStep(const ReplayStep& s) {
  for (const auto& b : s.bodies) {
    addBody(b.name, b.shape);
    if (!b.sheet.empty()) setBodySheet(b.name, b.sheet, b.flat, b.folded);
  }
  for (const auto& r : s.sketches) setSketch(*r);
  for (const auto& p : s.planes) setPlane(p);
  for (const auto& a : s.axes) setAxis(a);
  for (const auto& p : s.points) setPoint(p);
  for (const auto& c : s.components) setComponent(c);
}

namespace {

// What kind of face, and which way it faces: "p+z" (a plane facing +Z),
// "c+x" (a cylinder along X) ...
std::string faceKind(const TopoDS_Face& f) {
  BRepAdaptor_Surface s(f, true);
  auto dir = [](gp_Dir d, bool unsigned_) {
    if (unsigned_) {
      const double c[3] = {d.X(), d.Y(), d.Z()};
      for (double v : c)
        if (std::abs(v) > 1e-9) {
          if (v < 0) d.Reverse();
          break;
        }
    }
    static const std::pair<gp_Dir, const char*> axes[] = {{gp::DX(), "+x"}, {gp::DY(), "+y"}, {gp::DZ(), "+z"},
                                                          {-gp::DX(), "-x"}, {-gp::DY(), "-y"}, {-gp::DZ(), "-z"}};
    for (const auto& [a, n] : axes)
      if (d.IsEqual(a, 1e-6)) return std::string(n);
    char buf[64];
    std::snprintf(buf, sizeof buf, "(%.3f,%.3f,%.3f)", d.X(), d.Y(), d.Z());
    return std::string(buf);
  };
  switch (s.GetType()) {
    case GeomAbs_Plane: {
      gp_Dir n = s.Plane().Axis().Direction();
      if (f.Orientation() == TopAbs_REVERSED) n.Reverse();
      return "p" + dir(n, false);
    }
    case GeomAbs_Cylinder: return "c" + dir(s.Cylinder().Axis().Direction(), true);
    case GeomAbs_Cone: return "k" + dir(s.Cone().Axis().Direction(), true);
    case GeomAbs_Sphere: return "s";
    case GeomAbs_Torus: return "t" + dir(s.Torus().Axis().Direction(), true);
    default: return "b";
  }
}

// A face's surface, read once: its type and the few numbers that place it.
// Comparing two of these is what sameSurface does, without building surface
// adaptors for every pair (naming compares each new face with every named
// face there was).
struct SurfaceInfo {
  GeomAbs_SurfaceType type = GeomAbs_OtherSurface;
  gp_Ax1 axis;          // plane: its (oriented) normal through its location; others: the axis
  gp_Pnt point;         // cone: apex; sphere, torus: centre
  double r1 = 0, r2 = 0;   // radius / semi-angle / major, minor radius
  gp_Pln plane;
};

SurfaceInfo surfaceInfo(const TopoDS_Face& f) {
  BRepAdaptor_Surface s(f, true);
  SurfaceInfo i;
  i.type = s.GetType();
  switch (i.type) {
    case GeomAbs_Plane: {
      i.plane = s.Plane();
      gp_Dir n = i.plane.Axis().Direction();
      if (f.Orientation() == TopAbs_REVERSED) n.Reverse();
      i.axis = gp_Ax1(i.plane.Location(), n);
      break;
    }
    case GeomAbs_Cylinder: i.axis = s.Cylinder().Axis(); i.r1 = s.Cylinder().Radius(); break;
    case GeomAbs_Cone: i.axis = s.Cone().Axis(); i.point = s.Cone().Apex(); i.r1 = s.Cone().SemiAngle(); break;
    case GeomAbs_Sphere: i.point = s.Sphere().Location(); i.r1 = s.Sphere().Radius(); break;
    case GeomAbs_Torus:
      i.axis = s.Torus().Axis(); i.point = s.Torus().Location();
      i.r1 = s.Torus().MajorRadius(); i.r2 = s.Torus().MinorRadius();
      break;
    default: break;
  }
  return i;
}

// The same surface in space (a face rebuilt on a copy of it): planes with
// the same normal and offset, cylinders with the same axis and radius ...
bool sameSurface(const SurfaceInfo& a, const SurfaceInfo& b) {
  if (a.type != b.type) return false;
  const double tol = 1e-6;
  auto sameLine = [&](const gp_Ax1& x, const gp_Ax1& y) {
    return x.Direction().IsParallel(y.Direction(), 1e-9) && gp_Lin(x).Distance(y.Location()) < tol;
  };
  switch (a.type) {
    case GeomAbs_Plane:
      return a.axis.Direction().IsEqual(b.axis.Direction(), 1e-9) && std::abs(a.plane.Distance(b.plane.Location())) < tol;
    case GeomAbs_Cylinder: return sameLine(a.axis, b.axis) && std::abs(a.r1 - b.r1) < tol;
    case GeomAbs_Cone:
      return sameLine(a.axis, b.axis) && a.point.Distance(b.point) < tol && std::abs(a.r1 - b.r1) < 1e-9;
    case GeomAbs_Sphere: return a.point.Distance(b.point) < tol && std::abs(a.r1 - b.r1) < tol;
    case GeomAbs_Torus:
      return sameLine(a.axis, b.axis) && a.point.Distance(b.point) < tol && std::abs(a.r1 - b.r1) < tol &&
             std::abs(a.r2 - b.r2) < tol;
    default:
      return false;
  }
}

gp_Pnt faceCentre(const TopoDS_Face& f) {
  GProp_GProps g;
  BRepGProp::SurfaceProperties(f, g);
  return g.CentreOfMass();
}

bool before3(const gp_Pnt& a, const gp_Pnt& b) {
  auto r = [](double v) { return std::round(v * 1e5); };
  if (r(a.X()) != r(b.X())) return r(a.X()) < r(b.X());
  if (r(a.Y()) != r(b.Y())) return r(a.Y()) < r(b.Y());
  return r(a.Z()) < r(b.Z());
}
}  // namespace

// A face's surface description and centre, unplaced and forward; placed()
// gives them for the face as it sits (its location and orientation).
struct FaceGeometry {
  std::optional<SurfaceInfo> info;
  std::optional<gp_Pnt> centre;
  static TopoDS_Face base(const TopoDS_Face& f) {
    return TopoDS::Face(f.Located(TopLoc_Location()).Oriented(TopAbs_FORWARD));
  }
  SurfaceInfo placedInfo(const TopoDS_Face& f) {
    if (!info) info = surfaceInfo(base(f));
    SurfaceInfo i = *info;
    if (!f.Location().IsIdentity()) {
      const gp_Trsf t = f.Location().Transformation();
      i.axis.Transform(t);
      i.point.Transform(t);
      i.plane.Transform(t);
    }
    if (i.type == GeomAbs_Plane && f.Orientation() == TopAbs_REVERSED) i.axis.Reverse();
    return i;
  }
  gp_Pnt placedCentre(const TopoDS_Face& f) {
    if (!centre) centre = faceCentre(base(f));
    return f.Location().IsIdentity() ? *centre : centre->Transformed(f.Location().Transformation());
  }
};

std::string Document::faceName(const TopoDS_Shape& face) const {
  if (face.IsNull()) return {};
  const auto it = faceNames_.find(face.TShape().get());
  return it == faceNames_.end() ? std::string() : it->second.name;
}

void Document::pruneFaceNames() {
  // Faces nothing else holds any more (not in a body, the undo history or a
  // remembered replay step) cannot come back: forget them.
  std::erase_if(faceNames_, [](const auto& e) { return e.second.keep->GetRefCount() <= 1; });
}

void Document::nameFaces(int featureId, const std::map<std::string, TopoDS_Shape>& before) {
  // The named faces there were before, with their surfaces.
  struct Old {
    TopoDS_Face face;
    Handle(Geom_Surface) surface;
    TopLoc_Location loc;
    std::string name;
    FaceGeometry* geometry = nullptr;          // kept with the face's name
    mutable std::optional<SurfaceInfo> info;   // placed, worked out when first needed
    mutable std::optional<gp_Pnt> centre;
    const SurfaceInfo& surfaceInfo() const {
      if (!info) info = geometry->placedInfo(face);
      return *info;
    }
    const gp_Pnt& centreOf() const {
      if (!centre) centre = geometry->placedCentre(face);
      return *centre;
    }
  };
  std::vector<Old> old;
  for (const auto& [b, shape] : before) {
    TopTools_IndexedMapOfShape fs;
    TopExp::MapShapes(shape, TopAbs_FACE, fs);
    for (int i = 1; i <= fs.Extent(); ++i) {
      const TopoDS_Face f = TopoDS::Face(fs(i));
      const auto e = faceNames_.find(f.TShape().get());
      if (e == faceNames_.end() || e->second.name.empty()) continue;
      if (!e->second.geometry) e->second.geometry = std::make_shared<FaceGeometry>();
      Old o{f, nullptr, {}, e->second.name, e->second.geometry.get()};
      o.surface = BRep_Tool::Surface(f, o.loc);
      old.push_back(std::move(o));
    }
  }
  // The named faces by surface type, for the copied-surface match below
  // (made when first needed: most features never get that far).
  std::optional<std::map<int, std::vector<const Old*>>> byType;
  auto ofType = [&](GeomAbs_SurfaceType t) -> const std::vector<const Old*>& {
    if (!byType) {
      byType.emplace();
      for (const auto& o : old) (*byType)[o.surfaceInfo().type].push_back(&o);
    }
    static const std::vector<const Old*> none;
    const auto it = byType->find(t);
    return it == byType->end() ? none : it->second;
  };
  const std::string prefix = "f" + std::to_string(featureId) + ":";
  for (const auto& [bname, shape] : bodyShapes()) {
    TopTools_IndexedMapOfShape fs;
    TopExp::MapShapes(shape, TopAbs_FACE, fs);
    std::set<std::string> used;
    std::vector<TopoDS_Face> unnamed;
    for (int i = 1; i <= fs.Extent(); ++i) {
      const TopoDS_Face f = TopoDS::Face(fs(i));
      if (const std::string n = faceName(f); !n.empty()) used.insert(n);
      else unnamed.push_back(f);
    }
    if (unnamed.empty()) continue;
    // A face on the surface of a named face before (trimmed or split by this
    // feature, or rebuilt on a copy of it): it keeps that name.
    std::map<std::string, std::vector<TopoDS_Face>> inherit;
    std::vector<TopoDS_Face> fresh;
    for (const TopoDS_Face& f : unnamed) {
      TopLoc_Location loc;
      const Handle(Geom_Surface) surf = BRep_Tool::Surface(f, loc);
      const Old* match = nullptr;
      for (const auto& o : old)
        if (o.surface == surf && o.loc.IsEqual(loc)) {
          match = &o;
          break;
        }
      if (!match) {
        // Rebuilt on a copy of the surface: only a face whose name is gone
        // (another face in the same plane is not this one).
        double best = 1e300;
        const SurfaceInfo mine = surfaceInfo(f);
        std::optional<gp_Pnt> c;
        // In the order `old` has them, as before: the first nearest wins.
        if (mine.type == GeomAbs_Plane || mine.type == GeomAbs_Cylinder || mine.type == GeomAbs_Cone ||
            mine.type == GeomAbs_Sphere || mine.type == GeomAbs_Torus)
          for (const Old* o : ofType(mine.type))
            if (sameSurface(mine, o->surfaceInfo()) && !used.count(o->name)) {
              if (!c) c = faceCentre(f);
              if (const double d = c->Distance(o->centreOf()); d < best) {
                best = d;
                match = o;
              }
            }
      }
      if (match) inherit[match->name].push_back(f);
      else fresh.push_back(f);
    }
    auto give = [&](const TopoDS_Face& f, const std::string& name) {
      faceNames_[f.TShape().get()] = FaceNameEntry{f.TShape(), name};
      used.insert(name);
    };
    auto byPlace = [](std::vector<TopoDS_Face>& v) {
      if (v.size() < 2) return;
      // Each centre once (an area integral), not once per comparison.
      std::vector<std::pair<gp_Pnt, TopoDS_Face>> keyed;
      keyed.reserve(v.size());
      for (const auto& f : v) keyed.emplace_back(faceCentre(f), f);
      // std::sort, as before: the same comparisons give the same order, so names do not change.
      std::sort(keyed.begin(), keyed.end(), [](const auto& a, const auto& b) { return before3(a.first, b.first); });
      for (size_t k = 0; k < v.size(); ++k) v[k] = keyed[k].second;
    };
    for (auto& [name, faces] : inherit) {
      byPlace(faces);
      // Split in pieces: the first keeps the name (unless a face still has it), the rest are numbered.
      for (size_t k = 0; k < faces.size(); ++k) {
        std::string n = k == 0 && !used.count(name) ? name : name + "/" + std::to_string(k + 1);
        while (used.count(n)) n += "'";
        give(faces[k], n);
      }
    }
    // Faces this feature made: named after it, their kind and direction.
    std::map<std::string, std::vector<TopoDS_Face>> kinds;
    for (const TopoDS_Face& f : fresh) kinds[faceKind(f)].push_back(f);
    for (auto& [kind, faces] : kinds) {
      byPlace(faces);
      for (size_t k = 0; k < faces.size(); ++k) {
        std::string n = prefix + kind + (k == 0 ? std::string() : "." + std::to_string(k + 1));
        while (used.count(n)) n += "'";
        give(faces[k], n);
      }
    }
  }
}

void Document::recompute(const CommandRegistry& registry, bool fullReplay) {
  // TSR_PROFILE=1: where a recompute's time goes, printed to stderr.
  const bool profile = std::getenv("TSR_PROFILE") != nullptr;
  std::map<std::string, double> phase;
  auto clock = [] { return std::chrono::steady_clock::now(); };
  auto ms = [](auto a, auto b) { return std::chrono::duration<double, std::milli>(b - a).count(); };
  const auto recomputeStart = clock();
  struct Report {
    bool on;
    std::map<std::string, double>& phase;
    std::chrono::steady_clock::time_point start;
    ~Report() {
      if (!on) return;
      const double total = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
      std::fprintf(stderr, "recompute %.1f ms:", total);
      for (const auto& [k, v] : phase) std::fprintf(stderr, " %s %.1f", k.c_str(), v);
      std::fprintf(stderr, "\n");
    }
  } report{profile, phase, recomputeStart};
  auto t0 = clock();
  pruneFaceNames();
  requireTransaction("recompute");
  for (int tag : {kBodiesTag, kSketchesTag, kPlanesTag, kAxesTag, kPointsTag, kComponentsTag})
    for (TDF_ChildIterator it(doc_->Main().FindChild(tag, false)); it.More(); it.Next())
      if (it.Value().HasAttribute()) it.Value().ForgetAllAttributes(true);

  registry_ = &registry;
  replaying_ = true;
  struct Done {
    bool& flag;
    ~Done() { flag = false; }
  } done{replaying_};
  effects_.clear();

  // What each feature will be replayed with. Expressions are evaluated
  // first: a parameter change shows in the inputs, so the key changes.
  const std::vector<Feature> fs = features();
  std::vector<std::optional<Inputs>> evaluated(fs.size());
  std::vector<std::string> keys(fs.size()), early(fs.size());

  // The longest run of unchanged features from the start is restored. Each
  // key is worked out with the sketches as the step before it left them.
  const std::string context = replayContext();
  size_t reuse = 0;
  const char* full = std::getenv("TSR_FULL_REPLAY");
  if (!fullReplay && context == replayContext_ && !(full && *full && *full != '0')) {
    const std::vector<ModelParameter> none;
    const auto users = userParameters();
    const auto values = featureValueParameters();
    while (reuse < fs.size() && reuse < replaySteps_.size()) {
      keys[reuse] = replayKey(fs[reuse], paramSet(reuse == 0 ? none : replaySteps_[reuse - 1].dims, users, values),
                              evaluated[reuse], early[reuse]);
      if (replaySteps_[reuse].key != keys[reuse]) break;
      ++reuse;
    }
  }
  replayContext_ = context;
  if (profile) phase["prefix"] += ms(t0, clock());
  // The last replay, for features after the change that need no rebuilding.
  const bool everything = fullReplay || (full && *full && *full != '0');   // TSR_FULL_REPLAY: no reuse at all
  const std::vector<ReplayStep> previous = everything ? std::vector<ReplayStep>() : replaySteps_;
  replaySteps_.resize(reuse);
  if (reuse > 0) restoreStep(replaySteps_[reuse - 1]);
  int skipped = 0;
  std::set<std::string> rebuilt;   // features re-applied in this pass (a feature naming one is rebuilt too)

  for (size_t i = 0; i < fs.size(); ++i) {
    const Feature& f = fs[i];
    Handle(TDataStd_NamedData) nd = featureData(doc_, f.id);
    if (evaluated[i] && *evaluated[i] != f.inputs) nd->SetString("inputs", ext(toJson(*evaluated[i]).dump()));
    if (i < reuse) {
      effects_[f.id] = replaySteps_[i].effect;
      if (!f.rolledBack && stringOf(nd, "error") != replaySteps_[i].error) nd->SetString("error", ext(replaySteps_[i].error));
      continue;
    }
    // Worked out now, with the sketches the features before it made.
    evaluated[i].reset();
    early[i].clear();
    t0 = clock();
    keys[i] = replayKey(f, currentParams(), evaluated[i], early[i]);
    if (evaluated[i] && *evaluated[i] != f.inputs) nd->SetString("inputs", ext(toJson(*evaluated[i]).dump()));
    if (profile) phase["keys"] += ms(t0, clock());
    std::string error = early[i];
    pendingTools_.clear();
    if (f.rolledBack) {   // after the history marker
      effects_[f.id] = FeatureEffect{};
    } else if (i > 0 && i < previous.size() && !f.suppressed && error.empty() &&
               unaffected(f, keys[i], previous[i - 1], previous[i], rebuilt)) {
      // Nothing it reads changed since last time: what it made then is what
      // it makes now (only bodies; dependency-aware recompute).
      const ReplayStep& was = previous[i];
      // Made in a component: its bodies belong there again (the component may
      // have been made anew by this pass).
      const auto before = f.component.empty() ? std::map<std::string, TopoDS_Shape>() : bodyShapes();
      for (const auto& [name, change] : was.effect.bodies) {
        if (change.second.IsNull()) {
          removeBody(name);
          continue;
        }
        if (body(name)) replaceBody(name, change.second);
        else addBody(name, change.second);
        for (const auto& b : was.bodies)
          if (b.name == name && !b.sheet.empty()) setBodySheet(b.name, b.sheet, b.flat, b.folded);
      }
      if (!f.component.empty()) addNewBodiesTo(f.component, before);
      effects_[f.id] = was.effect;
      pendingTools_ = was.effect.tools;
      if (stringOf(nd, "error") != "") nd->SetString("error", ext(""));
      ++skipped;
    } else {
      t0 = clock();
      const auto before = bodyShapes();
      fellBack_.clear();
      rebuilt.insert(f.name);
      const auto started = std::chrono::steady_clock::now();
      if (profile) phase["bodyShapes"] += ms(t0, clock());
      if (!f.suppressed && error.empty()) {
        namingFeature_ = f.id;
        namingLegacy_ = !nd->HasString("made");
        struct Named {
          int& id;
          ~Named() { id = 0; }
        } named{namingFeature_};
        try {
          registry.find(f.commandId)->apply(*evaluated[i], *this);
        } catch (const std::exception& e) {
          error = e.what();
        } catch (const Standard_Failure& e) {
          error = std::string("geometry kernel failure: ") + e.GetMessageString();
        } catch (...) {
          error = "geometry kernel failure";
        }
      }
      if (profile) phase["apply"] += ms(started, clock());
      t0 = clock();
      if (error.empty() && !f.suppressed) nameFaces(f.id, before);
      if (profile) phase["nameFaces"] += ms(t0, clock());
      featureMs_[f.id] = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
      {
        const std::string warning = error.empty() && !fellBack_.empty() ? kFellBackWarning : std::string();
        if (stringOf(nd, "warning") != warning) nd->SetString("warning", ext(warning));
      }
      t0 = clock();
      if (error.empty() && !f.suppressed && !f.component.empty()) addNewBodiesTo(f.component, before);
      effects_[f.id] = error.empty() ? effectOf(before, bodyShapes()) : FeatureEffect{};
      if (profile) phase["effect"] += ms(t0, clock());
      if (error.empty()) effects_[f.id].tools = pendingTools_;
      if (error.empty() && !f.suppressed && !nd->HasString("made")) nd->SetString("made", ext(""));
      if (stringOf(nd, "error") != error) nd->SetString("error", ext(error));
    }
    t0 = clock();
    ReplayStep step = captureStep();
    step.key = keys[i];
    step.effect = effects_[f.id];
    step.error = error;
    replaySteps_.push_back(std::move(step));
    if (profile) phase["captureStep"] += ms(t0, clock());
  }
  lastReused_ = static_cast<int>(reuse);
  lastReplayed_ = static_cast<int>(fs.size() - reuse) - skipped;
  lastSkipped_ = skipped;
}

std::string Document::ocafBytes() const {
  std::ostringstream os(std::ios::binary);
  const PCDM_StoreStatus st = ocafApplication()->SaveAs(doc_, os);
  if (st != PCDM_SS_OK) throw DocumentError("OCAF store failed (PCDM_StoreStatus " + std::to_string(st) + ")");
  return os.str();
}

} // namespace tsr::doc
