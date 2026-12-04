// `tsr`: Tessera-only scripting helpers. Not part of the adsk surface.
// This is the generic path that makes every registered command scriptable
// (plan §4.2: API-callable before UI-callable) and drives scripted tests.
#include "Bindings.h"
#include "tsr/api/PythonHost.h"
#include "tsr/doc/DocCommands.h"
#include "tsr/kernel/Io.h"
#include "tsr/kernel/Kernel.h"
#include "tsr/sketch/SketchGeometry.h"
#include "tsr/sketch/SketchOps.h"

#include <BRepAdaptor_Curve.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>

#include <TopoDS_Shape.hxx>

#include <algorithm>
#include <fstream>
#include <nlohmann/json.hpp>
#include <sstream>
#include <BRepAdaptor_Surface.hxx>
#include <array>
#include <pybind11/stl.h>
#include <optional>

namespace py = pybind11;

namespace tsr::api {

namespace {
const char* typeName(InputType t) {
  switch (t) {
    case InputType::Real: return "real";
    case InputType::Integer: return "integer";
    case InputType::Bool: return "bool";
    case InputType::String: return "string";
    case InputType::Choice: return "choice";
    case InputType::Body: return "body";
    case InputType::Sketch: return "sketch";
    case InputType::Profiles: return "profiles";
    case InputType::Edges: return "edges";
    case InputType::Faces: return "faces";
    case InputType::Bodies: return "bodies";
    case InputType::Plane: return "plane";
    case InputType::Vertices: return "vertices";
    case InputType::Axis: return "axis";
    case InputType::JointOrigin: return "jointOrigin";
    case InputType::Features: return "features";
  }
  return "?";
}

py::object toPy(const Value& v) {
  return std::visit([](const auto& x) -> py::object {
    using T = std::decay_t<decltype(x)>;
    if constexpr (std::is_same_v<T, std::monostate>) return py::none();
    else return py::cast(x);
  }, v);
}

Value fromPy(const py::handle& o) {
  if (o.is_none()) return std::monostate{};
  if (py::isinstance<py::bool_>(o)) return o.cast<bool>();
  if (py::isinstance<py::int_>(o)) return o.cast<std::int64_t>();
  if (py::isinstance<py::float_>(o)) return o.cast<double>();
  if (py::isinstance<py::str>(o)) return o.cast<std::string>();
  throw py::type_error("unsupported input value type");
}
std::string base64(const std::string& in) {
  static const char* t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string out;
  out.reserve((in.size() + 2) / 3 * 4);
  for (size_t i = 0; i < in.size(); i += 3) {
    const unsigned n = (static_cast<unsigned>(static_cast<unsigned char>(in[i])) << 16) |
                       (i + 1 < in.size() ? static_cast<unsigned>(static_cast<unsigned char>(in[i + 1])) << 8 : 0u) |
                       (i + 2 < in.size() ? static_cast<unsigned>(static_cast<unsigned char>(in[i + 2])) : 0u);
    out += t[(n >> 18) & 63];
    out += t[(n >> 12) & 63];
    out += i + 1 < in.size() ? t[(n >> 6) & 63] : '=';
    out += i + 2 < in.size() ? t[n & 63] : '=';
  }
  return out;
}
} // namespace

void bindTsr(py::module_& m) {
  m.doc() = "Tessera scripting helpers";

  m.def("commands", [] {
    py::list out;
    for (const Command* c : activeSession().commands().all()) {
      const CommandDef& d = c->def();
      py::list inputs;
      for (const auto& i : d.inputs) {
        py::dict di;
        di["id"] = i.id;
        di["label"] = i.label;
        di["type"] = typeName(i.type);
        di["default"] = toPy(i.defaultValue);
        di["unit"] = std::string(unitSymbol(i.unit));
        di["min"] = i.min ? py::cast(*i.min) : py::none();
        di["max"] = i.max ? py::cast(*i.max) : py::none();
        if (i.type == InputType::Choice) di["choices"] = i.choices;
        inputs.append(di);
      }
      py::dict dd;
      dd["id"] = d.id;
      dd["name"] = d.name;
      dd["workspace"] = d.workspace;
      dd["tab"] = d.tab;
      dd["panel"] = d.panel;
      dd["inputs"] = inputs;
      out.append(dd);
    }
    return out;
  }, "Metadata for every registered command.");

  m.def("run_command", [](const std::string& id, const py::kwargs& kwargs) {
    Inputs in;
    for (auto [k, v] : kwargs) in[k.cast<std::string>()] = fromPy(v);
    if (auto err = activeSession().run(id, in); !err.empty()) throw std::runtime_error(err);
  }, py::arg("command_id"), "Run a command with keyword inputs (Real inputs in internal units: cm, rad).");

  m.def("features", [] {
    py::list out;
    for (const auto& f : activeSession().document().features()) {
      py::dict d;
      d["id"] = f.id;
      d["name"] = f.name;
      d["command"] = f.commandId;
      py::dict in;
      for (const auto& [k, v] : f.inputs) in[py::str(k)] = toPy(v);
      d["inputs"] = in;
      d["error"] = f.error;
      d["suppressed"] = f.suppressed;
      d["rolled_back"] = f.rolledBack;
      d["component"] = f.component;
      d["warning"] = f.warning;
      d["build_ms"] = activeSession().document().featureTime(f.id);
      out.append(d);
    }
    return out;
  }, "The design history (timeline), oldest first.");

  m.def("compute_all", [] {
    if (auto err = activeSession().computeAll(); !err.empty()) throw std::runtime_error(err);
  }, "Compute All: replay every feature from the start.");
  m.def("last_skipped", [] { return activeSession().document().lastSkipped(); },
        "Features after the last change that kept what they made (nothing they read changed).");
  m.def("last_replay", [] { return activeSession().document().lastReplay(); },
        "The last recompute: (features restored from memory, features replayed).");
  m.def("edit_feature", [](int id, const py::kwargs& kwargs) {
    Inputs in;
    for (auto [k, v] : kwargs) in[k.cast<std::string>()] = fromPy(v);
    if (auto err = activeSession().editFeature(id, in); !err.empty()) throw std::runtime_error(err);
  }, py::arg("feature_id"), "Change a feature's inputs and replay the timeline.");
  m.def("delete_feature", [](int id) {
    if (auto err = activeSession().deleteFeature(id); !err.empty()) throw std::runtime_error(err);
  }, py::arg("feature_id"));
  m.def("suppress_feature", [](int id, bool suppressed) {
    if (auto err = activeSession().setFeatureSuppressed(id, suppressed); !err.empty()) throw std::runtime_error(err);
  }, py::arg("feature_id"), py::arg("suppressed") = true);

  m.def("parameters", [] {
    py::list out;
    for (const auto& p : activeSession().document().userParameters()) {
      py::dict d;
      d["name"] = p.name;
      d["expression"] = p.expression;
      d["unit"] = p.unit;
      d["value"] = p.value;
      d["comment"] = p.comment;
      out.append(d);
    }
    return out;
  }, "User parameters (values in internal units: cm, rad).");
  m.def("model_parameters", [] {
    py::list out;
    for (const auto& p : activeSession().document().modelParameters()) {
      py::dict d;
      d["name"] = p.name;
      d["expression"] = p.expression;
      d["owner"] = p.owner;
      d["value"] = p.value;
      d["angle"] = p.angle;
      d["input"] = p.input;   // a feature value's input id; "" for a sketch dimension
      d["label"] = p.label;
      d["unit"] = std::string(unitSymbol(p.unit));
      out.append(d);
    }
    return out;
  }, "Model parameters: sketch dimensions and feature values (d1, d2 ...; values in cm or rad).");
  m.def("rename_parameter", [](const std::string& name, const std::string& newName) {
    if (auto err = activeSession().renameParameter(name, newName); !err.empty()) throw std::runtime_error(err);
  }, py::arg("name"), py::arg("new_name"), "Rename a user or model parameter; expressions that use it follow.");
  m.def("set_sketch_dimension", [](const std::string& name, const std::string& expression) {
    if (auto err = activeSession().setSketchDimension(name, expression); !err.empty()) throw std::runtime_error(err);
  }, py::arg("name"), py::arg("expression"),
     "Give a sketch dimension (d1 ...) a new value or expression ('25 mm', 'width / 2'); the design rebuilds.");
  m.def("set_favorite", [](const std::string& name, bool favorite) {
    if (auto err = activeSession().setParameterFavorite(name, favorite); !err.empty()) throw std::runtime_error(err);
  }, py::arg("name"), py::arg("favorite") = true, "Star a parameter in Change Parameters.");
  m.def("favorite_parameters", [] { return activeSession().document().favoriteParameters(); });
  m.def("group_features", [](const std::vector<int>& ids, const std::string& name) {
    if (auto err = activeSession().groupFeatures(ids, name); !err.empty()) throw std::runtime_error(err);
  }, py::arg("ids"), py::arg("name") = "", "Group neighbouring timeline features (by id) under a name.");
  m.def("ungroup", [](const std::string& name) {
    if (auto err = activeSession().ungroup(name); !err.empty()) throw std::runtime_error(err);
  }, py::arg("name"), "Remove a timeline group (its features stay).");
  m.def("rename_group", [](const std::string& name, const std::string& newName) {
    if (auto err = activeSession().renameGroup(name, newName); !err.empty()) throw std::runtime_error(err);
  }, py::arg("name"), py::arg("new_name"));
  m.def("set_grounded", [](const std::string& component, bool grounded) {
    if (auto err = activeSession().setGrounded(component, grounded); !err.empty()) throw std::runtime_error(err);
  }, py::arg("component"), py::arg("grounded") = true, "Ground or unground a component (joints then move the other part).");
  m.def("is_grounded", [](const std::string& component) { return activeSession().document().isGrounded(component); },
        py::arg("component"));
  m.def("set_contact_set", [](bool enabled, const std::vector<std::string>& components) {
    if (auto err = activeSession().setContactSet(enabled, components); !err.empty()) throw std::runtime_error(err);
  }, py::arg("enabled"), py::arg("components"));
  m.def("contact_collision", [] { return activeSession().contactCollision(); },
        "With contact sets on: which two of their components overlap now, else ''.");
  m.def("selection_sets", [] { return activeSession().document().selectionSets(); },
        "The selection sets kept with the design, as JSON (empty: none).");
  m.def("history_script", [] { return activeSession().historyScript(); },
        "The design's history as a Python script that builds it again in an empty design.");
  m.def("motion_study", [] { return activeSession().document().motionStudy(); },
        "The motion study kept with the design, as JSON (empty: none).");
  m.def("set_motion_study", [](const std::string& json) {
    if (auto err = activeSession().setMotionStudy(json); !err.empty()) throw std::runtime_error(err);
  });
  m.def("motion_contact", [](double t) {
    std::string contact;
    try {
      (void)activeSession().motionStudyFrame(t, {}, &contact);
    } catch (const std::exception& e) {
      throw std::runtime_error(e.what());
    }
    return contact;
  }, "What collides t (0..1) of the way through the motion study (Contact Sets on), else ''.");
  m.def("motion_frame", [](double t) {
    std::vector<tsr::doc::Body> bodies;
    try {
      bodies = activeSession().motionStudyFrame(t);
    } catch (const std::exception& e) {
      throw std::runtime_error(e.what());
    }
    py::dict out;
    for (const auto& b : bodies) {
      const auto box = tsr::kernel::boundingBox(b.shape);
      out[py::str(b.display)] = py::make_tuple(py::make_tuple(box.min.x, box.min.y, box.min.z),
                                               py::make_tuple(box.max.x, box.max.y, box.max.z));
    }
    return out;
  }, "Bounding boxes of the bodies t (0..1) of the way through the motion study (the design is not changed).");
  m.def("drawing", [] { return activeSession().document().drawing(); },
        "The drawing kept with the design, as JSON (empty: none).");
  m.def("set_drawing", [](const std::string& json) {
    if (auto err = activeSession().setDrawing(json); !err.empty()) throw std::runtime_error(err);
  });
  m.def("configurations", [] {
    const auto t = activeSession().document().configurations();
    py::dict d;
    py::list cols, rows;
    for (const auto& c : t.columns) {
      py::dict cd;
      cd["kind"] = c.kind;
      cd["target"] = c.target;
      cols.append(cd);
    }
    for (const auto& r : t.rows) {
      py::dict rd;
      rd["name"] = r.name;
      rd["values"] = r.values;
      rows.append(rd);
    }
    d["columns"] = cols;
    d["rows"] = rows;
    d["active"] = t.active;
    return d;
  }, "The configuration table: columns (kind 'parameter' or 'suppress', target), rows (name, values), active.");
  m.def("set_configurations", [](const py::dict& d) {
    tsr::doc::ConfigTable t;
    if (d.contains("columns"))
      for (const auto& c : d["columns"]) {
        const py::dict cd = c.cast<py::dict>();
        t.columns.push_back({cd["kind"].cast<std::string>(), py::str(cd["target"]).cast<std::string>()});
      }
    if (d.contains("rows"))
      for (const auto& r : d["rows"]) {
        const py::dict rd = r.cast<py::dict>();
        tsr::doc::ConfigRow row{rd["name"].cast<std::string>(), {}};
        for (const auto& v : rd["values"]) row.values.push_back(py::str(v).cast<std::string>());
        row.values.resize(t.columns.size());
        t.rows.push_back(std::move(row));
      }
    if (d.contains("active")) t.active = d["active"].cast<std::string>();
    if (auto err = activeSession().setConfigurations(t); !err.empty()) throw std::runtime_error(err);
  }, py::arg("table"), "Replace the configuration table (one undo step).");
  m.def("activate_configuration", [](const std::string& name) {
    if (auto err = activeSession().activateConfiguration(name); !err.empty()) throw std::runtime_error(err);
  }, py::arg("name"), "Make a configuration the design's state (one undo step).");
  m.def("link_motion", [](int joint1, int joint2, const std::string& a1, const std::string& a2, bool reverse) {
    if (auto err = activeSession().linkMotion(joint1, joint2, a1, a2, reverse); !err.empty()) throw std::runtime_error(err);
  }, py::arg("joint1"), py::arg("joint2"), py::arg("amount1") = "", py::arg("amount2") = "", py::arg("reverse") = false,
     "Motion Link: joint 2 follows joint 1 (amount1 of joint 1 moves joint 2 by amount2); no amounts: unlink.");
  m.def("insert_canvas", [](const std::string& path, const std::string& plane, double width, double x, double y,
                            double angle, double opacity, bool flip, const std::string& name, const std::string& face) {
    std::ifstream f(path, std::ios::binary);
    if (!f) throw std::runtime_error("cannot read " + path);
    const std::string bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    tsr::doc::Canvas c{name, plane, x, y, width, angle, opacity, flip, base64(bytes)};
    // A decal: on a body face ("Body1|x,y,z" picks the face nearest the point).
    if (!face.empty()) {
      const auto bar = face.find('|');
      const auto b = bar == std::string::npos ? std::nullopt : activeSession().document().body(face.substr(0, bar));
      if (!b) throw std::runtime_error("face: write it as Body|x,y,z");
      c.face = face.substr(0, bar) + "|" + kernel::completeFaceReferences(b->shape, face.substr(bar + 1));
      // A curved face: the decal wraps round it, centred on the given point.
      const auto faces = kernel::resolveFaces(b->shape, face.substr(bar + 1));
      std::vector<double> xyz;
      std::stringstream ss(face.substr(bar + 1));
      for (std::string tok; std::getline(ss, tok, ',');) xyz.push_back(std::stod(tok));
      if (!faces.empty() && xyz.size() == 3 &&
          BRepAdaptor_Surface(TopoDS::Face(faces.front()), true).GetType() != GeomAbs_Plane) {
        const auto [ox, oy] = kernel::faceOffsets(faces.front(), {xyz[0], xyz[1], xyz[2]});
        c.x += ox;
        c.y += oy;
      }
    }
    if (auto err = activeSession().addCanvas(c); !err.empty()) throw std::runtime_error(err);
    return activeSession().document().canvases().back().name;
  }, py::arg("path"), py::arg("plane") = "XY", py::arg("width") = 10.0, py::arg("x") = 0.0, py::arg("y") = 0.0,
     py::arg("angle") = 0.0, py::arg("opacity") = 0.5, py::arg("flip") = false, py::arg("name") = "",
     py::arg("face") = "",
     "Insert a canvas: a reference image (PNG, JPEG ...) on a plane, width in cm. Returns its name. With `face` "
     "(\"Body1|x,y,z\"): a decal on that face, wrapping round it when it is curved.");
  m.def("canvases", [] {
    py::list out;
    for (const auto& c : activeSession().document().canvases()) {
      py::dict d;
      d["name"] = c.name;
      d["plane"] = c.plane;
      d["x"] = c.x;
      d["y"] = c.y;
      d["width"] = c.width;
      d["angle"] = c.angle;
      d["opacity"] = c.opacity;
      d["flip"] = c.flip;
      d["image_size"] = c.image.size();
      out.append(d);
    }
    return out;
  }, "The design's canvases (without the image data).");
  m.def("update_canvas", [](const std::string& name, const py::kwargs& kw) {
    const auto all = activeSession().document().canvases();
    auto it = std::find_if(all.begin(), all.end(), [&](const tsr::doc::Canvas& c) { return c.name == name; });
    if (it == all.end()) throw std::runtime_error("there is no canvas named '" + name + "'");
    tsr::doc::Canvas c = *it;
    for (const auto& [k, v] : kw) {
      const std::string key = py::str(k);
      if (key == "x") c.x = v.cast<double>();
      else if (key == "y") c.y = v.cast<double>();
      else if (key == "width") c.width = v.cast<double>();
      else if (key == "angle") c.angle = v.cast<double>();
      else if (key == "opacity") c.opacity = v.cast<double>();
      else if (key == "flip") c.flip = v.cast<bool>();
      else if (key == "plane") c.plane = v.cast<std::string>();
      else if (key == "name") c.name = v.cast<std::string>();
      else throw std::runtime_error("unknown canvas setting '" + key + "'");
    }
    if (auto err = activeSession().updateCanvas(name, c); !err.empty()) throw std::runtime_error(err);
  }, py::arg("name"), "Change a canvas: x, y, width, angle, opacity, flip, plane, name.");
  m.def("remove_canvas", [](const std::string& name) {
    if (auto err = activeSession().removeCanvas(name); !err.empty()) throw std::runtime_error(err);
  }, py::arg("name"));
  m.def("timeline_groups", [] {
    py::list out;
    for (const auto& g : activeSession().document().timelineGroups()) {
      py::dict d;
      d["name"] = g.name;
      d["features"] = g.features;
      out.append(d);
    }
    return out;
  }, "Timeline groups: name and feature ids.");
  m.def("named_views", [] {
    py::list out;
    for (const auto& v : activeSession().document().namedViews()) {
      py::dict d;
      d["name"] = v.name;
      d["eye"] = py::make_tuple(v.eye[0], v.eye[1], v.eye[2]);
      d["target"] = py::make_tuple(v.target[0], v.target[1], v.target[2]);
      d["up"] = py::make_tuple(v.up[0], v.up[1], v.up[2]);
      d["size"] = v.size;
      out.append(d);
    }
    return out;
  }, "The design's named views (eye, target and up in cm; size: the width shown, cm).");
  m.def("add_named_view", [](const std::string& name, std::array<double, 3> eye, std::array<double, 3> target,
                             std::array<double, 3> up, double size) {
    tsr::doc::NamedView v;
    v.name = name;
    for (int i = 0; i < 3; ++i) {
      v.eye[i] = eye[i];
      v.target[i] = target[i];
      v.up[i] = up[i];
    }
    v.size = size;
    if (auto err = activeSession().addNamedView(v); !err.empty()) throw std::runtime_error(err);
  }, py::arg("name"), py::arg("eye"), py::arg("target"), py::arg("up") = std::array<double, 3>{0, 0, 1},
     py::arg("size") = 10.0, "Save a camera as a named view.");
  m.def("rename_named_view", [](const std::string& name, const std::string& newName) {
    if (auto err = activeSession().renameNamedView(name, newName); !err.empty()) throw std::runtime_error(err);
  }, py::arg("name"), py::arg("new_name"));
  m.def("delete_named_view", [](const std::string& name) {
    if (auto err = activeSession().deleteNamedView(name); !err.empty()) throw std::runtime_error(err);
  }, py::arg("name"));
  m.def("set_parameter", [](const std::string& name, const std::string& expression, py::object comment) {
    auto p = activeSession().document().userParameter(name);
    if (!p) throw std::runtime_error("no parameter named '" + name + "'");
    const std::string c = comment.is_none() ? p->comment : comment.cast<std::string>();
    if (auto err = activeSession().setParameter(name, expression, c); !err.empty()) throw std::runtime_error(err);
  }, py::arg("name"), py::arg("expression"), py::arg("comment") = py::none(),
     "Change a parameter's expression; dependent parameters and features update.");
  m.def("delete_parameter", [](const std::string& name) {
    if (auto err = activeSession().deleteParameter(name); !err.empty()) throw std::runtime_error(err);
  }, py::arg("name"));
  m.def("evaluate", [](const std::string& text, const std::string& unit) {
    const auto u = parseUnit(unit);
    if (!u) throw std::runtime_error("unknown unit '" + unit + "'");
    try {
      return activeSession().document().evaluate(text, *u);
    } catch (const std::exception& e) {
      throw std::runtime_error(e.what());
    }
  }, py::arg("expression"), py::arg("unit") = "mm",
     "Evaluate an expression as an input in `unit` would (internal units out; lengths use the document unit).");

  // Sketch editing operations on sketch JSON (as passed to tsr.sketch.create).
  m.def("sketch_fillet", [](const std::string& data, int lineA, int lineB, double radius,
                            std::optional<std::pair<double, double>> pickA, std::optional<std::pair<double, double>> pickB) {
    sketch::Sketch s = sketch::Sketch::fromJson(data);
    sketch::Point a, b;
    if (pickA) a = {pickA->first, pickA->second};
    if (pickB) b = {pickB->first, pickB->second};
    if (auto err = sketch::filletCorner(s, lineA, lineB, radius, nullptr, pickA ? &a : nullptr, pickB ? &b : nullptr);
        !err.empty())
      throw std::runtime_error(err);
    return s.toJson();
  }, py::arg("data"), py::arg("line_a"), py::arg("line_b"), py::arg("radius"), py::arg("pick_a") = py::none(),
     py::arg("pick_b") = py::none(),
     "Round the corner where two curves meet (lines, arcs, splines, elliptical arcs; cm); returns the new sketch JSON. "
     "Curves that cross, or lines that stop short, are trimmed or extended: pick_a / pick_b (x, y) say which side of "
     "each stays (default: the longer).");
  m.def("sketch_chamfer", [](const std::string& data, int lineA, int lineB, double distance, double distance2,
                             std::optional<double> angle) {
    sketch::Sketch s = sketch::Sketch::fromJson(data);
    if (angle) {
      const auto d2 = sketch::chamferAngleDistance(s, lineA, lineB, distance, *angle);
      if (!d2) throw std::runtime_error("Chamfer: that angle leaves no chamfer at this corner (two lines needed)");
      distance2 = *d2;
    }
    if (auto err = sketch::chamferCorner(s, lineA, lineB, distance, nullptr, distance2); !err.empty())
      throw std::runtime_error(err);
    return s.toJson();
  }, py::arg("data"), py::arg("line_a"), py::arg("line_b"), py::arg("distance"), py::arg("distance2") = -1.0,
     py::arg("angle") = py::none(),
     "Bevel the corner between two lines or arcs (cm): equal distances; distance2 for two distances (line_b's); "
     "or angle (radians, from line_a) for distance and angle. Returns the new sketch JSON.");
  m.def("sketch_extend", [](const std::string& data, int line, double x, double y) {
    sketch::Sketch s = sketch::Sketch::fromJson(data);
    if (auto err = sketch::extendCurve(s, line, x, y); !err.empty()) throw std::runtime_error(err);
    return s.toJson();
  }, py::arg("data"), py::arg("line"), py::arg("x"), py::arg("y"), "Extend the line's end nearest (x, y) (cm).");
  m.def("sketch_mirror", [](const std::string& data, const std::vector<int>& entities, int mirrorLine) {
    sketch::Sketch s = sketch::Sketch::fromJson(data);
    if (auto err = sketch::mirrorEntities(s, entities, mirrorLine); !err.empty()) throw std::runtime_error(err);
    return s.toJson();
  }, py::arg("data"), py::arg("entities"), py::arg("mirror_line"));
  m.def("sketch_pattern_rect", [](const std::string& data, const std::vector<int>& entities, double angle, int count1,
                                  double spacing1, int count2, double spacing2) {
    sketch::Sketch s = sketch::Sketch::fromJson(data);
    if (auto err = sketch::rectangularPattern(s, entities, angle, count1, spacing1, count2, spacing2); !err.empty())
      throw std::runtime_error(err);
    return s.toJson();
  }, py::arg("data"), py::arg("entities"), py::arg("angle"), py::arg("count1"), py::arg("spacing1"),
     py::arg("count2") = 1, py::arg("spacing2") = 0.0, "Rectangular sketch pattern (cm, rad).");
  m.def("sketch_pattern_of", [](const std::string& data, int entity) {
    return sketch::patternOf(sketch::Sketch::fromJson(data), entity);
  }, py::arg("data"), py::arg("entity"), "The kept pattern a curve belongs to, as an original or a copy (-1: none).");
  m.def("sketch_pattern_edit", [](const std::string& data, int pattern, int count1, double spacing1, int count2,
                                  double spacing2, double angle) {
    sketch::Sketch s = sketch::Sketch::fromJson(data);
    if (auto err = sketch::editPattern(s, pattern, count1, spacing1, count2, spacing2, angle); !err.empty())
      throw std::runtime_error(err);
    return s.toJson();
  }, py::arg("data"), py::arg("pattern"), py::arg("count1"), py::arg("spacing1") = 0.0, py::arg("count2") = 1,
     py::arg("spacing2") = 0.0, py::arg("angle") = 0.0,
     "A kept sketch pattern made again with new values (cm, rad): rectangular (count1, spacing1, count2, spacing2, "
     "angle = its direction) or circular (count1 = quantity, angle = the angle covered). Returns the new sketch JSON.");
  m.def("sketch_pattern_circular", [](const std::string& data, const std::vector<int>& entities, int center, int count,
                                      double total) {
    sketch::Sketch s = sketch::Sketch::fromJson(data);
    if (auto err = sketch::circularPattern(s, entities, center, count, total); !err.empty()) throw std::runtime_error(err);
    return s.toJson();
  }, py::arg("data"), py::arg("entities"), py::arg("center"), py::arg("count"), py::arg("total"),
     "Circular sketch pattern round a point (rad).");
  m.def("sketch_place", [](const std::string& data, const std::vector<int>& entities, double dx, double dy, double angle,
                           double scale, double cx, double cy, bool copy) {
    sketch::Sketch s = sketch::Sketch::fromJson(data);
    sketch::Placement p;
    p.dx = dx, p.dy = dy, p.angle = angle, p.scale = scale, p.cx = cx, p.cy = cy;
    if (auto err = copy ? sketch::copyEntities(s, entities, p) : sketch::placeEntities(s, entities, p); !err.empty())
      throw std::runtime_error(err);
    return s.toJson();
  }, py::arg("data"), py::arg("entities"), py::arg("dx") = 0.0, py::arg("dy") = 0.0, py::arg("angle") = 0.0,
     py::arg("scale") = 1.0, py::arg("cx") = 0.0, py::arg("cy") = 0.0, py::arg("copy") = false,
     "Move / turn / scale sketch curves (or copies of them).");
  m.def("sketch_offset", [](const std::string& data, int entity, double distance, bool chain) {
    sketch::Sketch s = sketch::Sketch::fromJson(data);
    if (auto err = sketch::offsetChain(s, entity, distance, nullptr, chain); !err.empty()) throw std::runtime_error(err);
    return s.toJson();
  }, py::arg("data"), py::arg("entity"), py::arg("distance"), py::arg("chain") = true,
     "Offset the chain through an entity (cm; closed chains: positive is outward), or with chain=False that curve "
     "alone; returns the new sketch JSON.");
  m.def("insert_dxf", [](const std::string& path, const std::string& plane, double scale) {
    std::ifstream f(path, std::ios::binary);
    if (!f) throw std::runtime_error("cannot read " + path);
    std::stringstream ss;
    ss << f.rdbuf();
    const bool svg = path.size() > 4 && (path.substr(path.size() - 4) == ".svg" || path.substr(path.size() - 4) == ".SVG");
    const sketch::Sketch s = svg ? sketch::fromSvg(ss.str(), scale) : sketch::fromDxf(ss.str(), scale);
    Inputs in{{"plane", plane}, {"data", s.toJson()}};
    if (auto err = activeSession().run(doc::kCmdSketch, in); !err.empty()) throw std::runtime_error(err);
  }, py::arg("path"), py::arg("plane") = "XY", py::arg("scale") = 1.0,
     "Insert DXF / SVG (by the file's extension): a new sketch on the plane from the drawing.");
  m.def("export_sketch_dxf", [](const std::string& name, const std::string& path, bool construction) {
    const auto rec = activeSession().document().sketch(name);
    if (!rec) throw std::runtime_error("no sketch named '" + name + "'");
    std::ofstream f(path, std::ios::binary);
    if (!f) throw std::runtime_error("cannot write " + path);
    f << sketch::toDxf(sketch::Sketch::fromJson(rec->data), construction);
  }, py::arg("sketch"), py::arg("path"), py::arg("construction") = false,
     "Save a sketch as a DXF drawing (millimetres, R12).");
  m.def("sketch_trim", [](const std::string& data, int entity, double x, double y, bool breakOnly) {
    sketch::Sketch s = sketch::Sketch::fromJson(data);
    if (auto err = sketch::trimCurve(s, entity, x, y, breakOnly); !err.empty()) throw std::runtime_error(err);
    return s.toJson();
  }, py::arg("data"), py::arg("entity"), py::arg("x"), py::arg("y"), py::arg("break_only") = false,
     "Trim (or Break) a spline, conic or ellipse at the point (x, y) (cm) up to the nearest crossings.");
  m.def("sketch_curve_distance", [](const std::string& data, int entity, double x, double y) {
    return sketch::curveDistance(sketch::Sketch::fromJson(data), entity, x, y);
  }, py::arg("data"), py::arg("entity"), py::arg("x"), py::arg("y"),
     "How far the point (x, y) is from a curve of the sketch (cm).");
  m.def("sketch_crossings", [](const std::string& data, int entity) {
    std::vector<std::pair<double, double>> out;
    for (const auto& p : sketch::crossings(sketch::Sketch::fromJson(data), entity)) out.emplace_back(p.x, p.y);
    return out;
  }, py::arg("data"), py::arg("entity"), "Where other curves cross an entity (cm).");
  m.def("sketch_spline_handle", [](const std::string& data, int spline, int index, double tx, double ty) {
    sketch::Sketch s = sketch::Sketch::fromJson(data);
    if (auto err = sketch::setSplineHandle(s, spline, index, tx, ty); !err.empty()) throw std::runtime_error(err);
    return s.toJson();
  }, py::arg("data"), py::arg("spline"), py::arg("index"), py::arg("tx"), py::arg("ty"),
     "Set a fit point spline's tangent handle (derivative; 1 = natural speed; (0, 0) frees it).");
  m.def("sketch_curve_end", [](const std::string& data, int entity, bool atEnd) {
    // The curve as built (Curvature constraints applied), at its start or
    // end: the point, the unit direction it runs and its signed curvature.
    const sketch::Sketch s = sketch::Sketch::fromJson(data);
    if (entity < 0 || entity >= static_cast<int>(s.entities.size())) throw std::runtime_error("no such entity");
    const gp_Ax3 xy(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1), gp_Dir(1, 0, 0));
    const TopoDS_Shape sh = sketch::curve(s, xy, entity);
    if (sh.IsNull()) throw std::runtime_error("that curve has no shape");
    BRepAdaptor_Curve c(TopoDS::Edge(sh));
    gp_Pnt p;
    gp_Vec v, a;
    c.D2(atEnd ? c.LastParameter() : c.FirstParameter(), p, v, a);
    const double sp = v.Magnitude();
    if (sp < 1e-12) throw std::runtime_error("the curve has no direction there");
    return py::make_tuple(p.X(), p.Y(), v.X() / sp, v.Y() / sp, (v.X() * a.Y() - v.Y() * a.X()) / (sp * sp * sp));
  }, py::arg("data"), py::arg("entity"), py::arg("at_end") = false,
     "A sketch curve at its start (or end): (x, y, dx, dy, curvature), running its own way (cm).");
  m.def("sketch_spline_handles", [](const std::string& data, int spline) {
    std::vector<py::tuple> out;
    for (const auto& h : sketch::splineHandles(sketch::Sketch::fromJson(data), spline))
      out.push_back(py::make_tuple(h.index, h.x, h.y, h.tx, h.ty, h.set));
    return out;
  }, py::arg("data"), py::arg("spline"), "Tangent handles: (index, x, y, tx, ty, set) per fit point.");
  m.def("sketch_projected_ellipse", [](const std::string& body, std::array<double, 3> point, const std::string& plane,
                                       double offset) {
    const auto b = activeSession().document().body(body);
    if (!b) throw std::runtime_error("no body named '" + body + "'");
    std::ostringstream ref;
    ref.precision(12);
    ref << point[0] << ',' << point[1] << ',' << point[2];
    const auto found = kernel::resolveEdges(b->shape, ref.str());
    if (found.empty()) throw std::runtime_error("no edge there");
    const auto el = sketch::projectedEllipse(TopoDS::Edge(found.front()), sketch::planeFrame(plane, offset));
    if (!el) throw std::runtime_error("that edge is not an ellipse seen from this plane");
    py::dict d;
    d["cx"] = el->cx, d["cy"] = el->cy, d["ax"] = el->ax, d["ay"] = el->ay, d["minor"] = el->minor, d["full"] = el->full;
    d["start"] = py::make_tuple(el->sx, el->sy), d["end"] = py::make_tuple(el->ex, el->ey);
    return d;
  }, py::arg("body"), py::arg("point"), py::arg("plane"), py::arg("offset") = 0.0,
     "How the body edge at a point looks from a sketch plane when it is an ellipse or a tilted circle: its centre, "
     "long axis end, other half axis and (for an arc) ends, in sketch coordinates (cm).");
  m.def("sketch_section", [](const std::string& body, const std::string& plane, double offset, const std::string& data) {
    const auto b = activeSession().document().body(body);
    if (!b) throw std::runtime_error("no body named '" + body + "'");
    sketch::Sketch s = sketch::Sketch::fromJson(data);
    if (sketch::sectionCurves(s, activeSession().document().planeFrame(plane, offset), b->shape, body + "|section") == 0)
      throw std::runtime_error("Intersect: that body does not cross the sketch plane");
    return s.toJson();
  }, py::arg("body"), py::arg("plane"), py::arg("offset") = 0.0, py::arg("data") = std::string(),
     "Intersect: where a body crosses a sketch plane, as fixed projected curves that follow the body.");
  m.def("sketch_include", [](const std::string& data, const std::string& plane, const std::string& body,
                             const std::vector<int>& edges, double offset) {
    const auto b = activeSession().document().body(body);
    if (!b) throw std::runtime_error("no body named '" + body + "'");
    TopTools_IndexedMapOfShape map;
    TopExp::MapShapes(b->shape, TopAbs_EDGE, map);
    std::vector<TopoDS_Edge> picked;
    if (edges.empty())
      for (int i = 1; i <= map.Extent(); ++i) picked.push_back(TopoDS::Edge(map(i)));
    for (int i : edges) {
      if (i < 0 || i >= map.Extent()) throw std::runtime_error("the body has no edge " + std::to_string(i));
      picked.push_back(TopoDS::Edge(map(i + 1)));
    }
    sketch::Sketch s = sketch::Sketch::fromJson(data);
    std::vector<std::string> sources;   // each copy follows its body edge
    for (const auto& e : picked) {
      try {
        sources.push_back(body + "|" + kernel::completeEdgeReferences(b->shape, kernel::edgeReference(b->shape, e)));
      } catch (const std::exception&) {
        sources.emplace_back();
      }
    }
    if (sketch::includeEdges(s, sketch::planeFrame(plane, offset), picked, sources) == 0)
      throw std::runtime_error("Include 3D Geometry: nothing to include");
    return s.toJson();
  }, py::arg("data"), py::arg("plane"), py::arg("body"), py::arg("edges") = std::vector<int>{}, py::arg("offset") = 0.0,
     "Include 3D Geometry: a body's edges (all, or by index) in the sketch, as they are in space.");

  m.def("sketch_project_to_surface", [](const std::string& data, const std::string& plane, const std::string& body,
                                        std::array<double, 3> facePoint, const std::vector<int>& entities, double offset, bool closest,
                                        std::optional<std::array<double, 3>> direction) {
    const auto b = activeSession().document().body(body);
    if (!b) throw std::runtime_error("no body named '" + body + "'");
    // The face nearest the given point.
    const gp_Pnt q(facePoint[0], facePoint[1], facePoint[2]);
    TopoDS_Shape face;
    double best = 1e300;
    for (TopExp_Explorer x(b->shape, TopAbs_FACE); x.More(); x.Next()) {
      BRepExtrema_DistShapeShape d(BRepBuilderAPI_MakeVertex(q).Vertex(), x.Current());
      if (d.IsDone() && d.Value() < best) {
        best = d.Value();
        face = x.Current();
      }
    }
    if (face.IsNull()) throw std::runtime_error("the body has no faces");
    sketch::Sketch s = sketch::Sketch::fromJson(data);
    std::optional<gp_Dir> dir;
    if (direction) {
      const gp_Vec v((*direction)[0], (*direction)[1], (*direction)[2]);
      if (v.Magnitude() < 1e-12) throw std::runtime_error("Project to Surface: the direction has no length");
      dir = gp_Dir(v);
    }
    if (sketch::projectToSurface(s, sketch::planeFrame(plane, offset), face, entities, closest, dir ? &*dir : nullptr) == 0)
      throw std::runtime_error("Project to Surface: nothing landed on that face");
    return s.toJson();
  }, py::arg("data"), py::arg("plane"), py::arg("body"), py::arg("face_point"), py::arg("entities"),
     py::arg("offset") = 0.0, py::arg("closest") = false, py::arg("direction") = py::none(),
     "Project to Surface: sketch curves projected along the sketch normal (or `direction`, x y z) onto the body face "
     "nearest face_point (cm).");
  m.def("bounding_box", [](const std::string& name) {
    const auto b = activeSession().document().body(name);
    if (!b) throw std::runtime_error("no body named '" + name + "'");
    const auto bb = kernel::boundingBox(b->shape);
    return py::make_tuple(py::make_tuple(bb.min.x, bb.min.y, bb.min.z), py::make_tuple(bb.max.x, bb.max.y, bb.max.z));
  }, py::arg("body"), "A body's bounding box ((xmin, ymin, zmin), (xmax, ymax, zmax)) in cm.");
  m.def("sketch_solve", [](const std::string& data, const std::vector<int>& locked, bool dense) {
    sketch::Sketch s = sketch::Sketch::fromJson(data);
    sketch::setSolverDense(dense);
    sketch::SolveResult r;
    try {
      r = sketch::solve(s, locked);
    } catch (...) {
      sketch::setSolverDense(false);
      throw;
    }
    sketch::setSolverDense(false);
    py::dict out;
    out["ok"] = r.ok;
    out["dof"] = r.dof;
    out["iterations"] = r.iterations;
    out["message"] = r.message;
    out["data"] = s.toJson();
    out["point_fixed"] = r.pointFixed;
    out["entity_fixed"] = r.entityFixed;
    return out;
  }, py::arg("data"), py::arg("locked") = std::vector<int>{}, py::arg("dense") = false,
     "Solve a sketch (JSON): ok, the degrees of freedom left, the solved sketch and which points and "
     "entities are fully determined. locked: points held where they are. dense: use dense matrices only.");
  m.def("sketch_constrain", [](const std::string& data, const std::string& constraint) {
    // The constraint goes through the sketch's own reader, then is added the
    // way the editor adds one: only if it fits and takes a freedom away.
    auto j = nlohmann::json::parse(data);
    j["constraints"].push_back(nlohmann::json::parse(constraint));
    sketch::Sketch s = sketch::Sketch::fromJson(j.dump());
    const sketch::Constraint c = s.constraints.back();
    s.constraints.pop_back();
    if (const std::string err = sketch::addConstraintChecked(s, c); !err.empty()) throw std::runtime_error(err);
    return s.toJson();
  }, py::arg("data"), py::arg("constraint"),
     "Add one constraint (JSON, as in a sketch's \"constraints\") as the editor does: refused with the reason when "
     "it conflicts or is already implied. Returns the solved sketch JSON.");
  m.def("sketch_data", [](const std::string& name) {
    const auto rec = activeSession().document().sketch(name);
    if (!rec) throw std::runtime_error("no sketch named '" + name + "'");
    return rec->data;
  }, py::arg("sketch"), "A sketch as solved (JSON: points in cm, entities, constraints).");
  m.def("roll_history", [](int marker) {
    if (auto err = activeSession().rollHistory(marker); !err.empty()) throw std::runtime_error(err);
  }, py::arg("position"), "Move the timeline's history marker: replay only the first `position` features.");
  m.def("begin_history_scrub", [] {
    if (auto err = activeSession().beginHistoryScrub(); !err.empty()) throw std::runtime_error(err);
  }, "Start dragging the history marker: the design follows scrub_history() live, in one transaction.");
  m.def("scrub_history", [](int marker) {
    if (auto err = activeSession().scrubHistory(marker); !err.empty()) throw std::runtime_error(err);
  }, py::arg("position"), "While scrubbing: move the history marker (the design follows).");
  m.def("end_history_scrub", [](bool keep) { activeSession().endHistoryScrub(keep); }, py::arg("keep") = true,
        "Finish scrubbing: keep where the marker is (one undo step) or put everything back.");
  m.def("feature_uses", [] {
    std::map<std::string, std::vector<std::string>> out;
    auto& s = activeSession();
    std::map<int, std::string> names;
    for (const auto& f : s.document().features()) names[f.id] = f.name;
    for (const auto& [id, used] : s.featureUses())
      for (int u : used) out[names[id]].push_back(names[u]);
    return out;
  }, "What each feature uses (name -> names of the features it needs before it).");
  m.def("activate_component", [](const std::string& name) {
    if (auto err = activeSession().activateComponent(name); !err.empty()) throw std::runtime_error(err);
  }, py::arg("name") = std::string(), "Activate a component (new bodies go into it); no name: the design itself.");
  m.def("active_component", [] { return activeSession().document().activeComponent(); },
        "The active component's name (empty: the design itself).");
  m.def("face_name", [](const std::string& body, const std::string& ref) {
    const auto b = activeSession().document().body(body);
    if (!b) throw std::runtime_error("no body named '" + body + "'");
    const auto faces = kernel::resolveFaces(b->shape, ref);
    return faces.empty() ? std::string() : kernel::faceName(faces.front());
  }, py::arg("body"), py::arg("ref"), "The lasting name of the face of `body` at a reference ('x,y,z').");
  m.def("edge_name", [](const std::string& body, const std::string& ref) {
    const auto b = activeSession().document().body(body);
    if (!b) throw std::runtime_error("no body named '" + body + "'");
    const auto edges = kernel::resolveEdges(b->shape, ref);
    return edges.empty() ? std::string() : kernel::edgeName(b->shape, edges.front());
  }, py::arg("body"), py::arg("ref"), "The lasting name of the edge of `body` at a reference ('x,y,z').");
  m.def("history_marker", [] { return activeSession().document().historyMarker(); },
        "How many features the history marker replays.");
  m.def("move_feature", [](const std::string& name, int position) {
    std::vector<int> order;
    int id = -1;
    for (const auto& f : activeSession().document().features()) {
      if (f.name == name) id = f.id;
      else order.push_back(f.id);
    }
    if (id < 0) throw std::runtime_error("no feature named '" + name + "'");
    const int marker = activeSession().document().historyMarker();
    position = std::clamp(position, 0, static_cast<int>(order.size()));
    order.insert(order.begin() + position, id);
    if (auto err = activeSession().setTimeline(order, marker); !err.empty()) throw std::runtime_error(err);
  }, py::arg("name"), py::arg("position"), "Move a feature to another place in the timeline.");
  m.def("set_texture", [](const std::string& body, const std::string& path, double repeat) {
    std::string b64;
    if (!path.empty()) {
      std::ifstream f(path, std::ios::binary);
      if (!f) throw std::runtime_error("cannot read " + path);
      const std::string bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
      b64 = base64(bytes);
    }
    if (auto err = activeSession().setBodyTexture(body, b64, repeat); !err.empty()) throw std::runtime_error(err);
  }, py::arg("body"), py::arg("path"), py::arg("repeat") = 1.0,
     "A body's texture: an image file laid over each face, `repeat` times across (empty path: none).");
  m.def("textures", [] {
    py::dict out;
    const std::string t = activeSession().document().textures();
    if (t.empty()) return out;
    const auto all = nlohmann::json::parse(t);   // kept: items() refers into it
    for (const auto& [k, v] : all.items())
      out[py::str(k)] = py::make_tuple(v.value("image", std::string()).size(), v.value("repeat", 1.0));
    return out;
  }, "Textured bodies: {body: (image size in base64 characters, repeat)}.");
  m.def("set_appearance", [](const std::string& body, const std::string& color) {
    if (auto err = activeSession().setBodyLooks({body}, &color, nullptr); !err.empty()) throw std::runtime_error(err);
  }, py::arg("body"), py::arg("color"), "A body's colour, \"#rrggbb\" (empty: the default).");
  m.def("set_face_appearance", [](const std::string& body, const std::string& faces, const std::string& color) {
    if (auto err = activeSession().setFaceColor(body, faces, color); !err.empty()) throw std::runtime_error(err);
  }, py::arg("body"), py::arg("faces"), py::arg("color"),
     "Appearance on single faces of a body (faces as points 'x,y,z;...' or references), \"#rrggbb\"; empty: back "
     "to the body's own.");
  m.def("face_appearances", [](const std::string& body) {
    const auto b = activeSession().document().body(body);
    if (!b) throw std::runtime_error("no body named '" + body + "'");
    std::vector<py::tuple> out;
    for (const auto& [ref, c] : b->faceColors) {
      kernel::Vec3 centre{};
      try {
        const auto f = kernel::resolveFaces(b->shape, ref);
        if (!f.empty()) {
          const auto bb = kernel::boundingBox(f.front());
          centre = {(bb.min.x + bb.max.x) / 2, (bb.min.y + bb.max.y) / 2, (bb.min.z + bb.max.z) / 2};
        }
      } catch (const kernel::KernelError&) {
        continue;   // that face is gone
      }
      out.push_back(py::make_tuple(py::make_tuple(centre.x, centre.y, centre.z), c));
    }
    return out;
  }, py::arg("body"), "A body's face appearances: ((x, y, z) at the centre of the face's box, \"#rrggbb\").");
  m.def("set_material", [](const std::string& body, const std::string& material) {
    if (auto err = activeSession().setBodyLooks({body}, nullptr, &material); !err.empty()) throw std::runtime_error(err);
  }, py::arg("body"), py::arg("material"), "A body's physical material (empty: none).");
  m.def("materials", [] {
    std::vector<py::tuple> out;
    std::vector<std::string> seen;
    auto add = [&](const doc::PhysicalMaterial& m) {
      if (std::find(seen.begin(), seen.end(), m.name) != seen.end()) return;
      seen.push_back(m.name);
      out.push_back(py::make_tuple(m.name, m.density));
    };
    for (const auto& m : doc::physicalMaterials()) add(m);
    for (const auto& m : activeSession().document().designMaterials()) add(m);
    for (const auto& m : doc::libraryMaterials()) add(m);
    return out;
  }, "The physical materials: built-in, those this design carries, then your library: (name, density in g/cm^3).");
  m.def("material_properties", [](const std::string& name) {
    const auto m = activeSession().document().material(name);
    if (!m) throw std::runtime_error("no material named '" + name + "'");
    py::dict d;
    d["density"] = m->density;
    d["color"] = m->color;
    d["youngs"] = m->youngs;
    d["poisson"] = m->poisson;
    d["yield"] = m->yield;
    d["tensile"] = m->tensile;
    d["conductivity"] = m->conductivity;
    return d;
  }, py::arg("name"),
     "A material's properties: density (g/cm^3), color, youngs (GPa), poisson, yield and tensile (MPa), "
     "conductivity (W/(m K)); 0: not given.");
  m.def("add_material", [](const std::string& name, double density, const std::string& color, const std::string& rename,
                           double youngs, double poisson, double yield, double tensile, double conductivity) {
    try {
      doc::saveLibraryMaterial({name, density, color, youngs, poisson, yield, tensile, conductivity}, rename);
    } catch (const std::exception& e) {
      throw std::runtime_error(e.what());
    }
  }, py::arg("name"), py::arg("density"), py::arg("color") = "#b0b4ba", py::arg("rename") = "",
     py::arg("youngs") = 0.0, py::arg("poisson") = 0.0, py::arg("yield_strength") = 0.0, py::arg("tensile") = 0.0,
     py::arg("conductivity") = 0.0,
     "Adds a material to your library on this machine (density in g/cm^3), or changes the one of that name "
     "(rename: the name it had).");
  m.def("remove_material", [](const std::string& name) {
    try {
      doc::removeLibraryMaterial(name);
    } catch (const std::exception& e) {
      throw std::runtime_error(e.what());
    }
  }, py::arg("name"), "Removes a material from your library (designs that use it keep their copy).");
  m.def("rename", [](const std::string& kind, const std::string& name, const std::string& newName) {
    std::string err;
    if (kind == "body") err = activeSession().renameBody(name, newName);
    else if (kind == "sketch") err = activeSession().renameSketch(name, newName);
    else if (kind == "feature") {
      int id = -1;
      for (const auto& f : activeSession().document().features())
        if (f.name == name) id = f.id;
      err = id < 0 ? "no feature named '" + name + "'" : activeSession().renameFeature(id, newName);
    } else {
      err = "rename: kind is body, sketch or feature";
    }
    if (!err.empty()) throw std::runtime_error(err);
  }, py::arg("kind"), py::arg("name"), py::arg("new_name"), "Rename a body, sketch or timeline feature (one undo step).");
  m.def("mass_properties", [](const std::string& name) {
    const auto b = activeSession().document().body(name);
    if (!b) throw std::runtime_error("no body named '" + name + "'");
    const auto mp = kernel::massProperties(b->shape);
    py::dict d;
    d["volume"] = mp.volume;
    d["area"] = mp.area;
    d["center"] = py::make_tuple(mp.centerOfMass.x, mp.centerOfMass.y, mp.centerOfMass.z);
    d["material"] = b->material;
    d["color"] = b->color;
    if (const auto mat = activeSession().document().material(b->material)) {
      d["density"] = mat->density;
      d["mass"] = mp.volume * mat->density;   // grams (cm^3 x g/cm^3)
    }
    const auto topo = kernel::topologyCounts(b->shape);
    d["faces"] = topo.faces;
    d["solids"] = topo.solids;
    d["surface"] = kernel::isSurfaceBody(b->shape);   // a surface body (SURFACE tab)
    d["sheet"] = !b->sheet.empty();                   // a sheet metal body (SHEET METAL tab)
    d["patches"] = kernel::smoothPatchCount(b->shape);
    return d;
  }, py::arg("body"), "A body's volume (cm3), area (cm2), centre of mass (cm), face count, and smooth patches (faces on one "
     "surface that meet count once).");
  m.def("components", [] {
    py::list out;
    for (const auto& c : activeSession().document().components()) {
      py::dict d;
      d["name"] = c.name;
      d["bodies"] = c.bodies;   // a rigid group: its member components
      d["rigid"] = c.rigid;
      out.append(d);
    }
    return out;
  }, "Components: name and bodies; Rigid Groups too (rigid=True), whose 'bodies' are their member components.");

  m.def("construction", [] {
    const auto& doc = activeSession().document();
    auto xyz = [](const gp_XYZ& v) { return py::make_tuple(v.X(), v.Y(), v.Z()); };
    py::dict out;
    py::list planes, axes, points;
    for (const auto& p : doc.planes()) {
      const gp_Ax3 f = doc.planeFrame(p.name, 0);
      planes.append(py::make_tuple(p.name, xyz(f.Location().XYZ()), xyz(f.Direction().XYZ())));
    }
    for (const auto& a : doc.axes()) axes.append(py::make_tuple(a.name, xyz(a.axis.Location().XYZ()), xyz(a.axis.Direction().XYZ())));
    for (const auto& p : doc.points()) points.append(py::make_tuple(p.name, xyz(p.point.XYZ())));
    out["planes"] = planes;
    out["axes"] = axes;
    out["points"] = points;
    return out;
  }, "Construction geometry: planes (name, origin, normal), axes (name, origin, direction), points (name, position), cm.");
  m.def("tangent_faces", [](const std::string& body, const std::string& faces) {
    const auto b = activeSession().document().body(body);
    if (!b) throw std::runtime_error("no body named '" + body + "'");
    py::list out;
    for (const auto& f : kernel::tangentFaces(b->shape, kernel::resolveFaces(b->shape, faces)))
      out.append(kernel::faceReference(b->shape, f));
    return out;
  }, "The faces joined smoothly to the given ones (references 'x,y,z;...'), the given ones first.");
  m.def("boundary_fill_cells", [](const std::string& tools, const std::string& plane) {
    py::list out;
    try {
      for (const auto& c : doc::boundaryFillCells(activeSession().document(), tools, plane)) {
        py::dict d;
        d["ref"] = c.ref;
        d["volume"] = c.volume;
        out.append(d);
      }
    } catch (const std::exception& e) {
      throw std::runtime_error(e.what());
    }
    return out;
  }, py::arg("tools"), py::arg("plane") = "",
     "Boundary Fill's cells for tool bodies ('Body1;Body2') and an optional plane: each cell's 'ref' (a point inside "
     "it, what tsr.feature.boundaryFill's 'cells' takes) and 'volume' (cm3), ordered by centre.");

  m.def("export", [](const std::string& path, int refinement) {
    const auto format = kernel::formatForPath(path);
    if (!format) throw std::runtime_error("unsupported export type: " + path);
    std::vector<kernel::NamedShape> bodies;
    for (const auto& b : activeSession().document().bodies()) bodies.emplace_back(b.name, b.shape);
    kernel::exportShapes(path, bodies, *format, refinement);
  }, py::arg("path"), py::arg("refinement") = 1, "Export all bodies (STEP, IGES, STL, OBJ, 3MF, BREP; mm).");
  m.def("export_archive", [](const std::string& path) {
    if (auto err = activeSession().exportArchive(path); !err.empty()) throw std::runtime_error(err);
  }, py::arg("path"),
     "The design as an open archive: a ZIP with the design file, its bodies as STEP, the history script and a manifest.");
  m.def("export_configurations", [](const std::string& folder, const std::string& extension) {
    std::vector<std::filesystem::path> written;
    if (auto err = activeSession().exportConfigurations(folder, extension, &written); !err.empty())
      throw std::runtime_error(err);
    py::list out;
    for (const auto& p : written) out.append(p.string());
    return out;
  }, py::arg("folder"), py::arg("extension") = ".step",
     "Every configuration exported in turn, one file each in `folder`; the design is left as it was. Returns the files.");
  m.def("insert", [](const std::string& path) {
    const TopoDS_Shape s = kernel::importShape(path);
    if (auto err = activeSession().run(doc::kCmdInsert, {{"source", path}, {"brep", kernel::toBrep(s)}}); !err.empty())
      throw std::runtime_error(err);
  }, py::arg("path"), "Insert a STEP, IGES, STL or BREP file as bodies.");
  m.def("set_units", [](const std::string& unit) {
    if (auto err = activeSession().run(doc::kCmdUnits, {{"unit", unit}}); !err.empty()) throw std::runtime_error(err);
  }, py::arg("unit"));
  m.def("units", [] { return activeSession().document().lengthUnit(); });

  m.def("undo", [] { return activeSession().undo(); });
  m.def("redo", [] { return activeSession().redo(); });
  m.def("save", [](const std::string& path) { activeSession().save(path); }, py::arg("path"));
  m.def("save_version", [](const std::string& note) {
    if (auto err = activeSession().saveVersion(note); !err.empty()) throw std::runtime_error(err);
    return activeSession().document().versions().back().number;
  }, py::arg("note") = std::string(), "Save the design to its file with a version recorded; its number.");
  m.def("versions", [] {
    py::list out;
    for (const auto& v : activeSession().document().versions()) {
      py::dict d;
      d["number"] = v.number;
      d["note"] = v.note;
      d["time"] = v.time;
      d["app_version"] = v.appVersion;
      out.append(d);
    }
    return out;
  }, "The design's version history (oldest first).");
  m.def("restore_version", [](int number) {
    if (auto err = activeSession().restoreVersion(number); !err.empty()) throw std::runtime_error(err);
  }, py::arg("number"), "Make version `number` the design (unsaved; saving makes it the latest).");
  m.def("open", [](const std::string& path) { activeSession().open(path); }, py::arg("path"));
  m.def("new_document", [] { activeSession().newDocument(); });
}

} // namespace tsr::api
