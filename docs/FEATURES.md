# Libre 3D Modeler features

*Versão em português: [FUNCIONALIDADES.md](FUNCIONALIDADES.md).* To learn how to use it, see
the [User manual](USER-MANUAL.md).

Libre 3D Modeler is a pixel art editor with a built-in low-poly 3D editor. Each sprite can hold a
3D model that uses the sprite itself as its texture. You model, unwrap, paint on the model with the
pixel art tools, rig, animate and render the result back into sprite frames, without leaving the
program.

This catalog lists what **version 1.0** does. Items marked **(planned)** are not available yet.
Detailed progress is in [model3d/PLANO-MIGRACAO.md](model3d/PLANO-MIGRACAO.md) (Portuguese).

## Contents

1. [Pixel art editor (2D)](#1-pixel-art-editor-2d)
2. [3D model in the sprite](#2-3d-model-in-the-sprite)
3. [3D view and navigation](#3-3d-view-and-navigation)
4. [Selection](#4-selection)
5. [Transforms and gizmo](#5-transforms-and-gizmo)
6. [Modeling](#6-modeling)
7. [UVs and texture painting](#7-uvs-and-texture-painting)
8. [Sidebar (N)](#8-sidebar-n)
9. [Outliner](#9-outliner)
10. [Animation](#10-animation)
11. [Cameras and rendering](#11-cameras-and-rendering)
12. [Import and export](#12-import-and-export)
13. [Scripts and automation](#13-scripts-and-automation)
14. [Main shortcuts](#14-main-shortcuts)
15. [Brush Manager](#15-brush-manager)
16. [Languages](#16-languages)
17. [Quality and tests](#17-quality-and-tests)
18. [Android tablets (experimental)](#18-android-tablets-experimental)

## 1. Pixel art editor (2D)

The program keeps every tool of the editor it is based on:

- Sprites with layers, frames, animation tags and cels.
- Pixel art tools: pencil, eraser, bucket, eyedropper, lines, curves, shapes, spray, filled
  contour, polygon, shading mode and tiled drawing.
- Built-in or custom palettes; RGB, indexed and grayscale modes.
- Onion skinning and real-time animation preview.
- Several sprites open at once, in tabs.
- Many file formats (ASE, PNG, GIF, JPEG, WEBP, BMP, PCX, TGA, FLIC, sprite sheets).
- **Animated brushes**: **Edit > New Animated Brush** takes the selection on each frame (the
  frames selected in the timeline, or all of them). In the context bar, *stamp on the next frames*
  puts the brush's frames, one click, on this frame and the next ones (one undo step); *next frame
  along the stroke* changes the frame at each stamp of a stroke, one brush size apart. The colors
  follow the brush pattern option: *Paint brush* keeps the brush's own colors where you click.
- **Erase** layer blend mode (**Layer Properties**): what is painted on the layer makes the layers
  below it transparent, without changing them, like a mask.
- **Stylus** (**Edit > Preferences > Stylus**): the side button can be the right click, paint with
  the background color, pick the foreground or background color, erase or scroll; the eraser end
  erases or acts as the tip. Windows (Windows Ink and Wintab), Linux and Android.

These tools are documented by the original project (**Help > 2D Editor Documentation**).

## 2. 3D model in the sprite

- **File > New 3D Model** creates a sprite with a 128 x 128 texture and a cube.
- **View > 3D View** (Ctrl+Shift+M) opens the 3D view of any sprite. A sprite without a model gets
  a cube.
- The model lives in the sprite and is saved in the `.ase3d` file (the same format, with the
  3D models' own extension, so it is not confused with plain sprites from other family editors).
- Every change to the model is an undo / redo step of the sprite.
- The texture follows what is drawn in the sprite at the current frame.
- Files made with the older script version (the Model Maker 3D extension) are imported.

## 3. 3D view and navigation

The 3D view opens in a tab next to the sprite editor.

- **Orbit**: middle button. **Pan**: Shift + middle button. **Zoom**: mouse wheel.
- **Numpad views** (or the number keys): 1 front, 3 right, 7 top; with Ctrl, back, left and bottom;
  5 toggles perspective and orthographic. The view turns smoothly.
- **Home** or **period** frame the selection (the whole model when nothing is selected).
- **Navigation gizmo** in the corner: its axis balls turn the view.
- **3D cursor**: Shift + right click places it; Shift+C sends it back to the origin.
- **Shading**: Solid, Flat (texture only) and Wireframe; **X-ray** (Z); **Face Orientation**
  overlay (fronts blue, backs red).
- Reference floor always at the origin (0, 0, 0): **grid lines** with the X axis in red and Y in
  green (default) or a **checkerboard** (shading menu or "Checkerboard Floor" in the sidebar); the
  snapping grid can be made bigger, smaller or set to a size. The floor in front of a model (a
  model going under the floor) is drawn over it, so the model sits in the floor.
- View options are saved in the preferences.
- **The open panels follow the focus**: switching to another 3D model moves the open UV Editing,
  Outliner and Camera Preview panels to it (same panels, new model), so they always show the
  focused project.

## 4. Selection

- **Object Mode** and **Edit Mode** (Tab), selecting **vertices, edges or faces** with the buttons
  of the top bar or the Tool tab.
- Click selects; Shift + click adds or removes.
- **Box select**: drag on empty space.
- **A** (or Ctrl+A) selects all; **Alt+A** none; **L** selects linked geometry.
- **Loops, as in Blender** (Edit Mode): **Alt+click** on an edge selects its **edge loop**,
  **Ctrl+Alt+click** its **edge ring**, and with **Shift** the loop is added (or removed, when it
  is all selected). In the face select mode, Alt+click near the edge of a face selects the **face
  loop** that goes that way. **Mesh > Select > Edge Loops / Edge Rings** extends the selected
  edges. The selection is of vertices, so a ring also shows the edges between its rungs.
- **H** hides the selected objects, **Shift+H** the others and **Alt+H** shows them all.
- In **Edit Mode**, H hides the faces the selection touches (a selected vertex, edge or face),
  Shift+H the faces not selected and Alt+H shows them again, selected; vertices and edges only on
  hidden faces go with them. They stay hidden (saved) until shown; Object Mode shows everything.
  Also in the Object and Mesh menus (Hide Selected / Hide Unselected / Reveal Hidden).

## 5. Transforms and gizmo

- **G / R / S**: move, rotate and scale. **X / Y / Z** lock an axis; Shift + axis locks the plane.
  Click or Enter confirms; right click or Esc cancels.
- **Gizmo** to move, rotate, scale or all at once (T cycles), with arrows, rings and plane squares.
- **Transform orientations**: Global, Local, Normal, Gimbal, View, Cursor and Parent. They apply to
  the gizmo and to the X/Y/Z locks (1st press: the chosen orientation; 2nd: Global; 3rd: free),
  for meshes, cameras (Local: the camera's own axes) and bones (Local: the bone's axes, also in
  Bone Edit).
- **Mesh menu** in submenus, as in Blender (Transform, Extrude, Deform, Split, Merge, Normals,
  Select, Show/Hide), so it fits on small screens.
- **One mesh tool at a time**: starting a tool ends Poly Build and a loop cut.
- **Gizmo and G/R/S on bones**: in Pose Mode they move, rotate and scale the selected bones and
  objects (the gizmo follows the bone); in Bone Edit they move, rotate and scale the joints. Local,
  Gimbal and Parent follow the posed active bone or object. A bone's **Local** axes have **Z along
  the bone, from the head to the tail** (the thin end), in Pose Mode and in Bone Edit.
- **Object axes**: each mesh object keeps its own axes, which turn with it when it is rotated
  (R, gizmo, sidebar, 90° turns) and are saved with the model. Local and Gimbal (and Normal in
  Object Mode) use the active object's axes; Parent uses its parent's.
- **Starting tool**: a 3D model panel opens with the selection tool and the Move gizmo active.
- **Pivot**: selection center, origin or 3D cursor.
- **Grid snapping** (Ctrl inverts it), also along tilted axes and planes.
- **Mirror X / Y and Z** with an offset (like Blender's Mirror modifier): moving, rotating,
  scaling, extruding, deleting, duplicating, filling, joining, flipping, nudging and **loop cut**
  (the mirrored ring is cut too and slides in the mirrored direction) apply to both sides.
  **Merge Distance** (Tool tab): mirrored vertices within it of the plane snap onto it.
  **Clipping**: vertices stop on the plane instead of crossing it while moving. **Bisect Mirror
  Plane** (Mesh/Object menus): cuts the faces at the mirror plane, removes the far side and
  fills the opening.
- **Arrow keys** nudge the selection one grid step.

## 6. Modeling

- **Primitives** (Shift+A): cube, plane, wall, pyramid, cylinder, cone, prism and sphere, with an
  adjustable number of sides. Adding one opens a **floating panel** (like Blender's operator
  panel) to adjust its properties right away — Size; for cylinder/cone/prism, Vertices, Radius
  and Depth (on the cone, Radius 2 truncates the tip); for the sphere, Segments, Ring Count and
  Radius — until the next edit closes it. Values are edited in the panel itself (click, type, Enter).
- **Extrude** (E), **Loop Cut** (Ctrl+R) with sliding, **Fill** (F), **Delete** (X),
  **Duplicate** (Shift+D or Ctrl+D), **Join** (Ctrl+J), **Separate** (P).
- **Extrude variants** (Alt+E): Extrude Region, Region Along Normals, Individual Faces, Edges
  and Vertices; E alone extrudes lone edges or vertices when no whole face is selected.
- **Tool buttons** in Edit Mode: a column at the left of the 3D view, under the gizmo
  buttons (move / rotate / scale), with Extrude, Inset, Bevel (edges / vertices), Loop Cut, Knife, Poly Build, Smooth,
  Edge Slide, Vertex Slide, Shrink/Fatten, Rip and Rip Fill; the active tool is lit, the mouse
  resting on a button shows its name, shortcut and what it does. A short view wraps the column.
- Tools that follow the mouse (click: OK, right click / Esc: cancel):
  - **Inset Faces** (I): a ring of faces inside the border of the selection, thicker as the
    mouse goes toward the center; I again: each face.
  - **Bevel** (Ctrl+B edges, Ctrl+Shift+B vertices): wider as the mouse goes away; the wheel or +/- add rounded segments; V
    switches edges / vertices.
  - **Knife** (K): click the points of the cut, Enter cuts the visible faces along the line,
    Backspace removes the last point, Z cuts through the whole model.
  - **Poly Build** (Mesh menu): Ctrl+click by a border edge adds a face to the mouse, Ctrl+click
    on a vertex fills to it, Shift+click deletes a face, a plain click selects and moves, Esc stops.
  - **Smooth Vertices** (Mesh menu): the mouse sets the strength, the wheel the repeats.
  - **Edge Slide** (G G) and **Vertex Slide** (Shift+V): along the faces / edges beside them.
  - **Shrink/Fatten** (Alt+S): along the normals.
  - **Rip** (V) and **Rip Fill** (Alt+V): the selection tears apart (the side nearer to the
    mouse moves), with Rip Fill a face closes the gap.
- Faces that are not convex (after a knife cut) are drawn and exported correctly.
- **Merge menu** (like Blender's): **Merge at Center**, **Merge at Cursor** (the 3D cursor),
  **Merge First** and **Merge Last** (the first/last selected vertex), **Collapse Edges and
  Faces** (selected edges collapse to their midpoint, faces to their center) and **Weld by
  Distance** (the distance is adjustable in the Tool tab). All honor the active mirror.
  **Flip Normals** (Shift+N), **Double Sided**.
- **Recalculate Normals Outside** (Alt+Shift+N) / **Inside**: each connected part gets one
  consistent winding, then all its faces point out of (or into) it; works on the selected faces or,
  in Object Mode, on the selected objects (Mesh and Object menus).
- **Rotate 90°** and **Mirror** the selection.
- Dragging a face with the mouse moves it directly.
- **Shade Smooth / Shade Auto Smooth / Shade Flat** (Object menu, the Modifiers tab, or
  **Mesh > Shading** for the selected faces): on a smooth face the light changes across it, from the
  faces around each corner, in the same 16 steps as the flat shading. Auto Smooth keeps the edges
  sharper than its angle (30° by default, set in the Modifiers tab). The smooth normals go into the
  glTF, GLB, FBX, OBJ, DAE and PLY exports. Saved with the model.
- **Modifiers** (the **Modifiers** tab, or **Object > Add Mirror / Subdivision / Boolean Modifier**): the
  model keeps the faces as they are edited, and the 3D view, the renders and the exports show the
  result. Each object has its own list, applied in order; each modifier can be shown or hidden in
  the view and in renders, moved up or down, **Applied** (its result becomes the model's faces) or
  removed. Saved with the model, with undo.
  - **Mirror**: a reflected copy of the object on its X, Y and / or Z axes, through its origin
    (**Center to 3D Cursor** moves it). **Merge** joins the vertices on the plane, **Bisect** cuts
    away the half on the minus side first (**Flip**: the plus side), **Clipping** keeps the vertices
    on the plane there and stops the others at it in Edit Mode, and **Mirror Bones** gives the copy
    the bones of the other side (`.L` / `.R`, `_L` / `_R`, `Left` / `Right`).
  - **Subdivision Surface** (Catmull-Clark): rounds the object with new faces, with one level for
    the view (0 to 4) and one for renders and exports (0 to 6). UVs are cut straight, so pixel-art
    textures do not bend; bone weights and materials go with the new faces.
  - **Boolean**: the object cut by another object (**Difference**), joined to it (**Union**) or
    only the part inside both (**Intersect**). The other object (the operand) is chosen in the tab
    (by default another selected object) and stays editable; **Hide Operand** hides it in the view
    and in renders. The cut faces keep their UVs, material and bone weights; the faces from the
    operand take its material. Both objects must be closed. The cut makes more, smaller faces.
  - The modifiers work on the model at rest, and the pose (bones) moves the result. Clicks and
    painting on a face the modifiers made reach the face it comes from.

## 7. UVs and texture painting

- **Auto UV** of the whole model (U), **Unwrap** the selection and **Project from View**.
- **Pixel Density** (Tool tab): how many texture pixels one unit of the model gets (the size of a
  pixel on the model). It is saved in the model and used by every new UV (new shapes, extrusions,
  unwraps). **Presets**: Chunky 8, Standard 16, Fine 32, Detailed 64. **UVs Now** measures the
  density the UVs of the selection (or the whole model) have, and **Use the Density of the UVs**
  takes it. **Needed** shows the texture size each material needs at this density (**Default
  Material**: the faces without one, only their UVs).
- **Pixel Art Unwrap** (Tool tab or UV menu): lays the selected faces (or all) flat with their
  true shape at the density: faces in one plane stay together, slanted faces are not squashed, no
  pixel is stretched and the world's up points up. It never shrinks the UVs: when they do not fit,
  it says the size needed. **Fit Texture and Unwrap** grows each material's texture sprite to
  that size (it never shrinks) and unwraps the whole model in one undo step. Faces sharing a
  texture sprite share its space; the painting goes along to the new UVs.
- **UV groups** (UV menu, Edit Mode), kept in the file and by every Pixel Art Unwrap:
  - **Stack UVs**: the selected faces go on one UV spot, so they paint the same pixels (both sides
    of a crate, the wheels of a cart). **Unstack UVs** takes them out (the UVs stay).
  - **Keep UVs Together (Join)**: neighbouring faces of different planes become one island,
    unfolded across the edges they share (also faces that only touch, their corners not joined in
    the mesh); a selection in several pieces makes one group per piece, and a face touching none
    of the others is left out. **Release Joined Faces** takes them out (the UVs stay).
  - **Select Linked UV Faces** adds the faces stacked or joined with the selected ones.
  - The **Pixel Density** panel lists the **Stacked Faces** and the **Joined Faces**: each group
    selects its faces, adds them to the selection or is taken apart; **Unstack All Faces** and
    **Release All Joined Faces** take every group apart.
- **Texture Edges** (Pixel Density panel), so no seam shows where a UV island ends:
  - **Dilate Selected Layer** fills the transparent texels around the art of the layer selected
    in the active material's sprite (at its selected frame) with the color of the nearest painted
    texel; **Dilate Whole Texture** does it for what all the visible layers show, on a new layer
    (**Dilation**) under the others, so the art stays as it is. **Dilation Radius** says how far
    the colors reach; **Dilation Crop** first clears the painted texels that close to a transparent
    one (a soft or dirty edge) and fills them again from further inside. One undo step.
  - **Fill Bleed** (0 to 16 texels): the paint bucket on the model, and filling the selected faces,
    go that far past the edge of the faces, never over the other faces of the same texture.
- When UVs change, the painting moves with them **in every frame** (art frames included), and
  each texture sprite only with the faces that use it.
- Rotate, flip, scale up and down UVs; the texture is remapped when the UVs change.
- **UV Editing** (top bar button or **View > 3D UV Editing**) in a panel on the right: the UVs
  over the **active material's texture sprite** (at its size; none for the default material),
  face or corner selection, box selection, moving UVs in whole texels, zoom and pan. The paint
  shows at once while the stroke goes on, in UV Editing and on the model.
- **UV Editing modes** (the **Mode** button at the top of the panel):
  - **UV**: select and move UVs (faces or corners), as above. The painting tools (pencil,
    eraser, paint bucket) change nothing here: they paint in **Paint** mode. The eyedropper picks.
  - **Paint**: the active material's texture sprite in the program's own 2D sprite editor (without
    an active material, a message asks to assign one), with the UVs drawn over it (the
    selected faces in orange). Every tool works as in the sprite editor: pencil, eraser, line,
    curve, rectangle, ellipse, contour, polygon, spray, blur, jumble, paint bucket, eyedropper,
    selections, move, text, symmetry, the brushes and inks, zoom, scroll and the timeline. Each
    stroke is one undo step and the 3D view shows it while it is drawn. The panel always opens
    in UV mode: only the **Mode** button switches to Paint. Once the panel is clicked its 2D
    editor takes the keyboard: the tools' shortcuts (B, E, G, U,
    L...), Alt, Shift, Space, the arrows and Enter work as in the sprite tab (the UV keys only in
    UV mode). A layer with the eye off is hidden here too and is not painted (as in the 3D view);
    the texture sprite keeps the palette the program shows (never one made from its art, which
    took the place of the colors after an undo). Selecting an object (or faces), or assigning a
    material, makes its material the active one: the panel and the painting go to its sprite.
    The texture stays centered in the panel when the panel changes size.
- **Painting on the model**: the program's active tool decides what a click in the 3D view does.
  Only faces with a material take paint (their material's texture sprite); faces without one use
  the default material, a fixed gray that is not painted, and a message says to assign a
  material first.
  It also works in Pose Mode and Bone Edit, on the posed model.
  - The pencil and the other painting tools paint; the eraser erases.
  - The bucket fills the same-color area inside the face's UVs, or the selected faces.
  - The eyedropper picks a color (right button: background color).
  - The hand pans the view and the zoom tool zooms.
- Painting uses the active brush, colors, layer and frame; the mirror paints the other side too.
- **Only the selected object takes paint** (in Edit Mode, the objects being edited): strokes, the
  bucket and the mirror stop at its edges, and it keeps its dotted outline while painting. With
  nothing selected, starting to paint on an object's mesh selects it and makes it the **active
  object**.
- The **mirror** planes and where they cut the model are shown while painting too.
- **Texture brushes** of the Brush Manager work on the model too: strokes and the bucket paint the
  brush's tile lined up with the texture origin, the same as in 2D, and one-color tiles take the
  main color. The eraser uses only the tip shape.
- **UV > Paint Faces with Brush** paints the selected faces (all of them if none) with the brush.
- With a paint tool, the **brush outline** is drawn on the surface, at the size it will paint on that
  face, and a **cross** marks the point of the mesh under the cursor. The bucket and the eyedropper show
  only the cross.


### Materials

Materials work like those of Blender and of the game engines (glTF PBR, Unity, Godot), kept simple
for pixel art: **each material has its own texture sprite** (the layers of the model's sprite are
not textures).

- A face has one material, or none: then it uses the **default material**, a fixed neutral gray
  only to see the shape; it cannot be edited or painted. The model's own sprite (what the
  timeline shows for it) takes no new layers: New Layer, New Layer Set and Duplicate Layer are off
  there; the art goes into the materials' own sprites. That sprite is kept in memory as the 3D
  view's editor and **opens no 2D tab**: a new or imported model shows only its 3D tab until a
  material's texture sprite is edited.
- **New Material** asks for the **texture size** (preset sizes from 16x16 to 2048x2048, the
  model's sprite size, or a custom one) and makes the material and its own texture sprite at
  that size in one undo step, filled with its base color; **Duplicate Material** copies the sprite too;
  deleting a material (or **Remove Unused**) takes its sprite out of the file.
- **Base Color**: the color (R G B and opacity A) multiplies the **texture sprite**; white keeps
  the texture as painted.
- **Blend Mode**: **Opaque**, **Alpha Clip** (texels under the threshold are holes: leaves, fences,
  hair) or **Alpha Blend** (see-through). A **new material uses Alpha Blend**: the transparency of
  its texture shows on the model, erased pixels are holes and partly transparent ones mix with
  what is behind them (those faces are drawn last, the farthest first).
- **Backface Culling** hides the back of the faces; **Unlit** shows the texture as painted, without
  light or shade (`KHR_materials_unlit` in glTF).
- **Metallic**, **Roughness**, **Normal Map** (a layer, with its strength), **Emission** (color,
  strength and an emission map layer): shown or kept for the engines.
- **Texture Filter**: **Nearest** (sharp pixels, the default) or **Linear**; **Extension**: **Repeat**,
  **Clamp** or **Mirror** past the texture's border.
- Painting a face with a material paints its texture sprite; a face without a material is not
  painted.
- **The list**: each material is a row with a **thumbnail** of its texture (times its color), the
  **active** one highlighted, its **use** (how many faces and which objects, or "not used") and,
  when keyed, the **art frames** it shows; an orange dot marks the materials the selection uses.
- **Art Timeline**: each material can show its own frame of the sprite. **Art Frame** is the frame
  of its texture sprite shown at the current frame of the animation; changing it (or **Key Art
  Frame**, **I** on the Material tab) keys it there, so each material has its own track of
  keys (hold, step by step) that shows in the timeline while the Material tab is open. **Delete Art
  Key** (**Alt+I**) and **Follow the Timeline** remove keys; a material without keys shows the
  frame the animation is at. Each action keeps its own art keys, and they are saved in the file.
  Painting a face paints the art frame its material shows now. The 3D animation keeps its own
  frame count in the model, separate from the sprite's frames; its timeline stores the sprite's
  active frame as an art key when that frame changes in the sprite's 2D timeline. **Key Sprite
  Frames** on the Material tab turns that automatic keying off.
- **Texture Sprite** (a material's own sprite): every material's texture, kept inside the model's
  file (not a layer of the model's sprite). It has its own size, layers and frames: its own 2D timeline. **Edit Texture Sprite** opens it in a
  tab of its own, with all the 2D tools; its changes go into the model (closing the tab keeps them,
  saving the model saves them). Its frames loop along the animation, and the material's art keys
  pick one of them. Painting its faces in the 3D view paints it (Ctrl+Z undoes it there), UV changes
  move its pixels too, and export writes it as the material's texture. **Fit Texture and Unwrap**
  (Pixel Density) grows the material's own sprite when it needs more room, not the model's
  texture. UV Editing in **Paint** mode shows and paints the active material's own sprite, at the
  frame it shows (its tab opens behind the 3D view). A click on it makes it the active view: the
  timeline, the layers and commands such as **New Layer** work on the material's sprite, and the
  painting tools paint its active layer; a click on the 3D view goes back to the model. Painting
  its faces in the 3D view paints the **layer and the frame selected** in the material's sprite
  (UV Editing's Paint mode or its tab): with neither open, or with that layer hidden or locked, a
  message says what to do. The texture is its visible layers in the order of its timeline, so a
  new layer goes over or under the others as it is placed there.
- **Layer keys**: clicking a layer's eye in the material's sprite keys it at the current frame of
  the 3D animation (shown or hidden from there on; the first key keeps the earlier frames as they
  were). The keys are saved with the model and in each track, the eyes follow them when the frame
  changes, and the 3D view and the rendered frames show each frame's layers. The Material tab
  counts them (**Layer Keys**) and **Clear Layer Keys** gives the decision back to the eyes. A selection there and **Delete** erase
  its pixels (transparent); **Cut**, **Copy** and **Paste** work on it too.
## 8. Sidebar (N)

A panel on the right side of the 3D view, with nine vertical tabs. The **▸** button under the
tabs collapses it into a thin handle (**◂** opens it again), so the navigation gizmo moves back to
the edge of the view. The panel stops above the timeline and never covers it.

- **Item**: object name; location, rotation, scale and dimensions; mesh data. With a camera
  selected, the camera's properties.
- **Tool**: mode, selection, gizmo, pivot, orientation, snapping, grid, mirror, the sides of
  round shapes and **Pixel Density** (density, presets, Pixel Art Unwrap, Fit Texture).
- **View**: projection, lens, clipping, distance, 3D cursor, X-ray, shading, wireframe, **Camera**
  (Camera View, Lock Camera to View, passepartout), **Output** (resolution, region, rendering) and
  the panels.
- **Anim**: animation mode, frame, keyframes, interpolation, tracks and the object's parent.
- **Rig**: armature, bone display, bone, IK, weights and Weight Paint.
- **Face**: PS1-style expressions (step-by-step guide, cell picker with thumbnails, cell grid),
  keyed visibility and rigid parts.
- **Material**: the materials of the model (rows with thumbnail, use and art frames; a dot
  marks those the selection uses; a click makes one the active material, shown in UV Editing):
  **New** (with its own texture sprite), **Duplicate**, **Delete**,
  **Remove Unused**, **Assign** to the selected faces (Object Mode: to the selected objects),
  **Select** / **Deselect** their faces, **Remove Material from Selection**; **Surface** (name,
  base color, **Base Color from Foreground**, texture sprite and **Edit Texture Sprite**,
  metallic, roughness, normal map), **Emission** and **Settings** (blend
  mode, alpha clip threshold, backface culling, unlit, texture filter, extension) and **Art
  Timeline** (art frame, keys).
- **Effects**: the camera effects of the camera that renders (see Cameras and rendering).
- **Modifiers**: the modifiers of the active object (Mirror, Subdivision Surface, Boolean) and its shading
  (see Modeling).

Dragging a number changes it; a click asks for the number; choices open menus, and their ◂ ▸
arrows step through the options. The buttons and fields follow the interface scale.

## 9. Outliner

A panel on the right (**View > 3D Outliner** or the View tab) with the scene as a tree.

- **Display modes**: View Layer (the scene with objects, meshes, cameras, armature, bones and the
  active track), Data Blocks (categories with their user counts) and Orphan Data (unused data, with
  **Purge**).
- **Selection synced with the 3D view**: click, Ctrl, Shift, box, A / Alt+A and the arrow keys.
- Expand and collapse levels, search, rename (F2 or double click), delete (X), context menu.
- **Dragging** an item onto another makes it the parent; onto the scene, clears the parent.
- The armature's children (Ctrl+P to the armature) show **under the armature**, after its bones;
  dragging an object onto the armature makes it one of them.
- **Eye** (hide), **render camera** and selection columns; Ctrl + eye isolates. Cameras have all
  three (the camera column is saved, but cameras never show in renders); bones have the eye and the
  arrow (the eye is the same as H in Pose Mode, and it is saved with the file).
- **Fake user** on animation tracks.

## 10. Animation

- **Select All Bones** (**L**, Pose / Armature menus, Rig tab): every bone of the armature and
  only the bones (not the hidden ones); from Object Mode, with the armature selected, it goes to
  Pose Mode.
- **Modes**: Pose Mode (Ctrl+Tab), Bone Edit and Weight Paint (Weight and Radius sliders at the top of
  the Rig tab; **[** / **]** change the brush size).
- **Keyframes** for location, rotation and scale (I inserts, Alt+I deletes). Keyframes of objects,
  bones, cameras and visibility are inserted **only in Pose Mode**: in the other modes, edits never
  change the animation. **Auto Keying** (off each time the program starts) also keys only in Pose
  Mode; with it on,
  a finished paint stroke (or fill) inserts the painted object's keyframe at the current frame
  right away, and a frame whose texture was linked to others gets **its own copy** (the other
  frames keep theirs). Editing a variable in the sidebar (Item, Tool, Anim, Rig, Face or Material
  tabs) keys the pose and the camera at the current frame too; in Pose Mode the Item location,
  rotation and scale pose through the overrides, like a gizmo drag.
- **Timeline** under the view: fold button (▾), first/previous/play/next/last (Play turns into Pause while playing, and goes to Pose Mode so the animation shows), **Insert Key**
  (keeps the current pose, like I), **Delete Key** (Alt+I), **Auto Key**, **New Frame** (Alt+N, a
  copy of the current frame right after it) and **Remove Frame** (Alt+Shift+C), the current frame
  (click to type it), the **frame rate** (a menu from 6 to 60 fps or a custom value; also in the
  Anim tab; new models start at **12 fps**), the active track and **Graph**. The buttons are icons: resting the mouse on
  one shows a tip with its name, shortcut and use (the buttons at the top of the view have tips
  too). Adding or removing a frame moves the later keyframes with it. A new frame does not copy
  the texture: its cels are **linked** (Link Cels) to the ones of the frame before, and **Link
  Repeated Textures** (Anim tab) links the frames whose texture equals the one before or is empty.
  The messages of the actions and the state of the view (mode, frame, selection) show in
  the program's status bar, at the bottom of the main window; keyframe diamonds, dragging keyframes, arrow keys
  and Space. The frames have a fixed width and start at the left; with many frames the mouse wheel
  scrolls the timeline, which follows the current frame. A button in the header shows or hides it.
  It follows the sprite's frames and frame durations.
- **Keyframes on the timeline**: clicking a diamond selects that frame's keyframes (orange),
  Shift + click adds or removes, Ctrl+A (over the timeline) selects all; **dragging** moves all
  the selected ones together; **Ctrl+C / Ctrl+V** copy them and paste them at the current frame
  (keeping their spacing); **Delete / X** over the timeline delete them; the **right button**
  opens a menu with these actions. They apply to objects, bones, IK, expressions and visibility.
  Only the keys of the **selected** objects (and their bones) show: with nothing selected, the
  timeline shows no object or bone keys.
- **Graph Editor**: channel curves, dragging keyframes in value and frame, T changes the
  interpolation.
- **Hierarchy (Ctrl+P, as in Blender)**: the parent is the active (last selected) item.
  Children are relative to their parent: in Object Mode they move, turn and scale with it (G / R /
  S, gizmo, Item tab), and a child's Item tab shows its Parent and its Location from the parent
  along the parent's axes (Rotation and Scale along those axes too).
  - Object Mode and Pose Mode: **Object** (objects to the active object), **Bone** (objects fixed to
    the active bone), **Armature Deform: With Automatic Weights** (the meshes follow the bones) and
    **With Empty Groups** (no weights, to paint them in Weight Paint). With several bones selected
    in Pose Mode: **Bones: Keep Offset / Connected**.
  - Bone Edit: **Connected** (the head goes to the parent's tail) or **Keep Offset**.
  - **Mesh to armature, as in Blender**: click the mesh, Shift+click the armature (a bone) last,
    Ctrl+P. **Object**, **Armature Deform** (Automatic Weights / Empty Groups) and **Bone** make the
    meshes children of the armature: moving, rotating or scaling the armature in Object Mode
    carries them (and every vertex its bones deform). Kept in the file.
  - **Ctrl+G** in Edit Mode (also Mesh > Bone Weights): **Assign to Bone (100%)**, **Remove from
    Bone**, **Remove from All Bones** for the selected vertices (rigid parts after Empty Groups).
  - **Alt+P**: Clear Parent (also from the armature) and Disconnect Bone.
- **Bones**: the Add menu (**Shift+A**) has **Armature** (a new armature: a bone at the 3D cursor)
  and **Bone** (a bone connected to the tail of the active bone); the same commands are in the
  Armature menu, the Rig tab and the Tool tab of the sidebar. E extrudes, G/R/S move, rotate and scale the joints, X deletes.
  The **Pose** and **Armature** menus at the top of the view gather each mode's commands.
  Octahedral, Stick, B-Bone, Envelope or Wire display, with names and a wireframe mode.
- **IK**: chain, pole, stretch, rotation limits, 2D planes and influence; **Auto IK** while
  dragging a bone (on by default; a bone with no parent just moves).
- **The armature is an object in Object Mode**: a click on a bone (or a box, A, or its Outliner
  row) selects it, drawn in orange; G/R/S and the gizmo move, turn and scale all its bones; X
  deletes it; Tab opens its bones (Bone Edit) and Tab again comes back with it selected.
- A child bone away from its parent shows a **dotted line** from its head to the parent's tail.
- **Every button has a popup**: resting the mouse on any button of the top bar, the timeline, the
  sidebar (tabs and rows) or the Outliner (its controls and the eye / camera / arrow of each row)
  shows its name, shortcut and what it does; labels stay short.
- **Weights**: automatic or painted with a brush (Shift subtracts); **Parent to Bone, Rigid** for
  whole parts.
- **PS1 / N64-style expressions** (**Face** tab): as in PS1 and N64 games, the eyes or the mouth
  are a few faces whose UVs jump to another drawing (cell) of a grid in the texture, frame by
  frame, without moving vertices.
  1. In **Edit Mode**, select the faces of the eyes or the mouth and click **New Expression**:
     their current UV area becomes cell 1, with 4 cells in a row to its right. The empty cells
     start as a **copy of the drawing** (the same when **Cells** grows), so each one only needs
     its change; cells that already have a drawing are kept.
  2. In **Cell Grid**, set **Cells** (how many), **Columns** (how many a row) and **Width /
     Height** (each cell's size, in texture pixels). With the Face tab open, the UV editor shows
     the numbered cells, the current one highlighted.
  3. Click a **thumbnail** of the picker (or **Previous / Next Cell**): it shows from the current
     frame on (a step key, no blending), and the view goes to **Pose Mode**, where expressions
     are seen.
  4. Paint the drawing right on the model (or in the UV editor): in Pose Mode, painting the
     expression's faces paints the cell shown. These drawings are shared by every frame: even
     with Auto Keying they make no key and no texture copy. **Copy to Next Cell** copies the
     drawing shown onto the next cell and shows it from the current frame: paint the change
     (for a blink, cell by cell).
  - Expression (and visibility) keys show in the timeline with the object's, and **Alt+I**
    deletes them at the current frame; **Select Its Faces** goes back to Edit Mode with the
    expression's faces selected.
- **Keyed visibility**: **Hide / Show from This Frame** (Face tab) hide and show the selected
  objects from the current frame on; entering Pose Mode says how many objects such keys hide.
  In Pose Mode, as in Blender, **H** hides the selected bones and **Alt+H** shows them (the view
  only), so the other objects are never hidden by mistake.
- **Tracks (actions)**, with fake users.

### Audio

- A **sound bank** in the model and an **audio timeline** with several tracks, to make animations
  with sound. The sounds are saved inside the `.ase3d` file.
- **Formats**: WAV, OGG (Vorbis), MP3, FLAC and MIDI (`.mid`, `.midi`). MIDI files play with the
  General MIDI SoundFont that comes with the program (TimGM6mb).
- **Audio** tab of the sidebar: **Import Sound...** (it also puts a clip at the current frame),
  the list of sounds (**Place at Frame**, **Remove**), the tracks (name, volume, **Mute**, **Solo**,
  **Add Track**, **Remove Track**) and the selected clip (start frame, offset, length, volume, fade in
  and fade out, **Split**, **Delete**), and **Export Audio...** (a WAV of the whole mix).
- **Audio panel** under the timeline (the **Audio** button of the timeline header shows or hides
  it, and the panel's **Hide** button hides it): one row a track, with the waveform of each clip. Drag a clip to move it (also to another
  track), drag its left or right edge to cut its start or its end. **K** splits the selected clip at
  the current frame, **X** or **Delete** deletes it, **Esc** cancels a drag. The **M** and **S**
  buttons of a row mute it or play it alone. Right click opens a menu. A **red line** shows where
  the sound is (while it plays, between frames too). A click on a clip (without a drag) also goes to
  that frame; dragging on the empty part of a track goes through the frames. The panel shows at most
  6 tracks, and fewer in a small window so that it never covers the sidebar tabs; the mouse wheel
  scrolls the others (a bar at the right shows where). Every change can be undone.
- **Bar of the Audio panel**, as in video editors:
  - **Tools**: **Select** (move and trim, as above), **Razor** (a click cuts the clip there),
    **Spacer** (drag to move every clip after the point, to open or close a gap; Shift: only the
    clips of that track), **Ripple** (trimming an edge moves the next clips of the track with it) and
    **Slip** (dragging a clip slides its sound; its place and length stay).
  - **Snap** (magnet): the clip edges go to the edges of other clips and to the current frame.
  - **Split**, **Delete**, **Duplicate** (a copy right after the clip), **Fade In** and **Fade Out**
    (on: half a second; off: none) for the selected clip.
  - **− / Vol / +**: the volume of the selected track, in steps of 10% (click Vol for 100%).
  - The **time** (hours:minutes:seconds:frames) of the current frame and of the animation; click it
    to type a frame.
  - A narrow window shows fewer buttons; the right click menu has them all.
- **Playback**: Play plays the sound with the animation, and the frame follows the sound. Going to a
  frame by hand (click, arrow keys) plays a short piece of the sound there (scrub).
- **Videos with sound**: Render Animation puts the mix in the video (AVI: PCM; MP4: AAC). On Linux
  the MP4 sound needs ffmpeg, like the MP4 video.

## 11. Cameras and rendering

- **Shift+A > Camera** adds a camera aligned to the view.
- Click to select it; **G / R / S** move, rotate and resize it, with the gizmo and axis locks.
- **Camera View** (Numpad 0) with a frame, its name, the resolution and a passepartout.
  **Ctrl+Numpad 0** makes the selected camera the active one; **Ctrl+Alt+Numpad 0** aligns the
  active camera to the view.
- **Lock Camera to View**: navigating in Camera View moves the camera.
- **Camera keyframes** (I / Alt+I): location, rotation, lens, type (perspective/orthographic) and
  clips, eased between keys (inserted in Pose Mode only). With Auto Keying on, moving the camera (including the sidebar fields)
  keys it by itself. A new camera has no key (also with Auto Keying), so it stays where it is moved
  until a key is inserted. With keys selected on the timeline, X / Delete delete the keys, not the
  camera.
- **Cameras in Pose Mode**: a click picks the camera there too, and with nothing posing the gizmo
  and G / R / S are the camera's (posing bones/objects keep them); I keys the camera beside the pose.
- **Render Region**: Ctrl+B draws it, Ctrl+Alt+B clears it; the image can be cropped to it.
- **Camera Preview** (**View > 3D Camera Preview** or the View tab): a panel on the right with
  **Capture Image** and **Render Animation**, the output size, the **list of the scene's cameras**
  (click one to render through it; **+ Add** adds a camera) and what the chosen camera sees, live.
- **Output size presets** (the Size button of the panel, or the Output of the View tab): the
  usual sizes of the market, by group: retro (160x144, 256x224, 320x240), PC (VGA to 3440x1440
  ultrawide), TV / video (720p, 1080p, 1440p, 4K), phone / tablet (portrait 720x1280 to
  1080x2400, tablet 2048x1536) and social (1080x1080, 1080x1350), or the sprite's size.
- **Camera effects** (the **Effects** tab of the sidebar): a PS1 / N64 look and palettes on the
  picture of a camera. Each camera has its own effects, saved with the file and undone with Ctrl+Z.
  They change Render Image / Animation / Keyframes / Turntable, the Camera Preview and the
  `render` command; the 3D view stays as it is.
  - **Presets**: PS1, PS1 Hi-Res, N64, Game Boy, CRT, Toon, Fisheye, Cel Shading, VHS, Film Noir
    and Comic. Changing a value makes it Custom.
  - **Screen**: pixel size (the picture drawn smaller and made bigger in square pixels), color
    bits with the PS1 4x4 dither or a 2x2 dither, saturation, tint (from the foreground color)
    and scanlines.
  - **Geometry**: vertex snap (the model jumps on a pixel grid), affine textures (they warp),
    the N64 three-point texture filter, texture bits and a draw distance.
  - **Fog**: a linear fog from Fog Start to Fog End, in a color from the foreground.
  - **Palette**: each pixel takes the nearest color of a palette, or the palette's tones from dark
    to light (2 to 8 tones, as on a Game Boy). The palettes are those of the program and of the
    user, or the sprite's.
  - **Outline**: cartoon lines in a color from the foreground, 1 to 8 picture pixels thick. Lines
    On: Silhouette (around the model), Objects (also where two objects meet) or All Edges (also at
    creases, from a Crease Angle, and at depth gaps). Position: Outside (the model keeps its size)
    or Inside.
  - **Lens**: Barrel, Pincushion or Fisheye (strong curves that fill the whole picture) distortion with an Amount, chromatic
    aberration (red and blue move apart toward the corners) and a vignette.
  - **Color**: brightness, contrast and gamma.
  - **Shading**: cel shading (the light in 2 to 8 bands), ambient occlusion (corners and creases
    darker, with a radius) and a silhouette (the model in one color, from the foreground).
  - **Height Fog**: fog near the ground, in the fog color, up to a height and fading over another.
  - **Depth of Field**: the parts away from the Focus Distance (past the Sharp Range) get blurred.
  - **Bloom**: the parts brighter than a threshold glow around them.
  - **Film**: grain (new on each frame), a VHS tape look (lines that shake, a band that tears,
    smeared color) and motion blur in animation renders (moments of the last half frame mixed).
  - **Ink**: a halftone (dots) or hatching (lines) pattern, denser where the picture is dark.
  - **Frame**: letterbox bars (4:3, 16:9, 1.85:1, 2.35:1, 2.76:1) and a border in a color from the
    foreground.
- **View > Duplicate View** opens a second 3D view of the same model, with the same camera
  view; both follow every edit.
- **Rendering** into a new sprite: the current frame, **every frame** (**Render Frames to Sprite**,
  in the Camera panel and the Camera Preview: a sprite sheet with the columns and rows you choose), or only the keyed frames. **Render Animation**
  records a **video** of the whole timeline through the render camera (every frame posed as it goes,
  at the animation's own frame rate: 24 fps gives a 24 fps video, not 23.8). The chosen format is honored: MP4 (H.264, faststart — plays on the
  web and uploads to YouTube) is encoded by Windows itself (Media Foundation) and by Android itself (MediaCodec); on Linux it needs
  ffmpeg beside the program or in the PATH; AVI is encoded by
  ffmpeg when around, else written uncompressed by the program itself. FFmpeg is free software
  (LGPL/GPL, and its libx264/mpeg4 encoders are free software whose licenses permit distribution);
  the program only calls it as an external process and does not distribute it. Choosing .ase
  renders the frames into an Aseprite file instead. Exporting over an existing file asks first,
  and a progress bar shows while rendering (Esc cancels),
- **Render Turntable** (View tab > Output): a full orbit of 24 frames around the model
  (15 degrees per frame), framed as the current view, into a new sprite at the current pose.
  at the output resolution, with the camera's location and lens at each frame and the sprite's
  frame durations.

### Lights and background

- **Lights** like those of Blender: **Add > Light > Point** (a lamp), **Sun** (one direction, the
  same everywhere) and **Spot** (a cone with a soft edge). Each light is an object in the Outliner
  (hide, no render, no select, rename, delete) and in the **Light** tab of the sidebar: type, color
  (from the foreground color), power in watts (strength for a sun), spot size and blend, location,
  rotation, **Point at the 3D Cursor** and the drawn size.
- In the 3D view a selected light moves with **G** and turns with **R** (X, Y, Z lock an axis,
  Ctrl snaps the angle); **X** deletes it.
- **Shadows**: each light has a **Shadow** option, on (hard shadows, which suit pixel art and the
  PS1 look) or off (faster: the light only brightens the faces that look at it).
- **World**: an ambient light (color and strength) that reaches every surface.
- The light falls off in 16 steps like the fixed light, or in the bands of the cel shading effect.
- **Where they show**: the camera render, pictures and videos always use the scene's lights (the
  fixed light when the scene has none). The 3D view keeps the fixed light to edit; **Shading >
  Rendered (Shift+Z)** shows the scene's lights there too.
- **Light keyframes** (Pose Mode, **I** with the light selected, or Auto Keying): location,
  rotation, color, power, spot cone and shadow. The values change smoothly between keys, so a scene
  can go from day to night; the shadow turns on or off at the key. The keys show on the timeline,
  where they move and delete like other keys. The **World** has its own keys (ambient color and
  strength) in the Light tab.
- Exported to glTF and GLB (`KHR_lights_punctual`, read by Unity, Godot, Three.js and Sketchfab).
  Saved with the model.
- **Render background** (View tab > Output): **Transparent**, a **Color**, a **Linear** or **Radial**
  gradient of two colors, or a preset: Studio White, Studio Gray, Dark Infinity, Showcase Spotlight,
  Warm Paper, Sky, Sunset, Night, Green Screen, Blue Screen and Black. It is used by pictures, videos
  and turntables; fog leaves it as it is.

## 12. Import and export

- The model is saved in the `.ase3d` file with the sprite. The program opens `.ase3d` files from
  the file manager (double click or **Open with**): the installer, the Linux package and the
  Android app register the type, and the program registers it again at start-up.
- Renders become regular sprites, which can be exported in any format of the editor (PNG, GIF,
  sprite sheets...).
- **File > Import 3D Model...**: glTF 2.0 (`.gltf`, `.glb`), FBX (binary and text), COLLADA
  (`.dae`), Wavefront OBJ (with its `.mtl`), STL and PLY. Every mesh becomes an object with its
  name; the node transforms are applied, vertices at the same place are joined, Z-up files turn
  Y-up and too big or too small models are scaled to fit.
- **Materials and textures**: every material of the file comes with its faces and settings (glTF:
  base color, alpha mode and cutoff, double sided, metallic, roughness, emission, normal map,
  unlit, sampler filter and wrap; OBJ/MTL: Kd, d, Ke, Pm, Pr, map_Kd, map_Bump, map_Ke; FBX and
  DAE: diffuse, opacity, emission, their textures). **Each texture goes into its material's own
  texture sprite** (files next to the model or embedded, each image once); normal and emission
  maps come as layers. A material without a texture gets a sprite filled with its color, so it can
  be painted. A model without materials uses the default material (gray); imported **into a file
  that already has a model**, its faces get a material and a texture sprite of their own (named
  after the file).
- **Skeletons and animations** (glTF / GLB and FBX): the joints become bones (hierarchy, heads,
  tails and connected bones; "_end" joints only set where a bone ends), the skin weights go to
  the vertices, and every animation (glTF animation, FBX animation stack) becomes an **action**
  with keyframes (only the frames a straight line does not already give). The sprite gets one
  frame per frame of the longest action, at the file's frame rate (cels linked).
- **Damaged or invalid files** are refused with a message saying why: the import never reads past
  the end of the file, never asks for giant memory and never freezes on a broken hierarchy.
- **Files with only a skeleton** (no mesh) import too: the bones and their actions, ready for
  new meshes (**Ctrl+P > With Automatic Weights** or **Weight Paint > Automatic Weights**).
- **File > Import 3D Model into This File...** (Ctrl+Alt+M) imports into the file in focus: a
  file with a 3D model gets the new objects and materials (as below); a file without one keeps its
  sprite and the imported model becomes its model. The textures go into the materials' own
  texture sprites (the canvas does not change).
- **Shift+A > Import Model...** in the 3D view adds the objects of a file to the open model,
  with its bones (after the model's own), weights and actions: an action with the same name
  gets the new keys, the others are added; the sprite gets the frames the actions need.
- **File > Export 3D Model...** (also **Shift+A > Export Model...**): glTF / GLB, FBX (binary
  7.4), DAE, OBJ, STL and PLY, with the options:
  - **Only the selected objects**; scripts also take `noObjects` (the armature alone, without any
    mesh: glTF, GLB and FBX) and `armature: 0` (the meshes alone, without bones or skinning);
  - **Bones and animations** (glTF, GLB and FBX): the armature as a skin, and every action baked
    frame by frame at the sprite's frame rate;
  - **Texture and materials**: every material with its settings (glTF: PBR values, alpha mode,
    double sided, emission and its strength, normal map, unlit, Nearest/Linear sampler and wrap;
    OBJ: the `.mtl` with Kd, d, Ke, Pm, Pr and the maps; FBX and DAE: colors, opacity, emission and
    the textures). Each texture sprite becomes one image (its size): embedded in glTF / GLB / FBX,
    written as a PNG next to OBJ, DAE and FBX. Faces without a material get the default material's
    gray.
- Scripts: `command.ImportModel3D({filename, into})` and
  `command.ExportModel3D({filename, selected, noObjects, armature, animation, materials})`.

## 13. Scripts and automation

- JavaScript scripts (**Scripts** menu), with a developer console. **Scripts > Import Script**
  copies a `.js` file into your scripts folder; **Open Folder** opens it (on Android it tells
  where it is: a folder the device shows over USB).
- 3D view commands for scripts and keyboard shortcuts:

  | Command | What it does |
  |---|---|
  | `NewModel3D` | Creates a sprite with a 3D model |
  | `Model3DView` | Opens the 3D view of the active sprite |
  | `Model3DUVView` | Opens or closes UV Editing |
  | `Model3DOutliner` | Opens or closes the Outliner |
  | `Model3DCameraPreview` | Opens or closes the Camera Preview |
  | `Model3DAction` | Runs a 3D view action by its id (parameter `action`, e.g. `add:Camera`, `side:cam.view`, `side:cam.renderImage`; `uvlayer:<name>` picks the layer UV Editing shows, `uvlayer:` all of them; `uvmode:paint` / `uvmode:uv` its mode) |
  | `Model3DRun` | Runs text commands on the active 3D model (parameter `do`): `info`, `actions`, `run`, `key`, `select`, `set`, `click`, `screenshot`, `export`... Each prints a line of JSON |

- `app.selectTool(id)` makes a tool of the tool bar active (`"pencil"`, `"line"`,
  `"paint_bucket"`...) and `app.mouse(kind, x, y, button)` sends a mouse event (`"move"`,
  `"down"`, `"up"`) as if it came from the window, for tests of the interface without a screen.
- An example MCP server (`data/scripts/mcp-server.js`) to drive the program from an assistant;
  its `model3d` tool runs the `Model3DRun` commands and returns their JSON.
- For AI agents and scripts on the command line: `--model3d "<commands>"` runs the same commands
  on the last model opened, also without a window (`--batch`). See [AI-AGENTS.md](AI-AGENTS.md).

## 14. Main shortcuts

| Shortcut | Action |
|---|---|
| Ctrl+Shift+M | Open the 3D view |
| Ctrl+Alt+M | Import a 3D model into the file in focus |
| Tab | Object Mode / Edit Mode |
| Ctrl+Tab | Pose Mode |
| G / R / S | Move / rotate / scale |
| X / Y / Z | Lock an axis (during G/R/S) |
| E | Extrude |
| U | Auto UV |
| Shift+N | Flip normals |
| Alt+Shift+N | Recalculate normals outside |
| P | Separate |
| Ctrl+R | Loop Cut |
| Alt+E | Extrude menu |
| I | Inset Faces |
| Ctrl+B / Ctrl+Shift+B | Bevel edges / vertices |
| K | Knife |
| G G / Shift+V | Edge Slide / Vertex Slide |
| Alt+S | Shrink/Fatten |
| V / Alt+V | Rip / Rip Fill |
| F | Fill |
| Shift+D | Duplicate |
| Ctrl+J | Join |
| X / Delete | Delete |
| Shift+A | Add (primitives, camera, bones) |
| Ctrl+P / Alt+P | Parent menu / clear parent |
| Ctrl+G (Edit Mode) | Bone weights of the selected vertices |
| Alt+N / Alt+Shift+C | New frame / remove frame |
| A / Alt+A | Select all / none |
| Alt+click / Ctrl+Alt+click | Edge (or face) loop / edge ring; Shift adds or removes |
| Ctrl + other letters | The program's (Ctrl+S saves, Ctrl+O opens...): S, G, R... do not take them |
| L | Select linked (Edit Mode); all the armature's bones (Pose Mode, Bone Edit, selected armature) |
| H / Shift+H / Alt+H | Hide / hide the others / show all |
| Z | X-ray |
| T | Cycle the gizmo |
| N | Sidebar |
| I / Alt+I | Insert / delete keyframe |
| Ctrl+C / Ctrl+V (timeline) | Copy / paste keyframes |
| Delete or X / Ctrl+A (over the timeline) | Delete / select keyframes |
| Space | Play the animation |
| Numpad 0 | Camera View |
| Ctrl+Numpad 0 | Active camera |
| Ctrl+Alt+Numpad 0 | Align the camera to the view |
| Ctrl+B / Ctrl+Alt+B | Render Region / clear the region |
| 1 / 3 / 7 (Ctrl inverts) | Front / right / top |
| 5 | Perspective / orthographic |
| Home or period | Frame the selection |
| Shift+C | 3D cursor to the origin |

## 15. Brush Manager

A library of texture brushes (dithers, patterns, tiles) in a tab: **View > Brush Manager**. It opens
beside the sprite, and the sprite stays the active document, so you keep painting while it is open.

- **Library**: the bundled dithers and your own brushes, as PNG files named
  `NN_Name #tag1 #tag2.png` (your brushes go to `brushes/` in the settings folder). Search by name
  or tag and filter by tag.
- **Thumbnail grid**: click a brush to use it (gold frame); click it again to go back to the normal
  brush. The number of each brush is in the corner.
- **Seamless texture**: the brush paints its tile lined up with the canvas origin (0, 0), so strokes
  of any size and in any place join without seams. Works with the pencil, the shapes and the bucket.
- **Tip**: size 1 to 64 (- / + buttons, or + and - with the tab focused), square or round.
- **Color**: *Auto color* paints one-color brushes (dithers) with the main color and keeps the
  colors of the others; *Original* always keeps them; *Main color* always recolors.
- **Quick buttons**: R rotates 90°, H and V flip, E picks the eraser, B the pencil with the brush,
  X goes back to the normal brush.
- **Dynamics**: texture zoom 1x, 2x or 3x; **jitter** gives a random rotation and/or flip after each
  stroke; Reset clears rotation, flips and zoom.
- **Tiling preview**: the texture repeated as it paints, with the tile edges.
- **Library tools**: new brush **from the selection** (name and tags), **slice a tileset** into
  brushes (tile size, border, spacing, offset; empty tiles are skipped; tag `#tileset`), import an
  image, remove one of your brushes, open your brush folder and reload.
- **On 3D models**: the same brushes paint the model's texture in the 3D view (see section 7).
- The settings are kept between sessions; the interface follows the program's language (section 16).

## 16. Languages

The interface, the 3D editor included, is in **English, Arabic, Chinese, French, German, Hindi,
Indonesian, Italian, Japanese, Korean, Polish, Portuguese, Russian and Spanish**. Choose the
language in **Edit > Preferences > General > Language** and restart the program.

- **The whole 3D editor is translated**: header menus, mode and shading names, sidebar tabs,
  fields, buttons and tooltips, the status bar and the messages, the timeline, the Outliner, the
  UV and camera tabs, the import and export dialogs, and the names of the steps in Undo.
- The names you give to things (objects, bones, cameras, tracks, expressions, layers) are kept as
  you wrote them.
- Long help texts are wrapped again for the width of the new language.
- **Arabic** is drawn right to left, with the joined letter forms; Latin words, numbers and
  shortcuts inside it stay left to right. **Hindi** puts the short i sign (ि) in its place.
- Screen resolution names (Full HD 1080p, 4K UHD...) and some technical terms (UV, IK, glTF,
  B-Bone) stay as they are in every language.
- The language files are `data/languages/<code>.json`: each one maps an English text to its
  translation. A text missing from a file is shown in English.

## 17. Quality and tests

- Automatic tests cover the 3D core (editor, animation, mesh, modeling, import / export, file
  format, rendering), the whole program without a screen (menus, panels, files, brushes) and the
  inherited base libraries (images, sprites, palettes, rendering, colors, files, text).
- The color selector's **V** (value) now uses the HSV scale from 0 to 100 in the sliders, the
  color wheel, the spectrum and the palette editor (it used to receive the brightness from 0 to 255).

## 18. Android tablets (experimental)

The same program runs on Android 8.0 or newer tablets (64-bit ARM). Install and build details are
in [INSTALL.md](INSTALL.md#android-experimental) and [android/README.md](../android/README.md).

- **Touch:** one finger taps and clicks; a long press is a right click; two fingers pinch to zoom
  and slide to scroll the canvas or turn the 3D view; three fingers slide to move (pan) the 3D
  view; a quick two-finger tap undoes and a three-finger tap redoes.
- **Stylus:** draws with pressure and shows the brush while it hovers; the eraser end erases; with
  the side button held it makes a right click. In a move, rotate, scale, Extrude or mesh tool, the
  stylus changes the mesh only while it touches, and lifting it confirms.
- **Palm rejection:** once the stylus has been used, a lone finger no longer draws. A contact larger
  than a finger, a contact that Android marks as a palm, and fingers that touch while the stylus is
  near the screen (and up to 0.6 s after) are ignored.
- **Key bar** on the right edge: Shift, Ctrl and Alt stay held until tapped again; Esc, Tab, Del,
  undo, redo and the on-screen keyboard. The arrow at its top folds it.
- **Files:** open, save, import and export use the Android file picker (any folder, Google Drive
  and other providers). **File > Share** sends the file through the Android share sheet.
- **MP4 video (H.264)** of Render Animation through Android's own encoder (MediaCodec).
- **Full screen:** the system bars stay hidden; swipe from the edge to show them.
- Limits: an export that writes extra files next to the chosen one (the PNG texture of FBX, OBJ or
  DAE) keeps those files in the app's folder only (use GLB); script `fetch()` cannot reach https.

## Credits and inspiration

- Inspired by the features of the [Aseprite Model Maker](https://puszke.itch.io/asepritemodelmaker)
  plugin, created by **Puck** ([X: @puck_psx](https://x.com/puck_psx) ·
  [itch.io: puszke](https://itch.io/profile/puszke)).
- Inspired by [Blender](https://www.blender.org): modes, shortcuts, panels and the 3D workflow.
- The Brush Manager comes from the **SD - Brush Manager** plugin.
- Based on [LibreSprite](https://github.com/LibreSprite/LibreSprite) (GPLv2).
