<h1 align="center">Tessera</h1>

<p align="center"><b>Parametric 3D CAD for Linux, built to feel like Fusion.</b><br>
Native on KDE / Kubuntu · fully offline · no accounts · no cloud · free software (GPL-3.0)</p>

<p align="center"><img src="docs/images/model.png" alt="Tessera with a lofted, swept and press-pulled model" width="860"></p>

Tessera is a desktop CAD application for designing parts: sketch, constrain, extrude, fillet, and change any
dimension later while the whole model updates. The layout, tools, shortcuts and workflow follow Fusion closely, so
people who know Fusion can work in Tessera straight away. Everything runs locally: there is no login, no cloud
storage, no telemetry, and nothing needs the internet once it is installed. Electronics / PCB design is out of
scope.

> **Status: alpha (0.1).** The core modelling workflow works and is tested; many tools are still to come (see
> [Planned](#planned)). Save often and keep backups of important designs.

## Contents

- [Features](#features) · [Install](#install) · [Using Tessera](#using-tessera) · [Planned](#planned)
- [Project layout](#project-layout) · [Development](#development) · [License](#license)

## Features

| Area | What you get |
|---|---|
| **Interface** | Ribbon in the familiar order (CREATE · MODIFY · ASSEMBLE · CONFIGURE · CONSTRUCT · INSPECT · INSERT · SELECT), browser (right-click a body: Isolate / Unisolate, Properties: mass, volume, area, centre of mass, bounding box; Find in Timeline; Opacity…), timeline, ViewCube, navigation bar, command panels inside the canvas, right-click marking menu, window (left to right) and crossing (right to left) selection boxes, a click picks the face or edge under the cursor (the edge wins near it), pre-selection (click a profile, face or edge, then start the command), rename in the Browser (click twice or F2) and timeline, **Space** repeats the last command, value boxes suggest parameter names, dark and light themes; Pin to Toolbar (right-click a tool in a panel's menu to put its button on the ribbon or take it off; kept between sessions); Set Orbit Center (right-click the model: the view then orbits around that point, marked by a green dot, until Reset Orbit Center); Selection Filters as check items (*Select → Selection Filters*: bodies, faces, edges, vertices, whole components); Shift-click a range of bodies in the Browser; a radio button beside each component activates it; component Copy / Paste New |
| **Sketch** | Line, Midpoint Line, 2-Point / 3-Point / Center Rectangle, Center / 2-Point / 3-Point / 2-Tangent / 3-Tangent Circle, Center Point / 3-Point / Tangent Arc, Ellipse, Polygon (circumscribed, inscribed, edge; held regular by one Polygon constraint), Slot, Fit Point / Control Point Spline (tangent handles: select it, drag a handle's end, double-click to free it; a handle can be held horizontal, vertical, or parallel / perpendicular to a line), Conic Curve (type its rho while drawing), Text (on a point, in a box, on a path; font, bold, italic, character spacing), Point, construction lines, Mirror, Fillet (lines, arcs, splines, conics and elliptical arcs; the arc held tangent; two curves that cross or stop short are trimmed or extended to it), Chamfer (equal distance, two distances, or distance and angle; Flip), Trim and Break (also ellipses, splines and conics), Extend (lines, arcs, elliptical arcs, splines), Offset (O; a chain's, ellipse's or spline's copy is held by one offset dimension: retype it and the copy moves, change the original and the copy follows; Chain Selection in the Sketch Palette off: only the curve clicked), Project (P; projected lines, circles, arcs, ellipses (a circle seen at a tilt is an exact ellipse) and other edges follow their body edge when the body changes), Intersect, Include 3D Geometry (follows the body too), Project to Surface (curves draped onto body faces along the sketch normal, or to the closest point with Shift+Enter; Tab: along X, Y or Z; Alt+click a face by a straight edge: along that edge), Sketch Dimension; Sketch Palette (feature options: the variants of the tool in hand, linetype, Look At, grid, snap, slice, show/hide profiles, points, dimensions, constraints, construction); on-canvas size boxes (type a value, **Tab**, **Enter**); live sizes; snap to points and an adaptive grid (hold **Ctrl** to draw without snapping or automatic constraints); select curves then a constraint; right-click Delete; **X** makes the selection construction; dimension text reads along a sloped dimension line, and hovering a dimension shows its name (d1, d2 …); constraint buttons grey out when they cannot apply to what is selected; a point dragged onto a line's midpoint is held there by a Midpoint constraint; Centerline line type (dash-dot, reference only, the axis Revolve picks) |
| **Constraints** | Coincident, Horizontal/Vertical, Parallel, Perpendicular, Equal, Tangent, Curvature (G2: a spline runs on from a line, arc or spline equally bent), Concentric, Midpoint, Collinear, Symmetry, Fix, Polygon; blue = free, white/black = fully constrained |
| **Create** | Extrude of sketch profiles or body faces with drag arrows in the canvas (one side / two sides with an arrow per side / symmetric, distance, through all or to an object (a plane, a face, or with Extend Faces a face's surface carried on past its edges), start offset, taper, Thin Extrude, Participant Bodies for Join / Cut / Intersect), Revolve (about a sketch axis or any line of the sketch, clicked in the canvas, a world or construction axis, or a straight body edge), Sweep (distance along the path, taper and twist angles; or Path + Guide Rail: the profile faces a second curve and, with Profile Scaling, grows or shrinks to keep touching it (Scale) or stretches toward it only (Stretch)), Loft (smooth or ruled, to a point, along a centre line, or with one or two rails guiding its sides) (all with Participant Bodies), Pipe (round/square/triangular, hollow), Coil (revolutions/height/pitch, taper, section), Thread (ISO metric or ANSI Unified UNC / UNF, cosmetic or modeled, shaft or hole), Hole (click any face, flat or curved, or sketch points; drag a placed hole across its face to move it; simple / counterbore / countersink, 118° drill point; clearance and tapped holes in ISO metric or ANSI Unified inch sizes), Rectangular, Circular and Path Pattern of features (picked in the timeline), bodies, faces (the boss, pocket or hole they make) or whole components (each copy a component of its own), with Extent / Spacing, drag arrows and Suppress (copies left out by number), Mirror, Rib and Web (thin supports from a sketch's open curves out to the body: to next or a depth), Thicken (faces into a wall: one side or symmetric, new body or joined), Emboss (sketch profiles or text raised from a face or sunk into it; wrapped round cylinders or projected), Boundary Fill (the space bodies and a plane enclose, as cells you tick: a new body or component, or joined / cut), Create Form (a plane or cylinder of smooth surface, or a closed sphere or box form, shaped by dragging its control points with the move triad; sheets and tubes optionally thickened into a solid), Box / Cylinder / Sphere / Torus / Cone (drawn in the canvas: click an origin or construction plane, a flat face (joined to it) or the ground for the first corner or centre, click again for the size (or type it in the boxes beside the cursor), then drag the height arrow either way; or type the sizes and position); Sweep distance arrow and Loft Start / End takeoff handles in the canvas; Hole centres snap to circle centres and can be dimensioned to one or two edges; Thread types ISO coarse / fine, UNC, UNF and NPT pitch, cosmetic or modeled |
| **Modify** | Press Pull (flat or curved faces), Fillet (constant radius, chord length or variable radius; up to three selection sets, each with its own radius), Rule Fillet (every sharp edge of a body, or round picked faces: inside corners, outside corners or both), Chamfer (equal, two distances, distance and angle), Shell (inside, outside or both), Draft (Fixed Plane or Parting Line: picked edges, or a sketch carried onto the faces; one side, two sides with an angle each, or symmetric; a ring on the face to drag the angle), Offset Face, Delete (faces: holes, fillets, bosses close over), Silhouette Split (cylinders, cones, spheres, tori and free-form faces, or the body, along their outline seen from a direction), Align (a face, edge or point of a body onto another's; Flip, Angle), Replace Face (faces moved onto a plane or another face's surface, extended; Tangent Chain takes the smoothly joined faces too), Split Face (by a plane, a sketch's curves along its normal or at their closest points, or another body, extended if need be), Combine (join / cut / intersect), Split Body, Move/Copy (one or more bodies; Free Move with a triad in the canvas: X / Y / Z arrows, rings and plane squares, turning about the objects' centre or a vertex set as Pivot; Translate; Rotate about an axis; Point to Point, Point to Position), Scale (uniform, or non-uniform by X / Y / Z), Remove, Appearance (A: a panel of swatches with a finish: satin, matte, glossy or metallic; Apply To bodies or single faces; click to paint; an image texture from the Browser: right-click a body, Texture…), Physical Material (17 built-in materials and your own, made in the Material Editor and kept in a library on this machine; mass from density), Change Parameters, Compute All (Ctrl+B) |
| **Surface** | The SURFACE tab: Extrude, Revolve, Sweep (along a path, or Path + Guide Rail with Scale, Stretch or None) and Loft (optionally along one or two rails) of sketch curves (open or closed) into surface bodies (new, or joined onto a surface body), Patch (a sketch's profiles, or a loop of body edges filled flat or smooth, optionally tangent to the faces round it), Offset (faces copied at a distance), Stitch (surfaces sewn along shared edges; a watertight set becomes a solid), Unstitch, Trim (cut by a body or a plane, click the pieces to remove), Extend (open edges carried on along the surface), Ruled (strips leaving edges, tangent or normal to the face, or along a direction), Untrim (holes filled, or the face out to its whole surface), Reverse Normal; Thicken turns surfaces into solids |
| **Sheet Metal** | The SHEET METAL tab: Flange (a sheet from sketch profiles, with its rules: thickness, bend radius, K-factor), Contour Flange (a sheet bent along an open profile of lines: L, U, Z ..., material on either side), Bend (a sheet bent along a line sketched on it, either side, either way), Edge Flange (walls bent from straight edges at any angle, flipped either way, full width or offset from the edge's ends, also from a flange's own edges, with a round or square corner relief where two flanges meet, or the corner closed or mitered), Flat Pattern (the sheet laid flat, bends unrolled on the neutral layer, holes and cuts in the walls included, with bend centre lines, beside the part or in place), Unfold / Refold (the sheet laid flat in the timeline to cut it flat, then folded back with the cuts in their walls and wrapped round the bends; cuts across a bend on the folded part show in the flat pattern too) |
| **Drawings** | *File → New Drawing from Design* (each a new drawing kept with the design and listed in the Browser; double-click to open it again): the visible bodies on an A4 – A1, Letter or Tabloid sheet with a border and title block (title, part number, scale, drawn by, date, units, projection); Front, Top, Right and Isometric views as exact hidden-line projections (hidden lines dashed, tangent edges thin), laid out in third or first angle at an automatic or chosen standard scale, from any side of the model (Base view), long parts with a break (a stretch left out where you set it: drag its zigzag lines, or type the share kept at the start and at the end; more breaks typed as ranges of the length, "80-95"; dimensions still true), an auxiliary view square to a slanted edge; drag views to move them; Section A-A (a full or half cut through the Front or Top view, hatched, with the cutting line and arrows on its parent; *Section Line*: click where the cut goes) and Detail B (*Detail View*: click the middle on a view, then how far it reaches; drawn 2× – 10× larger, inside a circle or a square); overall dimensions, and the Dimension tool (D) for linear, aligned (Shift), diameter and radius (click an arc) dimensions, *Angle* (corner, then a point on each arm); *Note* (text on the sheet; with `|` separators a GD&T feature control frame, e.g. `⌖|⌀0.1|A|B`); double-click a placed dimension for a tolerance or text after it (±0.1, H7, or a stacked limit +0.1/-0.05); `datum:A` notes are datum feature symbols, `surface:Ra 1.6` surface finish symbols and `weld:5|TIG` weld symbols (fillet, or `weld:V 6`, bevel, square grooves; size, tail note); for assemblies a parts list (item, part, quantity, material) above the title block and numbered balloons on the front view; centre marks on circles; diameter notes ("2× ⌀6.00", one per size of round edge in a view, with leaders kept clear of each other); a hole table (each hole of the view with the most holes tagged A1, A2, B1 ..., a letter per size, and listed with its X and Y from the view's lower-left corner and its diameter); kept with the design (settings, section, detail, title block, dimensions) and opened again from it; export PDF (vector, a page per sheet) and DXF (layers, dashed hidden lines, real circles and arcs); several sheets (tabs under the sheet, + adds one) |
| **Assemble** | New Component (group bodies), Create Components from Bodies, Ground to Parent / Unground from Parent (right-click a component in the Browser: a grounded part stays put and joints move the other one), Joint (rigid, revolute, slider, cylindrical, pin-slot, planar, ball; click a face, edge or point on each part, or hold **Ctrl** over a face to snap to its nearest corner, edge middle or round edge centre; angle, offset, flip; rotation and slide limits), As-Built Joint (Shift+J: joins parts where they are, about a picked origin), Joint Origin (*ASSEMBLE* menu: a saved place on a body, or midway between two faces, moved along its X / Y / Z, turned or flipped, shown as a small triad that Joint clicks pick), Rigid Group (components locked together move as one), Drive Joints (slider and Play, within the limits; any of a joint's motions: turn, slide, pitch, yaw), Motion Link (one joint drives another: e.g. 360 deg of a turn slides a part 10 mm, or reversed), Motion Study (a table of steps: time and each joint's value; scrub or Play; kept with the design), Contact Sets (ticked components stop each other in Drive Joints and Motion Study instead of passing through) |
| **Configure** | *Configurations*: design variants in a table; columns are user parameters (an expression per row), a feature's value or suppression, a sketch dimension, a body's material, or a body's appearance; *Activate* (or double-click a row) sets the design to that row in one undo step; saved in the design |
| **Construct** | Offset Plane, Plane at Angle (about an axis of a plane, or through a straight edge clicked in the canvas, starting on the face beside it), Midplane, Plane Along Path (square to edges or a sketch curve, at a proportion or a distance along it), Plane Through Three Points, Plane Through Two Edges, Tangent Plane (on a cylinder or cone, at an angle from a reference plane), Plane Tangent to Face at Point; axes (through cylinder, edge, two points, two planes, perpendicular at a point); points (vertex, two edges, three planes, centre, edge and plane, along a path). Axes drive Revolve and Circular Pattern; construction axes and points are clicked in the canvas to fill a command's axis and vertex fields, and a body edge clicked fills an axis field too (its line, or a round edge's axis; or a round face: its axis) |
| **Select** | Click; window (left to right) and crossing (right to left) boxes; Freeform (lasso) and Paint (drag across faces / edges) selection and Select Through (off: boxes take only what can be seen) from the SELECT menu; Create Selection Set (kept in the Browser; click it to select those bodies, components (picked in the Browser: their bodies as they are then), faces or edges again; in a sketch, right-click selected curves > Create Selection Set: clicked later, the sketch opens with them selected); selection priority for bodies, faces, edges or vertices |
| **Inspect** | Measure, Interference, Section Analysis (kept with the design), Center of Mass, Display Component Colors (Shift+N), Zebra, Draft Analysis, Curvature Map, Curvature Comb, Accessibility (faces turned away, or hidden behind other geometry, from the tool direction), Minimum Radius, Isocurve |
| **Files** | `.tsr` designs (compressed ZIP); version history kept in the file (*File → Save Version* with a note, Ctrl+Alt+S; *File → Versions* lists them and restores any one); *File → Open Recent*; autosave for recovery (every 3 minutes by default, *File → Preferences*): a design left unsaved by a crash is offered at the next start; sketches saved as DXF (right-click a sketch in the Browser) and DXF or SVG drawings inserted as sketches (*Insert → Insert DXF / Insert SVG*); export STEP, IGES, STL, 3MF, OBJ, BREP; *Export History as Script* (the timeline as a Python script that rebuilds the design, still parametric); insert STEP, IGES, STL, BREP, and other Tessera designs (as a component named after the file; right-click it, or the Insert in the timeline, *Update from File* to bring in later changes, *Open Design* to change it in a window of its own, *Break Link* to keep it as it is; marked ↗ in the Browser; any component's bodies can be written out as a design of their own (right-click > *Save Copy As Design*); by default a change to the file is brought in by itself, *Preferences*); Canvas (*Insert → Canvas*: a reference image on a plane to trace over, with offset, width, rotation, opacity and mirror, and Calibrate (click two points on it, type their real distance), kept in the design and listed in the Browser); Decal (*Insert → Decal*: an image on a selected face, following the face when the body changes; on a curved face it wraps round it, centred where it was clicked); 3D Print; Capture Image; *Export Archive* (one plain ZIP with the design, every body as STEP, the history script and a manifest, readable without Tessera) |
| **Parametric** | Sketch dimensions and feature values (an extrude's distance, a fillet's radius ...) are named model parameters (d1, d2 ...) usable in any expression; every step is in the timeline: double-click to change it (while its panel is open the design stands as it was at that step, the later ones rolled back; OK brings them back) and only it and the steps after it rebuild; faces and edges keep lasting names (the feature that made them), so a fillet or a sketch on a face stays on its edge or face when earlier features change, and a guess is shown as a warning in the timeline (the ones before are kept, so editing late features stays quick in long designs); drag features to reorder, one or several selected or a whole group (a ghost follows the pointer; where the feature may not go, before what it uses or after what uses it, is shaded red, and any other drop that would break a feature is refused); hover a feature to see what it made in the canvas; select with Ctrl / Shift, the arrow keys or a box dragged over empty timeline; drag the history marker and the design rolls back and forward live as it moves (one undo step, Escape puts it back), or use the playback buttons (start, step back, play, step forward, end) to roll the design back and add features earlier, or right-click > Roll History Marker Here / Roll to End; feature groups (select neighbouring features with Ctrl / Shift, right-click > Create Group; a folder that opens with a double-click, drags as one, renames and ungroups); suppress, delete, unlimited undo |
| **Parameters** | User parameters and every feature's values in one table (*Modify → Change Parameters*); every value and sketch dimension takes an expression such as `width / 2 + 3 mm`, `sqrt(a^2 + b^2)` or `atan(h / w)`, and the model follows when a parameter changes; double-click a name to rename any parameter (its users follow), star favourites to list them first, and filter the table |
| **Settings** | Document units (mm default, inches, cm, m), grid spacing and snap, Fusion / SolidWorks / Tinkercad mouse schemes, zoom direction, free or constrained orbit, orthographic or perspective camera |
| **Scripting** | Python with a Fusion-style `adsk` API subset (parameters, sketches with lines, rectangles, circles, arcs, splines, profiles, extrude, revolve, fillet, chamfer, offset planes, bodies with their edges and faces; scripts written as `run(context)` with `ui.messageBox` run as they are; see `examples/fusion_style_plate.py`) and `tsr` helpers; headless `tessera-cli` |

<p align="center">
<img src="docs/images/sketch-size-boxes.png" alt="Typing a rectangle's size before it is created" width="420">
<img src="docs/images/extrude-panel.png" alt="The Extrude panel" width="420">
</p>

## Install

Kubuntu / Ubuntu 26.04. From the top of the source folder, as your normal user (not `sudo`):

```bash
./install.sh            # build and install to /usr/local (asks for sudo only to copy the files)
./install.sh --user     # or install to ~/.local without sudo
./install.sh --deps     # also install missing build packages first
```

Tessera then appears in the application menu under **Graphics**, and `.tsr` files open with it.
To remove it: `./uninstall.sh` (or `./uninstall.sh --user`; `--dry-run` lists the files first).

To check that the 3D view works with this machine's graphics, run `tessera --gl-check`: it opens the window,
checks the view drew, prints the graphics card and OpenGL version it runs on, and exits (0 when it works).

For a machine without internet access, run `--deps` through a proxy (`APT_PROXY=socks5h://127.0.0.1:1080`) or
install the packages listed in [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md) beforehand. After installation Tessera
never needs the network.

## Using Tessera

| Action | How |
|---|---|
| Orbit / pan / zoom | **Shift + middle drag** / **middle drag** / **wheel** (other schemes in *File → Preferences*, which also has Incremental Move: drag arrows and the move triad in round steps, and Y up as the default modeling orientation) |
| Draw off the sketch plane | Sketch Palette > *3D Sketch*: clicks snap to body corners anywhere in space; double-click a point (Select) to type its height, or click it and drag the move triad that comes up on it |
| Sketch tools not on the ribbon | Click a panel title (*CREATE ▾*, *MODIFY ▾*, *CONSTRAINTS ▾*): its menu lists every tool in it, e.g. Ellipse, Conic Curve, the sketch patterns (double-click a patterned curve later to change its quantity or spacing), Chamfer, Extend, Break, Move/Copy |
| See a size | Select something: the status bar's corner shows an edge's length (a round one's radius), a face's area, a point's position, the distance between two picks or the bodies' volume (click a body in the Browser to select it) |
| Right-click | The marking menu: a ring of commands and a list, suited to the face, edge or body under the cursor (which it selects), with *Edit Feature* for the feature that made that face or edge |
| Any command | **S**: the toolbox at the cursor (type part of a name, Enter; right-click a command to pin it there); **Ctrl+F**: the search field in the top bar |
| Standard views | Click the ViewCube (faces, edges, corners; drag it to orbit), or *Views* on the navigation bar; **F6** fits, **Home** resets |
| Named views | Browser > *Named Views*: double-click TOP, FRONT, RIGHT, HOME or your own; right-click the folder > *New Named View* saves the current camera in the design |
| Visual style | *Display > Visual Style* on the navigation bar: Shaded, Shaded with Hidden Edges, Shaded with Visible Edges Only (default), Wireframe, Wireframe with Hidden Edges, Wireframe with Visible Edges Only; *Display > Environment*: Grey Room, Dark Sky, White Studio, Warm Light (or the theme's); *Display > Ground Shadow*: a soft shadow under the model |
| Sketch | *Create Sketch*, click a plane or flat face, draw, **FINISH SKETCH** |
| Give a shape exact sizes | After the first click type the value, **Tab** to the next box, **Enter** |
| Pull a value in the canvas | Extrude, Press Pull, Fillet, Chamfer, Section Analysis: drag the blue arrow, or type into the box beside it (it applies as you type; Enter or OK) |
| Snap while sketching | Points, midpoints (△), curves (○), body vertices/edges (◆ ◇, projected in purple), horizontal/vertical (H/V), tangent (T) and perpendicular (⟂) from the curve you start on, and alignment guides; grid snap is on by default (Sketch Palette > Snap) |
| Tangent arc while drawing lines | Press on the last point of the line chain and drag; release to place the arc, then keep clicking for lines |
| Shape a spline | Select a fit point spline (or one of its points): a handle shows at each point; drag a handle's end to set the direction and fullness, double-click it to free it. To hold a handle level or along a line, pick Horizontal/Vertical, Parallel or Perpendicular and click the handle's end (then the line) |
| Use body edges in a sketch | *Project / Include*: **Project** (P) flattens edges onto the sketch, **Intersect** takes where a body crosses it, **Include 3D Geometry** keeps edges where they are in space (all fixed, purple; they follow the body when it changes unless *Projection Link* is unticked in the Sketch Palette) |
| Trim, break or offset any curve | **T** Trim / Break / **O** Offset work on lines, arcs, circles, ellipses, splines and conics |
| Extrude a face of a body | *Extrude*, click the face (it joins; drag inwards to cut) |
| Edit a feature | Double-click it in the timeline (or a sketch in the browser) |
| Emboss or engrave | *CREATE ▾ → Emboss*: the sketch's profiles (or the ones you click), then click the face; **Emboss** raises, **Deboss** sinks; *Wrap to Face* rolls them round a cylinder |
| Copy a whole component | A pattern or *Mirror*, *Pattern Type* **Components**, click one of its bodies, **OK** |
| Pick an origin axis or plane in a command | With the command open, click **X**, **Y**, **Z** or a plane under *Origin* in the Browser (construction axes, planes and points work the same way) |
| Copy a boss, pocket or hole | A pattern or *Mirror*, *Pattern Type* **Faces**, click all its faces (walls, floor or top), **OK** |
| Cut only some bodies | Extrude with *Operation* Cut (or Join, Intersect): untick bodies under *Participant Bodies* |
| Fill an enclosed space | *CREATE ▾ → Boundary Fill*: click the bodies around it (tick *Plane Tool* for a plane too); tick its cell in the *Cells* list (**Space** ticks the current row), or turn on *Select cells in the canvas* and click it, **OK** |
| Make a material | *MODIFY ▾ → Physical Material*, pick one to start from, **New...**: name, density and look, **Save**; it is under *My Materials* (in `~/.local/share/tessera/materials.json`), and designs that use it carry a copy |
| Put one part on another | *MODIFY ▾ → Align*: click a face, edge or point of the part that moves, then where it goes; *Flip* and *Angle* turn it |
| Pick a plane beside faces | In Draft, Split Face and Replace Face, clicks pick faces; press **Select** beside the plane box, then click the plane or face |
| Colour a face | **A** (Appearance): *Apply To* Faces, pick a swatch, click the faces (the Default swatch takes a face's colour away) |
| Move or turn a body | **M** (Move/Copy): click the bodies, drag the triad's arrows, its rings to turn, or a square to slide in a plane (the box beside the handle takes a value; click a vertex as *Pivot* to turn about it); or pick *Move Type* Translate, Rotate (about an axis) or Point to Point (click a point, then where it goes) or Point to Position (click a point, type where it goes) |
| Surface modelling | The **SURFACE** tab: sketch curves (open ones too) become surfaces with Extrude / Revolve / Sweep / Loft; *Patch* closes openings; *Stitch* sews surfaces into one (a closed set becomes a solid); *Trim*: pick the surface, the tool, then click the pieces to remove |
| Make a 2D drawing | *File → New Drawing from Design*: pick the sheet, views and scale on the left; **D** then click two corners and where the dimension goes (click a circle for its diameter); *Export PDF* / *Export DXF* |
| Sheet metal | The **SHEET METAL** tab: sketch a profile, *Flange* (set the thickness, bend radius, K-factor), *Edge Flange*: click edges along the sheet's top or bottom side, set Height and Bend Angle; *Flat Pattern* lays it flat (sketch on it and Project to save a DXF) |
| Lock parts together | *Assemble → Rigid Group*, click a body of each component, **OK**: a joint moving one moves them all; the group is listed under *Joints* in the Browser |
| Drive sizes from parameters | *Modify → Change Parameters* → **Add**; then type the name or an expression (`width / 2`) into any value or dimension |
| Command search | **S**: any command, and tools such as Drive Joints or Freeform Selection |
| Marking menu | Right-click the canvas: Repeat, Undo, Sketch, Extrude, Hole, Press Pull, Fillet, Move/Copy in a ring, more below |

**Shortcuts:** E Extrude · H Hole · Q Press Pull · F Fillet · M Move/Copy · A Appearance · I Measure · J Joint · Delete · Ctrl+Z / Ctrl+Y · Ctrl+A (select all bodies, or all curves of the sketch being edited) · Ctrl+C / Ctrl+V (in a sketch: the selected curves, pasted at the cursor; else bodies: pasted in the same design they are placed with Move/Copy, into another design they come in as an Insert).
**In a sketch:** L Line · R Rectangle · C Circle · A Arc · D Dimension · T Trim · O Offset · P Project ·
X Construction · Q Select · Enter finishes a spline · Esc cancels.

## Planned

Shown greyed out in the menus until they are built. Roughly in order of work; the full checklist is in
[docs/ROADMAP.md](docs/ROADMAP.md) and the known limits of what exists are in
[docs/KNOWN_GAPS.md](docs/KNOWN_GAPS.md).

| Area | Planned |
|---|---|
| **Create** | Twisted or tapered sweeps from partway along a path; Create Form creases, inserted edges and symmetry |
| **Modify** | Setback fillet corners |

**Not planned:** cloud storage or collaboration, user accounts and logins, telemetry, electronics / PCB design, CAM, simulation, rendering, mesh and plastic workspaces.

## Project layout

```
tessera/
├── modules/            C++ source, one library per layer
│   ├── core/           units, command framework, ZIP container (no CAD dependencies)
│   ├── kernel/         OpenCASCADE wrapper: solids, booleans, fillets, file import/export
│   ├── sketch/         sketch model, constraint solver, profiles
│   ├── doc/            the design document: features, timeline, undo, .tsr files, all commands
│   ├── api/            embedded Python (adsk / tsr modules) and tessera-cli
│   └── app/            the Qt application: window, ribbon, canvas, sketch editor, dialogs
├── tests/              unit, integration, Python API and GUI tests (run with ctest)
├── examples/           example Python scripts that build models
├── docs/               roadmap, known gaps, architecture and development guides
├── packaging/          desktop entry, icon, MIME type for .tsr
├── cmake/  scripts/    build helpers
└── install.sh  uninstall.sh
```

Read [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) for how the pieces fit together.

## Development

```bash
scripts/build.sh                       # configure, build and run all tests in build/
build/modules/app/tessera              # run from the build tree
build/modules/api/tessera-cli --help   # headless scripting
```

Adding a tool, the test layout and the conventions are in [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md).

Every feature is checked three ways: Python API tests, GUI tests driven with real mouse and keyboard input
(97 `ctest` tests in all, every one passing), and 90 **reference parts** with known volumes, areas and sizes
(71 pass today, 18 need tools that are still planned; see [docs/ORACLE.md](docs/ORACLE.md)). The build has no
compiler warnings, and the whole suite also passes under AddressSanitizer and UndefinedBehaviorSanitizer (how to
run that check: [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md#tests)).

## License

GPL-3.0-or-later. See [LICENSE](LICENSE). Tessera is an independent project and is not affiliated with Autodesk;
"Fusion" is mentioned only to describe the workflow Tessera follows.

The reference parts in `tests/oracle/cases` come from [SolidCraft](https://github.com/tangency-labs/solidcraft)
(MIT); see `tests/oracle/NOTICE`.
