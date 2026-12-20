# Efeitos de Câmera (PS1 / N64 e paletas) — documento técnico

Estado: **implementado** (etapas 1 e 2 da seção 4), com as recomendações da seção 5: efeitos por câmera, aba **Effects** na barra lateral e a vista da câmera (Numpad 0) sem efeitos por enquanto.

Este documento descreve:

1. como o projeto Unity *PS1_StarTrophy* faz os filtros PS1 / 64-bit e a troca de paletas;
2. o que disso se aplica ao renderizador por software do Libre 3D Modeler;
3. como a ferramenta nova, o painel **Efeitos de Câmera**, vai ser implementada.

---

## 1. Análise do PS1_StarTrophy

O visual do jogo vem de duas partes:

- o pacote **PSX Look** (`Assets/Plugins/PSXLook`, de terceiros, pago);
- o código do próprio jogo, que escolhe o estilo e as paletas (`Assets/_StarTrophy/Scripts/Core/Visuals.cs` e os shaders `StarTrophy*.shader`).

### 1.1 Duas etapas: material e tela

| Etapa | Onde | O que faz |
|---|---|---|
| **Material** (cada modelo) | `PSX.hlsl` e os shaders `SH_Lit`, `SH_Unlit` etc. | muda como cada triângulo é desenhado |
| **Tela** (a imagem inteira da câmera) | `PSXScreen.cs` e `SH_Screen.shader` | muda a imagem que a câmera já desenhou |

**Etapa do material** (`PSX.hlsl`):

| Efeito | Como funciona | Parâmetro |
|---|---|---|
| Tremor de vértices | a posição de cada vértice na tela é arredondada para uma grade de pixels | `_SnapPixels` (tamanho da grade; 0 desliga) |
| Textura afim (a textura "dança") | a textura é interpolada sem correção de perspectiva; o valor mistura as duas formas | `_Affine` (0 correto, 1 afim) |
| Pixels sem filtro | a textura é lida pelo texel mais próximo | sempre ligado |
| Filtro de 3 pontos (N64) | mistura os 3 texels mais próximos, no triângulo do quadrado do texel | `_ThreePoint` |
| Cor da textura reduzida | cada canal da textura fica com N bits (5 bits = 15 bits do PS1) | `_TextureBits` |
| Distância de desenho | o triângulo com um vértice além da distância não é desenhado | `_DrawDistance` |
| Luz por vértice | a luz é calculada nos vértices e interpolada | sempre (nos shaders *Lit*) |
| Névoa linear | a cor vai para a cor da névoa entre uma distância inicial e uma final | névoa da cena |

**Etapa da tela** (`PSXScreen` + `SH_Screen`):

1. **Resolução baixa**: a câmera desenha numa textura com cerca de `lines` linhas (240 é o padrão do PS1). A tela é dividida por um número inteiro, e a imagem é ampliada com pixels quadrados, sem filtro.
2. **Saturação e tingimento**: a cor vai para o cinza (saturação 0) ou fica mais forte (até 2), e é multiplicada por uma cor (`tint`).
3. **Bits por canal** (`colorBits`, 5 no PS1): cada canal é arredondado para 2^bits níveis.
4. **Pontilhado 4×4 do PS1** (`dither`): antes do arredondamento, soma um valor de uma matriz 4×4 fixa, que depende da posição do pixel na imagem pequena.
5. **Linhas de CRT** (`scanlines`): escurece a última linha de tela de cada linha da imagem pequena.

O `PSXPreset.cs` junta esses valores em 13 "visuais" prontos (PS1, 64-Bit, CRT, Horror, Night…).

### 1.2 O que o jogo escolhe (`Visuals.cs`)

O jogo tem 3 estilos:

| Estilo | Tela | Materiais |
|---|---|---|
| **PS1** | 240 linhas, 5 bits, pontilhado | tremor ligado, textura 60% afim |
| **64-BIT** | 270 linhas, 6 bits, sem pontilhado | sem tremor, textura correta, filtro de 3 pontos |
| **MODERNO** | PSX Look desligado | materiais normais |

### 1.3 As paletas (`Visuals.cs`, `PaletteTint.cs`, shaders do jogo)

- **Textura-paleta**: todos os modelos usam a mesma textura-paleta, e as coordenadas UV apontam para as cores dela. Trocar essa textura troca as cores do jogo inteiro: a cor da posição *i* da paleta TROFÉU 64 vira a cor da posição *i* da paleta nova.
- **Paletas de 4 tons** (estilo Game Boy): tudo o que não usa a textura-paleta é convertido pelo brilho: brilho < 0,25 → tom 0; < 0,5 → tom 1; < 0,75 → tom 2; senão → tom 3. São o céu, a névoa, a interface e o contorno. Os shaders `StarTrophyUI`, `StarTrophyFundo` e `StarTrophyProjetil` fazem isso com as variáveis globais `_ST_Remap` e `_ST_Tone0..3`.
- **Céu de 4 tons**: a conversão do céu tem um pontilhado 2×2 nas transições, "como nos céus de Game Boy".
- **Cores de efeito** (`PaletteColor`): uma cor solta (faísca, chama) é trocada pela cor que ocupa, na paleta atual, a mesma posição da cor mais parecida na paleta TROFÉU 64.

---

## 2. Licença: o que pode ser copiado

O PSX Look é um pacote pago de terceiros, com licença própria. O Libre 3D Modeler é GPL v2.

**Não vamos copiar código nem valores dos presets do PSX Look.**

Só reimplementamos técnicas públicas e conhecidas do hardware: o tremor de vértices, a textura afim, o filtro de 3 pontos do N64, os 15 bits de cor e a matriz de pontilhado 4×4 do PS1, que está na documentação do hardware. O código é escrito do zero no estilo do renderizador do Libre 3D Modeler, e os presets são nossos.

A troca de paletas e os 4 tons por brilho são do código do próprio jogo (Pippin Games). Mesmo assim, a implementação também é nova.

---

## 3. O que muda no Libre 3D Modeler

O Libre 3D Modeler não usa GPU nem shaders. O renderizador por software (`src/model3d/render.cpp`) já projeta os vértices, recorta pelos planos, rasteriza com z-buffer e lê a textura pelo texel mais próximo. Por isso, cada efeito vira um passo em C++ num destes dois lugares:

- **na rasterização** (`model3d::render`), para os efeitos de material;
- **numa função nova de pós-processamento**, para os efeitos de tela, aplicada à imagem que `Editor::renderFrame` devolve.

### 3.1 Efeitos e onde cada um entra

| Efeito | Etapa | Onde no código | Observação |
|---|---|---|---|
| Tamanho do pixel (resolução interna) | tela | `renderFrame` | desenha em W/N × H/N e amplia N vezes, sem filtro |
| Tremor de vértices | rasterização | `facePoints` | arredonda `x`, `y` projetados para a grade |
| Textura afim (0–1) | rasterização | `facePoints` | troca o fator `q` de cada vértice por `q + (1 − q) · afim` |
| Filtro de 3 pontos (N64) | rasterização | leitura do texel em `rasterTri` | 3 leituras a mais por pixel, só com o efeito ligado |
| Bits da textura | rasterização | leitura do texel em `rasterTri` | arredonda cada canal para 2^bits níveis |
| Distância de desenho | rasterização | `render`, antes de ordenar as faces | pula a face com um vértice além da distância |
| Névoa linear | tela | pós-processamento | usa a profundidade de cada pixel (`cdep`) |
| Saturação e tingimento | tela | pós-processamento | — |
| Bits por canal + pontilhado PS1 | tela | pós-processamento | matriz 4×4 na posição do pixel da imagem pequena |
| Linhas de CRT | tela | pós-processamento | só faz efeito com tamanho do pixel ≥ 2 |
| Paleta: cor mais próxima | tela | pós-processamento | paleta `.gpl` de `data/palettes`, a paleta do sprite ou a do material |
| Paleta: tons por brilho | tela | pós-processamento | 2 a 8 tons, ordenados pelo brilho, com pontilhado 2×2 opcional |

**Fica de fora:**

- A luz por vértice (Gouraud). O renderizador usa sombreamento por face em 16 níveis, e trocar isso muda todo o rasterizador.
- A troca de paleta por posição, da textura-paleta do jogo. Ela pede texturas indexadas, com o mesmo layout de paleta em todos os materiais.

As duas coisas podem entrar numa segunda etapa, se forem necessárias.

**Ordem do pós-processamento:** névoa → saturação e tingimento → paleta (ou bits + pontilhado) → ampliação → linhas de CRT.

Quando há uma paleta, ela substitui a redução de bits, porque a paleta já limita as cores. O pontilhado continua disponível para a paleta.

### 3.2 Onde os efeitos aparecem

| Lugar | Com efeitos? |
|---|---|
| Render Image / Render Animation / Render Keyframes / Render Turntable | sim |
| Painel **Camera Preview** | sim |
| Comando `render` do Model3DRun (`--model3d`) | sim |
| Vista 3D de edição, mesmo olhando pela câmera (Numpad 0) | **não**, na primeira etapa |
| Exportação glTF / FBX / OBJ | não: os efeitos são só da imagem |

A vista 3D fica sem efeitos porque o buffer dela também serve para escolher faces com o mouse. Com o tremor de vértices e a resolução baixa, o clique cairia na face errada. Mais tarde, uma opção "mostrar efeitos na vista da câmera" pode aplicar só a etapa de tela por cima da vista.

### 3.3 Dados

Os efeitos ficam **em cada câmera**, como o `PSXScreen` fica no componente da câmera no Unity. Assim, cada câmera da cena pode ter o seu visual.

```cpp
// src/model3d/mesh.h
struct CameraFx {
  bool on = false;
  int pixel = 1;            // tamanho do pixel: 1 desliga
  double snap = 0;          // grade do tremor, em pixels da imagem pequena: 0 desliga
  double affine = 0;        // 0 textura correta, 1 afim
  bool threePoint = false;  // filtro de 3 pontos (N64)
  int texBits = 8;          // bits por canal da textura: 8 desliga
  double drawDist = 0;      // 0 desenha tudo
  bool fog = false;
  uint32_t fogColor = 0xff000000;
  double fogStart = 5, fogEnd = 30;
  double saturation = 1;
  uint32_t tint = 0xffffffff;
  int colorBits = 8;        // bits por canal da imagem: 8 desliga
  int dither = 0;           // 0 nenhum, 1 PS1 4x4, 2 Bayer 2x2
  double scanlines = 0;     // 0..1
  int palMode = 0;          // 0 nenhuma, 1 cor mais próxima, 2 tons por brilho
  std::string palette;      // nome da paleta (.gpl) ou "sprite"
  int tones = 4;            // tons por brilho: 2..8
};
struct Camera { /* ... */ CameraFx fx; };
```

**Arquivo `.ase3d`:**

- Uma linha nova `ce` (*camera effects*), logo depois da linha da câmera, como as linhas `cx` e `cf` que já existem. As tags do formato têm 2 letras: `cfx` seria lido como `cf`, a linha das opções da câmera.
- A linha tem os números dos efeitos e, no fim, o nome da paleta, do mesmo jeito que a linha `cm` guarda o nome da câmera.
- Só é gravada quando o efeito difere do padrão, então arquivos sem efeitos ficam iguais.
- Versões antigas do programa ignoram a tag nova.

**Desfazer:** os efeitos fazem parte do modelo serializado, então o desfazer funciona sem código novo.

**Animação:** os efeitos não são animados na primeira etapa. Fica uma configuração por câmera.

### 3.4 O painel "Efeitos de Câmera"

Uma aba nova na barra lateral (N), **Effects**, ao lado de Item / Tool / View / Anim / Rig / Face / Material. Ela usa o mesmo sistema de linhas (`SideItem`) que as outras abas. O texto da interface do editor 3D fica em inglês, como no resto.

```
Camera Effects
  Camera            [Camera.001 ▾]     (a câmera ativa; troca pela lista)
  Enabled           [x]
  Preset            [PS1 ▾]            Off / PS1 / PS1 Hi-Res / N64 / Game Boy / CRT / Custom
Screen
  Pixel Size        2
  Color Bits        5
  Dither            [PS1 4x4 ▾]
  Saturation        1.00
  Tint              ■  [Tint from Foreground]
  Scanlines         0.00
Geometry
  Vertex Snap       1.0
  Affine Textures   0.60
  Texture Filter    [Nearest ▾]        Nearest / 3-Point (N64)
  Texture Bits      8
  Draw Distance     0
Fog
  Fog               [ ]
  Color             ■  [Fog Color from Foreground]
  Start / End       5 / 30
Palette
  Mode              [Off ▾]            Off / Nearest Color / Tones by Brightness
  Palette           [gameboy ▾]        as paletas de data/palettes, ou "Sprite"
  Tones             4
```

**Comportamento:**

- **Preset**: escolher um preset preenche todos os campos. Mudar um campo depois troca o preset para **Custom**.
- **Cores**: o tingimento e a névoa usam o botão "… from Foreground", o mesmo padrão do "Base Color from Foreground" do material.
- **Câmera Preview**: quando o painel Camera Preview está aberto, ele atualiza a cada mudança.
- **Agentes de IA**: as linhas novas funcionam pelos comandos `side` e `set` do Model3DRun, sem código extra. Por exemplo: `set fx.preset PS1`, `set fx.pixel 2`.

**Presets nossos** (valores iniciais, a ajustar no teste):

| Preset | Pixel | Bits | Pontilhado | Tremor | Afim | Filtro | Outros |
|---|---|---|---|---|---|---|---|
| PS1 | 2 | 5 | PS1 4×4 | 1 | 0,6 | Nearest | — |
| PS1 Hi-Res | 1 | 5 | PS1 4×4 | 0,5 | 0,4 | Nearest | — |
| N64 | 2 | 6 | nenhum | 0 | 0 | 3-Point | névoa ligada |
| Game Boy | 2 | — | Bayer 2×2 | 1 | 0,6 | Nearest | paleta `gameboy`, 4 tons |
| CRT | 2 | 6 | nenhum | 0 | 0 | Nearest | linhas 0,4, saturação 1,1 |

### 3.5 Arquivos que mudam

| Arquivo | Mudança |
|---|---|
| `src/model3d/mesh.h` | `CameraFx` e `Camera::fx` |
| `src/model3d/serialize.cpp` | lê e grava a linha `ce` |
| `src/model3d/render.h` / `render.cpp` | `RenderOptions` ganha `snap`, `affine`, `threePoint`, `texBits`, `drawDist`; os passos na rasterização |
| `src/model3d/camera_fx.h` / `camera_fx.cpp` (novos) | o pós-processamento de tela, os presets e a leitura de paletas `.gpl` |
| `src/model3d/editor_camera.cpp` | `renderFrame` e `renderTurntableFrame` aplicam os efeitos da câmera |
| `src/model3d/editor_fx.cpp` (novo) | as linhas, os valores, os menus e as ações da aba "Effects" |
| `src/model3d/editor_side.cpp` | a aba "Effects" na barra, os textos de ajuda e o encaminhamento de `sideValue` / `sideSet` |
| `src/app/ui/model3d_view.cpp` | entrega ao editor os nomes e as cores das paletas (`data/palettes`, as do usuário e a do sprite) |
| `src/model3d/editor_ui.cpp` | o encaminhamento dos menus e das ações `side:fx.*` / `fxset:*` |
| `src/model3d/CMakeLists.txt` | o arquivo novo |
| `docs/FEATURES.md`, `docs/FUNCIONALIDADES.md` | a seção nova |

Os efeitos não precisam de nada da camada `src/app`. As paletas `.gpl` são lidas por um leitor simples dentro do `model3d`, ou recebidas do app como uma lista de cores, para não criar dependência.

### 3.6 Desempenho

- A etapa de tela custa uma passada por pixel da imagem de saída, que no padrão tem 128×128. É barata.
- A **cor mais próxima** numa paleta de 256 cores, sem cache, custa 256 comparações por pixel. Um cache por cor de 15 bits (32 K entradas, como o `PaletteColor` do jogo) deixa isso rápido em animações.
- O filtro de 3 pontos dobra o custo da leitura de textura, mas só quando está ligado.
- Com os efeitos desligados, o caminho do renderizador fica igual ao de hoje. As opções novas têm valores padrão que não mudam nada.

### 3.7 Testes

Seguindo o `AGENTS.md`, poucos testes, nos arquivos que já existem:

- `model3d_render_tests.cpp`:
  - com os efeitos desligados, a imagem é idêntica à de hoje;
  - o pontilhado PS1 com 5 bits gera só cores de 32 níveis por canal;
  - a paleta de 4 tons gera só as 4 cores.
- `model3d_serialize_tests.cpp`: a linha `ce` sai e volta igual, e um arquivo sem `ce` abre com os efeitos desligados.

O teste visual (render de um cubo com cada preset) fica fora do repositório.

---

## 4. Etapas

1. **Dados + tela**:
   - `CameraFx`, a linha `ce` e o pós-processamento (pixel, bits, pontilhado, saturação, tingimento, linhas, névoa, paletas);
   - a aba Effects e os presets.

   Com isso, o PS1, o CRT e o Game Boy já funcionam no Render e no Camera Preview.
2. **Geometria**: o tremor de vértices, a textura afim, o filtro de 3 pontos, os bits da textura e a distância de desenho, no rasterizador.
3. **Depois, se for preciso**:
   - os efeitos de tela na vista da câmera (Numpad 0);
   - a luz por vértice;
   - a troca de paleta por posição;
   - efeitos animados.

---

## 5. Decisões em aberto

1. **Efeitos por câmera ou por cena?** A proposta é por câmera, como no Unity. Por cena é mais simples, mas todas as câmeras ficam iguais.
2. **Nome da aba**: "Effects" na barra lateral, ou um painel próprio, como Outliner e UV Editing.
3. **Vista da câmera (Numpad 0)**: mostrar os efeitos de tela já na primeira etapa, ou deixar para depois.

---

## 6. Contorno e lente (depois da primeira versão)

Os dois entram na imagem pequena (antes de ela ser ampliada), nesta ordem: contorno, lente, depois a névoa, a cor e a paleta da seção 3.1. Assim o contorno e a lente também passam pela paleta e pelo pontilhado.

- **Contorno**: compara cada pixel com o da direita e o de baixo. Há uma borda onde um pixel tem modelo e o outro não; com Objects, também onde os objetos são diferentes; com All Edges, também onde o ângulo entre as faces passa do Crease Angle, ou onde a profundidade salta mais de 8%. A borda marca o pixel de trás (Outside) ou o da frente (Inside). A espessura é um disco em volta da marca, só do mesmo lado da borda. Um pixel de linha no vazio recebe a profundidade da superfície da frente, para a névoa.
- **Lente**: cada pixel da saída lê um pixel da imagem, sem filtro (pixel art). Barrel: fonte = ponto × (1 + k r²) / (1 + k). Pincushion: fonte = ponto × (1 − k r² / 2). Fisheye: dentro do círculo, ângulo proporcional ao raio, até a metade do campo de visão de k × 80°; fora do círculo fica vazio. A aberração cromática lê o vermelho um pouco mais longe do centro e o azul um pouco mais perto. A vinheta escurece a partir de 30% do raio.
- **Dados**: os campos novos ficam no `CameraFx` e numa linha `cl` do arquivo, depois da `ce`. Versões antigas ignoram a linha.

## 7. Mais efeitos de imagem

A ordem na imagem pequena: silhueta, oclusão de ambiente, contorno, profundidade de campo, bloom, VHS, lente, depois a seção 3.1 (névoa, neblina por altura, cor, brilho / contraste / gama, grão, tinta, paleta) e por fim as faixas de cinema e a borda, que não passam pela paleta.

- **Cel shading**: no rasterizador. O nível de luz (0 a 16) vai para uma de n faixas, de metade da luz até a luz toda. Vale também para o Shade Smooth, pixel a pixel.
- **Oclusão de ambiente**: em 8 direções, até o raio, conta os pixels mais perto da câmera (mas não um objeto inteiro na frente, mais de 25% mais perto). Quanto mais, mais escuro.
- **Profundidade de campo**: o raio do desfoque cresce de 0 (dentro da faixa nítida) até o máximo (uma faixa nítida além dela). O vazio fica vazio se a maior parte em volta for vazia.
- **Bloom**: as partes mais claras que o limite passam por dois desfoques em caixa e são somadas à imagem.
- **Neblina por altura**: a posição de cada pixel no mundo vem da profundidade e da câmera; a altura é o y do mundo.
- **Grão e VHS**: um ruído fixo por pixel e por quadro, então o mesmo quadro sai sempre igual.
- **Desfoque de movimento**: só nos renders de animação. O quadro é a média com n poses do último meio quadro; a câmera fica no lugar.
- **Dados**: uma linha `cp` depois da `cl`, com 25 números.
