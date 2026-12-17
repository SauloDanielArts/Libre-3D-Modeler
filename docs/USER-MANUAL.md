# Libre 3D Modeler user manual

**English** | [Português](MANUAL-DO-USUARIO.md)

This manual (version 1.0) teaches the 3D editor of Libre 3D Modeler: modeling, painting the texture with the
pixel-art tools, animating and rendering low-poly models without leaving the program. The full
list of features and shortcuts is in [FEATURES.md](FEATURES.md).

On macOS, use **Cmd** where this manual says **Ctrl**.

---

## Contents

1. [Getting started](#1-getting-started)
2. [The 3D view](#2-the-3d-view)
3. [Moving around](#3-moving-around)
   - [On an Android tablet](#on-an-android-tablet)
4. [Objects and modeling](#4-objects-and-modeling)
5. [UVs and painting](#5-uvs-and-painting)
6. [Sidebar (N) and Outliner](#6-sidebar-n-and-outliner)
7. [Animation](#7-animation)
   - [Concepts](#71-concepts)
   - [Tutorial: animate an object](#72-tutorial-animate-an-object)
   - [Timeline](#73-timeline)
   - [Working with keyframes on the timeline](#74-working-with-keyframes-on-the-timeline)
   - [Frames and textures](#75-frames-and-textures)
   - [Graph Editor](#76-graph-editor)
   - [Hierarchy (parent and child)](#77-hierarchy-parent-and-child)
   - [Tutorial: skeleton (bones)](#78-tutorial-skeleton-bones)
   - [Weights and IK](#79-weights-and-ik)
   - [Tracks](#710-tracks)
8. [PS1 / N64-style faces (expressions)](#8-ps1--n64-style-faces-expressions)
9. [Cameras and rendering](#9-cameras-and-rendering)
10. [Shortcuts](#10-shortcuts)
11. [Common problems](#11-common-problems)

---

## 1. Getting started

**Opening the program**

- **Windows**: open the program's folder and double-click **Libre3DModeler.exe**. The `app`
  folder holds the program, its libraries and data: keep it next to the launcher.
- **Linux**: run **Libre3DModeler** in the program's folder (the program and its data are in
  `app/`). The `app/libre3dmodeler.desktop` file puts the program in the system menu.

**Choosing the language**

- **Edit > Preferences > General > Language**, then restart the program. There are 14 languages
  (English, Arabic, Chinese, French, German, Hindi, Indonesian, Italian, Japanese, Korean,
  Polish, Portuguese, Russian and Spanish), and the 3D editor follows the chosen one. This manual
  uses the English names of menus and buttons.

**Making a model**

- **File > New 3D Model** makes a sprite with a 128 x 128 texture and a cube.
- **View > 3D View** (Ctrl+Shift+M) opens the 3D view of any sprite; a sprite with no model gets
  a cube.

The 3D model lives inside the sprite: the sprite's image is the texture, and the `.ase3d` file
saves both. Every change to the model can be undone (Ctrl+Z) and redone like any drawing change.

---

## 2. The 3D view

The 3D view opens in a tab next to the sprite editor.

| Where | What |
|---|---|
| Top bar | **Mode** menu (Object, Edit, Pose...), vertex / edge / face selection, **Add**, the mode's menus, **UV Editing**, transform orientation, snapping, grid size, mirror and shading |
| Left | **Gizmo** buttons: move, rotate, scale or all (T cycles) |
| Top right corner | **Navigation gizmo**: click an axis to look along it |
| Right | **Sidebar** (N), with the Item, Tool, View, Anim, Rig and Face tabs |
| Bottom | The animation **timeline** |
| Window footer | **Status bar**: the actions' messages and the view's state (mode, frame, selection) |

Resting the mouse on a button shows a tip with its name, shortcut and what it does.

Axis colors, as in Blender: **X red**, **Y green**, **Z blue** (up).

**The reference floor** is always at the origin (0, 0, 0). By default it is a grid of lines, with
the X axis in red and Y in green. For a checkerboard instead, use the shading menu (*Floor:
Checkerboard*) or *Checkerboard Floor* in the View tab.

**Shading**: *Solid* (lit), *Flat* (texture only) and *Wireframe*; **Z** turns on X-ray (see and
select through the model).

**Face Orientation** (shading menu or the View tab) paints the front of every face blue and the back
red. A closed model should look all blue from outside; red shows a face turned the wrong way.

---

## 3. Moving around

| Action | How |
|---|---|
| Orbit | Middle mouse button |
| Pan | Shift + middle button |
| Zoom | Mouse wheel |
| Front / right / top | 1 / 3 / 7 (Ctrl: back / left / bottom) |
| Perspective / orthographic | 5 |
| Frame the selection | Home or period |
| Place the 3D cursor | Shift + right button (Shift+C sends it back to the origin) |

The 3D cursor is where new shapes, bones and cameras appear.

### On an Android tablet

The experimental Android version ([INSTALL.md](INSTALL.md#android-experimental)) works by touch:

| Action | How |
|---|---|
| Click / select | Tap with one finger |
| Right click (menus) | Long press, or the stylus with its side button held |
| Orbit (3D view) / scroll (canvas) | Slide two fingers |
| Zoom | Pinch with two fingers |
| Pan (3D view) | Slide three fingers |
| Undo / redo | Quick tap with two / three fingers, or ↶ / ↷ on the key bar |
| Draw and paint | The stylus, with pressure; its eraser end erases |
| Move, rotate, scale, Extrude and the mesh tools | With the stylus: touch and drag; lift to confirm (a hovering stylus moves nothing) |
| Shift, Ctrl, Alt, Esc, Tab, Del | The key bar on the right edge (Shift, Ctrl and Alt stay held until tapped again) |
| On-screen keyboard | ⌨ on the key bar |

Once the stylus has been used, a lone finger no longer draws, and the hand resting on the screen
is ignored (palm rejection). Files are opened and saved through the Android file picker, and
**File > Share** sends the file to other apps.

---

## 4. Objects and modeling

**Modes**: **Object Mode** works with whole objects; **Edit Mode** (Tab) with vertices, edges and
faces.

**Selecting**: a click selects, Shift + click adds or removes, dragging on empty space makes a
box. **A** selects all, **Alt+A** none, **L** what is linked to what is under the mouse.

**Adding shapes**: **Shift+A** opens the Add menu (cube, plane, wall, pyramid, cylinder, cone,
prism, sphere, camera and bone). The number of sides of round shapes is in the Tool tab.

**Transforming**:

1. **G** moves, **R** rotates, **S** scales.
2. While moving, **X / Y / Z** lock an axis and Shift + axis locks a plane.
3. A click or Enter confirms; the right button or Esc cancels.

When a 3D model panel opens, the selection tool and the Move gizmo are active.
The gizmo does the same with the mouse. The **orientation** (Global, Local, Normal, Gimbal, View,
Cursor, Parent) decides where the axes point (Local follows the object's own axes, which turn
when you rotate the object; on a bone, Local's **Z points along the bone, from the head to the
thin tip**); the **pivot** (selection, origin or 3D cursor) is
the center of rotations. **Snapping** (magnet) holds moves to the grid; Ctrl inverts it while
you move.

**Modeling in Edit Mode**:

| Key | Action |
|---|---|
| E | Extrude |
| Ctrl+R | Loop Cut, with sliding |
| F | Fill (make a face) |
| X / Delete | Delete |
| Shift+D | Duplicate |
| Ctrl+J / P | Join objects / separate the selection |
| Shift+N | Flip normals |
| Alt+Shift+N | Recalculate normals outside (Mesh menu also has *Inside*) |
| Alt+E | Extrude menu: region, along normals, individual faces, edges, vertices |
| I | Inset Faces (I again: each face on its own) |
| Ctrl+B / Ctrl+Shift+B | Bevel edges / vertices (wheel or +/-: segments) |
| K | Knife: click points, Enter cuts, Z cuts through, Backspace removes a point |
| G G / Shift+V | Edge Slide / Vertex Slide |
| Alt+S | Shrink/Fatten |
| V / Alt+V | Rip / Rip Fill |
| H / Shift+H / Alt+H | Hide what the selection touches / hide the rest / show again |

In Edit Mode every tool also has a **button** in the column at the left of the view, under the
gizmo buttons (move / rotate / scale): rest the mouse on one to see its name and shortcut, click it to start the tool.

The tools that follow the mouse (Inset, Bevel, Smooth, slides, Shrink/Fatten, the extrude
variants) end with a click or Enter; a right click or Esc puts the mesh back. The Mesh menu also
has **Smooth Vertices** and **Poly Build**: with Poly Build on, Ctrl+click near a border edge makes
a new face to the mouse, Ctrl+click on a vertex fills a triangle to it, Shift+click deletes a face
and Esc turns it off. Hidden faces stay hidden when the file is saved; Object Mode shows them.

The **mirror** (top bar or Tool tab) repeats edits on the other side of the X or Y axis.

---

## 5. UVs and painting

The **UVs** say which part of the texture each face shows.

- **U** unwraps the whole model automatically. The UV menu also unwraps the selection and
  projects from the view.
- **UV Editing** (bar button) opens the UVs in a panel at the right, over the texture of the
  **active material** (its own texture sprite, at its size): select faces or corners and move UVs
  by whole pixels. Without a material (the default material, gray) there is no texture behind
  the UVs. Paint shows right away, while you draw, both in the panel and on the model.
- The **Mode** button at the top switches the panel between **UV** (select and move UVs; the
  painting tools change nothing there) and **Paint**. In Paint the active material's texture
  sprite opens in the same 2D editor as the sprite tab, with the UVs drawn over it: use any tool
  of the tool bar exactly as you would on a sprite (pencil, line, rectangle, bucket, selection,
  move, text...), with their shortcuts once you click the panel. The 3D view shows each stroke as
  you draw. A layer with the eye off is hidden there and not painted. Selecting an object makes
  its material the active one, so the panel shows that material's sprite. Without an active
  material the panel asks you to assign one.

**Pixel density: the same pixel size on the whole model.** In the **Tool** tab, the **Pixel
Density** panel says how big a pixel is on the model:

1. Pick a **Preset** (Chunky 8, Standard 16, Fine 32, Detailed 64 pixels per unit) or type
   **Pixels per Unit**. New shapes, extrusions and unwraps use it, and it is saved in the file.
2. **Needed** tells, for each material, the texture size it needs at that density (**Default
   Material** is for the faces without one: only their UVs are laid out).
3. Press **Fit Texture and Unwrap**: each material's texture sprite grows to that size (never
   shrinks) and every face lies flat with its true shape, pixels square everywhere, the world's
   up pointing up. Or press **Pixel Art Unwrap** to unwrap only the selection in the textures you
   have.
4. To try another pixel size on a painted model, change the density and unwrap again: the
   painting goes along to the new UVs (it is scaled), in every frame. **Ctrl+Z** brings back the
   one you had.
5. On a model made elsewhere, **UVs Now** shows the density its UVs have; **Use the Density of
   the UVs** takes it, so new parts get the same pixel size.
6. Faces that should look the same (both sides of a crate) can share their pixels: select them in
   Edit Mode and use **UV > Stack UVs**. Neighbouring faces that should be painted as one picture
   (around a corner) become one island with **UV > Keep UVs Together (Join)**. Both stay through
   every Pixel Art Unwrap; **Unstack UVs** and **Release Joined Faces** undo them, **Select Linked
   UV Faces** finds the rest of a group, and the Pixel Density panel lists every group.
7. A thin line of another color along the edges of the faces is a seam: the texture ends right at
   the edge of the UVs. Under **Texture Edges**, **Dilate Whole Texture** spreads the colors of
   the art into the empty texels around it (on a new layer, the art stays as it is), or **Dilate
   Selected Layer** does it on the layer selected in the material's sprite. **Fill Bleed** makes
   the paint bucket go a few texels past the faces it fills.

**Painting on the model**: pick one of the program's tools and use it in the 3D view. Only faces
**with a material** take paint (each paints its material's texture sprite); the faces without one
use the default material, a fixed gray that is never painted, and a message asks you to assign a
material first. For the same reason no layer can be added to the model's own sprite in the
timeline: add layers in a material's sprite.

- The pencil and the other painting tools paint; the eraser erases.
- The bucket fills the area of the same color inside the face's UVs (or the selected faces).
- The eyedropper picks the color; with the right button, the background color.
- Painting uses the active brush, colors, layer and frame. The brush outline is drawn on the
  surface, at the size it will paint.
- Only the **selected object** takes paint, and it keeps its dotted outline while you paint. To paint
  another one, select it first (with nothing selected, the first stroke picks the object).
- With the **mirror** on, its planes are shown while painting too.
- You can paint in **Pose Mode** too, on the posed model.
- The texture brushes of the **Brush Manager** (View > Brush Manager) paint the model as well.

### Materials (the Material tab)

A **material** says how a group of faces looks: its color, its texture and a few settings the
game engines (Unity, Godot, any glTF viewer) understand. **Each material has its own texture
sprite**, kept inside the model's file, with its own size, layers and frames. The layers of the
model's sprite are not textures. Faces without a material use the **default material**: a fixed
neutral gray, only to see the shape, that cannot be edited or painted. Its sprite stays in memory
as the 3D view's editor: a new or imported model has no 2D tab for it, only the 3D tab.

1. Open the sidebar (**N**) and the **Material** tab.
2. In Edit Mode select some faces (or, in Object Mode, the objects) and press **New Material**:
   the faces without a material get it at once, and the material gets its own texture sprite,
   filled with its base color, as big as the model's sprite (one undo step).
3. Paint the faces (in the 3D view or in UV Editing, Paint mode): the paint goes to the
   material's texture sprite.

Other useful settings:

- **Base Color** multiplies the texture (white keeps it as painted); **Base Color from
  Foreground** takes the color bar's color.
- **Blend Mode**: **Alpha Clip** for cut-outs (leaves, fences, hair; pixels under the threshold
  become holes) or **Alpha Blend** for glass and water. New materials start in **Alpha Blend**:
  erase pixels of the texture and the model shows a hole there; half transparent pixels let what
  is behind show through.
- **Backface Culling** hides the back of the faces; **Unlit** shows the texture without shading,
  ideal for pixel art.
- **Texture Filter**: keep **Nearest** for sharp pixels in the engines.
- **Metallic**, **Roughness**, **Normal Map** and **Emission** go to the engines on export.
- **Assign** gives the active material to the selection; **Select** / **Deselect** pick its faces;
  **Remove Material from Selection** gives the faces back to the default material; **Remove
  Unused** deletes the materials no face uses (and their texture sprites).
- **Duplicate Material** makes a copy with a copy of its texture sprite.

**The list.** Each material is a row: a thumbnail of its texture, its name (an orange dot when
the selection uses it), how many faces use it and on which objects, and its art frames. The
active material is highlighted; clicking a row makes it active, and UV Editing shows its
texture.

**Giving each mesh its material.**

- A whole object: in **Object Mode** select the object(s), click the material in the list and
  press **Assign to Objects** (every face of the selected objects gets it).
- Part of a mesh: press **Tab** (Edit Mode), select the faces (face selection, **3**), click the
  material and press **Assign**. **Select** shows which faces have it.
- **New Material** with faces or objects selected gives the new material to those that have none.

**Art Timeline: each material with its own art frames.** The frames of the sprite can be used as
art: frame 1 a face, frame 2 another one, and so on. Each material chooses which frame of its
texture sprite it shows, along the animation. The 3D animation has its own frame count, saved in
the model; picking a frame in the sprite's 2D timeline records it here as an art key. Turn
**Key Sprite Frames** off in the Material tab if you don't want that:

1. Click the material in the list and go to the **Art Timeline** panel.
2. Go to a frame of the animation and set **Art Frame** (or press **Key Art Frame**, **I**): a key
   is made there. The material's keys show in the timeline while the Material tab is open.
3. Go to another frame and set another art frame. The material keeps an art frame until its next
   key, so a face can blink, talk or change clothes while another material stays the same.
4. **Delete Art Key** (**Alt+I**) deletes the key at this frame; **Follow the Timeline** deletes them
   all, and the material shows the frame the animation is at again (as a material without keys).

Each action has its own art keys. Painting a face paints the art frame its material shows now.

**Texture Sprite: the material's own sprite.** Every material's texture is a sprite of its own,
with its own size, layers and frames, kept inside the model's file:

1. **New Material** makes it, filled with the material's color.
2. Press **Edit Texture Sprite**: the sprite opens in a tab of its own, with its own timeline.
   Draw with any 2D tool, add layers and frames. The 3D view shows the changes.
3. Close the tab when you like: the changes stay in the model. **Save** (in either tab) saves the
   model with its texture sprites.
4. The sprite's frames loop along the animation; the material's **Art Timeline** keys pick one
   frame of the sprite instead.
5. Painting the material's faces in the 3D view paints its sprite (Ctrl+Z undoes it in the 3D view;
   while its tab is open, in its tab). Deleting the material takes its sprite out of the file.
6. UV Editing in **Paint** mode shows the active material's own sprite: paint it there with the 2D
   tools, over its UVs. Click on it first: the timeline and the layers then show the material's
   sprite, so **New Layer** adds a layer to the material and the tools paint the active one. Click
   on the 3D view to go back to the model. **Fit Texture and Unwrap** grows the material's own sprite when it is too
   small for the density. Select an area there and press **Delete** to erase its pixels (they
   become transparent: a hole on the model).
7. Painting in the 3D view goes to the **layer and frame selected** in the material's sprite, so
   keep it open (UV Editing's Paint mode or **Edit Texture Sprite**) and pick them first. Layers
   stack as in its timeline: move a new layer up or down there to put it over or under the rest.
8. To show a layer only part of the animation (a blink, a scar), go to the frame in the 3D
   timeline and click the layer's eye in the material's sprite: it is keyed there. The eyes follow
   the keys as the frame changes, and renders use them. **Clear Layer Keys** (Material tab) drops
   them.

---

## 6. Sidebar (N) and Outliner

**N** shows or hides the sidebar. The ▸ button below the tabs folds it into a thin handle.

| Tab | For |
|---|---|
| Item | The object's name, location, rotation, scale and size (or the selected camera's) |
| Tool | Mode, selection, gizmo, pivot, orientation, snapping, grid, mirror, shape sides, pixel density |
| View | Projection, lens, 3D cursor, shading, floor, camera, render output and panels |
| Anim | Animation mode, frame, frame rate, keyframes, tracks and the object's parent |
| Rig | Bones: display, IK, weights |
| Face | PS1-style expressions and visibility |
| Material | Materials: faces, color, texture sprites, alpha, emission and engine settings ([5](#materials-the-material-tab)) |

In number fields, drag to change the value or click to type it. The ◂ ▸ arrows of choice fields
step through the options.

The **Outliner** (View > 3D Outliner) shows the scene as a tree: select, rename (F2), hide (eye),
drag an item onto another to parent it. The objects parented to the armature show inside it,
after its bones.

---

## 7. Animation

### 7.1 Concepts

- **Frames**: the sprite's frames are the animation's frames. Each one's duration comes from the
  sprite.
- **Keyframe**: keeps the location, rotation and scale of an object or bone at a frame. Between
  two keyframes the program works out the motion.
- **Rest pose**: the model as you modeled it. The animation is kept apart and never changes it.
- **No bones needed**: any object can be animated. Bones are for bending the mesh.

| Mode | How to enter | For |
|---|---|---|
| Pose Mode | Ctrl+Tab or the mode menu | Posing objects and bones and making keyframes |
| Bone Edit | Mode menu | Making and editing the skeleton |
| Weight Paint | Mode menu | Painting how much each bone moves the mesh |

**Tab** goes back to Edit Mode, and the mode menu to any mode.

### 7.2 Tutorial: animate an object

Example: a box that goes up and down.

1. Select the box in Object Mode.
2. Make frames: **Alt+N** (or the timeline's *New Frame* button) adds a frame after the current
   one. Make about 12.
3. At frame 1, press **I**: a keyframe shows as a diamond on the timeline.
4. Click frame 7 on the timeline, press **G**, then **Z**, move and click.
5. Press **I** again.
6. At frame 12, bring the box back down and press **I**.
7. **Space** (or ▶) plays the animation; the button becomes ❚❚ (pause) while it plays.

Tips:

- Changes without **I** are temporary and go away when you change frames.
- With **Auto Keying** on (red dot on the timeline), moving, rotating or scaling records the
  keyframe. Finishing a paint stroke also records the painted object's keyframe.
- **Alt+I** deletes the keyframes at the current frame.

### 7.3 Timeline

Buttons, left to right (rest the mouse on them for the tip):

| Button | Action |
|---|---|
| ▾ | Fold the timeline |
| ⏮ ◀ ▶ ▶ ⏭ | First, previous, play / pause (Space), next, last frame |
| ◆ | Insert Keyframe (I) |
| Crossed ◆ | Delete Keyframe (Alt+I) |
| ● | Auto Keying |
| New Frame / Remove Frame | A new frame after the current one (Alt+N) / remove the current one (Alt+Shift+C) |
| Frame | The current frame: click to type it |
| fps | The **frame rate** (12 fps by default): a menu of common values or your own |
| Track and Graph | The active track and the Graph Editor |

Frames have a fixed width and start at the left; the mouse wheel over the timeline scrolls it
when there are many frames. In the animation modes, **←/→** change frames (Shift: first / last)
and **↑/↓** jump to the next / previous keyframe.

The diamonds show the keyframes of what is selected (of everything, if nothing is), expressions
and visibility included.

### 7.4 Working with keyframes on the timeline

| Action | How |
|---|---|
| Select the keyframes of a frame | Click its diamond (it turns orange) |
| Add to or remove from the selection | Shift + click a diamond |
| Select all | Ctrl+A with the mouse over the timeline |
| Move | Drag a selected diamond: all the selected ones move together |
| Copy | **Ctrl+C** (with nothing selected, those of the current frame) |
| Paste | Go to the target frame and press **Ctrl+V**: the first copied keyframe goes to the current frame and the others keep their spacing |
| Delete | **Delete** or **X** with the mouse over the timeline (nothing selected: those of the current frame) |
| Menu | Right click on the frames: Copy, Paste Here, Delete, Select All, Deselect |

Moving, pasting and deleting apply to every row shown: objects, bones, IK, expressions and
visibility. Each action is one undo step.

### 7.5 Frames and textures

- **New Frame** copies the current frame's duration and **links** (Link Cels) the new frame's
  textures to the ones before: the texture is not duplicated.
- **Remove Frame** deletes the current frame. The keyframes after it move along, in both cases.
- **Link Repeated Textures** (Anim tab) links the frames whose texture equals the one before or
  is empty, to save memory.
- With **Auto Keying** on, painting a frame whose texture is linked to others gives it **its own
  copy**: only that frame changes.
- The **frame rate** (fps) changes the duration of all the sprite's frames.

### 7.6 Graph Editor

The **Graph** button opens the curves (location, rotation and scale) of the active object or
bone above the timeline. Drag a point to change its value and frame. **T** changes the
interpolation: **Constant** (jumps, good for pixel art), **Linear** or **Bezier** (eases in and
out).

### 7.7 Hierarchy (parent and child)

A child follows its parent. Select the children and, last, the parent (the active item), and
press **Ctrl+P**:

- **Object**: the objects become children of the active object.
- **Bone**: the objects are attached to the active bone.
- **Armature Deform: With Automatic Weights**: the meshes bend with the bones.
- **With Empty Groups**: the same, with no weights, to paint them in Weight Paint.
- In Bone Edit: **Connected** (the head goes to the parent's tail) or **Keep Offset**.

A child's location, rotation and scale are **relative to its parent**, as in Blender:

- moving, rotating or scaling the parent in Object Mode (G / R / S, the gizmo or the Item tab)
  takes its children, and their children, with it;
- the **Item** tab of a child shows its **Parent** and its **Location (from parent)**: the
  distance from the parent's centre along the parent's axes. Its **Rotation** and **Scale** turn
  and stretch it along the parent's axes;
- in Pose Mode a child's keys are in its parent's space, so they follow the parent's animation.

**A mesh and its armature, as in Blender**: in Object Mode click the mesh, **Shift+click** a bone
of the armature (the armature is selected last) and press **Ctrl+P**:

- **Armature Deform: With Automatic Weights**: the mesh bends with the bones (the usual choice).
- **With Empty Groups**: linked with no weights. For rigid parts (robots, armor), go to Edit Mode,
  select the vertices of a part, press **Ctrl+G > Assign to Bone (100%)** and pick the bone.
- **Bone**: the mesh follows the active bone whole, without bending (swords, accessories).
- **Object**: the mesh follows the armature without bending.

After any of them, moving, rotating or scaling the armature in Object Mode carries the mesh.

**Alt+P** clears the parent.

### 7.8 Tutorial: skeleton (bones)

Example: an arm that bends.

1. Put the 3D cursor at the shoulder (Shift + right button).
2. Press **Shift+A > Armature**: Bone Edit opens with a bone at the cursor (**Shift+A > Bone**
   adds a bone connected to the tail of the active one).
3. Click the bone's tail and press **G** to take it to the elbow.
4. **E** extrudes a connected bone: take it to the wrist and click.
5. Go back to Object Mode, select the mesh and press **Ctrl+P > Armature Deform: With Automatic
   Weights** (or **Automatic Weights** in the Rig tab).
6. **Ctrl+Tab** (Pose Mode): click the second bone, **R** to rotate and **I** to record.
7. Change frames, rotate again and **I**.

In Bone Edit, **G / R / S** move, rotate and scale the joints, **E** extrudes and **X** deletes.
The Rig tab changes how bones are drawn (Octahedral, Stick, B-Bone, Envelope, Wire), shows names
and turns on wireframe.

### 7.9 Weights and IK

- **Weight Paint**: faces show the active bone's weight, from blue (0) to red (1). Paint with
  the brush; Shift subtracts. At the top of the Rig tab: the *Weight* and *Radius* sliders (drag along the
  bar; *Radius* is the brush size, the circle in the view), **Automatic Weights** and **Clear
  Weights**. **[** and **]** in the view make the brush smaller and bigger.
- **Parent to Bone, Rigid** (Face tab) attaches whole pieces to a bone, without bending.
- **IK**: in the Rig tab, pick an *IK Target* for the bone at the end of the chain; moving the
  target bends the chain. There are *Chain Length*, *Pole*, *Influence*, *Stretch*, rotation
  limits and 2D planes. **Auto IK** (on by default) makes G on a bone pull its chain.
  A child bone that is not connected shows a dotted line to its parent.
- In **Object Mode** the armature is an object: click a bone to select it (orange), then use
  G/R/S or the gizmo to move, turn or scale it whole, X to delete it, Tab to edit its bones. Rest the mouse on any
  button (top bar, timeline, sidebar, Outliner) to see its shortcut and what it does.

### 7.10 Tracks

A track (action) is a named animation: walk, run, jump. In the Anim tab: pick the track, make one
(*New Track*), duplicate, delete and set its length. *Fake User* keeps a track even when unused.

---

## 8. PS1 / N64-style faces (expressions)

In PS1 and N64 games, eyes and mouths were not animated by moving vertices: they were a few faces
whose UVs jumped to another drawing of a grid in the texture (blink, look aside, surprise, pain).
The **Face** tab does this.

**Preparing the texture**: draw the first expression where the UVs of the eye (or mouth) faces
already are. The other expressions go in a grid next to it, each one the same size.

**Step by step**:

1. In **Edit Mode**, select the faces of the eyes (or the mouth).
2. In the **Face** tab, click **New Expression**. The current UV area becomes **cell 1**, with 4
   cells in a row to its right. The empty cells start with a **copy of the drawing** (the open
   eyes, for example): just paint what changes in each. Cells that already have a drawing are
   never erased.
3. In **Cell Grid**, set:
   - **Cells**: how many expressions there are;
   - **Columns**: how many a row (the others go to the next row);
   - **Width / Height**: the distance from one cell to the next, in texture pixels.
   With the Face tab open, **UV Editing** shows the numbered cells, the current one in yellow.
4. The **picker** shows a thumbnail of each cell. Click a thumbnail (or **Previous / Next Cell**):
   it shows **from the current frame on**, and the view goes to **Pose Mode**, where expressions
   are seen.
5. To draw an empty cell, pick it and **paint right on the model** (or in UV Editing). These
   drawings are shared by every frame: even with Auto Keying, they make no keyframe and no
   texture copy.
   Tip: **Copy to Next Cell** copies the cell shown onto the next one and shows it; paint only
   the difference (half-closed eye, then closed...).
6. To animate, go to each frame and click the expression you want. There is no blending: the
   cell changes at once, as in the games.

Expression keys show on the timeline and can be moved, copied, pasted and deleted like the others
(section 7.4). **Select Its Faces** goes back to Edit Mode with the expression's faces selected,
and **Delete Expression** removes it.

**Visibility**: **Hide from This Frame** (Face tab) hides the selected objects from the current
frame on and **Show from This Frame** shows them again. Use it to swap whole pieces (an open and
a closed mouth, for example). Hidden objects show in Object Mode, not in Pose Mode: entering Pose
Mode says how many objects the keys hide. In Pose Mode **H** hides the selected bones and
**Alt+H** shows them again, as in Blender (the view only, no key).

**Selecting every bone**: **L** (or **Select All Bones** in the Pose / Armature menus and the Rig
tab) selects all the armature's bones, and only them, in Pose Mode and Bone Edit; hidden bones are
left out. In Object Mode, with the armature selected, L goes to Pose Mode with all its bones.

---

## 9. Cameras and rendering

1. **Shift+A > Camera** makes a camera aligned to the view.
2. **Numpad 0** looks through the active camera; **Ctrl+Numpad 0** makes the selected camera the
   active one; **Ctrl+Alt+Numpad 0** aligns the camera to the view.
3. **Lock Camera to View** (View tab): navigating moves the camera.
4. **Ctrl+B** marks a render region; **Ctrl+Alt+B** clears it.
5. **Camera Preview** (View > 3D Camera Preview) shows what the camera sees, live, with **Capture
   Image** (the current frame) and **Render Animation** (every frame, or only those with
   keyframes). Its list shows every camera of the scene: click one to render through it.
   **Size** picks the output from the usual screen sizes (720p, 1080p, 4K, phone portrait,
   square...).
6. **View > Duplicate View** opens another 3D view of the model, for example one through the
   camera and one to work in.

A render becomes a **new sprite**, which can be exported as PNG, GIF or a sprite sheet. Cameras
can have keyframes too (I / Alt+I): location, rotation and lens.

### Import and export of 3D models

- **File > Import 3D Model...** opens a `.glb`, `.gltf`, `.fbx`, `.dae`, `.obj`, `.stl` or
  `.ply` as a new model. Its **materials** come with it (Material tab) and **each texture goes
  into its material's own texture sprite**; a material without a texture gets a sprite filled
  with its color, ready to paint. Imported into a file that already has a model, faces without a
  material get a material and a texture sprite of their own (named after the file). Normal and
  emission maps come as layers of the sprite.
  **Shift+A > Import Model...** adds the objects of a file to the model you have open.
- **File > Import 3D Model into This File...** (**Ctrl+Alt+M**) imports into the file whose
  window has the focus, without opening a new one: if it has a 3D model, the new objects and
  materials join it; if not, the imported model becomes its model. The textures go into the
  materials' own texture sprites (the canvas does not change).
- From **glTF / GLB and FBX** come the **skeleton** (bones, hierarchy and weights) and the
  **animations**, each one as a track ([7.10](#710-tracks)); the sprite gets a frame for each
  frame of the longest animation.
- **A file with only a skeleton** (an animation rig) works too. To use it with a new mesh:
  1. open or make the model with the mesh, then **Shift+A > Import Model...** and pick the
     skeleton: its bones and tracks join the model (a track with the same name gets the new
     keys);
  2. move or scale the mesh so it fits the bones;
  3. select the mesh and use **Ctrl+P > With Automatic Weights** (or **Automatic Weights** in
     Weight Paint), then fix the weights with the brush if needed;
  4. pick the track in the Anim tab and press Play.
- **File > Export 3D Model...** (or **Shift+A > Export Model...**): pick the file name and its
  format, then choose **Only the selected objects**, **Bones and animations** (glTF, GLB and FBX)
  and **Texture and materials** (every material with its settings, each texture sprite as an
  image; the faces without a material get the default gray). For game engines, **GLB** is the best choice: one file with the mesh, the materials and
  their textures, the skeleton and every action. Scripts can also export `noObjects: 1` (only the
  armature, no meshes) or `armature: 0` (only the meshes, without bones).

---

## 10. Shortcuts

| Shortcut | Action |
|---|---|
| Ctrl+Shift+M | Open the 3D view |
| Ctrl+Alt+M | Import a 3D model into the file in focus |
| Tab | Object Mode / Edit Mode |
| Ctrl+Tab | Pose Mode |
| G / R / S | Move / rotate / scale |
| X / Y / Z | Lock an axis (during G/R/S) |
| Shift+A | Add (shapes, camera, bones) |
| E / Ctrl+R / F | Extrude / Loop Cut / fill |
| Alt+E / I / Ctrl+B / K | Extrude menu / inset / bevel / knife |
| G G / Alt+S / V | Edge slide / shrink-fatten / rip |
| X / Delete | Delete |
| Shift+D / Ctrl+J / P | Duplicate / join / separate |
| U | Automatic UVs |
| A / Alt+A / L | Select all / none / linked (on bones, L selects every bone of the armature) |
| Ctrl+S, Ctrl+O... | The program's shortcuts work in the 3D view too (Ctrl+S saves; it does not scale) |
| H / Shift+H / Alt+H | Hide / hide the others / show all |
| Z | X-ray |
| T | Cycle the gizmo |
| N | Sidebar |
| Ctrl+P / Alt+P | Parent menu / clear |
| Ctrl+G (Edit Mode) | Bone weights of the selected vertices |
| I / Alt+I | Insert / delete keyframe |
| Space | Play / pause |
| ← / → (Shift) | Previous / next frame (first / last), in the animation modes |
| ↑ / ↓ | Next / previous keyframe, in the animation modes |
| Alt+N / Alt+Shift+C | New frame / remove frame |
| Ctrl+C / Ctrl+V (timeline) | Copy / paste keyframes |
| Delete or X / Ctrl+A (over the timeline) | Delete / select keyframes |
| Numpad 0 | Camera view |
| Ctrl+B / Ctrl+Alt+B | Render region / clear it |
| 1 / 3 / 7 (Ctrl flips), 5 | Views / perspective or orthographic |
| Home or period | Frame the selection |
| Shift+C | 3D cursor to the origin |

---

## 11. Common problems

**The V (value) of the color selector looks wrong.**
V is the HSV value, from 0 (black) to 100 (the brightest version of the color). Pure red, green or
blue are all V 100, even though they do not look equally bright.

**I moved the object, changed frames and the change was gone.**
It was not recorded. Press **I** before changing frames, or turn on **Auto Keying**.

**I changed the expression (or the animation) and the view did not change.**
Animations show in **Pose Mode** (Ctrl+Tab). Clicking a cell of the Face tab's picker enters it.

**Ctrl+Tab does not enter Pose Mode.**
Use the mode menu at the top left, or the *Mode* field of the Anim tab.

**The mesh does not bend with the bone.**
It has no weights: select the mesh and use **Ctrl+P > With Automatic Weights**, or **Automatic
Weights** in the Rig tab. Check that the bone has *Deform* on.

**I painted a frame and every other frame changed.**
The frames' textures are linked (Link Cels). Turn on **Auto Keying** before painting: the painted
frame gets its own copy of the texture.

**The animation is too fast or too slow.**
Change the **frame rate** (the timeline's fps button) or spread the keyframes by dragging the
diamonds.

**A model file does not import.**
The message says why (for example "the file is cut" or "a face uses a missing vertex"): the file
is damaged or uses something the importer does not read. Export it again from the program that
made it, preferably as glTF / GLB. A `.ase3d` file with a damaged 3D model opens with the values
that do not make sense put back in their limits.

**The program does not start on Windows.**
Start it with **Libre3DModeler.exe** and keep the `app` folder next to it, with all its files.

**On Android, my finger does not draw.**
After the stylus has been used, a lone finger only taps and clicks, so a resting hand leaves no
marks. Draw with the stylus, or restart the app to draw with a finger again.

**On Android, the system bars cover the app.**
Swipe from the edge shows them for a moment; they hide again by themselves. Coming back from the
file picker also hides them.
