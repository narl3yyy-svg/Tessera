# Fusion study list

Tessera aims to work the way Fusion users expect. This file tracks (1) the tutorial videos to study and (2) the
behaviours found there that Tessera does not match yet. Each finding moves to `docs/ROADMAP.md` or
`docs/KNOWN_GAPS.md` once it is built or scheduled.

## Videos

| # | Video | Studied |
|---|---|---|
| 1 | https://www.youtube.com/watch?v=d3qGQ2utl2A || transcript |
| 2 | https://www.youtube.com/watch?v=DfAfxae8aRc || transcript |
| 3 | https://www.youtube.com/watch?v=ZReXmjT42DM || transcript |
| 4 | https://www.youtube.com/watch?v=9Y-3W-Pr64U || transcript |
| 5 | https://www.youtube.com/watch?v=zN44hW9zX1I || transcript |
| 6 | https://www.youtube.com/watch?v=AfeCRrYsAys || transcript |
| 7 | https://www.youtube.com/watch?v=Mv54UfwYYos || transcript |
| 8 | https://www.youtube.com/watch?v=o5rcAv7xVUo || transcript |
| 9 | https://www.youtube.com/watch?v=2YaMulL4dZY || transcript |
| 10 | https://www.youtube.com/watch?v=BUH3WiUjMXw || transcript |
| 11 | https://www.youtube.com/watch?v=pa6VWGFoZ2Q || transcript |
| 12 | https://www.youtube.com/watch?v=J3rPwne4lWY || transcript |
| 13 | https://www.youtube.com/watch?v=zLL6foqTdJg || transcript |
| 14 | https://www.youtube.com/watch?v=xmAGzRBDccs || transcript |
| 15 | https://www.youtube.com/watch?v=QnDJl9W5Uso || transcript |
| 16 | https://www.youtube.com/watch?v=vr_zPVEsyjs || transcript |
| 17 | https://www.youtube.com/watch?v=DJULiA1aTtM || transcript |
| 18 | https://www.youtube.com/watch?v=fYDJLdOV_zE || transcript |
| 19 | https://www.youtube.com/watch?v=smbb4rJPBGg | |
| 20 | https://www.youtube.com/watch?v=Q1Thdrt40MA | |
| 21 | https://www.youtube.com/watch?v=OsdL0VoaGl0 || transcript |
| 22 | https://www.youtube.com/watch?v=5PsR8bL-Wv4 | |
| 23 | https://www.youtube.com/watch?v=EzJMWLX0IbU | |
| 24 | https://www.youtube.com/watch?v=WtEWbNIaK9Q | |
| 25 | https://www.youtube.com/watch?v=NqjbJZ2ekRU | |
| 26 | https://www.youtube.com/watch?v=ShmSm9vjKpI | |
| 27 | https://www.youtube.com/watch?v=NweBvuVYuQo | |
| 28 | https://www.youtube.com/watch?v=ePEypa1kB-g | |
| 29 | Playlist: https://www.youtube.com/playlist?list=PLLm7Yjr9z_z07ohtjFGkA5w-j_NMj8B3J (every video) | all 40 transcripts fetched; lessons 3, 8, 9 read |
| 30 | Autodesk tutorial index: https://www.autodesk.com/solutions/design-manufacturing/fusion-tutorials | |

## Known differences still to build

Behaviour already known to differ, before the videos; findings from the videos are added below it.

### Selection and the canvas
- [x] The in-canvas value box (Fillet, Chamfer, Extrude ...) opens with its number selected (white box, blue selection) and is selected again after each pick or drag, so typing replaces it.
- [x] Hold Ctrl while a command picks edges / faces: the preview hides and the plain body shows with the picks (it never reached the handler before).
- [x] Ribbon icons: bold strokes, dark outlines on filled shapes, bright sketch points, readable on the dark ribbon (review sheet: tessera --icon-sheet FILE).
- [x] Window selection left-to-right (fully inside, solid blue box) vs right-to-left (crossing, dashed green box), in the canvas, in sketches and while a command picks edges / faces / profiles; Shift adds, Ctrl removes.
- [x] Selection priority (SELECT menu: No Selection Priority, Select Body / Face / Edge / Vertex Priority) and the click-and-hold Select Other list (everything under the cursor, front to back; hovering an entry highlights it).
- [x] Freeform and paint selection; Selection Filters as check items (Bodies, Body Faces, Body Edges, Body Vertices, Components; Select All puts the default back). Sketches and construction geometry are picked through their own commands, not filtered.
- [x] Marking menu (right-click radial menu) with Repeat, Undo, Sketch, Extrude, Hole, Press Pull, Fillet, Move/Copy; a sketch-mode ring; OK / Cancel inside a command.
- [x] Pre-selection: selected items carried into the next command: click a profile (no command running), then E; select edges (Select Edges filter), then F; selected bodies go into body inputs. A click picks the face or edge under the cursor by default (near an edge of the front face the edge wins, on hover too); Select Bodies picks whole bodies.
- [x] Hovering a body shows its name tooltip (its Browser name, renames included).
- [x] Double-click an edge selects the loop round the face the cursor is on (with no command running, or adding to Fillet / Chamfer picks).
- [x] Tangent chain: a Fillet / Chamfer pick takes the edge's whole tangent chain (shown and listed), clicking any edge of it again drops the chain. Not yet: the Tangent Chain checkbox to turn it off (OCCT's fillet always follows tangent edges).
- [x] Timeline: drag the rollback marker; drag features to reorder (blue drop bar; refused if it breaks a feature); right-click Edit Feature / Edit Profile Sketch / Suppress / Delete / Roll History Marker Here / Roll to End. Feature groups and playback buttons: done.

### Sketch
- [x] Tangent Arc (CREATE > Arc): click a free end of a line or arc, then the arc's end; it carries on, each arc tangent to the last.
- [x] Line tool: click-drag from an end makes a tangent arc; automatic midpoint / perpendicular / parallel / tangent inference; dashed inference lines to points however far away (no constraint added); a point dropped on the sketch's origin axes stays on them (tied to the origin).
- [x] Dimension tool: the dimension follows the cursor after the pick and a click places it (beside a sloped line or point pair: horizontal / vertical, else aligned); dimensions drawn with extension lines, arrows, leaders and angle arcs; the value can be dragged with Select; angle between two lines by clicking both.
- [x] Driven (reference) dimensions, offered when a dimension would over-constrain the sketch: shown in brackets, following the geometry, ignored by the solver.
- [x] Dimension text drawn along sloped dimension lines (read from the front whichever way the view is turned).
- [x] 3-Point Rectangle (square corners kept), 2-Point Circle, 3-Point Circle, 3-Point Arc; clicks on existing geometry stay on the new circle.
- [x] 2-Tangent Circle (placed in the corner by the cursor), 3-Tangent Circle (the one nearest the picks: a triangle's incircle), Overall Slot, Center Point Arc Slot.
- [x] Ellipse (centre, one axis end, the other half axis): a closed profile; points can be kept on it.
- [x] Ellipse dimensions: the Dimension tool gives the half axis the cursor is along (the drawn one, or the other as a radius).
- [x] Sketch text: the Text tool's panel (text, height, angle, font); the letters stand on a point (moves and constrains like any point), are profiles (each letter with its holes) and extrude into solid letters; double-click a text to change it.
- [x] Text in a box (two corners; several lines; left / center / right, top / middle / bottom), Text on Path (alignment along the curve, Flip); Conic Curve.
- [x] Trim and offset of ellipses (a trimmed piece is an elliptical arc; an offset is a spline held by one Offset dimension).
- [x] Rectangular and Circular sketch patterns, Move/Copy (M; turn about the picked curves' middle, Create Copy) and Sketch Scale: pick curves (or start with them selected), Enter, then the values; constraints that still hold come along.
- [x] CREATE panel as split buttons (Rectangle, Circle, Arc, Slot): the button runs the tool it shows, its arrow lists the others.
- [x] Intersect (Project ▾): where a clicked body crosses the sketch plane becomes fixed curves (lines, circles, others as splines). Break: a curve split at the crossings either side of the click, every piece kept (collinear lines / arcs of one circle).
- [x] Project: any curve now (tilted circles, splines ... as fixed splines through points along them).
- [x] Patterns kept parametric: a sketch pattern is kept with the sketch; double-click one of its curves (with Select) to change the quantity, distance, direction or angle, and the copies are made again. Include (live link to the body) is Include 3D Geometry with Projection Link.
- [x] Fully constrained curves turn black (dark theme: white), under-defined ones stay blue: while editing and in finished sketches in the canvas; the Browser shows a lock on fully constrained sketches.

### Solid
- [x] Extrude: two arrows for Two Sides; thin extrude (profiles and open curves); extent To Object for curved faces and bodies; Participant Bodies; Extrude from a sketch curve (open profile -> thin wall).
- [x] In-canvas arrows: Extrude, Press Pull, Offset Face, Fillet, Chamfer, Shell (thickness, into the body), Hole (depth, at the first position), Thread, Rectangular Pattern; each opens with its value ready to type over.
- [x] Revolve's rotation ring: a ball on a ring round the axis, dragged (the angle follows the cursor round, past 180 and up to 360 deg) or typed in its box.
- [x] Rotation ring for Circular Pattern's total angle (round the pattern axis, through what is patterned).
- [x] Sweep / Loft handles (Sweep: the distance arrow; Loft: a takeoff handle at each end).
- [x] Hole Tap Type: Simple, Clearance (ISO 273 close / normal / loose for M2-M24) and Tapped (drilled at the ISO 68-1 minor diameter, ISO coarse pitch; cosmetic, or Modeled with the thread groove cut in one go).
- [x] Fine pitches (ISO Metric Fine), inch sizes (UNC / UNF) and a pipe thread's pitch (NPT, by the face's diameter). The pipe thread is cut straight: its taper is not modelled.
- [x] Rib, Web, Emboss, Thicken, Boundary Fill, Rule Fillet (setback corners: see Fillet Corner Type below).
- [x] Combine with Keep Tools and New Component output (the result as a body in a component of its own; the target stays).
- [x] Appearance on bodies and single faces (Apply To), from a panel of swatches; Physical Material (affects mass in Properties).

### Navigation and display
- [x] Orbit around a picked point (right-click the model: Set Orbit Center, a green dot marks it; Reset Orbit Center); free orbit vs constrained. Continuous orbit: not built.
- [x] Display settings > Visual Style: the six styles (Shaded; Shaded with Hidden Edges; Shaded with Visible Edges Only, the default; Wireframe; Wireframe with Hidden Edges; Wireframe with Visible Edges Only). The wireframe hidden-line styles run hidden-line removal for each view direction.
- [x] Display settings: environment, ground shadow, layout grid (Display menu on the navigation bar).
- [x] Named views: Browser > Named Views with TOP, FRONT, RIGHT, HOME and the design's own; right-click the folder > New Named View saves the camera (kept in the design); double-click or Go To glides there; rename in place, Delete. Home view, Fit (F6).
- [x] ViewCube: faces, edges and corners turn the view (Z up again, as the familiar cube does); dragging the cube orbits.

### Data and files
- [x] Recent files and crash recovery; Save Version / Versions (kept in the file); File > Export Archive: one plain ZIP with the design, its bodies as STEP, the history script and a manifest.

## Findings from the videos

Gathered from the captions (the narrators describe each click); `[x]` is built and tested in Tessera.

### Sketch
- [x] Holding Ctrl while sketching turns off snapping and automatic constraints (Day 14).
- [x] Select geometry first (Shift adds), then press a constraint: it applies to the selection and the tool ends (Day 14).
- [x] Right-click a curve, point or constraint: Delete; Normal / Construction toggles the curve (Day 14).
- [x] X turns the selected curves into construction (or back); with nothing selected it switches the drawing mode (Days 1, 14).
- [x] The grid adapts to the zoom and snapping follows it (Snap is on by default).
- [x] Double-click ends a line chain but keeps the Line tool (Day 14).
- [x] P is Project: click a body edge to copy it into the sketch (seen along the sketch normal), or inside a face for all its edges (Days 6, 7, 10, 15, 20). Point has no key, as in the familiar tool.
- [x] Project: other curve types (splines, tilted circles).
- [x] Projection Link that follows body changes; points (P, click a body corner: a fixed point; it does not follow the body).
- [ ] A is Appearance (Tessera: Arc in the sketch).
- [x] Intersect (Project / Include menu) puts body edges that cross the sketch plane into it (Days 4, 7).
- [x] Dragging a circle centre (any point) onto a line midpoint (triangle glyph) adds the midpoint constraint on release (Day 14).
- [x] The constraint toolbar greys out constraints that cannot apply to the selection (Day 14).
- [x] Fully defined sketch shows a lock icon in the Browser (Days 6, 7, 8).
- [x] Fully defined curves change colour (black in the light theme, near-white in the dark one); under-defined stay blue.
- [x] Sketch ribbon as in the familiar sketch tab: the everyday tools in each panel's row, and every tool in the panel's title menu (CREATE ▾, MODIFY ▾, CONSTRAINTS ▾); the row fits a 1440 px window.
- [x] Project to Surface (Project / Include menu): pick faces, then sketch curves, Enter: the curves drape onto the faces along the sketch normal as fixed 3D curves.
- [x] 3D Sketch (Sketch Palette): clicks snap to body corners anywhere in space; a point's height is typed (double-click it); 3D curves bound no profile. Still to come: the move triad, constraints in space.
- [x] Curvature (G2) constraint: a fit point spline joined to a line, arc, elliptical arc or spline runs on in the same direction, equally bent.
- [x] Circumscribed / inscribed / edge polygon, the side count typed after Tab (Day 6); one Polygon constraint keeps it regular.
- [x] Text box drawn corner to corner (Day 7); Centerline linetype (Day 8: dash-dot, reference only, the axis Revolve picks). (3-point arc: done.)
- [x] Spline: Enter or a double-click commits, Esc throws an unfinished spline away (Days 2, 4). Control Point Spline (cubic on a dashed frame) and Conic Curve (start, end, vertex; rho, double-click to change) in CREATE.
- [x] Spline: drag fit points and their tangent handles; rho changed by double-clicking the conic (a number or an expression, so it follows parameters), not shown as a dimension in the canvas (Days 2, 4).
- [x] Dimension: where the cursor is dragged decides horizontal / vertical / aligned (Day 5).
- [x] Dimensions named d1, d2 ... (model parameters, listed under their sketch in Change Parameters, named on hover) and used in other dimensions and feature values, e.g. d1 / 2 (Day 8).
- [x] Feature values (extrude distance, fillet radius ...) as named model parameters too; renaming any parameter (users follow); favourites (star) and a filter in Change Parameters.

### Solid
- [x] Rectangular / Circular Pattern of Features picked in the timeline, Extent / Spacing, a drag arrow per direction (Days 1, 5, 8).
- [x] Right-click a flat face > Create Sketch sketches on that face (Days 1, 5, 7).
- [x] Two Sides extrude: an arrow per side.
- [x] Pattern directions picked as model edges (a straight edge's line, a round edge's or face's axis), and an arrow drag before typing values (Day 1).
- [x] Right-click an origin or construction plane in the Browser > Create Sketch (Days 2, 3, 6).
- [x] Thread: Full Length off gives a length arrow and an offset arrow on the cylinder (Days 4, 9).
- [x] Thread: Modeled checkbox (cosmetic threads), more thread types (ISO coarse and fine, UNC, UNF, NPT pitch).
- [x] Hole: click a face (flat or curved) to place it; the hole follows the face normal (Day 6).
- [x] Hole positions show as "N selected" with Clear.
- [x] Hole: drag the placed centre; it snaps to circle centres (Ctrl: free); Edge references with a distance to one or two straight edges.
- [x] Chamfer types: Equal Distance, Two Distances, Distance and Angle, with Flip (Day 8).
- [x] Fillet: several radius sets in one fillet (Selection Sets 1-3 in the panel, Select picks the set clicks go to) (Days 8, 9).
- [x] Sweep path: Chain Selection checkbox, on by default (Day 3); Loft rails (Day 4); a drag arrow for the Sweep distance and a takeoff handle on each end profile of a Loft.
- [x] Emboss / Deboss (Days 7, 8): profiles or text on a face, wrapped round a cylinder.
- [x] Pattern Type Faces in the patterns and Mirror: click a boss's or pocket's faces to copy it.
- [x] Boundary Fill: tools, then a list of cells with tick boxes; Remove Tools; New Body / Join / Cut.
- [x] Extrude Participant Bodies (all ticked by default) and To Object up to a curved face, extended.
- [x] The canvas value box applies as you type; command panels grow with messages and scroll when taller than the canvas.
- [x] Move/Copy's triad: X / Y / Z arrows, rotation rings, plane squares; X / Y / Z distance and angle fields.
- [x] Fillet Radius Type Chord Length (the field and the canvas arrow become the chord).
- [x] Split Face, Splitting Tool: a sketch's curves (Along Vector, the sketch's normal).
- [x] Draft Direction: One Side, Two Sides (Angle 2), Symmetric; each side tapers in towards its own pull.
- [x] Replace Face: Source Faces, then Target Faces (Select); the body grows or is trimmed to the target, extended.
- [x] Selection fields: a Select button beside a plane field that shares the panel with face picks.
- [x] Align: From and To (face, edge or point), Flip, Angle; faces end touching, facing each other.
- [x] Silhouette Split: faces, View Direction, Split Faces / Split Solid Body (cylinders and spheres).
- [x] Physical Material browser: Library, My Materials, In This Design; New / Edit / Delete in a Material Editor (name, density, appearance).
- [x] Plane Along Path: a path (edges or sketch curve), Distance Type Proportional / Physical.
- [x] Construction axes and points are picked in the canvas (axis fields, vertex fields); a point on an axis wins under the cursor.
- [ ] Fillet Corner Type Setback (OCCT has no setback corner blend; Rolling Ball only).
- [x] Cylinder primitive: pick a plane, click the centre, drag the size (Day 9).
- [x] Click and hold on overlapping geometry opens a "select other" list (Day 6).
- [x] Drag the timeline marker back to insert a feature earlier, then forward again (Day 7).
- [x] Select a feature in the timeline and press Delete (Day 20); right-click > Edit Profile Sketch.
- [x] Rigid Group: click a component in each; they move as one and cannot be jointed to each other; listed under Joints in the Browser.
- [x] Ground / Unground components (Browser right-click; marked "grounded"); drag components in the canvas; As-Built Joint (Shift+J); joint limits with drag flags; right-click a joint > Animate / Lock (Day 23).
- [x] V hides / shows the selected bodies, or the Browser item (Day 6).
- [x] Shift-click a range of bodies in the Browser, Ctrl-click to add one (Day 7): they are selected in the canvas too.
- [x] Appearance (A): a swatch onto a body or onto selected faces (Days 2, 7, 9); click to paint rather than drag.
- [x] Insert > Canvas (reference image; width typed in Edit Canvas). Not yet: Calibrate by clicking two points (Day 2).
- [x] Capture Design History on an imported STEP file: an inserted file is a timeline feature, so every feature after it is kept and replays (Create Components from Bodies: done) (Day 10).

### Interface
- [x] Space repeats the last command; in a sketch, the last sketch tool after Esc (Day 11).
- [x] Typing in a value box suggests matching parameter names; Enter takes one, Enter again applies (Day 17).
- [x] Hover a dimension to see its name (d1, d2 ...) as a tooltip and in the status bar; click a constraint glyph to see its name in the status bar (Day 13).
- [x] Fillet selection sets: another set of edges with its own radius (Days 8, 9, 11, 12).
- [x] Components: the activate radio button in the Browser (beside each component and the design's name); Copy / Paste New (an independent copy in a component of its own, placed with Move/Copy's triad); Ground to Parent / Unground from Parent (Days 11, 12, 13, 15).
- [x] Hold Ctrl over a face to snap to points on it when placing joints (Day 17): the corner, edge middle or round edge centre nearest the click, with the face's normal.
- [x] Marking menu changes with what is under the cursor (Lesson 3).
- [x] Pin to Toolbar: right-click a tool in a panel's menu (Pin to Toolbar / Unpin from Toolbar; right-click a ribbon button to unpin it); kept between sessions (Lesson 3).
- [x] Rename a sketch or body in the Browser: click once to select, again (or F2) to edit (Days 3, 6); timeline right-click > Rename.
