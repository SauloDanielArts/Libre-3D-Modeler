# Modificadores (Mirror, Subdivision Surface, Boolean) e Shade Smooth — documento técnico

Estado: **implementado** (Shade Smooth, pilha de modificadores, Mirror com Bisect, Clipping e troca .L / .R, Subdivision Surface).

O que o usuário escolheu:

- **Subdivision Surface** como **modificador não destrutivo**, como no Blender: a malha guardada não muda e o resultado arredondado é gerado na hora.
- **Mirror** também como modificador.
- **Shade Smooth** por face, com o degradê em **16 níveis**, os mesmos do sombreamento atual.

---

## 1. Situação atual

- Toda ferramenta muda a malha direto (`Mesh` em `src/model3d/mesh.h`). Não existem modificadores.
- O **Mirror X / Y / Z** da aba Tool **não** é um modificador. É edição simétrica: as duas metades existem na malha, e as ferramentas mexem nos dois lados. Ele continua como está.
- O renderizador desenha cada face com **uma** cor de luz (`level`, 0 a 16).
- A exportação (glTF, FBX, OBJ, DAE) grava normais planas, uma por canto de face.
- A animação (`Anim`) não guarda índices de vértices nem de faces. Os pesos dos ossos ficam em cada vértice, e as expressões em cada face (`Face::slot`). Por isso, uma malha gerada na hora pode levar os pesos e as expressões junto.

---

## 2. A ideia: malha guardada e malha avaliada

```
malha guardada (a que se edita)  ──►  avaliar modificadores  ──►  malha avaliada (a que se vê)
        m_mesh / model()                  evaluate(m, render)          desenhada, renderizada, exportada
```

- Os modificadores ficam **em cada objeto**, numa pilha ordenada, como no Blender.
- `evaluate(const Mesh& m, bool render, std::vector<int>* source)` devolve uma malha nova:
  - os objetos sem modificadores ficam iguais;
  - em cada objeto com modificadores, a pilha é aplicada em ordem;
  - `source[i]` diz de qual face da malha guardada veio a face `i` da malha avaliada.
- **Os índices continuam válidos.** A malha avaliada começa com **todos os vértices da guardada, nos mesmos índices** (só com a posição atualizada) e acrescenta os vértices novos no fim. As arestas soltas e tudo o que aponta para vértices continuam valendo.

### 2.1 Onde a malha avaliada é usada

| Lugar | Malha |
|---|---|
| Vista 3D (`ensureRender`) | avaliada com o **nível da vista** |
| Clique, seleção e pintura na vista | o buffer guarda a face avaliada, e `source` a traduz para a face guardada |
| Pontos, arestas, gizmo e contornos da edição | a **guardada** (a "gaiola", como no Blender) |
| UV Editing, Outliner | a guardada |
| Render, Camera Preview, Turntable, comando `render` | avaliada com o **nível do render**, depois da pose |
| Exportação glTF / FBX / OBJ / DAE | avaliada com o nível do render (`ExportOptions::modifiers`, ligada por padrão) |
| Arquivo `.ase3d`, desfazer | a guardada + a lista de modificadores |

**Ordem com a animação:** primeiro os modificadores, na malha em repouso, depois a pose (ossos). É o que um motor de jogo faz com o arquivo exportado: a malha espelhada e subdividida é a que recebe os ossos. Por isso o Mirror troca os ossos .L / .R da cópia: o lado espelhado segue os ossos do seu lado.

**Pintura:** a face espelhada tem as mesmas UVs da original. Pintar no lado espelhado pinta os mesmos texels, como no Blender.

---

## 3. Os modificadores

```cpp
// src/model3d/mesh.h
struct Modifier {
  enum Kind { Mirror = 1, Subdiv = 2 } kind = Mirror;
  std::string name;               // "Mirror", "Subdivision"...
  bool viewport = true;           // visto na vista 3D
  bool render = true;             // usado no render e na exportação
  // Mirror
  bool axis[3] = {true, false, false};   // X, Y (frente), Z (cima), nos eixos do objeto
  bool merge = true;                     // junta os vértices que ficam no plano
  double mergeDist = 0.001;
  // Subdivision Surface
  int levels = 1;                        // na vista 3D
  int renderLevels = 2;                  // no render e na exportação
};
struct Mesh { /* ... */ std::map<int, std::vector<Modifier>> modifiers; };   // id do objeto -> pilha
```

### 3.1 Mirror

- **Centro:** o espelho fica na **origem do objeto** (`AnimObj::origin`), nos **eixos do objeto** (`Mesh::objAxes`; sem eles, os eixos do mundo). Um objeto sem origem ganha uma no centro do mundo (0, 0, 0) quando recebe o Mirror. A origem acompanha o objeto no Object Mode, e o botão **Center to 3D Cursor** a muda.
- **Bisect** (por eixo): antes de copiar, corta as faces no plano e tira a metade do lado de menos (com **Flip**, a do lado de mais).
- **Clipping:** no Edit Mode, um vértice que está no plano fica nele, e um vértice não passa para o outro lado.
- **Cópia:** para cada eixo ligado, em ordem X, Y, Z, as faces do objeto são copiadas refletidas, com a ordem dos cantos invertida para a frente continuar para fora.
- **O que a cópia leva:**
  - as mesmas UVs, material, expressão e grupos de UV;
  - os pesos de osso, com os ossos trocados pelos do outro lado (`Hand.L` ↔ `Hand.R`, `_L` / `_R`, `Left` / `Right`) quando **Mirror Bones** está ligado.
- **Merge:** o vértice que está no plano (até `mergeDist`) não é copiado. A face espelhada usa o vértice original, e as metades ficam ligadas sem costura.

### 3.2 Subdivision Surface (Catmull-Clark)

- **Algoritmo:** o Catmull-Clark padrão, que aceita faces de qualquer número de lados e bordas abertas.
  - **ponto da face:** a média dos cantos;
  - **ponto da aresta:** numa aresta interna, a média das duas pontas e dos dois pontos de face; numa borda, o ponto do meio;
  - **vértice antigo:** um interno vai para `(F + 2R + (n − 3)P) / n`; um de borda vai para `(M1 + M2 + 6P) / 8`.
- **Faces novas:** cada face de *n* lados vira *n* quadriláteros, repetido `levels` vezes. Na vista, o nível vai de 0 a 4; no render, de 0 a 6.
- **UVs:** são interpoladas **em linha reta** dentro de cada face (canto, meio da aresta, centro). Não são suavizadas. Assim, a textura de pixel art não deforma e as costuras de UV ficam onde estão.
- **Pesos dos ossos:** são interpolados com as mesmas médias das posições.
- **Resto:** material, expressão, Shade Smooth e os outros dados da face vêm da face de origem.

### 3.3 Ações

| Ação | O que faz |
|---|---|
| **Add Modifier** > Mirror / Subdivision Surface | acrescenta no fim da pilha do objeto ativo |
| **Move Up / Move Down** | muda a ordem na pilha |
| **Apply** | grava o resultado na malha (o modificador e os que estão antes dele) e tira esses modificadores da pilha |
| **Remove** | tira o modificador |
| Ligar / desligar na vista e no render | sem tirar o modificador |

**Sem Ctrl+1 / 2 / 3:** no programa, os números da linha de cima também viram a vista (Ctrl+1 = Back, Ctrl+3 = Left), então o atalho do Blender para a subdivisão não foi usado. O menu Object tem **Add Mirror Modifier** e **Add Subdivision Modifier**.

---

### 3.4 Boolean

- **Operações:** Difference, Union e Intersect, com outro objeto da cena (o operando, `Modifier::operand`).
- **Algoritmo:** CSG com árvores BSP (`src/model3d/csg.cpp`): os polígonos de cada sólido são cortados pelos planos do outro, e ficam as partes de fora ou de dentro. Uma face côncava entra como os seus triângulos. As partes saem convexas.
- **Resultado:** as faces do objeto são refeitas; os cantos no mesmo lugar dividem um vértice. As UVs e os pesos são interpolados no corte. Cada face nova copia os dados da face de origem (do objeto ou do operando) e aponta para ela em `source`.
- **Hide Operand:** liga o olho e a câmera do Outliner (kHidden, kNoRender) do operando.
- **Limites:** os dois objetos precisam ser fechados. O operando entra como está no modelo, sem a pose separada. O corte cria faces pequenas e T-junctions; **Apply**, Dissolve e Merge limpam depois.
- **Arquivo:** a linha `md` ganha `op operand` no fim (versões antigas ignoram o tipo 3).

## 4. Shade Smooth

- **Flag por face:** `Face::smooth`. No arquivo, é o bit 4 do número de flags da linha `f`. Versões antigas ignoram esse bit.
- **Auto Smooth:** fica em cada objeto, `std::map<int, double> Mesh::autoSmooth` (ângulo em graus; linha `os` no arquivo). Sem ele, todas as faces suaves de um vértice se misturam. Com ele, só se misturam as faces cuja normal fica a menos desse ângulo da normal da face. Assim, as quinas continuam duras.
- **Normais dos cantos:** `cornerNormals(const Mesh&)`, em `mesh.cpp`, calcula uma normal por canto de face. Ela é plana numa face Flat e a média das vizinhas numa face Smooth. O render e a exportação usam a mesma função.
- **Render:**
  - cada canto ganha uma luz de 0 a 16, calculada pela normal do canto;
  - dentro do triângulo, a luz é interpolada e, em cada pixel, **arredondada para um dos 16 níveis**: o degradê escolhido, em faixas;
  - as faces Flat continuam exatamente como hoje.
- **Exportação:** as normais dos cantos vão para o glTF, o FBX, o OBJ e o DAE. Nas faces Flat nada muda.
- **Menus:**
  - **Object > Shade Smooth / Shade Flat / Shade Auto Smooth**, no objeto ou nos objetos selecionados (o Auto Smooth usa 30°);
  - **Mesh > Shading > Smooth Faces / Flat Faces**, nas faces selecionadas do Edit Mode.

---

## 5. Interface

Uma aba nova na barra lateral (N), **Modifiers**, para o objeto ativo:

```
Modifiers  (Cube)
  Add Modifier      [Mirror ▾]            Mirror / Subdivision Surface
Mirror
  [x] Viewport  [x] Render
  Axis              [x] X  [ ] Y  [ ] Z
  [x] Merge         Distance 0.001
  [Move Up] [Move Down] [Apply] [Remove]
Subdivision
  [x] Viewport  [x] Render
  Levels Viewport   1
  Render            2
  [Move Up] [Move Down] [Apply] [Remove]
Shading
  [Shade Smooth] [Shade Flat] [Shade Auto Smooth]
  Auto Smooth Angle 30
```

- **Agentes de IA:** os campos novos funcionam pelos comandos `side mod`, `set mod.<campo>` e `run`.

---

## 6. Arquivos que mudam

| Arquivo | Mudança |
|---|---|
| `src/model3d/mesh.h` / `mesh.cpp` | `Modifier`, `Mesh::modifiers`, `Mesh::autoSmooth`, `Face::smooth`, `cornerNormals` |
| `src/model3d/modifiers.h` / `modifiers.cpp` (novos) | `evaluate`, Mirror, Catmull-Clark, `applyModifiers` |
| `src/model3d/serialize.cpp` | linhas novas `md` (modificador) e `os` (Auto Smooth; `as` já é da animação); bit 4 da linha `f` |
| `src/model3d/render.h` / `render.cpp` | luz por canto nas faces Smooth, interpolada e arredondada para 16 níveis |
| `src/model3d/editor.cpp` | `ensureRender` desenha a malha avaliada e traduz as faces do buffer; Clipping no arraste |
| `src/model3d/editor_camera.cpp` | `renderFrame` e turntable avaliam com o nível do render |
| `src/model3d/editor_mod.cpp` (novo) | a aba Modifiers: linhas, valores, menus, ações |
| `src/model3d/editor_side.cpp` / `editor_ui.cpp` | a aba nova, os menus Object / Mesh, os textos de ajuda |
| `src/model3d/export.cpp` / `obj_export.cpp` | aplicam os modificadores e gravam as normais suaves |
| `docs/FEATURES.md`, `docs/FUNCIONALIDADES.md`, guias de agentes | as seções novas |

---

## 7. Riscos e limites

- **Desempenho:** o Catmull-Clark multiplica as faces por 4 a cada nível. A vista avalia a malha a cada mudança, inclusive ao arrastar. Por isso, o nível da vista vai só até 4. Em modelos low-poly isso é rápido.
- **Seleção no lado gerado:** clicar numa face espelhada ou subdividida seleciona a face guardada de onde ela veio. Os pontos e arestas que se veem e se arrastam são só os da gaiola.
- **Edição simétrica (Mirror da aba Tool) junto com o modificador Mirror:** funcionam juntos, mas não faz sentido usar os dois no mesmo eixo. O guia vai explicar a diferença.
- **Modificadores desligados** (os dois botões de olho apagados) não custam nada.

---

## 8. Testes (poucos, nos arquivos que já existem)

- `model3d_ops_tests.cpp`:
  - o Mirror num quad de um lado do plano dá 2 quads, com os vértices do plano juntados;
  - o Catmull-Clark de um cubo, com nível 1, dá 24 quads, 26 vértices e uma forma mais redonda;
  - os índices dos vértices guardados continuam iguais.
- `model3d_serialize_tests.cpp`: as linhas `md` e `as` e o bit de smooth saem e voltam iguais.
- `model3d_render_tests.cpp`: uma face Smooth tem mais de um nível de luz, e uma face Flat tem um só.

---

## 9. Etapas

1. **Shade Smooth:** a flag, as normais dos cantos, o render, a exportação e os menus.
2. **Pilha de modificadores + Mirror:** `evaluate`, a tradução das faces do buffer, a aba Modifiers, o arquivo e a exportação.
3. **Subdivision Surface:** o Catmull-Clark, os níveis da vista e do render.

Cada etapa é testada e vai num commit separado.
