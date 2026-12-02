# Known gaps

Every known difference between Tessera and the behaviour it aims for. One row per item; closed items are struck
through and kept for history.
One line per item: id, what differs, why, and the phase that closes it.

| Id | Divergence | Reason | Closes in |
|---|---|---|---|
| P0-1 | ~~Expressions accept only `number [unit]`~~ Closed: arithmetic, `^`, parentheses, parameters, `pi`, and sqrt/sin/cos/tan/asin/acos/atan/atan2/abs/sign/floor/ceil/round/min/max/exp/ln/log/pow | | closed (P5) |
| P0-2 | The ribbon is a `QTabWidget` in a fixed toolbar with code-painted icons; no KDDockWidgets | P0 scope; icons must be rebuilt from spec, not copied | P0 follow-up / R2 |
| P0-3 | ~~`.tsr` members are all STORED~~ Closed: members are deflated when that is smaller (older STORED files still open) | | closed |
| P0-4 | Undo depth is capped at 1,000,000 steps, not unbounded | OCAF needs a numeric limit | accepted |
| P0-5 | ~~No 3D viewport~~ Closed: OCCT AIS viewport with ViewCube, grid, selection and standard views | | closed (P1) |
| P0-6 | adsk shim covers only `Application.get/activeProduct/version`, `ValueInput.createByReal/createByString`, `Design.cast/userParameters/rootComponent`, `UserParameters.add/count/item/itemByName`, `UserParameter` name/unit, settable `expression`/`value`/`comment`, `isDeletable`, `deleteMe()`, `Component.bRepBodies`, `BRepBody.name/volume/area`; and the common sketch / extrude path: `Point3D.create`, `Component.sketches` / `features` / `xY`-`xZ`-`yZConstructionPlane`, `Sketches.add/count/item`, `Sketch.name/sketchCurves/profiles`, `SketchLines.addByTwoPoints/addTwoPointRectangle/addCenterPointRectangle`, `SketchCircles.addByCenterRadius`, `SketchArcs.addByCenterStartSweep`, `SketchFittedSplines.add`, `Sketch.sketchPoints` (`add`, `count`), `Sketch.sketchDimensions` (`addDistanceDimension` aligned / horizontal / vertical, `addDiameterDimension`) with `SketchDimension.value/parameter` and `ModelParameter.name/value/expression`, `SketchLine.start/endSketchPoint`, `SketchCircle.centerSketchPoint`, `SketchPoint.geometry` (rectangles come with horizontal / vertical constraints), `Sketch.geometricConstraints` (`addHorizontal/Vertical/Parallel/Perpendicular/Equal/Tangent/Concentric/Coincident`), `Profiles.count/item`, `ExtrudeFeatures.addSimple/createInput/add` (`setDistanceExtent`), `RevolveFeatures.createInput/add` (`setAngleExtent`, about `x`/`y`/`zConstructionAxis`), `FeatureOperations`, `ObjectCollection`, `BRepBody.edges/faces`, `BRepEdge.pointOnEdge/length`, `BRepFace.area/edges`, `FilletFeatures.createInput/add` (`addConstantRadiusEdgeSet`, up to three sets), `ChamferFeatures.createInput/add` (`setToEqualDistance`), `ConstructionPlanes.createInput/add/count/item` (`setByOffset`), `ExtrudeFeature.bodies`, `CombineFeatures.createInput/add` (`operation`, `isKeepToolBodies`), `RectangularPatternFeatures` / `CircularPatternFeatures` `.createInput/add` (one body, an origin axis, `quantity`, `totalAngle`, `PatternDistanceType`; copies as new bodies), `Design.unitsManager` (`defaultLengthUnits`, `evaluateExpression`, `convert`, `formatInternalValue`), `Application.userInterface.messageBox` (written to the script's output, answered OK), `DialogResults`, `MessageBoxButtonTypes`, `MessageBoxIconTypes` (a sketch on XZ keeps Tessera's axes: its y is world Z) | P0 scope | R6 / P10 |
| P0-7 | adsk error behaviour (exception type and text) is assumed to be `RuntimeError` with a message; not yet checked against the reference | Not yet probed in the reference (R6) | R6 |
| P0-8 | Builds against OCCT 7.9.2 (the Kubuntu 26.04 package), not 8.0 | 8.0 not packaged | when packaged, or a source build |
| P0-9 | Lab 10.0.60.100 is 4 cores / 15 GB / iGPU, not the plan's 32 cores / 128 GB; it cannot host the Windows reference VM | Hardware | Hardware decision pending |
| P1-1 | ~~Primitives are placed by typed X/Y/Z only~~ Closed: primitives are drawn in the canvas: the first click on a flat face (joined to its body) or on the ground is the plane and the first corner (a round one's centre), the base follows the pointer to the second click, then Box, Cylinder and Cone get a height arrow (either way from the base). Size boxes beside the cursor take typed sizes while the base is drawn (Length / Width, or Diameter; Tab, Enter); the plane can be an origin or construction plane, a flat face or the ground (the XY plane; with Y up, the ground places it by world axes) | | closed |
| P1-2 | ~~Z is up; there is no Y-up option~~ Closed: *Preferences → Default modeling orientation* Y up turns the standard views, the ViewCube, the grid (XZ) and the ground shadow. Constrained orbit still keeps Z up, and sketch planes and primitives keep their world axes | | closed |
| P1-3 | ~~Timeline has no feature groups~~ Closed: groups of neighbouring features (Create Group, Ungroup, Rename; collapsed groups drag as one). Whether a group is open is not saved; groups cannot nest | | closed |
| P1-4 | ~~Recompute replays every feature~~ Partly closed: an edit replays from the first changed feature on (what the features before it made is restored from memory; a design just opened replays fully once). Features after the changed one replay only when something they read changed: a feature whose bodies, named sketches and planes are as they were, and that names no feature rebuilt in this pass, keeps the bodies it made last time (a feature that makes a sketch, plane, axis, point or component always replays); each feature's last build time shows in its timeline tooltip, and body references are by name, not topological naming | P1 scope | P3 (topological naming) |
| P1-5 | ~~Body visibility is view state only~~ Closed: hidden bodies and canvases, and bodies' opacity, are kept with the design when it is saved and hidden again when it is opened (hiding itself is not an undo step) | | closed |
| P1-6 | The 3D view needs X11/XWayland (OCCT's Kubuntu build uses GLX); the app forces `QT_QPA_PLATFORM=xcb` on Wayland | Distro OCCT build | when OCCT is built with EGL |
| P1-7 | ~~Right click opens a plain context menu~~ Closed: a radial marking menu with the full menu below it | | closed |
| P2-1 | ~~A sketch on a body face does not follow the face~~ Closed: a sketch made on a flat face remembers it (by its signature) and moves with it when earlier features change the body; if the face is gone or no longer flat, the sketch stays where it was. Its curves keep their sketch coordinates (they do not slide with the face's edges), and projected geometry still does not follow | | closed |
| P2-2 | Extrude and Revolve remember each picked profile by a point inside it plus its area and middle: when an edit leaves the point outside every region, the region most like it (middle nearest, size within ¼–4×) is used; a region that moved far or changed a lot is still reported as gone, and an edit that puts the point inside a different region picks that one | No full profile identity | P3 |
| P2-3 | Sketch tools: ~~trim, offset, fillet, spline, polygon, slot, extend, chamfer, mirror~~ done; sketch patterns, text, Project / Intersect / Include 3D Geometry, Break and Sketch Scale are done too. Extend works on lines, arcs, elliptical arcs and splines; sketch Chamfer is equal-distance, on lines and arcs (on an arc the cut is the chamfer distance from the corner, straight across); Mirror ties copies with symmetry constraints | P2 scope | P13 |
| P9-1 | Spline: ~~fit points only, no tangent handles; Trim and Offset skip splines~~ control point splines, tangent handles, Trim / Break / Offset done. Still no curvature constraints, and constraints act on its points, not the curve | P9 scope | later |
| P9-2 | Sketch Fillet: ~~line-line corners only~~ lines and arcs (not splines or ellipses); the two lines' length dimensions are removed because the corner they measured is gone | P9 scope | later |
| P9-3 | Sketch Offset: the copy of a line chain gets parallel constraints and one offset dimension (not Fusion's offset constraint that keeps every curve at the distance); offset arcs share their originals' centres; the side is chosen by where the cursor is | P9 scope | later |
| P2-4 | ~~Dimension values are numbers only~~ Closed: sketch dimensions and size boxes take expressions; a dimension keeps its expression and follows parameter changes (size boxes use the value once) | | closed (P5) |
| P2-5 | ~~Extrude extents: distance only~~ Closed: To Object, All, taper, two sides and thin are done (To Object: see P4-1) | | closed |
| P2-6 | ~~Dimensions show as value labels only~~ Closed: dimensions have arrows and extension lines; constraints show as symbols on small badges (Unicode symbols, not drawn icons) | P2 scope | R2 |
| P2-7 | ~~Snapping to points only~~ Partly closed: drawing snaps to points, line midpoints, curves (with a point-on-curve constraint), body vertices and edges in the sketch plane, horizontal/vertical from the previous point, alignment with other points, and the grid (on by default). Lines leaving a curve snap tangent (T) or perpendicular (⟂) and get that constraint; pressing on the chain's last point and dragging draws a tangent arc; snapping onto a straight body edge projects it (purple, fixed), onto other body geometry gives a fixed point. Lines also snap parallel (∥) or perpendicular to other lines in the sketch; curved body edges project as fixed arcs/circles. Projected lines, circles and arcs remember their body edge and follow it when the body changes (projected splines, intersections and included 3D geometry stay fixed) | P2 scope | P11 |
| P2-8 | The constraint solver is our own Gauss-Newton solver (numeric Jacobian), not planegcs. Degrees of freedom come from a pivoted QR (was an SVD): a 200-line sketch solves in about 0.04 s, 400 lines in about 0.26 s; much larger sketches still slow down (dense matrices) | Avoids an extra dependency | when needed |
| P3-1 | ~~Fillet/chamfer edges found by a signature only~~ Mostly closed: faces have lasting names (the feature that made them, their kind and direction: "f3:p+z"), kept while later features only trim or split them; edges are named by their two faces. References carry the name and are found by it first; when one of an edge's faces has merged into a neighbour, the edge on the face still there with a neighbour of the same kind is taken; otherwise the old signature match is used. Either guess marks the feature with a warning (amber in the timeline). Faces copied by a transform (Move, patterns, mirror) are new names, not followed from their originals | | P3 follow-up |
| P3-2 | Fillet: constant, chord length or variable (start to end of each edge) radius; Rule Fillet (MODIFY menu) rounds every sharp edge of a body, or those round picked faces (Between Faces), inside, outside or both (no Between Features rule); no setback; ~~Chamfer: equal distance only~~ Chamfer has equal, two distances, and distance and angle | P3 scope | later |
| P3-3 | ~~Revolve axis: no picking an arbitrary edge~~ Revolve turns about the sketch X/Y axis, its first construction line, a world or construction axis, or a straight body edge (followed on replay). A round face (cylinder, cone, torus) clicked in an axis field gives its axis. Any line of the sketch can be the axis by its number (Sketch line: 1 the first drawn), typed, not clicked in the canvas | | partly closed |
| P3-4 | While a Fillet/Chamfer dialog previews, edges are picked on the previewed body | Preview replaces the body | when the preview uses an overlay |
| P4-1 | ~~No in-canvas drag arrow~~ Closed: Extrude, Press Pull, Fillet and Chamfer have a drag arrow and a value box. To Object reaches planes and faces (Extend Faces on: a face's surface carried on past its edges; off: only the face itself, which must cover the profile); taper works on one-sided extrudes; Participant Bodies is on Extrude, Revolve, Sweep and Loft | P4 scope | P8 |
| P8-1 | The drag arrow moves smoothly unless Incremental Move is on (Preferences: steps of a length and an angle, for arrows and the move triad); Fillet/Chamfer arrows start at the middle of the first picked edge and point into the corner along the bisector of its two faces (toward the body's centre when the edge has no clear corner) | P8 scope | later |
| P8-2 | Extruding body faces: the faces must be flat; faces facing different ways are extruded one way after the other (a face that grew with an earlier way's extrusion is extruded as it is then, so corners between them fill); the result joins / cuts the body they belong to, becomes a New Body, or joins / cuts other bodies (Participant Bodies) | P8 scope | later |
| P8-3 | ~~No preview of the sketch grid on the hovered plane~~ Closed: while a sketch plane is being picked, the origin plane, construction plane or flat face under the cursor shows a light grid | | closed |
| P8-5 | Sketch Palette: Feature Options exist for Rectangle (2-point, center) only; 3D Sketch is an option of the palette (see 3D Sketch below); the display options (Profile, Points, Dimensions, Constraints, Projected and Construction Geometries) and 3D Sketch are kept with each sketch, while Sketch Grid, Snap and Slice are the canvas's (the same for every sketch) | P8 scope | with Project / 3-point tools |
| P10-1 | ~~Construction axes/points chosen from lists only; missing construct commands~~ Mostly closed: axes and points are clicked in the canvas; Axis Perpendicular at Point, Tangent Plane, Plane Through Three Points and Point Along Path exist. Axis Perpendicular at Point takes a vertex on the face or, without one, the spot where the face was clicked; vertex picks and spots are stored by position | P10 scope | later |
| P11-1 | Reference parts not yet matching (docs/ORACLE.md): one fillet whose radius narrows to fit a tapering face follows a cubic B-spline radius law in the reference; Tessera keeps the radius constant (area 0.12% off). Lofts from a polygon to an offset (not coaxial) circle use the general loft | Variable-radius laws | P12 |
| P11-2 | Recipe features Tessera lacks: sheet metal, variable / chord / spline-radius fillets, boundary surface and thicken (~~thin extrude, holes on curved faces~~ done) | Not built yet | later |
| P12-1 | Assemblies: components group bodies of one design (a component can be inserted from a design file and stay linked to it (Open Design, Break Link), and its bodies saved out as a design of their own (without this design's history); no per-component timelines; Activate Component (double-click it in the Browser) makes the bodies new features create join it, the rest of the design faded, and the sketches and construction geometry made then are listed under it in the Browser; the features still sit in the one timeline, and a component has no origin of its own); joints move the component's bodies as a timeline step. Joint types: rigid, revolute, slider, cylindrical, pin-slot, planar, ball, with rotation / slide limits (Drive Joints moves any one of a joint's motions at a time: turn, slide, second slide, pitch or yaw), no contact. Joint Origins are timeline features worked out from their pick whenever needed (they follow the body); they are picked in the canvas by their triad and are in the ASSEMBLE menu, not on the ribbon; Between Two Faces puts it midway between two picks, on the first one's normal. Rigid Groups lock whole components (no Include Child Components; their members are not shown again under the group in the Browser). Joint origins snap to face centre / circle centre / edge midpoint / vertex only | P12 scope | later |
| P8-4 | ~~A narrow window shrinks ribbon icons, then scrolls~~ Closed: icons shrink (30, 24, 20 px), then panels fold from the right into one icon each that opens the panel's menu, as in the familiar ribbon (CREATE last); a window too narrow even for that scrolls the ribbon | | closed |
| P4-2 | ~~Split Body and Mirror use origin planes only~~ Closed: they take origin planes, construction planes or a picked flat face | | closed |
| P4-3 | ~~Section Analysis is an app setting~~ One Section Analysis, kept with the design (undoable, saved); it starts from a clicked face or plane with a drag arrow for the depth and a ring that turns the plane about its X axis (or the Angle field) | | closed |
| P4-4 | Export writes mm for mesh and STEP/IGES files; F3D, IPT, SKP, SAT, DWG, USD are not available (proprietary or unsupported by the kernel) | Formats | accepted |
| P4-5 | Some CONFIGURE and INSPECT/INSERT entries are shown disabled. The SURFACE and SHEET METAL tabs are built (see below); MESH, PLASTIC, MANAGE and UTILITIES are left out (not planned) | Not built yet | see ROADMAP.md |
| P5-1 | ~~Hole places holes at a sketch's points only~~ Closed: On Face places a hole where a face is clicked, along its normal; At Points uses a sketch's points (into the sketch plane unless flipped) | | closed |
| P5-2 | Patterns copy features (what they added or cut, as one shape: "Identical", not "Adjust"), faces or whole bodies, not components; directions are world or construction axes or body edges clicked in the canvas (a straight edge's line, a round edge's axis) | P5 scope | P6 |
| P5-3 | ~~Trimmed pieces are not tied to the crossing curves~~ Closed: Trim removes up to the nearest crossings, and each new end gets a point-on-curve constraint to the line, circle or arc it was cut at (coincident when it is that curve's end); ends cut at splines or ellipses are not tied | | closed |
| P5-4 | Size boxes exist for Line and Midpoint Line (length, angle), Rectangle, Center Rectangle (width, height), 3-Point Rectangle (length, then width), Circle and 2-Point Circle (diameter), Polygon (diameter, sides), Slot and Overall Slot (length, width), Ellipse (major radius, then minor radius) and Center Point Arc (radius, then sweep), 3-Point Arc (chord, then radius: the short arc on the cursor's side), Tangent Arc (radius), Midpoint Line (length, angle), Center Point Arc Slot (radius, sweep, width) and 2-Tangent Circle (diameter, in the cursor's corner); 3-Point and 3-Tangent Circles, splines and conics take clicks only | P5 scope | P6 |
| P5-5 | Construction planes: offset, angle about the plane's X/Y axis or through a straight edge or axis (from the edge's first flat face), midplane, through three vertices, through two edges, along a path, tangent to a cylinder or cone (at an angle; on a cone the plane lies along the slant line), tangent to a face at a vertex on it. Three-point planes take body vertices and construction points. Still no tangent plane to free-form faces at an angle | P5 scope | P6 |
| P5-6 | ~~A plane picked from a body face is copied when picked~~ Closed: construction planes picked from a flat face keep the face by reference and follow it when earlier features change the body (other commands' plane fields still copy the face's plane when picked) | | closed |
| P6-1 | Sweep: the path is all curves of one sketch (one connected chain) or body edges clicked in the canvas (end to end); Distance, Taper Angle and Twist Angle are there (taper scales the profile about the path by its equivalent radius: exact for circles; twisted or tapered sweeps are lofts through 9 - 97 copies of the profile, so their faces are smooth B-splines); Path + Guide Rail (a sketch's curves; Profile Scaling Scale, Stretch or None; Stretch needs an open path and is a smooth loft through 25 stretched copies of the profile; no guide surface); a profile partway along the path is swept both ways from there (plain sweeps only: with twist, taper or a distance it must sit at the start of the path) | P6 scope | later |
| P6-2 | Loft: one profile per sketch (its largest region); a point can be the first or last profile; Centerline guide (profiles carried along a path sketch, outer outlines only, no point ends); Rails: one or two rails between exactly two closed profiles (each step a blend of the two, scaled to touch one rail or stretched between two; smooth, so a sharp kink in a rail is rounded slightly) | P6 scope | later |
| P6-3 | ~~Press Pull moves flat faces only~~ Closed: curved faces are offset. Draft has one pull direction and neutral plane for all faces (no parting line or two-sided draft) | | closed |
| P7-1 | ~~Model parameters have no names~~ Closed: feature values get names (d1, d2 ...) when made, usable in any expression. A value that only appears later (Extent changed to Distance) gets the next free name then. Sketches made by script may give a dimension a name a feature already has; the first one wins in expressions | | closed (P8) |
| P7-2 | Expression rules: a bare number takes the unit of what it meets (the field's unit, the parameter's unit, or the length it is added to); trig functions read bare numbers as degrees; floor/ceil/round work in the display unit. Fusion's exact rules for mixed units are not yet checked against the reference | Not yet probed in the reference (R6) | R6 |
| P7-3 | ~~Whole-number fields take digits only in panels~~ Closed: they take expressions too (rounded to a whole number) | | closed |
| P7-4 | ~~Change Parameters has no favourites, filter or renaming~~ Closed: star column, Favorites group, filter box, rename by double-clicking the name. A sketch dimension's value is still changed in the sketch, not in the table | | closed (P8) |
| P11-1 | Reference parts not yet matching (docs/ORACLE.md): loft of a rectangle into a circle gives 7 faces instead of 6 (volume 0.14% high); shells of an L-bracket and a boss plate keep one extra face; overlapping feature patterns leave unmerged faces (62 vs 39) and slightly more volume; a fillet on a boss plate's base edges fails; a gear-tooth sketch solves to a slightly different shape; a fillet whose radius must shrink to fit differs in area by 0.1% | Kernel face merging and solver | P11 |
| P11-2 | Recipe features Tessera lacks: sheet metal, variable / chord / spline-radius fillets, boundary surface and thicken (~~plane at an angle about an edge, mirror of features, path pattern, thin extrude, drill-point tips, loft to a point~~ done) | Not built yet | later |

## Visual styles

- Wireframe with Hidden Edges / Visible Edges Only compute exact hidden lines in orthographic views only. In a perspective view they draw every edge, hidden ones dashed through the see-through faces only where the depth allows, so the result is approximate.
- Hidden lines are recomputed as the view turns; very large models may orbit slowly in these two styles.

## Splines and conics

- A conic's rho is set when drawn (0.5) and changed by double-clicking the curve, as a number or an expression (parameters, d1 ...) that it follows; it is not a dimension on the canvas.
- Control point splines are cubic (fewer frame points: lower degree) and cannot be closed.
- Tangent handles set a fit point's direction and fullness (handle length); they cannot yet be dimensioned or tied to other curves (no tangent or curvature constraint on a handle).
- Trimming or breaking a spline makes fit point splines through the original's points on each piece, with the original's directions at the cut; the shape between can shift slightly (a control point spline or conic piece is fitted through points sampled along it). Pieces are not tied to the curves that cut them (as with lines, P5-3).
- Offset of a spline or ellipse is a fit point spline through offset points (24 round a closed curve); it does not follow later changes to the original, and an ellipse offset inward past its tightest curve is refused.
- Extend of a spline carries it on along its circle of curvature at the end (straight where it is flat) and adds the meeting point as its new end, the old end staying as a fit (or frame) point; the true natural continuation of the curve may differ slightly. Conics and full ellipses cannot be extended.

## 3D Sketch

- With 3D Sketch on, Line, Spline, Control Point Spline and Point clicks snap to body corners off the plane (within 10 px on screen); a selected point gets a move triad (its X / Y / Z arrows and plane squares move it in space, along the world axes; the rings do nothing), and edges are not snapped along their length in space.
- A point's height is set by double-clicking it. Constraints are solved in space: heights are unknowns too (except on included body edges); coincident points meet in space, line lengths, point distances and Equal are measured in space, Parallel and Perpendicular are between directions in space, and Horizontal/Vertical holds a line along the sketch's X, Y or Z axis, whichever it mostly runs along. Angle, horizontal / vertical distance, tangency and the other constraints still act as seen along the sketch normal. The rubber-band preview is drawn in the plane.
- Curves with a point off the plane bound no profile and are left out of sketch DXF export; they can serve as paths.

## Project to Surface

- Curves are projected along the sketch normal (both ways) onto the picked faces (Enter), or each point to the nearest point of the faces (Shift+Enter: Closest Point); Tab switches to along the world X, Y or Z axis (any direction from scripts), and Alt+click on a body face takes the direction of that face's straight edge nearest the click (not a curved edge, or a plane's normal). The result is fixed reference geometry (like Include 3D Geometry) and does not follow later changes to the curves or the body.

## Curvature (G2)

- Curvature applies to open fit point splines (not control point splines or conics). A spline with a Curvature constraint is built as its own cubic through its points, matching the other curve's direction and curvature exactly at the joint; its shape away from the joint can differ a little from the same spline without the constraint.
- The joined curve is taken as it is: two splines joined to each other match each other's unconstrained shape at the joint.

## Include 3D Geometry

- Body edges come in as they are in space, fixed (purple) and never part of a profile; lines and circles / arcs parallel to the sketch plane stay exact, other edges become fit point splines through 33 points along them.
- Included edges do not follow later changes to the body (projected lines, circles and arcs do).
- Included points can be snapped to and constrained; the sketch uses their position seen along its normal (as the familiar tool does when a sketch point is tied to them).

## Sketch text

- A text box aligns its lines between the corners and wraps long lines at words to its width; it does not shrink text to fit, so too many lines run past its bottom (or top).
- Text on Path starts at the curve's start (a circle: its rightmost point, anticlockwise); a text longer than the curve has its letters drawn closer together to fit (they may touch). Bold, italic and character spacing are there (in text boxes too).

## Emboss

- Wrap to Face wraps onto cylinders only, and the sketch plane must be parallel to the cylinder's axis; on other curved faces (spheres, cones, free-form) the profiles are projected straight along the sketch normal, so they stretch where the face slopes away.
- Horizontal / Vertical Distance and Rotation Angle move and turn the profiles in their sketch's plane: the distances typed or dragged with two arrows in the canvas, the angle typed (no rotation handle).
- One face per emboss.

## Face patterns

- Pattern Type Faces copies what the picked faces enclose with the rest of the body, closed by flat caps where they meet it: bosses, pockets, holes and slots. Faces that meet the body along a curved outline (a boss on a cylinder) are refused.
- The copies keep their shape; they do not adapt to the body where they land (a boss copied past an edge hangs over it, a pocket copied onto a thinner part cuts as deep as the original).
- Faces are picked in the canvas (Tangent Chain adds the faces joined smoothly to them; no box select of a feature's faces).

## Boundary Fill

- Cells are ticked in the panel's list or clicked in the canvas (with Select cells on: a click takes the first cell of space along the line of sight, Shift+click the first cell of any kind); the cells are not drawn in the canvas before they are ticked (the preview shows the result).
- Tools are bodies (solids or surfaces) and at most one plane. Operations: New Body, Join, Cut and Intersect (Join, Cut and Intersect act on the first tool picked); no New Component.

## Move/Copy

- Moves bodies (several at once), not components, faces or sketch objects. The triad is aligned with the world axes (it cannot be re-oriented); Free Move turns about the objects' centre or a vertex picked as Pivot (the pivot is not dragged with the triad). Rotate turns about a world or construction axis or a body edge (from scripts, `edge:Body1|x,y,z`; the panel's clicks pick the objects); Point to Point snaps each click to the nearest body corner (within 0.5 mm), else uses the clicked spot. No Point to Position.

## Surface

- Surface bodies are faces and open shells; their volume is zero. Extrude / Revolve / Sweep / Loft / Patch / Ruled make a new body or Join (stitch) onto one target surface body (no Participant Bodies); Loft takes each sketch's curves as one chain (no rails); Sweep has no guide rails, twist or scale.
- Patch fills one closed loop (flat, or a smooth fill touching the edges), optionally through the curves of a guide sketch inside it (Fill). Continuity Tangent (body edges only) makes it meet the faces round the opening smoothly; the fill is a surface over the opening's plane, so it cannot turn square to that plane (a cylinder's rim closes flat).
- Trim removes the pieces under the clicks; it does not show the pieces before cutting. Extend Natural extends the whole face's parameter range on that side: a face that was trimmed (holes, curved outlines) comes back untrimmed; Extend Tangent keeps the trims, adding a straight strip from each edge (tangent to the face there), stitched on.
- Ruled: Tangent, Normal and Direction (along a plane's normal) types with an angle; each edge gets its own strip, so strips from neighbouring edges meet at their corners but are not mitred, and the strips are a new body (not joined to the surface they leave). Untrim All on an unbounded surface (a plane) goes out to the face's own parameter box, not to infinity. No Fill or Boundary Surface yet.

## Sheet Metal

- The rules (thickness, bend radius, K-factor) belong to the body, set by its Flange; there is no rules library and no Convert to Sheet Metal of an ordinary body.
- Contour Flange: a profile of straight lines only (no arcs in the profile), carried square to its sketch one way or symmetrically (no two distances).
- Edge Flange: straight edges along the top or bottom of the sheet's side, the full edge or stopping short of its ends (Width: Offsets), Height is the straight wall after the bend; corners where flanges meet are left open unless Corner is Close (the later flange carried on past the corner by bend radius plus thickness and the earlier one copied on by the bend radius, so bends and walls meet, overlapping in the bends) or Miter (closed, then a straight gap cut along the corner's diagonal, Corner Size wide or the thickness; on the flat the same cut through the overlapping strips, so the flat is close to, not exactly, the folded part); a corner is closed where this flange's edge ends on an earlier flange's edge end (made earlier, on the same corner of the sheet), and a closed corner assumes the earlier flange runs straight for a bend radius back from its end; a Corner Relief (round or square, its size across) can be cut where a flange's edge ends on an earlier flange's edge end, through the base and the bends (not the walls), and flanges that would run into each other are joined where they overlap.
- Holes and cuts made in a sheet body after its flanges are cut from the flat pattern too, each piece laid flat with the wall it lies in; a cut across a bend (Edge Flange, Contour Flange or Bend) is unrolled with it (in 12 slabs, so its edges in the bend are faceted), and material added by other features (not flanges) does not appear in it. Unfold lays the whole sheet flat (not chosen bends); Refold carries back cuts made while flat with the wall their middle lies in, and wraps the part of a cut lying across a bend round that bend (in 12 slabs, so a sliver can stay on the outside of the bend); material added while flat is not carried; flange and bend commands wait until it is refolded. Bend takes the first line of its sketch, which must lie on a flat face of the sheet and cross it, and bends about the line's middle (no bend position at the line's side); the flat pattern has each bend's centre line drawn on it (Bend Lines, on by default), not the bend extent lines; to save a DXF, sketch on the flat body's face, Project its edges and save the sketch as DXF.

## Appearance

- Swatches are colours (paints and the physical materials' looks) with a finish (satin, matte, glossy, metallic), and image textures on whole bodies (see Textures); no In This Design list. Swatches are clicked onto bodies and faces rather than dragged.

## Fillet

- Selection sets: up to three, for the Constant and Chord Length types (each set its own radius or chord); the canvas highlights the edges of the set that takes the clicks.

- Chord Length takes each edge's angle at its middle: exact where the two faces meet at a constant angle (flat faces), close where the angle changes along the edge.
- No Corner Type: where three fillets meet the corner is OCCT's own blend, like Rolling Ball; Setback is not available (OCCT has no setback corner).

## Split Face

- Splitting tools: a plane, a whole sketch (its curves, Along Vector: along the sketch's normal, or Closest Point: laid on the faces at their nearest points) or another body (a solid or a surface; Extend Splitting Tool carries its faces on past their edges: planes and cylinders as far as needed, other surfaces over twice their span). A sketch's curves can be limited to some of them by number (Curves: 1,3), typed, not clicked in the canvas. A curve that crosses a face only part way leaves that face whole.

## Draft

- Fixed Plane drafts, or each face keeping its own bottom or top edge along the pull (faces at different heights, one side); no Parting Line from picked edges or a sketch. Clicks pick the faces; press Select beside the plane box to click the plane instead.

## Replace Face

- The target's surface is extended in full: where it meets the body away from the source faces, the body is trimmed there too. Tangent Chain adds every face joined smoothly (within 1 deg) to the picked ones, off by default.

## Align

- Moves bodies (not components), as a timeline step; no Capture Position. A face's frame is its centre (a circle's centre for round edges), so faces line up centre to centre.

## Silhouette Split

- Cylinders, cones, spheres, and tori seen along their axis (their outline lies in a plane, so Split Solid Body works too); free-form faces (splines, revolved or extruded curves) are split along their computed outline (Split Faces only); tori from other sides are refused. No Split Shelled Body. Split Solid Body needs the picked faces' outlines in one plane.

## Physical Material

- A material has a name, density, a plain colour, Young's modulus, Poisson's ratio, yield and ultimate tensile strength and thermal conductivity (shown, kept and scripted; nothing computes with them yet, as there is no simulation); no categories or favourites, no drag and drop onto bodies. The library is one JSON file on this machine; nothing is shared online.

## Construct

- Plane Along Path: no drag handle along the path yet (type the distance). Construction axes fill axis fields (patterns, revolve ...) and construction points fill vertex fields of Construct commands; origin axes and the origin point are picked from the fields' lists, not in the canvas.

## Textures

- A texture is an image laid over every face of a body (right-click the body in the Browser, Texture…), repeated a number of times across each face along the face's own parameters, so its size differs from face to face and it is not placed in real units; no per-face textures, rotation, offset, bump or reflection maps. The image is kept in the design. Textures show in the canvas only (not in drawings or exports).

## Decals

- On a curved face a decal is laid along the face's own parameters, sized by the surface's stretch at the decal's middle, so it is exact on cylinders and cones lengthwise and stretched toward a sphere's poles; it is clipped where the face's parameter range ends (not by the face's trimmed boundary), and its turn angle and opacity apply only on flat faces.

## Inserted designs

- A design inserted from a .tsr file comes in as one Insert feature holding its bodies (not its timeline, sketches or joints), in a component named after the file. When the file changes on disk it is read again by itself (Preferences can turn that off; then Update from File), unless a command or sketch is open at that moment, which only shows a message.

## Drawings

- Any number of drawings per design (Drawing1, Drawing2 ..., listed in the Browser: double-click to open, right-click to delete), each with any number of sheets (tabs under the sheet; a new sheet starts with the current one's settings and no dimensions or notes; PDF has a page per sheet, DXF holds the sheet shown): each sheet's settings, section, detail, title block and hand-placed dimensions are kept in the design (when the drawing window closes and when the design is saved) and come back when it is opened again; its views are made again from the visible bodies then, so it shows the model as it is. View positions dragged by hand are not kept.
- Views: Front, Top, Right and Isometric seen from a chosen base side (Base view: front, back, left, right, top or bottom of the model), one Section A-A and one Detail B; Break long views leaves out the middle of the Front and Top views, the start and the end each keeping a share of the length, typed in the panel or set by dragging either zigzag line along the view (whole percent steps; at least 10 % is left out), and further breaks typed as ranges of the length ("80-95"), each with its own zigzag lines to drag (the Front and Top views share the same breaks; a detail or section of a broken view does not know of the break); up to two Auxiliary views per sheet (a third replaces the oldest), each square to a line through two points picked on the Front, Top or Right view (placed in its own column, without overall dimensions); the isometric view shows visible edges only unless Hidden lines in the isometric view is ticked. The section is a full or a half section straight through (no offset or aligned sections; a half section cuts away the right half as seen, from the model's middle); its cutting plane is placed by a distance from the model's middle or by clicking where the line goes on the parent view (Section Line; it stays square to the view, not drawn at an angle). Hatching is by body and by material: the first body at 45°, the next at 135°, then those again more closely spaced (so parts side by side stand apart), each in its material's pattern (steel and iron close pairs of lines, brass, bronze and copper solid and dashed lines in turn, plastics and rubber a crosshatch, others single lines). The detail is a circle or a square (Detail B boundary; no free-form or jagged boundary). The Top and Right views keep in line with the Front view when dragged (Top in its column, Right on its row) and move with it; the isometric, section, detail and auxiliary views move freely.
- Dimensions: linear (horizontal / vertical), aligned, diameter (whole circles), radius (arcs) and angle (corner, a point on each arm; points snap to ends, corners and centres, not anywhere along an edge); centre marks on circles seen square on. No ordinate or baseline dimensions; a hand-placed dimension takes a tolerance or text after its value (double-click it), including stacked limits written "+0.1/-0.05" (linear dimensions), centre lines on cylinders seen side on, leaders on notes (notes are text on the sheet, or feature control frames when written with "|", removed all at once with Clear Notes), or GD&T. The parts list has a row per component (quantity 1 each; identical components are not counted together) and its balloons go on the front view only. Hand-placed dimensions are kept when the options change and with the design.
- Hole table: one per sheet, for the Front, Top or Right view with the most holes (not a view with a break). Holes are the model's inside cylinder faces square to that view (a counterbore or countersink counts as its smallest hole, so the table does not list its bore; slots and tapped thread sizes are not recognised). Positions are from the view's lower-left corner (not a datum you pick); one letter per size, largest first, numbered left to right. The table stands above the title block (and the parts list); it cannot be moved, and the hole sizes give no depth.
- Symbols are notes: surface finish (`surface:`; material removal required only, one value, no lay or other process marks) and weld (`weld:`, optionally `V`, `bevel` or `square` before the size for a groove weld; arrow side only, with the size and a tail note; no other side, field or all-round marks); they are placed by their point, without a leader to an edge.
- DXF holds lines, circles, arcs and text (curves other than circles are written as short lines; ±, ° and ⌀ as DXF's %%p, %%d and %%c).

## Configurations

- One table per design. Columns are user parameters, feature suppression, feature values (a distance, count, choice or switch of one feature, typed per row), sketch dimensions (named ones: d1, d2 ...), body materials and body appearances. Activating a row changes the design itself (no configured Browser); Export All writes one file per row (the design is put back after).

## Selection Sets

- Faces, edges and vertices are kept by reference (found again after edits, like feature inputs); bodies and components by name. Sketch curves are kept by their number in the sketch, so deleting an earlier curve shifts the set onto the next one; a set holds the curves of one sketch only (not mixed with bodies).

## Create Form

- Plane, cylinder, sphere and box forms: a cubic B-spline surface over a grid of control points (rows x columns, a cylinder's rows closed round). A sphere or box form is one closed surface whose top and bottom rows are each pinched to a pole, so it is a solid at once (no thickness); a box form is the rounded shape its box's control points give, not sharp-edged. There is no torus or quad-ball form, no creases, no inserting or deleting edges, no symmetry, and no T-spline local refinement: the grid is the same density everywhere.
- Edit Form is the Create Form panel itself: its control grid is drawn in the canvas; click a point, drag the move triad (its arrows and plane squares; not its rings). The surface follows its control points without passing through them, as subdivision surfaces do. Changing the face counts starts the grid again from the sizes.
- A thickness makes a solid (one side) of a plane or cylinder form; without it the form is a surface body. Dragging a pole of a sphere or box form moves its whole pinched row.
