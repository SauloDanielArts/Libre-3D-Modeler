# Using Libre 3D Modeler from an AI agent

*Português: [AGENTES-DE-IA.md](AGENTES-DE-IA.md)*

An agent (or any script) can open a 3D model, look at it, change it with the editor's own tools
and save or export it. There are three ways in, and all of them run the same commands:

| Way | When to use it |
|---|---|
| `--model3d "<commands>"` on the command line | The agent runs programs in a terminal |
| `app.command.Model3DRun({do: "<commands>"})` in a JavaScript script | Scripts in the **Scripts** menu or `--script` |
| the `model3d` tool of the MCP server (`data/scripts/mcp-server.js`) | The agent speaks MCP and drives the open program |

Each command prints **one line of JSON** (`"ok": true` or `"ok": false` with an `"error"`).
Commands that change the model also give the editor's `"message"` (what the status bar says).

## Command line

```sh
libre3dmodeler --batch model.ase3d \
  --model3d "info" \
  --model3d "select Cube; run duplicate; set loc 0 2" \
  --model3d "screenshot view.png" \
  --model3d "save" \
  --model3d "export model.glb"
```

- `--batch` runs without a window. Without it the program opens and the commands act on its
  3D view (you see them happen). In both cases the model has the program's own 3D view, so every
  change does what it does in the program (Auto UV also moves the pixels of the textures,
  materials' own texture sprites included).
- The commands act on the active 3D model: the last file given before them, or `new`.
- Put several commands in one `--model3d` with `;` (or new lines). The editor keeps its state
  (mode, selection, view) between the `--model3d` options of one run.
- `--save-as file.ase3d` also works after the commands.

## The commands

| Command | What it does |
|---|---|
| `help` | The list of commands |
| `new` | A new model (a cube); it becomes the active document |
| `info` | The model: mode, frame, objects (name, faces, bounds, selected, hidden), selection counts, materials, cameras (target, number of keys), lights (type, location, power, shadow, keys), World, bones, actions, audio (sounds, tracks, clips) |
| `actions [menu]` | Every button of the 3D view's bar and timeline, with its menus: the ids `run` takes, their shortcut, and if they are on or off now |
| `run <id>...` | Runs actions by id, as the bar and the menus do: `add:Cube`, `editmode`, `selectall`, `extrude`, `inset`, `mirror`, `normout`... |
| `number <id> <value>` | Sets a number button of the bar (the ones `actions` shows with `"number"`) |
| `key <key>...` | Presses keys: `tab`, `g`, `x`, `ctrl+z`, `shift+d`, `alt+h`, `num7`, `enter`, `esc` |
| `select <name>...` / `select all` / `select none` | Selects objects by name |
| `side [tab]` | The rows of the sidebar (N) in a tab (`item`, `tool`, `view`...): id, index, label, value and where to click it |
| `set <id> <index> <value>` | Sets a number of the sidebar: `set loc 0 2` puts X at 2; index 0 X, 1 Y, 2 Z |
| `settext <id> <text>` | Sets a text of the sidebar (a name) |
| `move <x> <y>` | Moves the mouse over the view (the tools that follow the mouse move with it) |
| `click <x> <y> [right\|middle] [shift] [ctrl] [alt]` | A click in the view |
| `drag <x0> <y0> <x1> <y1> [...]` | A drag in the view (box select, gizmo, a tool) |
| `view <w> <h>` | The size of the view without a window (960 x 540 at first) |
| `frame <n>` | Goes to frame n of the timeline |
| `screenshot <file.png>` | The view as it is now, with the selection, the grid and the gizmo |
| `render <file.png>` | What the render camera sees at the current frame |
| `import <file>` | Adds a model file to the scene (OBJ, glTF, GLB, FBX, DAE, STL, PLY) |
| `export <file> [anim=0] [materials=0] [armature=0]` | Exports (glTF, GLB, FBX, DAE, OBJ, STL, PLY) |
| `save [file]` | Saves the document (.ase3d), or a copy to file |
| `sound <file>` | Imports a sound (WAV, OGG, MP3, FLAC, MIDI) into the bank and puts a clip at the current frame |
| `exportaudio <file.wav>` | Writes the audio mix as a WAV |
| `undo` / `redo` | The document's history: each change is one step, as in the program |

Words with spaces go in quotes: `select "Old Chair"`.

## A good way to work

1. `info` and `actions` to learn what there is and the ids of the tools.
2. Change things with `run`, `key` and `set`. The interactive tools (G, R, S, Inset, Bevel...)
   follow the mouse: start them with `key` or `run`, then `move` and `click` (or `key enter`).
   For exact values, use the sidebar: `side item`, then `set`.
3. `screenshot` after a change, and look at the image.
4. `undo` when the result is wrong.
5. `save` and `export`.

Lights are in the `light` tab: `run addlight:sun` (or `point`, `spot`) adds one and selects it,
`side light` lists the fields, `set lt.power -1 500` sets a number, `run side:lt.shadow` turns the
shadow on or off, `run side:lt.key` keys the light (Pose Mode). The render background is
`run bgpreset:N` (0 Transparent ... 11 Black).

Camera effects (PS1 / N64 look, palettes) are in the `fx` tab: `side fx` lists them;
`run fxset:preset=1` picks a preset (the order of the Preset menu, 0 is Off), `set fx.pixel -1 2`
sets a number, `run side:fx.on` turns them on or off. `render` shows the result; `screenshot`
does not (the 3D view has no effects).

Modifiers and shading of the active object are in the `mod` tab: `run modadd:1` adds a Mirror,
`run modadd:2` a Subdivision Surface, `run modadd:3` a Boolean (`run modset:op.0=1` for Union,
`run modset:operand.0=<object id>`); `side mod` lists their fields, numbered by their place in the
list (`set mod.levels.0 -1 2`, `run side:mod.bisect0.0`, `run side:mod.apply.0`);
`run side:mod.smooth`, `side:mod.autoSmooth` and `side:mod.flat` set the shading. `screenshot`,
`render` and `export` show the result.

## Limits

- Painting the texture is not in these commands: use the sprite tools of the script API
  (`app.selectTool`, `app.mouse`, the MCP pixel tools).
