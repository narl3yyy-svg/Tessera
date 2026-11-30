// adsk.* compatibility shim (plan §4.5), P0 subset.
//
// Only names and signatures confirmed in Autodesk's public API reference are
// bound here; anything else is left out rather than guessed. Behavioural
// details (e.g. exact error text) are UNRESOLVED until Phase R6 records them
// from the reference — see SPEC/api-surface.md.
//
// Units follow the adsk convention: lengths in cm, angles in radians.
#include "Bindings.h"
#include "tsr/api/PythonHost.h"
#include "tsr/doc/DocCommands.h"
#include "tsr/kernel/Kernel.h"

#include <pybind11/stl.h>
#include <nlohmann/json.hpp>

#include "tsr/sketch/Sketch.h"
#include "tsr/sketch/SketchGeometry.h"

#include <cmath>
#include <set>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <stdexcept>

namespace py = pybind11;

namespace tsr::api {

namespace {

// ---- adsk.core -------------------------------------------------------------
struct ValueInput {
  bool isReal = true;
  double real = 0;
  std::string text;
};

struct Product {
  virtual ~Product() = default;
};

struct Application {};
struct UserInterface {};
enum class DialogResults { DialogError = -1, DialogOK = 0, DialogCancel = 1, DialogYes = 2, DialogNo = 3 };
enum class MessageBoxButtonTypes { OKButtonType = 0, OKCancelButtonType = 1, RetryCancelButtonType = 2,
                                   YesNoButtonType = 3, YesNoCancelButtonType = 4 };
enum class MessageBoxIconTypes { NoIconIconType = 0, QuestionIconType = 1, InformationIconType = 2,
                                 WarningIconType = 3, CriticalIconType = 4 };

// ---- adsk.fusion -----------------------------------------------------------
struct Design : Product {};

struct UserParameter {
  std::string name;
  doc::UserParameter get() const {
    auto p = activeSession().document().userParameter(name);
    if (!p) throw std::runtime_error("parameter '" + name + "' no longer exists");
    return *p;
  }
};

struct UserParameters {};

struct BRepBody {
  std::size_t index;
  doc::Body get() const {
    auto bodies = activeSession().document().bodies();
    if (index >= bodies.size()) throw std::runtime_error("body no longer exists");
    return bodies[index];
  }
};

struct BRepBodies {};
struct Component {};

// ---- sketches and extrudes (the common script path) ----
struct Point3D {
  double x = 0, y = 0, z = 0;
};
struct ConstructionPlane {
  std::string spec;   // "XY", "XZ", "YZ"
};
struct Sketches {};
struct Sketch {
  std::string name;
};
struct SketchCurves {
  std::string sketch;
};
struct SketchLines {
  std::string sketch;
};
struct SketchCircles {
  std::string sketch;
};
struct SketchLine {
  std::string sketch;
  int index;
};
struct SketchCircle {
  std::string sketch;
  int index;
};
struct Profiles {
  std::string sketch;
};
struct Profile {
  std::string sketch;
  int index;
};
struct Features {};
struct ExtrudeFeatures {};
struct RevolveFeatures {};
struct ExtrudeFeature {
  std::string name;
};
struct RevolveFeature {
  std::string name;
};
// Topology of a body, by position in its explorer order (as the body is now).
struct BRepEdge {
  std::size_t body;
  int index;
};
struct BRepFace {
  std::size_t body;
  int index;
};
struct BRepEdges {
  std::size_t body;
};
struct BRepFaces {
  std::size_t body;
};
struct ObjectCollection {
  std::vector<py::object> items;
};
struct FilletFeatures {};
struct ChamferFeatures {};
struct FilletFeatureInput {
  std::vector<std::pair<std::vector<BRepEdge>, ValueInput>> sets;
};
struct ChamferFeatureInput {
  std::vector<BRepEdge> edges;
  ValueInput distance;
  bool set = false;
};
struct FilletFeature {
  std::string name;
};
struct ChamferFeature {
  std::string name;
};
TopoDS_Shape subShape(std::size_t body, TopAbs_ShapeEnum type, int index) {
  const auto bodies = activeSession().document().bodies();
  if (body >= bodies.size()) throw std::runtime_error("body no longer exists");
  TopTools_IndexedMapOfShape map;
  TopExp::MapShapes(bodies[body].shape, type, map);
  if (index < 0 || index >= map.Extent()) throw std::runtime_error("that edge or face no longer exists");
  return map(index + 1);
}
int subCount(std::size_t body, TopAbs_ShapeEnum type) {
  const auto bodies = activeSession().document().bodies();
  if (body >= bodies.size()) return 0;
  TopTools_IndexedMapOfShape map;
  TopExp::MapShapes(bodies[body].shape, type, map);
  return map.Extent();
}
// Edges as Tessera's commands take them: points on them, and their body's name.
std::pair<std::string, std::string> edgeRefs(const std::vector<BRepEdge>& edges) {
  if (edges.empty()) throw std::runtime_error("no edges given");
  const auto bodies = activeSession().document().bodies();
  std::string refs;
  for (const auto& e : edges) {
    if (e.body != edges.front().body) throw std::runtime_error("the edges must all be on one body");
    const auto m = kernel::edgeMidpoint(subShape(e.body, TopAbs_EDGE, e.index));
    char t[96];
    std::snprintf(t, sizeof t, "%.12g,%.12g,%.12g", m.x, m.y, m.z);
    refs += (refs.empty() ? "" : ";") + std::string(t);
  }
  return {bodies[edges.front().body].name, refs};
}
// Edges from an ObjectCollection (or a list, or one edge).
std::vector<BRepEdge> edgesOf(const py::object& o) {
  std::vector<BRepEdge> out;
  auto take = [&](const py::handle& h) {
    if (!py::isinstance<BRepEdge>(h)) throw std::runtime_error("only edges (BRepEdge) can be filleted or chamfered");
    out.push_back(h.cast<BRepEdge>());
  };
  if (py::isinstance<ObjectCollection>(o)) {
    for (const auto& h : o.cast<const ObjectCollection&>().items) take(h);
  } else if (py::isinstance<BRepEdge>(o)) {
    take(o);
  } else {
    for (const auto& h : o) take(h);
  }
  return out;
}

struct ConstructionPlanes {};
struct UnitsManager {};
enum class PatternDistanceType { Extent = 0, Spacing = 1 };
struct RectangularPatternFeatures {};
struct CircularPatternFeatures {};
struct PatternFeature {
  std::string name;
};
struct RectangularPatternFeatureInput {
  std::size_t body = 0;
  std::string direction;
  ValueInput quantity, distance;
  PatternDistanceType type = PatternDistanceType::Extent;
};
struct CircularPatternFeatureInput {
  std::size_t body = 0;
  std::string axis;
  ValueInput quantity{true, 6, {}}, totalAngle{true, 2 * 3.14159265358979323846, {}};
};
std::size_t onlyBody(const py::object& entities) {
  std::vector<std::size_t> bodies;
  auto take = [&](const py::handle& h) {
    if (!py::isinstance<BRepBody>(h)) throw std::runtime_error("patterns of bodies only (BRepBody)");
    bodies.push_back(h.cast<BRepBody>().index);
  };
  if (py::isinstance<ObjectCollection>(entities))
    for (const auto& h : entities.cast<const ObjectCollection&>().items) take(h);
  else if (py::isinstance<BRepBody>(entities))
    take(entities);
  else
    for (const auto& h : entities) take(h);
  if (bodies.size() != 1) throw std::runtime_error("pattern one body at a time");
  return bodies.front();
}
struct ConstructionPlaneInput {
  std::string base;
  ValueInput offset;
  bool set = false;
};

struct ConstructionAxis {
  std::string spec;   // "X", "Y", "Z"
};
struct SketchArcs {
  std::string sketch;
};
struct SketchPoints {
  std::string sketch;
};
struct SketchPoint {
  std::string sketch;
  int index;
};
struct GeometricConstraints {
  std::string sketch;
};
struct GeometricConstraint {
  std::string sketch;
  int index;
};
struct SketchDimensions {
  std::string sketch;
};
struct SketchDimension {
  std::string sketch;
  int index;   // its constraint
};
struct ModelParameter {
  std::string sketch;
  int index;
};
enum class DimensionOrientations { Aligned = 0, Horizontal = 1, Vertical = 2 };
// A free model parameter name (d1, d2 ...) for a new dimension.
std::string nextDimensionName() {
  const auto& doc = activeSession().document();
  std::set<std::string> used;
  for (const auto& m : doc.modelParameters()) used.insert(m.name);
  for (const auto& u : doc.userParameters()) used.insert(u.name);
  for (const auto& r : doc.sketches())
    try {
      for (const auto& c : nlohmann::json::parse(r.data).value("constraints", nlohmann::json::array()))
        if (c.contains("name")) used.insert(c["name"].get<std::string>());
    } catch (const std::exception&) {
    }
  for (int i = 1;; ++i)
    if (!used.count("d" + std::to_string(i))) return "d" + std::to_string(i);
}
struct SketchFittedSplines {
  std::string sketch;
};
struct SketchFittedSpline {
  std::string sketch;
  int index;
};
struct SketchArc {
  std::string sketch;
  int index;
};
enum class FeatureOperations { Join = 0, Cut = 1, Intersect = 2, NewBody = 3, NewComponent = 4 };
struct CombineFeatures {};
struct CombineFeatureInput {
  std::size_t target;
  std::vector<std::size_t> tools;
  FeatureOperations op = FeatureOperations::Join;
  bool keep = false;
};
struct CombineFeature {
  std::string name;
};
// The bodies a feature made or changed, as they are now.
struct FeatureBodies {
  std::vector<std::size_t> bodies;
};
FeatureBodies featureBodies(const std::string& featureName) {
  auto& doc = activeSession().document();
  FeatureBodies out;
  for (const auto& f : doc.features()) {
    if (f.name != featureName) continue;
    const auto* e = doc.featureEffect(f.id);
    if (!e) break;
    const auto bodies = doc.bodies();
    for (size_t i = 0; i < bodies.size(); ++i)
      if (e->bodies.count(bodies[i].name) && !e->bodies.at(bodies[i].name).second.IsNull()) out.bodies.push_back(i);
  }
  return out;
}
const char* operationName(FeatureOperations op) {
  return op == FeatureOperations::Join        ? "Join"
         : op == FeatureOperations::Cut       ? "Cut"
         : op == FeatureOperations::Intersect ? "Intersect"
                                              : "New Body";
}
struct ExtrudeFeatureInput {
  std::string sketch;
  int profile = 0;
  FeatureOperations op = FeatureOperations::NewBody;
  bool symmetric = false;
  bool set = false;
  ValueInput distance;
};
struct RevolveFeatureInput {
  std::string sketch;
  int profile = 0;
  std::string axis;
  FeatureOperations op = FeatureOperations::NewBody;
  bool symmetric = false;
  bool set = false;
  ValueInput angle;
};

// The sketch feature's data changed through `edit`, as one step.
int sketchFeatureId(const std::string& name) {
  for (const auto& f : activeSession().document().features())
    if (f.commandId == doc::kCmdSketch && f.name == name) return f.id;
  throw std::runtime_error("sketch '" + name + "' no longer exists");
}
template <class F>
auto editSketch(const std::string& name, F&& edit) {
  const auto rec = activeSession().document().sketch(name);
  if (!rec) throw std::runtime_error("sketch '" + name + "' no longer exists");
  nlohmann::json data = nlohmann::json::parse(rec->data.empty() ? std::string("{}") : rec->data);
  if (!data.contains("points") || data["points"].empty()) data["points"] = nlohmann::json::array({{0.0, 0.0}});
  if (!data.contains("entities")) data["entities"] = nlohmann::json::array();
  if (!data.contains("constraints")) data["constraints"] = nlohmann::json::array();
  // A point at those coordinates (shared, so lines drawn end to end join).
  auto point = [&](double x, double y) {
    auto& pts = data["points"];
    for (size_t i = 0; i < pts.size(); ++i)
      if (std::abs(pts[i][0].get<double>() - x) < 1e-9 && std::abs(pts[i][1].get<double>() - y) < 1e-9)
        return static_cast<int>(i);
    pts.push_back({x, y});
    return static_cast<int>(pts.size() - 1);
  };
  auto result = edit(data, point);
  tsr::Inputs in;
  in["data"] = data.dump();
  if (auto err = activeSession().editFeature(sketchFeatureId(name), in); !err.empty()) throw std::runtime_error(err);
  return result;
}

void raiseIfError(const std::string& err) {
  if (!err.empty()) throw std::runtime_error(err);
}

} // namespace

void bindAdsk(py::module_& adsk) {
  adsk.doc() = "Tessera implementation of the adsk API (Fusion-compatible)";
  py::module_ core = adsk.def_submodule("core");
  py::module_ fusion = adsk.def_submodule("fusion");

  // ---- adsk.core ----
  py::class_<ValueInput>(core, "ValueInput")
      .def_static("createByReal", [](double v) { return ValueInput{true, v, {}}; }, py::arg("realValue"))
      .def_static("createByString", [](std::string s) { return ValueInput{false, 0, std::move(s)}; },
                  py::arg("stringValue"))
      .def_property_readonly("realValue", [](const ValueInput& v) { return v.isReal ? v.real : 0.0; })
      .def_property_readonly("stringValue", [](const ValueInput& v) { return v.isReal ? std::string{} : v.text; });

  py::class_<Product>(core, "Product");

  py::enum_<DialogResults>(core, "DialogResults")
      .value("DialogError", DialogResults::DialogError)
      .value("DialogOK", DialogResults::DialogOK)
      .value("DialogCancel", DialogResults::DialogCancel)
      .value("DialogYes", DialogResults::DialogYes)
      .value("DialogNo", DialogResults::DialogNo);
  py::enum_<MessageBoxButtonTypes>(core, "MessageBoxButtonTypes")
      .value("OKButtonType", MessageBoxButtonTypes::OKButtonType)
      .value("OKCancelButtonType", MessageBoxButtonTypes::OKCancelButtonType)
      .value("RetryCancelButtonType", MessageBoxButtonTypes::RetryCancelButtonType)
      .value("YesNoButtonType", MessageBoxButtonTypes::YesNoButtonType)
      .value("YesNoCancelButtonType", MessageBoxButtonTypes::YesNoCancelButtonType);
  py::enum_<MessageBoxIconTypes>(core, "MessageBoxIconTypes")
      .value("NoIconIconType", MessageBoxIconTypes::NoIconIconType)
      .value("QuestionIconType", MessageBoxIconTypes::QuestionIconType)
      .value("InformationIconType", MessageBoxIconTypes::InformationIconType)
      .value("WarningIconType", MessageBoxIconTypes::WarningIconType)
      .value("CriticalIconType", MessageBoxIconTypes::CriticalIconType);
  // Messages go to the script's output (the Run Script result), answered OK.
  py::class_<UserInterface>(core, "UserInterface")
      .def("messageBox",
           [](const UserInterface&, const std::string& text, const std::string& title, py::object, py::object) {
             py::print(title.empty() ? text : title + ": " + text);
             return DialogResults::DialogOK;
           },
           py::arg("text"), py::arg("title") = "", py::arg("buttons") = py::none(), py::arg("icon") = py::none());

  py::class_<Application>(core, "Application")
      .def_static("get", [] { return Application{}; })
      .def_property_readonly("userInterface", [](const Application&) { return UserInterface{}; })
      .def_property_readonly("activeProduct", [](const Application&) -> py::object {
        return py::cast(Design{});
      })
      .def_property_readonly("version", [](const Application&) { return std::string(TSR_VERSION_STRING); });

  // ---- adsk.fusion ----
  py::class_<UserParameter>(fusion, "UserParameter")
      .def_property_readonly("name", [](const UserParameter& p) { return p.get().name; })
      .def_property("expression", [](const UserParameter& p) { return p.get().expression; },
                    [](const UserParameter& p, const std::string& e) {
                      raiseIfError(activeSession().setParameter(p.name, e, p.get().comment));
                    })
      .def_property_readonly("unit", [](const UserParameter& p) { return p.get().unit; })
      .def_property("comment", [](const UserParameter& p) { return p.get().comment; },
                    [](const UserParameter& p, const std::string& c) {
                      raiseIfError(activeSession().setParameter(p.name, p.get().expression, c));
                    })
      .def_property("value", [](const UserParameter& p) { return p.get().value; },
                    [](const UserParameter& p, double v) {
                      const auto cur = p.get();
                      const std::string e = formatQuantity(v, parseUnit(cur.unit).value_or(Unit::None));
                      raiseIfError(activeSession().setParameter(p.name, e, cur.comment));
                    })
      .def_property_readonly("isDeletable",
                             [](const UserParameter& p) {
                               return activeSession().document().parameterUsers(p.name).empty();
                             })
      .def("deleteMe", [](const UserParameter& p) { return activeSession().deleteParameter(p.name).empty(); });

  py::class_<UserParameters>(fusion, "UserParameters")
      .def("add",
           [](const UserParameters&, const std::string& name, const ValueInput& value, const std::string& units,
              const std::string& comment) {
             const auto unit = parseUnit(units);
             if (!unit) throw std::runtime_error("unknown unit '" + units + "'");
             const std::string expression = value.isReal ? formatQuantity(value.real, *unit) : value.text;
             raiseIfError(activeSession().run(
                 doc::kCmdAddUserParameter,
                 {{"name", name}, {"expression", expression}, {"unit", units}, {"comment", comment}}));
             return UserParameter{name};
           },
           py::arg("name"), py::arg("value"), py::arg("units"), py::arg("comment"))
      .def_property_readonly("count",
                             [](const UserParameters&) { return activeSession().document().userParameters().size(); })
      .def("item",
           [](const UserParameters&, std::size_t i) -> py::object {
             auto ps = activeSession().document().userParameters();
             return i < ps.size() ? py::cast(UserParameter{ps[i].name}) : py::none();
           },
           py::arg("index"))
      .def("itemByName",
           [](const UserParameters&, const std::string& name) -> py::object {
             return activeSession().document().userParameter(name) ? py::cast(UserParameter{name}) : py::none();
           },
           py::arg("name"))
      .def("__len__", [](const UserParameters&) { return activeSession().document().userParameters().size(); })
      .def("__iter__", [](const UserParameters&) {
        py::list out;
        for (const auto& p : activeSession().document().userParameters()) out.append(UserParameter{p.name});
        return py::iter(out);
      });

  py::class_<ObjectCollection>(core, "ObjectCollection")
      .def_static("create", [] { return ObjectCollection{}; })
      .def("add", [](ObjectCollection& c, py::object o) {
        c.items.push_back(std::move(o));
        return true;
      }, py::arg("item"))
      .def_property_readonly("count", [](const ObjectCollection& c) { return c.items.size(); })
      .def("item", [](const ObjectCollection& c, std::size_t i) -> py::object {
        return i < c.items.size() ? c.items[i] : py::none();
      }, py::arg("index"))
      .def("__len__", [](const ObjectCollection& c) { return c.items.size(); });

  py::class_<BRepEdge>(fusion, "BRepEdge")
      .def_property_readonly("pointOnEdge", [](const BRepEdge& e) {
        const auto m = kernel::edgeMidpoint(subShape(e.body, TopAbs_EDGE, e.index));
        return Point3D{m.x, m.y, m.z};
      })
      .def_property_readonly("length", [](const BRepEdge& e) {
        GProp_GProps g;
        BRepGProp::LinearProperties(subShape(e.body, TopAbs_EDGE, e.index), g);
        return g.Mass();
      });
  py::class_<BRepFace>(fusion, "BRepFace")
      .def_property_readonly("area", [](const BRepFace& f) {
        return kernel::massProperties(subShape(f.body, TopAbs_FACE, f.index)).area;
      })
      .def_property_readonly("edges", [](const BRepFace& f) {
        // This face's edges, as the body's edges.
        const auto bodies = activeSession().document().bodies();
        TopTools_IndexedMapOfShape all;
        TopExp::MapShapes(bodies.at(f.body).shape, TopAbs_EDGE, all);
        py::list out;
        for (TopExp_Explorer x(subShape(f.body, TopAbs_FACE, f.index), TopAbs_EDGE); x.More(); x.Next())
          if (const int i = all.FindIndex(x.Current()); i > 0) out.append(BRepEdge{f.body, i - 1});
        return out;
      });
  py::class_<BRepEdges>(fusion, "BRepEdges")
      .def_property_readonly("count", [](const BRepEdges& e) { return subCount(e.body, TopAbs_EDGE); })
      .def("item", [](const BRepEdges& e, int i) -> py::object {
        return i >= 0 && i < subCount(e.body, TopAbs_EDGE) ? py::cast(BRepEdge{e.body, i}) : py::none();
      }, py::arg("index"))
      .def("__len__", [](const BRepEdges& e) { return subCount(e.body, TopAbs_EDGE); })
      .def("__iter__", [](const BRepEdges& e) {
        py::list out;
        for (int i = 0; i < subCount(e.body, TopAbs_EDGE); ++i) out.append(BRepEdge{e.body, i});
        return py::iter(out);
      });
  py::class_<BRepFaces>(fusion, "BRepFaces")
      .def_property_readonly("count", [](const BRepFaces& f) { return subCount(f.body, TopAbs_FACE); })
      .def("item", [](const BRepFaces& f, int i) -> py::object {
        return i >= 0 && i < subCount(f.body, TopAbs_FACE) ? py::cast(BRepFace{f.body, i}) : py::none();
      }, py::arg("index"))
      .def("__len__", [](const BRepFaces& f) { return subCount(f.body, TopAbs_FACE); });

  py::class_<FilletFeatureInput>(fusion, "FilletFeatureInput")
      .def("addConstantRadiusEdgeSet",
           [](FilletFeatureInput& in, py::object edges, const ValueInput& radius, bool /*isTangentChain*/) {
             in.sets.push_back({edgesOf(edges), radius});
             return true;
           },
           py::arg("edges"), py::arg("radius"), py::arg("isTangentChain") = true);
  py::class_<FilletFeature>(fusion, "FilletFeature")
      .def_property_readonly("name", [](const FilletFeature& f) { return f.name; });
  py::class_<FilletFeatures>(fusion, "FilletFeatures")
      .def("createInput", [](const FilletFeatures&) { return FilletFeatureInput{}; })
      .def("add",
           [](const FilletFeatures&, const FilletFeatureInput& in) {
             if (in.sets.empty()) throw std::runtime_error("add an edge set first (addConstantRadiusEdgeSet)");
             if (in.sets.size() > 3) throw std::runtime_error("at most three edge sets");
             tsr::Inputs cmd;
             for (size_t k = 0; k < in.sets.size(); ++k) {
               const auto [body, refs] = edgeRefs(in.sets[k].first);
               const auto& r = in.sets[k].second;
               const Value radius = r.isReal ? Value(r.real) : Value(r.text);
               if (k == 0) {
                 cmd["body"] = body;
                 cmd["edges"] = refs;
                 cmd["radius"] = radius;
               } else {
                 cmd["edges" + std::to_string(k + 1)] = refs;
                 cmd["radius" + std::to_string(k + 1)] = radius;
               }
             }
             cmd["sets"] = std::to_string(in.sets.size());
             raiseIfError(activeSession().run(doc::kCmdFillet, cmd));
             return FilletFeature{activeSession().document().features().back().name};
           },
           py::arg("input"));
  py::class_<ChamferFeatureInput>(fusion, "ChamferFeatureInput")
      .def("setToEqualDistance", [](ChamferFeatureInput& in, const ValueInput& d) {
        in.distance = d;
        in.set = true;
        return true;
      }, py::arg("distance"));
  py::class_<ChamferFeature>(fusion, "ChamferFeature")
      .def_property_readonly("name", [](const ChamferFeature& f) { return f.name; });
  py::class_<ChamferFeatures>(fusion, "ChamferFeatures")
      .def("createInput",
           [](const ChamferFeatures&, py::object edges, bool /*isTangentChain*/) {
             return ChamferFeatureInput{edgesOf(edges), {}, false};
           },
           py::arg("edges"), py::arg("isTangentChain") = true)
      .def("add",
           [](const ChamferFeatures&, const ChamferFeatureInput& in) {
             if (!in.set) throw std::runtime_error("set the distance first (setToEqualDistance)");
             const auto [body, refs] = edgeRefs(in.edges);
             tsr::Inputs cmd;
             cmd["body"] = body;
             cmd["edges"] = refs;
             cmd["distance"] = in.distance.isReal ? Value(in.distance.real) : Value(in.distance.text);
             raiseIfError(activeSession().run(doc::kCmdChamfer, cmd));
             return ChamferFeature{activeSession().document().features().back().name};
           },
           py::arg("input"));

  py::class_<BRepBody>(fusion, "BRepBody")
      .def_property_readonly("edges", [](const BRepBody& b) { return BRepEdges{b.index}; })
      .def_property_readonly("faces", [](const BRepBody& b) { return BRepFaces{b.index}; })
      .def_property_readonly("name", [](const BRepBody& b) { return b.get().display; })
      .def_property_readonly("volume", [](const BRepBody& b) { return kernel::massProperties(b.get().shape).volume; })
      .def_property_readonly("area", [](const BRepBody& b) { return kernel::massProperties(b.get().shape).area; });

  py::class_<BRepBodies>(fusion, "BRepBodies")
      .def_property_readonly("count", [](const BRepBodies&) { return activeSession().document().bodies().size(); })
      .def("item",
           [](const BRepBodies&, std::size_t i) -> py::object {
             return i < activeSession().document().bodies().size() ? py::cast(BRepBody{i}) : py::none();
           },
           py::arg("index"))
      .def("__len__", [](const BRepBodies&) { return activeSession().document().bodies().size(); });

  // ---- sketches and extrudes ----
  py::class_<Point3D>(core, "Point3D")
      .def_static("create", [](double x, double y, double z) { return Point3D{x, y, z}; }, py::arg("x") = 0.0,
                  py::arg("y") = 0.0, py::arg("z") = 0.0)
      .def_readwrite("x", &Point3D::x)
      .def_readwrite("y", &Point3D::y)
      .def_readwrite("z", &Point3D::z);

  py::class_<ConstructionPlane>(fusion, "ConstructionPlane")
      .def_property_readonly("name", [](const ConstructionPlane& p) { return p.spec; });
  py::class_<ConstructionPlaneInput>(fusion, "ConstructionPlaneInput")
      .def("setByOffset",
           [](ConstructionPlaneInput& in, const ConstructionPlane& plane, const ValueInput& offset) {
             in.base = plane.spec;
             in.offset = offset;
             in.set = true;
             return true;
           },
           py::arg("planarEntity"), py::arg("offset"));
  py::class_<ConstructionPlanes>(fusion, "ConstructionPlanes")
      .def("createInput", [](const ConstructionPlanes&) { return ConstructionPlaneInput{}; })
      .def("add",
           [](const ConstructionPlanes&, const ConstructionPlaneInput& in) {
             if (!in.set) throw std::runtime_error("set how the plane is made first (setByOffset)");
             tsr::Inputs cmd;
             cmd["plane"] = in.base;
             cmd["distance"] = in.offset.isReal ? Value(in.offset.real) : Value(in.offset.text);
             raiseIfError(activeSession().run(doc::kCmdOffsetPlane, cmd));
             return ConstructionPlane{activeSession().document().planes().back().name};
           },
           py::arg("input"))
      .def_property_readonly("count", [](const ConstructionPlanes&) { return activeSession().document().planes().size(); })
      .def("item",
           [](const ConstructionPlanes&, std::size_t i) -> py::object {
             const auto all = activeSession().document().planes();
             return i < all.size() ? py::cast(ConstructionPlane{all[i].name}) : py::none();
           },
           py::arg("index"));

  auto entityOf = [](const std::string& sketchName, int index) {
    const auto rec = activeSession().document().sketch(sketchName);
    if (!rec) throw std::runtime_error("sketch no longer exists");
    const auto es = nlohmann::json::parse(rec->data).value("entities", nlohmann::json::array());
    if (index < 0 || index >= static_cast<int>(es.size())) throw std::runtime_error("curve no longer exists");
    return es[index];
  };
  py::class_<SketchLine>(fusion, "SketchLine")
      .def_property_readonly("startSketchPoint", [entityOf](const SketchLine& l) {
        return SketchPoint{l.sketch, entityOf(l.sketch, l.index)["p"][0].get<int>()};
      })
      .def_property_readonly("endSketchPoint", [entityOf](const SketchLine& l) {
        return SketchPoint{l.sketch, entityOf(l.sketch, l.index)["p"][1].get<int>()};
      });
  py::class_<SketchCircle>(fusion, "SketchCircle")
      .def_property_readonly("centerSketchPoint", [entityOf](const SketchCircle& c) {
        return SketchPoint{c.sketch, entityOf(c.sketch, c.index)["c"].get<int>()};
      });

  py::class_<SketchLines>(fusion, "SketchLines")
      .def("addByTwoPoints",
           [](const SketchLines& l, const Point3D& a, const Point3D& b) {
             return editSketch(l.sketch, [&](nlohmann::json& d, auto& point) {
               const int pa = point(a.x, a.y), pb = point(b.x, b.y);
               d["entities"].push_back({{"type", "line"}, {"p", {pa, pb}}});
               return SketchLine{l.sketch, static_cast<int>(d["entities"].size() - 1)};
             });
           },
           py::arg("startPoint"), py::arg("endPoint"))
      .def("addTwoPointRectangle",
           [](const SketchLines& l, const Point3D& a, const Point3D& b) {
             return editSketch(l.sketch, [&](nlohmann::json& d, auto& point) {
               const int p[4] = {point(a.x, a.y), point(b.x, a.y), point(b.x, b.y), point(a.x, b.y)};
               std::vector<SketchLine> out;
               for (int i = 0; i < 4; ++i) {
                 d["entities"].push_back({{"type", "line"}, {"p", {p[i], p[(i + 1) % 4]}}});
                 out.push_back(SketchLine{l.sketch, static_cast<int>(d["entities"].size() - 1)});
                 // As the familiar rectangle: its sides kept level and upright.
                 d["constraints"].push_back({{"type", i % 2 == 0 ? "horizontal" : "vertical"}, {"e", {out.back().index}}});
               }
               return out;
             });
           },
           py::arg("pointOne"), py::arg("pointTwo"))
      .def("addCenterPointRectangle",
           [](const SketchLines& l, const Point3D& c, const Point3D& corner) {
             return editSketch(l.sketch, [&](nlohmann::json& d, auto& point) {
               const double dx = corner.x - c.x, dy = corner.y - c.y;
               const int p[4] = {point(c.x - dx, c.y - dy), point(c.x + dx, c.y - dy), point(c.x + dx, c.y + dy),
                                 point(c.x - dx, c.y + dy)};
               std::vector<SketchLine> out;
               for (int i = 0; i < 4; ++i) {
                 d["entities"].push_back({{"type", "line"}, {"p", {p[i], p[(i + 1) % 4]}}});
                 out.push_back(SketchLine{l.sketch, static_cast<int>(d["entities"].size() - 1)});
                 // As the familiar rectangle: its sides kept level and upright.
                 d["constraints"].push_back({{"type", i % 2 == 0 ? "horizontal" : "vertical"}, {"e", {out.back().index}}});
               }
               return out;
             });
           },
           py::arg("centerPoint"), py::arg("cornerPoint"));

  py::class_<SketchCircles>(fusion, "SketchCircles")
      .def("addByCenterRadius",
           [](const SketchCircles& c, const Point3D& centre, double radius) {
             if (!(radius > 0)) throw std::runtime_error("the radius must be more than zero");
             return editSketch(c.sketch, [&](nlohmann::json& d, auto& point) {
               const int pc = point(centre.x, centre.y);
               d["entities"].push_back({{"type", "circle"}, {"c", pc}, {"r", radius}});
               return SketchCircle{c.sketch, static_cast<int>(d["entities"].size() - 1)};
             });
           },
           py::arg("centerPoint"), py::arg("radius"));

  py::class_<SketchCurves>(fusion, "SketchCurves")
      .def_property_readonly("sketchLines", [](const SketchCurves& c) { return SketchLines{c.sketch}; })
      .def_property_readonly("sketchCircles", [](const SketchCurves& c) { return SketchCircles{c.sketch}; })
      .def_property_readonly("sketchArcs", [](const SketchCurves& c) { return SketchArcs{c.sketch}; })
      .def_property_readonly("sketchFittedSplines", [](const SketchCurves& c) { return SketchFittedSplines{c.sketch}; });

  auto profilesOf = [](const std::string& name) {
    const auto rec = activeSession().document().sketch(name);
    if (!rec) throw std::runtime_error("sketch '" + name + "' no longer exists");
    const auto frame = activeSession().document().planeFrame(rec->plane, rec->offset);
    return sketch::profiles(sketch::Sketch::fromJson(rec->data), frame);
  };
  py::class_<Profile>(fusion, "Profile");
  py::class_<Profiles>(fusion, "Profiles")
      .def_property_readonly("count", [profilesOf](const Profiles& p) { return profilesOf(p.sketch).size(); })
      .def("item",
           [profilesOf](const Profiles& p, std::size_t i) -> py::object {
             return i < profilesOf(p.sketch).size() ? py::cast(Profile{p.sketch, static_cast<int>(i)}) : py::none();
           },
           py::arg("index"))
      .def("__len__", [profilesOf](const Profiles& p) { return profilesOf(p.sketch).size(); });

  py::class_<Sketch>(fusion, "Sketch")
      .def_property_readonly("name", [](const Sketch& s) { return s.name; })
      .def_property_readonly("sketchCurves", [](const Sketch& s) { return SketchCurves{s.name}; })
      .def_property_readonly("sketchPoints", [](const Sketch& s) { return SketchPoints{s.name}; })
      .def_property_readonly("sketchDimensions", [](const Sketch& s) { return SketchDimensions{s.name}; })
      .def_property_readonly("geometricConstraints", [](const Sketch& s) { return GeometricConstraints{s.name}; })
      .def_property_readonly("profiles", [](const Sketch& s) { return Profiles{s.name}; });

  py::class_<Sketches>(fusion, "Sketches")
      .def("add",
           [](const Sketches&, const ConstructionPlane& plane) {
             // Point 0 is always the sketch's origin.
             const std::string data = R"({"points":[[0,0]],"entities":[],"constraints":[]})";
             raiseIfError(activeSession().run(doc::kCmdSketch, {{"plane", plane.spec}, {"data", data}}));
             return Sketch{activeSession().document().sketches().back().name};
           },
           py::arg("planarEntity"))
      .def_property_readonly("count", [](const Sketches&) { return activeSession().document().sketches().size(); })
      .def("item",
           [](const Sketches&, std::size_t i) -> py::object {
             const auto all = activeSession().document().sketches();
             return i < all.size() ? py::cast(Sketch{all[i].name}) : py::none();
           },
           py::arg("index"));

  py::enum_<FeatureOperations>(fusion, "FeatureOperations")
      .value("JoinFeatureOperation", FeatureOperations::Join)
      .value("CutFeatureOperation", FeatureOperations::Cut)
      .value("IntersectFeatureOperation", FeatureOperations::Intersect)
      .value("NewBodyFeatureOperation", FeatureOperations::NewBody)
      .value("NewComponentFeatureOperation", FeatureOperations::NewComponent);

  py::class_<ExtrudeFeature>(fusion, "ExtrudeFeature")
      .def_property_readonly("name", [](const ExtrudeFeature& f) { return f.name; })
      .def_property_readonly("bodies", [](const ExtrudeFeature& f) { return featureBodies(f.name); });
  py::class_<FeatureBodies>(fusion, "BRepBodiesOfFeature")
      .def_property_readonly("count", [](const FeatureBodies& b) { return b.bodies.size(); })
      .def("item", [](const FeatureBodies& b, std::size_t i) -> py::object {
        return i < b.bodies.size() ? py::cast(BRepBody{b.bodies[i]}) : py::none();
      }, py::arg("index"))
      .def("__len__", [](const FeatureBodies& b) { return b.bodies.size(); })
      .def("__iter__", [](const FeatureBodies& b) {
        py::list out;
        for (auto i : b.bodies) out.append(BRepBody{i});
        return py::iter(out);
      });
  py::class_<CombineFeatureInput>(fusion, "CombineFeatureInput")
      .def_readwrite("isKeepToolBodies", &CombineFeatureInput::keep)
      .def_property("operation", [](const CombineFeatureInput& i) { return i.op; },
                    [](CombineFeatureInput& i, FeatureOperations op) { i.op = op; });
  py::class_<CombineFeature>(fusion, "CombineFeature")
      .def_property_readonly("name", [](const CombineFeature& f) { return f.name; });
  py::class_<CombineFeatures>(fusion, "CombineFeatures")
      .def("createInput",
           [](const CombineFeatures&, const BRepBody& target, py::object tools) {
             CombineFeatureInput in{target.index, {}, FeatureOperations::Join, false};
             auto take = [&](const py::handle& h) { in.tools.push_back(h.cast<BRepBody>().index); };
             if (py::isinstance<ObjectCollection>(tools))
               for (const auto& h : tools.cast<const ObjectCollection&>().items) take(h);
             else if (py::isinstance<BRepBody>(tools))
               take(tools);
             else
               for (const auto& h : tools) take(h);
             return in;
           },
           py::arg("targetBody"), py::arg("toolBodies"))
      .def("add",
           [](const CombineFeatures&, const CombineFeatureInput& in) {
             const auto bodies = activeSession().document().bodies();
             if (in.target >= bodies.size()) throw std::runtime_error("the target body no longer exists");
             std::string tools;
             for (auto t : in.tools) {
               if (t >= bodies.size()) throw std::runtime_error("a tool body no longer exists");
               tools += (tools.empty() ? "" : ";") + bodies[t].name;
             }
             tsr::Inputs cmd;
             cmd["target"] = bodies[in.target].name;
             cmd["tools"] = tools;
             cmd["operation"] = std::string(in.op == FeatureOperations::Cut         ? "Cut"
                                            : in.op == FeatureOperations::Intersect ? "Intersect"
                                                                                    : "Join");
             cmd["keep"] = in.keep;
             raiseIfError(activeSession().run(doc::kCmdCombine, cmd));
             return CombineFeature{activeSession().document().features().back().name};
           },
           py::arg("input"));

  // A profile as Tessera's commands take it: a point inside it.
  auto pickOf = [profilesOf](const std::string& sketchName, int index) {
    const auto all = profilesOf(sketchName);
    if (index < 0 || index >= static_cast<int>(all.size())) throw std::runtime_error("that profile no longer exists");
    char pick[64];
    std::snprintf(pick, sizeof pick, "%.12g,%.12g", all[static_cast<size_t>(index)].x, all[static_cast<size_t>(index)].y);
    return std::string(pick);
  };
  auto valueOf = [](const ValueInput& v) -> Value { return v.isReal ? Value(v.real) : Value(v.text); };

  py::class_<ExtrudeFeatureInput>(fusion, "ExtrudeFeatureInput")
      .def("setDistanceExtent",
           [](ExtrudeFeatureInput& i, bool isSymmetric, const ValueInput& distance) {
             i.symmetric = isSymmetric;
             i.distance = distance;
             i.set = true;
             return true;
           },
           py::arg("isSymmetric"), py::arg("distance"));
  py::class_<RevolveFeatureInput>(fusion, "RevolveFeatureInput")
      .def("setAngleExtent",
           [](RevolveFeatureInput& i, bool isSymmetric, const ValueInput& angle) {
             i.symmetric = isSymmetric;
             i.angle = angle;
             i.set = true;
             return true;
           },
           py::arg("isSymmetric"), py::arg("angle"));
  py::class_<RevolveFeature>(fusion, "RevolveFeature")
      .def_property_readonly("name", [](const RevolveFeature& f) { return f.name; });
  py::class_<ConstructionAxis>(fusion, "ConstructionAxis")
      .def_property_readonly("name", [](const ConstructionAxis& a) { return a.spec; });

  py::class_<RevolveFeatures>(fusion, "RevolveFeatures")
      .def("createInput",
           [](const RevolveFeatures&, const Profile& p, const ConstructionAxis& axis, FeatureOperations op) {
             return RevolveFeatureInput{p.sketch, p.index, axis.spec, op, false, false, {}};
           },
           py::arg("profile"), py::arg("axis"), py::arg("operation"))
      .def("add",
           [pickOf, valueOf](const RevolveFeatures&, const RevolveFeatureInput& i) {
             if (!i.set) throw std::runtime_error("set the angle first (setAngleExtent)");
             tsr::Inputs in;
             in["sketch"] = i.sketch;
             in["profiles"] = pickOf(i.sketch, i.profile);
             in["axis"] = i.axis;
             in["angle"] = valueOf(i.angle);
             in["direction"] = std::string(i.symmetric ? "Symmetric" : "One Side");
             in["operation"] = std::string(operationName(i.op));
             raiseIfError(activeSession().run(doc::kCmdRevolve, in));
             return RevolveFeature{activeSession().document().features().back().name};
           },
           py::arg("input"));

  py::class_<SketchPoint>(fusion, "SketchPoint")
      .def_property_readonly("geometry", [](const SketchPoint& p) {
        const auto rec = activeSession().document().sketch(p.sketch);
        if (!rec) throw std::runtime_error("sketch no longer exists");
        const auto pts = nlohmann::json::parse(rec->data).value("points", nlohmann::json::array());
        if (p.index < 0 || p.index >= static_cast<int>(pts.size())) throw std::runtime_error("point no longer exists");
        return Point3D{pts[p.index][0].get<double>(), pts[p.index][1].get<double>(), 0};
      });
  py::enum_<DimensionOrientations>(fusion, "DimensionOrientations")
      .value("AlignedDimensionOrientation", DimensionOrientations::Aligned)
      .value("HorizontalDimensionOrientation", DimensionOrientations::Horizontal)
      .value("VerticalDimensionOrientation", DimensionOrientations::Vertical);
  auto constraintOf = [](const std::string& sketchName, int index) {
    const auto rec = activeSession().document().sketch(sketchName);
    if (!rec) throw std::runtime_error("sketch no longer exists");
    const auto cs = nlohmann::json::parse(rec->data).value("constraints", nlohmann::json::array());
    if (index < 0 || index >= static_cast<int>(cs.size())) throw std::runtime_error("dimension no longer exists");
    return cs[index];
  };
  py::class_<ModelParameter>(fusion, "ModelParameter")
      .def_property_readonly("name", [constraintOf](const ModelParameter& m) {
        return constraintOf(m.sketch, m.index).value("name", std::string());
      })
      .def_property_readonly("value", [constraintOf](const ModelParameter& m) {
        return constraintOf(m.sketch, m.index).value("v", 0.0);
      })
      .def_property("expression",
                    [constraintOf](const ModelParameter& m) {
                      const auto c = constraintOf(m.sketch, m.index);
                      if (c.contains("expr")) return c["expr"].get<std::string>();
                      const bool angle = c.value("type", std::string()) == "angle";
                      return formatQuantity(c.value("v", 0.0), angle ? Unit::Degree : Unit::Millimeter);
                    },
                    [](const ModelParameter& m, const std::string& e) {
                      editSketch(m.sketch, [&](nlohmann::json& d, auto&) {
                        d["constraints"][m.index]["expr"] = e;
                        return 0;
                      });
                    });
  py::class_<SketchDimension>(fusion, "SketchDimension")
      .def_property_readonly("parameter", [](const SketchDimension& d) { return ModelParameter{d.sketch, d.index}; })
      .def_property_readonly("value", [constraintOf](const SketchDimension& d) {
        return constraintOf(d.sketch, d.index).value("v", 0.0);
      });
  // Curves and points as constraint references: entities "e", points "p".
  auto curveIndex = [](const py::handle& h) -> int {
    if (py::isinstance<SketchLine>(h)) return h.cast<SketchLine>().index;
    if (py::isinstance<SketchCircle>(h)) return h.cast<SketchCircle>().index;
    if (py::isinstance<SketchArc>(h)) return h.cast<SketchArc>().index;
    if (py::isinstance<SketchFittedSpline>(h)) return h.cast<SketchFittedSpline>().index;
    throw std::runtime_error("expected a sketch curve");
  };
  auto addConstraint = [](const std::string& sketchName, nlohmann::json c) {
    return editSketch(sketchName, [&](nlohmann::json& d, auto&) {
      d["constraints"].push_back(std::move(c));
      return GeometricConstraint{sketchName, static_cast<int>(d["constraints"].size() - 1)};
    });
  };
  py::class_<GeometricConstraint>(fusion, "GeometricConstraint");
  py::class_<GeometricConstraints>(fusion, "GeometricConstraints")
      .def("addHorizontal", [curveIndex, addConstraint](const GeometricConstraints& g, py::object line) {
        return addConstraint(g.sketch, {{"type", "horizontal"}, {"e", {curveIndex(line)}}});
      }, py::arg("line"))
      .def("addVertical", [curveIndex, addConstraint](const GeometricConstraints& g, py::object line) {
        return addConstraint(g.sketch, {{"type", "vertical"}, {"e", {curveIndex(line)}}});
      }, py::arg("line"))
      .def("addParallel", [curveIndex, addConstraint](const GeometricConstraints& g, py::object a, py::object b) {
        return addConstraint(g.sketch, {{"type", "parallel"}, {"e", {curveIndex(a), curveIndex(b)}}});
      }, py::arg("lineOne"), py::arg("lineTwo"))
      .def("addPerpendicular", [curveIndex, addConstraint](const GeometricConstraints& g, py::object a, py::object b) {
        return addConstraint(g.sketch, {{"type", "perpendicular"}, {"e", {curveIndex(a), curveIndex(b)}}});
      }, py::arg("lineOne"), py::arg("lineTwo"))
      .def("addEqual", [curveIndex, addConstraint](const GeometricConstraints& g, py::object a, py::object b) {
        return addConstraint(g.sketch, {{"type", "equal"}, {"e", {curveIndex(a), curveIndex(b)}}});
      }, py::arg("curveOne"), py::arg("curveTwo"))
      .def("addTangent", [curveIndex, addConstraint](const GeometricConstraints& g, py::object a, py::object b) {
        return addConstraint(g.sketch, {{"type", "tangent"}, {"e", {curveIndex(a), curveIndex(b)}}});
      }, py::arg("curveOne"), py::arg("curveTwo"))
      .def("addConcentric", [curveIndex, addConstraint](const GeometricConstraints& g, py::object a, py::object b) {
        return addConstraint(g.sketch, {{"type", "concentric"}, {"e", {curveIndex(a), curveIndex(b)}}});
      }, py::arg("entityOne"), py::arg("entityTwo"))
      .def("addCoincident", [curveIndex, addConstraint](const GeometricConstraints& g, const SketchPoint& p, py::object other) {
        // Onto another point, or onto a curve.
        if (py::isinstance<SketchPoint>(other))
          return addConstraint(g.sketch, {{"type", "coincident"}, {"p", {p.index, other.cast<SketchPoint>().index}}});
        return addConstraint(g.sketch, {{"type", "pointOnEntity"}, {"p", {p.index}}, {"e", {curveIndex(other)}}});
      }, py::arg("point"), py::arg("entity"));

  py::class_<SketchDimensions>(fusion, "SketchDimensions")
      .def("addDistanceDimension",
           [](const SketchDimensions& s, const SketchPoint& a, const SketchPoint& b, DimensionOrientations o,
              py::object /*textPoint*/) {
             const std::string name = nextDimensionName();
             return editSketch(s.sketch, [&](nlohmann::json& d, auto&) {
               const auto& pa = d["points"][a.index];
               const auto& pb = d["points"][b.index];
               const double dx = pb[0].get<double>() - pa[0].get<double>(), dy = pb[1].get<double>() - pa[1].get<double>();
               const char* type = o == DimensionOrientations::Horizontal ? "horizontalDistance"
                                  : o == DimensionOrientations::Vertical ? "verticalDistance"
                                                                         : "distance";
               const double v = o == DimensionOrientations::Horizontal ? dx
                                : o == DimensionOrientations::Vertical ? dy
                                                                       : std::hypot(dx, dy);
               d["constraints"].push_back({{"type", type}, {"p", {a.index, b.index}}, {"v", v}, {"name", name}});
               return SketchDimension{s.sketch, static_cast<int>(d["constraints"].size() - 1)};
             });
           },
           py::arg("pointOne"), py::arg("pointTwo"), py::arg("orientation"), py::arg("textPoint") = py::none())
      .def("addDiameterDimension",
           [](const SketchDimensions& s, const SketchCircle& c, py::object /*textPoint*/) {
             const std::string name = nextDimensionName();
             return editSketch(s.sketch, [&](nlohmann::json& d, auto&) {
               const double r = d["entities"][c.index].value("r", 0.0);
               d["constraints"].push_back({{"type", "diameter"}, {"e", {c.index}}, {"v", 2 * r}, {"name", name}});
               return SketchDimension{s.sketch, static_cast<int>(d["constraints"].size() - 1)};
             });
           },
           py::arg("entity"), py::arg("textPoint") = py::none());
  py::class_<SketchPoints>(fusion, "SketchPoints")
      .def("add",
           [](const SketchPoints& p, const Point3D& at) {
             return editSketch(p.sketch, [&](nlohmann::json& d, auto& point) {
               const int i = point(at.x, at.y);
               d["entities"];   // a bare point: no curve
               return SketchPoint{p.sketch, i};
             });
           },
           py::arg("point"))
      .def_property_readonly("count", [](const SketchPoints& p) {
        const auto rec = activeSession().document().sketch(p.sketch);
        return rec ? nlohmann::json::parse(rec->data).value("points", nlohmann::json::array()).size() : 0;
      });
  py::class_<SketchFittedSpline>(fusion, "SketchFittedSpline");
  py::class_<SketchFittedSplines>(fusion, "SketchFittedSplines")
      .def("add",
           [](const SketchFittedSplines& s, py::object points) {
             std::vector<Point3D> pts;
             auto take = [&](const py::handle& h) { pts.push_back(h.cast<Point3D>()); };
             if (py::isinstance<ObjectCollection>(points))
               for (const auto& h : points.cast<const ObjectCollection&>().items) take(h);
             else
               for (const auto& h : points) take(h);
             if (pts.size() < 2) throw std::runtime_error("a spline needs at least two points");
             return editSketch(s.sketch, [&](nlohmann::json& d, auto& point) {
               nlohmann::json fit = nlohmann::json::array();
               for (const auto& p : pts) fit.push_back(point(p.x, p.y));
               d["entities"].push_back({{"type", "spline"}, {"fit", fit}});
               return SketchFittedSpline{s.sketch, static_cast<int>(d["entities"].size() - 1)};
             });
           },
           py::arg("fitPoints"));
  py::class_<SketchArc>(fusion, "SketchArc");
  py::class_<SketchArcs>(fusion, "SketchArcs")
      .def("addByCenterStartSweep",
           [](const SketchArcs& a, const Point3D& centre, const Point3D& start, double sweep) {
             if (std::abs(sweep) < 1e-12) throw std::runtime_error("the sweep must not be zero");
             return editSketch(a.sketch, [&](nlohmann::json& d, auto& point) {
               const double r = std::hypot(start.x - centre.x, start.y - centre.y);
               const double a0 = std::atan2(start.y - centre.y, start.x - centre.x);
               const double ex = centre.x + r * std::cos(a0 + sweep), ey = centre.y + r * std::sin(a0 + sweep);
               const int pc = point(centre.x, centre.y), ps = point(start.x, start.y), pe = point(ex, ey);
               // Stored anticlockwise: a negative sweep runs from the end back to the start.
               d["entities"].push_back({{"type", "arc"}, {"c", pc}, {"p", sweep > 0 ? nlohmann::json{ps, pe} : nlohmann::json{pe, ps}},
                                        {"r", r}});
               return SketchArc{a.sketch, static_cast<int>(d["entities"].size() - 1)};
             });
           },
           py::arg("centerPoint"), py::arg("startPoint"), py::arg("sweepAngle"));

  py::class_<ExtrudeFeatures>(fusion, "ExtrudeFeatures")
      .def("createInput",
           [](const ExtrudeFeatures&, const Profile& p, FeatureOperations op) {
             return ExtrudeFeatureInput{p.sketch, p.index, op, false, false, {}};
           },
           py::arg("profile"), py::arg("operation"))
      .def("add",
           [pickOf, valueOf](const ExtrudeFeatures&, const ExtrudeFeatureInput& i) {
             if (!i.set) throw std::runtime_error("set the extent first (setDistanceExtent)");
             tsr::Inputs in;
             in["sketch"] = i.sketch;
             in["profiles"] = pickOf(i.sketch, i.profile);
             in["distance"] = valueOf(i.distance);
             in["direction"] = std::string(i.symmetric ? "Symmetric" : "One Side");
             in["operation"] = std::string(operationName(i.op));
             raiseIfError(activeSession().run(doc::kCmdExtrude, in));
             return ExtrudeFeature{activeSession().document().features().back().name};
           },
           py::arg("input"))
      .def("addSimple",
           [profilesOf](const ExtrudeFeatures&, const Profile& profile, const ValueInput& distance, FeatureOperations op) {
             const auto all = profilesOf(profile.sketch);
             if (profile.index < 0 || profile.index >= static_cast<int>(all.size()))
               throw std::runtime_error("that profile no longer exists");
             const auto& p = all[static_cast<size_t>(profile.index)];
             char pick[64];
             std::snprintf(pick, sizeof pick, "%.12g,%.12g", p.x, p.y);
             tsr::Inputs in;
             in["sketch"] = profile.sketch;
             in["profiles"] = std::string(pick);
             if (distance.isReal) in["distance"] = distance.real;
             else in["distance"] = distance.text;
             in["operation"] = std::string(op == FeatureOperations::Join        ? "Join"
                                           : op == FeatureOperations::Cut       ? "Cut"
                                           : op == FeatureOperations::Intersect ? "Intersect"
                                                                                : "New Body");
             raiseIfError(activeSession().run(doc::kCmdExtrude, in));
             return ExtrudeFeature{activeSession().document().features().back().name};
           },
           py::arg("profile"), py::arg("distance"), py::arg("operation"));

  py::enum_<PatternDistanceType>(fusion, "PatternDistanceType")
      .value("ExtentPatternDistanceType", PatternDistanceType::Extent)
      .value("SpacingPatternDistanceType", PatternDistanceType::Spacing);
  py::class_<PatternFeature>(fusion, "PatternFeature")
      .def_property_readonly("name", [](const PatternFeature& f) { return f.name; });
  auto quantityOf = [](const ValueInput& v) -> Value {
    return v.isReal ? Value(static_cast<std::int64_t>(std::llround(v.real))) : Value(v.text);
  };
  auto bodyName = [](std::size_t i) {
    const auto bodies = activeSession().document().bodies();
    if (i >= bodies.size()) throw std::runtime_error("the body no longer exists");
    return bodies[i].name;
  };
  py::class_<RectangularPatternFeatureInput>(fusion, "RectangularPatternFeatureInput");
  py::class_<RectangularPatternFeatures>(fusion, "RectangularPatternFeatures")
      .def("createInput",
           [](const RectangularPatternFeatures&, py::object entities, const ConstructionAxis& direction,
              const ValueInput& quantity, const ValueInput& distance, PatternDistanceType type) {
             return RectangularPatternFeatureInput{onlyBody(entities), direction.spec, quantity, distance, type};
           },
           py::arg("inputEntities"), py::arg("directionOneEntity"), py::arg("quantityOne"), py::arg("distanceOne"),
           py::arg("patternDistanceType"))
      .def("add",
           [quantityOf, bodyName](const RectangularPatternFeatures&, const RectangularPatternFeatureInput& in) {
             tsr::Inputs cmd;
             cmd["patternType"] = std::string("Bodies");
             cmd["body"] = bodyName(in.body);
             cmd["direction1"] = in.direction;
             cmd["quantity1"] = quantityOf(in.quantity);
             cmd["distance1"] = in.distance.isReal ? Value(in.distance.real) : Value(in.distance.text);
             cmd["distanceType"] = std::string(in.type == PatternDistanceType::Spacing ? "Spacing" : "Extent");
             cmd["result"] = std::string("New Bodies");
             raiseIfError(activeSession().run(doc::kCmdRectPattern, cmd));
             return PatternFeature{activeSession().document().features().back().name};
           },
           py::arg("input"));
  py::class_<CircularPatternFeatureInput>(fusion, "CircularPatternFeatureInput")
      .def_readwrite("quantity", &CircularPatternFeatureInput::quantity)
      .def_readwrite("totalAngle", &CircularPatternFeatureInput::totalAngle);
  py::class_<CircularPatternFeatures>(fusion, "CircularPatternFeatures")
      .def("createInput",
           [](const CircularPatternFeatures&, py::object entities, const ConstructionAxis& axis) {
             CircularPatternFeatureInput in;
             in.body = onlyBody(entities);
             in.axis = axis.spec;
             return in;
           },
           py::arg("inputEntities"), py::arg("axis"))
      .def("add",
           [quantityOf, bodyName](const CircularPatternFeatures&, const CircularPatternFeatureInput& in) {
             tsr::Inputs cmd;
             cmd["patternType"] = std::string("Bodies");
             cmd["body"] = bodyName(in.body);
             cmd["axis"] = in.axis;
             cmd["quantity"] = quantityOf(in.quantity);
             cmd["angle"] = in.totalAngle.isReal ? Value(in.totalAngle.real) : Value(in.totalAngle.text);
             cmd["result"] = std::string("New Bodies");
             raiseIfError(activeSession().run(doc::kCmdCircPattern, cmd));
             return PatternFeature{activeSession().document().features().back().name};
           },
           py::arg("input"));

  py::class_<Features>(fusion, "Features")
      .def_property_readonly("extrudeFeatures", [](const Features&) { return ExtrudeFeatures{}; })
      .def_property_readonly("revolveFeatures", [](const Features&) { return RevolveFeatures{}; })
      .def_property_readonly("filletFeatures", [](const Features&) { return FilletFeatures{}; })
      .def_property_readonly("chamferFeatures", [](const Features&) { return ChamferFeatures{}; })
      .def_property_readonly("combineFeatures", [](const Features&) { return CombineFeatures{}; })
      .def_property_readonly("rectangularPatternFeatures", [](const Features&) { return RectangularPatternFeatures{}; })
      .def_property_readonly("circularPatternFeatures", [](const Features&) { return CircularPatternFeatures{}; });

  py::class_<Component>(fusion, "Component")
      .def_property_readonly("bRepBodies", [](const Component&) { return BRepBodies{}; })
      .def_property_readonly("sketches", [](const Component&) { return Sketches{}; })
      .def_property_readonly("features", [](const Component&) { return Features{}; })
      .def_property_readonly("xYConstructionPlane", [](const Component&) { return ConstructionPlane{"XY"}; })
      .def_property_readonly("xZConstructionPlane", [](const Component&) { return ConstructionPlane{"XZ"}; })
      .def_property_readonly("yZConstructionPlane", [](const Component&) { return ConstructionPlane{"YZ"}; })
      .def_property_readonly("constructionPlanes", [](const Component&) { return ConstructionPlanes{}; })
      .def_property_readonly("xConstructionAxis", [](const Component&) { return ConstructionAxis{"X"}; })
      .def_property_readonly("yConstructionAxis", [](const Component&) { return ConstructionAxis{"Y"}; })
      .def_property_readonly("zConstructionAxis", [](const Component&) { return ConstructionAxis{"Z"}; });

  // Values in the database units (cm, radians), as the familiar UnitsManager.
  py::class_<UnitsManager>(fusion, "UnitsManager")
      .def_property_readonly("defaultLengthUnits", [](const UnitsManager&) {
        return activeSession().document().lengthUnit();
      })
      .def("evaluateExpression",
           [](const UnitsManager&, const std::string& expression, const std::string& units) {
             const auto u = parseUnit(units.empty() ? activeSession().document().lengthUnit() : units);
             if (!u) throw std::runtime_error("unknown unit '" + units + "'");
             return activeSession().document().evaluate(expression, *u);
           },
           py::arg("expression"), py::arg("units") = "")
      .def("convert",
           [](const UnitsManager&, double value, const std::string& from, const std::string& to) {
             const auto a = parseUnit(from), b = parseUnit(to);
             if (!a || !b) throw std::runtime_error("unknown unit");
             return fromInternal(toInternal(value, *a), *b);
           },
           py::arg("valueInInputUnits"), py::arg("inputUnits"), py::arg("outputUnits"))
      .def("formatInternalValue",
           [](const UnitsManager&, double value, const std::string& units, bool showUnits) {
             const auto u = parseUnit(units.empty() ? activeSession().document().lengthUnit() : units);
             if (!u) throw std::runtime_error("unknown unit '" + units + "'");
             const std::string text = formatQuantity(value, *u);
             return showUnits ? text : text.substr(0, text.find(' '));
           },
           py::arg("internalValue"), py::arg("units") = "", py::arg("showUnits") = true);

  py::class_<Design, Product>(fusion, "Design")
      .def_property_readonly("unitsManager", [](const Design&) { return UnitsManager{}; })
      .def_static("cast", [](py::object o) -> py::object {
        return py::isinstance<Design>(o) ? o : py::none();
      })
      .def_property_readonly("userParameters", [](const Design&) { return UserParameters{}; })
      .def_property_readonly("rootComponent", [](const Design&) { return Component{}; });
}

} // namespace tsr::api
