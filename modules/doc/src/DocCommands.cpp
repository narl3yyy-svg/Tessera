#include "tsr/doc/DocCommands.h"
#include "tsr/doc/Document.h"

#include "tsr/kernel/Io.h"
#include <BRepAlgoAPI_Section.hxx>
#include <map>
#include <BRepClass3d_SolidClassifier.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopTools_ListOfShape.hxx>
#include "tsr/kernel/Kernel.h"
#include <TopoDS_Wire.hxx>
#include <TopTools_HSequenceOfShape.hxx>
#include <ShapeAnalysis_FreeBounds.hxx>
#include <GCPnts_AbscissaPoint.hxx>
#include <BRepAdaptor_CompCurve.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <TopoDS_Compound.hxx>
#include <BRep_Builder.hxx>

#include <BRepBuilderAPI_Copy.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCone.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <Standard_Failure.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <BRepLProp_SLProps.hxx>
#include <GeomAPI_ProjectPointOnSurf.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepTools.hxx>
#include <gp.hxx>
#include <gp_Circ.hxx>
#include <span>
#include <sstream>
#include <BRepAdaptor_Surface.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepGProp.hxx>
#include <BRep_Tool.hxx>
#include <GProp_GProps.hxx>
#include <GeomAPI_IntCS.hxx>
#include <Geom_Line.hxx>
#include <Geom_Plane.hxx>
#include <Geom_TrimmedCurve.hxx>
#include <gp_Lin.hxx>
#include <gp_Pln.hxx>
#include <BRepBndLib.hxx>
#include <Bnd_Box.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <gp_Ax2.hxx>
#include "tsr/sketch/Sketch.h"
#include "tsr/sketch/SketchGeometry.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <optional>
#include <tuple>

#include <cctype>
#include <functional>
#include <nlohmann/json.hpp>
#include <gp_Trsf.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <memory>

namespace tsr::doc {

namespace {

Document& docOf(CommandContext& ctx) {
  auto* d = dynamic_cast<Document*>(&ctx);
  if (!d) throw CommandError("command requires a design document");
  return *d;
}

// Gives every dimension that carries an expression its current value. An
// expression may use the named dimensions (d1, d2 ...) of earlier sketches
// (stored, computed) and of this one (in an order that lets each use the
// ones it needs).
void evaluateDimensions(const Document& doc, sketch::Sketch& s) {
  std::map<std::string, Quantity> own;   // this sketch's named dimensions known so far
  auto note = [&](const sketch::Constraint& c) {
    if (c.name.empty() || c.driven || !sketch::isDimension(c.type)) return;
    own[c.name] = quantityOf(c.value, c.type == sketch::ConstraintType::Angle ? Unit::Degree : Unit::Millimeter);
  };
  std::vector<size_t> pending;
  for (size_t i = 0; i < s.constraints.size(); ++i) {
    const auto& c = s.constraints[i];
    if (!sketch::isDimension(c.type) || c.driven) continue;
    if (c.expression.empty()) note(c);
    else pending.push_back(i);
  }
  // Expressions in an order that lets each use the ones before it.
  while (!pending.empty()) {
    std::vector<size_t> left;
    std::string lastError;
    for (size_t i : pending) {
      auto& c = s.constraints[i];
      const Unit unit = c.type == sketch::ConstraintType::Angle ? Unit::Degree : Unit::Millimeter;
      try {
        c.value = doc.evaluate(c.expression, unit, own);
        note(c);
      } catch (const DocumentError& e) {
        left.push_back(i);
        lastError = std::string(sketch::typeName(c.type)) + " dimension '" + c.expression + "': " + e.what();
      }
    }
    if (left.size() == pending.size()) throw CommandError(lastError);   // unknown names or a cycle
    pending = std::move(left);
  }
  // Conics whose rho is an expression.
  for (auto& e : s.entities) {
    if (e.type != sketch::EntityType::Spline || e.kind != sketch::SplineKind::Conic || e.expression.empty()) continue;
    double rho = 0;
    try {
      rho = doc.evaluate(e.expression, Unit::None, own);
    } catch (const DocumentError& err) {
      throw CommandError("Conic rho '" + e.expression + "': " + err.what());
    }
    if (!(rho > 0 && rho < 1)) throw CommandError("Conic rho '" + e.expression + "' must be between 0 and 1");
    e.radius = rho;
  }
}

bool isIdentifier(const std::string& s) {
  if (s.empty() || !(std::isalpha(static_cast<unsigned char>(s[0])) || s[0] == '_')) return false;
  for (char c : s)
    if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '_')) return false;
  return true;
}

// ---------------------------------------------------------------------------
class AddUserParameter final : public Command {
public:
  AddUserParameter() {
    def_.id = kCmdAddUserParameter;
    def_.name = "Add User Parameter";
    def_.tooltip = "Creates a named parameter that other features can reference.";
    def_.workspace = "Design";
    def_.tab = "Solid";
    def_.panel = "";   // reached through Modify > Change Parameters
    def_.icon = "parameters";
    def_.inputs = {
        {.id = "name", .label = "Name", .tooltip = "Parameter name (letters, digits, underscore).",
         .type = InputType::String, .defaultValue = std::string{}},
        {.id = "unit", .label = "Unit", .tooltip = "mm, cm, m, in, ft, deg, rad, or empty for unitless.",
         .type = InputType::String, .defaultValue = std::string("mm"), .optional = true},
        {.id = "expression", .label = "Expression", .tooltip = "Value, optionally with a unit, e.g. 10 mm.",
         .type = InputType::String, .defaultValue = std::string("1 mm")},
        {.id = "comment", .label = "Comment", .tooltip = {},
         .type = InputType::String, .defaultValue = std::string{}, .optional = true},
    };
  }
  const CommandDef& def() const override { return def_; }

  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    const std::string name = getString(in, "name");
    if (!isIdentifier(name)) return "Name: must start with a letter or underscore and contain only letters, digits and underscores";
    if (parseUnit(name)) return "Name: '" + name + "' is a unit name";
    if (!isValidParameterName(name)) return "Name: '" + name + "' is a function or constant name";
    if (docOf(ctx).userParameter(name)) return "Name: a parameter named '" + name + "' already exists";
    for (const auto& m : docOf(ctx).modelParameters())
      if (m.name == name) return "Name: '" + name + "' is a model parameter (" + m.owner + ")";
    const auto unit = parseUnit(getString(in, "unit"));
    if (!unit) return "Unit: unknown unit '" + getString(in, "unit") + "'";
    try {
      (void)evaluateFor(docOf(ctx), getString(in, "expression"), *unit);
    } catch (const std::exception& e) {
      return std::string("Expression: ") + e.what();
    }
    return {};
  }

  void apply(const Inputs& in, CommandContext& ctx) const override {
    const Unit unit = *parseUnit(getString(in, "unit"));
    UserParameter p;
    p.name = getString(in, "name");
    p.unit = std::string(unitSymbol(unit));
    p.expression = getString(in, "expression");
    p.comment = getString(in, "comment");
    p.value = evaluateFor(docOf(ctx), p.expression, unit);
    docOf(ctx).addUserParameter(p);
  }

private:
  // A parameter's bare numbers take the parameter's own unit.
  static double evaluateFor(const Document& doc, const std::string& text, Unit unit) {
    ExpressionEnv env = doc.expressionEnv();
    try {
      return tsr::evaluateExpression(text, unit, env);
    } catch (const ExpressionError& e) {
      throw CommandError(e.what());
    }
  }

  CommandDef def_;
};

// ---------------------------------------------------------------------------
// Primitives. Each one builds a tool solid and then either adds it as a new
// body or combines it with a target body (Join / Cut / Intersect).

InputDef size(const char* id, const char* label, double defaultCm, const char* tip = "") {
  return InputDef{.id = id, .label = label, .tooltip = tip, .type = InputType::Real,
                  .defaultValue = defaultCm, .unit = Unit::Millimeter, .min = 0.0, .max = std::nullopt,
                  .minExclusive = true};
}

InputDef offset(const char* id, const char* label) {
  return InputDef{.id = id, .label = label, .tooltip = "Position of the primitive's base point.",
                  .type = InputType::Real, .defaultValue = 0.0, .unit = Unit::Millimeter};
}

InputDef choice(const char* id, const char* label, std::vector<std::string> options, const char* tip) {
  std::string first = options.front();
  return InputDef{.id = id, .label = label, .tooltip = tip ? tip : "", .type = InputType::Choice,
                  .defaultValue = first, .choices = std::move(options)};
}

kernel::Vec3 position(const Inputs& in) { return {getReal(in, "x"), getReal(in, "y"), getReal(in, "z")}; }

kernel::Axis axisOf(const Inputs& in) {
  const std::string a = getString(in, "axis");
  return a == "X" ? kernel::Axis::X : a == "Y" ? kernel::Axis::Y : kernel::Axis::Z;
}

// Operation / target inputs shared by everything that makes solid geometry.
void addOperationInputs(CommandDef& d) {
  d.inputs.push_back(choice("operation", "Operation", {"New Body", "Join", "Cut", "Intersect", "New Component"},
                            "New Body, or combine with the target body. New Component: a new body in a "
                            "component of its own."));
  d.inputs.push_back(InputDef{.id = "target", .label = "Target body",
                              .tooltip = "Body to join/cut/intersect. Empty: the most recent body.",
                              .type = InputType::Body, .defaultValue = std::string{}, .optional = true});
}

// Participant Bodies, as in the familiar panel: the bodies a Join, Cut or
// Intersect acts on (ticked in a list). Empty: the target body.
void addParticipants(CommandDef& d) {
  d.inputs.push_back({.id = "participants", .label = "Participant Bodies",
                      .tooltip = "The bodies this joins, cuts or intersects.", .type = InputType::Bodies,
                      .defaultValue = std::string{}, .optional = true, .visibleWhen = "operation=Join|Cut|Intersect"});
}

std::string validateOperation(const Inputs& in, const Document& doc) {
  if (getString(in, "operation") == "New Body" || getString(in, "operation") == "New Component") return {};
  const std::string target = getString(in, "target");
  if (target.empty() ? doc.bodies().empty() : !doc.body(target))
    return target.empty() ? "Operation: there is no body to combine with; choose New Body"
                          : "Target body: '" + target + "' does not exist";
  return {};
}

// Adds `tool` as a new body or combines it with the target body.
std::string stringOr(const Inputs& in, const std::string& id, const std::string& fallback) {
  if (auto it = in.find(id); it != in.end())
    if (auto s = std::get_if<std::string>(&it->second)) return *s;
  return fallback;   // documents made before the input existed
}

// A result that falls apart into separate solids becomes separate bodies, as
// in the familiar tool (a cut through the middle leaves two bodies). The piece
// first in x, then y, then z keeps `name`; the others get new names.
void storeBodies(Document& doc, const std::string& name, const TopoDS_Shape& shape, bool isNew) {
  std::vector<TopoDS_Shape> solids;
  for (TopExp_Explorer x(shape, TopAbs_SOLID); x.More(); x.Next()) solids.push_back(x.Current());
  if (solids.size() <= 1) {
    if (isNew) doc.addBody(name, shape);
    else doc.replaceBody(name, shape);
    return;
  }
  auto key = [](const TopoDS_Shape& s) {
    const auto c = kernel::massProperties(s).centerOfMass;
    return std::tuple(std::round(c.x * 1e6), std::round(c.y * 1e6), std::round(c.z * 1e6));
  };
  std::stable_sort(solids.begin(), solids.end(), [&](const TopoDS_Shape& a, const TopoDS_Shape& b) { return key(a) < key(b); });
  if (isNew) doc.addBody(name, solids.front());
  else doc.replaceBody(name, solids.front());
  for (size_t i = 1; i < solids.size(); ++i) doc.addBody(doc.nextBodyName(), solids[i]);
}

// Participant Bodies: Join merges the tool with every listed body it touches
// (into one body); Cut and Intersect act on each listed body in turn (a body
// cut away entirely, or not overlapping an Intersect, is removed).
void applyToParticipants(Document& doc, const std::string& op, const std::vector<std::string>& names,
                         const TopoDS_Shape& tool) {
  std::vector<std::string> live;
  for (const auto& n : names)
    if (doc.body(n)) live.push_back(n);
  if (live.empty()) throw CommandError("Participant Bodies: none of them exists");
  try {
    if (op == "Join") {
      TopoDS_Shape all = tool;
      std::string into;
      for (const auto& n : live) {
        const TopoDS_Shape s = doc.body(n)->shape;
        if (!kernel::touching(s, tool)) continue;
        all = kernel::boolean(kernel::BooleanOp::Join, all, s);
        if (into.empty()) into = n;
        else doc.removeBody(n);
      }
      if (into.empty()) {   // touches none: joined to the first anyway (separate solids, separate bodies)
        into = live.front();
        all = kernel::boolean(kernel::BooleanOp::Join, all, doc.body(into)->shape);
      }
      doc.noteTool(tool, "join", into);
      storeBodies(doc, into, all, false);
      return;
    }
    const auto kind = op == "Cut" ? kernel::BooleanOp::Cut : kernel::BooleanOp::Intersect;
    doc.noteTool(tool, op == "Cut" ? "cut" : "intersect", live.front());
    for (const auto& n : live) {
      const TopoDS_Shape s = doc.body(n)->shape;
      if (op == "Cut" && !kernel::touching(s, tool)) continue;   // untouched: left as it is
      TopoDS_Shape r;
      try {
        r = kernel::boolean(kind, s, tool);
      } catch (const kernel::KernelError&) {   // nothing left of it
        doc.removeBody(n);
        continue;
      }
      storeBodies(doc, n, r, false);
    }
  } catch (const kernel::KernelError& e) {
    throw CommandError(e.what());
  }
}

// Operation: New Component: a new body (or bodies, when it falls apart) in a
// component of its own.
static void storeAsNewComponent(Document& doc, const TopoDS_Shape& tool) {
  std::vector<std::string> before;
  for (const auto& b : doc.bodies()) before.push_back(b.name);
  doc.noteTool(tool, "new", "");
  storeBodies(doc, doc.nextBodyName(), tool, true);
  Component c;
  c.name = doc.nextComponentName();
  for (const auto& b : doc.bodies())
    if (std::find(before.begin(), before.end(), b.name) == before.end()) c.bodies.push_back(b.name);
  if (!c.bodies.empty()) doc.setComponent(c);
}

void applyOperation(Document& doc, const Inputs& in, const TopoDS_Shape& tool, const std::string& what) {
  if (!kernel::isValid(tool)) throw CommandError(what + ": kernel produced an invalid body");
  const std::string op = getString(in, "operation");
  if (op == "New Component") {
    storeAsNewComponent(doc, tool);
    return;
  }
  if (op != "New Body" && in.count("participants")) {
    std::vector<std::string> names;
    std::stringstream ss(getString(in, "participants"));
    for (std::string n; std::getline(ss, n, ';');)
      if (!n.empty()) names.push_back(n);
    if (!names.empty()) {
      applyToParticipants(doc, op, names, tool);
      return;
    }
  }
  if (op == "New Body") {
    doc.noteTool(tool, "new", "");
    storeBodies(doc, doc.nextBodyName(), tool, true);
    return;
  }
  std::string target = getString(in, "target");
  if (target.empty()) {
    const auto bodies = doc.bodies();
    if (bodies.empty()) throw CommandError("Operation: there is no body to combine with; choose New Body");
    target = bodies.back().name;
  }
  const auto body = doc.body(target);
  if (!body) throw CommandError("Target body: '" + target + "' does not exist");
  const auto kind = op == "Join" ? kernel::BooleanOp::Join
                  : op == "Cut"  ? kernel::BooleanOp::Cut
                                 : kernel::BooleanOp::Intersect;
  doc.noteTool(tool, op == "Join" ? "join" : op == "Cut" ? "cut" : "intersect", target);
  try {
    storeBodies(doc, target, kernel::boolean(kind, body->shape, tool), false);
  } catch (const kernel::KernelError& e) {
    throw CommandError(e.what());
  }
}

void completeFacePlanes(Inputs& in, const Document& doc);   // below

class Primitive : public Command {
public:
  using Builder = std::function<TopoDS_Shape(const Inputs&)>;

  Primitive(const char* id, const char* name, const char* tooltip, const char* icon, std::vector<InputDef> sizes,
            bool hasAxis, Builder build)
      : build_(std::move(build)) {
    def_.id = id;
    def_.name = name;
    def_.tooltip = tooltip;
    def_.workspace = "Design";
    def_.tab = "Solid";
    def_.panel = "Create";
    def_.icon = icon;
    def_.feature = true;
    def_.inputs = std::move(sizes);
    for (auto& d : def_.inputs)
      if (d.id == "height") {   // either way from the base (below it: negative)
        d.min = std::nullopt;
        d.minExclusive = false;
        d.tooltip = "Negative: the other way from the base.";
      }
    def_.inputs.push_back(offset("x", "X"));
    def_.inputs.push_back(offset("y", "Y"));
    def_.inputs.push_back(offset("z", "Z"));
    if (hasAxis) {
      def_.inputs.push_back(choice("axis", "Direction", {"Z", "Y", "X"}, "Axis the primitive is built along."));
      def_.inputs.back().visibleWhen = "plane=";   // drawn on a plane: along its normal
    }
    // Drawn on a plane or flat face (clicked in the canvas): X/Y are then in
    // that plane and Z is along its normal; empty: the world axes.
    def_.inputs.push_back(InputDef{.id = "plane", .label = "Plane", .tooltip = "Where it is drawn.",
                                   .type = InputType::String, .defaultValue = std::string{}, .optional = true,
                                   .visibleWhen = "_never=1"});
    addOperationInputs(def_);
  }
  const CommandDef& def() const override { return def_; }

  void prepare(Inputs& in, CommandContext& ctx) const override { completeFacePlanes(in, docOf(ctx)); }

  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    if (in.count("height") && std::abs(getReal(in, "height")) < 1e-12) return "Height: must not be 0";
    return validateOperation(in, docOf(ctx));
  }

  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    const std::string plane = in.count("plane") ? getString(in, "plane") : std::string();
    Inputs local = in;
    // Built up from the base, then turned over about it for a negative height.
    const bool flip = in.count("height") && getReal(in, "height") < 0;
    if (flip) local["height"] = -getReal(in, "height");
    if (!plane.empty()) local["axis"] = std::string("Z");
    TopoDS_Shape tool;
    try {
      tool = build_(local);
    } catch (const kernel::KernelError& e) {
      throw CommandError(def_.name + ": " + e.what());
    }
    const kernel::Axis axis = plane.empty() && local.count("axis") ? axisOf(local) : kernel::Axis::Z;
    const gp_Dir up = axis == kernel::Axis::X ? gp::DX() : axis == kernel::Axis::Y ? gp::DY() : gp::DZ();
    gp_Trsf t;
    if (flip) {
      // About a line through the base's middle, square to the build axis.
      gp_Pnt mid(getReal(in, "x"), getReal(in, "y"), getReal(in, "z"));
      if (def_.id == kCmdBox)
        mid = gp_Pnt(getReal(in, "x") + getReal(in, "length") / 2, getReal(in, "y") + getReal(in, "width") / 2,
                     getReal(in, "z"));
      const gp_Dir across = up.IsParallel(gp::DX(), 1e-9) ? gp::DY() : gp::DX();
      t.SetRotation(gp_Ax1(mid, across), M_PI);
    }
    if (!plane.empty()) {
      gp_Ax3 frame;
      try {
        frame = doc.planeFrame(plane);
      } catch (const DocumentError& e) {
        throw CommandError(def_.name + ": " + e.what());
      }
      gp_Trsf place;
      place.SetDisplacement(gp_Ax3(), frame);
      t = place * t;
    }
    if (t.Form() != gp_Identity) tool = BRepBuilderAPI_Transform(tool, t, true).Shape();
    applyOperation(doc, in, tool, def_.name);
  }

private:
  CommandDef def_;
  Builder build_;
};

// ---------------------------------------------------------------------------
// Sketch: a feature that stores solved 2D geometry on a plane. The GUI edits
// it in sketch mode; scripts pass the geometry as JSON (tsr::sketch format).
// Projected and included lines, circles, arcs and other edges (kept as
// splines through points along them) that remember their body edge are laid
// onto it again as the body stands now (their fixed points and radius moved
// with it); the solve that follows carries what is tied to them along. An
// edge that cannot be found, or is no longer the same kind of curve seen
// square on, leaves its copy where it was.
void followProjections(const Document& doc, sketch::Sketch& s, const gp_Ax3& frame) {
  auto fixOf = [&](int point) -> sketch::Constraint* {
    for (auto& c : s.constraints)
      if (c.type == sketch::ConstraintType::Fix && c.points.size() == 1 && c.points[0] == point) return &c;
    return nullptr;
  };
  // A point's place in the sketch; included geometry keeps its height too.
  struct At {
    double x = 0, y = 0, z = 0;
  };
  auto at = [&](const gp_Pnt& p, bool space) {
    At q;
    sketch::toSketch(frame, p, q.x, q.y);
    if (space) q.z = gp_Vec(frame.Location(), p).Dot(gp_Vec(frame.Direction()));
    return q;
  };
  auto place = [&](int point, const At& q) {
    if (point < 0 || point >= static_cast<int>(s.points.size())) return;
    s.points[point].x = q.x;
    s.points[point].y = q.y;
    s.points[point].z = q.z;
    if (auto* f = fixOf(point)) {
      f->value = q.x;
      f->value2 = q.y;
      if (f->has3) f->value3 = q.z;
    }
  };
  auto gap = [&](int point, const At& q) {
    const auto& p = s.points[point];
    return std::hypot(p.x - q.x, p.y - q.y, p.z - q.z);
  };
  // One projected curve moved onto a body edge as it is now.
  auto follow = [&](int i, const TopoDS_Edge& edge) {
    sketch::Entity& e = s.entities[i];
    const bool space = e.included;   // Include 3D Geometry: as the edge is in space
    BRepAdaptor_Curve c(edge);
    const double t0 = c.FirstParameter(), t1 = c.LastParameter();
    const At p0 = at(c.Value(t0), space), p1 = at(c.Value(t1), space);
    if (e.type == sketch::EntityType::Line && c.GetType() == GeomAbs_Line) {
      // Keep each end on the nearer new end.
      const bool swap = gap(e.a, p0) > gap(e.a, p1);
      place(e.a, swap ? p1 : p0);
      place(e.b, swap ? p0 : p1);
    } else if (sketch::isRound(e.type) && c.GetType() == GeomAbs_Circle) {
      const gp_Circ circ = c.Circle();
      if (std::abs(std::abs(circ.Axis().Direction().Dot(frame.Direction())) - 1) > 1e-9) return;
      place(e.center, at(circ.Location(), space));
      e.radius = circ.Radius();
      for (auto& k : s.constraints)
        if ((k.type == sketch::ConstraintType::Radius || k.type == sketch::ConstraintType::Diameter) &&
            k.entities.size() == 1 && k.entities[0] == i && k.expression.empty())
          k.value = k.type == sketch::ConstraintType::Radius ? circ.Radius() : 2 * circ.Radius();
      if (e.type == sketch::EntityType::Arc) {
        // Its ends: each onto the nearer end of the edge.
        const bool swap = gap(e.a, p0) > gap(e.a, p1);
        place(e.a, swap ? p1 : p0);
        place(e.b, swap ? p0 : p1);
      }
    } else if (e.type == sketch::EntityType::Ellipse && !space) {
      // An ellipse, or a circle seen at a tilt: the exact ellipse it shows now.
      const auto el = sketch::projectedEllipse(edge, frame);
      if (!el || el->full != e.fit.empty()) return;
      place(e.center, At{el->cx, el->cy, 0});
      // The long axis end on the side it was (either end is the same ellipse).
      const At far{el->ax, el->ay, 0}, near{2 * el->cx - el->ax, 2 * el->cy - el->ay, 0};
      place(e.a, gap(e.a, far) <= gap(e.a, near) ? far : near);
      e.radius = el->minor;
      for (auto& k : s.constraints)
        if (k.type == sketch::ConstraintType::Radius && k.entities.size() == 1 && k.entities[0] == i && k.expression.empty())
          k.value = el->minor;
      if (!el->full) {
        place(e.fit[0], At{el->sx, el->sy, 0});
        place(e.fit[1], At{el->ex, el->ey, 0});
      }
    } else if (e.type == sketch::EntityType::Spline && e.kind == sketch::SplineKind::Fit && e.fit.size() >= 2) {
      // Any other edge was copied as a spline through points along it: the
      // same points along the edge as it is now (when it still gives as many).
      const int n = 32;
      std::vector<At> pts;
      for (int k = 0; k <= n; ++k) {
        const At q = at(c.Value(t0 + (t1 - t0) * k / n), space);
        if (!space && !pts.empty() && std::hypot(q.x - pts.back().x, q.y - pts.back().y) < 1e-7) return;
        pts.push_back(q);
      }
      if (pts.size() < 2) return;
      const bool closed = std::hypot(pts.front().x - pts.back().x, pts.front().y - pts.back().y,
                                     pts.front().z - pts.back().z) < 1e-7 && pts.size() > 3;
      const bool wasClosed = e.fit.size() > 2 && e.fit.front() == e.fit.back();
      if (closed != wasClosed) return;
      if (closed) pts.pop_back();
      const size_t own = e.fit.size() - (closed ? 1 : 0);
      if (pts.size() != own) return;
      if (!closed && gap(e.fit.front(), pts.front()) > gap(e.fit.front(), pts.back())) std::reverse(pts.begin(), pts.end());
      for (size_t k = 0; k < own; ++k) place(e.fit[k], pts[k]);
    }
  };
  // Intersect curves ("Body1|section"): how well a section edge fits a curve
  // of the sketch (the gap between them; negative: not the same kind).
  auto fit = [&](int i, const TopoDS_Edge& edge) -> double {
    const sketch::Entity& e = s.entities[i];
    BRepAdaptor_Curve c(edge);
    const At p0 = at(c.Value(c.FirstParameter()), false), p1 = at(c.Value(c.LastParameter()), false);
    const bool closed = std::hypot(p0.x - p1.x, p0.y - p1.y) < 1e-7;
    auto ends = [&](int a, int b) { return std::min(gap(a, p0) + gap(b, p1), gap(a, p1) + gap(b, p0)); };
    switch (e.type) {
      case sketch::EntityType::Line:
        return c.GetType() == GeomAbs_Line ? ends(e.a, e.b) : -1;
      case sketch::EntityType::Circle:
        return c.GetType() == GeomAbs_Circle && closed ? gap(e.center, at(c.Circle().Location(), false)) : -1;
      case sketch::EntityType::Arc:
        return c.GetType() == GeomAbs_Circle && !closed ? ends(e.a, e.b) : -1;
      case sketch::EntityType::Ellipse: {
        if (c.GetType() != GeomAbs_Ellipse) return -1;
        const auto el = sketch::projectedEllipse(edge, frame);
        if (!el || el->full != e.fit.empty()) return -1;
        return el->full ? gap(e.center, At{el->cx, el->cy, 0}) : ends(e.fit[0], e.fit[1]);
      }
      case sketch::EntityType::Spline: {
        if (c.GetType() == GeomAbs_Line || c.GetType() == GeomAbs_Circle || c.GetType() == GeomAbs_Ellipse) return -1;
        if (e.fit.size() < 2) return -1;
        const bool wasClosed = e.fit.size() > 2 && e.fit.front() == e.fit.back();
        if (closed != wasClosed) return -1;
        return closed ? gap(e.fit.front(), p0) : ends(e.fit.front(), e.fit.back());
      }
    }
    return -1;
  };
  std::map<std::string, std::vector<TopoDS_Edge>> sections;   // by body
  std::map<std::string, std::vector<bool>> taken;
  for (int i = 0; i < static_cast<int>(s.entities.size()); ++i) {
    const sketch::Entity& e = s.entities[i];
    if (!e.projected || e.source.empty()) continue;
    const auto bar = e.source.find('|');
    if (bar == std::string::npos) continue;
    const std::string bodyName = e.source.substr(0, bar);
    const auto body = doc.body(bodyName);
    if (!body) continue;
    if (e.source.substr(bar + 1) == "section") {
      // Where the body crosses the sketch plane now: each curve onto the
      // nearest piece of its kind that no other curve has taken.
      if (!sections.count(bodyName)) {
        auto& edges = sections[bodyName];
        try {
          BRepAlgoAPI_Section section(body->shape, gp_Pln(frame), false);
          section.Approximation(true);
          section.Build();
          if (section.IsDone())
            for (TopExp_Explorer x(section.Shape(), TopAbs_EDGE); x.More(); x.Next()) edges.push_back(TopoDS::Edge(x.Current()));
        } catch (const Standard_Failure&) {
        }
        taken[bodyName].assign(edges.size(), false);
      }
      const auto& edges = sections[bodyName];
      int best = -1;
      double bestGap = 0;
      for (int k = 0; k < static_cast<int>(edges.size()); ++k) {
        if (taken[bodyName][k]) continue;
        const double g = fit(i, edges[k]);
        if (g >= 0 && (best < 0 || g < bestGap)) {
          best = k;
          bestGap = g;
        }
      }
      if (best >= 0) {
        taken[bodyName][best] = true;
        follow(i, edges[best]);
      }
      continue;
    }
    TopoDS_Edge edge;
    try {
      const auto found = kernel::resolveEdges(body->shape, e.source.substr(bar + 1));
      if (found.empty()) continue;
      edge = TopoDS::Edge(found.front());
    } catch (const std::exception&) {
      continue;
    }
    follow(i, edge);
  }
}

class CreateSketch final : public Command {
public:
  CreateSketch() {
    def_.id = kCmdSketch;
    def_.name = "Create Sketch";
    def_.tooltip = "Creates a 2D sketch on a plane or a flat face. Draw lines, rectangles, circles and arcs, "
                   "then add constraints and dimensions.";
    def_.workspace = "Design";
    def_.tab = "Solid";
    def_.panel = "Create";
    def_.icon = "sketch";
    def_.feature = true;
    def_.nameInput = "name";
    def_.inputs = {
        {.id = "name", .label = "Name", .tooltip = "Empty: Sketch<n>.", .type = InputType::String,
         .defaultValue = std::string{}, .optional = true},
        {.id = "plane", .label = "Plane", .tooltip = "XY, XZ, YZ, a construction plane (Plane1) or custom:...",
         .type = InputType::Plane, .defaultValue = std::string("XY")},
        {.id = "offset", .label = "Offset", .tooltip = "Moves the plane along its normal.", .type = InputType::Real,
         .defaultValue = 0.0, .unit = Unit::Millimeter},
        {.id = "data", .label = "Geometry", .tooltip = "Sketch geometry and constraints (JSON).",
         .type = InputType::String, .defaultValue = std::string{}, .optional = true},
        // The body face the sketch lies on ("Body1|<face reference>"), found
        // when it is made; the sketch follows that face when the body changes.
        {.id = "face", .label = "Face", .tooltip = {}, .type = InputType::String, .defaultValue = std::string{},
         .optional = true, .visibleWhen = "face=-"},
    };
  }

  // Outward normal frame of a flat face, or nothing.
  static std::optional<gp_Pln> facePlane(const TopoDS_Shape& f) {
    BRepAdaptor_Surface surf(TopoDS::Face(f), true);
    if (surf.GetType() != GeomAbs_Plane) return std::nullopt;
    gp_Pln pl = surf.Plane();
    if (f.Orientation() == TopAbs_REVERSED) pl = gp_Pln(pl.Location(), pl.Axis().Direction().Reversed());
    return pl;
  }

  // The plane `frame` moved onto `pl`: its origin and X direction projected.
  static gp_Ax3 onto(const gp_Ax3& frame, const gp_Pln& pl) {
    const gp_Dir n = pl.Axis().Direction();
    const gp_Vec d(pl.Location(), frame.Location());
    const gp_Pnt o = frame.Location().Translated(-gp_Vec(n) * d.Dot(gp_Vec(n)));
    gp_Vec x(frame.XDirection());
    x -= gp_Vec(n) * x.Dot(gp_Vec(n));
    if (x.Magnitude() < 1e-9) return gp_Ax3(o, n);
    return gp_Ax3(o, n, gp_Dir(x));
  }
  const CommandDef& def() const override { return def_; }

  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    try {
      (void)docOf(ctx).planeFrame(getString(in, "plane"), getReal(in, "offset"));
      (void)sketch::Sketch::fromJson(getString(in, "data"));
    } catch (const sketch::SketchError& e) {
      return e.what();
    } catch (const DocumentError& e) {
      return e.what();
    }
    const std::string name = getString(in, "name");
    if (!name.empty() && !isIdentifier(name)) return "Name: letters, digits and underscores only";
    return {};
  }

  void prepare(Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    if (getString(in, "name").empty()) in["name"] = doc.nextSketchName();
    // On a body's flat face (a custom plane lying on one, facing the same
    // way): remember the face, the largest such.
    const std::string plane = getString(in, "plane");
    if (stringOr(in, "face", "").empty() && plane.rfind("custom:", 0) == 0) {
      gp_Ax3 frame;
      try {
        frame = doc.planeFrame(plane);
      } catch (const DocumentError&) {
        return;
      }
      double best = 0;
      for (const auto& b : doc.bodies())
        for (TopExp_Explorer x(b.shape, TopAbs_FACE); x.More(); x.Next()) {
          const auto pl = facePlane(x.Current());
          if (!pl || !pl->Axis().Direction().IsEqual(frame.Direction(), 1e-7) || pl->Distance(frame.Location()) > 1e-6)
            continue;
          const double a = kernel::massProperties(x.Current()).area;
          if (a > best) {
            best = a;
            in["face"] = b.name + "|" + kernel::faceReference(b.shape, x.Current());
          }
        }
    }
  }

  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    SketchRecord rec;
    rec.name = getString(in, "name");
    if (rec.name.empty()) rec.name = doc.nextSketchName();
    rec.plane = getString(in, "plane");
    rec.offset = getReal(in, "offset");
    // Follow the face it was drawn on (left where it was if that face is gone).
    if (const std::string face = stringOr(in, "face", ""); !face.empty()) {
      const auto bar = face.find('|');
      if (const auto b = bar == std::string::npos ? std::nullopt : doc.body(face.substr(0, bar))) {
        try {
          const auto faces = kernel::resolveFaces(b->shape, face.substr(bar + 1));
          if (!faces.empty())
            if (const auto pl = facePlane(faces.front()))
              rec.plane = sketch::customPlaneSpec(onto(doc.planeFrame(rec.plane), *pl));
        } catch (const std::exception&) {
        }
      }
    }
    try {
      (void)doc.planeFrame(rec.plane, rec.offset);
      sketch::Sketch s = sketch::Sketch::fromJson(getString(in, "data"));
      followProjections(doc, s, doc.planeFrame(rec.plane, rec.offset));
      evaluateDimensions(doc, s);
      const auto res = sketch::solve(s);
      if (!res.ok) throw CommandError(rec.name + ": " + res.message);
      rec.data = s.toJson();
    } catch (const sketch::SketchError& e) {
      throw CommandError(rec.name + ": " + e.what());
    } catch (const DocumentError& e) {
      throw CommandError(rec.name + ": " + e.what());
    }
    doc.setSketch(rec);
  }

private:
  CommandDef def_;
};

// Profiles of a stored sketch, with its plane.
struct SketchProfiles {
  gp_Ax3 frame;
  std::vector<sketch::Profile> profiles;
};

SketchProfiles profilesOf(const Document& doc, const SketchRecord& rec) {
  SketchProfiles out;
  try {
    out.frame = doc.planeFrame(rec.plane, rec.offset);
  } catch (const DocumentError& e) {
    throw sketch::SketchError(e.what());
  }
  out.profiles = sketch::profiles(sketch::Sketch::fromJson(rec.data), out.frame);
  return out;
}

std::optional<SketchRecord> sketchFor(const Document& doc, const std::string& name) {
  if (!name.empty()) return doc.sketch(name);
  const auto all = doc.sketches();
  if (all.empty()) return std::nullopt;
  return all.back();
}

// "x,y;x,y" -> points
std::vector<std::pair<double, double>> parsePoints(const std::string& text) {
  std::vector<std::pair<double, double>> out;
  size_t start = 0;
  while (start < text.size()) {
    size_t end = text.find(';', start);
    if (end == std::string::npos) end = text.size();
    const std::string item = text.substr(start, end - start);
    const size_t comma = item.find(',');
    if (comma == std::string::npos) throw CommandError("Profiles: expected x,y pairs separated by ';'");
    try {
      out.emplace_back(std::stod(item.substr(0, comma)), std::stod(item.substr(comma + 1)));
    } catch (const std::exception&) {
      throw CommandError("Profiles: '" + item + "' is not an x,y pair");
    }
    start = end + 1;
  }
  return out;
}

// A profile's middle in its sketch's coordinates.
std::pair<double, double> profileCentre(const sketch::Profile& p, const gp_Ax3& frame) {
  GProp_GProps g;
  BRepGProp::SurfaceProperties(p.face, g);
  double x = 0, y = 0;
  sketch::toSketch(frame, g.CentreOfMass(), x, y);
  return {x, y};
}

// A picked profile: a point inside it, and (when recorded) its area and
// middle, so it can be found again if an edit moves it off that point.
struct ProfilePick {
  double x = 0, y = 0;
  bool signature = false;
  double area = 0, cx = 0, cy = 0;
};
std::vector<ProfilePick> parsePicks(const std::string& text) {
  std::vector<ProfilePick> out;
  const auto points = parsePoints(text);   // checks the x,y at the front of each
  size_t start = 0;
  for (const auto& [x, y] : points) {
    size_t end = text.find(';', start);
    if (end == std::string::npos) end = text.size();
    std::vector<double> v;
    std::stringstream ss(text.substr(start, end - start));
    for (std::string tok; std::getline(ss, tok, ',');) {
      try {
        v.push_back(std::stod(tok));
      } catch (const std::exception&) {
        break;
      }
    }
    ProfilePick p{x, y};
    if (v.size() >= 5) p = {x, y, true, v[2], v[3], v[4]};
    out.push_back(p);
    start = end + 1;
  }
  return out;
}

// Each pick with its profile's area and middle added ("x,y,area,cx,cy").
std::string completeProfilePicks(const SketchProfiles& sp, const std::string& picked) {
  if (picked.empty()) return picked;
  std::string out;
  for (const auto& p : parsePicks(picked)) {
    std::ostringstream item;
    item.precision(12);
    item << p.x << ',' << p.y;
    const int i = sketch::profileAt(sp.profiles, sp.frame, p.x, p.y);
    if (i >= 0) {
      const auto [cx, cy] = profileCentre(sp.profiles[i], sp.frame);
      item << ',' << sp.profiles[i].area << ',' << cx << ',' << cy;
    } else if (p.signature) {
      item << ',' << p.area << ',' << p.cx << ',' << p.cy;
    }
    out += (out.empty() ? "" : ";") + item.str();
  }
  return out;
}

// The faces of the picked profiles; all of them when none are picked.
std::vector<TopoDS_Shape> pickedFaces(const SketchProfiles& sp, const std::string& picked, const std::string& sketchName) {
  std::vector<TopoDS_Shape> faces;
  if (picked.empty()) {
    for (const auto& p : sp.profiles) faces.push_back(p.face);
    return faces;
  }
  std::vector<int> used;
  for (const auto& pick : parsePicks(picked)) {
    int i = sketch::profileAt(sp.profiles, sp.frame, pick.x, pick.y);
    if (i < 0 && pick.signature && pick.area > 0) {
      // The point is no longer inside a region: the region most like the one
      // picked (its middle nearest, its size within a quarter to four times).
      double best = 1e300;
      const double scale = std::sqrt(pick.area);
      for (int k = 0; k < static_cast<int>(sp.profiles.size()); ++k) {
        if (std::find(used.begin(), used.end(), k) != used.end()) continue;
        const double ratio = sp.profiles[k].area / pick.area;
        if (ratio < 0.25 || ratio > 4) continue;
        const auto [cx, cy] = profileCentre(sp.profiles[k], sp.frame);
        const double d = std::hypot(cx - pick.cx, cy - pick.cy) / scale + std::abs(std::log(ratio));
        if (d < best && d < 2.5) {
          best = d;
          i = k;
        }
      }
    }
    if (i < 0) throw CommandError("Profiles: a picked profile no longer exists in " + sketchName);
    if (std::find(used.begin(), used.end(), i) == used.end()) {
      used.push_back(i);
      faces.push_back(sp.profiles[i].face);
    }
  }
  return faces;
}

// The open curves of a sketch (not construction, not closed loops), chained
// into wires.
std::vector<TopoDS_Wire> openChains(const sketch::Sketch& sk, const gp_Ax3& frame) {
  Handle(TopTools_HSequenceOfShape) edges = new TopTools_HSequenceOfShape;
  for (int i = 0; i < static_cast<int>(sk.entities.size()); ++i) {
    const auto& e = sk.entities[i];
    if (e.construction || e.included || e.type == sketch::EntityType::Circle) continue;
    if (e.type == sketch::EntityType::Spline && e.fit.size() > 2 && e.fit.front() == e.fit.back()) continue;
    const TopoDS_Shape c = sketch::curve(sk, frame, i);
    if (!c.IsNull()) edges->Append(c);
  }
  std::vector<TopoDS_Wire> out;
  if (edges->IsEmpty()) return out;
  Handle(TopTools_HSequenceOfShape) wires;
  ShapeAnalysis_FreeBounds::ConnectEdgesToWires(edges, 1e-6, false, wires);
  for (int i = 1; i <= wires->Length(); ++i) {
    const TopoDS_Wire w = TopoDS::Wire(wires->Value(i));
    if (!BRep_Tool::IsClosed(w)) out.push_back(w);
  }
  return out;
}

class Extrude final : public Command {
public:
  Extrude() {
    def_.id = kCmdExtrude;
    def_.name = "Extrude";
    def_.tooltip = "Adds depth to sketch profiles or flat faces of a body. Pick them in the canvas, then drag the "
                   "arrow or type the distance.";
    def_.workspace = "Design";
    def_.tab = "Solid";
    def_.panel = "Create";
    def_.icon = "extrude";
    def_.shortcut = "E";
    def_.feature = true;
    def_.inputs = {
        {.id = "sketch", .label = "Sketch", .tooltip = "Empty: the most recent sketch.", .type = InputType::Sketch,
         .defaultValue = std::string{}, .optional = true},
        {.id = "profiles", .label = "Profiles", .tooltip = "Click regions of the sketch. None picked: all of them.",
         .type = InputType::Profiles, .defaultValue = std::string{}, .optional = true},
        {.id = "faces", .label = "Faces", .tooltip = "Flat faces of the target body to extrude instead of sketch profiles.",
         .type = InputType::Faces, .defaultValue = std::string{}, .optional = true},
        choice("start", "Start", {"Profile Plane", "Offset"}, "Where the extrude starts."),
        {.id = "startOffset", .label = "Offset", .tooltip = "Distance from the profile plane to the start.",
         .type = InputType::Real, .defaultValue = 0.0, .unit = Unit::Millimeter, .visibleWhen = "start=Offset"},
        choice("direction", "Direction", {"One Side", "Two Sides", "Symmetric"},
               "Symmetric: the distance both ways. Two Sides: a distance each way."),
        choice("extent", "Extent Type", {"Distance", "All", "To Object"},
               "All: through everything. To Object: up to a plane or a face (a curved face's surface is extended "
               "past its edges)."),
        {.id = "toObject", .label = "Object", .tooltip = "The plane or face to extrude up to: click it.",
         .type = InputType::Plane, .defaultValue = std::string{}, .optional = true, .visibleWhen = "extent=To Object"},
        {.id = "extendFaces", .label = "Extend Faces", .tooltip = "On: a face's surface is carried on past its edges. "
         "Off: only the face itself stops the profile.", .type = InputType::Bool, .defaultValue = true,
         .visibleWhen = "extent=To Object"},
        {.id = "distance", .label = "Distance", .tooltip = "Negative extrudes the other way.",
         .type = InputType::Real, .defaultValue = 1.0, .unit = Unit::Millimeter, .visibleWhen = "extent=Distance"},
        {.id = "distance2", .label = "Distance (side 2)", .tooltip = "Two Sides only.", .type = InputType::Real,
         .defaultValue = 1.0, .unit = Unit::Millimeter, .visibleWhen = "direction=Two Sides"},
        {.id = "taper", .label = "Taper Angle", .tooltip = "One side only. Positive widens.", .type = InputType::Real,
         .defaultValue = 0.0, .unit = Unit::Degree, .min = -1.5, .max = 1.5, .visibleWhen = "direction=One Side"},
        // Thin Extrude, as in the familiar tool: a wall along the profile's outline.
        {.id = "thin", .label = "Thin Extrude", .tooltip = "A wall of the given thickness along the profile's outline.",
         .type = InputType::Bool, .defaultValue = false},
        choice("wallLocation", "Wall Location", {"Side 1", "Center", "Side 2"},
               "Side 1: inside the profile. Side 2: outside it. Center: half each way."),
        {.id = "wallThickness", .label = "Wall Thickness", .tooltip = {}, .type = InputType::Real, .defaultValue = 0.1,
         .unit = Unit::Millimeter, .min = 0.0, .minExclusive = true, .visibleWhen = "thin=true"},
    };
    def_.inputs[def_.inputs.size() - 2].visibleWhen = "thin=true";
    addOperationInputs(def_);
    // Participant Bodies, as in the familiar panel: the bodies a Join, Cut or
    // Intersect acts on (ticked in a list). Empty: the target body.
    def_.inputs.push_back({.id = "participants", .label = "Participant Bodies",
                           .tooltip = "The bodies this joins, cuts or intersects.", .type = InputType::Bodies,
                           .defaultValue = std::string{}, .optional = true,
                           .visibleWhen = "operation=Join|Cut|Intersect"});
  }
  const CommandDef& def() const override { return def_; }

  static std::string facesOf(const Inputs& in) {
    auto it = in.find("faces");
    if (it == in.end()) return {};
    auto s = std::get_if<std::string>(&it->second);
    return s ? *s : std::string();
  }

  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    const std::string name = getString(in, "sketch");
    if (!facesOf(in).empty()) {
      if (getString(in, "target").empty() ? doc.bodies().empty() : !doc.body(getString(in, "target")))
        return "Faces: the body they belong to does not exist";
    } else if (!sketchFor(doc, name))
      return name.empty() ? "Sketch: there is no sketch to extrude; create one first"
                          : "Sketch: '" + name + "' does not exist";
    if (getString(in, "extent") == "Distance" && std::abs(getReal(in, "distance")) < 1e-9)
      return "Distance: must not be zero";
    if (getString(in, "extent") == "To Object") {
      const auto it = in.find("toObject");
      if (it == in.end() || getString(in, "toObject").empty()) return "Object: click the face or plane to extrude up to";
      if (getString(in, "direction") != "One Side") return "Direction: To Object extrudes one side";
    }
    if (std::abs(getReal(in, "taper")) > 1e-9 && getString(in, "direction") != "One Side")
      return "Taper Angle: only with Direction One Side";
    return validateOperation(in, doc);
  }

  void prepare(Inputs& in, CommandContext& ctx) const override {
    // Inputs added after a feature was created get their defaults.
    for (const auto& d : def_.inputs)
      if (!in.count(d.id)) in[d.id] = d.defaultValue;
    const Document& doc = docOf(ctx);
    if (!facesOf(in).empty()) {
      // Faces belong to the target body; record it and complete the references.
      if (getString(in, "target").empty() && !doc.bodies().empty()) in["target"] = doc.bodies().back().name;
      if (const auto b = doc.body(getString(in, "target"))) {
        try {
          in["faces"] = kernel::completeFaceReferences(b->shape, facesOf(in));
        } catch (const kernel::KernelError& e) {
          throw CommandError(std::string("Faces: ") + e.what());
        }
      }
      completeToObject(in, doc);
      return;
    }
    completeToObject(in, doc);
    // Record which sketch was meant, so later sketches do not change it.
    if (getString(in, "sketch").empty())
      if (auto rec = sketchFor(doc, "")) in["sketch"] = rec->name;
    completeProfiles(in, doc);
  }

  // Picked profiles also remember their size and middle (see pickedFaces).
  static void completeProfiles(Inputs& in, const Document& doc) {
    if (!in.count("profiles") || getString(in, "profiles").empty()) return;
    const auto rec = sketchFor(doc, getString(in, "sketch"));
    if (!rec) return;
    try {
      in["profiles"] = completeProfilePicks(profilesOf(doc, *rec), getString(in, "profiles"));
    } catch (const std::exception&) {
    }
  }

  // A picked face to extrude up to, as a full reference (found again after
  // its body changes).
  static void completeToObject(Inputs& in, const Document& doc) {
    if (!in.count("toObject")) return;
    const std::string spec = getString(in, "toObject");
    if (spec.rfind("face:", 0) != 0) return;
    const auto bar = spec.find('|');
    if (bar == std::string::npos) return;
    if (const auto b = doc.body(spec.substr(5, bar - 5))) {
      try {
        in["toObject"] = spec.substr(0, bar + 1) + kernel::completeFaceReferences(b->shape, spec.substr(bar + 1));
      } catch (const kernel::KernelError& e) {
        throw CommandError(std::string("Object: ") + e.what());
      }
    }
  }

  // Flat faces of the target body and their common outward normal.
  static std::pair<std::vector<TopoDS_Shape>, gp_Dir> bodyFaces(const Document& doc, const Inputs& in) {
    std::string target = getString(in, "target");
    if (target.empty() && !doc.bodies().empty()) target = doc.bodies().back().name;
    const auto body = doc.body(target);
    if (!body) throw CommandError("Faces: body '" + target + "' does not exist");
    std::vector<TopoDS_Shape> faces;
    try {
      faces = kernel::resolveFaces(body->shape, facesOf(in));
    } catch (const kernel::KernelError& e) {
      throw CommandError(std::string("Faces: ") + e.what());
    }
    std::optional<gp_Dir> normal;
    for (const auto& f : faces) {
      BRepAdaptor_Surface s(TopoDS::Face(f), true);
      if (s.GetType() != GeomAbs_Plane) throw CommandError("Faces: only flat faces can be extruded");
      gp_Dir n = s.Plane().Axis().Direction();
      if (f.Orientation() == TopAbs_REVERSED) n.Reverse();
      if (!normal) normal = n;
      else if (!normal->IsParallel(n, 1e-6)) throw CommandError("Faces: the picked faces must face the same way");
    }
    if (!normal) throw CommandError("Faces: none picked");
    return {faces, *normal};
  }

  // Picked body faces facing different ways: each way extruded in turn (its
  // faces' references, in the order picked), else one group.
  static std::vector<std::string> faceGroups(const Document& doc, const Inputs& in) {
    std::string target = getString(in, "target");
    if (target.empty() && !doc.bodies().empty()) target = doc.bodies().back().name;
    const auto body = doc.body(target);
    if (!body) return {facesOf(in)};
    std::vector<std::string> refs;
    std::stringstream ss(facesOf(in));
    for (std::string r; std::getline(ss, r, ';');)
      if (!r.empty()) refs.push_back(r);
    std::vector<std::pair<gp_Dir, std::string>> groups;
    for (const auto& r : refs) {
      std::vector<TopoDS_Shape> f;
      try {
        f = kernel::resolveFaces(body->shape, r);
      } catch (const kernel::KernelError&) {
        return {facesOf(in)};
      }
      if (f.size() != 1) return {facesOf(in)};
      BRepAdaptor_Surface s(TopoDS::Face(f.front()), true);
      if (s.GetType() != GeomAbs_Plane) return {facesOf(in)};
      gp_Dir n = s.Plane().Axis().Direction();
      if (f.front().Orientation() == TopAbs_REVERSED) n.Reverse();
      auto g = std::find_if(groups.begin(), groups.end(), [&](const auto& x) { return x.first.IsEqual(n, 1e-6); });
      if (g == groups.end()) groups.push_back({n, r});
      else g->second += ";" + r;
    }
    std::vector<std::string> out;
    for (const auto& g : groups) out.push_back(g.second);
    return out.empty() ? std::vector<std::string>{facesOf(in)} : out;
  }

  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    if (!facesOf(in).empty()) {
      const auto groups = faceGroups(doc, in);
      if (groups.size() > 1) {
        for (const auto& g : groups) {
          Inputs one = in;
          one["faces"] = g;
          apply(one, ctx);
        }
        return;
      }
    }
    std::vector<TopoDS_Shape> faces;
    gp_Dir n;
    bool openWalls = false;   // walls along open curves (Thin Extrude)
    if (!facesOf(in).empty()) {
      std::tie(faces, n) = bodyFaces(doc, in);
    } else {
      const auto rec = sketchFor(doc, getString(in, "sketch"));
      if (!rec) throw CommandError("Sketch: '" + getString(in, "sketch") + "' does not exist");
      SketchProfiles sp;
      try {
        sp = profilesOf(doc, *rec);
      } catch (const sketch::SketchError& e) {
        throw CommandError(e.what());
      }
      // Thin Extrude with no profile picked: a sketch's open curves become walls.
      const bool thin = in.count("thin") && getBool(in, "thin");
      if (thin && getString(in, "profiles").empty()) {
        const auto chains = openChains(sketch::Sketch::fromJson(rec->data), sp.frame);
        if (!chains.empty()) {
          const std::string loc = getString(in, "wallLocation");
          const auto side = loc == "Side 2" ? kernel::WallSide::Side2 : loc == "Center" ? kernel::WallSide::Center
                                                                                       : kernel::WallSide::Side1;
          const gp_Dir nd = sp.frame.Direction();
          try {
            for (const auto& c : chains)
              faces.push_back(kernel::openWallBand(c, {nd.X(), nd.Y(), nd.Z()}, side, getReal(in, "wallThickness")));
          } catch (const kernel::KernelError& e) {
            throw CommandError(e.what());
          }
          n = nd;
          openWalls = true;
        }
      }
      if (!openWalls) {
        if (sp.profiles.empty()) throw CommandError(rec->name + " has no closed profile to extrude");
        faces = pickedFaces(sp, getString(in, "profiles"), rec->name);
        n = sp.frame.Direction();
      }
    }
    if (!openWalls && in.count("thin") && getBool(in, "thin")) {
      const std::string loc = getString(in, "wallLocation");
      const auto side = loc == "Side 2" ? kernel::WallSide::Side2 : loc == "Center" ? kernel::WallSide::Center
                                                                                   : kernel::WallSide::Side1;
      std::vector<TopoDS_Shape> walls;
      try {
        for (const auto& f : faces)
          for (const auto& w : kernel::wallBand(f, side, getReal(in, "wallThickness"))) walls.push_back(w);
      } catch (const kernel::KernelError& e) {
        throw CommandError(e.what());
      }
      faces = std::move(walls);
    }
    auto real = [&](const char* id, double fallback) {
      auto it = in.find(id);
      return it == in.end() ? fallback : getReal(in, id);
    };
    auto str = [&](const char* id, const char* fallback) {
      auto it = in.find(id);
      return it == in.end() ? std::string(fallback) : getString(in, id);
    };
    if (str("extent", "Distance") == "To Object" && getString(in, "toObject").rfind("face:", 0) == 0) {
      // Up to a (curved) face: its surface extended past its edges.
      const std::string spec = getString(in, "toObject").substr(5);
      const auto bar = spec.find('|');
      const std::string name = spec.substr(0, bar);
      const auto body = doc.body(name);
      if (!body || bar == std::string::npos) throw CommandError("Object: body '" + name + "' does not exist");
      TopoDS_Shape tool;
      try {
        const auto picked = kernel::resolveFaces(body->shape, spec.substr(bar + 1));
        if (picked.empty()) throw CommandError("Object: the face no longer exists");
        tool = kernel::extrudeToFace(faces, {n.X(), n.Y(), n.Z()}, picked.front(),
                                     !in.count("extendFaces") || getBool(in, "extendFaces"));
      } catch (const kernel::KernelError& e) {
        throw CommandError(e.what());
      }
      applyOperation(doc, in, tool, "Extrude");
      return;
    }
    if (str("extent", "Distance") == "To Object" && getString(in, "toObject").rfind("body:", 0) == 0) {
      // Up to a body: wherever the profile first meets it (curved faces too).
      const std::string name = getString(in, "toObject").substr(5);
      const auto target = doc.body(name);
      if (!target) throw CommandError("Object: body '" + name + "' does not exist");
      TopoDS_Shape tool;
      try {
        tool = kernel::extrudeToBody(faces, {n.X(), n.Y(), n.Z()}, target->shape);
      } catch (const kernel::KernelError& e) {
        throw CommandError(e.what());
      }
      applyOperation(doc, in, tool, "Extrude");
      return;
    }
    if (str("extent", "Distance") == "To Object") {
      gp_Ax3 target;
      try {
        target = doc.planeFrame(getString(in, "toObject"));
      } catch (const DocumentError& e) {
        throw CommandError(std::string("Object: ") + e.what());
      }
      TopoDS_Shape tool;
      try {
        tool = kernel::extrudeToPlane(faces, {n.X(), n.Y(), n.Z()},
                                      {target.Location().X(), target.Location().Y(), target.Location().Z()},
                                      {target.Direction().X(), target.Direction().Y(), target.Direction().Z()});
      } catch (const kernel::KernelError& e) {
        throw CommandError(e.what());
      }
      applyOperation(doc, in, tool, "Extrude");
      return;
    }
    double d1 = real("distance", 1.0);
    if (str("extent", "Distance") == "All") {
      // Far enough to pass through every body (and the sketch) in both senses.
      double size = 10;
      for (const auto& b : doc.bodies()) {
        const auto bb = kernel::boundingBox(b.shape);
        size = std::max(size, std::hypot(bb.max.x - bb.min.x, bb.max.y - bb.min.y, bb.max.z - bb.min.z) +
                                  std::hypot(bb.max.x, bb.max.y, bb.max.z) + std::hypot(bb.min.x, bb.min.y, bb.min.z));
      }
      d1 = d1 < 0 ? -size : size;
    }
    const std::string dir = str("direction", "One Side");
    const double back = dir == "Symmetric" ? d1 : dir == "Two Sides" ? real("distance2", 1.0) : 0.0;
    const double start = str("start", "Profile Plane") == "Offset" ? real("startOffset", 0.0) : 0.0;
    TopoDS_Shape tool;
    try {
      tool = kernel::extrudeEx(faces, {n.X(), n.Y(), n.Z()}, d1, back, real("taper", 0.0), start);
    } catch (const kernel::KernelError& e) {
      throw CommandError("Extrude: " + std::string(e.what()));
    }
    applyOperation(doc, in, tool, "Extrude");
  }

private:
  CommandDef def_;
};

std::unique_ptr<Command> makeBox() {
  return std::make_unique<Primitive>(
      kCmdBox, "Box", "Creates a solid box. X/Y/Z is its minimum corner.", "box",
      std::vector<InputDef>{size("length", "Length", 1.0, "Size along X."), size("width", "Width", 1.0, "Size along Y."),
                            size("height", "Height", 1.0, "Size along Z.")},
      false, [](const Inputs& in) {
        return kernel::makeBox(getReal(in, "length"), getReal(in, "width"), getReal(in, "height"), position(in));
      });
}

std::unique_ptr<Command> makeCylinder() {
  return std::make_unique<Primitive>(
      kCmdCylinder, "Cylinder", "Creates a solid cylinder. X/Y/Z is the centre of its base.", "cylinder",
      std::vector<InputDef>{size("diameter", "Diameter", 1.0), size("height", "Height", 1.0)}, true,
      [](const Inputs& in) {
        return kernel::makeCylinder(getReal(in, "diameter") / 2, getReal(in, "height"), position(in), axisOf(in));
      });
}

std::unique_ptr<Command> makeSphere() {
  return std::make_unique<Primitive>(
      kCmdSphere, "Sphere", "Creates a solid sphere. X/Y/Z is its centre.", "sphere",
      std::vector<InputDef>{size("diameter", "Diameter", 1.0)}, false,
      [](const Inputs& in) { return kernel::makeSphere(getReal(in, "diameter") / 2, position(in)); });
}

std::unique_ptr<Command> makeTorus() {
  return std::make_unique<Primitive>(
      kCmdTorus, "Torus", "Creates a solid torus (ring). X/Y/Z is its centre.", "torus",
      std::vector<InputDef>{size("diameter", "Diameter", 2.0, "Diameter of the ring, through the tube centres."),
                            size("section", "Section diameter", 0.5, "Diameter of the tube.")},
      true, [](const Inputs& in) {
        return kernel::makeTorus(getReal(in, "diameter") / 2, getReal(in, "section") / 2, position(in), axisOf(in));
      });
}

std::unique_ptr<Command> makeCone() {
  return std::make_unique<Primitive>(
      kCmdCone, "Cone", "Creates a solid cone or frustum. X/Y/Z is the centre of its base.", "cone",
      std::vector<InputDef>{size("diameter", "Base diameter", 1.0),
                            InputDef{.id = "top", .label = "Top diameter", .tooltip = "0 for a pointed cone.",
                                     .type = InputType::Real, .defaultValue = 0.0, .unit = Unit::Millimeter,
                                     .min = 0.0},
                            size("height", "Height", 1.0)},
      true, [](const Inputs& in) {
        return kernel::makeCone(getReal(in, "diameter") / 2, getReal(in, "top") / 2, getReal(in, "height"),
                                position(in), axisOf(in));
      });
}


// ---------------------------------------------------------------------------
// Revolve: profiles of a sketch turned about an axis.
} // namespace

// A straight body edge as an axis: the edge reference is looked for on every
// body, the nearest wins (its name goes to `body`).
std::string edgeAxisBody(const Document& doc, const std::string& ref) {
  std::string best;
  double bestD = 1e300;
  for (const auto& b : doc.bodies()) {
    try {
      const auto edges = kernel::resolveEdges(b.shape, ref);
      if (edges.empty()) continue;
      std::vector<double> v;
      std::stringstream ss(ref.substr(0, ref.find(';')));
      for (std::string tok; std::getline(ss, tok, ',') && v.size() < 3;) v.push_back(std::stod(tok));
      if (v.size() < 3) return b.name;   // a full signature: the first body that has it
      BRepExtrema_DistShapeShape d(BRepBuilderAPI_MakeVertex(gp_Pnt(v[0], v[1], v[2])).Vertex(), edges.front());
      if (d.IsDone() && d.Value() < bestD) {
        bestD = d.Value();
        best = b.name;
      }
    } catch (...) {
    }
  }
  return best;
}

gp_Ax1 edgeAxis(const Document& doc, const std::string& body, const std::string& ref) {
  const auto b = doc.body(body);
  if (!b) throw CommandError("Axis edge: pick a straight edge of a body");
  try {
    const auto edges = kernel::resolveEdges(b->shape, ref);
    if (edges.empty()) throw CommandError("Axis edge: pick a straight edge of a body");
    BRepAdaptor_Curve c(TopoDS::Edge(edges.front()));
    if (c.GetType() != GeomAbs_Line) throw CommandError("Axis edge: the edge must be straight");
    const gp_Pnt a = c.Value(c.FirstParameter());
    return gp_Ax1(a, c.Line().Direction());
  } catch (const kernel::KernelError& e) {
    throw CommandError(std::string("Axis edge: ") + e.what());
  }
}

gp_Ax1 revolveAxis(const Document& doc, const std::string& sketchName, const std::string& axis,
                   const std::string& constructionAxis, int lineNumber) {
  const auto rec = sketchFor(doc, sketchName);
  if (!rec) throw CommandError("Sketch: '" + sketchName + "' does not exist");
  gp_Ax3 frame;
  sketch::Sketch sk;
  try {
    frame = doc.planeFrame(rec->plane, rec->offset);
    sk = sketch::Sketch::fromJson(rec->data);
  } catch (const std::exception& e) {
    throw CommandError(e.what());
  }
  gp_Pnt o(0, 0, 0);
  gp_Dir d(0, 0, 1);
  if (axis == "Sketch Y axis") {
    o = frame.Location();
    d = frame.YDirection();
  } else if (axis == "Sketch X axis") {
    o = frame.Location();
    d = frame.XDirection();
  } else if (axis == "Construction line") {
    // A centre line first (the Centerline linetype), else the first construction line.
    bool found = false;
    for (const bool centre : {true, false}) {
      for (const auto& e : sk.entities)
        if (e.construction && e.type == sketch::EntityType::Line && (!centre || e.centerline)) {
          const gp_Pnt a = sketch::toWorld(frame, sk.points[e.a].x, sk.points[e.a].y);
          const gp_Pnt b = sketch::toWorld(frame, sk.points[e.b].x, sk.points[e.b].y);
          if (a.Distance(b) < 1e-9) continue;
          o = a;
          d = gp_Dir(gp_Vec(a, b));
          found = true;
          break;
        }
      if (found) break;
    }
    if (!found) throw CommandError("Axis: " + rec->name + " has no construction line (press X while drawing a line)");
  } else if (axis == "Sketch line") {
    // The n-th line of the sketch, in the order they were drawn.
    int n = 0;
    bool found = false;
    for (const auto& e : sk.entities)
      if (e.type == sketch::EntityType::Line && ++n == lineNumber) {
        const gp_Pnt a = sketch::toWorld(frame, sk.points[e.a].x, sk.points[e.a].y);
        const gp_Pnt b = sketch::toWorld(frame, sk.points[e.b].x, sk.points[e.b].y);
        if (a.Distance(b) < 1e-9) throw CommandError("Axis line: that line has no length");
        o = a;
        d = gp_Dir(gp_Vec(a, b));
        found = true;
        break;
      }
    if (!found)
      throw CommandError("Axis line: " + rec->name + " has " + std::to_string(n) + " line(s), not " +
                         std::to_string(lineNumber));
  } else if (axis == "X") {
    d = gp_Dir(1, 0, 0);
  } else if (axis == "Y") {
    d = gp_Dir(0, 1, 0);
  } else if (axis == "Construction axis") {
    try {
      const gp_Ax1 a = doc.axisFrame(constructionAxis);
      o = a.Location();
      d = a.Direction();
    } catch (const DocumentError& e) {
      throw CommandError(std::string("Construction axis: ") + e.what());
    }
  }
  return gp_Ax1(o, d);
}

namespace {

class Revolve final : public Command {
public:
  Revolve() {
    def_.id = kCmdRevolve;
    def_.name = "Revolve";
    def_.tooltip = "Turns sketch profiles about an axis: shafts, knobs, rings, bottles.";
    def_.workspace = "Design";
    def_.tab = "Solid";
    def_.panel = "Create";
    def_.icon = "revolve";
    def_.feature = true;
    def_.inputs = {
        {.id = "sketch", .label = "Sketch", .tooltip = "Empty: the most recent sketch.", .type = InputType::Sketch,
         .defaultValue = std::string{}, .optional = true},
        {.id = "profiles", .label = "Profiles", .tooltip = "Click regions of the sketch. None picked: all of them.",
         .type = InputType::Profiles, .defaultValue = std::string{}, .optional = true},
        choice("axis", "Axis",
               {"Sketch Y axis", "Sketch X axis", "Construction line", "Sketch line", "X", "Y", "Z",
                "Construction axis", "Edge"},
               "Axis to turn about. Construction line: the sketch's first construction line. Sketch line: any "
               "line of the sketch, clicked in the canvas or by its number. Edge: a straight edge of a body, clicked in the canvas."),
        {.id = "axisLine", .label = "Axis line", .tooltip = "Which line of the sketch: 1 the first drawn, 2 the next ...",
         .type = InputType::Integer, .defaultValue = std::int64_t{1}, .unit = Unit::None, .min = 1.0,
         .visibleWhen = "axis=Sketch line"},
        {.id = "constructionAxis", .label = "Construction axis", .tooltip = "A construction axis (Construct panel).",
         .type = InputType::Axis, .defaultValue = std::string("Z"), .visibleWhen = "axis=Construction axis"},
        {.id = "axisEdge", .label = "Axis edge", .tooltip = "Click a straight edge of a body.", .type = InputType::Edges,
         .defaultValue = std::string{}, .optional = true, .visibleWhen = "axis=Edge"},
        {.id = "axisBody", .label = "Axis body", .tooltip = {}, .type = InputType::String,
         .defaultValue = std::string{}, .optional = true, .visibleWhen = "axisBody=-"},
        choice("direction", "Direction", {"One Side", "Symmetric"}, "Symmetric turns half the angle each way."),
        {.id = "angle", .label = "Angle", .tooltip = "360 deg for a full turn.", .type = InputType::Real,
         .defaultValue = 2 * 3.14159265358979323846, .unit = Unit::Degree},
    };
    addOperationInputs(def_);
    addParticipants(def_);
  }
  const CommandDef& def() const override { return def_; }

  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    const std::string name = getString(in, "sketch");
    if (!sketchFor(doc, name))
      return name.empty() ? "Sketch: there is no sketch to revolve; create one first"
                          : "Sketch: '" + name + "' does not exist";
    if (std::abs(getReal(in, "angle")) < 1e-9) return "Angle: must not be zero";
    if (getString(in, "axis") == "Edge" && (!in.count("axisEdge") || getString(in, "axisEdge").empty()))
      return "Axis edge: click a straight edge of a body";
    return validateOperation(in, doc);
  }

  void prepare(Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    if (getString(in, "sketch").empty())
      if (auto rec = sketchFor(doc, "")) in["sketch"] = rec->name;
    if (!getString(in, "profiles").empty())
      if (const auto rec = sketchFor(doc, getString(in, "sketch"))) {
        try {
          in["profiles"] = completeProfilePicks(profilesOf(doc, *rec), getString(in, "profiles"));
        } catch (const std::exception&) {
        }
      }
    if (getString(in, "axis") == "Edge" && in.count("axisEdge") && !getString(in, "axisEdge").empty()) {
      const std::string ref = getString(in, "axisEdge");
      std::string body = in.count("axisBody") ? getString(in, "axisBody") : std::string{};
      if (body.empty() || !doc.body(body)) body = edgeAxisBody(doc, ref);
      if (body.empty()) throw CommandError("Axis edge: no body has that edge");
      in["axisBody"] = body;
      try {
        in["axisEdge"] = kernel::completeEdgeReferences(doc.body(body)->shape, ref);
      } catch (const kernel::KernelError& e) {
        throw CommandError(std::string("Axis edge: ") + e.what());
      }
    }
  }

  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    const auto rec = sketchFor(doc, getString(in, "sketch"));
    if (!rec) throw CommandError("Sketch: '" + getString(in, "sketch") + "' does not exist");
    SketchProfiles sp;
    sketch::Sketch sk;
    try {
      sp = profilesOf(doc, *rec);
      sk = sketch::Sketch::fromJson(rec->data);
    } catch (const sketch::SketchError& e) {
      throw CommandError(e.what());
    }
    if (sp.profiles.empty()) throw CommandError(rec->name + " has no closed profile to revolve");
    const auto faces = pickedFaces(sp, getString(in, "profiles"), rec->name);

    // Axis in world coordinates.
    const gp_Ax1 ax = getString(in, "axis") == "Edge"
                          ? edgeAxis(doc, getString(in, "axisBody"), getString(in, "axisEdge"))
                          : revolveAxis(doc, getString(in, "sketch"), getString(in, "axis"),
                                        in.count("constructionAxis") ? getString(in, "constructionAxis") : std::string(),
                                        in.count("axisLine") ? static_cast<int>(getInt(in, "axisLine")) : 1);
    const gp_Pnt o = ax.Location();
    const gp_Dir d = ax.Direction();
    TopoDS_Shape tool;
    try {
      tool = kernel::revolve(faces, {o.X(), o.Y(), o.Z()}, {d.X(), d.Y(), d.Z()}, getReal(in, "angle"),
                             getString(in, "direction") == "Symmetric");
    } catch (const kernel::KernelError& e) {
      throw CommandError(e.what());
    }
    applyOperation(doc, in, tool, "Revolve");
  }

private:
  CommandDef def_;
};

// ---------------------------------------------------------------------------
// Fillet / Chamfer: change the edges of one body.

class EdgeFeature final : public Command {
public:
  enum class Kind { Fillet, Chamfer };

  explicit EdgeFeature(Kind kind) : kind_(kind) {
    const bool f = kind == Kind::Fillet;
    def_.id = f ? kCmdFillet : kCmdChamfer;
    def_.name = f ? "Fillet" : "Chamfer";
    def_.tooltip = f ? "Rounds the selected edges of a body. Connected smooth edges are included."
                     : "Bevels the selected edges: equal distance, two distances, or a distance and an angle.";
    def_.workspace = "Design";
    def_.tab = "Solid";
    def_.panel = "Modify";
    def_.icon = f ? "fillet" : "chamfer";
    def_.shortcut = f ? "F" : "";
    def_.feature = true;
    def_.inputs = {
        {.id = "body", .label = "Body", .tooltip = "Empty: the most recent body. Picking an edge sets it.",
         .type = InputType::Body, .defaultValue = std::string{}, .optional = true},
        {.id = "edges", .label = "Edges", .tooltip = "Click the edges in the canvas.", .type = InputType::Edges,
         .defaultValue = std::string{}},
        {.id = f ? "radius" : "distance", .label = f ? "Radius" : "Distance", .tooltip = {},
         .type = InputType::Real, .defaultValue = 0.1, .unit = Unit::Millimeter, .min = 0.0, .max = std::nullopt,
         .minExclusive = true},
    };
    if (f) {
      // The familiar fillet's Radius Type: constant, or changing from start to end.
      def_.inputs.insert(def_.inputs.begin() + 2,
                         choice("radiusType", "Radius Type", {"Constant", "Chord Length", "Variable"},
                                "Chord Length: the width across the fillet, face to face. Variable: the radius "
                                "changes from the start of each edge to its end."));
      def_.inputs[3].visibleWhen = "radiusType=Constant|Variable";   // the radius
      def_.inputs.push_back({.id = "chord", .label = "Chord Length", .tooltip = "The width across the fillet, face to face.",
                             .type = InputType::Real, .defaultValue = 0.1, .unit = Unit::Millimeter, .min = 0.0,
                             .max = std::nullopt, .minExclusive = true, .visibleWhen = "radiusType=Chord Length"});
      def_.inputs.push_back({.id = "endRadius", .label = "End Radius", .tooltip = "The radius at each edge's end.",
                             .type = InputType::Real, .defaultValue = 0.2, .unit = Unit::Millimeter, .min = 0.0,
                             .max = std::nullopt, .minExclusive = true, .visibleWhen = "radiusType=Variable"});
      // More selection sets, as the familiar panel's +: edges with a radius of their own.
      InputDef sets = choice("sets", "Selection Sets", {"1", "2", "3"},
                             "More sets of edges, each with its own radius (or chord length).");
      sets.visibleWhen = "radiusType=Constant|Chord Length";
      def_.inputs.push_back(sets);
      for (const char* k : {"2", "3"}) {
        const std::string when = std::string("sets=") + (k[0] == '2' ? "2|3" : "3");
        def_.inputs.push_back({.id = std::string("edges") + k, .label = std::string("Edges ") + k,
                               .tooltip = "Press Select, then click this set's edges.", .type = InputType::Edges,
                               .defaultValue = std::string{}, .optional = true, .visibleWhen = when});
        def_.inputs.push_back({.id = std::string("radius") + k, .label = std::string("Radius ") + k, .tooltip = {},
                               .type = InputType::Real, .defaultValue = 0.2, .unit = Unit::Millimeter, .min = 0.0,
                               .max = std::nullopt, .minExclusive = true, .visibleWhen = when});
      }
    }
    if (!f) {
      // The familiar Chamfer Type; the panel shows its two extra fields.
      def_.inputs.insert(def_.inputs.begin() + 2,
                         choice("chamferType", "Chamfer Type", {"Equal Distance", "Two Distances", "Distance and Angle"},
                                "Equal Distance: the same on both faces. Two Distances: one per face. "
                                "Distance and Angle: a distance and the angle to that face."));
      def_.inputs.push_back({.id = "distance2", .label = "Distance 2", .tooltip = "Along the other face.",
                             .type = InputType::Real, .defaultValue = 0.1, .unit = Unit::Millimeter, .min = 0.0,
                             .max = std::nullopt, .minExclusive = true, .visibleWhen = "chamferType=Two Distances"});
      def_.inputs.push_back({.id = "angle", .label = "Angle", .tooltip = "Between the chamfer and the first face.",
                             .type = InputType::Real, .defaultValue = 3.14159265358979323846 / 4, .unit = Unit::Degree,
                             .visibleWhen = "chamferType=Distance and Angle"});
      def_.inputs.push_back({.id = "flip", .label = "Flip", .tooltip = "Swaps which face takes the first distance.",
                             .type = InputType::Bool, .defaultValue = false,
                             .visibleWhen = "chamferType=Two Distances|Distance and Angle"});
    }
  }
  const CommandDef& def() const override { return def_; }

  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    const std::string body = getString(in, "body");
    if (body.empty() ? doc.bodies().empty() : !doc.body(body))
      return body.empty() ? "Body: there is no body to " + std::string(kind_ == Kind::Fillet ? "fillet" : "chamfer")
                          : "Body: '" + body + "' does not exist";
    return {};
  }

  void prepare(Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    if (getString(in, "body").empty()) {
      const auto bodies = doc.bodies();
      if (!bodies.empty()) in["body"] = bodies.back().name;
    }
    // Record a signature for each picked edge so replays find it again.
    if (const auto body = doc.body(getString(in, "body"))) {
      try {
        for (const char* k : {"edges2", "edges3"})
          if (!stringOr(in, k, "").empty()) in[k] = kernel::completeEdgeReferences(body->shape, getString(in, k));
        in["edges"] = kernel::completeEdgeReferences(body->shape, getString(in, "edges"));
      } catch (const kernel::KernelError& e) {
        throw CommandError(std::string("Edges: ") + e.what());
      }
    }
  }

  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    std::string name = getString(in, "body");
    if (name.empty()) {
      const auto bodies = doc.bodies();
      if (bodies.empty()) throw CommandError("Body: there is no body");
      name = bodies.back().name;
    }
    const auto body = doc.body(name);
    if (!body) throw CommandError("Body: '" + name + "' does not exist");
    try {
      const auto edges = kernel::resolveEdges(body->shape, getString(in, "edges"));
      TopoDS_Shape result;
      if (kind_ == Kind::Fillet) {
        const std::string type = in.count("radiusType") ? getString(in, "radiusType") : "Constant";
        if (type == "Variable")
          result = kernel::fillet(body->shape, edges, getReal(in, "radius"), getReal(in, "endRadius"));
        else if (type == "Chord Length") {
          // Selection sets 2 and 3 carry their own chord lengths.
          std::vector<TopoDS_Shape> all = edges;
          std::vector<double> chords(edges.size(), getReal(in, "chord"));
          const int n = std::stoi(stringOr(in, "sets", "1"));
          for (int k = 2; k <= n; ++k) {
            const std::string e = stringOr(in, "edges" + std::to_string(k), "");
            if (e.empty()) continue;
            for (const auto& x : kernel::resolveEdges(body->shape, e)) {
              all.push_back(x);
              chords.push_back(getReal(in, "radius" + std::to_string(k)));
            }
          }
          result = kernel::filletChords(body->shape, all, chords);
        }
        else {
          // Selection sets 2 and 3 (when shown and picked) round in the same operation.
          std::vector<std::pair<std::vector<TopoDS_Shape>, double>> sets{{edges, getReal(in, "radius")}};
          const int n = std::stoi(stringOr(in, "sets", "1"));
          for (int k = 2; k <= n; ++k) {
            const std::string e = stringOr(in, "edges" + std::to_string(k), "");
            if (!e.empty()) sets.push_back({kernel::resolveEdges(body->shape, e), getReal(in, "radius" + std::to_string(k))});
          }
          result = sets.size() == 1 ? kernel::fillet(body->shape, edges, getReal(in, "radius"))
                                    : kernel::filletSets(body->shape, sets);
        }
      } else {
        // Chamfers made before the Chamfer Type existed are equal distance.
        std::string type = "Equal Distance";
        if (auto it = in.find("chamferType"); it != in.end())
          if (auto s = std::get_if<std::string>(&it->second)) type = *s;
        const bool flip = in.count("flip") && getBool(in, "flip");
        if (type == "Two Distances")
          result = kernel::chamferEx(body->shape, edges, kernel::ChamferType::TwoDistances, getReal(in, "distance"),
                                     getReal(in, "distance2"), flip);
        else if (type == "Distance and Angle")
          result = kernel::chamferEx(body->shape, edges, kernel::ChamferType::DistanceAngle, getReal(in, "distance"),
                                     getReal(in, "angle"), flip);
        else
          result = kernel::chamfer(body->shape, edges, getReal(in, "distance"));
      }
      doc.replaceBody(name, result);
    } catch (const kernel::KernelError& e) {
      throw CommandError(e.what());
    }
  }

private:
  Kind kind_;
  CommandDef def_;
};


// ---------------------------------------------------------------------------
// Body-level modify features.

InputDef bodyInput(const char* id = "body", const char* label = "Body", bool optional = true) {
  return InputDef{.id = id, .label = label,
                  .tooltip = optional ? "Empty: the most recent body. Click a body to choose." : "Click a body.",
                  .type = InputType::Body, .defaultValue = std::string{}, .optional = optional};
}

// Resolves the "body" input (empty: most recent) and records it.
std::string bodyName(const Inputs& in, const Document& doc, const char* id = "body") {
  std::string name = getString(in, id);
  if (name.empty()) {
    const auto bodies = doc.bodies();
    if (bodies.empty()) throw CommandError("there is no body");
    name = bodies.back().name;
  }
  if (!doc.body(name)) throw CommandError("Body: '" + name + "' does not exist");
  return name;
}

std::string checkBody(const Inputs& in, const Document& doc, const char* id = "body") {
  const std::string name = getString(in, id);
  if (name.empty() ? doc.bodies().empty() : !doc.body(name))
    return name.empty() ? "Body: there is no body yet" : "Body: '" + name + "' does not exist";
  return {};
}

void defaultBody(Inputs& in, const Document& doc, const char* id = "body") {
  if (getString(in, id).empty()) {
    const auto bodies = doc.bodies();
    if (!bodies.empty()) in[id] = bodies.back().name;
  }
}

kernel::Vec3 bodyCentre(const TopoDS_Shape& s) {
  const auto b = kernel::boundingBox(s);
  return {(b.min.x + b.max.x) / 2, (b.min.y + b.max.y) / 2, (b.min.z + b.max.z) / 2};
}

std::vector<std::string> splitNames(const std::string& text) {
  std::vector<std::string> out;
  size_t start = 0;
  while (start <= text.size()) {
    size_t end = text.find(';', start);
    if (end == std::string::npos) end = text.size();
    if (end > start) out.push_back(text.substr(start, end - start));
    start = end + 1;
  }
  return out;
}

void commonDef(CommandDef& d, const char* id, const char* name, const char* tip, const char* icon, const char* panel = "Modify") {
  d.id = id;
  d.name = name;
  d.tooltip = tip;
  d.workspace = "Design";
  d.tab = "Solid";
  d.panel = panel;
  d.icon = icon;
  d.feature = true;
}

class Shell final : public Command {
public:
  Shell() {
    commonDef(def_, kCmdShell, "Shell", "Hollows a body to a wall thickness. Click faces to leave open; none: a closed hollow.", "shell");
    def_.inputs = {
        bodyInput(),
        {.id = "faces", .label = "Open faces", .tooltip = "Faces to remove. None: closed hollow.",
         .type = InputType::Faces, .defaultValue = std::string{}, .optional = true},
        {.id = "thickness", .label = "Thickness", .tooltip = {}, .type = InputType::Real, .defaultValue = 0.2,
         .unit = Unit::Millimeter, .min = 0.0, .max = std::nullopt, .minExclusive = true},
        choice("direction", "Direction", {"Inside", "Outside", "Both"},
               "Where the wall goes relative to the surface; Both: half each way."),
    };
  }
  const CommandDef& def() const override { return def_; }
  std::string validate(const Inputs& in, CommandContext& ctx) const override { return checkBody(in, docOf(ctx)); }
  void prepare(Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    defaultBody(in, doc);
    if (const auto b = doc.body(getString(in, "body"))) {
      try {
        in["faces"] = kernel::completeFaceReferences(b->shape, getString(in, "faces"));
      } catch (const kernel::KernelError& e) {
        throw CommandError(std::string("Open faces: ") + e.what());
      }
    }
  }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    const std::string name = bodyName(in, doc);
    const auto body = doc.body(name);
    try {
      const std::string refs = getString(in, "faces");
      const auto faces = refs.empty() ? std::vector<TopoDS_Shape>{} : kernel::resolveFaces(body->shape, refs);
      const double t = getReal(in, "thickness");
      if (getString(in, "direction") == "Both") {
        // Half the wall inside the surface and half outside, joined.
        const TopoDS_Shape inner = kernel::shell(body->shape, faces, t / 2, false);
        const TopoDS_Shape outer = kernel::shell(body->shape, faces, t / 2, true);
        doc.replaceBody(name, kernel::boolean(kernel::BooleanOp::Join, inner, outer));
      } else {
        doc.replaceBody(name, kernel::shell(body->shape, faces, t, getString(in, "direction") == "Outside"));
      }
    } catch (const kernel::KernelError& e) {
      throw CommandError(e.what());
    }
  }

private:
  CommandDef def_;
};

class Combine final : public Command {
public:
  Combine() {
    commonDef(def_, kCmdCombine, "Combine", "Joins, cuts or intersects bodies: a target body and one or more tool bodies.", "combine");
    def_.inputs = {
        bodyInput("target", "Target body", false),
        {.id = "tools", .label = "Tool bodies", .tooltip = "Click the tool bodies.", .type = InputType::Bodies,
         .defaultValue = std::string{}},
        choice("operation", "Operation", {"Join", "Cut", "Intersect"}, "Join merges, Cut subtracts the tools, Intersect keeps the overlap."),
        {.id = "keep", .label = "Keep tools", .tooltip = "Keep the tool bodies instead of consuming them.",
         .type = InputType::Bool, .defaultValue = false},
        {.id = "newComponent", .label = "New Component",
         .tooltip = "The result becomes a body in a component of its own; the target body stays as it is.",
         .type = InputType::Bool, .defaultValue = false},
    };
  }
  const CommandDef& def() const override { return def_; }
  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    const std::string target = getString(in, "target");
    if (!doc.body(target)) return "Target body: '" + target + "' does not exist";
    for (const auto& t : splitNames(getString(in, "tools"))) {
      if (t == target) return "Tool bodies: the target cannot also be a tool";
      if (!doc.body(t)) return "Tool bodies: '" + t + "' does not exist";
    }
    return {};
  }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    const std::string target = getString(in, "target");
    auto shape = doc.body(target);
    if (!shape) throw CommandError("Target body: '" + target + "' does not exist");
    const std::string op = getString(in, "operation");
    const auto kind = op == "Join" ? kernel::BooleanOp::Join : op == "Cut" ? kernel::BooleanOp::Cut : kernel::BooleanOp::Intersect;
    TopoDS_Shape result = shape->shape;
    const auto tools = splitNames(getString(in, "tools"));
    if (tools.empty()) throw CommandError("Tool bodies: select one or more bodies");
    for (const auto& t : tools) {
      const auto tb = doc.body(t);
      if (!tb) throw CommandError("Tool bodies: '" + t + "' does not exist");
      try {
        result = kernel::boolean(kind, result, tb->shape);
      } catch (const kernel::KernelError& e) {
        throw CommandError(e.what());
      }
    }
    // New Component: the result is a new body in a component of its own (the
    // target is left as it was, as the familiar option does). Stored before
    // the tools go, so it never takes a consumed tool's name.
    const bool asComponent = in.count("newComponent") && getBool(in, "newComponent");
    if (asComponent) {
      if (!kernel::isValid(result)) throw CommandError("Combine: kernel produced an invalid body");
      storeAsNewComponent(doc, result);
    }
    if (!getBool(in, "keep"))
      for (const auto& t : tools) doc.removeBody(t);
    if (!asComponent) storeBodies(doc, target, result, false);
  }

private:
  CommandDef def_;
};

gp_Ax3 planeOf(const Document& doc, const Inputs& in, const char* id = "plane", const char* offsetId = "offset") {
  try {
    return doc.planeFrame(getString(in, id), in.count(offsetId) ? getReal(in, offsetId) : 0.0);
  } catch (const DocumentError& e) {
    throw CommandError(e.what());
  }
}

// Planes picked from a body face ("face:<body>|<ref>"): their reference
// completed, so later replays find the face again as it moves.
void completeFacePlanes(Inputs& in, const Document& doc) {
  for (const char* id : {"plane", "plane2"}) {
    if (!in.count(id)) continue;
    const auto* spec = std::get_if<std::string>(&in[id]);
    if (!spec || spec->rfind("face:", 0) != 0) continue;
    const auto bar = spec->find('|');
    const auto b = bar == std::string::npos ? std::nullopt : doc.body(spec->substr(5, bar - 5));
    if (!b) continue;
    try {
      in[id] = spec->substr(0, bar + 1) + kernel::completeFaceReferences(b->shape, spec->substr(bar + 1));
    } catch (const kernel::KernelError& e) {
      throw CommandError(std::string("Plane: ") + e.what());
    }
  }
}

InputDef planeChoice(const char* tip, const char* id = "plane", const char* label = "Plane") {
  return InputDef{.id = id, .label = label, .tooltip = tip, .type = InputType::Plane, .defaultValue = std::string("XY")};
}
InputDef planeOffset() {
  return InputDef{.id = "offset", .label = "Offset", .tooltip = "Moves the plane along its normal.",
                  .type = InputType::Real, .defaultValue = 0.0, .unit = Unit::Millimeter};
}

class SplitBody final : public Command {
public:
  SplitBody() {
    commonDef(def_, kCmdSplitBody, "Split Body", "Cuts a body into separate bodies with a plane.", "split");
    def_.inputs = {bodyInput(), planeChoice("Splitting plane (origin plane, moved by Offset)."), planeOffset()};
  }
  const CommandDef& def() const override { return def_; }
  std::string validate(const Inputs& in, CommandContext& ctx) const override { return checkBody(in, docOf(ctx)); }
  void prepare(Inputs& in, CommandContext& ctx) const override { defaultBody(in, docOf(ctx)); }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    const std::string name = bodyName(in, doc);
    const gp_Ax3 f = planeOf(doc, in);
    const gp_Pnt o = f.Location();
    const gp_Dir n = f.Direction();
    std::vector<TopoDS_Shape> parts;
    try {
      parts = kernel::splitByPlane(doc.body(name)->shape, {o.X(), o.Y(), o.Z()}, {n.X(), n.Y(), n.Z()});
    } catch (const kernel::KernelError& e) {
      throw CommandError(e.what());
    }
    doc.replaceBody(name, parts[0]);
    for (size_t i = 1; i < parts.size(); ++i) doc.addBody(doc.nextBodyName(), parts[i]);
  }

private:
  CommandDef def_;
};

// The bodies named, each followed by the other bodies of its component (as
// the component is now: a body added to it later moves with it too).
static std::vector<std::string> withComponents(const Document& doc, const std::vector<std::string>& names) {
  std::vector<std::string> out;
  auto add = [&](const std::string& n) {
    if (std::find(out.begin(), out.end(), n) == out.end()) out.push_back(n);
  };
  for (const auto& n : names) {
    add(n);
    if (const auto c = doc.componentOfBody(n))
      if (const auto comp = doc.component(*c))
        for (const auto& b : comp->bodies)
          if (doc.body(b)) add(b);
  }
  return out;
}

// Copies of whole components become components themselves: the copies made
// of each component's bodies (source body name, copy's name) are put in a
// new component each. Bodies outside any component stay loose copies.
static void groupCopies(Document& doc, const std::vector<std::pair<std::string, std::string>>& copies) {
  std::vector<std::pair<std::string, std::vector<std::string>>> byComponent;
  for (const auto& [source, copy] : copies) {
    const auto c = doc.componentOfBody(source);
    if (!c) continue;
    auto it = std::find_if(byComponent.begin(), byComponent.end(), [&](const auto& g) { return g.first == *c; });
    if (it == byComponent.end()) it = byComponent.insert(byComponent.end(), {*c, {}});
    it->second.push_back(copy);
  }
  for (const auto& [from, bodies] : byComponent) {
    Component c;
    c.name = doc.nextComponentName();
    c.bodies = bodies;
    doc.setComponent(c);
  }
}

class MoveCopy final : public Command {
public:
  MoveCopy() {
    commonDef(def_, kCmdMove, "Move/Copy", "Moves or copies bodies: Free Move with the triad, Translate, Rotate about "
              "an axis, or Point to Point.", "move");
    def_.shortcut = "M";
    auto len = [](const char* id, const char* label) {
      return InputDef{.id = id, .label = label, .tooltip = {}, .type = InputType::Real, .defaultValue = 0.0,
                      .unit = Unit::Millimeter, .visibleWhen = "moveType=Free Move|Translate"};
    };
    auto pos = [](const char* id, const char* label) {
      return InputDef{.id = id, .label = label, .tooltip = "Where the picked point ends up, from the origin.",
                      .type = InputType::Real, .defaultValue = 0.0, .unit = Unit::Millimeter,
                      .visibleWhen = "moveType=Point to Position"};
    };
    auto ang = [](const char* id, const char* label) {
      return InputDef{.id = id, .label = label, .tooltip = "About the bodies' centre.", .type = InputType::Real,
                      .defaultValue = 0.0, .unit = Unit::Degree, .visibleWhen = "moveType=Free Move"};
    };
    // As the familiar panel: the objects, the Move Type, then that type's
    // values. Free Move turns about X, then Y, then Z through the centre of
    // the bodies, then moves. "body" and Rotate about / Angle are kept,
    // never shown, for designs and scripts made before.
    InputDef body = bodyInput();
    body.visibleWhen = "body=-";
    InputDef axis = choice("axis", "Rotate about", {"Z", "Y", "X"}, "Axis through the body centre.");
    axis.visibleWhen = "axis=-";
    InputDef oldAngle = ang("angle", "Angle");
    oldAngle.visibleWhen = "angle=-";
    def_.inputs = {
        choice("moveObject", "Move Object", {"Bodies", "Components"},
               "Bodies: the bodies clicked. Components: every body of the components they belong to."),
        {.id = "bodies", .label = "Objects", .tooltip = "Click the bodies to move. Empty: the most recent body.",
         .type = InputType::Bodies, .defaultValue = std::string{}, .optional = true},
        choice("moveType", "Move Type", {"Free Move", "Translate", "Rotate", "Point to Point", "Point to Position"},
               "Free Move: the triad's arrows, rings and squares. Translate: distances only. Rotate: about an axis. "
               "Point to Point: click a point to move from, then where it goes. Point to Position: click a point, "
               "then type where it goes."),
        len("x", "X Distance"), len("y", "Y Distance"), len("z", "Z Distance"),
        ang("xAngle", "X Angle"), ang("yAngle", "Y Angle"), ang("zAngle", "Z Angle"),
        {.id = "rotAxis", .label = "Axis", .tooltip = "A world axis through the origin, or a construction axis (click it).",
         .type = InputType::Axis, .defaultValue = std::string("Z"), .visibleWhen = "moveType=Rotate"},
        {.id = "rotAngle", .label = "Angle", .tooltip = "Turned about the axis (right hand rule).",
         .type = InputType::Real, .defaultValue = 0.0, .unit = Unit::Degree, .visibleWhen = "moveType=Rotate"},
        {.id = "points", .label = "Points", .tooltip = "Click the point that moves, then the point it moves to "
         "(Point to Position: the point that moves only).",
         .type = InputType::Vertices, .defaultValue = std::string{}, .optional = true,
         .visibleWhen = "moveType=Point to Point|Point to Position"},
        pos("posX", "X Position"), pos("posY", "Y Position"), pos("posZ", "Z Position"),
        {.id = "pivot", .label = "Pivot", .tooltip = "Set Pivot: click a vertex (or a construction point) the angles "
         "turn about. Empty: the centre of the objects.",
         .type = InputType::Vertices, .defaultValue = std::string{}, .optional = true, .visibleWhen = "moveType=Free Move"},
        body, axis, oldAngle,
        {.id = "copy", .label = "Create Copy", .tooltip = "Keep the originals and add moved copies.",
         .type = InputType::Bool, .defaultValue = false}};
  }
  const CommandDef& def() const override { return def_; }

  static std::vector<std::string> targets(const Inputs& in, const Document& doc) {
    std::vector<std::string> names = splitNames(in.count("bodies") ? getString(in, "bodies") : std::string());
    if (names.empty() && in.count("body") && !getString(in, "body").empty()) names.push_back(getString(in, "body"));
    if (names.empty() && !doc.bodies().empty()) names.push_back(doc.bodies().back().name);
    // Components: each body brings the rest of its component along.
    if (in.count("moveObject") && getString(in, "moveObject") == "Components") names = withComponents(doc, names);
    return names;
  }
  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    const auto names = targets(in, doc);
    if (names.empty()) return "Objects: there is no body yet";
    for (const auto& n : names)
      if (!doc.body(n)) return "Objects: '" + n + "' does not exist";
    const std::string type = in.count("moveType") ? getString(in, "moveType") : "Free Move";
    if (type == "Free Move" && in.count("pivot") && splitNames(getString(in, "pivot")).size() > 1)
      return "Pivot: click one point";
    if (type == "Point to Point" && splitNames(getString(in, "points")).size() < 2)
      return "Points: click the point to move from, then the point to move to";
    if (type == "Point to Position" && splitNames(getString(in, "points")).size() != 1)
      return "Points: click the one point to move";
    return {};
  }
  void prepare(Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    if (getString(in, "bodies").empty()) {
      Inputs plain = in;
      plain.erase("moveObject");   // the pick itself: its component is added on every replay
      const auto names = targets(plain, doc);
      std::string joined;
      for (const auto& n : names) joined += (joined.empty() ? "" : ";") + n;
      in["bodies"] = joined;
    }
  }

  // A picked point: a construction point, or "x,y,z" snapped to the nearest
  // vertex of any body (where the click was when none is near).
  static gp_Pnt pointOfPick(const Document& doc, const std::string& item) {
    if (item.rfind("point:", 0) == 0) {
      const auto p = doc.point(item.substr(6));
      if (!p) throw CommandError("Points: no construction point named '" + item.substr(6) + "'");
      return p->point;
    }
    std::vector<double> v;
    std::stringstream ss(item);
    std::string tok;
    while (std::getline(ss, tok, ',')) {
      try {
        v.push_back(std::stod(tok));
      } catch (...) {
        throw CommandError("Points: bad point '" + item + "'");
      }
    }
    if (v.size() != 3) throw CommandError("Points: bad point '" + item + "'");
    const gp_Pnt at(v[0], v[1], v[2]);
    gp_Pnt best = at;
    double bestD = 0.05;   // 0.5 mm
    for (const auto& b : doc.bodies()) {
      for (TopExp_Explorer ex(b.shape, TopAbs_VERTEX); ex.More(); ex.Next()) {
        const gp_Pnt p = BRep_Tool::Pnt(TopoDS::Vertex(ex.Current()));
        if (const double d = p.Distance(at); d < bestD) {
          bestD = d;
          best = p;
        }
      }
    }
    return best;
  }

  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    const auto names = targets(in, doc);
    if (names.empty()) throw CommandError("Objects: there is no body yet");
    std::vector<TopoDS_Shape> shapes;
    Bnd_Box all;
    for (const auto& n : names) {
      const auto b = doc.body(n);
      if (!b) throw CommandError("Objects: '" + n + "' does not exist");
      shapes.push_back(b->shape);
      BRepBndLib::Add(b->shape, all);
    }
    kernel::Vec3 c{};
    if (!all.IsVoid()) {
      double x0, y0, z0, x1, y1, z1;
      all.Get(x0, y0, z0, x1, y1, z1);
      c = {(x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2};
    }
    auto real = [&](const char* id) { return in.count(id) ? getReal(in, id) : 0.0; };
    const std::string type = in.count("moveType") ? getString(in, "moveType") : "Free Move";
    const kernel::Vec3 axes[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    std::function<TopoDS_Shape(const TopoDS_Shape&)> move;
    if (type == "Rotate") {
      gp_Ax1 ax;
      try {
        ax = doc.axisFrame(in.count("rotAxis") ? getString(in, "rotAxis") : std::string("Z"));
      } catch (const DocumentError& e) {
        throw CommandError(std::string("Axis: ") + e.what());
      }
      const kernel::Vec3 pivot{ax.Location().X(), ax.Location().Y(), ax.Location().Z()};
      const kernel::Vec3 dir{ax.Direction().X(), ax.Direction().Y(), ax.Direction().Z()};
      const double a = real("rotAngle");
      move = [pivot, dir, a](const TopoDS_Shape& s) { return kernel::moved(s, {}, pivot, dir, a); };
    } else if (type == "Point to Point") {
      const auto picks = splitNames(getString(in, "points"));
      if (picks.size() < 2) throw CommandError("Points: click the point to move from, then the point to move to");
      const gp_Pnt from = pointOfPick(doc, picks[0]);
      const gp_Pnt to = pointOfPick(doc, picks[1]);
      const kernel::Vec3 d{to.X() - from.X(), to.Y() - from.Y(), to.Z() - from.Z()};
      move = [d, axes](const TopoDS_Shape& s) { return kernel::moved(s, d, {}, axes[2], 0); };
    } else if (type == "Point to Position") {
      const auto picks = splitNames(getString(in, "points"));
      if (picks.size() != 1) throw CommandError("Points: click the one point to move");
      const gp_Pnt from = pointOfPick(doc, picks[0]);
      const kernel::Vec3 d{real("posX") - from.X(), real("posY") - from.Y(), real("posZ") - from.Z()};
      move = [d, axes](const TopoDS_Shape& s) { return kernel::moved(s, d, {}, axes[2], 0); };
    } else {
      const bool turn = type == "Free Move";
      // Set Pivot: the angles turn about the picked point instead.
      if (turn && in.count("pivot") && !getString(in, "pivot").empty()) {
        const gp_Pnt p = pointOfPick(doc, splitNames(getString(in, "pivot")).front());
        c = {p.X(), p.Y(), p.Z()};
      }
      const double ax[3] = {turn ? real("xAngle") : 0.0, turn ? real("yAngle") : 0.0, turn ? real("zAngle") : 0.0};
      const double old = real("angle");
      const std::string oldAxis = in.count("axis") ? getString(in, "axis") : "Z";
      const kernel::Vec3 offset{real("x"), real("y"), real("z")};
      move = [=](const TopoDS_Shape& s) {
        TopoDS_Shape r = s;
        for (int k = 0; k < 3; ++k)
          if (std::abs(ax[k]) > 1e-12) r = kernel::moved(r, {}, c, axes[k], ax[k]);
        if (std::abs(old) > 1e-12)   // designs made before: one turn about the chosen axis
          r = kernel::moved(r, {}, c, oldAxis == "X" ? axes[0] : oldAxis == "Y" ? axes[1] : axes[2], old);
        return kernel::moved(r, offset, c, axes[2], 0);
      };
    }
    const bool copy = getBool(in, "copy");
    std::vector<std::pair<std::string, std::string>> copies;
    for (size_t i = 0; i < names.size(); ++i) {
      TopoDS_Shape r;
      try {
        r = move(shapes[i]);
      } catch (const kernel::KernelError& e) {
        throw CommandError(e.what());
      }
      if (copy) {
        copies.emplace_back(names[i], doc.nextBodyName());
        doc.addBody(copies.back().second, r);
      } else {
        doc.replaceBody(names[i], r);
      }
    }
    if (in.count("moveObject") && getString(in, "moveObject") == "Components") groupCopies(doc, copies);
  }

private:
  CommandDef def_;
};

class Scale final : public Command {
public:
  Scale() {
    commonDef(def_, kCmdScale, "Scale", "Scales a body, the same way in every direction or by X, Y and Z.", "scale");
    auto factor = [](const char* id, const char* label, const char* when) {
      return InputDef{.id = id, .label = label, .tooltip = "2 doubles that size.", .type = InputType::Real,
                      .defaultValue = 1.0, .unit = Unit::None, .min = 0.0, .max = std::nullopt, .minExclusive = true,
                      .visibleWhen = when};
    };
    def_.inputs = {bodyInput(),
                   choice("scaleType", "Scale Type", {"Uniform", "Non Uniform"},
                          "Uniform: one factor. Non Uniform: a factor along each of X, Y and Z."),
                   factor("factor", "Scale factor", "scaleType=Uniform"),
                   factor("xFactor", "X factor", "scaleType=Non Uniform"),
                   factor("yFactor", "Y factor", "scaleType=Non Uniform"),
                   factor("zFactor", "Z factor", "scaleType=Non Uniform"),
                   choice("about", "About", {"Body centre", "Origin"}, "Point that stays fixed.")};
  }
  const CommandDef& def() const override { return def_; }
  std::string validate(const Inputs& in, CommandContext& ctx) const override { return checkBody(in, docOf(ctx)); }
  void prepare(Inputs& in, CommandContext& ctx) const override { defaultBody(in, docOf(ctx)); }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    const std::string name = bodyName(in, doc);
    const TopoDS_Shape s = doc.body(name)->shape;
    try {
      const kernel::Vec3 c = getString(in, "about") == "Origin" ? kernel::Vec3{} : bodyCentre(s);
      if (in.count("scaleType") && getString(in, "scaleType") == "Non Uniform")
        doc.replaceBody(name, kernel::scaledXYZ(s, {getReal(in, "xFactor"), getReal(in, "yFactor"), getReal(in, "zFactor")}, c));
      else
        doc.replaceBody(name, kernel::scaled(s, getReal(in, "factor"), c));
    } catch (const kernel::KernelError& e) {
      throw CommandError(e.what());
    }
  }

private:
  CommandDef def_;
};

class RemoveBody final : public Command {
public:
  RemoveBody() {
    commonDef(def_, kCmdRemove, "Remove", "Removes a body from the design (as a timeline step, so it can be undone or edited).", "remove");
    def_.inputs = {bodyInput()};
  }
  const CommandDef& def() const override { return def_; }
  std::string validate(const Inputs& in, CommandContext& ctx) const override { return checkBody(in, docOf(ctx)); }
  void prepare(Inputs& in, CommandContext& ctx) const override { defaultBody(in, docOf(ctx)); }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    doc.removeBody(bodyName(in, doc));
  }

private:
  CommandDef def_;
};

// Document Settings > Units. Not a feature (no timeline entry) but undoable.
class DocumentUnits final : public Command {
public:
  DocumentUnits() {
    def_.id = kCmdUnits;
    def_.name = "Change Units";
    def_.tooltip = "Default length unit for this design.";
    def_.workspace = "Design";
    def_.icon = "units";
    def_.inputs = {choice("unit", "Default units", {"mm", "in", "cm", "m"}, "Shown in dialogs, dimensions and measurements.")};
  }
  const CommandDef& def() const override { return def_; }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    try {
      docOf(ctx).setLengthUnit(getString(in, "unit"));
    } catch (const DocumentError& e) {
      throw CommandError(e.what());
    }
  }

private:
  CommandDef def_;
};

// Insert > geometry from a file, stored in the timeline as BREP text.
class InsertGeometry final : public Command {
public:
  InsertGeometry() {
    def_.id = kCmdInsert;
    def_.name = "Insert";
    def_.tooltip = "Geometry inserted from a STEP, IGES, STL or BREP file.";
    def_.workspace = "Design";
    def_.icon = "insert";
    def_.feature = true;
    def_.inputs = {
        {.id = "source", .label = "Source file", .tooltip = {}, .type = InputType::String,
         .defaultValue = std::string{}, .optional = true},
        {.id = "brep", .label = "Geometry", .tooltip = "BREP text (internal units).", .type = InputType::String,
         .defaultValue = std::string{}},
        // A design inserted into this one comes in as a component of its own.
        {.id = "component", .label = "Component", .tooltip = "Empty: plain bodies. Else the component they form.",
         .type = InputType::String, .defaultValue = std::string{}, .optional = true},
    };
  }
  const CommandDef& def() const override { return def_; }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    TopoDS_Shape s;
    try {
      s = kernel::fromBrep(getString(in, "brep"));
    } catch (const kernel::KernelError& e) {
      throw CommandError(e.what());
    }
    // One body per solid; shells/faces (open meshes) become one body.
    std::vector<std::string> added;
    for (TopExp_Explorer it(s, TopAbs_SOLID); it.More(); it.Next()) {
      added.push_back(doc.nextBodyName());
      doc.addBody(added.back(), it.Current());
    }
    if (added.empty()) {
      added.push_back(doc.nextBodyName());
      doc.addBody(added.back(), s);
    }
    if (const std::string comp = in.count("component") ? getString(in, "component") : std::string(); !comp.empty()) {
      if (doc.component(comp)) throw CommandError("Component: '" + comp + "' already exists");
      Component c;
      c.name = comp;
      c.bodies = added;
      doc.setComponent(c);
    }
  }

private:
  CommandDef def_;
};

// ---------------------------------------------------------------------------
// Hole: drilled at every point of a sketch (points not used by curves), into
// the material on the side opposite the sketch plane's normal.
// ISO metric screw sizes: nominal diameter, coarse pitch and ISO 273
// clearance holes (close / normal / loose), in mm.
struct MetricSize {
  const char* name;
  double d, pitch, close, normal, loose;
};
constexpr MetricSize kMetric[] = {
    {"M2", 2, 0.4, 2.2, 2.4, 2.6},       {"M2.5", 2.5, 0.45, 2.7, 2.9, 3.1}, {"M3", 3, 0.5, 3.2, 3.4, 3.6},
    {"M4", 4, 0.7, 4.3, 4.5, 4.8},       {"M5", 5, 0.8, 5.3, 5.5, 5.8},      {"M6", 6, 1.0, 6.4, 6.6, 7.0},
    {"M8", 8, 1.25, 8.4, 9.0, 10.0},     {"M10", 10, 1.5, 10.5, 11.0, 12.0}, {"M12", 12, 1.75, 13.0, 13.5, 14.5},
    {"M14", 14, 2.0, 15.0, 15.5, 16.5},  {"M16", 16, 2.0, 17.0, 17.5, 18.5}, {"M20", 20, 2.5, 21.0, 22.0, 24.0},
    {"M24", 24, 3.0, 25.0, 26.0, 28.0},
    // ANSI Unified inch screws (UNC, and #10-32 UNF): the same 60 deg thread,
    // ASME B18.2.8 clearance holes, all in mm.
    {"#2-56", 2.184, 0.4536, 2.438, 2.705, 2.946},   {"#4-40", 2.845, 0.635, 2.946, 3.264, 3.571},
    {"#6-32", 3.505, 0.79375, 3.658, 3.797, 4.305},  {"#8-32", 4.166, 0.79375, 4.305, 4.496, 4.915},
    {"#10-24", 4.826, 1.0583, 4.978, 5.105, 5.613},  {"#10-32", 4.826, 0.79375, 4.978, 5.105, 5.613},
    {"1/4-20", 6.35, 1.27, 6.528, 6.756, 7.137},     {"5/16-18", 7.9375, 1.4111, 8.204, 8.433, 8.839},
    {"3/8-16", 9.525, 1.5875, 9.804, 10.084, 10.490}, {"1/2-13", 12.7, 1.9538, 13.096, 13.492, 14.288},
    {"5/8-11", 15.875, 2.3091, 16.271, 16.668, 17.463}, {"3/4-10", 19.05, 2.54, 19.446, 19.843, 20.638},
};

struct HoleSize {
  double radius = 0;   // drilled (cm)
  double pitch = 0;    // tapped: the thread's (cm); 0 otherwise
  bool modeled = false;
};

HoleSize holeSize(const Inputs& in) {
  const std::string tap = stringOr(in, "tapType", "Simple");
  if (tap == "Simple") return {getReal(in, "diameter") / 2, 0, false};
  const std::string name = stringOr(in, "size", "M6");
  for (const auto& m : kMetric) {
    if (name != m.name) continue;
    if (tap == "Clearance") {
      const std::string fit = stringOr(in, "fit", "Normal");
      const double mm = fit == "Close" ? m.close : fit == "Loose" ? m.loose : m.normal;
      return {mm / 20, 0, false};
    }
    const double minor = m.d - 1.08253 * m.pitch;   // ISO 68-1 internal minor diameter
    return {minor / 20, m.pitch / 10, in.count("threadModeled") && getBool(in, "threadModeled")};
  }
  throw CommandError("Size: '" + name + "' is not an ISO metric or ANSI Unified size");
}

// Hole, On Face, dimensioned to straight edges: the clicked point `p` (on a
// face with normal `normal`) moved in the face's plane until it is d[i] from
// edge i (0: as far as it is now), staying on the side of each edge it was
// clicked on. `measured` gets the distances it had.
gp_Pnt holeByEdges(const gp_Pnt& p, const gp_Dir& normal, const std::vector<TopoDS_Shape>& edges, const double d[2],
                   double measured[2]) {
  if (edges.size() > 2) throw CommandError("Edge references: at most two edges");
  gp_Vec across[2];
  double have[2] = {0, 0}, want[2] = {0, 0};
  for (size_t i = 0; i < edges.size(); ++i) {
    BRepAdaptor_Curve c(TopoDS::Edge(edges[i]));
    if (c.GetType() != GeomAbs_Line) throw CommandError("Edge references: pick straight edges");
    gp_Vec u(c.Line().Direction());
    u -= gp_Vec(normal) * u.Dot(gp_Vec(normal));
    if (u.Magnitude() < 1e-9) throw CommandError("Edge references: an edge stands straight up from the hole's face");
    across[i] = gp_Vec(normal).Crossed(u.Normalized());
    have[i] = gp_Vec(c.Line().Location(), p).Dot(across[i]);
    measured[i] = std::abs(have[i]);
    want[i] = d[i] > 1e-9 ? std::copysign(d[i], have[i] >= 0 ? 1.0 : -1.0) : have[i];
  }
  if (edges.empty()) return p;
  if (edges.size() == 1) return p.Translated(across[0] * (want[0] - have[0]));
  // Two edges: the point at both distances (a 2 x 2 solve in the face's plane).
  const gp_Vec e1 = across[0], e2 = gp_Vec(normal).Crossed(e1);
  const double a11 = 1, a12 = 0, a21 = e1.Dot(across[1]), a22 = e2.Dot(across[1]);
  const double det = a11 * a22 - a12 * a21;
  if (std::abs(det) < 1e-9) throw CommandError("Edge references: the two edges are parallel");
  const double r1 = want[0] - have[0], r2 = want[1] - have[1];
  const double a = r1, b = (r2 - a21 * a) / a22;
  return p.Translated(e1 * a + e2 * b);
}

class Hole final : public Command {
public:
  Hole() {
    commonDef(def_, kCmdHole, "Hole", "Simple, counterbore or countersink holes at the points of a sketch.", "hole", "Create");
    def_.shortcut = "H";
    auto len = [](const char* id, const char* label, double v, const char* when = "") {
      return InputDef{.id = id, .label = label, .tooltip = {}, .type = InputType::Real, .defaultValue = v,
                      .unit = Unit::Millimeter, .min = 0.0, .max = std::nullopt, .minExclusive = true,
                      .visibleWhen = when};
    };
    def_.inputs = {
        // As in the familiar tool: click places on any face (flat or curved);
        // the hole goes in along the face's normal there. Or a sketch's points.
        choice("placement", "Placement", {"On Face", "Sketch Points"},
               "On Face: click the body where each hole goes. Sketch Points: the points of a sketch."),
        {.id = "points", .label = "Positions", .tooltip = "Click the body where each hole goes.",
         .type = InputType::String, .defaultValue = std::string{}, .optional = true, .visibleWhen = "placement=On Face"},
        // As the familiar tool's edge references: the first hole held at a
        // distance from one or two straight edges of the body.
        {.id = "edgeRefs", .label = "Edge references", .tooltip = "Click one or two straight edges: the first hole is "
         "held at the distances below from them, and follows them when the body changes.",
         .type = InputType::Edges, .defaultValue = std::string{}, .optional = true, .visibleWhen = "placement=On Face"},
        InputDef{.id = "edgeDistance1", .label = "Distance to edge 1", .tooltip = "0: the distance the hole was placed at.",
                 .type = InputType::Real, .defaultValue = 0.0, .unit = Unit::Millimeter, .min = 0.0,
                 .visibleWhen = "placement=On Face"},
        InputDef{.id = "edgeDistance2", .label = "Distance to edge 2", .tooltip = "0: the distance the hole was placed at.",
                 .type = InputType::Real, .defaultValue = 0.0, .unit = Unit::Millimeter, .min = 0.0,
                 .visibleWhen = "placement=On Face"},
        {.id = "sketch", .label = "Sketch (points)", .tooltip = "Holes go at this sketch's points. Empty: latest sketch.",
         .type = InputType::Sketch, .defaultValue = std::string{}, .optional = true, .visibleWhen = "placement=Sketch Points"},
        choice("holeType", "Hole Type", {"Simple", "Counterbore", "Countersink"}, {}),
        // As in the familiar tool: a plain hole of any size, a clearance hole
        // for a screw (ISO 273), or a tapped hole (ISO metric coarse thread).
        choice("tapType", "Hole Tap Type", {"Simple", "Clearance", "Tapped"},
               "Clearance: sized to pass a screw. Tapped: drilled for a thread."),
        choice("size", "Size", {"M2", "M2.5", "M3", "M4", "M5", "M6", "M8", "M10", "M12", "M14", "M16", "M20", "M24",
                                "#2-56", "#4-40", "#6-32", "#8-32", "#10-24", "#10-32", "1/4-20", "5/16-18",
                                "3/8-16", "1/2-13", "5/8-11", "3/4-10"},
               "ISO metric (M...) or ANSI Unified inch (#4-40, 1/4-20 ...) screw size."),
        choice("fit", "Fit", {"Normal", "Close", "Loose"}, "Clearance (ISO 273 / ASME B18.2.8): medium, fine or coarse."),
        InputDef{.id = "threadModeled", .label = "Modeled", .tooltip = "Off: a cosmetic thread. On: real thread geometry.",
                 .type = InputType::Bool, .defaultValue = false, .visibleWhen = "tapType=Tapped"},
        len("diameter", "Diameter", 0.5, "tapType=Simple"),
        choice("extent", "Extents", {"Distance", "All"}, "All: through the whole body."),
        len("depth", "Depth", 1.0, "extent=Distance"),
        // As in the familiar tool: blind holes end in a 118 deg drill point by
        // default; the depth is measured to the shoulder.
        choice("drillPoint", "Drill Point", {"Angle", "Flat"}, "Angle: a cone at the bottom of a blind hole."),
        InputDef{.id = "tipAngle", .label = "Drill Point Angle", .tooltip = {}, .type = InputType::Real,
                 .defaultValue = 118.0 * 3.14159265358979323846 / 180.0, .unit = Unit::Degree, .min = 0.1, .max = 3.0,
                 .visibleWhen = "drillPoint=Angle"},
        len("cboreDiameter", "Counterbore Diameter", 0.9, "holeType=Counterbore"),
        len("cboreDepth", "Counterbore Depth", 0.3, "holeType=Counterbore"),
        len("csinkDiameter", "Countersink Diameter", 1.0, "holeType=Countersink"),
        InputDef{.id = "csinkAngle", .label = "Countersink Angle", .tooltip = {}, .type = InputType::Real,
                 .defaultValue = 1.5707963267948966, .unit = Unit::Degree, .min = 0.1, .max = 3.0,
                 .visibleWhen = "holeType=Countersink"},
        choice("flip", "Direction", {"Into material", "Flipped"}, "Holes go opposite the sketch plane's normal; Flipped reverses."),
        bodyInput("target", "Body"),
    };
    for (auto& d : def_.inputs) {
      if (d.id == "flip") d.visibleWhen = "placement=Sketch Points";   // on a face: along its normal
      if (d.id == "size") d.visibleWhen = "tapType=Clearance|Tapped";
      if (d.id == "fit") d.visibleWhen = "tapType=Clearance";
    }
  }
  const CommandDef& def() const override { return def_; }
  // Documents made before Placement existed placed holes at sketch points.
  static bool onFace(const Inputs& in) { return stringOr(in, "placement", "Sketch Points") == "On Face"; }
  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    if (onFace(in)) {
      if (stringOr(in, "points", "").empty()) return "Positions: click the body where the hole goes";
    } else if (!sketchFor(doc, getString(in, "sketch"))) {
      return "Sketch: there is no sketch with hole points";
    }
    return checkBody(in, doc, "target");
  }
  void prepare(Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    if (!onFace(in) && getString(in, "sketch").empty())
      if (auto rec = sketchFor(doc, "")) in["sketch"] = rec->name;
    defaultBody(in, doc, "target");
    // Edge references made lasting, and distances left at 0 set to where the
    // hole was placed (so they can be changed afterwards).
    if (!onFace(in) || stringOr(in, "edgeRefs", "").empty()) return;
    const auto b = doc.body(getString(in, "target"));
    if (!b) return;
    try {
      in["edgeRefs"] = kernel::completeEdgeReferences(b->shape, getString(in, "edgeRefs"));
      const auto items = splitNames(stringOr(in, "points", ""));
      double x = 0, y = 0, z = 0;
      if (items.empty() || std::sscanf(items.front().c_str(), "%lf,%lf,%lf", &x, &y, &z) != 3) return;
      const auto at = kernel::pointOnBody(b->shape, {x, y, z});
      if (!at) return;
      const double asked[2] = {in.count("edgeDistance1") ? getReal(in, "edgeDistance1") : 0.0,
                               in.count("edgeDistance2") ? getReal(in, "edgeDistance2") : 0.0};
      double measured[2] = {0, 0};
      const auto edges = kernel::resolveEdges(b->shape, getString(in, "edgeRefs"));
      holeByEdges(gp_Pnt(at->point.x, at->point.y, at->point.z), gp_Dir(at->normal.x, at->normal.y, at->normal.z),
                  edges, asked, measured);
      if (asked[0] <= 1e-9 && !edges.empty()) in["edgeDistance1"] = measured[0];
      if (asked[1] <= 1e-9 && edges.size() > 1) in["edgeDistance2"] = measured[1];
    } catch (const kernel::KernelError& e) {
      throw CommandError(std::string("Edge references: ") + e.what());
    }
  }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    const std::string target = bodyName(in, doc, "target");
    TopoDS_Shape body = doc.body(target)->shape;
    // Each hole: where it starts and the way it goes in.
    std::vector<std::pair<gp_Pnt, gp_Dir>> holes;
    if (onFace(in)) {
      for (const std::string& item : splitNames(getString(in, "points"))) {
        double x = 0, y = 0, z = 0;
        if (std::sscanf(item.c_str(), "%lf,%lf,%lf", &x, &y, &z) != 3)
          throw CommandError("Positions: '" + item + "' is not x,y,z");
        auto at = kernel::pointOnBody(body, {x, y, z});
        if (!at) throw CommandError("Positions: no face of the body near " + item);
        if (holes.empty() && !stringOr(in, "edgeRefs", "").empty()) {
          // The first hole, dimensioned to edges: moved to its distances.
          try {
            const double d[2] = {in.count("edgeDistance1") ? getReal(in, "edgeDistance1") : 0.0,
                                 in.count("edgeDistance2") ? getReal(in, "edgeDistance2") : 0.0};
            double measured[2];
            const gp_Pnt to = holeByEdges(gp_Pnt(at->point.x, at->point.y, at->point.z),
                                          gp_Dir(at->normal.x, at->normal.y, at->normal.z),
                                          kernel::resolveEdges(body, getString(in, "edgeRefs")), d, measured);
            at = kernel::pointOnBody(body, {to.X(), to.Y(), to.Z()});
            if (!at || gp_Pnt(at->point.x, at->point.y, at->point.z).Distance(to) > 1e-6)
              throw CommandError("Edge references: at those distances the hole is off the face");
          } catch (const kernel::KernelError& e) {
            throw CommandError(std::string("Edge references: ") + e.what());
          }
        }
        holes.push_back({gp_Pnt(at->point.x, at->point.y, at->point.z),
                         gp_Dir(-at->normal.x, -at->normal.y, -at->normal.z)});
      }
      if (holes.empty()) throw CommandError("Positions: click the body where the hole goes");
    } else {
      const auto rec = sketchFor(doc, getString(in, "sketch"));
      if (!rec) throw CommandError("Sketch: '" + getString(in, "sketch") + "' does not exist");
      sketch::Sketch sk;
      gp_Ax3 frame;
      try {
        sk = sketch::Sketch::fromJson(rec->data);
        frame = doc.planeFrame(rec->plane, rec->offset);
      } catch (const sketch::SketchError& e) {
        throw CommandError(e.what());
      } catch (const DocumentError& e) {
        throw CommandError(e.what());
      }
      std::vector<bool> used(sk.points.size(), false);
      used[0] = true;
      for (const auto& e : sk.entities)
        for (int p : {e.a, e.b, e.center})
          if (p >= 0) used[p] = true;
      gp_Dir into = frame.Direction().Reversed();
      if (getString(in, "flip") == "Flipped") into.Reverse();
      for (size_t i = 0; i < sk.points.size(); ++i)
        if (!used[i]) holes.push_back({sketch::toWorld(frame, sk.points[i].x, sk.points[i].y), into});
      if (holes.empty()) throw CommandError(rec->name + " has no points: add points (P) where the holes go");
    }

    const auto bb = kernel::boundingBox(body);
    const double size = std::hypot(bb.max.x - bb.min.x, bb.max.y - bb.min.y, bb.max.z - bb.min.z) +
                        std::hypot(bb.max.x, bb.max.y, bb.max.z) + std::hypot(bb.min.x, bb.min.y, bb.min.z) + 1;
    const double depth = getString(in, "extent") == "All" ? size : getReal(in, "depth");
    // The drilled radius: typed, a clearance size, or a tapped hole's minor
    // diameter D1 = D - 1.08253 P (ISO 68-1).
    const HoleSize hs = holeSize(in);
    const double r = hs.radius;
    const std::string type = getString(in, "holeType");
    const double eps = 1e-3;   // start just outside the face so the cut is clean
    try {
      for (const auto& [c, into] : holes) {
        const gp_Pnt start = c.Translated(-gp_Vec(into) * eps);
        auto cyl = [&](double radius, double length) {
          const gp_Ax2 ax(start, into);
          return BRepPrimAPI_MakeCylinder(ax, radius, length + eps).Shape();
        };
        TopoDS_Shape tool = cyl(r, depth);
        if (type == "Counterbore") {
          const double cr = getReal(in, "cboreDiameter") / 2;
          if (cr <= r) throw CommandError("Counterbore Diameter must be larger than the hole");
          tool = kernel::boolean(kernel::BooleanOp::Join, tool, cyl(cr, getReal(in, "cboreDepth")));
        } else if (type == "Countersink") {
          const double sr = getReal(in, "csinkDiameter") / 2;
          if (sr <= r) throw CommandError("Countersink Diameter must be larger than the hole");
          const double half = getReal(in, "csinkAngle") / 2;
          const double h = (sr - r) / std::tan(half);
          // Starts eps outside the face: wider there by eps * tan(half).
          const TopoDS_Shape cone =
              BRepPrimAPI_MakeCone(gp_Ax2(start, into), sr + eps * std::tan(half), r, h + eps).Shape();
          tool = kernel::boolean(kernel::BooleanOp::Join, tool, cone);
        }
        // Drill point (documents made before it existed have flat bottoms).
        const bool blind = getString(in, "extent") != "All";
        if (blind && stringOr(in, "drillPoint", "Flat") == "Angle") {
          const double half = getReal(in, "tipAngle") / 2;
          const gp_Pnt bottom = c.Translated(gp_Vec(into) * depth);
          const TopoDS_Shape tip = BRepPrimAPI_MakeCone(gp_Ax2(bottom, into), r, 0, r / std::tan(half)).Shape();
          tool = kernel::boolean(kernel::BooleanOp::Join, tool, tip);
        }
        // Tapped and modeled: the thread groove joins the drill, so one cut
        // makes the threaded hole; it runs the hole's depth inside the body.
        if (hs.pitch > 0 && hs.modeled) {
          double through = depth;
          if (!blind) {
            const auto b = kernel::boundingBox(body);
            through = 0;
            for (double bx : {b.min.x, b.max.x})
              for (double by : {b.min.y, b.max.y})
                for (double bz : {b.min.z, b.max.z})
                  through = std::max(through, gp_Vec(c, gp_Pnt(bx, by, bz)).Dot(gp_Vec(into)));
          }
          const gp_Dir across = std::abs(into.Z()) < 0.9 ? into.Crossed(gp::DZ()) : into.Crossed(gp::DX());
          const gp_Pnt from = c.Translated(-gp_Vec(into) * hs.pitch);   // starts outside: a clean run-in
          tool = kernel::boolean(kernel::BooleanOp::Join, tool,
                                 kernel::threadTool({from.X(), from.Y(), from.Z()}, {into.X(), into.Y(), into.Z()},
                                                    {across.X(), across.Y(), across.Z()}, r, through + hs.pitch,
                                                    hs.pitch, true, true));
        }
        doc.noteTool(tool, "cut", target);
        body = kernel::boolean(kernel::BooleanOp::Cut, body, tool);
      }
    } catch (const kernel::KernelError& e) {
      throw CommandError(std::string("Hole: ") + e.what() + " (are the points on the body?)");
    } catch (const Standard_Failure& f) {
      throw CommandError(std::string("Hole: ") + f.GetMessageString());
    }
    doc.replaceBody(target, body);
  }

private:
  CommandDef def_;
};


void placeCopies(Document& doc, const std::string& name, const std::vector<TopoDS_Shape>& copies, bool join) {
  if (join) {
    TopoDS_Shape all = doc.body(name)->shape;
    for (const auto& c : copies) all = kernel::boolean(kernel::BooleanOp::Join, all, c);
    doc.replaceBody(name, all);
  } else {
    for (const auto& c : copies) doc.addBody(doc.nextBodyName(), c);
  }
}

// ---------------------------------------------------------------------------
// Patterns: of features (what they added to or cut from a body, as the
// familiar tool does) or of whole bodies.
using CopyFn = std::function<TopoDS_Shape(const TopoDS_Shape&)>;

InputDef patternTypeInput() {
  return choice("patternType", "Pattern Type", {"Features", "Bodies", "Faces", "Components"},
                "Features: copy what the picked features added or removed. Bodies: copy a whole body. Faces: copy "
                "the boss, pocket or hole the picked faces make. Components: copy the body's whole component; "
                "every copy is a component of its own.");
}
InputDef patternFacesInput() {
  return InputDef{.id = "faces", .label = "Faces", .tooltip = "Click every face of the boss, pocket or hole to copy.",
                  .type = InputType::Faces, .defaultValue = std::string{}, .optional = true,
                  .visibleWhen = "patternType=Faces"};
}
InputDef patternFaceChainInput() {
  return InputDef{.id = "faceChain", .label = "Tangent Chain", .tooltip = "Also take the faces joined smoothly to the "
                  "picked ones (the fillets round a pocket ...).", .type = InputType::Bool, .defaultValue = false,
                  .visibleWhen = "patternType=Faces"};
}
InputDef featuresInput() {
  return InputDef{.id = "features", .label = "Features", .tooltip = "Click features in the timeline.",
                  .type = InputType::Features, .defaultValue = std::string{}, .optional = true,
                  .visibleWhen = "patternType=Features"};
}

std::string checkPattern(const Inputs& in, Document& doc) {
  const std::string type = stringOr(in, "patternType", "Bodies");
  if (type == "Bodies") return checkBody(in, doc);
  if (type == "Components") {
    if (auto err = checkBody(in, doc); !err.empty()) return err;
    const std::string body = stringOr(in, "body", "");
    if (!body.empty() && doc.body(body) && !doc.componentOfBody(body))
      return "Body: '" + body + "' is in no component (pattern it as a body, or make a component of it first)";
    return {};
  }
  if (type == "Faces") {
    if (auto err = checkBody(in, doc); !err.empty()) return err;
    return stringOr(in, "faces", "").empty() ? "Faces: click the faces of the boss, pocket or hole to copy" : "";
  }
  const auto names = splitNames(getString(in, "features"));
  if (names.empty()) return "Features: click features in the timeline";
  const auto all = doc.features();
  for (const auto& n : names)
    if (std::none_of(all.begin(), all.end(), [&](const Feature& f) { return f.name == n; }))
      return "Features: no feature named '" + n + "'";
  return {};
}

// The body to pattern, and (Faces) the picked faces as full references, so a
// replay after the body changes finds the same faces.
void preparePattern(Inputs& in, const Document& doc) {
  defaultBody(in, doc);
  if (stringOr(in, "patternType", "Bodies") != "Faces") return;
  if (const auto b = doc.body(getString(in, "body"))) {
    try {
      in["faces"] = kernel::completeFaceReferences(b->shape, getString(in, "faces"));
    } catch (const kernel::KernelError& e) {
      throw CommandError(std::string("Faces: ") + e.what());
    }
  }
}

// The boss / pocket / hole the picked faces make, and whether it adds.
TopoDS_Shape facesTool(const Document& doc, const Inputs& in, bool& added) {
  const std::string name = bodyName(in, doc);
  const auto b = doc.body(name);
  if (!b) throw CommandError("Body: '" + name + "' does not exist");
  try {
    auto faces = kernel::resolveFaces(b->shape, getString(in, "faces"));
    if (in.count("faceChain") && getBool(in, "faceChain")) faces = kernel::tangentFaces(b->shape, faces);
    return kernel::faceFeature(b->shape, faces, added);
  } catch (const kernel::KernelError& e) {
    throw CommandError(e.what());
  }
}

// Faces: the feature they make, copied and joined to (or cut from) the body.
void patternFaces(Document& doc, const Inputs& in, const std::vector<CopyFn>& copies) {
  bool added = false;
  const TopoDS_Shape tool = facesTool(doc, in, added);
  const std::string name = bodyName(in, doc);
  TopoDS_Compound all;
  BRep_Builder bb;
  bb.MakeCompound(all);
  for (const auto& c : copies) bb.Add(all, c(tool));
  doc.noteTool(all, added ? "join" : "cut", name);
  storeBodies(doc, name,
              kernel::boolean(added ? kernel::BooleanOp::Join : kernel::BooleanOp::Cut, doc.body(name)->shape, all), false);
}

TopoDS_Shape differenceOrNull(const TopoDS_Shape& a, const TopoDS_Shape& b) {
  try {
    TopoDS_Shape d = kernel::boolean(kernel::BooleanOp::Cut, a, b);
    if (kernel::massProperties(d).volume > 1e-9) return d;
  } catch (const kernel::KernelError&) {   // nothing left: nothing added / removed
  }
  return {};
}

void patternFeatures(Document& doc, const Inputs& in, const std::vector<CopyFn>& copies, bool join) {
  for (const auto& name : splitNames(getString(in, "features"))) {
    std::optional<int> id;
    for (const auto& f : doc.features())
      if (f.name == name) id = f.id;
    const Document::FeatureEffect* effect = id ? doc.featureEffect(*id) : nullptr;
    if (!effect) throw CommandError("Features: '" + name + "' made no geometry to copy");
    const auto bodies = effect->bodies;   // copied: a replay may refill the cache
    const auto tools = effect->tools;
    if (!tools.empty()) {
      // The feature's own tools, moved to each copy and combined again (holes
      // that overlap earlier cuts are whole holes at every copy).
      for (const auto& t : tools) {
        if (t.op == "new") {
          // The body the feature made: copies join it or become new bodies (Result).
          std::string made;
          for (const auto& [name, change] : bodies)
            if (change.first.IsNull() && doc.body(name)) made = name;
          std::vector<TopoDS_Shape> shapes;
          for (const auto& c : copies) shapes.push_back(c(t.shape));
          if (made.empty())
            for (const auto& m : shapes) doc.addBody(doc.nextBodyName(), m);
          else
            placeCopies(doc, made, shapes, join);
          continue;
        }
        const std::string target = !t.target.empty() && doc.body(t.target) ? t.target : std::string();
        if (target.empty()) continue;
        const auto kind = t.op == "join" ? kernel::BooleanOp::Join
                        : t.op == "cut"  ? kernel::BooleanOp::Cut
                                         : kernel::BooleanOp::Intersect;
        // All copies in one boolean (one tool compound): faster, and one
        // consistent result where copies touch or overlap each other.
        TopoDS_Compound all;
        BRep_Builder bb;
        bb.MakeCompound(all);
        for (const auto& c : copies) bb.Add(all, c(t.shape));
        TopoDS_Shape cur = doc.body(target)->shape;
        if (kind == kernel::BooleanOp::Intersect) {
          for (const auto& c : copies) cur = kernel::boolean(kind, cur, c(t.shape));
        } else {
          try {
            cur = kernel::boolean(kind, cur, all);
          } catch (const kernel::KernelError&) {
            if (kind != kernel::BooleanOp::Cut) throw;   // copies that cut nothing are fine
          }
        }
        storeBodies(doc, target, cur, false);
      }
      continue;
    }
    for (const auto& [body, change] : bodies) {
      const auto& [before, after] = change;
      if (after.IsNull() || !doc.body(body)) continue;
      if (before.IsNull()) {   // the feature made a new body: copy it
        std::vector<TopoDS_Shape> made;
        for (const auto& c : copies) made.push_back(c(after));
        placeCopies(doc, body, made, join);
        continue;
      }
      const TopoDS_Shape added = differenceOrNull(after, before), removed = differenceOrNull(before, after);
      TopoDS_Shape cur = doc.body(body)->shape;
      for (const auto& c : copies) {
        if (!added.IsNull()) cur = kernel::boolean(kernel::BooleanOp::Join, cur, c(added));
        if (!removed.IsNull()) cur = kernel::boolean(kernel::BooleanOp::Cut, cur, c(removed));
      }
      doc.replaceBody(body, cur);
    }
  }
}

// Suppress (as the familiar pattern's instance checkboxes): copies left out
// by number ("2;5"); the original is 0, the copies count 1, 2 ... in the
// order the pattern makes them.
InputDef suppressInput() {
  return InputDef{.id = "suppress", .label = "Suppress", .tooltip = "Copies to leave out, by number (e.g. 2;5): 1 is "
                  "the first copy (a rectangular pattern counts along Direction 2 first).",
                  .type = InputType::String, .defaultValue = std::string{}, .optional = true};
}

// A whole component copied: every copy's bodies become a component of their
// own (the bodies as the component has them now, so one added later is
// copied on the next replay too).
void copyComponents(Document& doc, const std::string& body, const std::vector<CopyFn>& copies) {
  if (!doc.componentOfBody(body)) throw CommandError("Body: '" + body + "' is in no component");
  const auto names = withComponents(doc, {body});
  std::vector<TopoDS_Shape> shapes;
  for (const auto& n : names) shapes.push_back(doc.body(n)->shape);
  for (const auto& c : copies) {
    std::vector<std::pair<std::string, std::string>> made;
    for (size_t i = 0; i < names.size(); ++i) {
      const std::string copy = doc.nextBodyName();
      doc.addBody(copy, c(shapes[i]));
      made.push_back({names[i], copy});
    }
    groupCopies(doc, made);
  }
}

void runPattern(Document& doc, const Inputs& in, const std::vector<CopyFn>& all) {
  const bool join = getString(in, "result") == "Join";
  std::vector<CopyFn> copies;
  {
    std::vector<int> skip;
    if (in.count("suppress"))
      for (const auto& t : splitNames(getString(in, "suppress"))) {
        try {
          skip.push_back(std::stoi(t));
        } catch (const std::exception&) {
          throw CommandError("Suppress: '" + t + "' is not a copy's number");
        }
      }
    for (size_t i = 0; i < all.size(); ++i)
      if (std::find(skip.begin(), skip.end(), static_cast<int>(i) + 1) == skip.end()) copies.push_back(all[i]);
    if (copies.empty() && !all.empty()) throw CommandError("Suppress: every copy is left out");
  }
  try {
    if (stringOr(in, "patternType", "Bodies") == "Faces") {
      patternFaces(doc, in, copies);
      return;
    }
    if (stringOr(in, "patternType", "Bodies") == "Features") {
      patternFeatures(doc, in, copies, join);
      return;
    }
    if (stringOr(in, "patternType", "Bodies") == "Components") {
      copyComponents(doc, bodyName(in, doc), copies);
      return;
    }
    const std::string name = bodyName(in, doc);
    const TopoDS_Shape s = doc.body(name)->shape;
    std::vector<TopoDS_Shape> made;
    for (const auto& c : copies) made.push_back(c(s));
    placeCopies(doc, name, made, join);
  } catch (const kernel::KernelError& e) {
    throw CommandError(e.what());
  }
}

// Mirror: a body (new body or joined) or features (their tools reflected and
// applied again), across an origin or construction plane.
class Mirror final : public Command {
public:
  Mirror() {
    commonDef(def_, kCmdMirror, "Mirror", "Mirrors features or a body across a plane.", "mirror", "Create");
    InputDef type = choice("patternType", "Object Type", {"Bodies", "Features", "Faces", "Components"},
                           "Bodies: the whole body. Features: what the picked features made, mirrored onto the body. "
                           "Faces: the boss, pocket or hole the picked faces make. Components: the body's whole "
                           "component, mirrored into a component of its own.");
    InputDef feats = featuresInput();
    InputDef body = bodyInput();
    body.visibleWhen = "patternType=Bodies|Faces|Components";
    InputDef op = choice("operation", "Operation", {"New Body", "Join"}, "Join merges the mirror image with the original.");
    op.visibleWhen = "patternType=Bodies";
    def_.inputs = {type, feats, patternFacesInput(), patternFaceChainInput(), body, planeChoice("Mirror plane (origin plane, moved by Offset)."),
                   planeOffset(), op};
  }
  const CommandDef& def() const override { return def_; }
  std::string validate(const Inputs& in, CommandContext& ctx) const override { return checkPattern(in, docOf(ctx)); }
  void prepare(Inputs& in, CommandContext& ctx) const override { preparePattern(in, docOf(ctx)); }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    const gp_Ax3 f = planeOf(doc, in);
    const kernel::Vec3 o{f.Location().X(), f.Location().Y(), f.Location().Z()};
    const kernel::Vec3 n{f.Direction().X(), f.Direction().Y(), f.Direction().Z()};
    try {
      if (stringOr(in, "patternType", "Bodies") == "Features") {
        patternFeatures(doc, in, {[o, n](const TopoDS_Shape& s) { return kernel::mirrored(s, o, n); }}, true);
        return;
      }
      if (stringOr(in, "patternType", "Bodies") == "Faces") {
        patternFaces(doc, in, {[o, n](const TopoDS_Shape& s) { return kernel::mirrored(s, o, n); }});
        return;
      }
      if (stringOr(in, "patternType", "Bodies") == "Components") {
        copyComponents(doc, bodyName(in, doc), {[o, n](const TopoDS_Shape& s) { return kernel::mirrored(s, o, n); }});
        return;
      }
      const std::string name = bodyName(in, doc);
      const TopoDS_Shape s = doc.body(name)->shape;
      const TopoDS_Shape m = kernel::mirrored(s, o, n);
      if (getString(in, "operation") == "Join") storeBodies(doc, name, kernel::boolean(kernel::BooleanOp::Join, s, m), false);
      else doc.addBody(doc.nextBodyName(), m);
    } catch (const kernel::KernelError& e) {
      throw CommandError(e.what());
    }
  }

private:
  CommandDef def_;
};

class RectangularPattern final : public Command {
public:
  RectangularPattern() {
    commonDef(def_, kCmdRectPattern, "Rectangular Pattern",
              "Copies features or a body in rows and columns. Drag the arrows or type the distances.", "pattern-rect",
              "Create");
    auto count = [](const char* id, const char* label, std::int64_t v) {
      return InputDef{.id = id, .label = label, .tooltip = "Including the original.", .type = InputType::Integer,
                      .defaultValue = v, .unit = Unit::None, .min = 1.0, .max = 1000.0};
    };
    auto distance = [](const char* id, const char* label, double v) {
      return InputDef{.id = id, .label = label, .tooltip = "Extent: first to last copy. Spacing: between copies.",
                      .type = InputType::Real, .defaultValue = v, .unit = Unit::Millimeter};
    };
    auto direction = [](const char* id, const char* label, const char* v) {
      return InputDef{.id = id, .label = label, .tooltip = "A world axis or a construction axis.",
                      .type = InputType::Axis, .defaultValue = std::string(v)};
    };
    InputDef body = bodyInput();
    body.visibleWhen = "patternType=Bodies|Faces|Components";
    def_.inputs = {patternTypeInput(), featuresInput(), patternFacesInput(), patternFaceChainInput(), body,
                   direction("direction1", "Direction 1", "X"),
                   choice("distanceType", "Distance Type", {"Extent", "Spacing"},
                          "Extent: the distance covers all copies. Spacing: the distance between neighbours."),
                   count("quantity1", "Quantity", 3), distance("distance1", "Distance", 2.0),
                   direction("direction2", "Direction 2", "Y"), count("quantity2", "Quantity 2", 1),
                   distance("distance2", "Distance 2", 2.0),
                   choice("result", "Result", {"Join", "New Bodies"}, "Join: one body; New Bodies: separate copies.")};
    def_.inputs.push_back(suppressInput());
  }
  const CommandDef& def() const override { return def_; }
  std::string validate(const Inputs& in, CommandContext& ctx) const override { return checkPattern(in, docOf(ctx)); }
  void prepare(Inputs& in, CommandContext& ctx) const override { preparePattern(in, docOf(ctx)); }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    gp_Dir d1, d2;
    try {
      d1 = doc.axisFrame(getString(in, "direction1")).Direction();
      d2 = doc.axisFrame(getString(in, "direction2")).Direction();
    } catch (const DocumentError& e) {
      throw CommandError(std::string("Direction: ") + e.what());
    }
    const auto n1 = getInt(in, "quantity1"), n2 = getInt(in, "quantity2");
    if (n1 * n2 > 1000) throw CommandError("Quantity: at most 1000 copies in all (" + std::to_string(n1 * n2) + " asked)");
    double s1 = getReal(in, "distance1"), s2 = getReal(in, "distance2");
    if (stringOr(in, "distanceType", "Spacing") == "Extent") {
      s1 = n1 > 1 ? s1 / static_cast<double>(n1 - 1) : 0;
      s2 = n2 > 1 ? s2 / static_cast<double>(n2 - 1) : 0;
    }
    std::vector<CopyFn> copies;
    for (std::int64_t i = 0; i < n1; ++i)
      for (std::int64_t j = 0; j < n2; ++j) {
        if (i == 0 && j == 0) continue;
        const gp_Vec v = gp_Vec(d1) * (s1 * static_cast<double>(i)) + gp_Vec(d2) * (s2 * static_cast<double>(j));
        const kernel::Vec3 off{v.X(), v.Y(), v.Z()};
        copies.push_back([off](const TopoDS_Shape& s) { return kernel::moved(s, off, {}, {0, 0, 1}, 0); });
      }
    runPattern(doc, in, copies);
  }

private:
  CommandDef def_;
};

class CircularPattern final : public Command {
public:
  CircularPattern() {
    commonDef(def_, kCmdCircPattern, "Circular Pattern", "Copies features or a body around a world or construction axis.",
              "pattern-circ", "Create");
    InputDef body = bodyInput();
    body.visibleWhen = "patternType=Bodies|Faces|Components";
    def_.inputs = {patternTypeInput(), featuresInput(), patternFacesInput(), patternFaceChainInput(), body,
                   InputDef{.id = "axis", .label = "Axis", .tooltip = "A world axis (through the origin) or a construction axis.",
                            .type = InputType::Axis, .defaultValue = std::string("Z")},
                   InputDef{.id = "quantity", .label = "Quantity", .tooltip = "Including the original.",
                            .type = InputType::Integer, .defaultValue = std::int64_t{6}, .unit = Unit::None,
                            .min = 2.0, .max = 1000.0},
                   InputDef{.id = "angle", .label = "Total Angle", .tooltip = "360 deg: evenly around.",
                            .type = InputType::Real, .defaultValue = 2 * 3.14159265358979323846, .unit = Unit::Degree},
                   choice("result", "Result", {"Join", "New Bodies"}, {})};
    def_.inputs.push_back(suppressInput());
  }
  const CommandDef& def() const override { return def_; }
  std::string validate(const Inputs& in, CommandContext& ctx) const override { return checkPattern(in, docOf(ctx)); }
  void prepare(Inputs& in, CommandContext& ctx) const override { preparePattern(in, docOf(ctx)); }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    const auto n = getInt(in, "quantity");
    const double total = getReal(in, "angle");
    const bool full = std::abs(std::abs(total) - 2 * 3.14159265358979323846) < 1e-9;
    const double step =
        full ? total / static_cast<double>(n) : total / static_cast<double>(std::max<std::int64_t>(n - 1, 1));
    gp_Ax1 ax;
    try {
      ax = doc.axisFrame(getString(in, "axis"));
    } catch (const DocumentError& e) {
      throw CommandError(std::string("Axis: ") + e.what());
    }
    const kernel::Vec3 pivot{ax.Location().X(), ax.Location().Y(), ax.Location().Z()};
    const kernel::Vec3 dir{ax.Direction().X(), ax.Direction().Y(), ax.Direction().Z()};
    std::vector<CopyFn> copies;
    for (std::int64_t i = 1; i < n; ++i) {
      const double a = step * static_cast<double>(i);
      copies.push_back([pivot, dir, a](const TopoDS_Shape& s) { return kernel::moved(s, {}, pivot, dir, a); });
    }
    runPattern(doc, in, copies);
  }

private:
  CommandDef def_;
};

// Pattern on Path: copies along the open curves of a sketch, by arc length.
// The pattern runs from the path end nearest the patterned geometry.
// Orientation Identical moves the copies only; Path Direction also turns them
// with the path's tangent (in the path's plane).
class PathPattern final : public Command {
public:
  PathPattern() {
    commonDef(def_, kCmdPathPattern, "Pattern on Path",
              "Copies features or a body along a sketch path (its open curves), measured along the path.",
              "pattern-path", "Create");
    InputDef body = bodyInput();
    body.visibleWhen = "patternType=Bodies|Faces|Components";
    def_.inputs = {patternTypeInput(), featuresInput(), patternFacesInput(), patternFaceChainInput(), body,
                   InputDef{.id = "path", .label = "Path", .tooltip = "A sketch whose open curves form the path.",
                            .type = InputType::Sketch, .defaultValue = std::string{}},
                   InputDef{.id = "quantity", .label = "Quantity", .tooltip = "Including the original.",
                            .type = InputType::Integer, .defaultValue = std::int64_t{3}, .unit = Unit::None,
                            .min = 2.0, .max = 1000.0},
                   choice("distanceType", "Distance Type", {"Spacing", "Extent"},
                          "Spacing: along the path between neighbours. Extent: from the first copy to the last."),
                   InputDef{.id = "distance", .label = "Distance", .tooltip = "Measured along the path.",
                            .type = InputType::Real, .defaultValue = 1.0, .unit = Unit::Millimeter, .min = 0.0,
                            .minExclusive = true},
                   choice("orientation", "Orientation", {"Identical", "Path Direction"},
                          "Identical: copies keep their direction. Path Direction: they turn with the path."),
                   choice("result", "Result", {"Join", "New Bodies"}, {})};
    def_.inputs.push_back(suppressInput());
  }
  const CommandDef& def() const override { return def_; }
  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    if (getString(in, "path").empty()) return "Path: choose the sketch with the path";
    return checkPattern(in, docOf(ctx));
  }
  void prepare(Inputs& in, CommandContext& ctx) const override { preparePattern(in, docOf(ctx)); }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    const auto rec = doc.sketch(getString(in, "path"));
    if (!rec) throw CommandError("Path: no sketch named '" + getString(in, "path") + "'");
    const gp_Ax3 frame = doc.planeFrame(rec->plane, rec->offset);
    const sketch::Sketch sk = sketch::Sketch::fromJson(rec->data);
    // The open curves of the sketch, chained into wires; the longest is the path.
    const auto chains = openChains(sk, frame);
    if (chains.empty()) throw CommandError("Path: the sketch has no open curve to follow");
    TopoDS_Wire path;
    double length = -1;
    for (const TopoDS_Wire& w : chains) {
      GProp_GProps g;
      BRepGProp::LinearProperties(w, g);
      if (g.Mass() > length) {
        length = g.Mass();
        path = w;
      }
    }
    BRepAdaptor_CompCurve curve(path);
    const double u0 = curve.FirstParameter(), u1 = curve.LastParameter();
    // Run from the end nearest what is patterned.
    const gp_Pnt ref = patternReference(doc, in);
    const bool reversed = curve.Value(u1).Distance(ref) < curve.Value(u0).Distance(ref);
    const auto n = getInt(in, "quantity");
    double step = getReal(in, "distance");
    if (getString(in, "distanceType") == "Extent") step = n > 1 ? step / static_cast<double>(n - 1) : 0;
    // A last copy within a rounding error of the end sits on the end.
    if (step * static_cast<double>(n - 1) > length * (1 + 1e-5) + 1e-7)
      throw CommandError("Distance: the copies run past the end of the path");
    auto at = [&](double s, gp_Pnt& p, gp_Vec& t) {
      s = std::min(s, length);
      const double along = reversed ? length - s : s;
      GCPnts_AbscissaPoint ap(curve, along, u0);
      if (!ap.IsDone()) throw CommandError("Path: could not measure along the path");
      curve.D1(ap.Parameter(), p, t);
      if (reversed) t.Reverse();
    };
    gp_Pnt p0;
    gp_Vec t0;
    at(0, p0, t0);
    const bool turn = getString(in, "orientation") == "Path Direction";
    std::vector<CopyFn> copies;
    for (std::int64_t k = 1; k < n; ++k) {
      gp_Pnt pk;
      gp_Vec tk;
      at(step * static_cast<double>(k), pk, tk);
      gp_Trsf tr;
      tr.SetTranslation(gp_Vec(p0, pk));
      if (turn && t0.Magnitude() > 1e-12 && tk.Magnitude() > 1e-12) {
        const gp_Dir nrm = frame.Direction();
        const double ang = gp_Vec(t0).AngleWithRef(tk, gp_Vec(nrm));
        gp_Trsf rot;
        rot.SetRotation(gp_Ax1(pk, nrm), ang);
        tr = rot * tr;
      }
      copies.push_back([tr](const TopoDS_Shape& s) { return BRepBuilderAPI_Transform(s, tr, true).Shape(); });
    }
    runPattern(doc, in, copies);
  }

private:
  // Where the patterned geometry is: the centre of the first feature's tool
  // (or of what it changed), else of the body.
  static gp_Pnt patternReference(Document& doc, const Inputs& in) {
    auto centre = [](const TopoDS_Shape& s) {
      GProp_GProps g;
      BRepGProp::VolumeProperties(s, g);
      return g.CentreOfMass();
    };
    if (stringOr(in, "patternType", "Bodies") == "Features") {
      const auto names = splitNames(getString(in, "features"));
      if (!names.empty())
        for (const auto& f : doc.features())
          if (f.name == names.front())
            if (const auto* e = doc.featureEffect(f.id)) {
              if (!e->tools.empty()) return centre(e->tools.front().shape);
              for (const auto& [b, change] : e->bodies)
                if (!change.second.IsNull()) return centre(change.second);
            }
    }
    if (stringOr(in, "patternType", "Bodies") == "Faces") {
      bool added = false;
      return centre(facesTool(doc, in, added));
    }
    const std::string name = bodyName(in, doc);
    if (const auto b = doc.body(name)) return centre(b->shape);
    return gp_Pnt(0, 0, 0);
  }
  CommandDef def_;
};

// ---------------------------------------------------------------------------
// Construct: named construction planes.
class ConstructPlane final : public Command {
public:
  enum class Kind { Offset, Angle, Mid };
  explicit ConstructPlane(Kind kind) : kind_(kind) {
    const char* id = kind == Kind::Offset ? kCmdOffsetPlane : kind == Kind::Angle ? kCmdPlaneAtAngle : kCmdMidplane;
    const char* name = kind == Kind::Offset ? "Offset Plane" : kind == Kind::Angle ? "Plane at Angle" : "Midplane";
    const char* tip = kind == Kind::Offset ? "A plane parallel to another, at a distance."
                    : kind == Kind::Angle  ? "A plane turned about an axis of another plane."
                                           : "The plane halfway between two parallel planes.";
    commonDef(def_, id, name, tip, kind == Kind::Offset ? "plane" : kind == Kind::Angle ? "plane-angle" : "plane-mid",
              "Construct");
    def_.nameInput = "name";
    def_.inputs = {{.id = "name", .label = "Name", .tooltip = "Empty: Plane<n>.", .type = InputType::String,
                    .defaultValue = std::string{}, .optional = true},
                   planeChoice("Plane to start from.")};
    if (kind == Kind::Offset)
      def_.inputs.push_back({.id = "distance", .label = "Distance", .tooltip = {}, .type = InputType::Real,
                             .defaultValue = 1.0, .unit = Unit::Millimeter});
    if (kind == Kind::Angle) {
      // About an edge the plane starts on a face beside it: no plane to pick
      // (and the click goes to the edge).
      def_.inputs.back().visibleWhen = "axis=Plane X axis|Plane Y axis";
      def_.inputs.push_back(choice("axis", "Axis", {"Plane X axis", "Plane Y axis", "Edge or axis"},
                                   "What to turn about: an axis of the plane, or a straight edge or axis clicked in "
                                   "the canvas (the new plane goes through it)."));
      def_.inputs.push_back({.id = "line", .label = "Edge", .tooltip = "A straight body edge, a construction axis or X / Y / Z.",
                             .type = InputType::Axis, .defaultValue = std::string("X"), .visibleWhen = "axis=Edge or axis"});
      def_.inputs.push_back({.id = "angle", .label = "Angle", .tooltip = {}, .type = InputType::Real,
                             .defaultValue = 0.7853981633974483, .unit = Unit::Degree});
    }
    if (kind == Kind::Mid) def_.inputs.push_back(planeChoice("Second plane (parallel to the first).", "plane2", "Plane 2"));
  }
  const CommandDef& def() const override { return def_; }

  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    try {
      (void)frame(docOf(ctx), in);
    } catch (const std::exception& e) {
      return e.what();
    }
    return {};
  }
  void prepare(Inputs& in, CommandContext& ctx) const override {
    if (getString(in, "name").empty()) in["name"] = docOf(ctx).nextPlaneName();
    completeFacePlanes(in, docOf(ctx));
    // A clicked edge: its signature, so the plane finds it again on replay.
    if (in.count("line"))
      if (const std::string spec = getString(in, "line"); spec.rfind("edge:", 0) == 0)
        if (const auto bar = spec.find('|'); bar != std::string::npos)
          if (const auto b = docOf(ctx).body(spec.substr(5, bar - 5))) try {
              in["line"] = spec.substr(0, bar + 1) + kernel::completeEdgeReferences(b->shape, spec.substr(bar + 1));
            } catch (const kernel::KernelError& e) {
              throw CommandError(std::string("Edge: ") + e.what());
            }
  }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    std::string name = getString(in, "name");
    if (name.empty()) name = doc.nextPlaneName();
    doc.setPlane({name, sketch::customPlaneSpec(frame(doc, in))});
  }

private:
  gp_Ax3 frame(const Document& doc, const Inputs& in) const {
    const bool aboutLine = kind_ == Kind::Angle && getString(in, "axis") == "Edge or axis";
    gp_Ax3 f = aboutLine ? startAtLine(doc, getString(in, "line")) : planeOf(doc, in);
    if (kind_ == Kind::Offset) {
      f.Translate(gp_Vec(f.Direction()) * getReal(in, "distance"));
    } else if (kind_ == Kind::Angle && getString(in, "axis") == "Edge or axis") {
      // Through the line: it starts square to the plane's normal as far as the
      // line allows (on a face along one of its edges: the face itself), then
      // turns about the line.
      gp_Ax1 line;
      try {
        line = doc.axisFrame(getString(in, "line"));
      } catch (const DocumentError& e) {
        throw CommandError(std::string("Edge: ") + e.what());
      }
      const gp_Vec d(line.Direction());
      gp_Vec n(f.Direction());
      n -= d * n.Dot(d);
      if (n.Magnitude() < 1e-6) {   // the line runs along the plane's normal: start from its X axis
        n = gp_Vec(f.XDirection());
        n -= d * n.Dot(d);
        if (n.Magnitude() < 1e-6) n = gp_Vec(f.YDirection()) - d * gp_Vec(f.YDirection()).Dot(d);
      }
      f = gp_Ax3(line.Location(), gp_Dir(n), line.Direction());
      f.Rotate(line, getReal(in, "angle"));
    } else if (kind_ == Kind::Angle) {
      const gp_Dir axis = getString(in, "axis") == "Plane Y axis" ? f.YDirection() : f.XDirection();
      f.Rotate(gp_Ax1(f.Location(), axis), getReal(in, "angle"));
    } else {
      const gp_Ax3 g = planeOf(doc, in, "plane2");
      if (!f.Direction().IsParallel(g.Direction(), 1e-6)) throw CommandError("Plane 2: must be parallel to the first plane");
      const double d = gp_Vec(f.Location(), g.Location()).Dot(gp_Vec(f.Direction()));
      f.Translate(gp_Vec(f.Direction()) * (d / 2));
    }
    return f;
  }
  // Where a plane about a line starts: a body edge's first flat face beside
  // it (the plane then lies on that face at 0 degrees); otherwise the ground.
  static gp_Ax3 startAtLine(const Document& doc, const std::string& spec) {
    if (spec.rfind("edge:", 0) == 0)
      if (const auto bar = spec.find('|'); bar != std::string::npos)
        if (const auto b = doc.body(spec.substr(5, bar - 5))) try {
            const auto edges = kernel::resolveEdges(b->shape, spec.substr(bar + 1));
            if (!edges.empty())
              for (TopExp_Explorer fx(b->shape, TopAbs_FACE); fx.More(); fx.Next()) {
                bool has = false;
                for (TopExp_Explorer ex(fx.Current(), TopAbs_EDGE); ex.More() && !has; ex.Next())
                  has = ex.Current().IsSame(edges.front());
                if (!has) continue;
                const TopoDS_Face face = TopoDS::Face(fx.Current());
                BRepAdaptor_Surface surf(face, true);
                if (surf.GetType() != GeomAbs_Plane) continue;
                gp_Ax3 frame = surf.Plane().Position();
                if (face.Orientation() == TopAbs_REVERSED)
                  frame = gp_Ax3(frame.Location(), frame.Direction().Reversed(), frame.XDirection());
                return frame;
              }
          } catch (const kernel::KernelError&) {
          }
    return gp_Ax3();
  }
  Kind kind_;
  CommandDef def_;
};

// Plane Along Path, as in the familiar Construct menu: a plane square to a
// path (body edges clicked in the canvas, else a sketch's open curves) at a
// point along it: a proportion of its length (0 at its start, 1 at its end)
// or a distance along it.
class PlaneAlongPath final : public Command {
public:
  explicit PlaneAlongPath(bool point = false) : point_(point) {
    if (point)
      commonDef(def_, kCmdPointAlongPath, "Point Along Path", "A point on a path, a distance along it: click edges, "
                "or use a sketch's open curves.", "point", "Construct");
    else
      commonDef(def_, kCmdPlaneAlongPath, "Plane Along Path", "A plane square to a path, at a point along it: click "
                "edges, or use a sketch's open curves.", "plane-path", "Construct");
    def_.nameInput = "name";
    def_.inputs = {
        {.id = "name", .label = "Name", .tooltip = point ? "Empty: Point<n>." : "Empty: Plane<n>.",
         .type = InputType::String, .defaultValue = std::string{}, .optional = true},
        bodyInput(),
        {.id = "edges", .label = "Path", .tooltip = "Click the path's edges in the canvas (else the sketch's curves).",
         .type = InputType::Edges, .defaultValue = std::string{}, .optional = true},
        {.id = "sketch", .label = "Sketch", .tooltip = "Its open curves form the path when no edge is clicked.",
         .type = InputType::Sketch, .defaultValue = std::string{}, .optional = true},
        choice("distanceType", "Distance Type", {"Proportional", "Physical"},
               "Proportional: 0 at the path's start, 1 at its end. Physical: a length along it."),
        {.id = "proportion", .label = "Distance", .tooltip = "0 to 1 along the path.", .type = InputType::Real,
         .defaultValue = 0.5, .unit = Unit::None, .min = 0.0, .max = 1.0, .visibleWhen = "distanceType=Proportional"},
        {.id = "length", .label = "Distance", .tooltip = "Along the path from its start.", .type = InputType::Real,
         .defaultValue = 1.0, .unit = Unit::Millimeter, .min = 0.0, .visibleWhen = "distanceType=Physical"}};
  }
  const CommandDef& def() const override { return def_; }
  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    try {
      (void)frame(docOf(ctx), in);
    } catch (const std::exception& e) {
      return e.what();
    }
    return {};
  }
  void prepare(Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    if (getString(in, "name").empty()) in["name"] = point_ ? doc.nextPointName() : doc.nextPlaneName();
    if (getString(in, "edges").empty()) {
      if (getString(in, "sketch").empty())
        if (auto rec = sketchFor(doc, "")) in["sketch"] = rec->name;
      return;
    }
    defaultBody(in, doc);
    if (const auto b = doc.body(getString(in, "body"))) {
      try {
        in["edges"] = kernel::completeEdgeReferences(b->shape, getString(in, "edges"));
      } catch (const kernel::KernelError& e) {
        throw CommandError(std::string("Path: ") + e.what());
      }
    }
  }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    std::string name = getString(in, "name");
    if (point_) {
      if (name.empty()) name = doc.nextPointName();
      doc.setPoint({name, frame(doc, in).Location()});
      return;
    }
    if (name.empty()) name = doc.nextPlaneName();
    doc.setPlane({name, sketch::customPlaneSpec(frame(doc, in))});
  }

private:
  gp_Ax3 frame(const Document& doc, const Inputs& in) const {
    TopoDS_Wire path;
    if (!getString(in, "edges").empty()) {
      const std::string bn = getString(in, "body").empty() && !doc.bodies().empty() ? doc.bodies().back().name : getString(in, "body");
      const auto b = doc.body(bn);
      if (!b) throw CommandError("Path: body '" + bn + "' does not exist");
      std::vector<TopoDS_Shape> edges;
      try {
        edges = kernel::resolveEdges(b->shape, getString(in, "edges"));
      } catch (const kernel::KernelError& e) {
        throw CommandError(std::string("Path: ") + e.what());
      }
      Handle(TopTools_HSequenceOfShape) seq = new TopTools_HSequenceOfShape;
      for (const auto& e : edges) seq->Append(e);
      Handle(TopTools_HSequenceOfShape) wires;
      ShapeAnalysis_FreeBounds::ConnectEdgesToWires(seq, 1e-6, false, wires);
      if (wires->Length() != 1) throw CommandError("Path: the clicked edges must join end to end");
      path = TopoDS::Wire(wires->Value(1));
    } else {
      const auto rec = sketchFor(doc, getString(in, "sketch"));
      if (!rec) throw CommandError("Path: click edges, or make a sketch with an open curve");
      const gp_Ax3 sf = doc.planeFrame(rec->plane, rec->offset);
      const auto chains = openChains(sketch::Sketch::fromJson(rec->data), sf);
      if (chains.empty()) throw CommandError("Path: " + rec->name + " has no open curve to follow");
      double best = -1;
      for (const auto& w : chains) {
        GProp_GProps g;
        BRepGProp::LinearProperties(w, g);
        if (g.Mass() > best) best = g.Mass(), path = w;
      }
    }
    BRepAdaptor_CompCurve curve(path);
    const double u0 = curve.FirstParameter();
    GProp_GProps g;
    BRepGProp::LinearProperties(path, g);
    const double length = g.Mass();
    const bool physical = in.count("distanceType") && getString(in, "distanceType") == "Physical";
    const double along = physical ? getReal(in, "length") : getReal(in, "proportion") * length;
    if (along > length * (1 + 1e-9) + 1e-9) throw CommandError("Distance: past the end of the path");
    GCPnts_AbscissaPoint ap(curve, std::min(along, length), u0);
    if (!ap.IsDone()) throw CommandError("Path: could not measure along it");
    gp_Pnt p;
    gp_Vec t, n2;
    curve.D2(ap.Parameter(), p, t, n2);
    if (t.Magnitude() < 1e-12) throw CommandError("Path: it has no direction there");
    const gp_Dir z(t);
    // The plane's X: towards the curve's bend where it bends, else any square direction.
    gp_Vec x = n2 - gp_Vec(z) * n2.Dot(gp_Vec(z));
    if (x.Magnitude() < 1e-9) x = gp_Vec(z).Crossed(std::abs(z.Z()) < 0.9 ? gp_Vec(0, 0, 1) : gp_Vec(1, 0, 0));
    return gp_Ax3(p, z, gp_Dir(x));
  }
  bool point_;
  CommandDef def_;
};

// ---------------------------------------------------------------------------
// Construct: axes and points, from body geometry or planes.

class ConstructAxisPoint final : public Command {
public:
  enum class Kind { AxisCylinder, AxisEdge, AxisTwoPoints, AxisTwoPlanes, PointVertex, PointTwoEdges, PointThreePlanes,
                    PointCenter, PointEdgePlane, PlaneThreePoints, PlaneTangent, PlaneTwoEdges, PlaneFacePoint,
                    AxisNormalAtPoint };
  explicit ConstructAxisPoint(Kind kind) : kind_(kind) {
    struct Info {
      const char *id, *name, *tip, *icon;
    };
    static const Info infos[] = {
        {kCmdAxisCylinder, "Axis Through Cylinder/Cone/Torus", "The axis of a round face.", "axis"},
        {kCmdAxisEdge, "Axis Through Edge", "Along a straight edge, or through the centre of a circular edge.", "axis"},
        {kCmdAxisTwoPoints, "Axis Through Two Points", "Through two vertices.", "axis"},
        {kCmdAxisTwoPlanes, "Axis Through Two Planes", "Where two planes meet.", "axis"},
        {kCmdPointVertex, "Point at Vertex", "At a vertex of a body.", "point"},
        {kCmdPointTwoEdges, "Point Through Two Edges", "Where two edges (or their lines) cross.", "point"},
        {kCmdPointThreePlanes, "Point Through Three Planes", "Where three planes meet.", "point"},
        {kCmdPointCenter, "Point at Center of Circle/Sphere/Torus", "The centre of a circular edge or a round face.", "point"},
        {kCmdPointEdgePlane, "Point at Edge and Plane", "Where an edge (extended if straight) crosses a plane.", "point"},
        {kCmdPlaneThreePoints, "Plane Through Three Points", "Through three vertices.", "plane"},
        {kCmdPlaneTangent, "Tangent Plane",
         "Tangent to a cylindrical or conical face, turned round it by an angle from a reference plane's direction.", "plane"},
        {kCmdPlaneTwoEdges, "Plane Through Two Edges", "Through two straight edges that lie in one plane.", "plane"},
        {kCmdPlaneFacePoint, "Plane Tangent to Face at Point", "Touches a face where a vertex on it is.", "plane"},
        {kCmdAxisNormalAtPoint, "Axis Perpendicular at Point", "Through a vertex, square to the face it is on.", "axis"},
    };
    const Info& info = infos[static_cast<int>(kind)];
    commonDef(def_, info.id, info.name, info.tip, info.icon, "Construct");
    def_.nameInput = "name";
    def_.inputs = {{.id = "name", .label = "Name",
                    .tooltip = isAxis() ? "Empty: Axis<n>." : isPlane() ? "Empty: Plane<n>." : "Empty: Point<n>.",
                    .type = InputType::String, .defaultValue = std::string{}, .optional = true}};
    auto edges = [] {
      return InputDef{.id = "edges", .label = "Edges", .tooltip = "Click edges in the canvas.", .type = InputType::Edges,
                      .defaultValue = std::string{}, .optional = true};
    };
    auto faces = [] {
      return InputDef{.id = "faces", .label = "Face", .tooltip = "Click a face in the canvas.", .type = InputType::Faces,
                      .defaultValue = std::string{}, .optional = true};
    };
    auto vertices = [] {
      return InputDef{.id = "vertices", .label = "Vertices", .tooltip = "Click vertices in the canvas.",
                      .type = InputType::Vertices, .defaultValue = std::string{}};
    };
    switch (kind) {
      case Kind::AxisCylinder: def_.inputs.insert(def_.inputs.end(), {bodyInput(), faces()}); break;
      case Kind::AxisEdge:
      case Kind::PointTwoEdges: def_.inputs.insert(def_.inputs.end(), {bodyInput(), edges()}); break;
      case Kind::AxisTwoPoints:
      case Kind::PlaneThreePoints:
      case Kind::PointVertex: def_.inputs.insert(def_.inputs.end(), {bodyInput(), vertices()}); break;
      case Kind::PlaneTwoEdges: def_.inputs.insert(def_.inputs.end(), {bodyInput(), edges()}); break;
      case Kind::PlaneFacePoint:
      case Kind::AxisNormalAtPoint: {
        // A vertex on the face, or (none) the spot where the face was clicked.
        InputDef v = vertices();
        v.optional = true;
        v.tooltip = "A vertex on the face; none: where the face was clicked.";
        def_.inputs.insert(def_.inputs.end(),
                           {bodyInput(), faces(), v,
                            {.id = "at", .label = "At", .tooltip = "x,y,z (cm): where on the face (set by the click).",
                             .type = InputType::String, .defaultValue = std::string{}, .optional = true,
                             .visibleWhen = "at=-"}});
        break;
      }
      case Kind::PlaneTangent:
        def_.inputs.insert(def_.inputs.end(),
                           {bodyInput(), faces(), planeChoice("Reference: the plane's normal sets where angle 0 is."),
                            InputDef{.id = "angle", .label = "Angle", .tooltip = "Round the face from the reference.",
                                     .type = InputType::Real, .defaultValue = 0.0, .unit = Unit::Degree}});
        break;
      case Kind::PointCenter: def_.inputs.insert(def_.inputs.end(), {bodyInput(), edges(), faces()}); break;
      case Kind::PointEdgePlane:
        def_.inputs.insert(def_.inputs.end(), {bodyInput(), edges(), planeChoice("The plane the edge crosses.")});
        break;
      case Kind::AxisTwoPlanes:
        def_.inputs.insert(def_.inputs.end(), {planeChoice("First plane."), planeChoice("Second plane.", "plane2", "Plane 2")});
        def_.inputs.back().defaultValue = std::string("XZ");
        break;
      case Kind::PointThreePlanes:
        def_.inputs.insert(def_.inputs.end(), {planeChoice("First plane."), planeChoice("Second plane.", "plane2", "Plane 2"),
                                               planeChoice("Third plane.", "plane3", "Plane 3")});
        def_.inputs[2].defaultValue = std::string("XZ");
        def_.inputs[3].defaultValue = std::string("YZ");
        break;
    }
  }
  const CommandDef& def() const override { return def_; }

  bool isAxis() const { return kind_ <= Kind::AxisTwoPlanes || kind_ == Kind::AxisNormalAtPoint; }
  bool isPlane() const {
    return kind_ == Kind::PlaneThreePoints || kind_ == Kind::PlaneTangent || kind_ == Kind::PlaneTwoEdges ||
           kind_ == Kind::PlaneFacePoint;
  }
  bool usesBody() const { return kind_ != Kind::AxisTwoPlanes && kind_ != Kind::PointThreePlanes; }

  // Picks that are all construction points need no body.
  static bool onlyPoints(const Inputs& in) {
    if (!in.count("vertices") || (in.count("faces") && !getString(in, "faces").empty())) return false;
    const auto items = splitNames(getString(in, "vertices"));
    return !items.empty() && std::all_of(items.begin(), items.end(), [](const std::string& i) { return i.rfind("point:", 0) == 0; });
  }
  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    if (usesBody() && !onlyPoints(in))
      if (auto err = checkBody(in, docOf(ctx)); !err.empty()) return err;
    try {
      if (isAxis()) (void)axisOf(docOf(ctx), in);
      else if (isPlane()) (void)planeFrameOf(docOf(ctx), in);
      else (void)pointOf(docOf(ctx), in);
    } catch (const std::exception& e) {
      return e.what();
    }
    return {};
  }
  void prepare(Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    if (getString(in, "name").empty())
      in["name"] = isAxis() ? doc.nextAxisName() : isPlane() ? doc.nextPlaneName() : doc.nextPointName();
    completeFacePlanes(in, doc);
    if (!usesBody()) return;
    defaultBody(in, doc);
    if (const auto b = doc.body(getString(in, "body"))) {
      try {
        if (in.count("edges") && !getString(in, "edges").empty())
          in["edges"] = kernel::completeEdgeReferences(b->shape, getString(in, "edges"));
        if (in.count("faces") && !getString(in, "faces").empty())
          in["faces"] = kernel::completeFaceReferences(b->shape, getString(in, "faces"));
      } catch (const kernel::KernelError& e) {
        throw CommandError(e.what());
      }
    }
  }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    std::string name = getString(in, "name");
    if (isAxis()) {
      if (name.empty()) name = doc.nextAxisName();
      doc.setAxis({name, axisOf(doc, in)});
    } else if (isPlane()) {
      if (name.empty()) name = doc.nextPlaneName();
      doc.setPlane({name, sketch::customPlaneSpec(planeFrameOf(doc, in))});
    } else {
      if (name.empty()) name = doc.nextPointName();
      doc.setPoint({name, pointOf(doc, in)});
    }
  }

private:
  TopoDS_Shape body(const Document& doc, const Inputs& in) const { return doc.body(bodyName(in, doc))->shape; }
  std::vector<TopoDS_Shape> edgesOf(const Document& doc, const Inputs& in, size_t want) const {
    const std::string refs = in.count("edges") ? getString(in, "edges") : std::string();
    if (refs.empty()) throw CommandError(want == 1 ? "Edges: click an edge" : "Edges: click two edges");
    std::vector<TopoDS_Shape> e;
    try {
      e = kernel::resolveEdges(body(doc, in), refs);
    } catch (const kernel::KernelError& err) {
      throw CommandError(std::string("Edges: ") + err.what());
    }
    if (e.size() < want) throw CommandError(want == 1 ? "Edges: click an edge" : "Edges: click two edges");
    return e;
  }
  std::vector<gp_Pnt> verticesOf(const Document& doc, const Inputs& in, size_t want) const {
    // Body vertices, and construction points ("point:Point1"), in pick order.
    std::vector<gp_Pnt> out;
    try {
      for (const auto& item : splitNames(getString(in, "vertices"))) {
        if (item.rfind("point:", 0) == 0) {
          const auto p = doc.point(item.substr(6));
          if (!p) throw CommandError("Vertices: no construction point named '" + item.substr(6) + "'");
          out.push_back(p->point);
          continue;
        }
        for (const auto& v : kernel::resolveVertices(body(doc, in), item)) out.push_back(BRep_Tool::Pnt(TopoDS::Vertex(v)));
      }
    } catch (const kernel::KernelError& err) {
      throw CommandError(std::string("Vertices: ") + err.what());
    }
    if (out.size() < want)
      throw CommandError(want == 1 ? "Vertices: click a vertex"
                         : want == 2 ? "Vertices: click two vertices" : "Vertices: click three vertices");
    return out;
  }
  static gp_Pln plane(const Document& doc, const Inputs& in, const char* id) {
    return gp_Pln(planeOf(doc, in, id, "-"));
  }
  // Moves an axis's origin to the point on it nearest `near` (for display).
  static gp_Ax1 centred(const gp_Ax1& a, const gp_Pnt& near) {
    const gp_Vec v(a.Location(), near);
    return gp_Ax1(a.Location().Translated(gp_Vec(a.Direction()) * v.Dot(gp_Vec(a.Direction()))), a.Direction());
  }

  gp_Ax1 axisOf(const Document& doc, const Inputs& in) const {
    switch (kind_) {
      case Kind::AxisCylinder: {
        const std::string refs = getString(in, "faces");
        if (refs.empty()) throw CommandError("Face: click a cylindrical, conical or toroidal face");
        TopoDS_Shape f;
        try {
          f = kernel::resolveFaces(body(doc, in), refs).front();
        } catch (const kernel::KernelError& err) {
          throw CommandError(std::string("Face: ") + err.what());
        }
        BRepAdaptor_Surface s(TopoDS::Face(f), true);
        GProp_GProps g;
        BRepGProp::SurfaceProperties(f, g);
        switch (s.GetType()) {
          case GeomAbs_Cylinder: return centred(s.Cylinder().Axis(), g.CentreOfMass());
          case GeomAbs_Cone: return centred(s.Cone().Axis(), g.CentreOfMass());
          case GeomAbs_Torus: return s.Torus().Axis();
          case GeomAbs_SurfaceOfRevolution: return centred(s.AxeOfRevolution(), g.CentreOfMass());
          default: throw CommandError("Face: pick a cylindrical, conical or toroidal face");
        }
      }
      case Kind::AxisNormalAtPoint: {
        const auto [p, n] = faceNormalAt(doc, in);
        return gp_Ax1(p, n);
      }
      case Kind::AxisEdge: {
        BRepAdaptor_Curve c(TopoDS::Edge(edgesOf(doc, in, 1).front()));
        const gp_Pnt mid = c.Value((c.FirstParameter() + c.LastParameter()) / 2);
        if (c.GetType() == GeomAbs_Line) return centred(c.Line().Position(), mid);
        if (c.GetType() == GeomAbs_Circle) return c.Circle().Axis();
        throw CommandError("Edges: pick a straight or circular edge");
      }
      case Kind::AxisTwoPoints: {
        const auto p = verticesOf(doc, in, 2);
        if (p[0].Distance(p[1]) < 1e-9) throw CommandError("Vertices: pick two different vertices");
        return gp_Ax1(p[0], gp_Dir(gp_Vec(p[0], p[1])));
      }
      case Kind::AxisTwoPlanes: {
        const gp_Pln a = plane(doc, in, "plane"), b = plane(doc, in, "plane2");
        const gp_Vec n1(a.Axis().Direction()), n2(b.Axis().Direction());
        const gp_Vec u = n1.Crossed(n2);
        if (u.SquareMagnitude() < 1e-12) throw CommandError("Plane 2: the planes are parallel");
        const double d1 = n1.Dot(gp_Vec(a.Location().XYZ())), d2 = n2.Dot(gp_Vec(b.Location().XYZ()));
        const gp_Vec p = (n2.Crossed(u) * d1 + u.Crossed(n1) * d2) / u.SquareMagnitude();
        return gp_Ax1(gp_Pnt(p.XYZ()), gp_Dir(u));
      }
      default: break;
    }
    throw CommandError("not an axis");
  }

  gp_Pnt pointOf(const Document& doc, const Inputs& in) const {
    switch (kind_) {
      case Kind::PointVertex: return verticesOf(doc, in, 1).front();
      case Kind::PointTwoEdges: {
        const auto e = edgesOf(doc, in, 2);
        BRepAdaptor_Curve c1(TopoDS::Edge(e[0])), c2(TopoDS::Edge(e[1]));
        if (c1.GetType() == GeomAbs_Line && c2.GetType() == GeomAbs_Line) {
          // Straight edges meet where their lines do.
          const gp_Lin l1 = c1.Line(), l2 = c2.Line();
          const gp_Vec u(l1.Direction()), v(l2.Direction()), w(l2.Location(), l1.Location());
          const double b = u.Dot(v), d = u.Dot(w), f = v.Dot(w), den = 1 - b * b;
          if (den < 1e-12) throw CommandError("Edges: the edges are parallel");
          const double s = (b * f - d) / den, t = (f - b * d) / den;
          const gp_Pnt p1 = l1.Location().Translated(u * s), p2 = l2.Location().Translated(v * t);
          if (p1.Distance(p2) > 1e-6) throw CommandError("Edges: the edges do not cross");
          return p1;
        }
        BRepExtrema_DistShapeShape dss(e[0], e[1]);
        if (!dss.IsDone() || dss.NbSolution() == 0 || dss.Value() > 1e-6) throw CommandError("Edges: the edges do not meet");
        return dss.PointOnShape1(1);
      }
      case Kind::PointThreePlanes: {
        const gp_Pln a = plane(doc, in, "plane"), b = plane(doc, in, "plane2"), c = plane(doc, in, "plane3");
        const gp_Vec n1(a.Axis().Direction()), n2(b.Axis().Direction()), n3(c.Axis().Direction());
        const double det = n1.Dot(n2.Crossed(n3));
        if (std::abs(det) < 1e-9) throw CommandError("Planes: the three planes do not meet in one point");
        const double d1 = n1.Dot(gp_Vec(a.Location().XYZ())), d2 = n2.Dot(gp_Vec(b.Location().XYZ())),
                     d3 = n3.Dot(gp_Vec(c.Location().XYZ()));
        const gp_Vec p = (n2.Crossed(n3) * d1 + n3.Crossed(n1) * d2 + n1.Crossed(n2) * d3) / det;
        return gp_Pnt(p.XYZ());
      }
      case Kind::PointCenter: {
        if (in.count("edges") && !getString(in, "edges").empty()) {
          BRepAdaptor_Curve c(TopoDS::Edge(edgesOf(doc, in, 1).front()));
          if (c.GetType() == GeomAbs_Circle) return c.Circle().Location();
          if (c.GetType() == GeomAbs_Ellipse) return c.Ellipse().Location();
          throw CommandError("Edges: pick a circular edge");
        }
        const std::string refs = in.count("faces") ? getString(in, "faces") : std::string();
        if (refs.empty()) throw CommandError("Click a circular edge or a spherical / toroidal face");
        TopoDS_Shape f;
        try {
          f = kernel::resolveFaces(body(doc, in), refs).front();
        } catch (const kernel::KernelError& err) {
          throw CommandError(std::string("Face: ") + err.what());
        }
        BRepAdaptor_Surface s(TopoDS::Face(f), true);
        if (s.GetType() == GeomAbs_Sphere) return s.Sphere().Location();
        if (s.GetType() == GeomAbs_Torus) return s.Torus().Location();
        throw CommandError("Face: pick a spherical or toroidal face");
      }
      case Kind::PointEdgePlane: {
        const TopoDS_Edge e = TopoDS::Edge(edgesOf(doc, in, 1).front());
        double first = 0, last = 0;
        const Handle(Geom_Curve) curve = BRep_Tool::Curve(e, first, last);
        if (curve.IsNull()) throw CommandError("Edges: that edge has no curve");
        BRepAdaptor_Curve c(e);
        // Straight edges are extended; curved ones must cross within the edge.
        const Handle(Geom_Curve) use = c.GetType() == GeomAbs_Line ? Handle(Geom_Curve)(new Geom_Line(c.Line()))
                                                                    : Handle(Geom_Curve)(new Geom_TrimmedCurve(curve, first, last));
        GeomAPI_IntCS inter(use, new Geom_Plane(plane(doc, in, "plane")));
        if (!inter.IsDone() || inter.NbPoints() == 0) throw CommandError("Plane: the edge does not cross the plane");
        return inter.Point(1);
      }
      default: break;
    }
    throw CommandError("not a point");
  }

  // The face's point nearest the picked vertex, and its outward normal there.
  std::pair<gp_Pnt, gp_Dir> faceNormalAt(const Document& doc, const Inputs& in) const {
    const std::string refs = getString(in, "faces");
    if (refs.empty()) throw CommandError("Face: click a face");
    TopoDS_Shape f;
    try {
      f = kernel::resolveFaces(body(doc, in), refs).front();
    } catch (const kernel::KernelError& err) {
      throw CommandError(std::string("Face: ") + err.what());
    }
    gp_Pnt v;
    const std::string at = in.count("at") ? getString(in, "at") : std::string();
    if (kind_ == Kind::AxisNormalAtPoint && (!in.count("vertices") || getString(in, "vertices").empty())) {
      double x = 0, y = 0, z = 0;
      if (at.empty() || std::sscanf(at.c_str(), "%lf,%lf,%lf", &x, &y, &z) != 3)
        throw CommandError("Vertices: pick a vertex on the face, or click the face where the axis goes");
      v = gp_Pnt(x, y, z);
    } else {
      v = verticesOf(doc, in, 1).front();
    }
    const TopoDS_Face face = TopoDS::Face(f);
    const Handle(Geom_Surface) surf = BRep_Tool::Surface(face);
    GeomAPI_ProjectPointOnSurf proj(v, surf);
    if (proj.NbPoints() == 0) throw CommandError("Vertices: the point is not on that face");
    double u = 0, w = 0;
    proj.LowerDistanceParameters(u, w);
    if (proj.LowerDistance() > 1e-4) throw CommandError("Vertices: pick a vertex on that face");
    BRepAdaptor_Surface s(face);
    BRepLProp_SLProps props(s, u, w, 1, 1e-7);
    if (!props.IsNormalDefined()) throw CommandError("Face: no normal at that point");
    gp_Dir n = props.Normal();
    if (face.Orientation() == TopAbs_REVERSED) n.Reverse();
    return {proj.NearestPoint(), n};
  }

  gp_Ax3 planeFrameOf(const Document& doc, const Inputs& in) const {
    if (kind_ == Kind::PlaneFacePoint) {
      const auto [p, n] = faceNormalAt(doc, in);
      return gp_Ax3(p, n);
    }
    if (kind_ == Kind::PlaneTwoEdges) {
      const auto e = edgesOf(doc, in, 2);
      BRepAdaptor_Curve c1(TopoDS::Edge(e[0])), c2(TopoDS::Edge(e[1]));
      if (c1.GetType() != GeomAbs_Line || c2.GetType() != GeomAbs_Line) throw CommandError("Edges: pick two straight edges");
      const gp_Lin l1 = c1.Line(), l2 = c2.Line();
      gp_Vec n = gp_Vec(l1.Direction()).Crossed(gp_Vec(l2.Direction()));
      if (n.Magnitude() < 1e-9) n = gp_Vec(l1.Direction()).Crossed(gp_Vec(l1.Location(), l2.Location()));   // parallel
      if (n.Magnitude() < 1e-9) throw CommandError("Edges: the two edges lie on one line");
      if (std::abs(gp_Vec(l1.Location(), l2.Location()).Dot(n.Normalized())) > 1e-6)
        throw CommandError("Edges: the two edges do not lie in one plane");
      return gp_Ax3(l1.Location(), gp_Dir(n), l1.Direction());
    }
    if (kind_ == Kind::PlaneThreePoints) {
      const auto p = verticesOf(doc, in, 3);
      if (p.size() < 3) throw CommandError("Vertices: click three vertices");
      const gp_Vec u(p[0], p[1]), v(p[0], p[2]);
      const gp_Vec n = u.Crossed(v);
      if (u.Magnitude() < 1e-9 || n.Magnitude() < 1e-9 * u.Magnitude() * v.Magnitude())
        throw CommandError("Vertices: the three points are in line");
      return gp_Ax3(p[0], gp_Dir(n), gp_Dir(u));
    }
    // Tangent plane: on a cylinder's side, facing out along a direction
    // turned `angle` round the axis from the reference plane's normal.
    const std::string refs = getString(in, "faces");
    if (refs.empty()) throw CommandError("Face: click a cylindrical face");
    TopoDS_Shape f;
    try {
      f = kernel::resolveFaces(body(doc, in), refs).front();
    } catch (const kernel::KernelError& err) {
      throw CommandError(std::string("Face: ") + err.what());
    }
    BRepAdaptor_Surface s(TopoDS::Face(f), true);
    if (s.GetType() != GeomAbs_Cylinder && s.GetType() != GeomAbs_Cone)
      throw CommandError("Face: pick a cylindrical or conical face");
    const bool cone = s.GetType() == GeomAbs_Cone;
    const gp_Ax1 axis = cone ? s.Cone().Axis() : s.Cylinder().Axis();
    const gp_Ax3 ref = planeOf(doc, in);
    const gp_Vec a(axis.Direction());
    gp_Vec d0 = gp_Vec(ref.Direction()) - a * gp_Vec(ref.Direction()).Dot(a);
    if (d0.Magnitude() < 1e-9) d0 = gp_Vec(ref.XDirection()) - a * gp_Vec(ref.XDirection()).Dot(a);
    if (d0.Magnitude() < 1e-9) throw CommandError("Plane: the reference lies across the axis; pick another");
    const gp_Dir n = gp_Dir(d0).Rotated(gp_Ax1(gp_Pnt(0, 0, 0), axis.Direction()), getReal(in, "angle"));
    GProp_GProps g;
    BRepGProp::SurfaceProperties(f, g);
    // The axis point level with the face's middle, out by the radius.
    const gp_Pnt mid = g.CentreOfMass();
    const double along = gp_Vec(axis.Location(), mid).Dot(a);
    const gp_Pnt onAxis = axis.Location().Translated(a * along);
    if (!cone) return gp_Ax3(onAxis.Translated(gp_Vec(n) * s.Cylinder().Radius()), n, axis.Direction());
    // A cone: the plane along the generator line there, leaning with the side.
    const gp_Cone c = s.Cone();
    const double tanA = std::tan(c.SemiAngle());
    const double radius = c.RefRadius() + along * tanA;
    if (radius <= 1e-9) throw CommandError("Face: the cone comes to its tip there; pick another angle or face");
    const gp_Dir normal(gp_Vec(n) - a * tanA);
    const gp_Dir generator(a + gp_Vec(n) * tanA);
    return gp_Ax3(onAxis.Translated(gp_Vec(n) * radius), normal, generator);
  }

  Kind kind_;
  CommandDef def_;
};

// ---------------------------------------------------------------------------
// Sweep, Loft, Press Pull.

class Sweep final : public Command {
public:
  Sweep() {
    commonDef(def_, kCmdSweep, "Sweep", "Moves profiles along a path drawn in another sketch.", "sweep", "Create");
    def_.inputs = {
        {.id = "sketch", .label = "Profile sketch", .tooltip = "Sketch with the profile. Empty: the second latest sketch.",
         .type = InputType::Sketch, .defaultValue = std::string{}, .optional = true},
        {.id = "profiles", .label = "Profiles", .tooltip = "Click regions. None picked: all of them.",
         .type = InputType::Profiles, .defaultValue = std::string{}, .optional = true},
        choice("pathType", "Path", {"Sketch", "Edges"},
               "Sketch: the curves of another sketch. Edges: body edges clicked in the canvas, end to end."),
        {.id = "path", .label = "Path sketch", .tooltip = "Sketch whose curves form the path. Empty: the latest sketch.",
         .type = InputType::Sketch, .defaultValue = std::string{}, .optional = true, .visibleWhen = "pathType=Sketch"},
        {.id = "pathEdges", .label = "Path edges", .tooltip = "Click the edges of a body the profile follows.",
         .type = InputType::Edges, .defaultValue = std::string{}, .optional = true, .visibleWhen = "pathType=Edges"},
        {.id = "pathBody", .label = "Path body", .tooltip = {}, .type = InputType::String,
         .defaultValue = std::string{}, .optional = true, .visibleWhen = "pathBody=-"},
        choice("sweepType", "Type", {"Single Path", "Path + Guide Rail"},
               "Path + Guide Rail: the profile keeps facing a second curve beside the path (and may scale to "
               "keep touching it)."),
        {.id = "rail", .label = "Guide rail", .tooltip = "Sketch whose curves form the guide rail.",
         .type = InputType::Sketch, .defaultValue = std::string{}, .optional = true,
         .visibleWhen = "sweepType=Path + Guide Rail"},
        choice("profileScaling", "Profile Scaling", {"Scale", "Stretch", "None"},
               "Scale: the profile grows or shrinks to keep touching the rail. Stretch: it stretches toward the "
               "rail only, keeping its size across. None: it only turns to face it."),
        {.id = "distance", .label = "Distance", .tooltip = "How much of the path to sweep along (0 - 1).",
         .type = InputType::Real, .defaultValue = 1.0, .unit = Unit::None, .min = 0.0, .max = 1.0, .minExclusive = true,
         .visibleWhen = "sweepType=Single Path"},
        {.id = "taper", .label = "Taper Angle", .tooltip = "The profile grows (positive) or shrinks along the path.",
         .type = InputType::Real, .defaultValue = 0.0, .unit = Unit::Degree, .visibleWhen = "sweepType=Single Path"},
        {.id = "twist", .label = "Twist Angle", .tooltip = "How far the profile turns about the path by its end.",
         .type = InputType::Real, .defaultValue = 0.0, .unit = Unit::Degree, .visibleWhen = "sweepType=Single Path"},
    };
    for (auto& d : def_.inputs)
      if (d.id == "profileScaling") d.visibleWhen = "sweepType=Path + Guide Rail";
    addOperationInputs(def_);
    addParticipants(def_);
  }
  const CommandDef& def() const override { return def_; }

  static bool edgePath(const Inputs& in) { return in.count("pathType") && getString(in, "pathType") == "Edges"; }
  static bool guided(const Inputs& in) {
    return in.count("sweepType") && getString(in, "sweepType") == "Path + Guide Rail";
  }
  // Defaults: path = latest sketch, profile = the one before it (along
  // edges: the profile is the latest sketch).
  static std::pair<std::string, std::string> names(const Document& doc, const Inputs& in) {
    std::string profile = getString(in, "sketch"), path = edgePath(in) ? std::string() : getString(in, "path");
    const auto all = doc.sketches();
    if (edgePath(in)) {
      if (profile.empty() && !all.empty()) profile = all.back().name;
      return {profile, path};
    }
    if (path.empty() && !all.empty()) path = all.back().name;
    if (profile.empty())
      for (auto it = all.rbegin(); it != all.rend(); ++it)
        if (it->name != path) {
          profile = it->name;
          break;
        }
    return {profile, path};
  }
  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    const auto [profile, path] = names(doc, in);
    if (edgePath(in)) {
      if (!doc.sketch(profile)) return "Profile sketch: there is no profile sketch";
      if (!in.count("pathEdges") || getString(in, "pathEdges").empty()) return "Path edges: click the edges to follow";
      return validateOperation(in, doc);
    }
    if (guided(in)) {
      const std::string rail = getString(in, "rail");
      if (rail.empty() || !doc.sketch(rail)) return "Guide rail: pick the sketch with the rail";
      if (rail == profile || rail == path) return "Guide rail: must be a sketch of its own";
    }
    if (!doc.sketch(profile)) return "Profile sketch: there is no profile sketch (Sweep needs two sketches)";
    if (!doc.sketch(path)) return "Path sketch: there is no path sketch";
    if (profile == path) return "Path sketch: must be a different sketch from the profile";
    return validateOperation(in, doc);
  }
  void prepare(Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    const auto [profile, path] = names(doc, in);
    in["sketch"] = profile;
    if (!edgePath(in)) {
      in["path"] = path;
      return;
    }
    // The body the edges belong to, and their references made lasting.
    const std::string ref = getString(in, "pathEdges");
    std::string body = in.count("pathBody") ? getString(in, "pathBody") : std::string{};
    if (body.empty() || !doc.body(body)) body = edgeAxisBody(doc, ref);
    if (body.empty()) throw CommandError("Path edges: no body has those edges");
    in["pathBody"] = body;
    try {
      in["pathEdges"] = kernel::completeEdgeReferences(doc.body(body)->shape, ref);
    } catch (const kernel::KernelError& e) {
      throw CommandError(std::string("Path edges: ") + e.what());
    }
  }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    const auto [profileName, pathName] = names(doc, in);
    const auto prof = doc.sketch(profileName);
    const auto path = edgePath(in) ? std::nullopt : doc.sketch(pathName);
    if (!prof || (!path && !edgePath(in))) throw CommandError("Sweep: missing sketch");
    try {
      const SketchProfiles sp = profilesOf(doc, *prof);
      if (sp.profiles.empty()) throw CommandError(prof->name + " has no closed profile");
      const auto faces = pickedFaces(sp, getString(in, "profiles"), prof->name);
      std::vector<TopoDS_Shape> edges;
      if (edgePath(in)) {
        const auto b = doc.body(in.count("pathBody") ? getString(in, "pathBody") : std::string());
        if (!b) throw CommandError("Path edges: their body no longer exists");
        edges = kernel::resolveEdges(b->shape, getString(in, "pathEdges"));
      } else {
        const gp_Ax3 pf = doc.planeFrame(path->plane, path->offset);
        const TopoDS_Shape curves = sketch::curves(sketch::Sketch::fromJson(path->data), pf, false);
        for (TopExp_Explorer it(curves, TopAbs_EDGE); it.More(); it.Next()) edges.push_back(it.Current());
      }
      auto real = [&](const char* id, double d) { return in.count(id) ? getReal(in, id) : d; };
      if (guided(in)) {
        const auto rail = doc.sketch(getString(in, "rail"));
        if (!rail) throw CommandError("Guide rail: that sketch no longer exists");
        const TopoDS_Shape rc = sketch::curves(sketch::Sketch::fromJson(rail->data),
                                               doc.planeFrame(rail->plane, rail->offset), false);
        std::vector<TopoDS_Shape> railEdges;
        for (TopExp_Explorer it(rc, TopAbs_EDGE); it.More(); it.Next()) railEdges.push_back(it.Current());
        if (in.count("profileScaling") && getString(in, "profileScaling") == "Stretch") {
          applyOperation(doc, in, kernel::sweepStretched(faces, edges, railEdges), "Sweep");
          return;
        }
        const bool scale = !in.count("profileScaling") || getString(in, "profileScaling") == "Scale";
        applyOperation(doc, in, kernel::sweepGuided(faces, edges, railEdges, scale), "Sweep");
        return;
      }
      applyOperation(doc, in, kernel::sweep(faces, edges, real("twist", 0), real("taper", 0), real("distance", 1)),
                     "Sweep");
    } catch (const kernel::KernelError& e) {
      throw CommandError(e.what());
    } catch (const sketch::SketchError& e) {
      throw CommandError(e.what());
    } catch (const DocumentError& e) {
      throw CommandError(e.what());
    }
  }

private:
  CommandDef def_;
};

// ---------------------------------------------------------------------------
// Pipe and Coil.

kernel::Section sectionOf(const std::string& s) {
  return s == "Square" ? kernel::Section::Square : s == "Triangular" ? kernel::Section::Triangular : kernel::Section::Circular;
}

class Pipe final : public Command {
public:
  Pipe() {
    commonDef(def_, kCmdPipe, "Pipe", "A round, square or triangular section along the curves of a sketch.", "pipe", "Create");
    def_.inputs = {
        {.id = "path", .label = "Path", .tooltip = "Sketch whose curves form the path. Empty: the latest sketch.",
         .type = InputType::Sketch, .defaultValue = std::string{}, .optional = true},
        choice("section", "Section", {"Circular", "Square", "Triangular"}, "Shape of the section."),
        {.id = "size", .label = "Section Size", .tooltip = "Diameter, or side length.", .type = InputType::Real,
         .defaultValue = 0.5, .unit = Unit::Millimeter, .min = 0.0, .minExclusive = true},
        choice("hollow", "Hollow", {"No", "Yes"}, "Yes: a tube with the given wall thickness."),
        {.id = "thickness", .label = "Section Thickness", .tooltip = "Wall thickness of the tube.", .type = InputType::Real,
         .defaultValue = 0.1, .unit = Unit::Millimeter, .min = 0.0, .minExclusive = true, .visibleWhen = "hollow=Yes"},
    };
    addOperationInputs(def_);
  }
  const CommandDef& def() const override { return def_; }
  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    if (!sketchFor(doc, getString(in, "path"))) return "Path: draw the path as a sketch first";
    return validateOperation(in, doc);
  }
  void prepare(Inputs& in, CommandContext& ctx) const override {
    if (getString(in, "path").empty())
      if (auto rec = sketchFor(docOf(ctx), "")) in["path"] = rec->name;
  }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    const auto path = sketchFor(doc, getString(in, "path"));
    if (!path) throw CommandError("Path: '" + getString(in, "path") + "' does not exist");
    try {
      const gp_Ax3 pf = doc.planeFrame(path->plane, path->offset);
      const TopoDS_Shape curves = sketch::curves(sketch::Sketch::fromJson(path->data), pf, false);
      std::vector<TopoDS_Shape> edges;
      for (TopExp_Explorer it(curves, TopAbs_EDGE); it.More(); it.Next()) edges.push_back(it.Current());
      const double wall = getString(in, "hollow") == "Yes" ? getReal(in, "thickness") : 0.0;
      applyOperation(doc, in, kernel::pipe(edges, sectionOf(getString(in, "section")), getReal(in, "size"), wall), "Pipe");
    } catch (const kernel::KernelError& e) {
      throw CommandError(e.what());
    } catch (const sketch::SketchError& e) {
      throw CommandError(e.what());
    } catch (const DocumentError& e) {
      throw CommandError(e.what());
    }
  }

private:
  CommandDef def_;
};

// Thicken: picked faces made into a solid wall (a new body, or joined / cut).
class Thicken final : public Command {
public:
  Thicken() {
    commonDef(def_, kCmdThicken, "Thicken", "Gives faces a thickness: a solid wall grown from them.", "thicken", "Create");
    def_.inputs = {bodyInput(),
                   {.id = "faces", .label = "Faces", .tooltip = "Click the faces to thicken.", .type = InputType::Faces,
                    .defaultValue = std::string{}},
                   {.id = "thickness", .label = "Thickness", .tooltip = "Along the faces' normals; negative: inward.",
                    .type = InputType::Real, .defaultValue = 0.1, .unit = Unit::Millimeter},
                   choice("direction", "Direction", {"One Side", "Symmetric"}, "Symmetric: half the thickness each way.")};
    addOperationInputs(def_);
  }
  const CommandDef& def() const override { return def_; }
  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    if (auto err = checkBody(in, docOf(ctx)); !err.empty()) return err;
    if (getString(in, "faces").empty()) return "Faces: click the faces to thicken";
    if (std::abs(getReal(in, "thickness")) < 1e-9) return "Thickness: must not be zero";
    return validateOperation(in, docOf(ctx));
  }
  void prepare(Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    defaultBody(in, doc);
    if (const auto b = doc.body(getString(in, "body"))) {
      try {
        in["faces"] = kernel::completeFaceReferences(b->shape, getString(in, "faces"));
      } catch (const kernel::KernelError& e) {
        throw CommandError(std::string("Faces: ") + e.what());
      }
    }
  }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    TopoDS_Shape tool;
    try {
      const auto faces = kernel::resolveFaces(doc.body(bodyName(in, doc))->shape, getString(in, "faces"));
      tool = kernel::thicken(faces, getReal(in, "thickness"), getString(in, "direction") == "Symmetric");
    } catch (const kernel::KernelError& e) {
      throw CommandError(e.what());
    }
    applyOperation(doc, in, tool, "Thicken");
  }

private:
  CommandDef def_;
};

// Emboss, as in the familiar Create menu: sketch profiles (shapes or text)
// raised from a face of a body (Emboss) or sunk into it (Deboss), wrapped
// round a cylinder or projected onto any other face.
class Emboss final : public Command {
public:
  Emboss() {
    commonDef(def_, kCmdEmboss, "Emboss", "Raises sketch profiles or text from a face, or sinks them into it: pick the "
              "profiles, then the face.", "emboss", "Create");
    def_.inputs = {
        {.id = "sketch", .label = "Sketch", .tooltip = "Empty: the most recent sketch.", .type = InputType::Sketch,
         .defaultValue = std::string{}, .optional = true},
        {.id = "profiles", .label = "Sketch Profile", .tooltip = "Click regions or text of the sketch. None picked: all of them.",
         .type = InputType::Profiles, .defaultValue = std::string{}, .optional = true},
        {.id = "faces", .label = "Face", .tooltip = "The face to emboss on: flat, a cylinder (wrapped round it) or any other.",
         .type = InputType::Faces, .defaultValue = std::string{}},
        {.id = "depth", .label = "Depth", .tooltip = "How far the profiles stand out of (or sink into) the face.",
         .type = InputType::Real, .defaultValue = 0.1, .unit = Unit::Millimeter, .min = 0.0, .minExclusive = true},
        choice("effect", "Effect", {"Emboss", "Deboss"}, "Emboss: raised from the face. Deboss: sunk into it."),
        {.id = "wrap", .label = "Wrap to Face", .tooltip = "On a cylinder: rolled round it, keeping their lengths. "
         "Off: projected straight onto it.", .type = InputType::Bool, .defaultValue = true},
        {.id = "target", .label = "Body", .tooltip = "The body of the face. Empty: the most recent body.",
         .type = InputType::Body, .defaultValue = std::string{}, .optional = true},
        // Position, as the familiar panel's: the profiles moved in their
        // sketch's plane and turned about their middle before embossing.
        {.id = "horizontal", .label = "Horizontal Distance", .tooltip = "Moves the profiles along the sketch's X.",
         .type = InputType::Real, .defaultValue = 0.0, .unit = Unit::Millimeter},
        {.id = "vertical", .label = "Vertical Distance", .tooltip = "Moves the profiles along the sketch's Y.",
         .type = InputType::Real, .defaultValue = 0.0, .unit = Unit::Millimeter},
        {.id = "rotation", .label = "Rotation Angle", .tooltip = "Turns the profiles about their middle.",
         .type = InputType::Real, .defaultValue = 0.0, .unit = Unit::Degree}};
  }
  const CommandDef& def() const override { return def_; }
  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    const std::string name = getString(in, "sketch");
    if (!sketchFor(doc, name))
      return name.empty() ? "Sketch Profile: there is no sketch; create one first" : "Sketch: '" + name + "' does not exist";
    if (getString(in, "faces").empty()) return "Face: click the face to emboss on";
    const std::string target = getString(in, "target");
    if (target.empty() ? doc.bodies().empty() : !doc.body(target)) return "Face: the body it belongs to does not exist";
    return {};
  }
  void prepare(Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    if (getString(in, "sketch").empty())
      if (auto rec = sketchFor(doc, "")) in["sketch"] = rec->name;
    if (getString(in, "target").empty() && !doc.bodies().empty()) in["target"] = doc.bodies().back().name;
    if (const auto b = doc.body(getString(in, "target"))) {
      try {
        in["faces"] = kernel::completeFaceReferences(b->shape, getString(in, "faces"));
      } catch (const kernel::KernelError& e) {
        throw CommandError(std::string("Face: ") + e.what());
      }
    }
  }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    const auto rec = sketchFor(doc, getString(in, "sketch"));
    if (!rec) throw CommandError("Sketch: '" + getString(in, "sketch") + "' does not exist");
    const std::string target = getString(in, "target");
    const auto body = doc.body(target);
    if (!body) throw CommandError("Face: body '" + target + "' does not exist");
    const bool deboss = getString(in, "effect") == "Deboss";
    TopoDS_Shape tool;
    try {
      const SketchProfiles sp = profilesOf(doc, *rec);
      auto profiles = pickedFaces(sp, getString(in, "profiles"), rec->name);
      if (profiles.empty()) throw CommandError("Sketch Profile: " + rec->name + " has no closed profiles");
      {
        auto real = [&](const char* id) { return in.count(id) ? getReal(in, id) : 0.0; };
        const double dx = real("horizontal"), dy = real("vertical"), turn = real("rotation");
        if (std::abs(dx) > 1e-12 || std::abs(dy) > 1e-12 || std::abs(turn) > 1e-12) {
          // About the profiles' middle, then along the sketch's axes.
          Bnd_Box box;
          for (const auto& f : profiles) BRepBndLib::Add(f, box);
          double x0, y0, z0, x1, y1, z1;
          box.Get(x0, y0, z0, x1, y1, z1);
          const gp_Pnt mid((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2);
          gp_Trsf rot, move;
          rot.SetRotation(gp_Ax1(mid, sp.frame.Direction()), turn);
          move.SetTranslation(gp_Vec(sp.frame.XDirection()) * dx + gp_Vec(sp.frame.YDirection()) * dy);
          for (auto& f : profiles) f = BRepBuilderAPI_Transform(f, move * rot, true).Shape();
        }
      }
      const auto faces = kernel::resolveFaces(body->shape, getString(in, "faces"));
      if (faces.size() != 1) throw CommandError("Face: click one face");
      const double depth = getReal(in, "depth");
      tool = kernel::embossTool(profiles, faces.front(), deboss ? -depth : depth, !in.count("wrap") || getBool(in, "wrap"));
    } catch (const kernel::KernelError& e) {
      throw CommandError(e.what());
    } catch (const sketch::SketchError& e) {
      throw CommandError(rec->name + ": " + e.what());
    }
    doc.noteTool(tool, deboss ? "cut" : "join", target);
    try {
      storeBodies(doc, target, kernel::boolean(deboss ? kernel::BooleanOp::Cut : kernel::BooleanOp::Join, body->shape, tool),
                  false);
    } catch (const kernel::KernelError& e) {
      throw CommandError(e.what());
    }
  }

private:
  CommandDef def_;
};

// Boundary Fill, as in the familiar Create menu: the space that tool bodies
// and a plane enclose, divided into cells; the ticked cells become a body
// (or are joined to / cut from the first tool). Cells are recorded as points
// inside them, so a replay finds the same cells.
class BoundaryFill final : public Command {
public:
  BoundaryFill() {
    commonDef(def_, kCmdBoundaryFill, "Boundary Fill", "Fills the space that bodies and a plane enclose: pick the tools, "
              "then tick the cells to fill.", "boundary-fill", "Create");
    def_.inputs = {
        {.id = "tools", .label = "Tools", .tooltip = "Click the bodies that bound the space.", .type = InputType::Bodies,
         .defaultValue = std::string{}},
        // A plane tool behind a tick box: while the plane box shows, canvas
        // clicks pick planes, not tool bodies.
        {.id = "withPlane", .label = "Plane Tool", .tooltip = "Also divide the space by a plane.", .type = InputType::Bool,
         .defaultValue = false},
        {.id = "plane", .label = "Plane", .tooltip = "Click a plane or flat face, or choose one.", .type = InputType::Plane,
         .defaultValue = std::string{}, .optional = true, .visibleWhen = "withPlane=true"},
        {.id = "cells", .label = "Cells", .tooltip = "Tick the cells to fill.", .type = InputType::String,
         .defaultValue = std::string{}},
        {.id = "removeTools", .label = "Remove Tools", .tooltip = "Remove the tool bodies afterwards (New Body), or the "
         "tools other than the first (Join, Cut).", .type = InputType::Bool, .defaultValue = true},
        choice("operation", "Operation", {"New Body", "Join", "Cut", "Intersect", "New Component"},
               "New Body: the cells become a body. Join / Cut / Intersect: joined to, cut from, or kept of the "
               "first tool body. New Component: a body in a component of its own.")};
  }
  const CommandDef& def() const override { return def_; }
  // Only input checks here: the tools are found in apply(), where (on
  // replay) they still exist; editing validates against the model that
  // Remove Tools already emptied.
  std::string validate(const Inputs& in, CommandContext&) const override {
    if (splitNames(getString(in, "tools")).empty()) return "Tools: click the bodies that bound the space";
    if (getString(in, "cells").empty()) return "Cells: tick the cells to fill";
    if (in.count("withPlane") && getBool(in, "withPlane") && getString(in, "plane").empty())
      return "Plane: click a plane or flat face";
    return {};
  }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    const bool withPlane = in.count("withPlane") && getBool(in, "withPlane");
    const auto cells = boundaryFillCells(doc, getString(in, "tools"), withPlane ? getString(in, "plane") : std::string());
    std::vector<TopoDS_Shape> chosen;
    for (const auto& item : splitNames(getString(in, "cells"))) {
      kernel::Vec3 p;
      if (std::sscanf(item.c_str(), "%lf,%lf,%lf", &p.x, &p.y, &p.z) != 3)
        throw CommandError("Cells: '" + item + "' is not an x,y,z point");
      const auto it = std::find_if(cells.begin(), cells.end(),
                                   [&](const BoundaryCell& c) { return kernel::containsPoint(c.shape, p); });
      if (it == cells.end()) throw CommandError("Cells: a picked cell no longer exists (the tools changed)");
      if (std::none_of(chosen.begin(), chosen.end(), [&](const TopoDS_Shape& s) { return s.IsSame(it->shape); }))
        chosen.push_back(it->shape);
    }
    TopoDS_Shape fill;
    try {
      fill = chosen.front();
      for (size_t i = 1; i < chosen.size(); ++i) fill = kernel::boolean(kernel::BooleanOp::Join, fill, chosen[i]);
    } catch (const kernel::KernelError& e) {
      throw CommandError(std::string("Cells: ") + e.what());
    }
    const auto tools = splitNames(getString(in, "tools"));
    const std::string op = getString(in, "operation");
    const bool remove = !in.count("removeTools") || getBool(in, "removeTools");
    if (op == "New Body" || op == "New Component") {
      if (remove)
        for (const auto& t : tools) doc.removeBody(t);
      if (op == "New Component") {
        storeAsNewComponent(doc, fill);
        return;
      }
      doc.noteTool(fill, "new", "");
      storeBodies(doc, doc.nextBodyName(), fill, true);
      return;
    }
    const std::string target = tools.front();
    if (remove)
      for (size_t i = 1; i < tools.size(); ++i) doc.removeBody(tools[i]);
    doc.noteTool(fill, op == "Join" ? "join" : op == "Intersect" ? "intersect" : "cut", target);
    const auto kind = op == "Join" ? kernel::BooleanOp::Join
                      : op == "Intersect" ? kernel::BooleanOp::Intersect
                                          : kernel::BooleanOp::Cut;
    try {
      storeBodies(doc, target, kernel::boolean(kind, doc.body(target)->shape, fill), false);
    } catch (const kernel::KernelError& e) {
      throw CommandError(e.what());
    }
  }

private:
  CommandDef def_;
};

// Replace Face, as in the familiar Modify menu: source faces of a body give
// way to a target (a plane, or a face of any body, flat or curved): the body
// grows out to the target's surface, or is trimmed back to it.
class ReplaceFace final : public Command {
public:
  ReplaceFace() {
    commonDef(def_, kCmdReplaceFace, "Replace Face", "Moves faces of a body onto another surface: pick the source faces, "
              "then press Select and click the target face or plane.", "replace-face", "Modify");
    def_.inputs = {bodyInput(),
                   {.id = "faces", .label = "Source Faces", .tooltip = "Click the faces to replace.",
                    .type = InputType::Faces, .defaultValue = std::string{}},
                   {.id = "tangentChain", .label = "Tangent Chain", .tooltip = "Also replace the faces joined smoothly "
                    "to the picked ones (a fillet round a picked face, say).",
                    .type = InputType::Bool, .defaultValue = false},
                   {.id = "target", .label = "Target Faces", .tooltip = "A plane, or a face (flat or curved, of any body).",
                    .type = InputType::Plane, .defaultValue = std::string{}}};
  }
  const CommandDef& def() const override { return def_; }
  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    if (auto err = checkBody(in, docOf(ctx)); !err.empty()) return err;
    if (getString(in, "faces").empty()) return "Source Faces: click the faces to replace";
    if (getString(in, "target").empty()) return "Target Faces: press Select, then click the target face or plane";
    return {};
  }
  void prepare(Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    defaultBody(in, doc);
    try {
      if (const auto b = doc.body(getString(in, "body"))) in["faces"] = kernel::completeFaceReferences(b->shape, getString(in, "faces"));
      const std::string t = getString(in, "target");
      if (t.rfind("face:", 0) == 0)
        if (const auto bar = t.find('|'); bar != std::string::npos)
          if (const auto b = doc.body(t.substr(5, bar - 5)))
            in["target"] = t.substr(0, bar + 1) + kernel::completeFaceReferences(b->shape, t.substr(bar + 1));
    } catch (const kernel::KernelError& e) {
      throw CommandError(std::string("Faces: ") + e.what());
    }
  }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    const std::string name = bodyName(in, doc);
    const TopoDS_Shape shape = doc.body(name)->shape;
    const std::string t = getString(in, "target");
    try {
      auto faces = kernel::resolveFaces(shape, getString(in, "faces"));
      if (in.count("tangentChain") && getBool(in, "tangentChain")) faces = kernel::tangentFaces(shape, faces);
      TopoDS_Shape target;
      if (t.rfind("face:", 0) == 0) {
        const auto bar = t.find('|');
        const auto b = bar == std::string::npos ? std::nullopt : doc.body(t.substr(5, bar - 5));
        if (!b) throw CommandError("Target Faces: that body no longer exists");
        const auto picked = kernel::resolveFaces(b->shape, t.substr(bar + 1));
        if (picked.empty()) throw CommandError("Target Faces: that face no longer exists");
        target = picked.front();
      } else {
        // A plane: a face on it around the body, well past it.
        gp_Ax3 f;
        try {
          f = doc.planeFrame(t, 0);
        } catch (const DocumentError& e) {
          throw CommandError(std::string("Target Faces: ") + e.what());
        }
        Bnd_Box box;
        BRepBndLib::Add(shape, box);
        double x0, y0, z0, x1, y1, z1;
        box.Get(x0, y0, z0, x1, y1, z1);
        const gp_Pnt mid((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2);
        const gp_Vec n(f.Direction());
        const gp_Pnt on = mid.Translated(n * -gp_Vec(f.Location(), mid).Dot(n));
        const double r = 4 * std::sqrt(box.SquareExtent()) + 10;
        target = BRepBuilderAPI_MakeFace(gp_Pln(gp_Ax3(on, f.Direction(), f.XDirection())), -r, r, -r, r).Face();
      }
      doc.replaceBody(name, kernel::replaceFaces(shape, faces, target));
    } catch (const kernel::KernelError& e) {
      throw CommandError(e.what());
    }
  }

private:
  CommandDef def_;
};

// Silhouette Split, as in the familiar Modify menu: round faces split where
// their outline lies, seen along a view direction (a plane's normal) - the
// line a mould's two halves part along. Split Faces cuts the faces; Split
// Solid Body cuts the body in two there.
class SilhouetteSplit final : public Command {
public:
  SilhouetteSplit() {
    commonDef(def_, kCmdSilhouetteSplit, "Silhouette Split", "Splits round faces (or the body) along their outline seen "
              "from a direction: pick the faces, then press Select and click the plane to look along.", "silhouette",
              "Modify");
    def_.inputs = {bodyInput(),
                   {.id = "faces", .label = "Faces", .tooltip = "Click the round faces to split.", .type = InputType::Faces,
                    .defaultValue = std::string{}},
                   {.id = "direction", .label = "View Direction", .tooltip = "Seen along this plane's normal.",
                    .type = InputType::Plane, .defaultValue = std::string("XY")},
                   choice("operation", "Operation", {"Split Faces", "Split Solid Body"},
                          "Split Faces: the faces are cut. Split Solid Body: the body is cut in two.")};
  }
  const CommandDef& def() const override { return def_; }
  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    if (auto err = checkBody(in, docOf(ctx)); !err.empty()) return err;
    if (getString(in, "faces").empty()) return "Faces: click the round faces to split";
    return {};
  }
  void prepare(Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    defaultBody(in, doc);
    if (const auto b = doc.body(getString(in, "body"))) {
      try {
        in["faces"] = kernel::completeFaceReferences(b->shape, getString(in, "faces"));
      } catch (const kernel::KernelError& e) {
        throw CommandError(std::string("Faces: ") + e.what());
      }
    }
  }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    const std::string name = bodyName(in, doc);
    const TopoDS_Shape shape = doc.body(name)->shape;
    gp_Dir view;
    try {
      view = doc.planeFrame(getString(in, "direction"), 0).Direction();
    } catch (const DocumentError& e) {
      throw CommandError(std::string("View Direction: ") + e.what());
    }
    try {
      const auto faces = kernel::resolveFaces(shape, getString(in, "faces"));
      // Free-form faces (no flat outline): split along the computed outline.
      const bool freeForm = std::any_of(faces.begin(), faces.end(), [](const TopoDS_Shape& f) {
        const auto t = BRepAdaptor_Surface(TopoDS::Face(f), true).GetType();
        return t == GeomAbs_BSplineSurface || t == GeomAbs_BezierSurface || t == GeomAbs_SurfaceOfRevolution ||
               t == GeomAbs_SurfaceOfExtrusion || t == GeomAbs_OffsetSurface || t == GeomAbs_OtherSurface;
      });
      if (freeForm) {
        if (getString(in, "operation") == "Split Solid Body")
          throw CommandError("Operation: a free-form face's outline is not flat; use Split Faces");
        TopoDS_Shape result = shape;
        std::vector<std::string> each;
        for (const auto& f : faces) each.push_back(kernel::faceReference(shape, f));
        for (const auto& ref : each) {
          const auto now = kernel::resolveFaces(result, ref);
          result = kernel::silhouetteSplitFace(result, now.front(), {view.X(), view.Y(), view.Z()});
        }
        doc.replaceBody(name, result);
        return;
      }
      std::vector<std::pair<kernel::Vec3, kernel::Vec3>> planes;
      for (const auto& f : faces) planes.push_back(kernel::silhouettePlane(f, {view.X(), view.Y(), view.Z()}));
      if (getString(in, "operation") == "Split Solid Body") {
        // One plane for them all (a cylinder and its end caps, a sphere).
        auto pnt = [](const kernel::Vec3& v) { return gp_Pnt(v.x, v.y, v.z); };
        const auto& [o0, n0] = planes.front();
        const gp_Pln a(pnt(o0), gp_Dir(n0.x, n0.y, n0.z));
        for (const auto& p : planes) {
          const gp_Dir n(p.second.x, p.second.y, p.second.z);
          if (!n.IsParallel(a.Axis().Direction(), 1e-6) || a.Distance(pnt(p.first)) > 1e-7)
            throw CommandError("Faces: their outlines do not lie in one plane, so the body cannot be cut along them");
        }
        const auto parts = kernel::splitByPlane(shape, planes.front().first, planes.front().second);
        doc.replaceBody(name, parts[0]);
        for (size_t i = 1; i < parts.size(); ++i) doc.addBody(doc.nextBodyName(), parts[i]);
        return;
      }
      TopoDS_Shape result = shape;
      // Each face split by its own plane, in turn (references re-found after each).
      std::vector<std::string> each;
      for (size_t i = 0; i < faces.size(); ++i) each.push_back(kernel::faceReference(shape, faces[i]));
      for (size_t i = 0; i < faces.size(); ++i) {
        const auto now = kernel::resolveFaces(result, each[i]);
        result = kernel::splitFaces(result, now, planes[i].second, planes[i].first);
      }
      doc.replaceBody(name, result);
    } catch (const kernel::KernelError& e) {
      throw CommandError(e.what());
    }
  }

private:
  CommandDef def_;
};

// Rib and Web: thin supports grown from a sketch's open curves to the body.
class RibWeb final : public Command {
public:
  explicit RibWeb(bool web) : web_(web) {
    if (web)
      commonDef(def_, kCmdWeb, "Web", "Walls standing on a sketch's open curves, up to the body (or a depth).", "web", "Create");
    else
      commonDef(def_, kCmdRib, "Rib", "A thin support in the sketch plane, from an open curve out to the body.", "rib", "Create");
    def_.inputs = {
        {.id = "sketch", .label = "Sketch", .tooltip = "Its open curves are used. Empty: the most recent sketch.",
         .type = InputType::Sketch, .defaultValue = std::string{}, .optional = true},
        bodyInput(),
        {.id = "thickness", .label = "Thickness", .tooltip = web ? "Across the curves." : "Across the sketch plane (half each side).",
         .type = InputType::Real, .defaultValue = 0.2, .unit = Unit::Millimeter, .min = 0.0, .minExclusive = true},
    };
    if (web) def_.inputs.push_back(choice("location", "Thickness Location", {"Center", "Side 1", "Side 2"},
                                          "Which side of the curves the wall lies on."));
    def_.inputs.push_back(choice("extent", "Depth", {"To Next", "Distance"}, "To Next: until the walls meet the body."));
    def_.inputs.push_back({.id = "depth", .label = "Distance", .tooltip = {}, .type = InputType::Real, .defaultValue = 1.0,
                           .unit = Unit::Millimeter, .min = 0.0, .minExclusive = true, .visibleWhen = "extent=Distance"});
    def_.inputs.push_back(choice("flip", "Flip Direction", {"No", "Yes"}, "Yes: grow the other way."));
  }
  const CommandDef& def() const override { return def_; }
  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    if (!sketchFor(docOf(ctx), getString(in, "sketch"))) return "Sketch: draw the curves first";
    return checkBody(in, docOf(ctx));
  }
  void prepare(Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    if (getString(in, "sketch").empty())
      if (const auto rec = sketchFor(doc, "")) in["sketch"] = rec->name;
    defaultBody(in, doc);
  }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    const auto rec = sketchFor(doc, getString(in, "sketch"));
    if (!rec) throw CommandError("Sketch: '" + getString(in, "sketch") + "' does not exist");
    const gp_Ax3 frame = doc.planeFrame(rec->plane, rec->offset);
    std::vector<TopoDS_Shape> wires;
    try {
      for (const auto& w : openChains(sketch::Sketch::fromJson(rec->data), frame)) wires.push_back(w);
    } catch (const sketch::SketchError& e) {
      throw CommandError(e.what());
    }
    if (wires.empty()) throw CommandError("Sketch: " + rec->name + " has no open curves");
    const std::string name = bodyName(in, doc);
    const gp_Dir n = frame.Direction();
    const double depth = getString(in, "extent") == "Distance" ? getReal(in, "depth") : 0.0;
    const bool flip = getString(in, "flip") == "Yes";
    try {
      const TopoDS_Shape shape = doc.body(name)->shape;
      if (web_) {
        const std::string loc = getString(in, "location");
        const auto side = loc == "Side 1" ? kernel::WallSide::Side1 : loc == "Side 2" ? kernel::WallSide::Side2
                                                                                      : kernel::WallSide::Center;
        doc.replaceBody(name, kernel::web(shape, wires, {n.X(), n.Y(), n.Z()}, side, getReal(in, "thickness"), depth, flip));
      } else {
        doc.replaceBody(name, kernel::rib(shape, wires, {n.X(), n.Y(), n.Z()}, getReal(in, "thickness"), depth, flip));
      }
    } catch (const kernel::KernelError& e) {
      throw CommandError(e.what());
    }
  }

private:
  bool web_;
  CommandDef def_;
};

class Coil final : public Command {
public:
  Coil() {
    commonDef(def_, kCmdCoil, "Coil", "A helix-swept section: springs, coils and spirals.", "coil", "Create");
    def_.inputs = {
        planeChoice("Plane the coil starts on (its axis is the plane's normal)."),
        {.id = "x", .label = "Center X", .tooltip = "Centre on the plane (plane X).", .type = InputType::Real,
         .defaultValue = 0.0, .unit = Unit::Millimeter},
        {.id = "y", .label = "Center Y", .tooltip = "Centre on the plane (plane Y).", .type = InputType::Real,
         .defaultValue = 0.0, .unit = Unit::Millimeter},
        {.id = "diameter", .label = "Diameter", .tooltip = "Diameter of the coil.", .type = InputType::Real,
         .defaultValue = 2.0, .unit = Unit::Millimeter, .min = 0.0, .minExclusive = true},
        choice("type", "Type", {"Revolution and Height", "Revolution and Pitch", "Height and Pitch"}, "Which two values define the coil."),
        {.id = "revolutions", .label = "Revolutions", .tooltip = "Number of turns.", .type = InputType::Real,
         .defaultValue = 5.0, .unit = Unit::None, .min = 0.0, .minExclusive = true,
         .visibleWhen = "type=Revolution and Height|Revolution and Pitch"},
        {.id = "height", .label = "Height", .tooltip = "Length along the axis; negative goes the other way.",
         .type = InputType::Real, .defaultValue = 3.0, .unit = Unit::Millimeter,
         .visibleWhen = "type=Revolution and Height|Height and Pitch"},
        {.id = "pitch", .label = "Pitch", .tooltip = "Distance between turns.", .type = InputType::Real,
         .defaultValue = 0.6, .unit = Unit::Millimeter, .min = 0.0, .minExclusive = true,
         .visibleWhen = "type=Revolution and Pitch|Height and Pitch"},
        {.id = "angle", .label = "Angle", .tooltip = "Taper: positive widens the coil as it rises.", .type = InputType::Real,
         .defaultValue = 0.0, .unit = Unit::Degree, .min = -1.48, .max = 1.48},
        choice("section", "Section", {"Circular", "Square", "Triangular"}, "Shape of the wire."),
        choice("position", "Section Position", {"On Center", "Inside", "Outside"}, "Where the section sits relative to the diameter."),
        {.id = "size", .label = "Section Size", .tooltip = "Wire diameter, or side length.", .type = InputType::Real,
         .defaultValue = 0.3, .unit = Unit::Millimeter, .min = 0.0, .minExclusive = true},
    };
    addOperationInputs(def_);
  }
  const CommandDef& def() const override { return def_; }
  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    try {
      (void)planeOf(docOf(ctx), in, "plane", "-");
      (void)turnsAndHeight(in);
    } catch (const std::exception& e) {
      return e.what();
    }
    return validateOperation(in, docOf(ctx));
  }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    const gp_Ax3 f = planeOf(doc, in, "plane", "-");
    const gp_Pnt o = f.Location().Translated(gp_Vec(f.XDirection()) * getReal(in, "x") + gp_Vec(f.YDirection()) * getReal(in, "y"));
    const auto [turns, height] = turnsAndHeight(in);
    const std::string pos = getString(in, "position");
    try {
      const TopoDS_Shape s = kernel::coil({o.X(), o.Y(), o.Z()}, {f.Direction().X(), f.Direction().Y(), f.Direction().Z()},
                                          {f.XDirection().X(), f.XDirection().Y(), f.XDirection().Z()},
                                          getReal(in, "diameter"), turns, height, getReal(in, "angle"),
                                          sectionOf(getString(in, "section")), getReal(in, "size"),
                                          pos == "Inside" ? 1 : pos == "Outside" ? 2 : 0);
      applyOperation(doc, in, s, "Coil");
    } catch (const kernel::KernelError& e) {
      throw CommandError(e.what());
    }
  }

private:
  static std::pair<double, double> turnsAndHeight(const Inputs& in) {
    const std::string t = getString(in, "type");
    if (getReal(in, "revolutions") > 1000 && t != "Height and Pitch") throw CommandError("Revolutions: at most 1000 turns");
    if (t == "Revolution and Pitch") return {getReal(in, "revolutions"), getReal(in, "revolutions") * getReal(in, "pitch")};
    if (t == "Height and Pitch") {
      const double h = getReal(in, "height");
      if (std::abs(h) < 1e-9) throw CommandError("Height: must not be zero");
      const double turns = std::abs(h) / getReal(in, "pitch");
      if (turns > 1000) throw CommandError("Pitch: too fine for that height (at most 1000 turns)");
      return {turns, h};
    }
    if (std::abs(getReal(in, "height")) < 1e-9) throw CommandError("Height: must not be zero");
    return {getReal(in, "revolutions"), getReal(in, "height")};
  }
  CommandDef def_;
};

class Loft final : public Command {
public:
  Loft() {
    commonDef(def_, kCmdLoft, "Loft", "Blends between profiles in two or more sketches.", "loft", "Create");
    def_.inputs = {
        {.id = "sections", .label = "Profiles (sketches)",
         .tooltip = "Sketch names in order, separated by ';' (each sketch's largest profile). Empty: every sketch.",
         .type = InputType::String, .defaultValue = std::string{}, .optional = true},
        choice("transition", "Transition", {"Smooth", "Ruled"}, "Ruled: straight sides between profiles."),
        choice("guide", "Guide Type", {"None", "Centerline", "Rails"},
               "Centerline: the profiles are carried along a path drawn in another sketch. Rails: the sides follow "
               "one or two curves running from the first profile to the second."),
        {.id = "centerline", .label = "Centerline", .tooltip = "The sketch whose curves form the centre line.",
         .type = InputType::Sketch, .defaultValue = std::string{}, .optional = true, .visibleWhen = "guide=Centerline"},
        {.id = "rail", .label = "Rail", .tooltip = "The sketch whose curves form a rail, from the first profile to the second.",
         .type = InputType::Sketch, .defaultValue = std::string{}, .optional = true, .visibleWhen = "guide=Rails"},
        {.id = "rail2", .label = "Second rail", .tooltip = "Another rail (empty: one rail).",
         .type = InputType::Sketch, .defaultValue = std::string{}, .optional = true, .visibleWhen = "guide=Rails"},
        {.id = "startTakeoff", .label = "Start takeoff",
         .tooltip = "How far the loft leaves the first profile square to it before it blends (0: free).",
         .type = InputType::Real, .defaultValue = 0.0, .unit = Unit::Millimeter, .min = 0.0, .optional = true,
         .visibleWhen = "guide=None"},
        {.id = "endTakeoff", .label = "End takeoff",
         .tooltip = "How far the loft arrives square to the last profile (0: free).",
         .type = InputType::Real, .defaultValue = 0.0, .unit = Unit::Millimeter, .min = 0.0, .optional = true,
         .visibleWhen = "guide=None"},
    };
    addOperationInputs(def_);
    addParticipants(def_);
  }
  static bool centered(const Inputs& in) { return in.count("guide") && getString(in, "guide") == "Centerline"; }
  static bool railed(const Inputs& in) { return in.count("guide") && getString(in, "guide") == "Rails"; }
  static std::vector<std::string> railNames(const Inputs& in) {
    std::vector<std::string> out;
    if (!railed(in)) return out;
    for (const char* id : {"rail", "rail2"})
      if (in.count(id) && !getString(in, id).empty()) out.push_back(getString(in, id));
    return out;
  }
  const CommandDef& def() const override { return def_; }
  static std::vector<std::string> sectionNames(const Document& doc, const Inputs& in) {
    auto names = splitNames(getString(in, "sections"));
    const std::string center = centered(in) ? getString(in, "centerline") : std::string{};
    const auto rails = railNames(in);
    if (names.empty())
      for (const auto& s : doc.sketches())
        if (s.name != center && std::find(rails.begin(), rails.end(), s.name) == rails.end()) names.push_back(s.name);
    return names;
  }
  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    const auto names = sectionNames(doc, in);
    if (centered(in)) {
      const std::string c = getString(in, "centerline");
      if (!doc.sketch(c)) return "Centerline: pick the sketch with the centre line";
      if (std::find(names.begin(), names.end(), c) != names.end())
        return "Centerline: it must not be one of the profiles";
    }
    if (railed(in)) {
      const auto rails = railNames(in);
      if (rails.empty()) return "Rail: pick the sketch with the rail";
      for (const auto& r : rails) {
        if (!doc.sketch(r)) return "Rail: '" + r + "' is not a sketch";
        if (std::find(names.begin(), names.end(), r) != names.end()) return "Rail: it must not be one of the profiles";
      }
      if (names.size() != 2) return "Profiles: a loft with rails joins two profiles";
    }
    if (names.size() < 2) return "Profiles: a loft needs at least two sketches";
    for (const auto& n : names)
      if (!doc.sketch(n)) return "Profiles: '" + n + "' is not a sketch";
    return validateOperation(in, doc);
  }
  void prepare(Inputs& in, CommandContext& ctx) const override {
    std::string joined;
    for (const auto& n : sectionNames(docOf(ctx), in)) joined += (joined.empty() ? "" : ";") + n;
    in["sections"] = joined;
  }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    std::vector<TopoDS_Shape> sections;
    try {
      const auto names = sectionNames(doc, in);
      for (size_t k = 0; k < names.size(); ++k) {
        const std::string& n = names[k];
        const auto rec = doc.sketch(n);
        if (!rec) throw CommandError("Profiles: '" + n + "' is not a sketch");
        const SketchProfiles sp = profilesOf(doc, *rec);
        if (!sp.profiles.empty()) {
          sections.push_back(sp.profiles.front().face);   // the largest region
          continue;
        }
        // A sketch with just a point: the loft ends in that point (first or
        // last profile only), as in the familiar tool.
        const auto sk = sketch::Sketch::fromJson(rec->data);
        if ((k == 0 || k + 1 == names.size()) && !sk.points.empty()) {
          const auto& p = sk.points.back();   // the last point drawn (the origin if nothing else)
          sections.push_back(BRepBuilderAPI_MakeVertex(sketch::toWorld(doc.planeFrame(rec->plane, rec->offset), p.x, p.y)).Shape());
          continue;
        }
        throw CommandError(n + " has no closed profile (a point can be only the first or last profile)");
      }
      if (railed(in)) {
        std::vector<std::vector<TopoDS_Shape>> rails;
        for (const auto& rn : railNames(in)) {
          const auto rec = doc.sketch(rn);
          if (!rec) throw CommandError("Rail: '" + rn + "' is not a sketch");
          const TopoDS_Shape curves = sketch::curves(sketch::Sketch::fromJson(rec->data),
                                                     doc.planeFrame(rec->plane, rec->offset), false);
          rails.emplace_back();
          for (TopExp_Explorer it(curves, TopAbs_EDGE); it.More(); it.Next()) rails.back().push_back(it.Current());
        }
        if (sections.size() != 2) throw CommandError("Profiles: a loft with rails joins two profiles");
        applyOperation(doc, in, kernel::loftRails(sections[0], sections[1], rails), "Loft");
        return;
      }
      if (centered(in)) {
        const auto path = doc.sketch(getString(in, "centerline"));
        if (!path) throw CommandError("Centerline: pick the sketch with the centre line");
        const TopoDS_Shape curves = sketch::curves(sketch::Sketch::fromJson(path->data),
                                                   doc.planeFrame(path->plane, path->offset), false);
        std::vector<TopoDS_Shape> edges;
        for (TopExp_Explorer it(curves, TopAbs_EDGE); it.More(); it.Next()) edges.push_back(it.Current());
        applyOperation(doc, in, kernel::loftAlong(sections, edges), "Loft");
        return;
      }
      // Takeoff: the end profile again a little way along its normal, so the
      // loft leaves it (or arrives) square to it for that far.
      const bool ruled = getString(in, "transition") == "Ruled";
      const double t0 = in.count("startTakeoff") ? getReal(in, "startTakeoff") : 0.0;
      const double t1 = in.count("endTakeoff") ? getReal(in, "endTakeoff") : 0.0;
      if (!ruled && (t0 > 1e-9 || t1 > 1e-9)) {
        auto centre = [](const TopoDS_Shape& s) {
          const auto bb = kernel::boundingBox(s);
          return gp_Pnt((bb.min.x + bb.max.x) / 2, (bb.min.y + bb.max.y) / 2, (bb.min.z + bb.max.z) / 2);
        };
        auto pushed = [&](const TopoDS_Shape& s, const TopoDS_Shape& toward, double d, const char* label) -> TopoDS_Shape {
          if (s.ShapeType() != TopAbs_FACE) throw CommandError(std::string(label) + ": a point has no takeoff");
          const BRepAdaptor_Surface surf(TopoDS::Face(s));
          if (surf.GetType() != GeomAbs_Plane) throw CommandError(std::string(label) + ": the profile is not flat");
          gp_Dir n = surf.Plane().Axis().Direction();
          const gp_Pnt a = centre(s), b = centre(toward);
          const double gap = std::abs(gp_Vec(a, b).Dot(gp_Vec(n)));
          if (gp_Vec(a, b).Dot(gp_Vec(n)) < 0) n.Reverse();
          if (d >= gap * 0.45) throw CommandError(std::string(label) + ": too long for the gap between the profiles");
          gp_Trsf t;
          t.SetTranslation(gp_Vec(n) * d);
          return BRepBuilderAPI_Transform(s, t, true).Shape();
        };
        std::vector<TopoDS_Shape> all;
        all.push_back(sections.front());
        if (t0 > 1e-9) all.push_back(pushed(sections.front(), sections[1], t0, "Start takeoff"));
        for (size_t k = 1; k + 1 < sections.size(); ++k) all.push_back(sections[k]);
        if (t1 > 1e-9) all.push_back(pushed(sections.back(), sections[sections.size() - 2], t1, "End takeoff"));
        all.push_back(sections.back());
        applyOperation(doc, in, kernel::loft(all, false), "Loft");
        return;
      }
      applyOperation(doc, in, kernel::loft(sections, ruled), "Loft");
    } catch (const kernel::KernelError& e) {
      throw CommandError(e.what());
    } catch (const sketch::SketchError& e) {
      throw CommandError(e.what());
    }
  }

private:
  CommandDef def_;
};

// Offset Face and Draft: change chosen faces of one body.
class FaceFeature final : public Command {
public:
  enum class Kind { Offset, Draft, Delete, Split };
  explicit FaceFeature(Kind kind) : kind_(kind) {
    if (kind == Kind::Offset) {
      commonDef(def_, kCmdOffsetFace, "Offset Face", "Moves faces (flat or curved) along their normals.", "offset-face");
    } else if (kind == Kind::Delete) {
      commonDef(def_, kCmdDeleteFaces, "Delete", "Removes faces (a hole, a fillet, a boss ...); the faces around close the gap.",
                "delete-face");
    } else if (kind == Kind::Split) {
      commonDef(def_, kCmdSplitFace, "Split Face", "Cuts faces where a plane, or a sketch's curves, cross them (the body "
                "keeps its shape).", "split-face");
    } else {
      commonDef(def_, kCmdDraft, "Draft", "Tilts faces so parts release from a mould: pick the pull direction plane, then faces.", "draft");
    }
    def_.inputs = {bodyInput(),
                   {.id = "faces", .label = "Faces", .tooltip = "Click the faces in the canvas.", .type = InputType::Faces,
                    .defaultValue = std::string{}}};
    if (kind == Kind::Offset) {
      def_.inputs.push_back({.id = "distance", .label = "Distance", .tooltip = "Positive grows the body.",
                             .type = InputType::Real, .defaultValue = 0.1, .unit = Unit::Millimeter});
    } else if (kind == Kind::Split) {
      // The familiar Splitting Tool: a plane, or a sketch's curves projected
      // along the sketch's normal (Along Vector).
      def_.inputs.push_back(choice("tool", "Splitting Tool", {"Plane", "Sketch", "Body"},
                                   "Plane: cut where it crosses. Sketch: its curves, along the sketch's normal. Body: "
                                   "where another body (a solid or a surface) crosses the faces."));
      InputDef plane = planeChoice("The splitting plane.");
      plane.visibleWhen = "tool=Plane";
      def_.inputs.push_back(plane);
      def_.inputs.push_back({.id = "sketch", .label = "Sketch", .tooltip = "Its curves split the faces.",
                             .type = InputType::Sketch, .defaultValue = std::string{}, .optional = true,
                             .visibleWhen = "tool=Sketch"});
      InputDef splitType = choice("splitType", "Split Type", {"Along Vector", "Closest Point"},
                                  "Along Vector: the curves carried along the sketch's normal onto the faces. Closest "
                                  "Point: each curve laid on the faces at its nearest points.");
      splitType.visibleWhen = "tool=Sketch";
      def_.inputs.push_back(splitType);
      def_.inputs.push_back({.id = "curves", .label = "Curves",
                             .tooltip = "Only these curves of the sketch, by number (1 the first drawn), e.g. 1,3. "
                                        "Empty: all of them.",
                             .type = InputType::String, .defaultValue = std::string{}, .optional = true,
                             .visibleWhen = "tool=Sketch"});
      def_.inputs.push_back({.id = "toolBody", .label = "Tool body", .tooltip = "The body whose faces split them.",
                             .type = InputType::Body, .defaultValue = std::string{}, .optional = true,
                             .visibleWhen = "tool=Body"});
      def_.inputs.push_back({.id = "extendTool", .label = "Extend Splitting Tool",
                             .tooltip = "Carries the tool body's faces on past their edges, so a small surface splits "
                                        "faces it only points at.",
                             .type = InputType::Bool, .defaultValue = false, .visibleWhen = "tool=Body"});
    } else if (kind == Kind::Draft) {
      def_.inputs[1].optional = true;   // a parting line on edges: none means the faces along them
      // The familiar Type: Fixed Plane (faces keep their size where a plane
      // crosses them) or Parting Line (each face tilts about its own stretch
      // of a line: body edges, or a sketch's curves carried along its normal).
      def_.inputs.insert(def_.inputs.begin() + 1, choice("type", "Type", {"Fixed Plane", "Parting Line: Edges", "Parting Line: Sketch"},
                                   "Fixed Plane: faces keep their size at the plane. Parting Line: each face tilts "
                                   "about where it meets the line (picked body edges, or a sketch's curves carried "
                                   "along the sketch's normal onto the faces, which are split there)."));
      def_.inputs.push_back(planeChoice("Pull direction (its normal) and neutral plane (where faces keep their size; "
                                        "with a parting line, only its direction counts)."));
      def_.inputs.push_back({.id = "partingEdges", .label = "Parting line",
                             .tooltip = "Click the body edges the faces tilt about. No faces picked: the faces along "
                                        "these edges.",
                             .type = InputType::Edges, .defaultValue = std::string{}, .optional = true,
                             .visibleWhen = "type=Parting Line: Edges"});
      def_.inputs.push_back({.id = "sketch", .label = "Parting sketch",
                             .tooltip = "Its curves, carried along the sketch's normal, split the faces: the parting line.",
                             .type = InputType::Sketch, .defaultValue = std::string{}, .optional = true,
                             .visibleWhen = "type=Parting Line: Sketch"});
      // The familiar Direction: One Side, Two Sides (an angle each side of
      // the neutral plane) or Symmetric (the same angle both sides).
      InputDef fixed = choice("fixed", "Fixed Edge", {"Plane", "Each face's bottom", "Each face's top"},
                              "Plane: faces keep their size at the plane. Each face's bottom / top: each face "
                              "keeps its own lowest / highest edge along the pull (faces at different heights).");
      fixed.visibleWhen = "type=Fixed Plane|";   // drafts made before Type keep it
      def_.inputs.push_back(fixed);
      def_.inputs.push_back(choice("sides", "Direction", {"One Side", "Two Sides", "Symmetric"},
                                   "Two Sides / Symmetric: the faces are split at the neutral plane and each half tilts "
                                   "away from it."));
      def_.inputs.push_back({.id = "angle", .label = "Angle", .tooltip = "Draft angle.", .type = InputType::Real,
                             .defaultValue = 0.0872664626, .unit = Unit::Degree, .min = -1.48, .max = 1.48});
      def_.inputs.push_back({.id = "angle2", .label = "Angle 2", .tooltip = "The other side's draft angle.",
                             .type = InputType::Real, .defaultValue = 0.0872664626, .unit = Unit::Degree, .min = -1.48,
                             .max = 1.48, .visibleWhen = "sides=Two Sides"});
      def_.inputs.push_back(choice("flip", "Flip Pull Direction", {"Normal", "Flipped"}, "Flipped: pull the other way."));
    }
  }
  const CommandDef& def() const override { return def_; }
  std::string validate(const Inputs& in, CommandContext& ctx) const override { return checkBody(in, docOf(ctx)); }
  void prepare(Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    defaultBody(in, doc);
    if (const auto b = doc.body(getString(in, "body"))) {
      // A parting-line draft on edges may leave the faces out (those along the edges).
      const bool facesOptional = kind_ == Kind::Draft && in.count("type") &&
                                 getString(in, "type") == "Parting Line: Edges" && getString(in, "faces").empty();
      if (!facesOptional) {
        try {
          in["faces"] = kernel::completeFaceReferences(b->shape, getString(in, "faces"));
        } catch (const kernel::KernelError& e) {
          throw CommandError(std::string("Faces: ") + e.what());
        }
      }
      if (in.count("partingEdges") && !getString(in, "partingEdges").empty()) {
        try {
          in["partingEdges"] = kernel::completeEdgeReferences(b->shape, getString(in, "partingEdges"));
        } catch (const kernel::KernelError& e) {
          throw CommandError(std::string("Parting line: ") + e.what());
        }
      }
    }
  }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    const std::string name = bodyName(in, doc);
    const TopoDS_Shape shape = doc.body(name)->shape;
    try {
      const auto faces = kernel::resolveFaces(shape, getString(in, "faces"));
      if (kind_ == Kind::Offset) {
        doc.replaceBody(name, kernel::offsetFaces(shape, faces, getReal(in, "distance")));
      } else if (kind_ == Kind::Delete) {
        doc.replaceBody(name, kernel::deleteFaces(shape, faces));
      } else if (kind_ == Kind::Split && in.count("tool") && getString(in, "tool") == "Sketch") {
        const auto rec = sketchFor(doc, getString(in, "sketch"));
        if (!rec) throw CommandError("Sketch: there is no sketch to split with");
        const gp_Ax3 frame = doc.planeFrame(rec->plane, rec->offset);
        sketch::Sketch sk = sketch::Sketch::fromJson(rec->data);
        // Only the curves asked for: the others taken out of a copy.
        if (in.count("curves") && !getString(in, "curves").empty()) {
          std::set<int> keep;
          std::stringstream ss(getString(in, "curves"));
          std::string tok;
          while (std::getline(ss, tok, ',')) {
            try {
              const int k = std::stoi(tok);
              if (k < 1 || k > static_cast<int>(sk.entities.size()))
                throw CommandError("Curves: the sketch has " + std::to_string(sk.entities.size()) + " curve(s), not " +
                                   std::to_string(k));
              keep.insert(k - 1);
            } catch (const std::invalid_argument&) {
              throw CommandError("Curves: numbers separated by commas, e.g. 1,3");
            }
          }
          std::vector<int> drop;
          for (int i = 0; i < static_cast<int>(sk.entities.size()); ++i)
            if (!keep.count(i)) drop.push_back(i);
          sk.removeEntities(drop);
        }
        const TopoDS_Shape curves = sketch::curves(sk, frame);
        const gp_Dir n = frame.Direction();
        if (in.count("splitType") && getString(in, "splitType") == "Closest Point")
          doc.replaceBody(name, kernel::splitFacesByCurvesClosest(shape, faces, curves));
        else
          doc.replaceBody(name, kernel::splitFacesByCurves(shape, faces, curves, {n.X(), n.Y(), n.Z()}));
      } else if (kind_ == Kind::Split && in.count("tool") && getString(in, "tool") == "Body") {
        const auto t = doc.body(in.count("toolBody") ? getString(in, "toolBody") : std::string());
        if (!t) throw CommandError("Tool body: choose the body to split with");
        if (t->name == name) throw CommandError("Tool body: must be another body");
        doc.replaceBody(name, kernel::splitFacesByBody(shape, faces, t->shape, in.count("extendTool") && getBool(in, "extendTool")));
      } else if (kind_ == Kind::Split) {
        const gp_Ax3 f = planeOf(doc, in, "plane", "-");
        const gp_Dir n = f.Direction();
        const gp_Pnt o = f.Location();
        doc.replaceBody(name, kernel::splitFaces(shape, faces, {n.X(), n.Y(), n.Z()}, {o.X(), o.Y(), o.Z()}));
      } else {
        const gp_Ax3 f = planeOf(doc, in, "plane", "-");
        gp_Dir n = f.Direction();
        if (getString(in, "flip") == "Flipped") n.Reverse();
        const gp_Pnt o = f.Location();
        const std::string sides = in.count("sides") ? getString(in, "sides") : "One Side";
        const std::string type = in.count("type") ? getString(in, "type") : std::string("Fixed Plane");
        if (type != "Fixed Plane") {
          const double a = getReal(in, "angle");
          const double a2 = sides == "Two Sides" ? getReal(in, "angle2") : a;
          TopoDS_Shape line;
          std::optional<kernel::Vec3> carry;
          if (type == "Parting Line: Sketch") {
            const auto rec = sketchFor(doc, in.count("sketch") ? getString(in, "sketch") : std::string());
            if (!rec) throw CommandError("Parting sketch: there is no sketch to use");
            const gp_Ax3 frame = doc.planeFrame(rec->plane, rec->offset);
            line = sketch::curves(sketch::Sketch::fromJson(rec->data), frame);
            carry = kernel::Vec3{frame.Direction().X(), frame.Direction().Y(), frame.Direction().Z()};
          } else {
            const std::string refs = in.count("partingEdges") ? getString(in, "partingEdges") : std::string();
            if (refs.empty()) throw CommandError("Parting line: click the body edges the faces tilt about");
            TopoDS_Compound c;
            BRep_Builder bb;
            bb.MakeCompound(c);
            for (const auto& e : kernel::resolveEdges(shape, refs)) bb.Add(c, e);
            line = c;
          }
          doc.replaceBody(name, kernel::draftPartingLine(shape, faces, line, carry, {n.X(), n.Y(), n.Z()}, a, a2,
                                                         sides != "One Side"));
          return;
        }
        const std::string fixed = in.count("fixed") ? getString(in, "fixed") : std::string("Plane");
        const int fixedEdge = fixed == "Each face's bottom" ? 1 : fixed == "Each face's top" ? 2 : 0;
        if (fixedEdge != 0 && sides != "One Side")
          throw CommandError("Fixed Edge: a face's own edge is kept for one-side drafts only");
        if (sides == "One Side")
          doc.replaceBody(name, kernel::draft(shape, faces, {n.X(), n.Y(), n.Z()}, {o.X(), o.Y(), o.Z()}, getReal(in, "angle"),
                                              true, fixedEdge));
        else
          doc.replaceBody(name, kernel::draftTwoSides(shape, faces, {n.X(), n.Y(), n.Z()}, {o.X(), o.Y(), o.Z()},
                                                      getReal(in, "angle"),
                                                      sides == "Symmetric" ? getReal(in, "angle") : getReal(in, "angle2")));
      }
    } catch (const kernel::KernelError& e) {
      throw CommandError(e.what());
    }
  }

private:
  Kind kind_;
  CommandDef def_;
};

class Thread final : public Command {
public:
  Thread() {
    commonDef(def_, kCmdThread, "Thread", "Cuts an ISO metric or ANSI Unified thread into a shaft or a hole: click its "
              "round face.", "thread", "Create");
    def_.inputs = {
        bodyInput(),
        {.id = "faces", .label = "Face", .tooltip = "Click a cylindrical face (outside of a shaft, inside of a hole).",
         .type = InputType::Faces, .defaultValue = std::string{}},
        choice("type", "Thread Type", {"ISO Metric profile", "ANSI Unified Coarse (UNC)", "ANSI Unified Fine (UNF)",
                                        "ISO Metric Fine", "Pipe (NPT pitch)"},
               "60 degree threads: ISO metric (coarse or fine pitch), ANSI Unified inch sizes (coarse or fine), or a "
               "pipe thread's pitch for the face's diameter (cut straight: the taper is not modeled)."),
        {.id = "pitch", .label = "Pitch", .tooltip = "0: the ISO coarse pitch for the face's diameter.", .type = InputType::Real,
         .defaultValue = 0.0, .unit = Unit::Millimeter, .min = 0.0},
        choice("fullLength", "Full Length", {"Yes", "No"}, "No: thread only part of the face."),
        {.id = "length", .label = "Length", .tooltip = "Threaded length.", .type = InputType::Real, .defaultValue = 1.0,
         .unit = Unit::Millimeter, .min = 0.0, .minExclusive = true, .visibleWhen = "fullLength=No"},
        {.id = "offset", .label = "Offset", .tooltip = "Where the thread starts along the face.", .type = InputType::Real,
         .defaultValue = 0.0, .unit = Unit::Millimeter, .min = 0.0, .visibleWhen = "fullLength=No"},
        choice("hand", "Direction", {"Right hand", "Left hand"}, "Right hand: tightens clockwise."),
        // As in the familiar tool, threads are cosmetic unless Modeled is on:
        // recorded on the face, no geometry.
        InputDef{.id = "modeled", .label = "Modeled", .tooltip = "Off: a cosmetic thread (no geometry). On: real thread geometry.",
                 .type = InputType::Bool, .defaultValue = false},
    };
  }
  const CommandDef& def() const override { return def_; }
  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    if (auto err = checkBody(in, docOf(ctx)); !err.empty()) return err;
    if (getString(in, "faces").empty()) return "Face: click a cylindrical face";
    return {};
  }
  void prepare(Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    defaultBody(in, doc);
    if (const auto b = doc.body(getString(in, "body"))) {
      try {
        in["faces"] = kernel::completeFaceReferences(b->shape, getString(in, "faces"));
      } catch (const kernel::KernelError& e) {
        throw CommandError(std::string("Face: ") + e.what());
      }
    }
  }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    const std::string name = bodyName(in, doc);
    const TopoDS_Shape shape = doc.body(name)->shape;
    try {
      const auto faces = kernel::resolveFaces(shape, getString(in, "faces"));
      const bool full = getString(in, "fullLength") == "Yes";
      // Threads made before Modeled existed were modeled.
      const bool modeled = !in.count("modeled") || getBool(in, "modeled");
      if (!modeled) {
        if (BRepAdaptor_Surface(TopoDS::Face(faces.front()), true).GetType() != GeomAbs_Cylinder)
          throw CommandError("Thread: select a cylindrical face (a shaft or a hole)");
        return;   // cosmetic: the face is recorded, the body is unchanged
      }
      double pitch = getReal(in, "pitch");
      const std::string type = in.count("type") ? getString(in, "type") : std::string();
      if (pitch <= 0 && type.rfind("ANSI", 0) == 0) {
        // The nearest Unified size to the face's diameter, and its pitch.
        BRepAdaptor_Surface s(TopoDS::Face(faces.front()), true);
        if (s.GetType() != GeomAbs_Cylinder) throw CommandError("Thread: select a cylindrical face (a shaft or a hole)");
        const double inches = 2 * s.Cylinder().Radius() / 2.54;
        struct Size {
          double d;          // major diameter, inches
          double unc, unf;   // threads per inch
        };
        static const Size sizes[] = {{0.112, 40, 48}, {0.138, 32, 40}, {0.164, 32, 36}, {0.190, 24, 32}, {0.250, 20, 28},
                                     {0.3125, 18, 24}, {0.375, 16, 24}, {0.4375, 14, 20}, {0.5, 13, 20}, {0.5625, 12, 18},
                                     {0.625, 11, 18}, {0.75, 10, 16}, {0.875, 9, 14}, {1.0, 8, 12}, {1.125, 7, 12},
                                     {1.25, 7, 12}, {1.5, 6, 12}, {2.0, 4.5, 12}};
        const Size* best = &sizes[0];
        for (const Size& z : sizes)
          if (std::abs(z.d - inches) < std::abs(best->d - inches)) best = &z;
        const bool fine = type.find("UNF") != std::string::npos;
        const double tpi = fine ? best->unf : best->unc;
        pitch = 2.54 / tpi;
      }
      if (pitch <= 0 && (type == "ISO Metric Fine" || type.rfind("Pipe", 0) == 0)) {
        BRepAdaptor_Surface s(TopoDS::Face(faces.front()), true);
        if (s.GetType() != GeomAbs_Cylinder) throw CommandError("Thread: select a cylindrical face (a shaft or a hole)");
        const double mm = 2 * s.Cylinder().Radius() * 10;
        struct Size {
          double d, pitch;   // diameter and pitch, mm
        };
        // ISO 261 first-choice fine pitches; NPT (ASME B1.20.1) by the pipe's outside diameter.
        static const Size fine[] = {{2, 0.25}, {2.5, 0.35}, {3, 0.35}, {4, 0.5}, {5, 0.5}, {6, 0.75}, {8, 1.0},
                                    {10, 1.25}, {12, 1.25}, {14, 1.5}, {16, 1.5}, {20, 1.5}, {24, 2.0}, {30, 2.0},
                                    {36, 3.0}, {42, 3.0}, {48, 3.0}};
        static const Size pipe[] = {{7.938, 25.4 / 27}, {10.287, 25.4 / 27}, {13.716, 25.4 / 18}, {17.145, 25.4 / 18},
                                    {21.336, 25.4 / 14}, {26.67, 25.4 / 14}, {33.401, 25.4 / 11.5},
                                    {42.164, 25.4 / 11.5}, {48.26, 25.4 / 11.5}, {60.325, 25.4 / 11.5}};
        const bool isPipe = type.rfind("Pipe", 0) == 0;
        const Size* best = isPipe ? &pipe[0] : &fine[0];
        for (const Size& z : (isPipe ? std::span<const Size>(pipe) : std::span<const Size>(fine)))
          if (std::abs(z.d - mm) < std::abs(best->d - mm)) best = &z;
        pitch = best->pitch / 10;
      }
      doc.replaceBody(name, kernel::thread(shape, faces.front(), pitch, full ? 0.0 : getReal(in, "offset"),
                                           full ? 0.0 : getReal(in, "length"), getString(in, "hand") != "Left hand"));
    } catch (const kernel::KernelError& e) {
      throw CommandError(e.what());
    }
  }

private:
  CommandDef def_;
};

// ---------------------------------------------------------------------------
// Assemblies: components and joints.

class NewComponent final : public Command {
public:
  NewComponent() {
    commonDef(def_, kCmdNewComponent, "New Component", "Groups bodies into a component that joints can move.", "component",
              "Assemble");
    def_.nameInput = "name";
    def_.inputs = {{.id = "name", .label = "Name", .tooltip = "Empty: Component<n>.", .type = InputType::String,
                    .defaultValue = std::string{}, .optional = true},
                   {.id = "bodies", .label = "Bodies", .tooltip = "Click the bodies that make up the component.",
                    .type = InputType::Bodies, .defaultValue = std::string{}, .optional = true}};
  }
  const CommandDef& def() const override { return def_; }
  static std::vector<std::string> split(const std::string& s) {
    std::vector<std::string> out;
    std::stringstream ss(s);
    std::string b;
    while (std::getline(ss, b, ';'))
      if (!b.empty()) out.push_back(b);
    return out;
  }
  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    const auto bodies = split(getString(in, "bodies"));
    if (bodies.empty() && doc.bodies().empty()) return "Bodies: there is no body to put in a component";
    for (const auto& b : bodies)
      if (!doc.body(b)) return "Bodies: '" + b + "' does not exist";
    const std::string name = getString(in, "name");
    if (!name.empty() && !isIdentifier(name)) return "Name: letters, digits and underscores only";
    return {};
  }
  void prepare(Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    if (getString(in, "name").empty()) in["name"] = doc.nextComponentName();
    if (getString(in, "bodies").empty() && !doc.bodies().empty()) in["bodies"] = doc.bodies().back().name;
  }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    const auto bodies = split(getString(in, "bodies"));
    // A body belongs to one component: take it out of any other.
    for (auto c : doc.components()) {
      if (c.rigid) continue;
      const auto before = c.bodies.size();
      std::erase_if(c.bodies, [&](const std::string& b) { return std::find(bodies.begin(), bodies.end(), b) != bodies.end(); });
      if (c.bodies.size() != before) doc.setComponent(c);
    }
    std::string name = getString(in, "name");
    if (name.empty()) name = doc.nextComponentName();
    doc.setComponent({name, bodies});
  }

private:
  CommandDef def_;
};

// Rigid Group, as in the familiar Assemble panel: components locked
// together, so a joint moving one moves them all, and they cannot be jointed
// to each other. Picks are bodies (each stands for its component) or
// component names.
// Create Components from Bodies: each body not yet in a component becomes
// one (named after the body), as in the familiar right-click command.
class ComponentsFromBodies final : public Command {
public:
  ComponentsFromBodies() {
    commonDef(def_, kCmdComponentsFromBodies, "Create Components from Bodies",
              "Makes a component of each body (all bodies not yet in a component, or the ones clicked).", "component",
              "Assemble");
    def_.inputs = {{.id = "bodies", .label = "Bodies", .tooltip = "Empty: every body not in a component.",
                    .type = InputType::Bodies, .defaultValue = std::string{}, .optional = true}};
  }
  const CommandDef& def() const override { return def_; }
  static std::vector<std::string> targets(const Document& doc, const Inputs& in) {
    std::vector<std::string> names = splitNames(getString(in, "bodies"));
    if (names.empty())
      for (const auto& b : doc.bodies())
        if (!doc.componentOfBody(b.name)) names.push_back(b.name);
    return names;
  }
  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    const auto names = targets(doc, in);
    if (names.empty()) return "Bodies: every body is already in a component";
    for (const auto& n : names)
      if (!doc.body(n)) return "Bodies: '" + n + "' does not exist";
    return {};
  }
  void prepare(Inputs& in, CommandContext& ctx) const override {
    std::string joined;
    for (const auto& n : targets(docOf(ctx), in)) joined += (joined.empty() ? "" : ";") + n;
    in["bodies"] = joined;
  }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    for (const auto& n : splitNames(getString(in, "bodies"))) {
      if (!doc.body(n)) throw CommandError("Bodies: '" + n + "' does not exist");
      for (auto c : doc.components()) {   // a body belongs to one component
        if (c.rigid) continue;
        const auto before = c.bodies.size();
        std::erase(c.bodies, n);
        if (c.bodies.size() != before) doc.setComponent(c);
      }
      // Named after the body (Body1 -> Body1_Component) unless that is taken.
      std::string name = n + "_Component";
      if (doc.component(name)) name = doc.nextComponentName();
      doc.setComponent({name, {n}});
    }
  }

private:
  CommandDef def_;
};

class RigidGroup final : public Command {
public:
  RigidGroup() {
    commonDef(def_, kCmdRigidGroup, "Rigid Group", "Locks components together so they move as one: click a body of "
              "each component.", "rigid", "Assemble");
    def_.nameInput = "name";
    def_.inputs = {{.id = "name", .label = "Name", .tooltip = "Empty: RigidGroup<n>.", .type = InputType::String,
                    .defaultValue = std::string{}, .optional = true},
                   {.id = "components", .label = "Components", .tooltip = "Click a body of each component to lock together.",
                    .type = InputType::Bodies, .defaultValue = std::string{}}};
  }
  const CommandDef& def() const override { return def_; }
  // The picked components, each once, in pick order; `error` names a bad pick.
  static std::vector<std::string> members(const Document& doc, const std::string& picks, std::string& error) {
    std::vector<std::string> out;
    for (const auto& n : NewComponent::split(picks)) {
      std::optional<std::string> c;
      if (const auto comp = doc.component(n); comp && !comp->rigid) {
        c = n;
      } else if (doc.body(n)) {
        c = doc.componentOfBody(n);
        if (!c) {
          error = "Components: " + n + " is not in a component (use New Component first)";
          return {};
        }
      } else {
        error = "Components: '" + n + "' is not a component or body";
        return {};
      }
      if (std::find(out.begin(), out.end(), *c) == out.end()) out.push_back(*c);
    }
    return out;
  }
  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    std::string error;
    const auto comps = members(doc, getString(in, "components"), error);
    if (!error.empty()) return error;
    if (comps.size() < 2) return "Components: pick at least two components";
    const std::string name = getString(in, "name");
    if (!name.empty() && !isIdentifier(name)) return "Name: letters, digits and underscores only";
    return {};
  }
  void prepare(Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    if (getString(in, "name").empty())
      for (int n = 1;; ++n)
        if (!doc.component("RigidGroup" + std::to_string(n))) {
          in["name"] = "RigidGroup" + std::to_string(n);
          break;
        }
  }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    std::string error;
    Component g;
    g.name = getString(in, "name");
    g.bodies = members(doc, getString(in, "components"), error);
    if (!error.empty()) throw CommandError(error);
    g.rigid = true;
    doc.setComponent(g);
  }

private:
  CommandDef def_;
};

// A joint origin picked on a body: where it is and which way its Z points.
struct JointPick {
  std::string body;
  gp_Ax3 frame;
};

JointPick jointOrigin(const Document& doc, const std::string& spec, const char* label);

// A saved Joint Origin by name: its pick, moved by its offsets, turned and
// flipped as it says.
std::optional<JointPick> savedJointOrigin(const Document& doc, const std::string& name, const char* label) {
  for (const auto& f : doc.features()) {
    if (f.name != name || f.commandId != kCmdJointOrigin) continue;
    if (f.suppressed || f.rolledBack) throw CommandError(std::string(label) + ": " + name + " is suppressed");
    auto real = [&](const char* id) {
      const auto it = f.inputs.find(id);
      if (it == f.inputs.end()) return 0.0;
      if (const double* d = std::get_if<double>(&it->second)) return *d;
      if (const std::string* t = std::get_if<std::string>(&it->second)) return doc.evaluate(*t, std::string(id) == "angle" ? Unit::Degree : Unit::Millimeter);
      return 0.0;
    };
    const auto o = f.inputs.find("origin");
    const std::string pick = o == f.inputs.end() ? std::string{} : std::get<std::string>(o->second);
    if (pick.find('|') == std::string::npos) throw CommandError(std::string(label) + ": " + name + " has no place");
    JointPick p = jointOrigin(doc, pick, label);
    // Between Two Faces: midway between the two picks, facing as the first.
    if (const auto m = f.inputs.find("mode");
        m != f.inputs.end() && std::get<std::string>(m->second) == "Between Two Faces") {
      const auto o2 = f.inputs.find("origin2");
      const std::string pick2 = o2 == f.inputs.end() ? std::string{} : std::get<std::string>(o2->second);
      if (pick2.find('|') == std::string::npos) throw CommandError(std::string(label) + ": " + name + " needs its second face");
      const JointPick q = jointOrigin(doc, pick2, label);
      const gp_Pnt mid((p.frame.Location().XYZ() + q.frame.Location().XYZ()) / 2);
      // Onto the first face's axis line: the middle measured along its normal.
      const gp_Vec n(p.frame.Direction());
      const gp_Pnt at = p.frame.Location().Translated(n * gp_Vec(p.frame.Location(), mid).Dot(n));
      p.frame = gp_Ax3(at, p.frame.Direction(), p.frame.XDirection());
    }
    const gp_Ax3 base = p.frame;
    gp_Pnt at = base.Location().Translated(gp_Vec(base.XDirection()) * real("offsetX") +
                                           gp_Vec(base.YDirection()) * real("offsetY") +
                                           gp_Vec(base.Direction()) * real("offsetZ"));
    gp_Dir x = base.XDirection().Rotated(gp_Ax1(base.Location(), base.Direction()), real("angle"));
    gp_Dir z = base.Direction();
    const auto fl = f.inputs.find("flip");
    if (fl != f.inputs.end())
      if (const bool* b = std::get_if<bool>(&fl->second); b && *b) z.Reverse();
    p.frame = gp_Ax3(at, z, x);
    return p;
  }
  return std::nullopt;
}

// The body a saved joint origin sits on (from its pick), if there is one.
std::optional<std::string> savedOriginBody(const Document& doc, const std::string& name) {
  for (const auto& f : doc.features()) {
    if (f.name != name || f.commandId != kCmdJointOrigin) continue;
    const auto o = f.inputs.find("origin");
    if (o == f.inputs.end()) return std::nullopt;
    const std::string pick = std::get<std::string>(o->second);
    if (pick.find('|') == std::string::npos) return std::nullopt;
    return pick.substr(0, pick.find('|'));
  }
  return std::nullopt;
}

JointPick jointOrigin(const Document& doc, const std::string& spec, const char* label) {
  if (!spec.empty() && spec.find('|') == std::string::npos)
    if (auto saved = savedJointOrigin(doc, spec, label)) return *saved;
  const auto bar1 = spec.find('|'), bar2 = spec.find('|', bar1 == std::string::npos ? 0 : bar1 + 1);
  if (spec.empty() || bar1 == std::string::npos || bar2 == std::string::npos)
    throw CommandError(std::string(label) + ": click a face, edge or point");
  JointPick out;
  out.body = spec.substr(0, bar1);
  const std::string kind = spec.substr(bar1 + 1, bar2 - bar1 - 1), ref = spec.substr(bar2 + 1);
  const auto body = doc.body(out.body);
  if (!body) throw CommandError(std::string(label) + ": body '" + out.body + "' does not exist");
  auto perpendicular = [](const gp_Dir& z) {
    const gp_Vec a = std::abs(z.Z()) < 0.9 ? gp_Vec(0, 0, 1) : gp_Vec(1, 0, 0);
    return gp_Dir(gp_Vec(z).Crossed(a));
  };
  try {
    if (kind == "face") {
      const TopoDS_Face f = TopoDS::Face(kernel::resolveFaces(body->shape, ref).front());
      BRepAdaptor_Surface s(f, true);
      GProp_GProps g;
      BRepGProp::SurfaceProperties(f, g);
      const gp_Pnt c = g.CentreOfMass();
      if (s.GetType() == GeomAbs_Plane) {
        gp_Dir n = s.Plane().Axis().Direction();
        if (f.Orientation() == TopAbs_REVERSED) n.Reverse();
        out.frame = gp_Ax3(c, n, perpendicular(n));
      } else if (s.GetType() == GeomAbs_Cylinder || s.GetType() == GeomAbs_Cone) {
        const gp_Ax1 ax = s.GetType() == GeomAbs_Cylinder ? s.Cylinder().Axis() : s.Cone().Axis();
        const gp_Vec v(ax.Location(), c);
        const gp_Pnt on = ax.Location().Translated(gp_Vec(ax.Direction()) * v.Dot(gp_Vec(ax.Direction())));
        out.frame = gp_Ax3(on, ax.Direction(), perpendicular(ax.Direction()));
      } else {
        double u0, u1, v0, v1;
        BRepTools::UVBounds(f, u0, u1, v0, v1);
        gp_Pnt p;
        gp_Vec du, dv;
        s.D1((u0 + u1) / 2, (v0 + v1) / 2, p, du, dv);
        gp_Dir n(du.Crossed(dv));
        if (f.Orientation() == TopAbs_REVERSED) n.Reverse();
        out.frame = gp_Ax3(p, n, perpendicular(n));
      }
    } else if (kind == "faceat") {
      // A snap point of a face (a corner, the middle of an edge, the centre
      // of a round edge): "x,y,z;<face>". The point nearest the stored one
      // is found again on every replay, so it follows the face.
      const auto semi = ref.find(';');
      if (semi == std::string::npos) throw CommandError(std::string(label) + ": bad face point");
      double x = 0, y = 0, z = 0;
      if (std::sscanf(ref.substr(0, semi).c_str(), "%lf,%lf,%lf", &x, &y, &z) != 3)
        throw CommandError(std::string(label) + ": bad face point");
      const TopoDS_Face f = TopoDS::Face(kernel::resolveFaces(body->shape, ref.substr(semi + 1)).front());
      const gp_Pnt at = nearestFaceSnapPoint(f, gp_Pnt(x, y, z));
      BRepAdaptor_Surface s(f, true);
      gp_Dir n = gp::DZ();
      if (s.GetType() == GeomAbs_Plane) {
        n = s.Plane().Axis().Direction();
        if (f.Orientation() == TopAbs_REVERSED) n.Reverse();
      } else if (s.GetType() == GeomAbs_Cylinder) {
        n = s.Cylinder().Axis().Direction();
      } else if (s.GetType() == GeomAbs_Cone) {
        n = s.Cone().Axis().Direction();
      } else {
        double u0, u1, v0, v1;
        BRepTools::UVBounds(f, u0, u1, v0, v1);
        gp_Pnt p;
        gp_Vec du, dv;
        s.D1((u0 + u1) / 2, (v0 + v1) / 2, p, du, dv);
        n = gp_Dir(du.Crossed(dv));
        if (f.Orientation() == TopAbs_REVERSED) n.Reverse();
      }
      out.frame = gp_Ax3(at, n, perpendicular(n));
    } else if (kind == "edge") {
      BRepAdaptor_Curve c(TopoDS::Edge(kernel::resolveEdges(body->shape, ref).front()));
      if (c.GetType() == GeomAbs_Circle) {
        const gp_Circ circ = c.Circle();
        out.frame = gp_Ax3(circ.Location(), circ.Axis().Direction(), perpendicular(circ.Axis().Direction()));
      } else {
        gp_Pnt p;
        gp_Vec t;
        c.D1((c.FirstParameter() + c.LastParameter()) / 2, p, t);
        const gp_Dir z(t);
        out.frame = gp_Ax3(p, z, perpendicular(z));
      }
    } else if (kind == "vertex") {
      const gp_Pnt p = BRep_Tool::Pnt(TopoDS::Vertex(kernel::resolveVertices(body->shape, ref).front()));
      out.frame = gp_Ax3(p, gp::DZ(), gp::DX());
    } else {
      throw CommandError(std::string(label) + ": unknown kind of pick '" + kind + "'");
    }
  } catch (const kernel::KernelError& e) {
    throw CommandError(std::string(label) + ": " + e.what());
  }
  return out;
}

// Rule Fillet: every sharp edge of a body rounded by one radius, inside
// corners (fillets), outside ones (rounds) or both. The edges are found again
// by the rule on every replay, so new edges are included.
class RuleFillet final : public Command {
public:
  RuleFillet() {
    commonDef(def_, kCmdRuleFillet, "Rule Fillet", "Rounds every sharp edge of a body (or round picked faces): "
              "inside corners, outside corners, or both.", "fillet", "Modify");
    def_.inputs = {bodyInput(),
                   choice("rule", "Rule", {"All Edges", "Between Faces"},
                          "All Edges: every sharp edge of the body. Between Faces: the sharp edges where the picked "
                          "faces meet the rest of the body."),
                   {.id = "faces", .label = "Faces", .tooltip = "Click the faces whose outline is rounded.",
                    .type = InputType::Faces, .defaultValue = std::string{}, .optional = true,
                    .visibleWhen = "rule=Between Faces"},
                   {.id = "radius", .label = "Radius", .tooltip = {}, .type = InputType::Real, .defaultValue = 0.1,
                    .unit = Unit::Millimeter, .min = 0.0, .minExclusive = true},
                   {.id = "fillets", .label = "Fillets", .tooltip = "Inside corners.", .type = InputType::Bool,
                    .defaultValue = true},
                   {.id = "rounds", .label = "Rounds", .tooltip = "Outside corners.", .type = InputType::Bool,
                    .defaultValue = true}};
  }
  const CommandDef& def() const override { return def_; }
  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    if (auto err = checkBody(in, docOf(ctx)); !err.empty()) return err;
    if (!getBool(in, "fillets") && !getBool(in, "rounds")) return "Fillets / Rounds: tick at least one";
    if (in.count("rule") && getString(in, "rule") == "Between Faces" && getString(in, "faces").empty())
      return "Faces: click the faces to round";
    return {};
  }
  void prepare(Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    defaultBody(in, doc);
    if (const auto b = doc.body(getString(in, "body")); b && in.count("faces") && !getString(in, "faces").empty()) {
      try {
        in["faces"] = kernel::completeFaceReferences(b->shape, getString(in, "faces"));
      } catch (const kernel::KernelError& e) {
        throw CommandError(std::string("Faces: ") + e.what());
      }
    }
  }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    const std::string name = bodyName(in, doc);
    const TopoDS_Shape s = doc.body(name)->shape;
    try {
      auto edges = kernel::sharpEdges(s, getBool(in, "fillets"), getBool(in, "rounds"));
      if (in.count("rule") && getString(in, "rule") == "Between Faces") {
        // Only the edges between a picked face and one that is not picked.
        const auto picked = kernel::resolveFaces(s, getString(in, "faces"));
        TopTools_IndexedDataMapOfShapeListOfShape edgeFaces;
        TopExp::MapShapesAndAncestors(s, TopAbs_EDGE, TopAbs_FACE, edgeFaces);
        auto isPicked = [&](const TopoDS_Shape& f) {
          return std::any_of(picked.begin(), picked.end(), [&](const TopoDS_Shape& p) { return p.IsSame(f); });
        };
        std::erase_if(edges, [&](const TopoDS_Shape& e) {
          const int i = edgeFaces.FindIndex(e);
          if (i == 0) return true;
          int in = 0, out = 0;
          for (TopTools_ListIteratorOfListOfShape it(edgeFaces(i)); it.More(); it.Next()) (isPicked(it.Value()) ? in : out)++;
          return in == 0 || out == 0;
        });
      }
      if (edges.empty()) throw CommandError("Rule Fillet: the body has no such edges");
      doc.replaceBody(name, kernel::filletSets(s, {{edges, getReal(in, "radius")}}));
    } catch (const kernel::KernelError& e) {
      throw CommandError(e.what());
    }
  }

private:
  CommandDef def_;
};

// Joint Origin, as in the familiar ASSEMBLE panel: a named place on a body
// (a face's centre, a circle's centre, an edge's middle, a point), moved and
// turned as needed, that joints then take by its name.
class JointOriginCmd final : public Command {
public:
  JointOriginCmd() {
    commonDef(def_, kCmdJointOrigin, "Joint Origin", "Saves a place on a body for joints: click a face, edge or point, "
              "then move or turn it.", "joint-origin", "Assemble");
    def_.inputs = {
        choice("mode", "Mode", {"Simple", "Between Two Faces"},
               "Simple: on one face, edge or point. Between Two Faces: midway between two (e.g. a slot's sides)."),
        {.id = "origin", .label = "Origin", .tooltip = "Click a face, edge or point of a body.",
         .type = InputType::JointOrigin, .defaultValue = std::string{}},
        {.id = "origin2", .label = "Second face", .tooltip = "Click the face opposite the first.",
         .type = InputType::JointOrigin, .defaultValue = std::string{}, .optional = true,
         .visibleWhen = "mode=Between Two Faces"},
        {.id = "offsetX", .label = "Offset X", .tooltip = "Along the origin's X.", .type = InputType::Real,
         .defaultValue = 0.0, .unit = Unit::Millimeter},
        {.id = "offsetY", .label = "Offset Y", .tooltip = "Along the origin's Y.", .type = InputType::Real,
         .defaultValue = 0.0, .unit = Unit::Millimeter},
        {.id = "offsetZ", .label = "Offset Z", .tooltip = "Along the origin's Z (out of the face).",
         .type = InputType::Real, .defaultValue = 0.0, .unit = Unit::Millimeter},
        {.id = "angle", .label = "Angle", .tooltip = "Turns the origin about its Z.", .type = InputType::Real,
         .defaultValue = 0.0, .unit = Unit::Degree},
        {.id = "flip", .label = "Flip", .tooltip = "Z the other way.", .type = InputType::Bool, .defaultValue = false}};
  }
  const CommandDef& def() const override { return def_; }
  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    const std::string o = getString(in, "origin");
    if (o.find('|') == std::string::npos) return "Origin: click a face, edge or point of a body";
    if (in.count("mode") && getString(in, "mode") == "Between Two Faces" &&
        (!in.count("origin2") || getString(in, "origin2").find('|') == std::string::npos))
      return "Second face: click the face opposite the first";
    try {
      (void)jointOrigin(docOf(ctx), o, "Origin");
    } catch (const CommandError& e) {
      return e.what();
    }
    return {};
  }
  // A face or edge pick becomes its full signature, so the origin finds the
  // same face again after the body changes.
  void prepare(Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    for (const char* id : {"origin", "origin2"}) {
      if (!in.count(id)) continue;
      const std::string spec = getString(in, id);
      const auto bar1 = spec.find('|'), bar2 = spec.find('|', bar1 == std::string::npos ? 0 : bar1 + 1);
      if (bar1 == std::string::npos || bar2 == std::string::npos) continue;
      const std::string body = spec.substr(0, bar1), kind = spec.substr(bar1 + 1, bar2 - bar1 - 1);
      const auto b = doc.body(body);
      if (!b) continue;
      try {
        if (kind == "face") in[id] = body + "|face|" + kernel::completeFaceReferences(b->shape, spec.substr(bar2 + 1));
        if (kind == "faceat") {   // "x,y,z;<face>": a snap point of a face (Ctrl held over it)
          const std::string rest = spec.substr(bar2 + 1);
          const auto semi = rest.find(';');
          if (semi != std::string::npos)
            in[id] = body + "|faceat|" + rest.substr(0, semi + 1) + kernel::completeFaceReferences(b->shape, rest.substr(semi + 1));
        }
        if (kind == "edge") in[id] = body + "|edge|" + kernel::completeEdgeReferences(b->shape, spec.substr(bar2 + 1));
      } catch (const kernel::KernelError& e) {
        throw CommandError(std::string("Origin: ") + e.what());
      }
    }
  }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    // Nothing is made: the origin is worked out from its inputs whenever a
    // joint (or the canvas) needs it. Checked here so a broken one shows.
    (void)jointOrigin(docOf(ctx), getString(in, "origin"), "Origin");
  }

private:
  CommandDef def_;
};

// Align, as in the familiar Modify menu: a body moved so a face, edge or
// point of it lines up with one on another body. Faces end up touching,
// facing each other (Flip: facing the same way); edges become one line;
// a point goes onto the other point, the body keeping its direction. Angle
// turns the body about the line the two now share.
class Align final : public Command {
public:
  Align() {
    commonDef(def_, kCmdAlign, "Align", "Moves a body so a face, edge or point lines up with another: click the one "
              "that moves, then where it goes.", "align", "Modify");
    def_.inputs = {
        {.id = "from", .label = "From", .tooltip = "On the body that moves: click a face, edge or point.",
         .type = InputType::JointOrigin, .defaultValue = std::string{}},
        {.id = "to", .label = "To", .tooltip = "Where it goes, on another body: a face, edge or point.",
         .type = InputType::JointOrigin, .defaultValue = std::string{}},
        {.id = "flip", .label = "Flip", .tooltip = "Faces: facing the same way instead of each other. Edges: run the other way.",
         .type = InputType::Bool, .defaultValue = false},
        {.id = "angle", .label = "Angle", .tooltip = "Turns the body about the shared line.", .type = InputType::Real,
         .defaultValue = 0.0, .unit = Unit::Degree},
        {.id = "copy", .label = "Create Copy", .tooltip = "Keep the body where it is and add an aligned copy.",
         .type = InputType::Bool, .defaultValue = false},
        choice("object", "Object", {"Bodies", "Components"},
               "Bodies: the body clicked moves. Components: its whole component moves with it.")};
  }
  const CommandDef& def() const override { return def_; }
  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    const std::string from = getString(in, "from"), to = getString(in, "to");
    if (from.empty()) return "From: click a face, edge or point on the body that moves";
    if (to.empty()) return "To: click a face, edge or point where it goes";
    const std::string b1 = from.substr(0, from.find('|')), b2 = to.substr(0, to.find('|'));
    if (!doc.body(b1)) return "From: body '" + b1 + "' does not exist";
    if (!doc.body(b2)) return "To: body '" + b2 + "' does not exist";
    if (b1 == b2) return "To: pick on another body";
    if (in.count("object") && getString(in, "object") == "Components") {
      const auto c1 = doc.componentOfBody(b1), c2 = doc.componentOfBody(b2);
      if (c1 && c2 && *c1 == *c2) return "To: pick on another component";
    }
    return {};
  }
  void prepare(Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    for (const char* id : {"from", "to"}) {
      const std::string spec = getString(in, id);
      const auto bar1 = spec.find('|'), bar2 = spec.find('|', bar1 == std::string::npos ? 0 : bar1 + 1);
      if (bar1 == std::string::npos || bar2 == std::string::npos) continue;
      const std::string body = spec.substr(0, bar1), kind = spec.substr(bar1 + 1, bar2 - bar1 - 1);
      const auto b = doc.body(body);
      if (!b) continue;
      try {
        if (kind == "face") in[id] = body + "|face|" + kernel::completeFaceReferences(b->shape, spec.substr(bar2 + 1));
        if (kind == "faceat") {   // "x,y,z;<face>": a snap point of a face (Ctrl held over it)
          const std::string rest = spec.substr(bar2 + 1);
          const auto semi = rest.find(';');
          if (semi != std::string::npos)
            in[id] = body + "|faceat|" + rest.substr(0, semi + 1) + kernel::completeFaceReferences(b->shape, rest.substr(semi + 1));
        }
        if (kind == "edge") in[id] = body + "|edge|" + kernel::completeEdgeReferences(b->shape, spec.substr(bar2 + 1));
      } catch (const kernel::KernelError& e) {
        throw CommandError(std::string(id == std::string("from") ? "From: " : "To: ") + e.what());
      }
    }
  }
  void apply(const Inputs& in, CommandContext& ctx) const override;

private:
  CommandDef def_;
};

class Joint final : public Command {
public:
  // asBuilt: the familiar As-Built Joint: the parts stay where they are; the
  // second pick only gives the joint's origin and axis (on the other part).
  explicit Joint(bool asBuilt = false) : asBuilt_(asBuilt) {
    if (asBuilt) {
      commonDef(def_, kCmdAsBuiltJoint, "As-Built Joint", "Joins two components where they are now: click the part "
                "that moves, then a face, edge or point on the other part where the joint's axis is.", "joint", "Assemble");
      def_.shortcut = "Shift+J";
    } else {
      commonDef(def_, kCmdJoint, "Joint", "Positions a component on another and sets how it may move: click a face, "
                "edge or point on the part that moves, then on the part it attaches to.", "joint", "Assemble");
      def_.shortcut = "J";
    }
    def_.inputs = {
        {.id = "origin1", .label = "Component 1", .tooltip = "The part that moves: click a face, edge or point.",
         .type = InputType::JointOrigin, .defaultValue = std::string{}},
        {.id = "origin2", .label = "Component 2", .tooltip = "The part it attaches to: click a face, edge or point.",
         .type = InputType::JointOrigin, .defaultValue = std::string{}},
        choice("type", "Type", {"Rigid", "Revolute", "Slider", "Cylindrical", "Pin-Slot", "Planar", "Ball"},
               "Rigid: fixed. Revolute: turns about the joint axis. Slider: moves along it. Cylindrical: both. "
               "Pin-Slot: turns about it and slides across (the joint's X). Planar: slides in the face, turns about "
               "its normal. Ball: turns every way about the joint origin."),
        {.id = "angle", .label = "Angle", .tooltip = "Turns component 1 about the joint axis.", .type = InputType::Real,
         .defaultValue = 0.0, .unit = Unit::Degree},
        {.id = "offset", .label = "Offset", .tooltip = "Gap between the two origins along the joint axis.",
         .type = InputType::Real, .defaultValue = 0.0, .unit = Unit::Millimeter},
        choice("flip", "Flip", {"No", "Yes"}, "Yes: component 1 faces the other way."),
        {.id = "rotation", .label = "Rotation", .tooltip = "The joint's current turn (Drive Joints changes it).",
         .type = InputType::Real, .defaultValue = 0.0, .unit = Unit::Degree,
         .visibleWhen = "type=Revolute|Cylindrical|Pin-Slot|Planar|Ball"},
        {.id = "slide", .label = "Slide", .tooltip = "The joint's current travel (Drive Joints changes it).",
         .type = InputType::Real, .defaultValue = 0.0, .unit = Unit::Millimeter,
         .visibleWhen = "type=Slider|Cylindrical|Pin-Slot|Planar"},
        {.id = "slide2", .label = "Slide 2", .tooltip = "Planar: travel along the joint's Y.", .type = InputType::Real,
         .defaultValue = 0.0, .unit = Unit::Millimeter, .visibleWhen = "type=Planar"},
        {.id = "pitch", .label = "Pitch", .tooltip = "Ball: turn about the joint's X.", .type = InputType::Real,
         .defaultValue = 0.0, .unit = Unit::Degree, .visibleWhen = "type=Ball"},
        {.id = "yaw", .label = "Yaw", .tooltip = "Ball: turn about the joint's Y.", .type = InputType::Real,
         .defaultValue = 0.0, .unit = Unit::Degree, .visibleWhen = "type=Ball"},
        // Limits, as the familiar joint's Motion Limits: the motion stops there.
        {.id = "rotationLimits", .label = "Rotation Limits", .tooltip = "Keep the turn between a minimum and a maximum.",
         .type = InputType::Bool, .defaultValue = false, .visibleWhen = "type=Revolute|Cylindrical|Pin-Slot|Planar|Ball"},
        {.id = "rotationMin", .label = "Minimum", .tooltip = {}, .type = InputType::Real, .defaultValue = 0.0,
         .unit = Unit::Degree, .visibleWhen = "rotationLimits=true"},
        {.id = "rotationMax", .label = "Maximum", .tooltip = {}, .type = InputType::Real, .defaultValue = 1.5707963267948966,
         .unit = Unit::Degree, .visibleWhen = "rotationLimits=true"},
        {.id = "slideLimits", .label = "Slide Limits", .tooltip = "Keep the travel between a minimum and a maximum.",
         .type = InputType::Bool, .defaultValue = false, .visibleWhen = "type=Slider|Cylindrical|Pin-Slot|Planar"},
        {.id = "slideMin", .label = "Minimum", .tooltip = {}, .type = InputType::Real, .defaultValue = 0.0,
         .unit = Unit::Millimeter, .visibleWhen = "slideLimits=true"},
        {.id = "slideMax", .label = "Maximum", .tooltip = {}, .type = InputType::Real, .defaultValue = 1.0,
         .unit = Unit::Millimeter, .visibleWhen = "slideLimits=true"},
    };
    if (asBuilt) {
      std::erase_if(def_.inputs, [](const InputDef& d) { return d.id == "angle" || d.id == "offset" || d.id == "flip"; });
      def_.inputs[0].tooltip = "The part that moves: click it (a face, edge or point).";
      def_.inputs[1].label = "Position";
      def_.inputs[1].tooltip = "On the other part: the joint's origin and axis (a face's normal, an edge's line).";
    }
  }
  const CommandDef& def() const override { return def_; }
  // Only input checks here: the picked geometry is found in apply(), where
  // (on replay) the parts are where they were when it was picked. Editing a
  // joint validates against the model it already moved.
  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    for (const char* id : {"origin1", "origin2"}) {
      const std::string spec = getString(in, id);
      const std::string label = id == std::string("origin1") ? "Component 1" : "Component 2";
      if (spec.empty()) return label + ": click a face, edge or point";
      if (spec.find('|') == std::string::npos) {
        if (!savedOriginBody(doc, spec)) return label + ": there is no joint origin '" + spec + "'";
        continue;
      }
      const std::string body = spec.substr(0, spec.find('|'));
      if (!doc.body(body)) return label + ": body '" + body + "' does not exist";
    }
    auto bodyOf = [&](const char* id) {
      const std::string spec = getString(in, id);
      if (spec.find('|') == std::string::npos) return savedOriginBody(doc, spec).value_or(std::string{});
      return spec.substr(0, spec.find('|'));
    };
    const std::string b1 = bodyOf("origin1"), b2 = bodyOf("origin2");
    const auto c1 = doc.componentOfBody(b1);
    if (!c1) return "Component 1: " + b1 + " is not in a component (use New Component first)";
    const auto c2 = doc.componentOfBody(b2);
    if (c2 == c1) return "Component 2: pick a different component";
    if (doc.isGrounded(*c1) && (!c2 || doc.isGrounded(*c2)))
      return "Component 1: " + *c1 + " is grounded and so is the other part; unground one of them";
    if (c2) {
      const auto locked = doc.lockedWith(*c1);
      if (std::find(locked.begin(), locked.end(), *c2) != locked.end())
        return "Component 2: " + *c2 + " is locked to " + *c1 + " by a Rigid Group";
    }
    if (flag(in, "rotationLimits") && real(in, "rotationMin") > real(in, "rotationMax"))
      return "Rotation Limits: the minimum is above the maximum";
    if (flag(in, "slideLimits") && real(in, "slideMin") > real(in, "slideMax"))
      return "Slide Limits: the minimum is above the maximum";
    return {};
  }
  // Face and edge picks become full signatures, so a replay after the parts
  // change finds the same face / edge (as Fillet and Shell do).
  void prepare(Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    for (const char* id : {"origin1", "origin2"}) {
      const std::string spec = getString(in, id);
      const auto bar1 = spec.find('|'), bar2 = spec.find('|', bar1 == std::string::npos ? 0 : bar1 + 1);
      if (bar1 == std::string::npos || bar2 == std::string::npos) continue;
      const std::string body = spec.substr(0, bar1), kind = spec.substr(bar1 + 1, bar2 - bar1 - 1);
      const auto b = doc.body(body);
      if (!b) continue;
      try {
        if (kind == "face") in[id] = body + "|face|" + kernel::completeFaceReferences(b->shape, spec.substr(bar2 + 1));
        if (kind == "faceat") {   // "x,y,z;<face>": a snap point of a face (Ctrl held over it)
          const std::string rest = spec.substr(bar2 + 1);
          const auto semi = rest.find(';');
          if (semi != std::string::npos)
            in[id] = body + "|faceat|" + rest.substr(0, semi + 1) + kernel::completeFaceReferences(b->shape, rest.substr(semi + 1));
        }
        if (kind == "edge") in[id] = body + "|edge|" + kernel::completeEdgeReferences(b->shape, spec.substr(bar2 + 1));
      } catch (const kernel::KernelError& e) {
        throw CommandError(std::string(id == std::string("origin1") ? "Component 1: " : "Component 2: ") + e.what());
      }
    }
  }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    const auto [moving, trsf] = motion(doc, in, asBuilt_);
    // The moving component, and every component locked to it by rigid groups.
    const auto comps = doc.lockedWith(moving);
    std::vector<std::string> bodies;
    for (const auto& cn : comps)
      if (const auto c = doc.component(cn))
        for (const auto& b : c->bodies)
          if (std::find(bodies.begin(), bodies.end(), b) == bodies.end()) bodies.push_back(b);
    for (const auto& name : bodies) {
      const auto b = doc.body(name);
      if (!b) continue;
      doc.replaceBody(name, BRepBuilderAPI_Transform(b->shape, trsf, true).Shape());
    }
  }

private:
  bool asBuilt_ = false;
  static double real(const Inputs& in, const char* id) { return in.count(id) ? getReal(in, id) : 0.0; }
  static bool flag(const Inputs& in, const char* id) {
    const auto it = in.find(id);
    if (it == in.end()) return false;
    if (const auto* b = std::get_if<bool>(&it->second)) return *b;
    return false;
  }
  // A drive value held inside its limits, when they are on.
  static double limited(const Inputs& in, const char* value, const char* on, const char* lo, const char* hi) {
    const double v = real(in, value);
    return flag(in, on) ? std::clamp(v, real(in, lo), real(in, hi)) : v;
  }
  // The component that moves, and how.
  static std::pair<std::string, gp_Trsf> motion(const Document& doc, const Inputs& in, bool asBuilt) {
    const JointPick a = jointOrigin(doc, getString(in, "origin1"), "Component 1");
    const JointPick b = jointOrigin(doc, getString(in, "origin2"), "Component 2");
    const auto c1 = doc.componentOfBody(a.body);
    if (!c1) throw CommandError("Component 1: " + a.body + " is not in a component (use New Component first)");
    if (doc.componentOfBody(b.body) == c1) throw CommandError("Component 2: pick a different component");
    // Bring origin 1 onto origin 2, facing it (or the same way with Flip).
    const gp_Ax3& f2 = b.frame;
    const bool flip = in.count("flip") && getString(in, "flip") == "Yes";
    const gp_Ax3 target(f2.Location(), flip ? f2.Direction() : f2.Direction().Reversed(), f2.XDirection());
    gp_Trsf place;   // as built: where it is
    if (!asBuilt) place.SetDisplacement(a.frame, target);
    const std::string type = getString(in, "type");
    const bool turns = type == "Revolute" || type == "Cylindrical" || type == "Pin-Slot" || type == "Planar" || type == "Ball";
    const double rotation = turns ? limited(in, "rotation", "rotationLimits", "rotationMin", "rotationMax") : 0.0;
    auto slid = [&](const char* id) { return limited(in, id, "slideLimits", "slideMin", "slideMax"); };
    double turn = real(in, "angle") + rotation, along = real(in, "offset");
    // Travel in the joint's own frame: along its axis (Z, away from
    // component 2) and across it (X, Y of the picked origin).
    gp_Vec shift(0, 0, 0);
    if (type == "Slider" || type == "Cylindrical") along += slid("slide");
    if (type == "Pin-Slot" || type == "Planar") shift += gp_Vec(f2.XDirection()) * slid("slide");
    if (type == "Planar") shift += gp_Vec(f2.YDirection()) * slid("slide2");
    gp_Trsf rot, move;
    rot.SetRotation(gp_Ax1(f2.Location(), target.Direction()), turn);
    if (type == "Ball") {
      // Pitch about the joint's X, then yaw about its Y, then the roll above.
      gp_Trsf pitch, yaw;
      pitch.SetRotation(gp_Ax1(f2.Location(), f2.XDirection()), real(in, "pitch"));
      yaw.SetRotation(gp_Ax1(f2.Location(), f2.YDirection()), real(in, "yaw"));
      rot.Multiply(yaw);
      rot.Multiply(pitch);
    }
    move.SetTranslation(gp_Vec(f2.Direction()) * along + shift);   // away from component 2
    gp_Trsf total = move;
    total.Multiply(rot);
    total.Multiply(place);
    // Component 1 grounded: component 2 moves the opposite way instead.
    if (doc.isGrounded(*c1)) {
      const auto c2 = doc.componentOfBody(b.body);
      if (!c2 || doc.isGrounded(*c2))
        throw CommandError("Component 1: " + *c1 + " is grounded and so is the other part; unground one of them");
      return {*c2, total.Inverted()};
    }
    return {*c1, total};
  }
  CommandDef def_;
};

class PressPull final : public Command {
public:
  PressPull() {
    commonDef(def_, kCmdPressPull, "Press Pull", "Pushes or pulls faces of a body: positive adds, negative removes. Curved faces are offset.", "presspull");
    def_.shortcut = "Q";
    def_.inputs = {
        bodyInput(),
        {.id = "faces", .label = "Faces", .tooltip = "Click the flat faces to move.", .type = InputType::Faces,
         .defaultValue = std::string{}},
        {.id = "distance", .label = "Distance", .tooltip = "Along the face's outward normal; negative pushes in.",
         .type = InputType::Real, .defaultValue = 0.1, .unit = Unit::Millimeter},
    };
  }
  const CommandDef& def() const override { return def_; }
  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    if (std::abs(getReal(in, "distance")) < 1e-9) return "Distance: must not be zero";
    return checkBody(in, docOf(ctx));
  }
  void prepare(Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    defaultBody(in, doc);
    if (const auto b = doc.body(getString(in, "body"))) {
      try {
        in["faces"] = kernel::completeFaceReferences(b->shape, getString(in, "faces"));
      } catch (const kernel::KernelError& e) {
        throw CommandError(std::string("Faces: ") + e.what());
      }
    }
  }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    const std::string name = bodyName(in, doc);
    const auto body = doc.body(name);
    try {
      const auto faces = kernel::resolveFaces(body->shape, getString(in, "faces"));
      doc.replaceBody(name, kernel::pressPull(body->shape, faces, getReal(in, "distance")));
    } catch (const kernel::KernelError& e) {
      throw CommandError(e.what());
    }
  }

private:
  CommandDef def_;
};

// ---------------------------------------------------------------------------
// SURFACE tab: commands that make and edit surface bodies (faces and open
// shells with no inside). Thicken (Create) turns their faces into solids and
// Stitch closes a watertight set into one.

void surfaceDef(CommandDef& d, const char* id, const char* name, const char* tip, const char* icon, const char* panel) {
  commonDef(d, id, name, tip, icon, panel);
  d.tab = "Surface";
}

InputDef sketchInput(const char* id = "sketch", const char* label = "Sketch",
                     const char* tip = "Empty: the most recent sketch.") {
  return InputDef{.id = id, .label = label, .tooltip = tip, .type = InputType::Sketch, .defaultValue = std::string{},
                  .optional = true};
}
InputDef profilesInput() {
  return InputDef{.id = "profiles", .label = "Profiles",
                  .tooltip = "Click regions: their outlines are used. None picked: every curve of the sketch.",
                  .type = InputType::Profiles, .defaultValue = std::string{}, .optional = true};
}

// The curves a surface feature sweeps: the outlines of the picked profiles,
// or else every (non-construction) curve of the sketch chained into wires.
std::vector<TopoDS_Shape> sketchCurves(const Document& doc, const SketchRecord& rec, const std::string& picked) {
  std::vector<TopoDS_Shape> out;
  try {
    if (!picked.empty()) {
      const SketchProfiles sp = profilesOf(doc, rec);
      for (const auto& f : pickedFaces(sp, picked, rec.name))
        for (TopExp_Explorer w(f, TopAbs_WIRE); w.More(); w.Next()) out.push_back(w.Current());
      return out;
    }
    const gp_Ax3 frame = doc.planeFrame(rec.plane, rec.offset);
    const TopoDS_Shape all = sketch::curves(sketch::Sketch::fromJson(rec.data), frame, false);
    Handle(TopTools_HSequenceOfShape) edges = new TopTools_HSequenceOfShape;
    for (TopExp_Explorer e(all, TopAbs_EDGE); e.More(); e.Next()) edges->Append(e.Current());
    if (edges->IsEmpty()) throw CommandError(rec.name + " has no curves");
    Handle(TopTools_HSequenceOfShape) wires;
    ShapeAnalysis_FreeBounds::ConnectEdgesToWires(edges, 1e-6, false, wires);
    for (int i = 1; i <= wires->Length(); ++i) out.push_back(wires->Value(i));
  } catch (const sketch::SketchError& e) {
    throw CommandError(e.what());
  } catch (const DocumentError& e) {
    throw CommandError(e.what());
  }
  return out;
}

// A surface result: one new body (several when the pieces do not touch), or
// with Operation Join stitched onto the target surface body.
const Inputs* gSurfaceInputs = nullptr;   // the running command's inputs (set by SurfaceOp)
void storeSurface(Document& doc, const TopoDS_Shape& s, const std::string& what) {
  if (s.IsNull()) throw CommandError(what + ": nothing was made");
  const Inputs* in = gSurfaceInputs;
  if (in && in->count("surfaceOp") && getString(*in, "surfaceOp") == "Join") {
    const std::string target = in->count("surfaceTarget") ? getString(*in, "surfaceTarget") : std::string();
    const auto t = doc.body(target);
    if (!t) throw CommandError("Target: choose the surface body to join to");
    if (!kernel::isSurfaceBody(t->shape)) throw CommandError("Target: '" + target + "' is a solid; join to a surface body");
    try {
      doc.replaceBody(t->name, kernel::stitch({t->shape, s}, 1e-4));
    } catch (const kernel::KernelError& e) {
      throw CommandError(e.what());
    }
    return;
  }
  doc.noteTool(s, "new", "");
  doc.addBody(doc.nextBodyName(), s);
}

// Operation, as the familiar surface tools have: a new body, or joined
// (stitched) onto another surface body.
void addSurfaceOperation(CommandDef& d) {
  d.inputs.push_back(choice("surfaceOp", "Operation", {"New Body", "Join"},
                            "New Body: a surface body of its own. Join: stitched onto the target surface."));
  d.inputs.push_back(InputDef{.id = "surfaceTarget", .label = "Target", .tooltip = "The surface body to join to.",
                              .type = InputType::Body, .defaultValue = std::string{}, .optional = true,
                              .visibleWhen = "surfaceOp=Join"});
}

// Sets the inputs storeSurface looks at for the time of one apply().
struct SurfaceOp {
  explicit SurfaceOp(const Inputs& in) { gSurfaceInputs = &in; }
  ~SurfaceOp() { gSurfaceInputs = nullptr; }
};

std::string sketchError(const Document& doc, const Inputs& in, const char* id = "sketch") {
  const std::string name = getString(in, id);
  if (!sketchFor(doc, name))
    return name.empty() ? "Sketch: there is no sketch yet; create one first" : "Sketch: '" + name + "' does not exist";
  return {};
}

class SurfaceExtrude final : public Command {
public:
  SurfaceExtrude() {
    surfaceDef(def_, kCmdSurfExtrude, "Extrude", "Sweeps sketch curves straight out into a surface: open curves "
               "become walls, closed ones open tubes.", "surf-extrude", "Create");
    def_.inputs = {sketchInput(), profilesInput(),
                   choice("direction", "Direction", {"One Side", "Two Sides", "Symmetric"},
                          "Symmetric: the distance both ways. Two Sides: a distance each way."),
                   {.id = "distance", .label = "Distance", .tooltip = "Along the sketch normal; negative: the other way.",
                    .type = InputType::Real, .defaultValue = 1.0, .unit = Unit::Millimeter},
                   {.id = "distance2", .label = "Distance (side 2)", .tooltip = {}, .type = InputType::Real,
                    .defaultValue = 1.0, .unit = Unit::Millimeter, .visibleWhen = "direction=Two Sides"}};
    addSurfaceOperation(def_);
  }
  const CommandDef& def() const override { return def_; }
  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    if (auto e = sketchError(docOf(ctx), in); !e.empty()) return e;
    if (std::abs(getReal(in, "distance")) < 1e-9) return "Distance: must not be zero";
    return {};
  }
  void prepare(Inputs& in, CommandContext& ctx) const override {
    if (getString(in, "sketch").empty())
      if (auto rec = sketchFor(docOf(ctx), "")) in["sketch"] = rec->name;
  }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    const SurfaceOp op(in);
    Document& doc = docOf(ctx);
    const auto rec = sketchFor(doc, getString(in, "sketch"));
    if (!rec) throw CommandError("Sketch: '" + getString(in, "sketch") + "' does not exist");
    const auto curves = sketchCurves(doc, *rec, getString(in, "profiles"));
    const gp_Dir n = doc.planeFrame(rec->plane, rec->offset).Direction();
    const std::string dir = getString(in, "direction");
    const double d = getReal(in, "distance");
    const double fwd = d, back = dir == "Symmetric" ? d : dir == "Two Sides" ? getReal(in, "distance2") : 0.0;
    try {
      storeSurface(doc, kernel::surfaceExtrude(curves, {n.X(), n.Y(), n.Z()}, fwd, back), "Extrude");
    } catch (const kernel::KernelError& e) {
      throw CommandError(e.what());
    }
  }

private:
  CommandDef def_;
};

class SurfaceRevolve final : public Command {
public:
  SurfaceRevolve() {
    surfaceDef(def_, kCmdSurfRevolve, "Revolve", "Turns sketch curves about an axis into a surface.", "surf-revolve", "Create");
    def_.inputs = {
        sketchInput(), profilesInput(),
        choice("axis", "Axis", {"Sketch Y axis", "Sketch X axis", "Construction line", "X", "Y", "Z", "Construction axis"},
               "Axis to turn about. Construction line: the sketch's first construction line."),
        {.id = "constructionAxis", .label = "Construction axis", .tooltip = "A construction axis (Construct panel).",
         .type = InputType::Axis, .defaultValue = std::string("Z"), .visibleWhen = "axis=Construction axis"},
        choice("direction", "Direction", {"One Side", "Symmetric"}, "Symmetric turns half the angle each way."),
        {.id = "angle", .label = "Angle", .tooltip = "360 deg for a full turn.", .type = InputType::Real,
         .defaultValue = 2 * 3.14159265358979323846, .unit = Unit::Degree}};
    addSurfaceOperation(def_);
  }
  const CommandDef& def() const override { return def_; }
  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    if (auto e = sketchError(docOf(ctx), in); !e.empty()) return e;
    if (std::abs(getReal(in, "angle")) < 1e-9) return "Angle: must not be zero";
    return {};
  }
  void prepare(Inputs& in, CommandContext& ctx) const override {
    if (getString(in, "sketch").empty())
      if (auto rec = sketchFor(docOf(ctx), "")) in["sketch"] = rec->name;
  }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    const SurfaceOp op(in);
    Document& doc = docOf(ctx);
    const auto rec = sketchFor(doc, getString(in, "sketch"));
    if (!rec) throw CommandError("Sketch: '" + getString(in, "sketch") + "' does not exist");
    const auto curves = sketchCurves(doc, *rec, getString(in, "profiles"));
    const gp_Ax1 ax = revolveAxis(doc, rec->name, getString(in, "axis"),
                                  in.count("constructionAxis") ? getString(in, "constructionAxis") : std::string());
    const gp_Pnt o = ax.Location();
    const gp_Dir d = ax.Direction();
    try {
      storeSurface(doc, kernel::surfaceRevolve(curves, {o.X(), o.Y(), o.Z()}, {d.X(), d.Y(), d.Z()},
                                               getReal(in, "angle"), getString(in, "direction") == "Symmetric"),
                   "Revolve");
    } catch (const kernel::KernelError& e) {
      throw CommandError(e.what());
    }
  }

private:
  CommandDef def_;
};

class SurfaceSweep final : public Command {
public:
  SurfaceSweep() {
    surfaceDef(def_, kCmdSurfSweep, "Sweep", "Moves the curves of one sketch along a path drawn in another.", "surf-sweep",
               "Create");
    def_.inputs = {sketchInput("sketch", "Profile sketch", "Sketch with the profile curves. Empty: the second latest."),
                   profilesInput(),
                   sketchInput("path", "Path sketch", "Sketch whose curves form the path. Empty: the latest sketch."),
                   choice("sweepType", "Type", {"Single Path", "Path + Guide Rail"},
                          "Path + Guide Rail: the curves keep facing a second curve beside the path."),
                   sketchInput("rail", "Guide rail", "Sketch whose curves form the guide rail."),
                   choice("profileScaling", "Profile Scaling", {"Scale", "Stretch", "None"},
                          "Scale: the curves grow or shrink to keep touching the rail. Stretch: they stretch toward "
                          "the rail only. None: they only turn to face it.")};
    for (auto& d : def_.inputs)
      if (d.id == "rail" || d.id == "profileScaling") d.visibleWhen = "sweepType=Path + Guide Rail";
    addSurfaceOperation(def_);
  }
  const CommandDef& def() const override { return def_; }
  static std::pair<std::string, std::string> names(const Document& doc, const Inputs& in) {
    std::string profile = getString(in, "sketch"), path = getString(in, "path");
    const auto all = doc.sketches();
    if (path.empty() && !all.empty()) path = all.back().name;
    if (profile.empty())
      for (auto it = all.rbegin(); it != all.rend(); ++it)
        if (it->name != path) {
          profile = it->name;
          break;
        }
    return {profile, path};
  }
  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    const auto [profile, path] = names(doc, in);
    if (!doc.sketch(profile)) return "Profile sketch: there is no profile sketch (Sweep needs two sketches)";
    if (!doc.sketch(path)) return "Path sketch: there is no path sketch";
    if (profile == path) return "Path sketch: must be a different sketch from the profile";
    if (railed(in)) {
      const std::string rail = in.count("rail") ? getString(in, "rail") : std::string{};
      if (rail.empty() || !doc.sketch(rail)) return "Guide rail: pick the sketch with the rail";
      if (rail == path || rail == profile) return "Guide rail: must be a sketch of its own";
    }
    return {};
  }
  static bool railed(const Inputs& in) { return in.count("sweepType") && getString(in, "sweepType") == "Path + Guide Rail"; }
  void prepare(Inputs& in, CommandContext& ctx) const override {
    const auto [profile, path] = names(docOf(ctx), in);
    in["sketch"] = profile;
    in["path"] = path;
  }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    const SurfaceOp op(in);
    Document& doc = docOf(ctx);
    const auto [profileName, pathName] = names(doc, in);
    const auto prof = doc.sketch(profileName);
    const auto path = doc.sketch(pathName);
    if (!prof || !path) throw CommandError("Sweep: missing sketch");
    try {
      const auto curves = sketchCurves(doc, *prof, getString(in, "profiles"));
      const TopoDS_Shape pc = sketch::curves(sketch::Sketch::fromJson(path->data), doc.planeFrame(path->plane, path->offset));
      std::vector<TopoDS_Shape> edges;
      for (TopExp_Explorer it(pc, TopAbs_EDGE); it.More(); it.Next()) edges.push_back(it.Current());
      if (railed(in)) {
        const auto rail = doc.sketch(getString(in, "rail"));
        if (!rail) throw CommandError("Guide rail: that sketch no longer exists");
        const TopoDS_Shape rc = sketch::curves(sketch::Sketch::fromJson(rail->data), doc.planeFrame(rail->plane, rail->offset));
        std::vector<TopoDS_Shape> railEdges;
        for (TopExp_Explorer it(rc, TopAbs_EDGE); it.More(); it.Next()) railEdges.push_back(it.Current());
        const std::string sc = in.count("profileScaling") ? getString(in, "profileScaling") : "Scale";
        const auto mode = sc == "Stretch" ? kernel::RailScaling::Stretch
                          : sc == "None"  ? kernel::RailScaling::None
                                          : kernel::RailScaling::Scale;
        storeSurface(doc, kernel::surfaceSweepRail(curves, edges, railEdges, mode), "Sweep");
        return;
      }
      storeSurface(doc, kernel::surfaceSweep(curves, edges), "Sweep");
    } catch (const kernel::KernelError& e) {
      throw CommandError(e.what());
    } catch (const sketch::SketchError& e) {
      throw CommandError(e.what());
    }
  }

private:
  CommandDef def_;
};

class SurfaceLoft final : public Command {
public:
  SurfaceLoft() {
    surfaceDef(def_, kCmdSurfLoft, "Loft", "A surface through curves in two or more sketches, in order.", "surf-loft", "Create");
    def_.inputs = {
        {.id = "sections", .label = "Profiles (sketches)",
         .tooltip = "Sketch names in order, separated by ';' (each sketch's curves, chained). Empty: every sketch.",
         .type = InputType::String, .defaultValue = std::string{}, .optional = true},
        choice("transition", "Transition", {"Smooth", "Ruled"}, "Ruled: straight between the sections."),
        {.id = "closed", .label = "Closed", .tooltip = "Back round from the last section to the first.",
         .type = InputType::Bool, .defaultValue = false},
        {.id = "rails", .label = "Rails (sketches)",
         .tooltip = "One or two sketches, separated by ';', whose curves run from the first profile to the second: "
                    "the surface's sides follow them (two profiles only).",
         .type = InputType::String, .defaultValue = std::string{}, .optional = true}};
    addSurfaceOperation(def_);
  }
  const CommandDef& def() const override { return def_; }
  static std::vector<std::string> railNames(const Inputs& in) {
    return in.count("rails") ? splitNames(getString(in, "rails")) : std::vector<std::string>{};
  }
  static std::vector<std::string> sectionNames(const Document& doc, const Inputs& in) {
    auto names = splitNames(getString(in, "sections"));
    const auto rails = railNames(in);
    if (names.empty())
      for (const auto& s : doc.sketches())
        if (std::find(rails.begin(), rails.end(), s.name) == rails.end()) names.push_back(s.name);
    return names;
  }
  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    const auto names = sectionNames(doc, in);
    if (names.size() < 2) return "Profiles: a loft needs at least two sketches";
    for (const auto& n : names)
      if (!doc.sketch(n)) return "Profiles: '" + n + "' is not a sketch";
    const auto rails = railNames(in);
    if (!rails.empty()) {
      if (rails.size() > 2) return "Rails: one or two sketches";
      if (names.size() != 2) return "Rails: a loft with rails goes between exactly two profiles";
      for (const auto& r : rails) {
        if (!doc.sketch(r)) return "Rails: '" + r + "' is not a sketch";
        if (std::find(names.begin(), names.end(), r) != names.end()) return "Rails: '" + r + "' is also a profile";
      }
    }
    return {};
  }
  void prepare(Inputs& in, CommandContext& ctx) const override {
    std::string joined;
    for (const auto& n : sectionNames(docOf(ctx), in)) joined += (joined.empty() ? "" : ";") + n;
    in["sections"] = joined;
  }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    const SurfaceOp op(in);
    Document& doc = docOf(ctx);
    std::vector<TopoDS_Shape> sections;
    for (const auto& n : sectionNames(doc, in)) {
      const auto rec = doc.sketch(n);
      if (!rec) throw CommandError("Profiles: '" + n + "' is not a sketch");
      const auto curves = sketchCurves(doc, *rec, {});
      if (curves.size() != 1) throw CommandError("Profiles: " + n + " must hold one chain of curves (it has " +
                                                 std::to_string(curves.size()) + ")");
      sections.push_back(curves.front());
    }
    try {
      if (const auto rails = railNames(in); !rails.empty()) {
        std::vector<std::vector<TopoDS_Shape>> railEdges;
        for (const auto& r : rails) {
          const auto rec = doc.sketch(r);
          if (!rec) throw CommandError("Rails: '" + r + "' is not a sketch");
          const TopoDS_Shape rc = sketch::curves(sketch::Sketch::fromJson(rec->data), doc.planeFrame(rec->plane, rec->offset));
          railEdges.emplace_back();
          for (TopExp_Explorer it(rc, TopAbs_EDGE); it.More(); it.Next()) railEdges.back().push_back(it.Current());
        }
        if (sections.size() != 2) throw CommandError("Rails: a loft with rails goes between exactly two profiles");
        storeSurface(doc, kernel::surfaceLoftRails(sections[0], sections[1], railEdges), "Loft");
        return;
      }
      storeSurface(doc, kernel::surfaceLoft(sections, getString(in, "transition") == "Ruled", getBool(in, "closed")),
                   "Loft");
    } catch (const kernel::KernelError& e) {
      throw CommandError(e.what());
    }
  }

private:
  CommandDef def_;
};

// Patch: a sketch's closed profiles become flat surfaces, or a loop of body
// edges is filled (flat when the loop is flat, else a smooth fill).
class SurfacePatch final : public Command {
public:
  SurfacePatch() {
    surfaceDef(def_, kCmdSurfPatch, "Patch", "Fills a closed boundary with a surface: click the edges round an "
               "opening, or use a sketch's closed profiles.", "patch", "Create");
    def_.inputs = {choice("source", "Boundary", {"Edges", "Sketch"}, "Edges of a body round an opening, or a sketch."),
                   bodyInput(), {.id = "edges", .label = "Edges", .tooltip = "Click the edges round the opening.",
                                 .type = InputType::Edges, .defaultValue = std::string{}, .optional = true,
                                 .visibleWhen = "source=Edges"},
                   sketchInput(), profilesInput(),
                   choice("continuity", "Continuity", {"Connected", "Tangent"},
                          "Connected: the patch only touches the faces round the opening. Tangent: it meets them "
                          "smoothly (Edges only)."),
                   {.id = "guides", .label = "Guide curves", .tooltip = "A sketch (a 3D sketch too) whose curves the "
                    "fill passes through inside the opening. Empty: none.",
                    .type = InputType::Sketch, .defaultValue = std::string{}, .optional = true,
                    .visibleWhen = "source=Edges"}};
    def_.inputs[1].visibleWhen = "source=Edges";
    def_.inputs[5].visibleWhen = "source=Edges";
    def_.inputs[3].visibleWhen = "source=Sketch";
    def_.inputs[4].visibleWhen = "source=Sketch";
    def_.inputs[4].tooltip = "Click the regions to fill. None picked: all of them.";
    addSurfaceOperation(def_);
  }
  const CommandDef& def() const override { return def_; }
  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    if (getString(in, "source") == "Sketch") return sketchError(doc, in);
    if (auto e = checkBody(in, doc); !e.empty()) return e;
    if (getString(in, "edges").empty()) return "Edges: click the edges round the opening";
    return {};
  }
  void prepare(Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    if (getString(in, "source") == "Sketch") {
      if (getString(in, "sketch").empty())
        if (auto rec = sketchFor(doc, "")) in["sketch"] = rec->name;
      return;
    }
    defaultBody(in, doc);
    if (const auto b = doc.body(getString(in, "body")); b && !getString(in, "edges").empty()) {
      try {
        in["edges"] = kernel::completeEdgeReferences(b->shape, getString(in, "edges"));
      } catch (const kernel::KernelError& e) {
        throw CommandError(std::string("Edges: ") + e.what());
      }
    }
  }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    const SurfaceOp op(in);
    Document& doc = docOf(ctx);
    try {
      if (getString(in, "source") == "Sketch") {
        const auto rec = sketchFor(doc, getString(in, "sketch"));
        if (!rec) throw CommandError("Sketch: '" + getString(in, "sketch") + "' does not exist");
        const SketchProfiles sp = profilesOf(doc, *rec);
        if (sp.profiles.empty()) throw CommandError(rec->name + " has no closed profile");
        storeSurface(doc, kernel::patch(pickedFaces(sp, getString(in, "profiles"), rec->name)), "Patch");
        return;
      }
      const TopoDS_Shape body = doc.body(bodyName(in, doc))->shape;
      const auto edges = kernel::resolveEdges(body, getString(in, "edges"));
      const bool tangent = in.count("continuity") && getString(in, "continuity") == "Tangent";
      std::vector<TopoDS_Shape> guides;
      if (in.count("guides") && !getString(in, "guides").empty()) {
        const auto g = doc.sketch(getString(in, "guides"));
        if (!g) throw CommandError("Guide curves: '" + getString(in, "guides") + "' does not exist");
        guides.push_back(sketch::curves(sketch::Sketch::fromJson(g->data), doc.planeFrame(g->plane, g->offset), false));
      }
      storeSurface(doc, tangent ? kernel::patchTangent(body, edges, guides) : kernel::patch(edges, guides), "Patch");
    } catch (const kernel::KernelError& e) {
      throw CommandError(e.what());
    } catch (const sketch::SketchError& e) {
      throw CommandError(e.what());
    }
  }

private:
  CommandDef def_;
};

// Offset: a copy of faces moved along their normals (a new surface body).
class SurfaceOffset final : public Command {
public:
  SurfaceOffset() {
    surfaceDef(def_, kCmdSurfOffset, "Offset", "Makes a surface at a distance from faces of a body.", "surf-offset",
               "Create");
    def_.inputs = {bodyInput(),
                   {.id = "faces", .label = "Faces", .tooltip = "Click the faces to offset.", .type = InputType::Faces,
                    .defaultValue = std::string{}},
                   {.id = "distance", .label = "Distance", .tooltip = "Along the faces' normals; negative: the other way.",
                    .type = InputType::Real, .defaultValue = 0.1, .unit = Unit::Millimeter}};
  }
  const CommandDef& def() const override { return def_; }
  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    if (auto err = checkBody(in, docOf(ctx)); !err.empty()) return err;
    if (getString(in, "faces").empty()) return "Faces: click the faces to offset";
    if (std::abs(getReal(in, "distance")) < 1e-9) return "Distance: must not be zero";
    return {};
  }
  void prepare(Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    defaultBody(in, doc);
    if (const auto b = doc.body(getString(in, "body"))) {
      try {
        in["faces"] = kernel::completeFaceReferences(b->shape, getString(in, "faces"));
      } catch (const kernel::KernelError& e) {
        throw CommandError(std::string("Faces: ") + e.what());
      }
    }
  }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    try {
      const auto faces = kernel::resolveFaces(doc.body(bodyName(in, doc))->shape, getString(in, "faces"));
      storeSurface(doc, kernel::offsetSurface(faces, getReal(in, "distance")), "Offset");
    } catch (const kernel::KernelError& e) {
      throw CommandError(e.what());
    }
  }

private:
  CommandDef def_;
};

// Stitch: surface bodies sewn into one along shared edges; closed: a solid.
class SurfaceStitch final : public Command {
public:
  SurfaceStitch() {
    surfaceDef(def_, kCmdSurfStitch, "Stitch", "Joins surface bodies along their shared edges into one body; a "
               "closed result becomes a solid.", "stitch", "Modify");
    def_.inputs = {{.id = "bodies", .label = "Surfaces", .tooltip = "Click the surface bodies to stitch.",
                    .type = InputType::Bodies, .defaultValue = std::string{}},
                   {.id = "tolerance", .label = "Tolerance", .tooltip = "Gaps up to this size are closed.",
                    .type = InputType::Real, .defaultValue = 0.001, .unit = Unit::Millimeter, .min = 0.0,
                    .minExclusive = true}};
  }
  const CommandDef& def() const override { return def_; }
  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    const auto names = splitNames(getString(in, "bodies"));
    if (names.empty()) return "Surfaces: click the surface bodies to stitch";
    for (const auto& n : names)
      if (!doc.body(n)) return "Surfaces: '" + n + "' does not exist";
    return {};
  }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    const auto names = splitNames(getString(in, "bodies"));
    std::vector<TopoDS_Shape> shapes;
    for (const auto& n : names) {
      const auto b = doc.body(n);
      if (!b) throw CommandError("Surfaces: '" + n + "' does not exist");
      shapes.push_back(b->shape);
    }
    TopoDS_Shape r;
    try {
      r = kernel::stitch(shapes, getReal(in, "tolerance"));
    } catch (const kernel::KernelError& e) {
      throw CommandError(e.what());
    }
    for (size_t i = 1; i < names.size(); ++i) doc.removeBody(names[i]);
    doc.replaceBody(names.front(), r);
  }

private:
  CommandDef def_;
};

// Unstitch: every face of a body becomes a surface body of its own.
class SurfaceUnstitch final : public Command {
public:
  SurfaceUnstitch() {
    surfaceDef(def_, kCmdSurfUnstitch, "Unstitch", "Takes a body apart into its faces, each a surface body.", "unstitch",
               "Modify");
    def_.inputs = {bodyInput()};
  }
  const CommandDef& def() const override { return def_; }
  std::string validate(const Inputs& in, CommandContext& ctx) const override { return checkBody(in, docOf(ctx)); }
  void prepare(Inputs& in, CommandContext& ctx) const override { defaultBody(in, docOf(ctx)); }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    const std::string name = bodyName(in, doc);
    std::vector<TopoDS_Shape> faces;
    try {
      faces = kernel::unstitch(doc.body(name)->shape);
    } catch (const kernel::KernelError& e) {
      throw CommandError(e.what());
    }
    doc.replaceBody(name, faces.front());
    for (size_t i = 1; i < faces.size(); ++i) doc.addBody(doc.nextBodyName(), faces[i]);
  }

private:
  CommandDef def_;
};

// Trim: a surface body cut by a tool (another body or a plane); the pieces
// clicked are removed.
class SurfaceTrim final : public Command {
public:
  SurfaceTrim() {
    surfaceDef(def_, kCmdSurfTrim, "Trim", "Cuts a surface with a body or a plane and removes the pieces you click.",
               "surf-trim", "Modify");
    def_.inputs = {bodyInput("body", "Surface", false),
                   choice("toolType", "Trimming Tool", {"Body", "Plane"}, "Another body, or a plane."),
                   bodyInput("tool", "Tool body", true), planeChoice("The plane that cuts the surface.", "plane"),
                   {.id = "points", .label = "Remove", .tooltip = "Click the pieces of the surface to remove.",
                    .type = InputType::String, .defaultValue = std::string{}, .optional = true}};
    def_.inputs[2].visibleWhen = "toolType=Body";
    def_.inputs[3].visibleWhen = "toolType=Plane";
  }
  const CommandDef& def() const override { return def_; }
  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    if (!doc.body(getString(in, "body"))) return "Surface: click the surface body to trim";
    if (getString(in, "toolType") == "Body") {
      if (!doc.body(getString(in, "tool"))) return "Tool body: choose the body that cuts the surface";
      if (getString(in, "tool") == getString(in, "body")) return "Tool body: must be another body";
    }
    if (getString(in, "points").empty()) return "Remove: click the pieces of the surface to remove";
    return {};
  }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    const std::string name = getString(in, "body");
    const auto b = doc.body(name);
    if (!b) throw CommandError("Surface: '" + name + "' does not exist");
    std::vector<kernel::Vec3> pts;
    for (const auto& item : splitNames(getString(in, "points"))) {
      std::vector<double> v;
      std::stringstream ss(item);
      for (std::string tok; std::getline(ss, tok, ',');) {
        try {
          v.push_back(std::stod(tok));
        } catch (...) {
          throw CommandError("Remove: bad point '" + item + "'");
        }
      }
      if (v.size() != 3) throw CommandError("Remove: bad point '" + item + "'");
      pts.push_back({v[0], v[1], v[2]});
    }
    try {
      TopoDS_Shape tool;
      if (getString(in, "toolType") == "Body") {
        const auto t = doc.body(getString(in, "tool"));
        if (!t) throw CommandError("Tool body: '" + getString(in, "tool") + "' does not exist");
        tool = t->shape;
      } else {
        const gp_Ax3 f = planeOf(doc, in);
        const gp_Pnt o = f.Location();
        const gp_Dir n = f.Direction();
        tool = kernel::planeTool({o.X(), o.Y(), o.Z()}, {n.X(), n.Y(), n.Z()}, b->shape);
      }
      doc.replaceBody(name, kernel::trimSurface(b->shape, tool, pts));
    } catch (const kernel::KernelError& e) {
      throw CommandError(e.what());
    }
  }

private:
  CommandDef def_;
};

class SurfaceExtend final : public Command {
public:
  SurfaceExtend() {
    surfaceDef(def_, kCmdSurfExtend, "Extend", "Carries open edges of a surface on along its shape (Natural) or "
               "straight on from them (Tangent).", "surf-extend", "Modify");
    def_.inputs = {bodyInput(),
                   {.id = "edges", .label = "Edges", .tooltip = "Click the open edges to extend.", .type = InputType::Edges,
                    .defaultValue = std::string{}},
                   choice("extendType", "Extend Type", {"Natural", "Tangent"},
                          "Natural: the face's own surface grows (its trims on that side come back). Tangent: a "
                          "strip carries on straight from each edge, joined on; the face keeps its trims."),
                   {.id = "distance", .label = "Distance", .tooltip = {}, .type = InputType::Real,
                    .defaultValue = 0.5, .unit = Unit::Millimeter, .min = 0.0, .minExclusive = true}};
  }
  const CommandDef& def() const override { return def_; }
  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    if (auto err = checkBody(in, docOf(ctx)); !err.empty()) return err;
    if (getString(in, "edges").empty()) return "Edges: click the open edges to extend";
    return {};
  }
  void prepare(Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    defaultBody(in, doc);
    if (const auto b = doc.body(getString(in, "body"))) {
      try {
        in["edges"] = kernel::completeEdgeReferences(b->shape, getString(in, "edges"));
      } catch (const kernel::KernelError& e) {
        throw CommandError(std::string("Edges: ") + e.what());
      }
    }
  }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    const std::string name = bodyName(in, doc);
    try {
      const TopoDS_Shape s = doc.body(name)->shape;
      const auto edges = kernel::resolveEdges(s, getString(in, "edges"));
      if (in.count("extendType") && getString(in, "extendType") == "Tangent") {
        // A tangent strip from each edge, stitched onto the surface.
        const TopoDS_Shape strips = kernel::ruledSurface(s, edges, getReal(in, "distance"), 0.0, false, false);
        doc.replaceBody(name, kernel::stitch({s, strips}, 1e-6));
        return;
      }
      doc.replaceBody(name, kernel::extendSurface(s, edges, getReal(in, "distance")));
    } catch (const kernel::KernelError& e) {
      throw CommandError(e.what());
    }
  }

private:
  CommandDef def_;
};

// Ruled: a straight strip leaving picked edges, tangent or normal to the face.
class SurfaceRuled final : public Command {
public:
  SurfaceRuled() {
    surfaceDef(def_, kCmdSurfRuled, "Ruled", "Makes a strip of surface leaving edges: carrying on along the face "
               "(Tangent) or square to it (Normal), turned by an angle.", "surf-ruled", "Create");
    def_.inputs = {bodyInput(),
                   {.id = "edges", .label = "Edges", .tooltip = "Click the edges the strip leaves from.",
                    .type = InputType::Edges, .defaultValue = std::string{}},
                   choice("ruledType", "Type", {"Tangent", "Normal", "Direction"},
                          "Tangent: carries on along the face. Normal: square to the face. Direction: along a "
                          "plane's normal, the same everywhere."),
                   {.id = "direction", .label = "Direction", .tooltip = "The strip runs along this plane's normal.",
                    .type = InputType::Plane, .defaultValue = std::string("XY"), .visibleWhen = "ruledType=Direction"},
                   {.id = "distance", .label = "Distance", .tooltip = "How far the strip reaches.",
                    .type = InputType::Real, .defaultValue = 0.5, .unit = Unit::Millimeter},
                   {.id = "angle", .label = "Angle", .tooltip = "Turns the strip about the edge.",
                    .type = InputType::Real, .defaultValue = 0.0, .unit = Unit::Degree},
                   {.id = "flip", .label = "Flip", .tooltip = "The other way.", .type = InputType::Bool,
                    .defaultValue = false}};
    addSurfaceOperation(def_);
  }
  const CommandDef& def() const override { return def_; }
  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    if (auto err = checkBody(in, docOf(ctx)); !err.empty()) return err;
    if (getString(in, "edges").empty()) return "Edges: click the edges the strip leaves from";
    if (std::abs(getReal(in, "distance")) < 1e-9) return "Distance: must not be zero";
    return {};
  }
  void prepare(Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    defaultBody(in, doc);
    if (const auto b = doc.body(getString(in, "body"))) {
      try {
        in["edges"] = kernel::completeEdgeReferences(b->shape, getString(in, "edges"));
      } catch (const kernel::KernelError& e) {
        throw CommandError(std::string("Edges: ") + e.what());
      }
    }
  }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    const SurfaceOp op(in);
    Document& doc = docOf(ctx);
    try {
      const TopoDS_Shape s = doc.body(bodyName(in, doc))->shape;
      std::optional<kernel::Vec3> dir;
      if (getString(in, "ruledType") == "Direction") {
        try {
          const gp_Dir n = doc.planeFrame(in.count("direction") ? getString(in, "direction") : std::string("XY"), 0).Direction();
          dir = kernel::Vec3{n.X(), n.Y(), n.Z()};
        } catch (const DocumentError& e) {
          throw CommandError(std::string("Direction: ") + e.what());
        }
      }
      storeSurface(doc,
                   kernel::ruledSurface(s, kernel::resolveEdges(s, getString(in, "edges")), getReal(in, "distance"),
                                        getReal(in, "angle"), getString(in, "ruledType") == "Normal",
                                        in.count("flip") && getBool(in, "flip"), dir ? &*dir : nullptr),
                   "Ruled");
    } catch (const kernel::KernelError& e) {
      throw CommandError(e.what());
    }
  }

private:
  CommandDef def_;
};

// Faces of a surface body, picked or all of them, given optional face input.
std::vector<TopoDS_Shape> optionalFaces(const TopoDS_Shape& s, const Inputs& in) {
  const std::string f = in.count("faces") ? getString(in, "faces") : std::string{};
  if (f.empty()) return {};
  return kernel::resolveFaces(s, f);
}
void completeOptionalFaces(Inputs& in, const Document& doc) {
  if (const auto b = doc.body(getString(in, "body")); b && in.count("faces") && !getString(in, "faces").empty()) {
    try {
      in["faces"] = kernel::completeFaceReferences(b->shape, getString(in, "faces"));
    } catch (const kernel::KernelError& e) {
      throw CommandError(std::string("Faces: ") + e.what());
    }
  }
}

class SurfaceReverseNormal final : public Command {
public:
  SurfaceReverseNormal() {
    surfaceDef(def_, kCmdSurfReverseNormal, "Reverse Normal", "Turns a surface body's faces over so their front "
               "faces the other way (it decides the side Thicken and Offset grow to).", "surf-reverse", "Modify");
    def_.inputs = {bodyInput("body", "Surface", true),
                   {.id = "faces", .label = "Faces", .tooltip = "None picked: every face of the body.",
                    .type = InputType::Faces, .defaultValue = std::string{}, .optional = true}};
  }
  const CommandDef& def() const override { return def_; }
  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    if (auto err = checkBody(in, doc); !err.empty()) return err;
    if (const auto b = doc.body(bodyName(in, doc)); b && !kernel::isSurfaceBody(b->shape))
      return "Surface: '" + b->name + "' is a solid; only surface bodies can be turned over";
    return {};
  }
  void prepare(Inputs& in, CommandContext& ctx) const override {
    defaultBody(in, docOf(ctx));
    completeOptionalFaces(in, docOf(ctx));
  }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    const std::string name = bodyName(in, doc);
    try {
      const TopoDS_Shape s = doc.body(name)->shape;
      doc.replaceBody(name, kernel::reverseNormal(s, optionalFaces(s, in)));
    } catch (const kernel::KernelError& e) {
      throw CommandError(e.what());
    }
  }

private:
  CommandDef def_;
};

class SurfaceUntrim final : public Command {
public:
  SurfaceUntrim() {
    surfaceDef(def_, kCmdSurfUntrim, "Untrim", "Fills the holes in surface faces, or takes faces back out to the "
               "full extent of their surface.", "surf-untrim", "Modify");
    def_.inputs = {bodyInput("body", "Surface", true),
                   {.id = "faces", .label = "Faces", .tooltip = "None picked: every face of the body.",
                    .type = InputType::Faces, .defaultValue = std::string{}, .optional = true},
                   choice("loops", "Loop Type", {"Internal Loops", "All"},
                          "Internal Loops: fills holes. All: the face's whole surface, its outer edge too.")};
  }
  const CommandDef& def() const override { return def_; }
  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    if (auto err = checkBody(in, doc); !err.empty()) return err;
    if (const auto b = doc.body(bodyName(in, doc)); b && !kernel::isSurfaceBody(b->shape))
      return "Surface: '" + b->name + "' is a solid; only surface bodies can be untrimmed";
    return {};
  }
  void prepare(Inputs& in, CommandContext& ctx) const override {
    defaultBody(in, docOf(ctx));
    completeOptionalFaces(in, docOf(ctx));
  }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    const std::string name = bodyName(in, doc);
    try {
      const TopoDS_Shape s = doc.body(name)->shape;
      doc.replaceBody(name, kernel::untrim(s, optionalFaces(s, in), getString(in, "loops") == "All"));
    } catch (const kernel::KernelError& e) {
      throw CommandError(e.what());
    }
  }

private:
  CommandDef def_;
};


// ---------------------------------------------------------------------------
// SHEET METAL tab. A sheet body carries its rules (thickness, bend radius,
// K-factor) and its walls (each with the move that lays it flat) as JSON, and
// its flat pattern; Edge Flange grows both, Flat Pattern shows the flat one.

void sheetDef(CommandDef& d, const char* id, const char* name, const char* tip, const char* icon, const char* panel) {
  commonDef(d, id, name, tip, icon, panel);
  d.tab = "Sheet Metal";
}

using Json = nlohmann::json;

Json trsfJson(const gp_Trsf& t) {
  Json m = Json::array();
  for (int r = 1; r <= 3; ++r)
    for (int c = 1; c <= 4; ++c) m.push_back(t.Value(r, c));
  return m;
}
gp_Trsf trsfOf(const Json& m) {
  gp_Trsf t;
  if (!m.is_array() || m.size() != 12) return t;
  t.SetValues(m[0], m[1], m[2], m[3], m[4], m[5], m[6], m[7], m[8], m[9], m[10], m[11]);
  return t;
}
Json vecJson(const gp_XYZ& v) { return Json::array({v.X(), v.Y(), v.Z()}); }
gp_XYZ xyzOf(const Json& v) { return v.is_array() && v.size() == 3 ? gp_XYZ(v[0], v[1], v[2]) : gp_XYZ(); }
gp_XYZ xyzOf(const kernel::Vec3& v) { return gp_XYZ(v.x, v.y, v.z); }

class SheetFlange final : public Command {
public:
  SheetFlange() {
    sheetDef(def_, kCmdSheetFlange, "Flange", "Makes a sheet metal body from sketch profiles: the sheet's thickness, "
             "bend radius and K-factor are its rules.", "sheet-flange", "Create");
    def_.inputs = {sketchInput(),
                   {.id = "profiles", .label = "Profiles", .tooltip = "Click regions of the sketch. None picked: all of them.",
                    .type = InputType::Profiles, .defaultValue = std::string{}, .optional = true},
                   {.id = "thickness", .label = "Thickness", .tooltip = "Sheet metal rule: the sheet's thickness.",
                    .type = InputType::Real, .defaultValue = 0.1, .unit = Unit::Millimeter, .min = 0.0, .minExclusive = true},
                   {.id = "bendRadius", .label = "Bend Radius", .tooltip = "Sheet metal rule: inside radius of the bends.",
                    .type = InputType::Real, .defaultValue = 0.1, .unit = Unit::Millimeter, .min = 0.0},
                   {.id = "kFactor", .label = "K-Factor", .tooltip = "Sheet metal rule: where the neutral layer lies "
                    "(0 inside .. 1 outside); sets how long bends are when flat.",
                    .type = InputType::Real, .defaultValue = 0.44, .unit = Unit::None, .min = 0.0, .max = 1.0},
                   {.id = "flip", .label = "Flip", .tooltip = "Grow the sheet the other way from the sketch.",
                    .type = InputType::Bool, .defaultValue = false}};
  }
  const CommandDef& def() const override { return def_; }
  std::string validate(const Inputs& in, CommandContext& ctx) const override { return sketchError(docOf(ctx), in); }
  void prepare(Inputs& in, CommandContext& ctx) const override {
    if (getString(in, "sketch").empty())
      if (auto rec = sketchFor(docOf(ctx), "")) in["sketch"] = rec->name;
  }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    const auto rec = sketchFor(doc, getString(in, "sketch"));
    if (!rec) throw CommandError("Sketch: '" + getString(in, "sketch") + "' does not exist");
    SketchProfiles sp;
    try {
      sp = profilesOf(doc, *rec);
    } catch (const sketch::SketchError& e) {
      throw CommandError(e.what());
    }
    if (sp.profiles.empty()) throw CommandError(rec->name + " has no closed profile");
    const auto faces = pickedFaces(sp, getString(in, "profiles"), rec->name);
    const gp_Dir n = sp.frame.Direction();
    const double t = getReal(in, "thickness");
    TopoDS_Shape plate;
    try {
      plate = kernel::sheetBase(faces, {n.X(), n.Y(), n.Z()}, t, getBool(in, "flip"));
    } catch (const kernel::KernelError& e) {
      throw CommandError(e.what());
    }
    const std::string name = doc.nextBodyName();
    doc.noteTool(plate, "new", "");
    doc.addBody(name, plate);
    const auto c = kernel::massProperties(plate).centerOfMass;
    Json js = {{"t", t}, {"r", getReal(in, "bendRadius")}, {"k", getReal(in, "kFactor")},
               {"walls", Json::array({{{"n", vecJson(n.XYZ())}, {"c", vecJson(gp_XYZ(c.x, c.y, c.z))},
                                       {"m", trsfJson(gp_Trsf())}}})}};
    doc.setBodySheet(name, js.dump(), plate, plate);
  }

private:
  CommandDef def_;
};

// Contour Flange: a sheet bent along an open chain of lines in a sketch.
class SheetContourFlange final : public Command {
public:
  SheetContourFlange() {
    sheetDef(def_, kCmdSheetContourFlange, "Contour Flange", "Makes a sheet metal body along an open profile of lines "
             "(an L, a U, a Z ...): each corner becomes a bend.", "sheet-contour", "Create");
    def_.inputs = {sketchInput(),
                   choice("extent", "Direction", {"One Side", "Symmetric"},
                          "One Side: carried from the sketch one way. Symmetric: half the distance each way."),
                   {.id = "distance", .label = "Distance", .tooltip = "How far the profile is carried, square to its sketch.",
                    .type = InputType::Real, .defaultValue = 1.0, .unit = Unit::Millimeter},
                   choice("side", "Side", {"Side 1", "Side 2"},
                          "Which side of the profile the material goes (Side 1: its left, seen from above the sketch)."),
                   {.id = "thickness", .label = "Thickness", .tooltip = "Sheet metal rule: the sheet's thickness.",
                    .type = InputType::Real, .defaultValue = 0.1, .unit = Unit::Millimeter, .min = 0.0, .minExclusive = true},
                   {.id = "bendRadius", .label = "Bend Radius", .tooltip = "Sheet metal rule: inside radius of the bends.",
                    .type = InputType::Real, .defaultValue = 0.1, .unit = Unit::Millimeter, .min = 0.0},
                   {.id = "kFactor", .label = "K-Factor", .tooltip = "Sheet metal rule: where the neutral layer lies "
                    "(0 inside .. 1 outside); sets how long bends are when flat.",
                    .type = InputType::Real, .defaultValue = 0.44, .unit = Unit::None, .min = 0.0, .max = 1.0},
                   {.id = "flip", .label = "Flip", .tooltip = "Carry the profile the other way.", .type = InputType::Bool,
                    .defaultValue = false, .visibleWhen = "extent=One Side"}};
  }
  const CommandDef& def() const override { return def_; }
  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    if (std::abs(getReal(in, "distance")) < 1e-9) return "Distance: must not be zero";
    return sketchError(docOf(ctx), in);
  }
  void prepare(Inputs& in, CommandContext& ctx) const override {
    if (getString(in, "sketch").empty())
      if (auto rec = sketchFor(docOf(ctx), "")) in["sketch"] = rec->name;
  }
  // The sketch's (non-construction) lines as one open chain, in order.
  static std::vector<kernel::Vec3> chain(const Document& doc, const SketchRecord& rec) {
    const sketch::Sketch sk = sketch::Sketch::fromJson(rec.data);
    const gp_Ax3 frame = doc.planeFrame(rec.plane, rec.offset);
    std::vector<std::pair<int, int>> lines;
    for (const auto& e : sk.entities) {
      if (e.construction || e.projected) continue;
      if (e.type != sketch::EntityType::Line)
        throw CommandError(rec.name + ": a contour flange profile is made of lines only");
      lines.emplace_back(e.a, e.b);
    }
    if (lines.empty()) throw CommandError(rec.name + " has no lines");
    // Points match by place (lines drawn end to end may not share a point).
    auto at = [&](int i) { return std::make_pair(sk.points[i].x, sk.points[i].y); };
    auto same = [&](int i, int j) {
      return std::hypot(sk.points[i].x - sk.points[j].x, sk.points[i].y - sk.points[j].y) < 1e-7;
    };
    auto degree = [&](int pt) {
      int d = 0;
      for (const auto& [a, b] : lines) d += same(a, pt) + same(b, pt);
      return d;
    };
    int start = -1;
    for (const auto& [a, b] : lines) {
      if (degree(a) > 2 || degree(b) > 2) throw CommandError(rec.name + ": the lines branch; draw one open profile");
      if (start < 0 && degree(a) == 1) start = a;
      if (start < 0 && degree(b) == 1) start = b;
    }
    if (start < 0) throw CommandError(rec.name + ": the profile is closed; use Flange for a closed shape");
    std::vector<int> order{start};
    std::vector<bool> used(lines.size(), false);
    for (size_t k = 0; k < lines.size(); ++k) {
      bool found = false;
      for (size_t i = 0; i < lines.size() && !found; ++i) {
        if (used[i]) continue;
        const auto [a, b] = lines[i];
        if (same(a, order.back())) order.push_back(b), found = true;
        else if (same(b, order.back())) order.push_back(a), found = true;
        if (found) used[i] = true;
      }
      if (!found) throw CommandError(rec.name + ": the lines do not join into one profile");
    }
    std::vector<kernel::Vec3> out;
    for (int i : order) {
      const auto [x, y] = at(i);
      const gp_Pnt p = sketch::toWorld(frame, x, y);
      out.push_back({p.X(), p.Y(), p.Z()});
    }
    return out;
  }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    const auto rec = sketchFor(doc, getString(in, "sketch"));
    if (!rec) throw CommandError("Sketch: '" + getString(in, "sketch") + "' does not exist");
    kernel::ContourFlange cf;
    const double t = getReal(in, "thickness"), r = getReal(in, "bendRadius"), k = getReal(in, "kFactor");
    try {
      const gp_Dir n = doc.planeFrame(rec->plane, rec->offset).Direction();
      auto points = chain(doc, *rec);
      const bool symmetric = in.count("extent") && getString(in, "extent") == "Symmetric";
      if (symmetric)   // the profile moved back half the distance, carried the whole way
        for (auto& p : points) {
          const double h = getReal(in, "distance") / 2;
          p = {p.x - n.X() * h, p.y - n.Y() * h, p.z - n.Z() * h};
        }
      cf = kernel::contourFlange(points, {n.X(), n.Y(), n.Z()}, t, r, k, getReal(in, "distance"),
                                 getString(in, "side") == "Side 2", !symmetric && getBool(in, "flip"));
    } catch (const kernel::KernelError& e) {
      throw CommandError(e.what());
    } catch (const sketch::SketchError& e) {
      throw CommandError(e.what());
    } catch (const DocumentError& e) {
      throw CommandError(e.what());
    }
    const std::string name = doc.nextBodyName();
    doc.noteTool(cf.folded, "new", "");
    doc.addBody(name, cf.folded);
    Json walls = Json::array(), bends = Json::array();
    for (const auto& w : cf.walls) {
      Json m = Json::array();
      for (double v : w.toFlat) m.push_back(v);
      Json wj = {{"n", vecJson(xyzOf(w.normal))}, {"c", vecJson(xyzOf(w.centre))}, {"m", m}};
      if (w.bendLength > 1e-12)   // the bend before it (see the Edge Flange's)
        wj["bend"] = {{"p", static_cast<int>(walls.size()) - 1}, {"a", vecJson(xyzOf(w.bendA))},
                      {"b", vecJson(xyzOf(w.bendB))}, {"s", vecJson(xyzOf(w.bendS))},
                      {"n", vecJson(xyzOf(w.bendN))}, {"L", w.bendLength},
                      {"ap", vecJson(xyzOf(w.bendAxisPoint))}, {"ad", vecJson(xyzOf(w.bendAxisDir))},
                      {"turn", w.bendTurn}};
      walls.push_back(wj);
    }
    for (const auto& [a, b] : cf.bendLines) bends.push_back({a.x, a.y, a.z, b.x, b.y, b.z});
    const Json js = {{"t", t}, {"r", r}, {"k", k}, {"walls", walls}, {"bends", bends}};
    doc.setBodySheet(name, js.dump(), cf.flat, cf.folded);
  }

private:
  CommandDef def_;
};

Json sheetOf(const Document& doc, const std::string& body) {
  const auto b = doc.body(body);
  if (!b || b->sheet.empty()) throw CommandError("Body: '" + body + "' is not a sheet metal body (make it with Flange)");
  try {
    return Json::parse(b->sheet);
  } catch (const std::exception&) {
    throw CommandError("Body: its sheet metal data is damaged");
  }
}

class SheetEdgeFlange final : public Command {
public:
  SheetEdgeFlange() {
    sheetDef(def_, kCmdSheetEdgeFlange, "Edge Flange", "Bends a wall up from straight edges of a sheet: click the "
             "edges, set the height and angle.", "sheet-edge-flange", "Create");
    def_.inputs = {bodyInput(),
                   {.id = "edges", .label = "Edges", .tooltip = "Click straight edges along the sheet's sides.",
                    .type = InputType::Edges, .defaultValue = std::string{}},
                   {.id = "height", .label = "Height", .tooltip = "Length of the straight wall after the bend.",
                    .type = InputType::Real, .defaultValue = 1.0, .unit = Unit::Millimeter, .min = 0.0},
                   {.id = "angle", .label = "Bend Angle", .tooltip = "90 deg: square to the sheet.",
                    .type = InputType::Real, .defaultValue = 3.14159265358979323846 / 2, .unit = Unit::Degree,
                    .min = 0.0, .max = 3.14159265358979323846, .minExclusive = true},
                   {.id = "flip", .label = "Flip", .tooltip = "Bend toward the face the edge is on instead of away.",
                    .type = InputType::Bool, .defaultValue = false},
                   choice("width", "Width", {"Full", "Offsets"},
                          "Full: the whole edge. Offsets: stop short of each end of the edge."),
                   {.id = "offset1", .label = "Offset (start)", .tooltip = "How far from the edge's start the flange begins.",
                    .type = InputType::Real, .defaultValue = 0.0, .unit = Unit::Millimeter, .min = 0.0,
                    .visibleWhen = "width=Offsets"},
                   {.id = "offset2", .label = "Offset (end)", .tooltip = "How far from the edge's end the flange stops.",
                    .type = InputType::Real, .defaultValue = 0.0, .unit = Unit::Millimeter, .min = 0.0,
                    .visibleWhen = "width=Offsets"},
                   choice("cornerRelief", "Corner", {"None", "Round", "Square", "Close", "Miter"},
                          "Where this flange meets an earlier one at a corner: cut a round or square relief through "
                          "the corner so the bends do not tear, Close it (the flanges carried on past the corner "
                          "until their bends and walls meet), or Miter it (closed, then a gap cut along the "
                          "corner's diagonal: Corner Size wide, else the thickness)."),
                   {.id = "reliefSize", .label = "Corner Size", .tooltip = "Across the relief (0: twice the bend "
                    "radius plus thickness, the whole bend), or the miter's gap (0: the thickness).",
                    .type = InputType::Real, .defaultValue = 0.0, .unit = Unit::Millimeter, .min = 0.0,
                    .visibleWhen = "cornerRelief=Round|Square|Miter"}};
  }
  const CommandDef& def() const override { return def_; }
  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    if (auto err = checkBody(in, doc); !err.empty()) return err;
    const std::string name = getString(in, "body").empty() ? doc.bodies().back().name : getString(in, "body");
    if (const auto b = doc.body(name); b && b->sheet.empty())
      return "Body: '" + name + "' is not a sheet metal body (make it with Flange)";
    if (const auto b = doc.body(name); b && b->sheet.find("\"unfold\"") != std::string::npos)
      return "Body: '" + name + "' is unfolded; Refold it first";
    if (getString(in, "edges").empty()) return "Edges: click the edges to flange";
    return {};
  }
  void prepare(Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    defaultBody(in, doc);
    if (const auto b = doc.body(getString(in, "body"))) {
      try {
        in["edges"] = kernel::completeEdgeReferences(b->shape, getString(in, "edges"));
      } catch (const kernel::KernelError& e) {
        throw CommandError(std::string("Edges: ") + e.what());
      }
    }
  }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    const std::string name = bodyName(in, doc);
    Json js = sheetOf(doc, name);
    const double t = js.value("t", 0.1), r = js.value("r", 0.1), k = js.value("k", 0.44);
    TopoDS_Shape shape = doc.body(name)->shape;
    TopoDS_Shape flat = doc.body(name)->flat;
    const TopoDS_Shape before = shape;
    const TopoDS_Shape nominalBefore = doc.body(name)->sheetFolded.IsNull() ? before : doc.body(name)->sheetFolded;
    std::vector<TopoDS_Shape> edges;
    try {
      edges = kernel::resolveEdges(shape, getString(in, "edges"));
    } catch (const kernel::KernelError& e) {
      throw CommandError(std::string("Edges: ") + e.what());
    }
    // Each edge is found again (by its middle) on the body as the flanges
    // before it left it.
    std::vector<std::pair<kernel::Vec3, gp_Dir>> marks;
    for (const auto& e : edges) {
      BRepAdaptor_Curve c(TopoDS::Edge(e));
      if (c.GetType() != GeomAbs_Line) throw CommandError("Edges: only straight edges can be flanged");
      marks.push_back({kernel::edgeMidpoint(e), c.Line().Direction()});
    }
    const double height = getReal(in, "height"), angle = getReal(in, "angle");
    std::vector<TopoDS_Shape> reliefs;
    for (const auto& [mid, dir] : marks) {
      TopoDS_Shape edge;
      for (const auto& cand : kernel::edgesNear(shape, {mid}, 1e-4)) {
        BRepAdaptor_Curve c(TopoDS::Edge(cand));
        if (c.GetType() == GeomAbs_Line && c.Line().Direction().IsParallel(dir, 1e-6)) {
          edge = cand;
          break;
        }
      }
      if (edge.IsNull()) throw CommandError("Edges: an edge is no longer on the body (two flanges on one edge?)");
      kernel::EdgeFlange ef;
      // The flange's ends: short of the edge's ends (Offsets), or, closing a
      // corner, carried on past an end that meets an earlier flange.
      const bool partial = in.count("width") && getString(in, "width") == "Offsets";
      double o1 = partial ? getReal(in, "offset1") : 0.0, o2 = partial ? getReal(in, "offset2") : 0.0;
      // Close / Miter: at each end that meets an earlier flange's end, this
      // flange carried on past the corner, and the earlier one's last r of
      // bend and wall copied on past its end, so the walls meet.
      struct Closing {
        gp_Pnt q;        // the corner
        gp_Dir along1;   // the earlier flange's edge, from the corner
        gp_Dir along2;   // this flange's edge, from the corner
      };
      std::vector<Closing> closings;
      const std::string corner = in.count("cornerRelief") ? getString(in, "cornerRelief") : "None";
      if (corner == "Close" || corner == "Miter") {
        BRepAdaptor_Curve ec(TopoDS::Edge(edge));
        const gp_Pnt q0 = ec.Value(ec.FirstParameter()), q1 = ec.Value(ec.LastParameter());
        auto meets = [&](const gp_Pnt& q, const gp_Pnt& other) -> bool {
          for (const Json& f : js.value("flangeEdges", Json::array())) {
            const gp_Pnt fa(xyzOf(f["a"])), fb(xyzOf(f["b"]));
            const gp_Pnt far = q.Distance(fa) < 1e-6 ? fb : q.Distance(fb) < 1e-6 ? fa : q;
            if (far.Distance(q) < 1e-9) continue;
            closings.push_back({q, gp_Dir(gp_Vec(q, far)), gp_Dir(gp_Vec(q, other))});
            return true;
          }
          return false;
        };
        if (std::abs(o1) < 1e-12 && meets(q0, q1)) o1 = -(r + t);
        if (std::abs(o2) < 1e-12 && meets(q1, q0)) o2 = -(r + t);
      }
      // The earlier flanges' last r, taken before this one is added.
      std::vector<std::pair<TopoDS_Shape, gp_Vec>> fillers;
      for (const auto& c : closings) {
        const gp_Dir out1 = gp_Dir(-gp_Vec(c.along2));   // away from the base, square-ish to the earlier edge
        gp_Dir n = gp_Dir(gp_Vec(c.along1).Crossed(gp_Vec(out1)));
        const double big = 1000.0;
        // A box from the corner: r along the earlier edge, out past it, both ways along n.
        gp_Dir y = n.Crossed(c.along1);
        if (gp_Vec(y).Dot(gp_Vec(out1)) < 0) n.Reverse(), y = n.Crossed(c.along1);
        const TopoDS_Shape box =
            BRepPrimAPI_MakeBox(gp_Ax2(c.q.Translated(-gp_Vec(n) * big), n, c.along1), r, big, 2 * big).Shape();
        try {
          const TopoDS_Shape slice = kernel::boolean(kernel::BooleanOp::Intersect, shape, box);
          fillers.push_back({slice, -gp_Vec(c.along1) * r});
        } catch (const kernel::KernelError&) {
        }
      }
      try {
        ef = kernel::edgeFlange(shape, edge, t, r, angle, height, getBool(in, "flip"), o1, o2);
      } catch (const kernel::KernelError& e) {
        throw CommandError(e.what());
      }
      shape = ef.folded;
      // The wall the edge is on: facing the same way, the edge within a
      // sheet's thickness of its middle layer, the nearest.
      const gp_XYZ pn = xyzOf(ef.parentNormal), pp = xyzOf(ef.parentPoint);
      int best = -1;
      double bestD = 1e300;
      for (size_t i = 0; i < js["walls"].size(); ++i) {
        const Json& w = js["walls"][i];
        const gp_XYZ n = xyzOf(w["n"]), c = xyzOf(w["c"]);
        if (std::abs(n.Dot(pn)) < 0.999) continue;
        if (std::abs((pp - c).Dot(n)) > t * 1.01 + 1e-6) continue;
        const double d = (pp - c).Modulus();
        if (d < bestD) {
          bestD = d;
          best = static_cast<int>(i);
        }
      }
      const gp_Trsf parent = best >= 0 ? trsfOf(js["walls"][best]["m"]) : gp_Trsf();
      // Flat: the side strip runs on straight for the bend's length on the
      // neutral layer, then the wall's height.
      const double bendLength = std::abs(ef.turn) * (r + k * t);
      const gp_XYZ sn = xyzOf(ef.sideNormal);
      gp_Dir flatDir = gp_Dir(sn).Transformed(parent);
      try {
        const TopoDS_Shape sideFlat = BRepBuilderAPI_Transform(ef.side, parent, true).Shape();
        flat = kernel::fuseSheet(flat, kernel::flatStrip(sideFlat, {flatDir.X(), flatDir.Y(), flatDir.Z()},
                                                         bendLength + height));
      } catch (const kernel::KernelError& e) {
        throw CommandError(e.what());
      }
      // Close / Miter: the earlier flanges carried on by r (folded and flat);
      // Miter then cuts a gap along the corner's diagonal, outside the base.
      for (size_t i = 0; i < closings.size(); ++i) {
        const auto& c = closings[i];
        try {
          if (i < fillers.size()) {
            gp_Trsf mv;
            mv.SetTranslation(fillers[i].second);
            shape = kernel::fuseSheet(shape, BRepBuilderAPI_Transform(fillers[i].first, mv, true).Shape());
            // On the flat: the same slice of the earlier strip, laid flat with the parent wall.
            const gp_Pnt fq = c.q.Transformed(parent);
            const gp_Dir f1 = c.along1.Transformed(parent), fout = gp_Dir(-gp_Vec(c.along2)).Transformed(parent);
            gp_Dir fn = gp_Dir(gp_Vec(f1).Crossed(gp_Vec(fout)));
            const double big = 1000.0;
            const TopoDS_Shape fbox =
                BRepPrimAPI_MakeBox(gp_Ax2(fq.Translated(-gp_Vec(fn) * big), fn, f1), r, big, 2 * big).Shape();
            try {
              const TopoDS_Shape fslice = kernel::boolean(kernel::BooleanOp::Intersect, flat, fbox);
              gp_Trsf fmv;
              fmv.SetTranslation(-gp_Vec(f1) * r);
              flat = kernel::fuseSheet(flat, BRepBuilderAPI_Transform(fslice, fmv, true).Shape());
            } catch (const kernel::KernelError&) {
            }
          }
          if (corner == "Miter") {
            const double gap = getReal(in, "reliefSize") > 1e-9 ? getReal(in, "reliefSize") : t;
            auto slot = [&](const gp_Pnt& q, const gp_Dir& u1, const gp_Dir& u2, const gp_Dir& up) {
              const gp_Dir diag(-gp_Vec(u1) - gp_Vec(u2));
              gp_Dir side = up.Crossed(diag);
              const double big = 1000.0;
              return BRepPrimAPI_MakeBox(
                         gp_Ax2(q.Translated(-gp_Vec(side) * (gap / 2) - gp_Vec(up) * big), up, diag), big, gap, 2 * big)
                  .Shape();
            };
            const gp_Dir up(gp_Vec(c.along1).Crossed(gp_Vec(c.along2)));
            shape = kernel::boolean(kernel::BooleanOp::Cut, shape, slot(c.q, c.along1, c.along2, up));
            flat = kernel::boolean(kernel::BooleanOp::Cut, flat,
                                   slot(c.q.Transformed(parent), c.along1.Transformed(parent),
                                        c.along2.Transformed(parent), up.Transformed(parent)));
          }
        } catch (const kernel::KernelError& e) {
          throw CommandError(std::string("Corner: ") + e.what());
        }
      }
      // The new wall's move to flat: unbend it, slide it past the bend, then
      // as its parent wall.
      gp_Trsf unbend, slide;
      unbend.SetRotation(gp_Ax1(gp_Pnt(xyzOf(ef.axisPoint)), gp_Dir(xyzOf(ef.axisDir))), -ef.turn);
      slide.SetTranslation(gp_Vec(gp_Dir(sn)) * bendLength);
      const gp_Trsf toFlat = parent * slide * unbend;
      // The bend's centre line on the flat: the picked edge laid flat with its
      // wall, then half the bend along.
      Json bendJs;
      {
        BRepAdaptor_Curve ec(TopoDS::Edge(edge));
        const gp_Vec half = gp_Vec(flatDir) * (bendLength / 2);
        gp_Pnt e0 = ec.Value(ec.FirstParameter()), e1 = ec.Value(ec.LastParameter());
        {
          const gp_Vec u(e0, e1);
          const double len = u.Magnitude();
          e0.Translate(u * (o1 / len));
          e1.Translate(-u * (o2 / len));
        }
        const gp_Pnt a = e0.Transformed(parent).Translated(half);
        const gp_Pnt b = e1.Transformed(parent).Translated(half);
        if (!js.contains("bends")) js["bends"] = Json::array();
        js["bends"].push_back({a.X(), a.Y(), a.Z(), b.X(), b.Y(), b.Z()});
        // The bend as it lies on the flat, so Refold can wrap a cut made
        // across it: its strip (from the edge, along flatDir) and its axis.
        const gp_Pnt ap = gp_Pnt(xyzOf(ef.axisPoint)).Transformed(parent);
        const gp_Dir ad = gp_Dir(xyzOf(ef.axisDir)).Transformed(parent);
        const gp_Dir fn = gp_Dir(pn).Transformed(parent);
        bendJs = {{"p", best}, {"a", vecJson(e0.Transformed(parent).XYZ())}, {"b", vecJson(e1.Transformed(parent).XYZ())},
                  {"s", vecJson(flatDir.XYZ())}, {"n", vecJson(fn.XYZ())}, {"L", bendLength},
                  {"ap", vecJson(ap.XYZ())}, {"ad", vecJson(ad.XYZ())}, {"turn", ef.turn}};
      }
      js["walls"].push_back({{"n", vecJson(xyzOf(ef.faceNormal))}, {"c", vecJson(xyzOf(ef.wallCentre))},
                             {"m", trsfJson(toFlat)}, {"bend", bendJs}});
      // Corner relief: where this flange's edge ends on an earlier flange's
      // edge end (on the same face), a cut through the corner, folded and flat.
      {
        BRepAdaptor_Curve ec(TopoDS::Edge(edge));
        gp_Pnt e0 = ec.Value(ec.FirstParameter()), e1 = ec.Value(ec.LastParameter());
        {
          const gp_Vec u(e0, e1);
          const double len = u.Magnitude();
          e0.Translate(u * (o1 / len));
          e1.Translate(-u * (o2 / len));
        }
        const std::string relief = in.count("cornerRelief") ? getString(in, "cornerRelief") : "None";
        if (relief == "Round" || relief == "Square") {
          const double size = getReal(in, "reliefSize") > 1e-9 ? getReal(in, "reliefSize") : 2 * (r + t);
          const double reach = t + r;   // the bends, not the walls past them
          const gp_Dir along = ec.Line().Direction();
          for (const Json& f : js.value("flangeEdges", Json::array())) {
            if (std::abs(xyzOf(f["n"]).Dot(pn)) < 0.999) continue;
            for (const gp_Pnt& p : {e0, e1}) {
              bool meets = false;
              for (const char* key : {"a", "b"})
                if (p.XYZ().IsEqual(xyzOf(f[key]), 1e-6)) meets = true;
              if (!meets) continue;
              try {
                const auto tool = kernel::cornerRelief(kernel::Vec3{p.X(), p.Y(), p.Z()}, kernel::Vec3{pn.X(), pn.Y(), pn.Z()},
                                                       kernel::Vec3{along.X(), along.Y(), along.Z()}, size, reach,
                                                       relief == "Square");
                shape = kernel::boolean(kernel::BooleanOp::Cut, shape, tool);
                reliefs.push_back(tool);
                flat = kernel::boolean(kernel::BooleanOp::Cut, flat, BRepBuilderAPI_Transform(tool, parent, true).Shape());
              } catch (const kernel::KernelError& e) {
                throw CommandError(std::string("Corner Relief: ") + e.what());
              }
            }
          }
        }
        if (!js.contains("flangeEdges")) js["flangeEdges"] = Json::array();
        js["flangeEdges"].push_back({{"a", vecJson(e0.XYZ())}, {"b", vecJson(e1.XYZ())}, {"n", vecJson(pn)}});
      }
    }
    doc.replaceBody(name, shape);
    // The sheet as its features made it: what this flange added, on the sheet
    // as it was before any holes or cuts.
    TopoDS_Shape nominal = nominalBefore;
    try {
      const TopoDS_Shape added = kernel::boolean(kernel::BooleanOp::Cut, shape, before);
      nominal = kernel::boolean(kernel::BooleanOp::Join, nominalBefore, added);
      for (const auto& tool : reliefs) nominal = kernel::boolean(kernel::BooleanOp::Cut, nominal, tool);
    } catch (const kernel::KernelError&) {
      nominal = shape;
    }
    doc.setBodySheet(name, js.dump(), flat, nominal);
  }

private:
  CommandDef def_;
};

// Bend: a sheet bent along a line sketched on one of its faces. The flat
// pattern does not change; the walls on the side that moves get new moves.
class SheetBend final : public Command {
public:
  SheetBend() {
    sheetDef(def_, kCmdSheetBend, "Bend", "Bends a sheet metal body along a line sketched on its face.", "sheet-bend",
             "Create");
    def_.inputs = {bodyInput(), sketchInput("sketch", "Bend Line", "A sketch with a line on a face of the sheet. Empty: "
                                            "the most recent sketch."),
                   {.id = "angle", .label = "Bend Angle", .tooltip = "90 deg: square to the sheet.",
                    .type = InputType::Real, .defaultValue = 3.14159265358979323846 / 2, .unit = Unit::Degree,
                    .min = 0.0, .max = 3.14159265358979323846, .minExclusive = true},
                   {.id = "flip", .label = "Flip Direction", .tooltip = "Bend toward the face the line is on.",
                    .type = InputType::Bool, .defaultValue = false},
                   {.id = "otherSide", .label = "Flip Side", .tooltip = "Keep the other side still.",
                    .type = InputType::Bool, .defaultValue = false}};
  }
  const CommandDef& def() const override { return def_; }
  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    if (auto err = checkBody(in, doc); !err.empty()) return err;
    const std::string name = getString(in, "body").empty() ? doc.bodies().back().name : getString(in, "body");
    if (const auto b = doc.body(name); b && b->sheet.empty())
      return "Body: '" + name + "' is not a sheet metal body (make it with Flange)";
    if (const auto b = doc.body(name); b && b->sheet.find("\"unfold\"") != std::string::npos)
      return "Body: '" + name + "' is unfolded; Refold it first";
    return sketchError(doc, in);
  }
  void prepare(Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    defaultBody(in, doc);
    if (getString(in, "sketch").empty())
      if (auto rec = sketchFor(doc, "")) in["sketch"] = rec->name;
  }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    const std::string name = bodyName(in, doc);
    const auto body = doc.body(name);
    Json js = sheetOf(doc, name);
    const double t = js.value("t", 0.1), r = js.value("r", 0.1), k = js.value("k", 0.44);
    const auto rec = sketchFor(doc, getString(in, "sketch"));
    if (!rec) throw CommandError("Bend Line: '" + getString(in, "sketch") + "' does not exist");
    // The sketch's first line.
    gp_Pnt p0, p1;
    bool found = false;
    try {
      const sketch::Sketch sk = sketch::Sketch::fromJson(rec->data);
      const gp_Ax3 frame = doc.planeFrame(rec->plane, rec->offset);
      for (const auto& e : sk.entities)
        if (e.type == sketch::EntityType::Line && !e.construction) {
          p0 = sketch::toWorld(frame, sk.points[e.a].x, sk.points[e.a].y);
          p1 = sketch::toWorld(frame, sk.points[e.b].x, sk.points[e.b].y);
          found = true;
          break;
        }
    } catch (const std::exception& e) {
      throw CommandError(std::string("Bend Line: ") + e.what());
    }
    if (!found || p0.Distance(p1) < 1e-9) throw CommandError("Bend Line: draw a line across the sheet in " + rec->name);
    const gp_Pnt mid((p0.XYZ() + p1.XYZ()) / 2);
    const gp_Dir L(gp_Vec(p0, p1));
    // The flat face of the sheet the line lies on.
    std::optional<gp_Dir> normal;
    for (TopExp_Explorer fx(body->shape, TopAbs_FACE); fx.More() && !normal; fx.Next()) {
      BRepAdaptor_Surface sf(TopoDS::Face(fx.Current()), true);
      if (sf.GetType() != GeomAbs_Plane) continue;
      gp_Dir n = sf.Plane().Axis().Direction();
      if (std::abs(n.Dot(L)) > 1e-6 || sf.Plane().Distance(mid) > 1e-6) continue;
      if (!kernel::touching(fx.Current(), BRepBuilderAPI_MakeVertex(mid).Vertex())) continue;
      if (fx.Current().Orientation() == TopAbs_REVERSED) n.Reverse();
      normal = n;
    }
    if (!normal) throw CommandError("Bend Line: the line must lie on a flat face of the sheet");
    const auto bend = [&](const TopoDS_Shape& s) {
      return kernel::bendSheet(s, {mid.X(), mid.Y(), mid.Z()}, {L.X(), L.Y(), L.Z()},
                               {normal->X(), normal->Y(), normal->Z()}, t, r, k, getReal(in, "angle"),
                               getBool(in, "flip"), getBool(in, "otherSide"));
    };
    kernel::SheetBend b;
    try {
      b = bend(body->shape);
    } catch (const kernel::KernelError& e) {
      throw CommandError(e.what());
    }
    TopoDS_Shape nominal = b.folded;
    if (!body->sheetFolded.IsNull()) {
      try {
        nominal = bend(body->sheetFolded).folded;
      } catch (const kernel::KernelError&) {
      }
    }
    gp_Trsf move;
    move.SetValues(b.move[0], b.move[1], b.move[2], b.move[3], b.move[4], b.move[5], b.move[6], b.move[7], b.move[8],
                   b.move[9], b.move[10], b.move[11]);
    const gp_XYZ across = xyzOf(b.across);
    // The wall the line is on keeps its move; the bend line goes on the flat there.
    int parent = -1;
    double best = 1e300;
    for (size_t i = 0; i < js["walls"].size(); ++i) {
      const Json& w = js["walls"][i];
      const gp_XYZ n = xyzOf(w["n"]), c = xyzOf(w["c"]);
      if (std::abs((mid.XYZ() - c).Dot(n)) > t * 1.01 + 1e-6) continue;
      const double d = (mid.XYZ() - c).Modulus();
      if (d < best) {
        best = d;
        parent = static_cast<int>(i);
      }
    }
    if (parent >= 0) {
      const gp_Trsf m = trsfOf(js["walls"][parent]["m"]);
      const gp_Pnt a = p0.Transformed(m), c = p1.Transformed(m);
      if (!js.contains("bends")) js["bends"] = Json::array();
      js["bends"].push_back({a.X(), a.Y(), a.Z(), c.X(), c.Y(), c.Z()});
    }
    // Walls on the side that moved: moved with it, laid flat by undoing that first.
    const gp_Trsf undo = move.Inverted();
    for (size_t i = 0; i < js["walls"].size(); ++i) {
      if (static_cast<int>(i) == parent) continue;
      Json& w = js["walls"][i];
      const gp_XYZ c = xyzOf(w["c"]);
      if ((c - mid.XYZ()).Dot(across) <= 0) continue;
      gp_Dir n(xyzOf(w["n"]));
      n.Transform(move);
      w["n"] = vecJson(n.XYZ());
      w["c"] = vecJson(gp_Pnt(c).Transformed(move).XYZ());
      w["m"] = trsfJson(trsfOf(w["m"]) * undo);
    }
    // The part that moved was part of the parent wall: it becomes a wall of its own.
    if (parent >= 0) {
      const Json& pw = js["walls"][parent];
      gp_Dir n(xyzOf(pw["n"]));
      n.Transform(move);
      const gp_Pnt c = mid.Translated(gp_Vec(across) * (b.allowance / 2 + 1e-3)).Transformed(move);
      // The bend as it lies on the flat (see the Edge Flange's), its zone
      // running the sheet's whole width.
      const gp_Trsf pm = trsfOf(pw["m"]);
      const gp_Pnt ep(xyzOf(b.edgePoint));
      const gp_Vec along = gp_Vec(gp_Dir(xyzOf(b.lineDir))) * 1000.0;
      const Json bendJs = {{"p", parent},
                           {"a", vecJson(ep.Translated(-along).Transformed(pm).XYZ())},
                           {"b", vecJson(ep.Translated(along).Transformed(pm).XYZ())},
                           {"s", vecJson(gp_Dir(across).Transformed(pm).XYZ())},
                           {"n", vecJson(gp_Dir(xyzOf(pw["n"])).Transformed(pm).XYZ())},
                           {"L", b.allowance},
                           {"ap", vecJson(gp_Pnt(xyzOf(b.axisPoint)).Transformed(pm).XYZ())},
                           {"ad", vecJson(gp_Dir(xyzOf(b.axisDir)).Transformed(pm).XYZ())},
                           {"turn", b.turn}};
      js["walls"].push_back(
          {{"n", vecJson(n.XYZ())}, {"c", vecJson(c.XYZ())}, {"m", trsfJson(pm * undo)}, {"bend", bendJs}});
    }
    doc.replaceBody(name, b.folded);
    doc.setBodySheet(name, js.dump(), body->flat, nominal);
  }

private:
  CommandDef def_;
};

// Flat Pattern: the sheet laid flat, as a body of its own (beside the folded
// one, or in place); sketch on its face and Project it to save a DXF.
// The sheet laid flat as it is now: the flat pattern of its flanges, less the
// holes and cuts made since - what is missing from the sheet as its features
// left it, piece by piece, laid flat with the wall it is in.
// An edge flange's bend as Refold and the flat pattern see it: its strip on
// the flat in slabs, each with the move that turns it as far as its place
// along the bend and puts it on the folded sheet. The whole strip first.
struct BendSlab {
  TopoDS_Shape box;   // on the flat
  gp_Trsf toFolded;
};
std::vector<BendSlab> bendSlabs(const Json& js, const Json& w, double t, TopoDS_Shape* whole = nullptr) {
  std::vector<BendSlab> out;
  if (!w.contains("bend") || !w["bend"].is_object()) return out;
  const Json& bj = w["bend"];
  const gp_Pnt a(xyzOf(bj["a"])), bp(xyzOf(bj["b"]));
  const double L = bj.value("L", 0.0), turn = bj.value("turn", 0.0);
  if (L < 1e-9 || a.Distance(bp) < 1e-9) return out;
  const gp_Dir sd(xyzOf(bj["s"])), ad(xyzOf(bj["ad"]));
  const int p = bj.value("p", -1);
  const gp_Trsf parentNow =
      p >= 0 && p < static_cast<int>(js["walls"].size()) ? trsfOf(js["walls"][p]["m"]) : gp_Trsf();
  auto strip = [&](double from, double to) {
    gp_Dir x(gp_Vec(a, bp)), z(xyzOf(bj["n"]));
    if (z.Crossed(x).Dot(sd) < 0) z.Reverse();
    const gp_Pnt o = a.Translated(gp_Vec(sd) * from - gp_Vec(z) * (2 * t));
    return BRepPrimAPI_MakeBox(gp_Ax2(o, z, x), a.Distance(bp), to - from, 4 * t).Shape();
  };
  if (whole) *whole = strip(0, L);
  const int n = 12;
  for (int i = 0; i < n; ++i) {
    const double s0 = L * i / n, s1 = L * (i + 1) / n, sm = (s0 + s1) / 2, pad = L / n * 0.3;
    gp_Trsf rot, slide;
    rot.SetRotation(gp_Ax1(gp_Pnt(xyzOf(bj["ap"])), ad), turn * sm / L);
    slide.SetTranslation(-gp_Vec(sd) * sm);
    out.push_back({strip(std::max(0.0, s0 - pad), std::min(L, s1 + pad)), parentNow.Inverted() * rot * slide});
  }
  return out;
}

TopoDS_Shape flatWithCuts(const Body& body) {
  const Body* b = &body;
  TopoDS_Shape flat = b->flat;
  if (!b->sheetFolded.IsNull()) {
    try {
      const Json js = Json::parse(b->sheet);
      const double t = js.value("t", 0.1);
      TopoDS_Shape removed = kernel::boolean(kernel::BooleanOp::Cut, b->sheetFolded, b->shape);
      // Cut across an edge flange's bend: each slab's share unbent onto the flat.
      // (Every slab's share from the cut as it is, as the slabs overlap.)
      for (const Json& w : js["walls"]) {
        std::vector<TopoDS_Shape> regions;
        const TopoDS_Shape cut = removed;
        for (const auto& sl : bendSlabs(js, w, t)) {
          if (cut.IsNull()) break;
          const TopoDS_Shape region = BRepBuilderAPI_Transform(sl.box, sl.toFolded, true).Shape();
          regions.push_back(region);
          TopoDS_Shape piece;
          try {
            piece = kernel::boolean(kernel::BooleanOp::Intersect, cut, region);
          } catch (const kernel::KernelError&) {
            continue;
          }
          flat = kernel::boolean(kernel::BooleanOp::Cut, flat,
                                 BRepBuilderAPI_Transform(piece, sl.toFolded.Inverted(), true).Shape());
        }
        for (const auto& region : regions) {
          if (removed.IsNull()) break;
          try {
            removed = kernel::boolean(kernel::BooleanOp::Cut, removed, region);
          } catch (const kernel::KernelError&) {
            removed.Nullify();
          }
        }
      }
      if (removed.IsNull()) return flat;
      for (TopExp_Explorer ex(removed, TopAbs_SOLID); ex.More(); ex.Next()) {
        const auto mp = kernel::massProperties(ex.Current());
        if (mp.volume < 1e-9) continue;
        const gp_XYZ p(mp.centerOfMass.x, mp.centerOfMass.y, mp.centerOfMass.z);
        int best = -1;
        double bestD = 1e300;
        for (size_t i = 0; i < js["walls"].size(); ++i) {
          const Json& w = js["walls"][i];
          const gp_XYZ n = xyzOf(w["n"]), c = xyzOf(w["c"]);
          if (std::abs((p - c).Dot(n)) > t * 0.75) continue;   // not within this wall's thickness
          const double d = (p - c).Modulus();
          if (d < bestD) {
            bestD = d;
            best = static_cast<int>(i);
          }
        }
        if (best < 0) continue;   // in a bend: left out of the flat
        const TopoDS_Shape laid = BRepBuilderAPI_Transform(ex.Current(), trsfOf(js["walls"][best]["m"]), true).Shape();
        flat = kernel::boolean(kernel::BooleanOp::Cut, flat, laid);
      }
    } catch (const std::exception&) {
    }
  }
  return flat;
}

// Unfold: the sheet body laid flat where its base is, as a step in the
// timeline, so holes and cuts can be made on the flat; Refold folds it back.
class SheetUnfold final : public Command {
public:
  explicit SheetUnfold(bool refold) : refold_(refold) {
    if (refold)
      sheetDef(def_, kCmdSheetRefold, "Refold", "Folds an unfolded sheet back up; holes and cuts made while it was flat "
               "go with the walls they are in.", "sheet-bend", "Modify");
    else
      sheetDef(def_, kCmdSheetUnfold, "Unfold", "Lays a sheet metal body flat in the timeline, to cut it flat; Refold "
               "folds it back.", "sheet-flat", "Modify");
    def_.inputs = {bodyInput()};
  }
  const CommandDef& def() const override { return def_; }
  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    if (auto err = checkBody(in, doc); !err.empty()) return err;
    const std::string name = getString(in, "body").empty() ? doc.bodies().back().name : getString(in, "body");
    const auto b = doc.body(name);
    if (!b || b->sheet.empty() || b->flat.IsNull())
      return "Body: '" + name + "' is not a sheet metal body (make it with Flange)";
    const bool unfolded = b->sheet.find("\"unfold\"") != std::string::npos;
    if (refold_ && !unfolded) return "Body: '" + name + "' is not unfolded";
    if (!refold_ && unfolded) return "Body: '" + name + "' is unfolded already (Refold it first)";
    return {};
  }
  void prepare(Inputs& in, CommandContext& ctx) const override { defaultBody(in, docOf(ctx)); }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    const std::string name = bodyName(in, doc);
    const auto b = doc.body(name);
    if (!b) throw CommandError("Body: '" + name + "' does not exist");
    Json js = sheetOf(doc, name);
    const TopoDS_Shape nominalFlat = b->flat, nominalFolded = b->sheetFolded;
    if (!refold_) {
      if (js.contains("unfold")) throw CommandError("Body: it is unfolded already (Refold it first)");
      const TopoDS_Shape flat = flatWithCuts(*b);
      js["unfold"] = {{"folded", kernel::toBrep(b->shape)}, {"flat", kernel::toBrep(flat)}};
      doc.replaceBody(name, flat);
      doc.setBodySheet(name, js.dump(), nominalFlat, nominalFolded);
      return;
    }
    if (!js.contains("unfold")) throw CommandError("Body: it is not unfolded");
    TopoDS_Shape folded, flatThen;
    try {
      folded = kernel::fromBrep(js["unfold"].value("folded", std::string()));
      flatThen = kernel::fromBrep(js["unfold"].value("flat", std::string()));
    } catch (const std::exception&) {
      throw CommandError("Body: its unfolded state is damaged");
    }
    // What was cut while flat: each piece back with the wall it lies in
    // (its middle there), turned and moved as that wall folds.
    const double t = js.value("t", 0.1);
    TopoDS_Shape removed;
    try {
      removed = kernel::boolean(kernel::BooleanOp::Cut, flatThen, b->shape);
    } catch (const kernel::KernelError&) {   // nothing was cut
    }
    int left = 0;
    // What lies across an edge flange's bend: wrapped round the bend, slab by
    // slab, each slab turned as far as its place along the bend; the rest
    // goes with the walls below.
    if (!removed.IsNull()) {
      for (const Json& w : js["walls"]) {
        TopoDS_Shape whole;
        const auto slabs = bendSlabs(js, w, t, &whole);
        if (slabs.empty()) continue;
        TopoDS_Shape part;
        try {
          part = kernel::boolean(kernel::BooleanOp::Intersect, removed, whole);
        } catch (const kernel::KernelError&) {   // nothing across this bend
          continue;
        }
        if (kernel::massProperties(part).volume < 1e-9) continue;
        try {
          removed = kernel::boolean(kernel::BooleanOp::Cut, removed, whole);
        } catch (const kernel::KernelError&) {   // all of it was in the bend
          removed.Nullify();
        }
        for (const auto& sl : slabs) {
          TopoDS_Shape slab;
          try {
            slab = kernel::boolean(kernel::BooleanOp::Intersect, part, sl.box);
          } catch (const kernel::KernelError&) {
            continue;
          }
          try {
            folded = kernel::boolean(kernel::BooleanOp::Cut, folded, BRepBuilderAPI_Transform(slab, sl.toFolded, true).Shape());
          } catch (const kernel::KernelError& e) {
            throw CommandError(e.what());
          }
        }
        if (removed.IsNull()) break;
      }
    }
    if (!removed.IsNull() && !nominalFolded.IsNull()) {
      BRepClass3d_SolidClassifier inside(nominalFolded);
      for (TopExp_Explorer ex(removed, TopAbs_SOLID); ex.More(); ex.Next()) {
        const auto mp = kernel::massProperties(ex.Current());
        if (mp.volume < 1e-9) continue;
        const gp_Pnt p(mp.centerOfMass.x, mp.centerOfMass.y, mp.centerOfMass.z);
        int wall = -1;
        for (size_t i = 0; i < js["walls"].size() && wall < 0; ++i) {
          const Json& w = js["walls"][i];
          const gp_Trsf back = trsfOf(w["m"]).Inverted();
          const gp_Pnt q = p.Transformed(back);
          const gp_XYZ n = xyzOf(w["n"]), c = xyzOf(w["c"]);
          if (std::abs((q.XYZ() - c).Dot(n)) > t * 0.75) continue;
          inside.Perform(q, 1e-6);
          if (inside.State() == TopAbs_IN || inside.State() == TopAbs_ON) wall = static_cast<int>(i);
        }
        if (wall < 0) {   // in a bend: not carried back
          ++left;
          continue;
        }
        const TopoDS_Shape piece =
            BRepBuilderAPI_Transform(ex.Current(), trsfOf(js["walls"][wall]["m"]).Inverted(), true).Shape();
        try {
          folded = kernel::boolean(kernel::BooleanOp::Cut, folded, piece);
        } catch (const kernel::KernelError& e) {
          throw CommandError(e.what());
        }
      }
    }
    (void)left;   // cuts in a bend are not carried back (docs/KNOWN_GAPS.md)
    js.erase("unfold");
    doc.replaceBody(name, folded);
    doc.setBodySheet(name, js.dump(), nominalFlat, nominalFolded);
  }

private:
  bool refold_;
  CommandDef def_;
};

class SheetFlatPattern final : public Command {
public:
  SheetFlatPattern() {
    sheetDef(def_, kCmdSheetFlatPattern, "Flat Pattern", "Lays a sheet metal body flat (bends unrolled by the "
             "K-factor) as a body of its own.", "sheet-flat", "Create");
    def_.inputs = {bodyInput(), choice("placement", "Placement", {"Beside", "In Place"},
                                       "Beside: moved clear of the folded body along X. In Place: where the base is."),
                   {.id = "bendLines", .label = "Bend Lines", .tooltip = "Draws each bend's centre line on the flat.",
                    .type = InputType::Bool, .defaultValue = true}};
  }
  const CommandDef& def() const override { return def_; }
  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    const Document& doc = docOf(ctx);
    if (auto err = checkBody(in, doc); !err.empty()) return err;
    const std::string name = getString(in, "body").empty() ? doc.bodies().back().name : getString(in, "body");
    if (const auto b = doc.body(name); b && (b->sheet.empty() || b->flat.IsNull()))
      return "Body: '" + name + "' is not a sheet metal body (make it with Flange)";
    if (const auto b = doc.body(name); b && b->sheet.find("\"unfold\"") != std::string::npos)
      return "Body: '" + name + "' is unfolded; Refold it first";
    return {};
  }
  void prepare(Inputs& in, CommandContext& ctx) const override { defaultBody(in, docOf(ctx)); }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    const auto b = doc.body(bodyName(in, doc));
    if (!b || b->flat.IsNull()) throw CommandError("Body: it is not a sheet metal body (make it with Flange)");
    TopoDS_Shape flat = flatWithCuts(*b);
    // Bend centre lines drawn on the flat (Bend Lines off: plain).
    if (!in.count("bendLines") || getBool(in, "bendLines")) {
      std::vector<std::pair<kernel::Vec3, kernel::Vec3>> lines;
      try {
        const Json js = Json::parse(b->sheet);
        if (js.contains("bends"))
          for (const auto& l : js["bends"])
            lines.push_back({{l[0].get<double>(), l[1].get<double>(), l[2].get<double>()},
                             {l[3].get<double>(), l[4].get<double>(), l[5].get<double>()}});
      } catch (const std::exception&) {
      }
      try {
        flat = kernel::imprintLines(flat, lines);
      } catch (const kernel::KernelError& e) {
        throw CommandError(e.what());
      }
    }
    if (getString(in, "placement") == "Beside") {
      const auto folded = kernel::boundingBox(b->shape);
      const auto f = kernel::boundingBox(flat);
      const double dx = folded.max.x - f.min.x + 1.0;   // 10 mm clear
      flat = kernel::moved(flat, {dx, 0, 0}, {}, {0, 0, 1}, 0);
    }
    doc.noteTool(flat, "new", "");
    doc.addBody(doc.nextBodyName(), flat);
  }

private:
  CommandDef def_;
};

} // namespace

std::vector<BoundaryCell> boundaryFillCells(const Document& doc, const std::string& tools, const std::string& plane) {
  std::vector<TopoDS_Shape> shapes;
  Bnd_Box box;
  for (const auto& t : splitNames(tools)) {
    const auto b = doc.body(t);
    if (!b) throw CommandError("Tools: body '" + t + "' does not exist");
    shapes.push_back(b->shape);
    BRepBndLib::Add(b->shape, box);
  }
  if (shapes.empty()) throw CommandError("Tools: click the bodies that bound the space");
  if (!plane.empty()) {
    // The plane as a face reaching well past the bodies.
    gp_Ax3 f;
    try {
      f = doc.planeFrame(plane, 0);
    } catch (const DocumentError& e) {
      throw CommandError(std::string("Plane: ") + e.what());
    }
    double x0, y0, z0, x1, y1, z1;
    box.Get(x0, y0, z0, x1, y1, z1);
    const gp_Pnt mid((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2);
    const double reach = std::sqrt(box.SquareExtent()) + 1;
    const gp_Vec n(f.Direction());
    const gp_Pnt on = mid.Translated(n * -gp_Vec(f.Location(), mid).Dot(n));
    const gp_Pln pl(gp_Ax3(on, f.Direction(), f.XDirection()));
    shapes.push_back(BRepBuilderAPI_MakeFace(pl, -reach, reach, -reach, reach).Face());
  }
  std::vector<BoundaryCell> out;
  try {
    for (const auto& c : kernel::boundaryCells(shapes)) {
      const kernel::Vec3 p = kernel::interiorPoint(c);
      char ref[96];
      std::snprintf(ref, sizeof ref, "%.6g,%.6g,%.6g", p.x, p.y, p.z);
      out.push_back({c, ref, kernel::massProperties(c).volume});
    }
  } catch (const kernel::KernelError& e) {
    throw CommandError(e.what());
  }
  return out;
}

void Align::apply(const Inputs& in, CommandContext& ctx) const {
  Document& doc = docOf(ctx);
  const std::string from = getString(in, "from"), to = getString(in, "to");
  const JointPick a = jointOrigin(doc, from, "From");
  const JointPick b = jointOrigin(doc, to, "To");
  auto kind = [](const std::string& spec) {
    const auto bar1 = spec.find('|');
    return spec.substr(bar1 + 1, spec.find('|', bar1 + 1) - bar1 - 1);
  };
  const std::string ka = kind(from), kb = kind(to);
  const bool flip = in.count("flip") && getBool(in, "flip");
  gp_Ax3 goal;
  if (ka == "vertex" || kb == "vertex") {
    // A point: moved there, keeping its direction.
    goal = gp_Ax3(b.frame.Location(), a.frame.Direction(), a.frame.XDirection());
  } else {
    // Faces face each other; edges run the same way (Flip: the other way).
    const bool reverse = (ka == "face" && kb == "face") != flip;
    goal = gp_Ax3(b.frame.Location(), reverse ? b.frame.Direction().Reversed() : b.frame.Direction(), b.frame.XDirection());
  }
  if (const double angle = in.count("angle") ? getReal(in, "angle") : 0.0; std::abs(angle) > 1e-12)
    goal.Rotate(gp_Ax1(goal.Location(), goal.Direction()), angle);
  gp_Trsf t;
  t.SetDisplacement(a.frame, goal);
  // Components: the rest of the picked body's component moves with it.
  std::vector<std::string> names{a.body};
  if (in.count("object") && getString(in, "object") == "Components") names = withComponents(doc, names);
  std::vector<TopoDS_Shape> shapes;
  for (const auto& n : names) shapes.push_back(doc.body(n)->shape);
  const bool copy = in.count("copy") && getBool(in, "copy");
  std::vector<std::pair<std::string, std::string>> copies;
  for (size_t i = 0; i < names.size(); ++i) {
    const TopoDS_Shape moved = BRepBuilderAPI_Transform(shapes[i], t, true).Shape();
    if (copy) {
      copies.emplace_back(names[i], doc.nextBodyName());
      doc.addBody(copies.back().second, moved);
    } else {
      doc.replaceBody(names[i], moved);
    }
  }
  if (in.count("object") && getString(in, "object") == "Components") groupCopies(doc, copies);
}

// The points of a face a joint snaps to while Ctrl is held over it: its
// corners, the middle of each edge and the centre of each round edge.
std::vector<gp_Pnt> faceSnapPoints(const TopoDS_Shape& face) {
  std::vector<gp_Pnt> out;
  for (TopExp_Explorer ex(face, TopAbs_VERTEX); ex.More(); ex.Next())
    out.push_back(BRep_Tool::Pnt(TopoDS::Vertex(ex.Current())));
  for (TopExp_Explorer ex(face, TopAbs_EDGE); ex.More(); ex.Next()) {
    BRepAdaptor_Curve c(TopoDS::Edge(ex.Current()));
    if (c.GetType() == GeomAbs_Circle || c.GetType() == GeomAbs_Ellipse)
      out.push_back(c.GetType() == GeomAbs_Circle ? c.Circle().Location() : c.Ellipse().Location());
    const bool closed = c.IsClosed();
    if (!closed) out.push_back(c.Value((c.FirstParameter() + c.LastParameter()) / 2));
  }
  return out;
}

gp_Pnt nearestFaceSnapPoint(const TopoDS_Shape& face, const gp_Pnt& to) {
  gp_Pnt best = to;
  double bestD = std::numeric_limits<double>::max();
  for (const gp_Pnt& p : faceSnapPoints(face))
    if (const double d = p.SquareDistance(to); d < bestD) {
      bestD = d;
      best = p;
    }
  return best;
}

std::vector<JointOriginFrame> jointOriginFrames(const Document& doc) {
  std::vector<JointOriginFrame> out;
  for (const auto& f : doc.features()) {
    if (f.commandId != kCmdJointOrigin || f.suppressed || f.rolledBack) continue;
    try {
      if (auto p = savedJointOrigin(doc, f.name, "Joint Origin")) out.push_back({f.name, p->body, p->frame});
    } catch (const std::exception&) {
    }
  }
  return out;
}

// Create Form, as in the familiar tool's FORM workspace (the first steps): a
// smooth surface shaped by a grid of control points, a plane or a tube, on a
// plane; with a thickness it is a solid. The grid is kept in the feature
// (relative to the plane), so Edit Form's moves replay and undo.
class CreateForm final : public Command {
public:
  CreateForm() {
    commonDef(def_, kCmdForm, "Create Form", "A smooth free-form shape: a plane or a cylinder whose control points you "
              "drag (Edit Form), on a plane; with a thickness a solid.", "form", "Create");
    def_.inputs = {
        choice("shape", "Shape", {"Plane", "Cylinder", "Sphere", "Box"},
               "Plane: a sheet. Cylinder: a tube round the plane's normal. Sphere, Box: closed solids to sculpt."),
        planeChoice("The plane it stands on."),
        size("width", "Width", 4.0, "Plane: its size along the plane's X."),
        size("depth", "Depth", 4.0, "Plane: its size along the plane's Y."),
        size("diameter", "Diameter", 2.0, "Cylinder: across."),
        size("height", "Height", 2.0, "Cylinder: along the normal."),
        {.id = "facesU", .label = "Faces across", .tooltip = "Control points: one more than this (round a cylinder: this many).",
         .type = InputType::Integer, .defaultValue = std::int64_t{4}, .unit = Unit::None, .min = 1.0, .max = 24.0},
        {.id = "facesV", .label = "Faces along", .tooltip = "Control points: one more than this.",
         .type = InputType::Integer, .defaultValue = std::int64_t{4}, .unit = Unit::None, .min = 1.0, .max = 24.0},
        {.id = "thickness", .label = "Thickness", .tooltip = "0: a surface. More: a solid that thick.",
         .type = InputType::Real, .defaultValue = 0.0, .unit = Unit::Millimeter, .min = 0.0},
        {.id = "net", .label = "Control points", .tooltip = "The grid as moved by Edit Form (JSON, in the plane's axes).",
         .type = InputType::String, .defaultValue = std::string{}, .optional = true, .visibleWhen = "_never=1"},
    };
    for (auto& d : def_.inputs) {
      if (d.id == "width" || d.id == "depth") d.visibleWhen = "shape=Plane";
      if (d.id == "diameter") d.visibleWhen = "shape=Cylinder|Sphere";
      if (d.id == "height") d.visibleWhen = "shape=Cylinder|Box";
      if (d.id == "width" || d.id == "depth") d.visibleWhen = "shape=Plane|Box";
      if (d.id == "thickness") d.visibleWhen = "shape=Plane|Cylinder";
    }
  }
  const CommandDef& def() const override { return def_; }

  static bool closed(const Inputs& in) { return getString(in, "shape") == "Sphere" || getString(in, "shape") == "Box"; }
  static bool tube(const Inputs& in) { return getString(in, "shape") == "Cylinder" || closed(in); }   // rows wrap round
  // Grid size: rows (along V) x cols (along U). A closed form has a pinched
  // row at each end besides.
  static std::pair<int, int> grid(const Inputs& in) {
    const int fu = static_cast<int>(getInt(in, "facesU")), fv = static_cast<int>(getInt(in, "facesV"));
    if (closed(in)) return {std::max(2, fv) + 3, std::max(4, fu)};
    return tube(in) ? std::make_pair(fv + 1, std::max(4, fu)) : std::make_pair(fv + 1, fu + 1);
  }
  // The grid as made from the sizes (plane-local cm).
  static std::vector<kernel::Vec3> fresh(const Inputs& in) {
    const auto [rows, cols] = grid(in);
    std::vector<kernel::Vec3> out;
    for (int r = 0; r < rows; ++r)
      for (int c = 0; c < cols; ++c) {
        if (getString(in, "shape") == "Sphere") {
          // Rings from pole to pole, the first and last rows pinched to the poles.
          const double a = 2 * M_PI * c / cols, R = getReal(in, "diameter") / 2;
          const double t = M_PI * r / (rows - 1);   // 0 at the bottom pole
          out.push_back({R * std::sin(t) * std::cos(a), R * std::sin(t) * std::sin(a), R * (1 - std::cos(t))});
        } else if (getString(in, "shape") == "Box") {
          // Round a rectangle (its points spread along the outline), the ends pinched to the middles of its faces.
          const double W = getReal(in, "width"), D = getReal(in, "depth"), H = getReal(in, "height");
          const double perim = 2 * (W + D), s = perim * c / cols + W / 2;   // starting mid-way along the front
          double x, y;
          const double q = std::fmod(s, perim);
          if (q < W) x = q - W / 2, y = -D / 2;
          else if (q < W + D) x = W / 2, y = q - W - D / 2;
          else if (q < 2 * W + D) x = W / 2 - (q - W - D), y = D / 2;
          else x = -W / 2, y = D / 2 - (q - 2 * W - D);
          const bool end = r == 0 || r == rows - 1;
          const double z = r == 0 ? 0 : r == rows - 1 ? H : H * (r - 1) / double(rows - 3);
          out.push_back({end ? 0 : x, end ? 0 : y, z});
        } else if (tube(in)) {
          const double a = 2 * M_PI * c / cols, R = getReal(in, "diameter") / 2;
          out.push_back({R * std::cos(a), R * std::sin(a), getReal(in, "height") * r / (rows - 1)});
        } else {
          out.push_back({getReal(in, "width") * (c / double(cols - 1) - 0.5), getReal(in, "depth") * (r / double(rows - 1) - 0.5), 0});
        }
      }
    return out;
  }
  // The grid kept by Edit Form, if it still fits the counts; else made afresh.
  static std::vector<kernel::Vec3> net(const Inputs& in) {
    const auto [rows, cols] = grid(in);
    if (in.count("net") && !getString(in, "net").empty()) {
      try {
        const auto j = nlohmann::json::parse(getString(in, "net"));
        if (j.is_array() && static_cast<int>(j.size()) == rows * cols) {
          std::vector<kernel::Vec3> out;
          for (const auto& p : j) out.push_back({p.at(0).get<double>(), p.at(1).get<double>(), p.at(2).get<double>()});
          return out;
        }
      } catch (const std::exception&) {
      }
    }
    return fresh(in);
  }
  std::string validate(const Inputs& in, CommandContext& ctx) const override {
    try {
      (void)planeOf(docOf(ctx), in);
    } catch (const std::exception& e) {
      return std::string("Plane: ") + e.what();
    }
    return {};
  }
  void prepare(Inputs& in, CommandContext& ctx) const override { completeFacePlanes(in, docOf(ctx)); }
  void apply(const Inputs& in, CommandContext& ctx) const override {
    Document& doc = docOf(ctx);
    const gp_Ax3 frame = planeOf(doc, in);
    const auto [rows, cols] = grid(in);
    std::vector<kernel::Vec3> world;
    for (const auto& p : net(in)) {
      const gp_Pnt w = frame.Location()
                           .Translated(gp_Vec(frame.XDirection()) * p.x)
                           .Translated(gp_Vec(frame.YDirection()) * p.y)
                           .Translated(gp_Vec(frame.Direction()) * p.z);
      world.push_back({w.X(), w.Y(), w.Z()});
    }
    TopoDS_Shape shape;
    try {
      if (closed(in)) {
        shape = kernel::formSolid(world, rows, cols);
      } else {
        shape = kernel::formSurface(world, rows, cols, tube(in));
        if (getReal(in, "thickness") > 1e-9) shape = kernel::thicken({shape}, getReal(in, "thickness"), false);
      }
    } catch (const kernel::KernelError& e) {
      throw CommandError(e.what());
    }
    doc.addBody(doc.nextBodyName(), shape);
  }

private:
  CommandDef def_;
};

std::vector<kernel::Vec3> formControlPoints(const Inputs& in) { return CreateForm::net(in); }
std::pair<int, int> formGrid(const Inputs& in) { return CreateForm::grid(in); }
bool formClosed(const Inputs& in) { return CreateForm::tube(in); }
bool formPinched(const Inputs& in) { return CreateForm::closed(in); }

void registerDocCommands(CommandRegistry& registry) {
  registry.add(std::make_unique<CreateSketch>());
  registry.add(std::make_unique<Extrude>());
  registry.add(std::make_unique<Revolve>());
  registry.add(std::make_unique<Sweep>());
  registry.add(std::make_unique<Loft>());
  registry.add(makeBox());
  registry.add(makeCylinder());
  registry.add(makeSphere());
  registry.add(makeTorus());
  registry.add(makeCone());
  registry.add(std::make_unique<Hole>());
  registry.add(std::make_unique<RectangularPattern>());
  registry.add(std::make_unique<CircularPattern>());
  registry.add(std::make_unique<PathPattern>());
  registry.add(std::make_unique<Mirror>());
  registry.add(std::make_unique<PressPull>());
  registry.add(std::make_unique<Pipe>());
  registry.add(std::make_unique<NewComponent>());
  registry.add(std::make_unique<Joint>());
  registry.add(std::make_unique<Thread>());
  registry.add(std::make_unique<FaceFeature>(FaceFeature::Kind::Offset));
  registry.add(std::make_unique<FaceFeature>(FaceFeature::Kind::Draft));
  registry.add(std::make_unique<Coil>());
  using CAP = ConstructAxisPoint::Kind;
  for (CAP k : {CAP::AxisCylinder, CAP::AxisEdge, CAP::AxisTwoPoints, CAP::AxisTwoPlanes, CAP::PointVertex,
                CAP::PointTwoEdges, CAP::PointThreePlanes, CAP::PointCenter, CAP::PointEdgePlane, CAP::PlaneThreePoints,
                CAP::PlaneTangent, CAP::PlaneTwoEdges, CAP::PlaneFacePoint, CAP::AxisNormalAtPoint})
    registry.add(std::make_unique<ConstructAxisPoint>(k));
  registry.add(std::make_unique<EdgeFeature>(EdgeFeature::Kind::Fillet));
  registry.add(std::make_unique<RuleFillet>());
  registry.add(std::make_unique<EdgeFeature>(EdgeFeature::Kind::Chamfer));
  registry.add(std::make_unique<Shell>());
  registry.add(std::make_unique<Scale>());
  registry.add(std::make_unique<Combine>());
  registry.add(std::make_unique<SplitBody>());
  registry.add(std::make_unique<MoveCopy>());
  registry.add(std::make_unique<RemoveBody>());
  registry.add(std::make_unique<ConstructPlane>(ConstructPlane::Kind::Offset));
  registry.add(std::make_unique<ConstructPlane>(ConstructPlane::Kind::Angle));
  registry.add(std::make_unique<ConstructPlane>(ConstructPlane::Kind::Mid));
  registry.add(std::make_unique<PlaneAlongPath>());
  registry.add(std::make_unique<PlaneAlongPath>(true));
  registry.add(std::make_unique<AddUserParameter>());
  registry.add(std::make_unique<DocumentUnits>());
  registry.add(std::make_unique<InsertGeometry>());
  // Last, so they sit in the MODIFY menu rather than taking ribbon buttons.
  registry.add(std::make_unique<FaceFeature>(FaceFeature::Kind::Delete));
  registry.add(std::make_unique<FaceFeature>(FaceFeature::Kind::Split));
  registry.add(std::make_unique<Thicken>());
  registry.add(std::make_unique<RibWeb>(false));
  registry.add(std::make_unique<RibWeb>(true));
  registry.add(std::make_unique<Joint>(true));
  registry.add(std::make_unique<JointOriginCmd>());
  registry.add(std::make_unique<RigidGroup>());
  registry.add(std::make_unique<ComponentsFromBodies>());
  registry.add(std::make_unique<Emboss>());
  registry.add(std::make_unique<BoundaryFill>());
  registry.add(std::make_unique<CreateForm>());
  registry.add(std::make_unique<ReplaceFace>());
  registry.add(std::make_unique<Align>());
  registry.add(std::make_unique<SilhouetteSplit>());
  // SURFACE tab.
  registry.add(std::make_unique<SurfaceExtrude>());
  registry.add(std::make_unique<SurfaceRevolve>());
  registry.add(std::make_unique<SurfaceSweep>());
  registry.add(std::make_unique<SurfaceLoft>());
  registry.add(std::make_unique<SurfacePatch>());
  registry.add(std::make_unique<SurfaceOffset>());
  registry.add(std::make_unique<SurfaceStitch>());
  registry.add(std::make_unique<SurfaceUnstitch>());
  registry.add(std::make_unique<SurfaceTrim>());
  registry.add(std::make_unique<SurfaceExtend>());
  registry.add(std::make_unique<SurfaceRuled>());
  registry.add(std::make_unique<SurfaceReverseNormal>());
  registry.add(std::make_unique<SurfaceUntrim>());
  // SHEET METAL tab.
  registry.add(std::make_unique<SheetFlange>());
  registry.add(std::make_unique<SheetContourFlange>());
  registry.add(std::make_unique<SheetBend>());
  registry.add(std::make_unique<SheetEdgeFlange>());
  registry.add(std::make_unique<SheetFlatPattern>());
  registry.add(std::make_unique<SheetUnfold>(false));
  registry.add(std::make_unique<SheetUnfold>(true));
}

} // namespace tsr::doc
