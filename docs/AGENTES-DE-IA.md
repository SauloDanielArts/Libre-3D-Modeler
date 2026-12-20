# Usar o Libre 3D Modeler por um agente de IA

*English: [AI-AGENTS.md](AI-AGENTS.md)*

Um agente (ou qualquer script) pode abrir um modelo 3D, olhar para ele, mudá-lo com as
ferramentas do próprio editor e salvar ou exportar. Há três entradas, e todas executam os
mesmos comandos:

| Entrada | Quando usar |
|---|---|
| `--model3d "<comandos>"` na linha de comando | O agente roda programas num terminal |
| `app.command.Model3DRun({do: "<comandos>"})` num script JavaScript | Scripts do menu **Scripts** ou `--script` |
| a ferramenta `model3d` do servidor MCP (`data/scripts/mcp-server.js`) | O agente fala MCP e controla o programa aberto |

Cada comando imprime **uma linha de JSON** (`"ok": true`, ou `"ok": false` com um `"error"`).
Os comandos que mudam o modelo também trazem a `"message"` do editor (o que a barra de status diz).

## Linha de comando

```sh
libre3dmodeler --batch modelo.ase3d \
  --model3d "info" \
  --model3d "select Cube; run duplicate; set loc 0 2" \
  --model3d "screenshot vista.png" \
  --model3d "save" \
  --model3d "export modelo.glb"
```

- `--batch` roda sem janela. Sem ele o programa abre e os comandos agem na visão 3D dele
  (dá para ver acontecendo). Nos dois casos o modelo tem a visão 3D do próprio programa, então
  cada mudança faz o mesmo que no programa (o Auto UV também move os pixels das texturas,
  inclusive dos sprites de textura próprios dos materiais).
- Os comandos agem no modelo 3D ativo: o último arquivo passado antes deles, ou `new`.
- Vários comandos num só `--model3d` vão separados por `;` (ou por linhas). O editor guarda o
  estado (modo, seleção, vista) entre as opções `--model3d` de uma execução.
- `--save-as arquivo.ase3d` também funciona depois dos comandos.

## Os comandos

| Comando | O que faz |
|---|---|
| `help` | A lista de comandos |
| `new` | Um modelo novo (um cubo); vira o documento ativo |
| `info` | O modelo: modo, quadro, objetos (nome, faces, limites, selecionado, oculto), contagem da seleção, materiais, câmeras (alvo, número de keys), luzes (tipo, posição, potência, sombra, keys), World, ossos, ações, áudio (sons, faixas, clipes) |
| `actions [menu]` | Todos os botões da barra e da timeline da visão 3D, com os menus: os ids que o `run` aceita, o atalho e se estão ligados agora |
| `run <id>...` | Executa ações pelo id, como a barra e os menus: `add:Cube`, `editmode`, `selectall`, `extrude`, `inset`, `mirror`, `normout`... |
| `number <id> <valor>` | Define um botão numérico da barra (os que o `actions` mostra com `"number"`) |
| `key <tecla>...` | Aperta teclas: `tab`, `g`, `x`, `ctrl+z`, `shift+d`, `alt+h`, `num7`, `enter`, `esc` |
| `select <nome>...` / `select all` / `select none` | Seleciona objetos pelo nome |
| `side [aba]` | As linhas da barra lateral (N) numa aba (`item`, `tool`, `view`...): id, índice, rótulo, valor e onde clicar |
| `set <id> <índice> <valor>` | Define um número da barra lateral: `set loc 0 2` põe X em 2; índice 0 X, 1 Y, 2 Z |
| `settext <id> <texto>` | Define um texto da barra lateral (um nome) |
| `move <x> <y>` | Move o mouse sobre a visão (as ferramentas que seguem o mouse andam com ele) |
| `click <x> <y> [right\|middle] [shift] [ctrl] [alt]` | Um clique na visão |
| `drag <x0> <y0> <x1> <y1> [...]` | Um arrasto na visão (seleção por caixa, gizmo, uma ferramenta) |
| `view <l> <a>` | O tamanho da visão sem janela (960 x 540 no começo) |
| `frame <n>` | Vai para o quadro n da timeline |
| `screenshot <arquivo.png>` | A visão como está, com a seleção, a grade e o gizmo |
| `render <arquivo.png>` | O que a câmera de render vê no quadro atual |
| `import <arquivo>` | Adiciona um modelo à cena (OBJ, glTF, GLB, FBX, DAE, STL, PLY) |
| `export <arquivo> [anim=0] [materials=0] [armature=0]` | Exporta (glTF, GLB, FBX, DAE, OBJ, STL, PLY) |
| `save [arquivo]` | Salva o documento (.ase3d), ou uma cópia no arquivo |
| `sound <arquivo>` | Importa um som (WAV, OGG, MP3, FLAC, MIDI) para o banco e põe um clipe no quadro atual |
| `exportaudio <arquivo.wav>` | Grava a mixagem de áudio em WAV |
| `undo` / `redo` | O histórico do documento: cada mudança é um passo, como no programa |

Palavras com espaço vão entre aspas: `select "Cadeira Velha"`.

## Um bom jeito de trabalhar

1. `info` e `actions` para saber o que existe e os ids das ferramentas.
2. Mude com `run`, `key` e `set`. As ferramentas interativas (G, R, S, Inset, Bevel...)
   seguem o mouse: comece com `key` ou `run`, depois `move` e `click` (ou `key enter`).
   Para valores exatos, use a barra lateral: `side item`, depois `set`.
3. `screenshot` depois de uma mudança, e olhe a imagem.
4. `undo` quando o resultado estiver errado.
5. `save` e `export`.

As luzes ficam na aba `light`: `run addlight:sun` (ou `point`, `spot`) adiciona uma e a seleciona,
`side light` lista os campos, `set lt.power -1 500` define um número, `run side:lt.shadow` liga ou
desliga a sombra, `run side:lt.key` cria a chave da luz (Pose Mode). O fundo do render é
`run bgpreset:N` (0 Transparent ... 11 Black).

Os efeitos de câmera (visual PS1 / N64, paletas) ficam na aba `fx`: `side fx` lista os campos;
`run fxset:preset=1` escolhe um preset (a ordem do menu Preset, 0 é Off), `set fx.pixel -1 2`
define um número, `run side:fx.on` liga ou desliga. O `render` mostra o resultado; o
`screenshot` não (a vista 3D não tem efeitos).

Os modificadores e o sombreamento do objeto ativo ficam na aba `mod`: `run modadd:1` adiciona um
Mirror, `run modadd:2` uma Subdivision Surface, `run modadd:3` um Boolean (`run modset:op.0=1` para Union,
`run modset:operand.0=<id do objeto>`); `side mod` lista os campos, numerados pelo lugar
na lista (`set mod.levels.0 -1 2`, `run side:mod.bisect0.0`, `run side:mod.apply.0`);
`run side:mod.smooth`, `side:mod.autoSmooth` e `side:mod.flat` definem o sombreamento. O
`screenshot`, o `render` e o `export` mostram o resultado.

## Limites

- Pintar a textura não está nesses comandos: use as ferramentas de sprite da API de scripts
  (`app.selectTool`, `app.mouse`, as ferramentas de pixel do MCP).
