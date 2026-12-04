# Roadmap

Goal: a native Kubuntu/KDE parametric CAD application that works the way people who know Fusion expect (same
workflow, same concepts, compatible scripting API), built only from original code and artwork. PCB/electronics is out
of scope.

Each phase ends with something usable; nothing below is promised by date.

| Phase | Delivers | State |
|---|---|---|
| P0 | Command framework, OCAF document, undo, `.tsr` files, Python API, app shell | done |
| P1 | 3D viewport, ViewCube, navigation, primitives with booleans, parametric timeline (edit/suppress/delete) | done |
| P2 | **Sketching + Extrude**: sketch on a plane or face; line, rectangle, circle, arc, point, construction; constraints and dimensions with our own solver; fully-constrained colouring; Extrude with profile picking | **done (this release)** |
| P3a | **Revolve, Fillet, Chamfer** with edge picking that survives edits | **done (this release)** |
| P3b | **More features**: Shell, Hole, Sweep, Loft, Draft; extrude To Object/All/taper; trim/offset/spline/fillet in sketches ✅; in-canvas drag arrows ✅ (Extrude, Press Pull, Fillet, Chamfer); topological naming | next |
| P4 | **Construction and patterns**: offset/angle/midplane planes, axes, points; rectangular/circular/path patterns; mirror; Combine, Split Body, Move/Copy, Press Pull | |
| P5 | **Parameters and expressions**: `d1 = width/2 + 3 mm`, parameter table, every input accepts expressions | **done** (sketch dimensions and feature values are named model parameters; rename, favourites, filter) |
| P6 | **Components and assemblies**: components, joints (rigid, revolute, slider, ...), motion, interference | |
| P7 | **Import/export**: STEP, IGES, STL, 3MF, OBJ, DXF; 3D-print export | |
| P8 | **Drawings**: 2D drawings from the model with views, sections, dimensions, PDF/DXF output | **done** (standard and isometric views from any base side, section A-A, detail view, title block, dimensions, notes and symbols, diameter notes, hole table, several sheets, PDF / DXF) |
| P9 | **Inspect and appearance**: measure, section analysis, materials and appearances, physical properties | |
| P10 | **Scripting parity**: the `adsk.core` / `adsk.fusion` API surface needed to run typical Fusion add-ins | **partly done** (parameters, sketches with lines, rectangles, circles, arcs, splines and points, profiles, extrude, revolve, fillet, chamfer, offset planes, bodies, edges and faces, messageBox; run(context) is called) |
| P13 | **Surface and sheet metal**: SURFACE tab (extrude, revolve, sweep, loft, patch, offset, stitch, unstitch, trim, extend, ruled, untrim, reverse normal), SHEET METAL tab (flange with rules, contour flange, edge flange, flat pattern with bend lines) | **done** |
| later | Drawing annotations (notes, GD&T, parts lists, surface finish and weld symbols) ✅, several sheets ✅ | done |

Not planned: cloud storage/collaboration (designs are local files), anything that copies Autodesk branding,
icons, file formats that are not publicly documented, or product names.

## Fusion feature checklist

Tracked against the menus people know. Done = usable today.

**Create**: Sketch ✅ · Extrude ✅ (distance, all, two sides, symmetric, start offset, taper, thin (Side 1 / Center / Side 2; profiles or open curves), body faces, drag arrow (a second arrow for Two Sides), to object (planes, faces; curved faces extended), Participant Bodies) · Revolve ✅ · Box/Cylinder/Sphere/Torus/Cone ✅ · Mirror ✅ (bodies, features or faces) · Hole ✅ (on any face by clicking, or at sketch points; simple, counterbore, countersink; 118° drill point) · Rectangular Pattern ✅ (features, bodies or faces, Extent / Spacing, drag arrows) · Circular Pattern ✅ (features, bodies or faces) · Sweep ✅ (sketch path or body edges; guide rail: scale, stretch or none) · Loft ✅ (exact polygon-to-circle, to a point, rails) · Rib ✅ · Web ✅ · Emboss ✅ (emboss / deboss; wrapped round cylinders or projected; text) · Thread ✅ (ISO metric, ANSI Unified UNC / UNF; cosmetic or modeled) · Coil ✅ · Pipe ✅ · Pattern on Path ✅ (spacing / extent, identical / path direction; features, bodies or faces) · Thicken ✅ (faces) · Boundary Fill ✅ (bodies and a plane; cells ticked in a list or clicked in the canvas; new body, join, cut, intersect; remove tools) · Create Form 🟡 (plane, cylinder, sphere and box forms, control points dragged with the triad, thickness; no creases or inserted edges yet)

**Modify**: Fillet ✅ (constant, chord length, variable; selection sets with their own radius; setback corners still to come) · Chamfer ✅ · Shell ✅ · Combine ✅ · Split Body ✅ · Move/Copy ✅ (several bodies; Free Move triad: arrows, rings, plane squares; Set Pivot on a vertex; Translate; Rotate; Point to Point, Point to Position) · Scale ✅ · Remove ✅ · Press Pull ✅ · Draft ✅ (one side, two sides, symmetric; fixed plane, each face's own edge, or a parting line from edges or a sketch) · Replace Face ✅ (to a plane or any face, extended; Tangent Chain) · Align ✅ (faces, edges, points; flip, angle) · Silhouette Split ✅ (cylinders, cones, spheres, tori along the axis, free-form faces; faces or solid body) · Offset Face ✅ · Split Face ✅ (plane, sketch curves) · Delete (faces) ✅ · Physical Material ✅ (built-in, your own library, carried in designs; Material Editor; mechanical and thermal properties) · Appearance ✅ (bodies and single faces; swatch panel; image textures on bodies) · Change Parameters (table) ✅ · Compute All ✅

**Surface**: Extrude ✅ · Revolve ✅ · Sweep ✅ (guide rail: scale, stretch or none) · Loft ✅ (rails) · Patch ✅ (sketch profiles, edge loops, guide curves) · Offset ✅ · Stitch ✅ (closed: solid) · Unstitch ✅ · Trim ✅ (body or plane tool) · Extend ✅ (natural, tangent keeping trims) · Thicken ✅ · Ruled ✅ (tangent / normal / direction, angle) · Untrim ✅ (holes, or the whole surface) · Reverse Normal ✅

**Sheet Metal**: Flange ✅ (rules: thickness, bend radius, K-factor) · Edge Flange ✅ (height, angle, flip; on flanges too) · Flat Pattern ✅ (bend lines, holes and cuts) · Contour Flange ✅ (one side or symmetric) · Bend ✅ (along a sketched line) · Corner relief ✅ (round or square, where edge flanges meet) · Corner close / miter ✅ (the flanges carried on until they meet; a miter gap along the diagonal) · Unfold / Refold ✅ (cuts made flat go back with their walls, wrapped round bends; cuts across bends unrolled in the flat pattern)

**Assemble**: New Component ✅ · Activate Component ✅ · Create Components from Bodies ✅ · Ground / Unground ✅ · Joint ✅ (rigid, revolute, slider, cylindrical, pin-slot, planar, ball; motion limits) · As-Built Joint ✅ · Joint Origin ✅ (offsets, angle, flip; joints take it by name) · Rigid Group ✅ · Drive Joints ✅ · Motion Link ✅ · Motion Study ✅ (steps of joint values in time, played; kept with the design) · Contact Sets ✅ (Drive Joints stops where ticked components would overlap)

**Configure**: Configurations ✅ (export all rows; parameters, feature values, sketch dimensions, suppression, materials and appearances per row; activate)

**Construct**: Offset Plane ✅ · Plane at Angle ✅ (about a plane's axis or an edge) · Midplane ✅ · Plane Along Path ✅ (edges or a sketch curve; proportional or physical) · axes and points picked in the canvas ✅ · Tangent Plane ✅ (cylinders, cones) · Plane through three points ✅ · Plane through two edges ✅ · Plane tangent to face at point ✅ · Axis perpendicular at point ✅ · Axis ✅ (cylinder/cone/torus, edge, two points, two planes) · Point ✅ (vertex, two edges, three planes, centre, edge and plane, along a path)

**Inspect**: Measure ✅ · Interference ✅ · Section Analysis ✅ · Center of Mass ✅ · Curvature Comb ✅ · Zebra ✅ · Draft Analysis ✅ · Curvature Map ✅ · Isocurve ✅ · Minimum Radius ✅ · Accessibility ✅ (by facing; no shadowing yet)

**Display**: ViewCube ✅ (faces, edges, corners, drag to orbit) · Named Views ✅ · Visual Style ✅ (all six, hidden-line wireframes) · Orthographic / Perspective ✅ · Environment ✅ (four presets) · Ground shadow ✅ · Layout grid ✅ (the ground grid)

**Insert**: Insert Mesh / CAD (STEP, IGES, STL, BREP) ✅ · Insert Design ✅ (a .tsr as a component; follows its file when it changes) · Insert SVG ✅ (paths, shapes, transforms) · Insert DXF ✅ (lines, arcs, circles, polylines with bulges, splines, ellipses) · Canvas ✅ (image on a plane; offset, width, rotation, opacity, mirror) · Decal ✅ (image on a selected face, wrapped round curved ones; follows it) · McMaster-style part libraries (no)

**Select**: Select ✅ · Selection filters (bodies, faces, edges, vertices) ✅ · Window ✅ · Freeform ✅ · Paint ✅ (SELECT menu or command search) · Select Through ✅ (toggle; off: only what can be seen) · Selection Sets ✅ (bodies, components, faces, edges, vertices, sketch curves)

**Sketch**: Line ✅ · Rectangle ✅ · Circle ✅ · Arc ✅ · Point ✅ · Construction ✅ · Dimension ✅ · on-canvas size boxes (Tab / Enter) ✅ · Center Rectangle ✅ · Polygon ✅ (circumscribed, inscribed, edge; Polygon constraint) · Slot ✅ · Trim ✅ (lines, arcs, circles, ellipses, splines, conics) · Midpoint Line ✅ · 3-Point Rectangle ✅ · 2-Point / 3-Point / Tangent circles ✅ · 3-Point / Tangent arcs ✅ · Ellipse ✅ · Spline ✅ (fit point, control point, tangent handles) · Conic ✅ (rho box while drawing) · Text ✅ (point, box, path) · Mirror ✅ · Circular/Rectangular Pattern ✅ · Project ✅ / Intersect ✅ / Include 3D Geometry ✅ · Project to Surface ✅ (along the sketch normal, X / Y / Z, a picked edge, or to the closest point) · 3D Sketch ✅ (corners in space, point heights, a move triad on points) · Fillet ✅ (lines, arcs, splines, conics, elliptical arcs; crossing curves trimmed, short lines extended) · Tangent ✅ (also where a spline or elliptical arc meets another curve) · Chamfer ✅ (lines, arcs; equal, two distances, distance and angle) · Offset ✅ (chains, ellipses, splines; one offset constraint per chain or curve, the copy following its original) · Extend ✅ (lines, arcs, elliptical arcs, splines) · Break ✅ · Sketch Scale ✅ · Move/Copy ✅

**Sketch constraints**: Horizontal/Vertical ✅ · Coincident ✅ · Tangent ✅ · Equal ✅ · Parallel ✅ · Perpendicular ✅ · Fix ✅ · Midpoint ✅ · Concentric ✅ · Collinear ✅ · Symmetry ✅ · Curvature ✅ (G2, fit point splines) · Polygon ✅; Sketch Palette ✅ (feature options, linetype, Look At, grid, snap, slice, show profiles/points/dimensions/constraints/construction)

**File and settings**: Document units ✅ · Recent designs ✅ · Sketch to DXF ✅ · Export (STEP, IGES, STL, 3MF, OBJ, BREP) ✅ · 3D Print ✅ · Capture Image ✅ · Preferences: navigation presets, zoom direction, orbit type, camera ✅ · Grid settings and snap ✅ · Named Views ✅ · Incremental Move ✅ (Preferences: linear and angular steps for drag arrows and the move triad) · Y-up modeling orientation ✅ (Preferences) · Design history export ✅ (File > Export History as Script: a Python script that rebuilds the design; run it with Run Script)
