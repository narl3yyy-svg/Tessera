#include "tsr/doc/Session.h"

#include <cctype>
#include <fstream>
#include <iterator>
#include "tsr/core/Zip.h"
#include "tsr/doc/DocCommands.h"
#include "tsr/kernel/Kernel.h"
#include "tsr/kernel/Io.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <optional>
#include <cstdio>
#include <sstream>
#include <map>

namespace tsr::doc {

namespace {

// Wraps a feature's command so a CommandSession can edit it: same inputs and
// validation, but apply() stores the inputs on the feature and replays.
class EditFeature final : public Command {
public:
  EditFeature(const Command& base, const Feature& f, const CommandRegistry& registry)
      : base_(base), registry_(registry), featureId_(f.id) {
    def_ = base.def();
    def_.name = "Edit " + f.name;
    def_.feature = false;
  }
  const CommandDef& def() const override { return def_; }
  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    std::string err = base_.validate(in, ctx);
    // A body this feature consumed (a Combine's tool) is gone from the design
    // as it stands now; the replay checks it where the feature runs, and
    // apply() reports what it finds.
    if (err.find("does not exist") != std::string::npos) return {};
    return err;
  }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    auto& doc = dynamic_cast<Document&>(ctx);
    doc.setFeatureInputs(featureId_, in);
    // While it previews, the design stands as it did at this feature (the
    // ones after it rolled back), as in the familiar tool; OK replays them.
    const std::string& txn = doc.transactionName();
    if (txn.size() >= 9 && txn.compare(txn.size() - 9, 9, "(preview)") == 0) {
      std::vector<int> order;
      int at = -1;
      for (const auto& f : doc.features()) {
        if (f.id == featureId_) at = static_cast<int>(order.size()) + 1;
        order.push_back(f.id);
      }
      if (at > 0 && at < doc.historyMarker()) doc.setTimeline(order, at);
    }
    doc.recompute(registry_);
    if (auto f = doc.feature(featureId_); f && !f->error.empty()) throw CommandError(f->error);
  }

private:
  const Command& base_;
  const CommandRegistry& registry_;
  int featureId_;
  CommandDef def_;
};

struct OwnedCommand {
  std::unique_ptr<Command> owned;
};

// A CommandSession that owns its (temporary) command. OwnedCommand is the
// first base so the command outlives the session's destructor.
class OwningCommandSession final : private OwnedCommand, public CommandSession {
public:
  OwningCommandSession(std::unique_ptr<Command> cmd, CommandContext& ctx, const Inputs& initial)
      : OwnedCommand{std::move(cmd)}, CommandSession(*owned, ctx, initial) {}
};

template <class F>
std::string historyEdit(Document& doc, const CommandRegistry& reg, const char* name, F&& change) {
  if (doc.hasOpenTransaction()) return "finish the current command first";
  doc.openTransaction(name);
  try {
    change();
    doc.recompute(reg);
  } catch (const std::exception& e) {
    doc.abortTransaction();
    return e.what();
  } catch (...) {
    doc.abortTransaction();
    return std::string(name) + ": the geometry kernel failed";
  }
  doc.commitTransaction();
  return {};
}

// The named dimension of a sketch feature's data, if it has one.
std::optional<nlohmann::json> sketchDimensionJson(const Feature& f, const std::string& name) {
  const auto it = f.inputs.find("data");
  const auto* text = it == f.inputs.end() ? nullptr : std::get_if<std::string>(&it->second);
  if (!text) return std::nullopt;
  try {
    const auto data = nlohmann::json::parse(*text);
    for (const auto& jc : data.value("constraints", nlohmann::json::array()))
      if (jc.value("name", std::string()) == name) return std::optional<nlohmann::json>(std::in_place, jc);
  } catch (const std::exception&) {
  }
  return std::nullopt;
}

} // namespace

Session::Session() : doc_(std::make_unique<Document>()) {
  registerDocCommands(commands_);
  doc_->setRegistry(&commands_);
}

void Session::newDocument() {
  doc_ = std::make_unique<Document>();
  doc_->setRegistry(&commands_);
  path_.reset();
  notifyChanged();
}

void Session::open(const std::filesystem::path& path) {
  auto d = Document::load(path); // throws before we drop the current document
  doc_ = std::move(d);
  doc_->setRegistry(&commands_);
  doc_->rebuildAfterLoad(commands_);   // the lasting names of its faces and edges
  path_ = path;
  notifyChanged();
}

std::string Session::saveVersion(const std::string& note) {
  if (!path_) return "save the design to a file first";
  try {
    doc_->addVersion(note);
    doc_->save(*path_);
  } catch (const std::exception& e) {
    return e.what();
  }
  notifyChanged();
  return {};
}

std::string Session::restoreVersion(int number) {
  if (doc_->hasOpenTransaction()) return "finish the current command first";
  try {
    auto d = doc_->fromVersion(number);
    doc_ = std::move(d);
    doc_->setRegistry(&commands_);
    doc_->rebuildAfterLoad(commands_);
  } catch (const std::exception& e) {
    return e.what();
  }
  notifyChanged();
  return {};
}

void Session::save(const std::filesystem::path& path) {
  doc_->save(path);
  path_ = path;
  notifyChanged();
}

std::string Session::run(const std::string& commandId, const Inputs& inputs) {
  std::string err = commands_.run(commandId, inputs, *doc_);
  if (err.empty()) notifyChanged();
  return err;
}

std::unique_ptr<CommandSession> Session::begin(const std::string& commandId) {
  const Command* cmd = commands_.find(commandId);
  if (!cmd) return nullptr;
  return std::make_unique<CommandSession>(*cmd, *doc_);
}

std::unique_ptr<CommandSession> Session::editFeature(int featureId) {
  const auto f = doc_->feature(featureId);
  if (!f) return nullptr;
  const Command* base = commands_.find(f->commandId);
  if (!base) return nullptr;
  return std::make_unique<OwningCommandSession>(std::make_unique<EditFeature>(*base, *f, commands_), *doc_,
                                                f->inputs);
}

std::string Session::editFeature(int featureId, const Inputs& changes) {
  auto s = editFeature(featureId);
  if (!s) return "no feature with id " + std::to_string(featureId);
  for (const auto& [k, v] : changes)
    if (auto err = s->setInput(k, v); !err.empty()) return err;
  auto err = s->execute();
  if (err.empty()) notifyChanged();
  return err;
}

std::string Session::renameBody(const std::string& name, const std::string& newName) {
  if (doc_->hasOpenTransaction()) return "finish the current command first";
  doc_->openTransaction("Rename body");
  try {
    doc_->renameBody(name, newName);
  } catch (const std::exception& e) {
    doc_->abortTransaction();
    return e.what();
  }
  doc_->commitTransaction();
  notifyChanged();
  return {};
}

std::string Session::setBodyLooks(const std::vector<std::string>& bodies, const std::string* color,
                                  const std::string* material) {
  if (doc_->hasOpenTransaction()) return "finish the current command first";
  doc_->openTransaction(material ? "Physical Material" : "Appearance");
  try {
    for (const auto& b : bodies) {
      if (color) doc_->setBodyColor(b, *color);
      if (material) doc_->setBodyMaterial(b, *material);
    }
  } catch (const std::exception& e) {
    doc_->abortTransaction();
    return e.what();
  }
  doc_->commitTransaction();
  notifyChanged();
  return {};
}

std::string Session::setFaceColor(const std::string& body, const std::string& faces, const std::string& color) {
  if (doc_->hasOpenTransaction()) return "finish the current command first";
  doc_->openTransaction("Appearance");
  try {
    doc_->setFaceColor(body, faces, color);
  } catch (const std::exception& e) {
    doc_->abortTransaction();
    return e.what();
  }
  doc_->commitTransaction();
  notifyChanged();
  return {};
}

std::string Session::renameSketch(const std::string& name, const std::string& newName) {
  auto err = historyEdit(*doc_, commands_, "Rename sketch", [&] { doc_->renameSketch(name, newName); });
  if (err.empty()) notifyChanged();
  return err;
}

// A change outside the history: its own undo step, nothing replayed.
template <typename F>
static std::string plainEdit(Document& doc, const char* name, F&& change) {
  if (doc.hasOpenTransaction()) return "finish the current command first";
  doc.openTransaction(name);
  try {
    change();
  } catch (const std::exception& e) {
    doc.abortTransaction();
    return e.what();
  }
  doc.commitTransaction();
  return {};
}

std::string Session::groupFeatures(const std::vector<int>& ids, const std::string& name) {
  auto groups = doc_->timelineGroups();
  std::vector<int> order;
  for (const auto& f : doc_->features()) order.push_back(f.id);
  std::vector<size_t> at;
  for (int id : ids) {
    const auto it = std::find(order.begin(), order.end(), id);
    if (it == order.end()) return "there is no feature " + std::to_string(id);
    at.push_back(static_cast<size_t>(it - order.begin()));
    for (const auto& g : groups)
      if (std::find(g.features.begin(), g.features.end(), id) != g.features.end())
        return "a feature is already in " + g.name;
  }
  std::sort(at.begin(), at.end());
  at.erase(std::unique(at.begin(), at.end()), at.end());
  if (at.size() < 2) return "select two or more features to group";
  if (at.back() - at.front() + 1 != at.size()) return "only features next to each other in the timeline can be grouped";
  std::string n = name;
  if (n.empty())
    for (int k = 1;; ++k) {
      n = "Group" + std::to_string(k);
      if (std::none_of(groups.begin(), groups.end(), [&](const TimelineGroup& g) { return g.name == n; })) break;
    }
  for (const auto& g : groups)
    if (g.name == n) return "there is already a group named '" + n + "'";
  TimelineGroup g{n, {}};
  for (size_t i : at) g.features.push_back(order[i]);
  groups.push_back(g);
  auto err = plainEdit(*doc_, "Create Group", [&] { doc_->setTimelineGroups(groups); });
  if (err.empty()) notifyChanged();
  return err;
}

std::string Session::ungroup(const std::string& group) {
  auto groups = doc_->timelineGroups();
  const auto it = std::find_if(groups.begin(), groups.end(), [&](const TimelineGroup& g) { return g.name == group; });
  if (it == groups.end()) return "there is no group named '" + group + "'";
  groups.erase(it);
  auto err = plainEdit(*doc_, "Ungroup", [&] { doc_->setTimelineGroups(groups); });
  if (err.empty()) notifyChanged();
  return err;
}

std::string Session::renameGroup(const std::string& group, const std::string& newName) {
  if (newName.empty()) return "a group needs a name";
  auto groups = doc_->timelineGroups();
  TimelineGroup* found = nullptr;
  for (auto& g : groups) {
    if (g.name == newName && g.name != group) return "there is already a group named '" + newName + "'";
    if (g.name == group) found = &g;
  }
  if (!found) return "there is no group named '" + group + "'";
  found->name = newName;
  auto err = plainEdit(*doc_, "Rename Group", [&] { doc_->setTimelineGroups(groups); });
  if (err.empty()) notifyChanged();
  return err;
}

std::string Session::setGrounded(const std::string& component, bool grounded) {
  if (!doc_->component(component)) return "there is no component named '" + component + "'";
  auto err = plainEdit(*doc_, grounded ? "Ground" : "Unground", [&] {
    doc_->setGrounded(component, grounded);
    doc_->recompute(commands_);
  });
  if (err.empty()) notifyChanged();
  return err;
}

std::string Session::setDrawing(const std::string& json) {
  if (doc_->drawing() == json) return {};
  auto err = plainEdit(*doc_, "Drawing", [&] { doc_->setDrawing(json); });
  if (err.empty()) notifyChanged();
  return err;
}

std::string Session::setContactSet(bool enabled, const std::vector<std::string>& components) {
  for (const auto& c : components)
    if (!doc_->component(c)) return "there is no component named '" + c + "'";
  const std::string json = nlohmann::json{{"enabled", enabled}, {"components", components}}.dump();
  if (doc_->contactSet() == json) return {};
  auto err = plainEdit(*doc_, "Contact Sets", [&] { doc_->setContactSet(json); });
  if (err.empty()) notifyChanged();
  return err;
}

std::string Session::contactCollision() const {
  const std::string text = doc_->contactSet();
  if (text.empty()) return {};
  nlohmann::json j;
  try {
    j = nlohmann::json::parse(text);
  } catch (const std::exception&) {
    return {};
  }
  if (!j.value("enabled", false)) return {};
  std::vector<std::pair<std::string, std::vector<TopoDS_Shape>>> comps;
  for (const auto& n : j.value("components", nlohmann::json::array())) {
    const auto c = doc_->component(n.get<std::string>());
    if (!c) continue;
    std::vector<TopoDS_Shape> shapes;
    for (const auto& b : c->bodies)
      if (const auto body = doc_->body(b)) shapes.push_back(body->shape);
    comps.emplace_back(c->name, shapes);
  }
  for (size_t a = 0; a < comps.size(); ++a)
    for (size_t b = a + 1; b < comps.size(); ++b)
      for (const auto& sa : comps[a].second)
        for (const auto& sb : comps[b].second)
          if (kernel::overlaps(sa, sb)) return comps[a].first + " meets " + comps[b].first;
  return {};
}

std::string Session::exportArchive(const std::filesystem::path& path) const {
  namespace fs = std::filesystem;
  auto slurp = [](const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
  };
  std::error_code ec;
  const fs::path tmp = fs::temp_directory_path() / ("tsr-archive-" + std::to_string(std::hash<std::string>{}(path.string())));
  fs::remove_all(tmp, ec);
  fs::create_directories(tmp, ec);
  std::string err;
  try {
    std::vector<zip::Entry> entries;
    nlohmann::json files = nlohmann::json::array();
    auto add = [&](const std::string& name, std::string data, const std::string& what) {
      files.push_back({{"name", name}, {"contents", what}, {"bytes", data.size()}});
      entries.push_back({name, std::move(data)});
    };
    doc_->save(tmp / "design.tsr", false);
    add("design.tsr", slurp(tmp / "design.tsr"), "The design with its whole history (Tessera; itself a ZIP of JSON and BREP).");
    std::vector<kernel::NamedShape> bodies;
    nlohmann::json names = nlohmann::json::array();
    for (const auto& b : doc_->bodies()) {
      bodies.emplace_back(b.name, b.shape);
      names.push_back(b.name);
    }
    if (!bodies.empty()) {
      kernel::exportShapes((tmp / "model.step").string(), bodies, kernel::FileFormat::Step, 1);
      add("model.step", slurp(tmp / "model.step"), "Every body as STEP AP214 (millimetres), for any CAD program.");
    }
    add("history.py", historyScript(), "The timeline as a Python script that builds the design again.");
    nlohmann::json manifest = {{"format", "tessera-archive"},
                               {"version", 1},
                               {"design", path_ ? path_->stem().string() : std::string("Untitled")},
                               {"features", doc_->features().size()},
                               {"bodies", names},
                               {"files", files}};
    entries.insert(entries.begin(), {"manifest.json", manifest.dump(2) + "\n"});
    zip::write(path, entries);
  } catch (const std::exception& e) {
    err = e.what();
  }
  fs::remove_all(tmp, ec);
  return err;
}

std::string Session::historyScript() const {
  auto str = [](const std::string& s) { return nlohmann::json(s).dump(); };   // a valid Python string literal
  auto value = [&](const Value& v) -> std::string {
    if (const bool* b = std::get_if<bool>(&v)) return *b ? "True" : "False";
    if (const std::int64_t* i = std::get_if<std::int64_t>(&v)) return std::to_string(*i);
    if (const double* d = std::get_if<double>(&v)) {
      char buf[64];
      std::snprintf(buf, sizeof buf, "%.17g", *d);
      std::string t = buf;
      if (t.find_first_of(".eEn") == std::string::npos) t += ".0";
      return t;
    }
    if (const std::string* s = std::get_if<std::string>(&v)) return str(*s);
    return "None";
  };
  std::ostringstream o;
  o << "# Tessera design history: run it in an empty design (File > Run Script) to build the design again.\n";
  o << "import tsr\n\ncmd = tsr.run_command\n\n";
  for (const auto& p : doc_->userParameters())
    o << "cmd(\"" << kCmdAddUserParameter << "\", name=" << str(p.name) << ", expression=" << str(p.expression)
      << ", unit=" << str(p.unit) << ", comment=" << str(p.comment) << ")\n";
  std::vector<std::string> suppressed;
  std::string active;   // the component the script has active
  for (const auto& f : doc_->features()) {
    // Made with a component active: made there again.
    if (f.component != active) {
      active = f.component;
      o << "tsr.activate_component(" << str(active) << ")\n";
    }
    // Inputs as a dict (an input's id may be a Python keyword).
    o << "cmd(" << str(f.commandId) << ", **{";
    bool first = true;
    // A value typed as an expression is kept under "=<id>": the script passes
    // the expression, so the feature stays tied to its parameters.
    for (const auto& [k, v] : f.inputs) {
      if (std::holds_alternative<std::monostate>(v)) continue;
      std::string key = k;
      if (!key.empty() && key[0] == '=') key = key.substr(1);
      else if (f.inputs.count("=" + key)) continue;
      o << (first ? "" : ", ") << str(key) << ": " << value(v);
      first = false;
    }
    o << "})   # " << f.name << "\n";
    if (f.suppressed) suppressed.push_back(f.name);
  }
  if (!active.empty()) o << "tsr.activate_component(\"\")\n";
  for (const auto& n : suppressed)
    o << "tsr.suppress_feature([f[\"id\"] for f in tsr.features() if f[\"name\"] == " << str(n) << "][0], True)\n";
  return o.str();
}

std::string Session::setBodyTexture(const std::string& body, const std::string& imageBase64, double repeat) {
  if (!doc_->body(body)) return "there is no body '" + body + "'";
  if (!(repeat > 0) || repeat > 1000) return "Texture: the repeat must be more than 0 (and at most 1000)";
  nlohmann::json all = nlohmann::json::object();
  try {
    if (const std::string t = doc_->textures(); !t.empty()) all = nlohmann::json::parse(t);
  } catch (const std::exception&) {
  }
  if (imageBase64.empty()) all.erase(body);
  else all[body] = {{"image", imageBase64}, {"repeat", repeat}};
  const std::string json = all.empty() ? std::string() : all.dump();
  if (json == doc_->textures()) return {};
  auto err = plainEdit(*doc_, imageBase64.empty() ? "Remove Texture" : "Texture", [&] { doc_->setTextures(json); });
  if (err.empty()) notifyChanged();
  return err;
}

std::string Session::setViewState(const std::string& json) {
  if (doc_->viewState() == json) return {};
  auto err = plainEdit(*doc_, "Show / Hide", [&] { doc_->setViewState(json); });
  if (err.empty()) notifyChanged();
  return err;
}

std::string Session::setSelectionSets(const std::string& json) {
  if (doc_->selectionSets() == json) return {};
  auto err = plainEdit(*doc_, "Selection Sets", [&] { doc_->setSelectionSets(json); });
  if (err.empty()) notifyChanged();
  return err;
}

std::string Session::setSectionAnalysis(const std::string& json) {
  if (doc_->sectionAnalysis() == json) return {};
  auto err = plainEdit(*doc_, "Section Analysis", [&] { doc_->setSectionAnalysis(json); });
  if (err.empty()) notifyChanged();
  return err;
}

std::string Session::setMotionStudy(const std::string& json) {
  if (!json.empty()) {
    try {
      const auto j = nlohmann::json::parse(json);
      const auto joints = j.value("joints", nlohmann::json::array());
      for (const auto& id : joints) {
        const auto f = doc_->feature(id.get<int>());
        if (!f || (f->commandId != kCmdJoint && f->commandId != kCmdAsBuiltJoint))
          return "motion study: feature " + std::to_string(id.get<int>()) + " is not a joint";
      }
      double last = -1;
      for (const auto& st : j.value("steps", nlohmann::json::array())) {
        const double t = st.value("t", 0.0);
        if (t < last || t < 0 || t > 1) return "motion study: the steps' times must rise from 0 to 1";
        last = t;
        if (st.value("values", nlohmann::json::array()).size() != joints.size())
          return "motion study: each step needs a value for every joint";
      }
    } catch (const std::exception& e) {
      return std::string("motion study: ") + e.what();
    }
  }
  if (doc_->motionStudy() == json) return {};
  auto err = plainEdit(*doc_, "Motion Study", [&] { doc_->setMotionStudy(json); });
  if (err.empty()) notifyChanged();
  return err;
}

std::vector<Body> Session::motionStudyFrame(double t, const std::string& study, std::string* contact) {
  if (contact) contact->clear();
  const std::string text = study.empty() ? doc_->motionStudy() : study;
  if (text.empty()) throw DocumentError("there is no motion study");
  if (doc_->hasOpenTransaction()) throw DocumentError("finish the current command first");
  const auto j = nlohmann::json::parse(text);
  const auto joints = j.value("joints", nlohmann::json::array());
  const auto steps = j.value("steps", nlohmann::json::array());
  if (steps.empty() || joints.empty()) return doc_->bodies();
  t = std::clamp(t, 0.0, 1.0);
  std::vector<double> values(joints.size());
  for (size_t k = 0; k < joints.size(); ++k) {
    // The steps either side of t, straight between them.
    size_t i = 0;
    while (i + 1 < steps.size() && steps[i + 1].value("t", 0.0) <= t) ++i;
    const double t0 = steps[i].value("t", 0.0);
    const double v0 = steps[i]["values"][k].get<double>();
    if (i + 1 >= steps.size() || t <= t0) {
      values[k] = v0;
      continue;
    }
    const double t1 = steps[i + 1].value("t", 1.0), v1 = steps[i + 1]["values"][k].get<double>();
    values[k] = t1 > t0 ? v0 + (v1 - v0) * (t - t0) / (t1 - t0) : v1;
  }
  // Applied, recomputed and read, then taken back.
  doc_->openTransaction("Motion Study frame");
  std::vector<Body> out;
  try {
    for (size_t k = 0; k < joints.size(); ++k) {
      const auto f = doc_->feature(joints[k].get<int>());
      if (!f) continue;
      Inputs in = f->inputs;
      in[jointMotionInput(*f)] = values[k];
      doc_->setFeatureInputs(f->id, in);
    }
    doc_->recompute(commands_);
    out = doc_->bodies();
    if (contact) *contact = contactCollision();
  } catch (...) {
    doc_->abortTransaction();
    throw;
  }
  doc_->abortTransaction();
  return out;
}

std::string Session::setConfigurations(const ConfigTable& t) {
  std::vector<std::string> names;
  for (const auto& r : t.rows) {
    if (r.name.empty()) return "a configuration needs a name";
    if (std::find(names.begin(), names.end(), r.name) != names.end())
      return "there are two configurations named '" + r.name + "'";
    names.push_back(r.name);
  }
  for (const auto& c : t.columns) {
    if (c.kind == "parameter" && !doc_->userParameter(c.target)) return "there is no user parameter '" + c.target + "'";
    if (c.kind == "suppress") {
      int id = 0;
      try {
        id = std::stoi(c.target);
      } catch (...) {
      }
      if (!doc_->feature(id)) return "a suppression column names a feature that does not exist";
    }
    if (c.kind == "material" && !doc_->body(c.target)) return "there is no body '" + c.target + "'";
    if (c.kind == "appearance" && !doc_->body(c.target)) return "there is no body '" + c.target + "'";
    if (c.kind == "feature") {
      // "<feature id>:<input id>": one value of a feature, typed per row.
      const auto colon = c.target.find(':');
      int id = 0;
      try {
        id = std::stoi(c.target.substr(0, colon));
      } catch (...) {
      }
      const auto f = colon == std::string::npos ? std::nullopt : doc_->feature(id);
      if (!f) return "a feature column names a feature that does not exist";
      const Command* cmd = commands_.find(f->commandId);
      if (!cmd || !cmd->def().input(c.target.substr(colon + 1)))
        return "'" + f->name + "' has no value '" + c.target.substr(colon + 1) + "'";
    }
    if (c.kind == "dimension") {
      // "<sketch feature id>:<dimension name>": a sketch dimension per row.
      const auto colon = c.target.find(':');
      int id = 0;
      try {
        id = std::stoi(c.target.substr(0, colon));
      } catch (...) {
      }
      const auto f = colon == std::string::npos ? std::nullopt : doc_->feature(id);
      if (!f || f->commandId != kCmdSketch) return "a dimension column names a sketch that does not exist";
      if (!sketchDimensionJson(*f, c.target.substr(colon + 1)))
        return "'" + f->name + "' has no dimension '" + c.target.substr(colon + 1) + "'";
    }
    if (c.kind != "parameter" && c.kind != "suppress" && c.kind != "material" && c.kind != "appearance" &&
        c.kind != "feature" && c.kind != "dimension")
      return "unknown column kind '" + c.kind + "'";
  }
  for (size_t i = 0; i < t.columns.size(); ++i)
    if (t.columns[i].kind == "material")
      for (const auto& r : t.rows)
        if (i < r.values.size() && !r.values[i].empty() && !doc_->material(r.values[i]))
          return "there is no material '" + r.values[i] + "'";
  for (size_t i = 0; i < t.columns.size(); ++i)
    if (t.columns[i].kind == "appearance")
      for (const auto& r : t.rows)
        if (i < r.values.size() && !r.values[i].empty() && !appearanceSpecOk(r.values[i]))
          return "'" + r.values[i] + "' is not an appearance (#rrggbb, optionally ;matte, ;glossy or ;metal)";
  auto err = plainEdit(*doc_, "Configurations", [&] { doc_->setConfigurations(t); });
  if (err.empty()) notifyChanged();
  return err;
}

std::string Session::activateConfiguration(const std::string& row) {
  ConfigTable t = doc_->configurations();
  const auto it = std::find_if(t.rows.begin(), t.rows.end(), [&](const ConfigRow& r) { return r.name == row; });
  if (it == t.rows.end()) return "there is no configuration named '" + row + "'";
  t.active = row;
  auto err = historyEdit(*doc_, commands_, "Activate Configuration", [&] {
    for (size_t i = 0; i < t.columns.size() && i < it->values.size(); ++i) {
      const auto& c = t.columns[i];
      const std::string& v = it->values[i];
      if (c.kind == "parameter") {
        const auto p = doc_->userParameter(c.target);
        if (!p) throw DocumentError("there is no user parameter '" + c.target + "'");
        if (!v.empty() && v != p->expression) doc_->setUserParameter(c.target, v, p->comment);
      } else if (c.kind == "suppress") {
        doc_->setFeatureSuppressed(std::stoi(c.target), v == "Suppressed");
      } else if (c.kind == "material") {
        if (doc_->body(c.target)) doc_->setBodyMaterial(c.target, v);
      } else if (c.kind == "appearance") {
        if (doc_->body(c.target)) doc_->setBodyColor(c.target, v);
      } else if (c.kind == "dimension" && !v.empty()) {
        const auto colon = c.target.find(':');
        const int id = std::stoi(c.target.substr(0, colon));
        const auto f = doc_->feature(id);
        if (!f) throw DocumentError("a dimension column names a sketch that no longer exists");
        Inputs in = f->inputs;
        auto data = nlohmann::json::parse(std::get<std::string>(in["data"]));
        bool found = false;
        for (auto& jc : data["constraints"])
          if (jc.value("name", std::string()) == c.target.substr(colon + 1)) {
            jc["expr"] = v;   // evaluated as the sketch replays
            found = true;
          }
        if (!found) throw DocumentError("the sketch no longer has dimension '" + c.target.substr(colon + 1) + "'");
        in["data"] = data.dump();
        doc_->setFeatureInputs(id, in);
      } else if (c.kind == "feature" && !v.empty()) {
        const auto colon = c.target.find(':');
        const int id = std::stoi(c.target.substr(0, colon));
        const std::string input = c.target.substr(colon + 1);
        const auto f = doc_->feature(id);
        const Command* cmd = f ? commands_.find(f->commandId) : nullptr;
        const InputDef* d = cmd ? cmd->def().input(input) : nullptr;
        if (!d) throw DocumentError("a feature column names a value that no longer exists");
        Inputs in = f->inputs;
        if (d->type == InputType::Real || d->type == InputType::Integer) {
          in["=" + input] = v;   // an expression: evaluated as the feature replays
        } else if (d->type == InputType::Bool) {
          in[input] = v == "true" || v == "True" || v == "1" || v == "Yes";
        } else {
          in[input] = v;
        }
        doc_->setFeatureInputs(id, in);
      }
    }
    doc_->setConfigurations(t);
  });
  if (err.empty()) notifyChanged();
  return err;
}

std::string Session::exportConfigurations(const std::filesystem::path& folder, const std::string& extension,
                                          std::vector<std::filesystem::path>* written) {
  const ConfigTable t = doc_->configurations();
  if (t.rows.empty()) return "there are no configurations to export";
  const auto format = kernel::formatForPath("x" + extension);
  if (!format) return "unsupported export type '" + extension + "'";
  std::error_code ec;
  std::filesystem::create_directories(folder, ec);
  const std::string base = path_ ? path_->stem().string() : std::string("Design");
  auto safe = [](std::string s) {
    for (char& c : s)
      if (!std::isalnum(static_cast<unsigned char>(c)) && c != '-' && c != '_') c = '_';
    return s;
  };
  int activated = 0;
  std::string err;
  for (const auto& r : t.rows) {
    if ((err = activateConfiguration(r.name)); !err.empty()) break;
    ++activated;
    std::vector<kernel::NamedShape> bodies;
    for (const auto& b : doc_->bodies()) bodies.emplace_back(b.name, b.shape);
    const auto file = folder / (safe(base) + "_" + safe(r.name) + extension);
    try {
      kernel::exportShapes(file, bodies, *format);
      if (written) written->push_back(file);
    } catch (const std::exception& e) {
      err = e.what();
      break;
    }
  }
  // Back as it was: each activation was one step.
  for (int i = 0; i < activated; ++i) doc_->undo();
  notifyChanged();
  return err;
}

std::string Session::addCanvas(Canvas c) {
  auto all = doc_->canvases();
  if (c.image.empty()) return "Canvas: no image";
  if (c.width <= 0) return "Canvas: the width must be more than zero";
  try {
    (void)doc_->planeFrame(c.plane);
  } catch (const std::exception& e) {
    return std::string("Canvas: ") + e.what();
  }
  if (c.name.empty())
    for (int n = 1;; ++n) {
      c.name = "Canvas" + std::to_string(n);
      if (std::none_of(all.begin(), all.end(), [&](const Canvas& o) { return o.name == c.name; })) break;
    }
  for (const auto& o : all)
    if (o.name == c.name) return "there is already a canvas named '" + c.name + "'";
  all.push_back(c);
  auto err = plainEdit(*doc_, "Insert Canvas", [&] { doc_->setCanvases(all); });
  if (err.empty()) notifyChanged();
  return err;
}

std::string Session::updateCanvas(const std::string& name, const Canvas& c) {
  auto all = doc_->canvases();
  const auto it = std::find_if(all.begin(), all.end(), [&](const Canvas& o) { return o.name == name; });
  if (it == all.end()) return "there is no canvas named '" + name + "'";
  if (c.width <= 0) return "Canvas: the width must be more than zero";
  const std::string image = it->image, face = it->face;   // kept when not given
  *it = c;
  if (it->image.empty()) it->image = image;
  if (it->face.empty()) it->face = face;
  auto err = plainEdit(*doc_, "Edit Canvas", [&] { doc_->setCanvases(all); });
  if (err.empty()) notifyChanged();
  return err;
}

std::string Session::removeCanvas(const std::string& name) {
  auto all = doc_->canvases();
  const auto n = std::erase_if(all, [&](const Canvas& o) { return o.name == name; });
  if (n == 0) return "there is no canvas named '" + name + "'";
  auto err = plainEdit(*doc_, "Delete Canvas", [&] { doc_->setCanvases(all); });
  if (err.empty()) notifyChanged();
  return err;
}

std::string Session::jointMotionInput(const Feature& joint) {
  std::string type;
  if (auto it = joint.inputs.find("type"); it != joint.inputs.end())
    if (auto s = std::get_if<std::string>(&it->second)) type = *s;
  return type == "Slider" ? "slide" : "rotation";
}

std::string Session::linkMotion(int joint1, int joint2, const std::string& amount1, const std::string& amount2,
                                bool reverse) {
  const auto a = doc_->feature(joint1), b = doc_->feature(joint2);
  auto isJoint = [](const std::optional<Feature>& f) {
    return f && (f->commandId == kCmdJoint || f->commandId == kCmdAsBuiltJoint);
  };
  if (!isJoint(a) || !isJoint(b)) return "Motion Link: pick two joints";
  if (joint1 == joint2) return "Motion Link: pick two different joints";
  const std::string in1 = jointMotionInput(*a), in2 = jointMotionInput(*b);
  if (amount1.empty() && amount2.empty()) {   // unlink: keep the value it has now
    const auto it = b->inputs.find(in2);
    const double now = it != b->inputs.end() && std::get_if<double>(&it->second) ? std::get<double>(it->second) : 0.0;
    return editFeature(joint2, {{in2, now}});
  }
  const auto name = a->parameterNames.find(in1);
  if (name == a->parameterNames.end() || name->second.empty())
    return "Motion Link: " + a->name + " has no named motion value";
  try {
    const double v1 = doc_->evaluate(amount1, in1 == "slide" ? Unit::Millimeter : Unit::Degree);
    if (std::abs(v1) < 1e-12) return "Motion Link: the first amount must not be zero";
    (void)doc_->evaluate(amount2, in2 == "slide" ? Unit::Millimeter : Unit::Degree);
  } catch (const std::exception& e) {
    return std::string("Motion Link: ") + e.what();
  }
  const std::string expr = std::string(reverse ? "-" : "") + name->second + " / (" + amount1 + ") * (" + amount2 + ")";
  return editFeature(joint2, {{in2, expr}});
}

std::string Session::addNamedView(const NamedView& v) {
  auto err = plainEdit(*doc_, "New Named View", [&] { doc_->addNamedView(v); });
  if (err.empty()) notifyChanged();
  return err;
}

std::string Session::renameNamedView(const std::string& name, const std::string& newName) {
  auto err = plainEdit(*doc_, "Rename view", [&] { doc_->renameNamedView(name, newName); });
  if (err.empty()) notifyChanged();
  return err;
}

std::string Session::deleteNamedView(const std::string& name) {
  auto err = plainEdit(*doc_, "Delete view", [&] { doc_->removeNamedView(name); });
  if (err.empty()) notifyChanged();
  return err;
}

std::string Session::renameFeature(int featureId, const std::string& newName) {
  auto err = historyEdit(*doc_, commands_, "Rename feature", [&] { doc_->renameFeature(featureId, newName); });
  if (err.empty()) notifyChanged();
  return err;
}

std::string Session::setTimeline(const std::vector<int>& order, int marker) {
  // A reorder that would break a feature (moved before what it uses) is
  // refused, as the familiar timeline refuses the drop.
  std::map<int, std::string> errorsBefore;
  for (const auto& f : doc_->features()) errorsBefore[f.id] = f.error;
  std::string broken;
  auto err = historyEdit(*doc_, commands_, "Timeline", [&] {
    doc_->setTimeline(order, marker);
    doc_->recompute(commands_);
    for (const auto& f : doc_->features())
      if (!f.rolledBack && !f.error.empty() && errorsBefore[f.id].empty()) {
        broken = f.name + ": " + f.error;
        throw DocumentError("that order breaks " + broken);
      }
  });
  if (err.empty()) notifyChanged();
  return err;
}

std::string Session::computeAll() {
  if (doc_->hasOpenTransaction()) return "finish the current command first";
  doc_->openTransaction("Compute All");
  try {
    doc_->recompute(commands_, true);   // once, nothing reused
  } catch (const std::exception& e) {
    doc_->abortTransaction();
    return e.what();
  }
  doc_->commitTransaction();
  notifyChanged();
  return {};
}

std::string Session::rollHistory(int marker) {
  std::vector<int> order;
  for (const auto& f : doc_->features()) order.push_back(f.id);
  return setTimeline(order, marker);
}

std::string Session::beginHistoryScrub() {
  if (doc_->hasOpenTransaction()) return "finish the current command first";
  scrubStart_ = doc_->historyMarker();
  doc_->openTransaction("Roll history");
  return {};
}

std::string Session::scrubHistory(int marker) {
  if (scrubStart_ < 0) return "no history drag in progress";
  if (marker == doc_->historyMarker()) return {};
  std::vector<int> order;
  for (const auto& f : doc_->features()) order.push_back(f.id);
  try {
    doc_->setTimeline(order, marker);
    doc_->recompute(commands_);
  } catch (const std::exception& e) {
    return e.what();
  } catch (...) {
    return "the geometry kernel failed";
  }
  notifyChanged();
  return {};
}

void Session::endHistoryScrub(bool keep) {
  if (scrubStart_ < 0) return;
  const bool moved = doc_->historyMarker() != scrubStart_;
  scrubStart_ = -1;
  if (keep && moved) doc_->commitTransaction();
  else doc_->abortTransaction();
  notifyChanged();
}

namespace {
// `name` in `text` as a whole word ("Body1" is not in "Body12").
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

std::map<int, std::set<int>> Session::featureUses() {
  const auto features = doc_->features();
  // Who made each body: the first feature whose effect brings it into being.
  std::map<std::string, int> maker;
  for (const auto& f : features) {
    const Document::FeatureEffect* e = nullptr;
    try {
      e = doc_->featureEffect(f.id);
    } catch (...) {
    }
    if (!e) continue;
    for (const auto& [body, change] : e->bodies)
      if (change.first.IsNull() && !change.second.IsNull() && !maker.count(body)) maker[body] = f.id;
  }
  std::map<int, std::set<int>> uses;
  for (const auto& f : features) {
    std::string text;
    for (const auto& [key, v] : f.inputs)
      if (const auto* s = std::get_if<std::string>(&v)) text += *s + '\n';
    if (text.empty()) continue;
    for (const auto& g : features)
      if (g.id != f.id && mentions(text, g.name)) uses[f.id].insert(g.id);
    for (const auto& [body, id] : maker)
      if (id != f.id && mentions(text, body)) uses[f.id].insert(id);
  }
  return uses;
}

std::string Session::activateComponent(const std::string& name) {
  if (doc_->hasOpenTransaction()) return "finish the current command first";
  if (doc_->activeComponent() == name) return {};
  doc_->openTransaction("Activate Component");
  try {
    doc_->setActiveComponent(name);
  } catch (const std::exception& e) {
    doc_->abortTransaction();
    return e.what();
  }
  doc_->commitTransaction();
  notifyChanged();
  return {};
}

std::string Session::deleteFeature(int featureId) {
  auto err = historyEdit(*doc_, commands_, "Delete feature", [&] { doc_->removeFeature(featureId); });
  if (err.empty()) notifyChanged();
  return err;
}

std::string Session::setFeatureSuppressed(int featureId, bool suppressed) {
  auto err = historyEdit(*doc_, commands_, suppressed ? "Suppress feature" : "Unsuppress feature",
                         [&] { doc_->setFeatureSuppressed(featureId, suppressed); });
  if (err.empty()) notifyChanged();
  return err;
}

std::string Session::setParameter(const std::string& name, const std::string& expression,
                                  const std::string& comment) {
  auto err = historyEdit(*doc_, commands_, "Change parameter",
                         [&] { doc_->setUserParameter(name, expression, comment); });
  if (err.empty()) notifyChanged();
  return err;
}

std::string Session::deleteParameter(const std::string& name) {
  auto err = historyEdit(*doc_, commands_, "Delete parameter", [&] { doc_->removeUserParameter(name); });
  if (err.empty()) notifyChanged();
  return err;
}

std::string Session::renameParameter(const std::string& name, const std::string& newName) {
  auto err = historyEdit(*doc_, commands_, "Rename parameter", [&] { doc_->renameParameter(name, newName); });
  if (err.empty()) notifyChanged();
  return err;
}

std::string Session::setSketchDimension(const std::string& name, const std::string& expression) {
  if (expression.empty()) return "type a value or an expression";
  if (doc_->hasOpenTransaction()) return "finish the current command first";
  // The sketch that owns the dimension.
  int id = -1;
  Inputs in;
  for (const auto& f : doc_->features()) {
    const auto it = f.inputs.find("data");
    if (it == f.inputs.end() || !std::holds_alternative<std::string>(it->second)) continue;
    try {
      auto data = nlohmann::json::parse(std::get<std::string>(it->second));
      if (!data.contains("constraints")) continue;
      bool found = false;
      for (auto& jc : data["constraints"])
        if (jc.value("name", std::string()) == name && !jc.value("driven", false)) {
          jc["expr"] = expression;   // evaluated as the sketch replays
          found = true;
        }
      if (!found) continue;
      id = f.id;
      in = f.inputs;
      in["data"] = data.dump();
      break;
    } catch (const std::exception&) {
    }
  }
  if (id < 0) return "there is no sketch dimension named '" + name + "'";
  doc_->openTransaction("Change dimension");
  try {
    doc_->setFeatureInputs(id, in);
    doc_->recompute(commands_);
    if (const auto f = doc_->feature(id); f && !f->error.empty()) throw DocumentError(f->error);
  } catch (const std::exception& e) {
    doc_->abortTransaction();
    return e.what();
  } catch (...) {
    doc_->abortTransaction();
    return "Change dimension: the geometry kernel failed";
  }
  doc_->commitTransaction();
  notifyChanged();
  return {};
}

std::string Session::setParameterFavorite(const std::string& name, bool favorite) {
  auto err = plainEdit(*doc_, "Favorite", [&] { doc_->setParameterFavorite(name, favorite); });
  if (err.empty()) notifyChanged();
  return err;
}

bool Session::undo() {
  const bool ok = doc_->undo();
  if (ok) notifyChanged();
  return ok;
}

bool Session::redo() {
  const bool ok = doc_->redo();
  if (ok) notifyChanged();
  return ok;
}

int Session::addListener(Listener l) {
  const int id = nextListener_++;
  listeners_.emplace(id, std::move(l));
  return id;
}

void Session::removeListener(int id) { listeners_.erase(id); }

void Session::notifyChanged() {
  // Copy: a listener may add/remove listeners.
  auto copy = listeners_;
  for (auto& [id, l] : copy) l();
}

} // namespace tsr::doc
