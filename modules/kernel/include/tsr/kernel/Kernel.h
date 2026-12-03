#pragma once
// tsr-kernel: the only module that talks to OCCT modelling algorithms.
// Lengths are internal units (cm) throughout; IO converts at the boundary.
#include <TopoDS_Shape.hxx>

#include <stdexcept>
#include <string>
#include <optional>
#include <array>
#include <vector>

namespace tsr::kernel {

class KernelError : public std::runtime_error {
public:
  using std::runtime_error::runtime_error;
};

struct Vec3 { double x = 0, y = 0, z = 0; };

struct BoundingBox { Vec3 min, max; };

struct MassProperties {
  double volume = 0;
  double area = 0;
  Vec3 centerOfMass;
};

struct TopologyCounts {
  int solids = 0, shells = 0, faces = 0, edges = 0, vertices = 0;
};

enum class Axis { X, Y, Z };

// Primitives. Sizes must be positive (KernelError otherwise).
// Box: axis-aligned, `corner` is its minimum corner.
TopoDS_Shape makeBox(double dx, double dy, double dz, Vec3 corner = {});
// Cylinder: base circle centred on `base`, extruded `height` along `axis`.
TopoDS_Shape makeCylinder(double radius, double height, Vec3 base = {}, Axis axis = Axis::Z);
TopoDS_Shape makeSphere(double radius, Vec3 center = {});
// Torus: ring of radius `major` around `axis` through `center`; tube radius `minor` < `major`.
TopoDS_Shape makeTorus(double major, double minor, Vec3 center = {}, Axis axis = Axis::Z);
// Cone (or frustum): base radius r1 at `base`, top radius r2 (may be 0) at `height` along `axis`.
TopoDS_Shape makeCone(double r1, double r2, double height, Vec3 base = {}, Axis axis = Axis::Z);

// Sweeps planar faces along `dir` (unit vector) by `distance` (may be
// negative). Symmetric: `distance` on each side. Faces are fused into one
// solid where they touch. Throws KernelError.
TopoDS_Shape extrude(const std::vector<TopoDS_Shape>& faces, Vec3 dir, double distance, bool symmetric);

// Revolves planar faces about the axis through `origin` along `dir` by
// `angle` radians (2*pi for a full turn). Symmetric: half the angle each way.
TopoDS_Shape revolve(const std::vector<TopoDS_Shape>& faces, Vec3 origin, Vec3 dir, double angle, bool symmetric);

// Edges are referred to by a point on them: each point selects the edge of
// `shape` nearest to it. Throws KernelError if a point is not near any edge
// (farther than `tolerance`).
std::vector<TopoDS_Shape> edgesNear(const TopoDS_Shape& shape, const std::vector<Vec3>& points, double tolerance);

// Lasting names of faces and edges (topological naming). The document names
// each face after the feature that made it (kept while later features only
// trim it); an edge is named by the two faces it lies between. References
// carry the name after a '~'; with a namer set, a name is looked for first
// and the signature below is the fallback (reported through fellBack).
class ElementNamer {
public:
  virtual ~ElementNamer() = default;
  virtual std::string faceName(const TopoDS_Shape& face) const = 0;   // "" when unnamed
  virtual void fellBack(const std::string& name) const = 0;           // that name was not found: matched by shape
};
void setElementNamer(const ElementNamer* namer);   // nullptr: none (signatures only)
const ElementNamer* elementNamer();
// The lasting name of a face or edge of `body` ("" when unnamed).
std::string faceName(const TopoDS_Shape& face);
std::string edgeName(const TopoDS_Shape& body, const TopoDS_Shape& edge);

// Edge references that survive edits of earlier features. A reference is
// "x,y,z" (a point on the edge) or that plus a signature recorded when the
// edge was picked: curve type, position relative to the body's bounding box,
// direction and the normals of the two faces that meet there. On replay the
// best-matching edge of the (possibly resized) body is chosen. References
// are separated by ';'.
std::string edgeReference(const TopoDS_Shape& body, const TopoDS_Shape& edge);
// Upgrades plain points to full references against `body`.
std::string completeEdgeReferences(const TopoDS_Shape& body, const std::string& refs);
std::vector<TopoDS_Shape> resolveEdges(const TopoDS_Shape& body, const std::string& refs);
// The tangent chain of `edge` in `body`: every edge joined to it end to end
// without a corner (the two tangents at the shared vertex within angleTol
// radians of a straight continuation), `edge` first. A fillet or chamfer of
// one edge of the chain rounds all of it.
std::vector<TopoDS_Shape> tangentChain(const TopoDS_Shape& body, const TopoDS_Shape& edge,
                                       double angleTol = 0.5 * 3.14159265358979323846 / 180);
// The faces of `body` reached from `faces` across smooth edges (the faces'
// normals there within angleTol radians), the picked faces first.
std::vector<TopoDS_Shape> tangentFaces(const TopoDS_Shape& body, const std::vector<TopoDS_Shape>& faces,
                                       double angleTol = 1.0 * 3.14159265358979323846 / 180);
// A point on the middle of an edge, for referring to it later.
Vec3 edgeMidpoint(const TopoDS_Shape& edge);

// Vertices of a body, referenced by their position "x,y,z;..." (cm). On
// replay each reference picks the nearest vertex of the body; throws
// KernelError when none is near (the body changed too much).
std::string vertexReference(const TopoDS_Shape& vertex);
std::vector<TopoDS_Shape> resolveVertices(const TopoDS_Shape& body, const std::string& refs);

// Rounds / bevels edges (tangent-continuous neighbours are included). Throws
// KernelError, e.g. when the size does not fit the adjacent faces.
TopoDS_Shape fillet(const TopoDS_Shape& shape, const std::vector<TopoDS_Shape>& edges, double radius);
// Variable radius: `start` at each edge's start, `end` at its end, changing
// smoothly between.
TopoDS_Shape fillet(const TopoDS_Shape& shape, const std::vector<TopoDS_Shape>& edges, double start, double end);
// Chord Length fillet: each edge rounded so the fillet's chord (the width
// across it, face to face) is `chord`: radius = chord / (2 sin(a / 2)), a the
// angle between the two faces' normals at the edge's middle.
// Several selection sets, each its edges and radius, rounded in one go.
TopoDS_Shape filletSets(const TopoDS_Shape& shape, const std::vector<std::pair<std::vector<TopoDS_Shape>, double>>& sets);
TopoDS_Shape filletChord(const TopoDS_Shape& shape, const std::vector<TopoDS_Shape>& edges, double chord);
// Each edge with its own chord length (selection sets).
TopoDS_Shape filletChords(const TopoDS_Shape& shape, const std::vector<TopoDS_Shape>& edges,
                          const std::vector<double>& chords);
// Rule Fillet's edges: every sharp edge of the body between two faces,
// inside corners (`concave`, fillets) and / or outside ones (`convex`, rounds).
std::vector<TopoDS_Shape> sharpEdges(const TopoDS_Shape& shape, bool concave, bool convex);
TopoDS_Shape chamfer(const TopoDS_Shape& shape, const std::vector<TopoDS_Shape>& edges, double distance);
// Unequal chamfers, as in the familiar Chamfer types. TwoDistances: `first`
// along one face of each edge, `second` along the other. DistanceAngle:
// `first` along one face and the chamfer at `second` radians to that face.
// `flip` swaps which face of each edge is the first.
enum class ChamferType { TwoDistances, DistanceAngle };
// Thin Extrude: the band of a flat region's outline that a wall of
// `thickness` covers. Side 1 lies inside the region, Side 2 outside it,
// Center half each way; corners are mitred. Returns flat faces.
enum class WallSide { Side1, Center, Side2 };
std::vector<TopoDS_Shape> wallBand(const TopoDS_Shape& face, WallSide side, double thickness);
// The same for an open chain of curves in a plane with normal n: Side 1 is
// to the left of the curve's direction (n up), Side 2 to the right.
TopoDS_Shape openWallBand(const TopoDS_Shape& wire, Vec3 n, WallSide side, double thickness);
// Rib / Web: thin walls grown from open curves (wires in a plane with
// normal n) until they meet `body`, joined to it. The curves' free ends run
// on straight until they meet the body too.
//   Web: the walls stand on the curves (thickness across them, `side` as
//   Thin Extrude) and rise along n (-n when `flip`) by `depth`, or to the
//   body when depth <= 0.
//   Rib: the wall is `thickness` thick across the sketch plane (half each
//   side) and grows in the plane, away from the curves to the left of the
//   first curve's direction (right when `flip`), by `depth` or to the body.
TopoDS_Shape web(const TopoDS_Shape& body, const std::vector<TopoDS_Shape>& wires, Vec3 n, WallSide side,
                 double thickness, double depth, bool flip);
TopoDS_Shape rib(const TopoDS_Shape& body, const std::vector<TopoDS_Shape>& wires, Vec3 n, double thickness,
                 double depth, bool flip);
TopoDS_Shape chamferEx(const TopoDS_Shape& shape, const std::vector<TopoDS_Shape>& edges, ChamferType type,
                       double first, double second, bool flip);

// Face references, same scheme as edges: "x,y,z" (a point on the face) or
// that plus a signature (surface type, normal, position relative to the
// body's bounding box, area).
std::string faceReference(const TopoDS_Shape& body, const TopoDS_Shape& face);
std::string completeFaceReferences(const TopoDS_Shape& body, const std::string& refs);
std::vector<TopoDS_Shape> resolveFaces(const TopoDS_Shape& body, const std::string& refs);

// Hollows a body. Faces in `openFaces` are removed (open shell); with none,
// the body becomes a closed hollow. Thickness goes inside or outside.
TopoDS_Shape shell(const TopoDS_Shape& body, const std::vector<TopoDS_Shape>& openFaces, double thickness, bool outside);

// Splits a body with a plane. Returns the resulting solids (at least two);
// throws if the plane does not cross the body.
std::vector<TopoDS_Shape> splitByPlane(const TopoDS_Shape& body, Vec3 origin, Vec3 normal);

// Rigid move: rotate by `angle` radians about the axis through `pivot` along
// `axisDir`, then translate by `offset`.
TopoDS_Shape moved(const TopoDS_Shape& s, Vec3 offset, Vec3 pivot, Vec3 axisDir, double angle);
// Mirror image across the plane through `origin` with normal `normal`.
TopoDS_Shape mirrored(const TopoDS_Shape& s, Vec3 origin, Vec3 normal);
// Uniform scale about `center`; factor > 0.
TopoDS_Shape scaled(const TopoDS_Shape& s, double factor, Vec3 center);
// Non-uniform: separate factors along X, Y and Z about `center` (curved faces
// become free-form where the factors differ).
TopoDS_Shape scaledXYZ(const TopoDS_Shape& s, Vec3 factors, Vec3 center);

// Measurement of one or two picked shapes (vertex, edge, face or solid).
struct Measurement {
  enum class Kind { Length, Area, Volume, Angle };
  struct Value {
    std::string name;
    double value = 0;   // internal units: cm, cm^2, cm^3, radians
    Kind kind = Kind::Length;
  };
  std::vector<Value> values;
  bool hasLine = false;   // closest points between two picks
  Vec3 from, to;
};
Measurement measure(const std::vector<TopoDS_Shape>& picks);

// Full extrude: faces moved `startOffset` along `dir`, then swept from
// -back to +forward (back = 0 for one side). `taper` (radians, + widens)
// applies to one-sided extrudes of a single profile at a time.
TopoDS_Shape extrudeEx(const std::vector<TopoDS_Shape>& faces, Vec3 dir, double forward, double back, double taper,
                       double startOffset);

// Sweeps planar faces along a path (connected edges, in any order).
// `twist`: radians the profile turns about the path by its end; `taper`:
// radians its outline leans out (in) along the path; `distance`: the share of
// the path swept (0 - 1).
TopoDS_Shape sweep(const std::vector<TopoDS_Shape>& faces, const std::vector<TopoDS_Shape>& pathEdges,
                   double twist = 0, double taper = 0, double distance = 1);
// Path + Guide Rail: the profiles swept along the path, turned so they keep
// facing the rail (connected edges too, running beside the path); `scale`:
// they also grow or shrink to keep touching it (the profile must touch the
// rail where they start).
TopoDS_Shape sweepGuided(const std::vector<TopoDS_Shape>& faces, const std::vector<TopoDS_Shape>& pathEdges,
                         const std::vector<TopoDS_Shape>& railEdges, bool scale);
// Path + Guide Rail with Stretch: the profile turns to keep facing the rail
// and stretches only in the rail's direction (across it, it keeps its size),
// so its edge nearest the rail follows the rail. An open path only.
// One profile wire (or connected curves) swept along a path beside a guide
// rail, the profile turning to face the rail: None, Scale (grows or shrinks
// to keep touching it) or Stretch (stretches toward it only). `solid`: the
// ends capped into a solid (a closed profile); else the surface alone.
enum class RailScaling { None, Scale, Stretch };
TopoDS_Shape sweepWireAlongRail(const TopoDS_Shape& profile, const std::vector<TopoDS_Shape>& pathEdges,
                                const std::vector<TopoDS_Shape>& railEdges, RailScaling mode, bool solid);
TopoDS_Shape sweepStretched(const std::vector<TopoDS_Shape>& faces, const std::vector<TopoDS_Shape>& pathEdges,
                            const std::vector<TopoDS_Shape>& railEdges);
// Loft with rails: two closed profiles (faces) joined so the sides follow the
// rails (each a chain of edges running from the first profile to the
// second). One rail: each step between them is scaled about its middle to
// touch it; two rails: stretched between them. The ends are the profiles.
TopoDS_Shape loftRails(const TopoDS_Shape& first, const TopoDS_Shape& last,
                       const std::vector<std::vector<TopoDS_Shape>>& rails);
// Lofts through closed sections (faces or wires), in order.
TopoDS_Shape loft(const std::vector<TopoDS_Shape>& sections, bool ruled);
// Loft with a centre line: the profiles (faces' outer wires, in order along
// it) carried along the path's curves, the shape blending between them.
TopoDS_Shape loftAlong(const std::vector<TopoDS_Shape>& sections, const std::vector<TopoDS_Shape>& pathEdges);

// Extrude To Object: the faces (all in one plane, normal `dir`) extruded
// until they reach the plane through `planeOrigin` with normal `planeNormal`
// (tilted planes give a slanted end). Goes whichever way the plane is.
// Extrude up to a body: the profiles run along `dir` until they first meet
// `body` (its curved or flat faces, wherever they are hit first).
TopoDS_Shape extrudeToBody(const std::vector<TopoDS_Shape>& faces, Vec3 dir, const TopoDS_Shape& body);
TopoDS_Shape extrudeToPlane(const std::vector<TopoDS_Shape>& faces, Vec3 dir, Vec3 planeOrigin, Vec3 planeNormal);

// Pipe / Coil sections.
enum class Section { Circular, Square, Triangular };

// Pipe: a section of `size` (diameter, or side) swept along a connected chain
// of path edges, starting at its first end. wall > 0 makes it hollow with
// that wall thickness. Throws KernelError.
TopoDS_Shape pipe(const std::vector<TopoDS_Shape>& pathEdges, Section section, double size, double wall);

// Coil: a section swept along a helix about the axis through `origin` along
// `axis` (`xdir` is where the helix starts). `diameter` is the helix
// diameter, `height` its length along the axis, `taper` widens it (rad).
// Section position: 0 on the helix, 1 inside it, 2 outside it.
// Throws KernelError (e.g. coils that would overlap).
TopoDS_Shape coil(Vec3 origin, Vec3 axis, Vec3 xdir, double diameter, double turns, double height, double taper,
                  Section section, double size, int position);
// Press Pull: moves planar faces of a body along their outward normal by
// `distance` (positive adds material, negative removes it).
TopoDS_Shape pressPull(const TopoDS_Shape& body, const std::vector<TopoDS_Shape>& faces, double distance);

// Thread (ISO metric 60 degree profile) cut into a cylindrical face: an
// external thread on a shaft or an internal one in a hole, decided by the
// face. `pitch` <= 0 picks the coarse ISO pitch for the face's diameter.
// `length` <= 0 threads the whole face; otherwise from `offset` along it.
struct ThreadInfo {
  double diameter = 0;   // of the face (cm)
  double pitch = 0;      // used (cm)
  bool internal = false;
};
TopoDS_Shape thread(const TopoDS_Shape& body, const TopoDS_Shape& face, double pitch, double offset, double length,
                    bool rightHand, ThreadInfo* info = nullptr);
// The thread groove alone, as a solid to cut away: a 60 degree V swept along
// a helix of `radius` from `start` along `axisDir` for `length` (the V's
// tip points away from the axis for an internal thread, towards it for an
// external one). `xDir` (across the axis) is where the helix starts.
TopoDS_Shape threadTool(Vec3 start, Vec3 axisDir, Vec3 xDir, double radius, double length, double pitch, bool rightHand,
                        bool internal);
// The coarse ISO metric pitch for a nominal diameter (cm).
double isoCoarsePitch(double diameter);

// Offset Face: moves faces of any kind along their normals (positive grows
// the body); neighbouring faces extend or trim to meet them.
TopoDS_Shape offsetFaces(const TopoDS_Shape& body, const std::vector<TopoDS_Shape>& faces, double distance);

// Draft: tilts faces by `angle` (rad) about where they cross the neutral
// plane (through `planeOrigin`, normal `pullDir`), measured from the pull
// direction. Positive adds material above the plane. Faces tangent to
// a picked face are drafted with it unless `withTangentFaces` is false.
// `fixedEdge`: 0 the plane through planeOrigin; 1 each face keeps its own
// lowest edge along the pull direction (a parting line at each face's
// bottom); 2 its highest.
TopoDS_Shape draft(const TopoDS_Shape& body, const std::vector<TopoDS_Shape>& faces, Vec3 pullDir, Vec3 planeOrigin,
                   double angle,
                   bool withTangentFaces = true, int fixedEdge = 0);
// Two-sided draft: the faces are split where the neutral plane crosses them;
// the parts on the pull side tilt by `angle`, the parts on the other side by
// `angle2` the other way (each half released in its own direction).
TopoDS_Shape draftTwoSides(const TopoDS_Shape& body, const std::vector<TopoDS_Shape>& faces, Vec3 pullDir, Vec3 planeOrigin,
                           double angle, double angle2);

// Parting-line draft: each face tilts by `angle` about its own stretch of
// the parting line (a plane through it, leaning with the line), on the pull
// side of it; with `bothSides`, faces on the other side tilt by `angle2` the
// other way. `parting`: edges of the body, or (with `carry`, a sketch's
// normal) curves carried along it onto the faces, which are split there
// first. No faces with edges: the faces along them. A face's stretch of the
// line must lie in one plane.
TopoDS_Shape draftPartingLine(const TopoDS_Shape& body, const std::vector<TopoDS_Shape>& faces, const TopoDS_Shape& parting,
                              std::optional<Vec3> carry, Vec3 pullDir, double angle, double angle2, bool bothSides);

// Thicken: faces (of any body) made into a solid wall `thickness` thick,
// grown along the faces' normals (negative: inward), or half each way when
// `symmetric`.
TopoDS_Shape thicken(const std::vector<TopoDS_Shape>& faces, double thickness, bool symmetric);
// Create Form: a smooth surface shaped by a grid of control points
// (rows x columns, row-major), cubic where there are enough points. `closedU`:
// the rows wrap round (a tube), the surface periodic along them.
TopoDS_Shape formSurface(const std::vector<Vec3>& points, int rows, int cols, bool closedU);
// A closed form (a sphere or box form): rows wrap round and the first and
// last rows are each pinched to one point, so the surface closes on itself;
// the solid it bounds.
TopoDS_Shape formSolid(const std::vector<Vec3>& points, int rows, int cols);

// Faces as a feature (the familiar Pattern Type: Faces): the solid that the
// picked faces of `body` enclose together with flat caps over the outlines
// where they meet the rest of the body: a boss's sides and top, a pocket's
// walls and floor, a hole's wall. `added` says whether it stands out of the
// body (join its copies) or is cut into it (cut them). Throws KernelError
// when an outline is not flat or the faces enclose nothing.
TopoDS_Shape faceFeature(const TopoDS_Shape& body, const std::vector<TopoDS_Shape>& faces, bool& added);

// Extrude To Object, a face: the profiles swept along `dir` up to where they
// meet the face's surface, extended past the face's edges (a cylinder all
// the way round and along, a plane without end, a free-form face grown at
// its sides). Throws KernelError when the surface is not in the way.
// `extend` false: only the face itself stops the profiles (it must cover
// them all the way across).
TopoDS_Shape extrudeToFace(const std::vector<TopoDS_Shape>& faces, Vec3 dir, const TopoDS_Shape& face,
                           bool extend = true);

// Replace Face: the body grown out through `faces` (or trimmed back) to the
// surface of `target`, extended past its edges, as the familiar tool does.
TopoDS_Shape replaceFaces(const TopoDS_Shape& body, const std::vector<TopoDS_Shape>& faces, const TopoDS_Shape& target);

// Silhouette Split: where a face's outline lies seen along `dir` (its
// normal at right angles to `dir`): for a cylinder, the plane through its
// axis facing the view; for a sphere, the plane through its centre. Returns
// that plane's origin and normal; KernelError for other faces, or a
// cylinder seen straight along its axis.
// A free-form face (or any) split along its outline seen along `dir`: the
// curves on it where the surface turns edge-on to the view. Throws when the
// outline does not cross the face.
TopoDS_Shape silhouetteSplitFace(const TopoDS_Shape& body, const TopoDS_Shape& face, Vec3 dir);
std::pair<Vec3, Vec3> silhouettePlane(const TopoDS_Shape& face, Vec3 dir);

// Whether two solids overlap or touch.
bool touching(const TopoDS_Shape& a, const TopoDS_Shape& b);

// Boundary Fill: the closed cells that tool solids and faces divide space
// into (every region they bound, inside a tool or between tools), ordered by
// centre (x, then y, then z, then the smaller first). Throws KernelError when
// they bound nothing.
std::vector<TopoDS_Shape> boundaryCells(const std::vector<TopoDS_Shape>& tools);
// A point strictly inside a solid, and whether a point is strictly inside.
Vec3 interiorPoint(const TopoDS_Shape& solid);
bool containsPoint(const TopoDS_Shape& solid, Vec3 p);

// Emboss: flat profile faces (a sketch's regions) put onto `face` and grown
// `depth` from it along its normal: outward for an emboss, into the body for
// a deboss (negative depth). On a cylinder with `wrap`, the profiles are
// rolled round it keeping their lengths (the sketch plane must be parallel to
// the cylinder's axis); otherwise they are projected along their plane's
// normal. Returns the solid to join (emboss) or cut (deboss).
TopoDS_Shape embossTool(const std::vector<TopoDS_Shape>& profiles, const TopoDS_Shape& face, double depth, bool wrap);

// Delete (faces): removes faces and lets their neighbours grow over the gap
// (holes, fillets, chamfers, bosses ...), as the familiar Delete does.
TopoDS_Shape deleteFaces(const TopoDS_Shape& body, const std::vector<TopoDS_Shape>& faces);

// Split Face: cuts faces where a plane (through `planeOrigin`, normal
// `normal`) crosses them; the body keeps its shape, with more faces.
TopoDS_Shape splitFaces(const TopoDS_Shape& body, const std::vector<TopoDS_Shape>& faces, Vec3 normal, Vec3 planeOrigin);
// Split Face with sketch curves: the curves swept along `dir` (both ways,
// past the body) cut the picked faces where they cross them (Along Vector).
// Curves that cross a face only part way leave it whole.
// Split Face by another body (a solid or a surface): cut where its faces
// cross the picked faces.
TopoDS_Shape splitFacesByBody(const TopoDS_Shape& body, const std::vector<TopoDS_Shape>& faces, const TopoDS_Shape& tool,
                              bool extend = false);   // extend: the tool's faces carried on past their edges
TopoDS_Shape splitFacesByCurves(const TopoDS_Shape& body, const std::vector<TopoDS_Shape>& faces, const TopoDS_Shape& curves,
                                Vec3 dir);
// Closest Point: each curve laid on the faces at its nearest points (a
// normal projection), cutting them there.
TopoDS_Shape splitFacesByCurvesClosest(const TopoDS_Shape& body, const std::vector<TopoDS_Shape>& faces,
                                       const TopoDS_Shape& curves);

enum class BooleanOp { Join, Cut, Intersect };
// Boolean of `target` with `tool`, faces merged afterwards. Throws KernelError
// if OCCT fails or the result is empty (e.g. a cut that removes everything).
TopoDS_Shape boolean(BooleanOp op, const TopoDS_Shape& target, const TopoDS_Shape& tool);
// Whether two solids share some volume (touching faces do not count).
bool overlaps(const TopoDS_Shape& a, const TopoDS_Shape& b);

bool isValid(const TopoDS_Shape& s);   // BRepCheck_Analyzer
MassProperties massProperties(const TopoDS_Shape& s);
BoundingBox boundingBox(const TopoDS_Shape& s);
TopologyCounts topologyCounts(const TopoDS_Shape& s);
// Faces counted as smooth patches: neighbouring faces lying on the same
// surface (split by a seam or by a line where the body touches itself) count
// once, as a person would count them.
int smoothPatchCount(const TopoDS_Shape& s);
// The point of a body's surface nearest p, and the outward normal there.
struct SurfacePoint {
  Vec3 point, normal;
};
std::optional<SurfacePoint> pointOnBody(const TopoDS_Shape& body, Vec3 p);

// ---------------------------------------------------------------------------
// Surfaces (SURFACE tab). Results are faces or open shells: surface bodies.

// No solid in it, but faces: a surface body.
bool isSurfaceBody(const TopoDS_Shape& s);
// Curves (edges, wires, or profile faces: their outer wire) swept straight
// along `dir`, from -back to +forward.
TopoDS_Shape surfaceExtrude(const std::vector<TopoDS_Shape>& curves, Vec3 dir, double forward, double back);
TopoDS_Shape surfaceRevolve(const std::vector<TopoDS_Shape>& curves, Vec3 origin, Vec3 dir, double angle, bool symmetric);
// Sections: wires, edges, profile faces (outer wire) or a vertex at either end.
TopoDS_Shape surfaceLoft(const std::vector<TopoDS_Shape>& sections, bool ruled, bool closed);
// Surface Loft with rails between two curves, open or closed (each a chain of
// edges; a closed pair goes through loftRails' way of lining them up): one
// rail scales each step about its middle to touch it, two stretch it between
// them. A surface, not a solid.
TopoDS_Shape surfaceLoftRails(const TopoDS_Shape& first, const TopoDS_Shape& last,
                              const std::vector<std::vector<TopoDS_Shape>>& rails);
TopoDS_Shape surfaceSweep(const std::vector<TopoDS_Shape>& curves, const std::vector<TopoDS_Shape>& pathEdges);
// Surface Sweep with a guide rail (see sweepWireAlongRail): each curve swept, joined.
TopoDS_Shape surfaceSweepRail(const std::vector<TopoDS_Shape>& curves, const std::vector<TopoDS_Shape>& pathEdges,
                              const std::vector<TopoDS_Shape>& railEdges, RailScaling mode);
// A face filling one closed loop of edges (flat when the loop is flat).
// `guides`: curves inside the loop the surface also passes through (Fill).
TopoDS_Shape patch(const std::vector<TopoDS_Shape>& boundary, const std::vector<TopoDS_Shape>& guides = {});
// Edges of `body` round an opening filled so the patch meets the faces next
// to them smoothly (tangent, G1) instead of just touching them.
TopoDS_Shape patchTangent(const TopoDS_Shape& body, const std::vector<TopoDS_Shape>& edges,
                          const std::vector<TopoDS_Shape>& guides = {});
// Faces offset along their normals (a copy; the originals stay).
TopoDS_Shape offsetSurface(const std::vector<TopoDS_Shape>& faces, double distance);
// Sews surface bodies along shared edges; a watertight result becomes a solid
// (*solid set true).
TopoDS_Shape stitch(const std::vector<TopoDS_Shape>& bodies, double tolerance, bool* solid = nullptr);
// Every face of a body on its own.
std::vector<TopoDS_Shape> unstitch(const TopoDS_Shape& body);
// The surface split by `tool` (a body or a face); the pieces under the points
// in `removeAt` are removed.
TopoDS_Shape trimSurface(const TopoDS_Shape& surface, const TopoDS_Shape& tool, const std::vector<Vec3>& removeAt);
// A flat face big enough to cut through `around`, for plane tools.
TopoDS_Shape planeTool(Vec3 origin, Vec3 normal, const TopoDS_Shape& around);
// Open edges of a surface body carried on along their face's surface
// (Natural extension) by `distance`.
TopoDS_Shape extendSurface(const TopoDS_Shape& body, const std::vector<TopoDS_Shape>& edges, double distance);
// Ruled surface: a strip of `distance` leaving each picked edge. Tangent:
// carrying on along the edge's face, Normal: square to it; `angle` (radians)
// turns the strip about the edge from there. Direction (when `direction` is
// given): every ruling along that direction, tilted `angle` away from the
// face. A new surface body.
TopoDS_Shape ruledSurface(const TopoDS_Shape& body, const std::vector<TopoDS_Shape>& edges, double distance,
                          double angle, bool normal, bool flip, const Vec3* direction = nullptr);
// Where `point` lies on `face`, as distances (cm) along the face's u and v
// from the middle of its parameters, measured with the surface's rate there
// (what a decal wrapped round the face uses as its x, y).
std::pair<double, double> faceOffsets(const TopoDS_Shape& face, Vec3 point);
// The body with its faces (or only `faces`) turned to face the other way.
TopoDS_Shape reverseNormal(const TopoDS_Shape& body, const std::vector<TopoDS_Shape>& faces);
// Faces (all when `faces` is empty) rebuilt without their holes; `natural`:
// out to the full extent of their surface (its parameter box when unbounded).
TopoDS_Shape untrim(const TopoDS_Shape& body, const std::vector<TopoDS_Shape>& faces, bool natural);

// ---------------------------------------------------------------------------
// Sheet metal (SHEET METAL tab).

// Profiles grown `thickness` along `normal` (the other way when flipped).
TopoDS_Shape sheetBase(const std::vector<TopoDS_Shape>& faces, Vec3 normal, double thickness, bool flip);
// An edge flange on a straight edge along the side of a sheet: a bend of
// inner `radius` turning `angle` (0 < angle < 180 deg) away from the face the
// edge is on (toward it when flipped), then a straight wall `height` long.
struct EdgeFlange {
  TopoDS_Shape folded;     // the body with the flange
  TopoDS_Shape side;       // the side face the flange grows from (before bending)
  Vec3 sideNormal;         // its outward normal
  Vec3 axisPoint, axisDir; // the bend axis
  double turn = 0;         // signed angle about axisDir
  Vec3 faceNormal;         // the new wall's face normal (parent face normal, turned)
  Vec3 wallCentre;         // the middle of the new wall
  Vec3 parentNormal, parentPoint;   // the face the edge was on
};
// `offsetStart` / `offsetEnd`: how far short of the edge's ends the flange
// stops (0, 0: the full edge).
EdgeFlange edgeFlange(const TopoDS_Shape& body, const TopoDS_Shape& edge, double thickness, double radius,
                      double angle, double height, bool flip, double offsetStart = 0, double offsetEnd = 0);
// Contour Flange: a sheet bent along an open chain of straight lines (the
// points, in order, in a plane with normal `normal`): each corner becomes a
// bend of inner radius `radius`, the material `thickness` thick on the left
// of the chain (seen from the normal; the right when `right`), the profile
// carried `distance` along the normal (the other way when `flip`).
struct ContourWall {
  Vec3 normal, centre;          // its face normal and middle
  std::array<double, 12> toFlat;   // the move that lays it flat (gp_Trsf values, row by row)
  // The bend before this wall, on the flat (bendLength 0: none): its zone's
  // start edge (bendA to bendB), running bendS for bendLength, the sheet's
  // normal there, and the axis it turns bendTurn about (laid flat with the
  // wall before).
  Vec3 bendA, bendB, bendS, bendN, bendAxisPoint, bendAxisDir;
  double bendLength = 0, bendTurn = 0;
};
struct ContourFlange {
  TopoDS_Shape folded, flat;
  std::vector<ContourWall> walls;
  std::vector<std::pair<Vec3, Vec3>> bendLines;   // on the flat, each bend's centre line
};
ContourFlange contourFlange(const std::vector<Vec3>& points, Vec3 normal, double thickness, double radius,
                            double kFactor, double distance, bool right, bool flip);
// Bend: a sheet bent along a line on one of its faces (the line's point and
// direction, that face's outward normal). The bend's middle is on the line;
// the part on the `moving` side (+across = direction x normal, or the other
// way) turns `angle` away from the face (toward it when flipped) about an
// axis that keeps the sheet's length on the neutral layer. `move` is the
// rigid move the moving part made (gp_Trsf values, row by row).
struct SheetBend {
  TopoDS_Shape folded;
  std::array<double, 12> move;
  Vec3 across;          // unit, in the sheet, square to the line, toward the moving side
  double allowance = 0; // the bend's length on the neutral layer
  // The bend itself: its axis and turn, and where its zone starts on the
  // sheet before bending (a point on the line's face, the line's direction).
  Vec3 axisPoint, axisDir, edgePoint, lineDir;
  double turn = 0;
};
SheetBend bendSheet(const TopoDS_Shape& body, Vec3 point, Vec3 direction, Vec3 faceNormal, double thickness,
                    double radius, double kFactor, double angle, bool flip, bool otherSide);
// Corner relief where two flanges meet: the tool to cut away, centred on the
// corner (on the face the flanges' edges lie on), `reach` either way along
// the face normal. Round: a cylinder `size` across; square: a `size` square
// with sides along `along` and normal x along.
TopoDS_Shape cornerRelief(Vec3 corner, Vec3 normal, Vec3 along, double size, double reach, bool square);
// The flat strip a flange becomes: the side face swept `length` along `dir`.
TopoDS_Shape flatStrip(const TopoDS_Shape& side, Vec3 dir, double length);
TopoDS_Shape fuseSheet(const TopoDS_Shape& a, const TopoDS_Shape& b);
// The body with straight lines (pairs of end points) drawn onto the faces
// they lie on, splitting them (bend lines on a flat pattern).
TopoDS_Shape imprintLines(const TopoDS_Shape& body, const std::vector<std::pair<Vec3, Vec3>>& lines);

// ---------------------------------------------------------------------------
// Drawings: hidden-line projections.

struct Polyline2D {
  std::vector<std::pair<double, double>> points;   // in the view plane (cm)
  bool circle = false;                             // a circle or arc seen square on
  double cx = 0, cy = 0, r = 0, a0 = 0, a1 = 0;    // ... its centre, radius, start / end angle (radians)
};
struct Projection2D {
  std::vector<Polyline2D> visible, tangent, hidden;   // tangent: smooth edges between faces
  // Section views: each cut face as closed loops (outer and holes), to hatch.
  std::vector<std::vector<std::vector<std::pair<double, double>>>> cutFaces;
  std::vector<int> cutBodies;   // which of the shapes each cut face belongs to
  std::array<double, 4> box{0, 0, 0, 0};               // xmin, ymin, xmax, ymax
};
// The bodies seen from `towardViewer` (pointing at the viewer) with `right`
// to the right; curves split into visible and hidden parts.
Projection2D projectView(const std::vector<TopoDS_Shape>& shapes, Vec3 towardViewer, Vec3 right, bool withHidden,
                         double deflection = 0.005);
// A section view: the bodies cut by the plane through `planePoint` square to
// `towardViewer`, the part between the plane and the viewer taken away, seen
// as projectView sees it, with the cut faces in `cutFaces`. `half`: a half
// section, only the part right of `planePoint` (along `right`) taken away.
Projection2D sectionView(const std::vector<TopoDS_Shape>& shapes, Vec3 towardViewer, Vec3 right, Vec3 planePoint,
                         bool withHidden, double deflection = 0.005, bool half = false);

} // namespace tsr::kernel
