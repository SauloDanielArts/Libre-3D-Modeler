# Libre 3D Modeler: plano de migração para o LibreSprite

Este repositório é um fork do **LibreSprite** (GPLv2). O Model Maker 3D, que antes era uma
extensão em Lua com 16.666 linhas, passa a ser um **editor nativo em C++** dentro do programa.
Nesta versão não há scripts nem extensão.

## Por que C++ nativo

A API de scripts do LibreSprite usa JavaScript e só oferece janelas com botões, campos, listas e
sliders. A extensão depende de cinco coisas que essa API não tem:

- área de desenho livre (a visão 3D, o UV, a timeline, o Outliner);
- eventos de mouse e de teclado nessa área;
- timers;
- janelas dentro das abas;
- dados guardados dentro do sprite.

Como editor nativo, o 3D usa direto as camadas `ui`, `she` e `doc` do programa.

## Regras do repositório

- Licença: **GPLv2**, a mesma do LibreSprite. Todo código novo é GPLv2.
- **Os avisos de copyright dos arquivos herdados do LibreSprite ficam como estão**: a GPLv2
  (seção 1) exige manter esses avisos. O nosso código, a nossa documentação e a identidade do
  projeto não citam outros editores.
- O código novo do 3D fica em `src/model3d/` (núcleo: biblioteca `model3d-lib`, só a biblioteca
  padrão do C++, sem interface) e `src/app/ui/model3d/` (visão 3D e painéis).
- Testes do núcleo com o gtest, como os outros testes do programa (`model3d_*_tests.cpp`; o
  prefixo evita nomes repetidos com os testes do LibreSprite). Os arquivos de
  referência em `src/model3d/testdata/` foram gerados pela versão Lua: o C++ tem de dar o mesmo
  resultado, byte a byte.

## Origem → destino

| Módulo Lua | Linhas | Destino em C++ | O que faz |
|---|---|---|---|
| `core.lua` | 2.133 | `model3d/mesh.*`, `primitives.*`, `uv.*`, `ops.*`, `serialize.*`, `render.*`, `camera_math.*` | malha, objetos, primitivas, UV, extrusão, loop cut, solda, formato de texto, projeção e renderização por software |
| `anim.lua` | 1.370 | `model3d/anim/*` | hierarquia, keyframes, curvas, ossos, pesos, IK, pose |
| `plugin.lua` | 7.238 | `ui/model3d/view3d.*`, `gizmo.*`, `sidebar.*`, `uv_view.*`, comandos | visão 3D, navegação, seleção, modelagem, gizmos, cursor 3D, barra lateral, UV Editing, pintura no modelo |
| `anim_ui.lua` | 2.782 | `ui/model3d/anim_*` | modos (Pose, Bone Edit, Weight Paint), timeline 3D, Graph Editor, faixas, rosto estilo PS1 |
| `camera.lua` | 1.343 | `model3d/camera.*`, `ui/model3d/camera_*` | câmeras, Camera View, Render Region, Viewport Render, Camera Preview |
| `outliner.lua` | 1.230 | `ui/model3d/outliner.*` | Outliner (View Layer, Data Blocks, Orphan Data) |
| `orient.lua` | 242 | `model3d/orientation.*` | orientações da transformação |
| `popup.lua` | 328 | `ui/model3d/popup_menu.*` (ou menus do próprio `ui`) | menus pop-up da visão 3D |

## Fases

Cada fase termina com testes, documentação (PT e EN), commit e push.

0. **Base**: fork, compilação no Linux (WSL) e no Windows (MSYS2 UCRT64), README e identidade
   do projeto, este plano.
1. **Núcleo** (`core.lua`): estruturas de malha e objeto, primitivas, UV automático, operações de
   modelagem e o **mesmo formato de texto** do modelo (para importar os modelos já feitos). Testes
   gtest comparando com os resultados da versão Lua.
2. **Modelo no documento**: guardar o modelo 3D no arquivo do sprite (um bloco próprio, que outros
   leitores ignoram) e importar os modelos dos arquivos da versão anterior.
3. **Renderização**: rasterizador por software (textura por frame, sombreamento, wireframe, raio X),
   câmera e projeção.
4. **Visão 3D numa aba**: `WorkspaceView` própria; navegação (órbita, pan, zoom, teclado numérico,
   vistas), seleção (vértice, aresta, face, objeto), G / R / S / E, gizmos, cursor 3D, orientações,
   snap, grade e espelho.
5. **Pintura e UV**: pintar no modelo com as ferramentas do programa; UV Editing numa aba ao lado.
6. **Barra lateral (N), menus pop-up e Outliner**.
7. **Animação** (`anim.lua` + `anim_ui.lua`): modos, timeline, keyframes, hierarquia, ossos, pesos,
   IK, Graph Editor, faixas, rosto estilo PS1.
8. **Câmeras**: objetos câmera, Camera View, Lock Camera to View, Render Region, Viewport Render,
   Camera Preview.
9. **Exportação**: OBJ, render para os frames do sprite, turntable.
10. **Acabamento**: manual do usuário (PT e EN), pacotes para Windows e Linux.

## Progresso

| Fase | Estado |
|---|---|
| 0. Base | Pronta. Compila no Linux (WSL); os testes antigos do próprio LibreSprite em `src/doc` não compilam mais (compilar só os alvos `libresprite` e `*_tests` do model3d). |
| 1. Núcleo | Pronta. Malha, objetos, primitivas, formato de texto, loops e loop cut, UV automático (ilhas, empacotamento, projeções, transformar UV, remapear textura), extrusão, duplicar, espelho, solda, preencher, inverter, pontos na superfície, exportação OBJ. 15 testes comparando com a versão Lua. |
| 2. Modelo no documento | Pronta. O texto do modelo fica no `doc::Sprite` (`model3d()`), muda com desfazer/refazer (`cmd::SetModel3d`) e é salvo no `.ase3d` num bloco próprio (0x2F3D). Arquivos da versão por script (propriedades `polyprite`, inclusive o modelo dividido em partes) são importados. 2 testes. |
| 3. Renderização | Rasterizador pronto (`render.*`): câmeras de órbita, ortográfica e de eixo, lente, roll, shift, recorte perto/longe, textura com perspectiva, sombreamento em 16 níveis, buracos, cor por face, contorno. Igual à versão Lua pixel a pixel em 7 cenas. |
| 4. Visão 3D | Pronta. A aba "3D" do sprite já funciona no programa: **Arquivo > New 3D Model** (textura de 128x128 com um cubo) e **Ver > 3D View** (Ctrl+Shift+M; um sprite sem modelo ganha um cubo). A aba fica ligada ao sprite: desfazer, refazer, comandos e quadro atual continuam valendo para ele; cada mudança é um passo de desfazer, e a textura acompanha o desenho do sprite. Teste dentro do programa sem tela: `tests/model3d/run-app-tests.sh`. O núcleo do editor (`editor.*`, `canvas.*`) não depende da interface: visão de órbita, vistas do teclado numérico com giro suave, orbitar, arrastar a vista, zoom, enquadrar; Object Mode e Edit Mode (vértice, aresta, face), clique, Shift+clique, seleção por caixa, X-ray, vínculo (L); G/R/S com trava de eixo e cancelamento, arrastar faces, extrusão (E), loop cut (Ctrl+R) com deslize, apagar, duplicar, juntar, separar, preencher (F), inverter, solda, espelhar, girar 90°, empurrar com as setas, UV automático/desdobrar/projetar; desenho do piso, do modelo, do contorno da seleção, dos vértices, do cursor 3D e da prévia do loop cut; gizmo de mover/girar/escalar/todos/desligado (T alterna; botão direito ou Esc cancela o arraste), gizmo de navegação com as bolinhas dos eixos (clique vira a vista) e cursor 3D com Shift+botão direito; barra no topo da visão (modo com menu, vértice/aresta/face, menus Add, Object/Mesh e UV, snap, grade, X-ray e sombreamento) e barra do gizmo à esquerda, com menus nativos do programa; Shift+A abre o menu Add no mouse; orientações da transformação (Global, Local, Normal, Gimbal, View, Cursor, Parent) no gizmo e na trava X/Y/Z (1º toque: orientação escolhida, 2º: Global, 3º: solta), com snap ao longo dos eixos inclinados; pivô (seleção, origem, cursor 3D); espelho X/Y e Z com deslocamento, aplicado ao mover, girar, escalar, extrudar, apagar, duplicar, preencher, juntar, inverter, empurrar e loop cut (o anel espelhado é cortado junto), com os planos desenhados no piso e no modelo; as opções da vista ficam salvas nas preferências. 15 testes guiados por mouse e teclado, com capturas em PNG. |
| 5. Pintura e UV | Pronta. A ferramenta ativa do programa decide o clique na visão 3D: lápis e as outras de pintar pintam, a borracha apaga, o balde preenche (a área da mesma cor dentro do UV da face, ou as faces selecionadas no Edit Mode), o conta-gotas pega a cor (botão direito: cor de fundo), a mão arrasta a vista e a lupa aproxima. Pinta na camada e no quadro ativos com o pincel e as cores do programa; o espelho pinta o outro lado; cada traço é um passo de desfazer e a prévia aparece na hora. **UV Editing** (botão na barra ou Ver > 3D UV Editing) abre num painel à direita: a textura com os UVs, seleção de faces ou de cantos (com os cantos no mesmo lugar), caixa de seleção, mover UVs em texels inteiros (Esc cancela), pan, zoom no mouse, Home enquadra e as mesmas ferramentas de pintura. O núcleo é testado com mouse simulado; a pintura no sprite só é testada por compilação, porque os scripts do programa não simulam o mouse. 17 testes do editor e o teste do programa abre e fecha o UV Editing. |
| 6. Barra lateral e Outliner | Pronta. **Barra lateral (N)** no lado direito da visão 3D, com as abas Item, Tool e View: nome do objeto; localização, rotação, escala e dimensões (centro da seleção no Edit Mode, limites no Object Mode); dados da malha; modo, seleção, gizmo, pivô, orientação, snap, grade, espelho e lados das formas redondas; projeção, lente, clipping, distância, cursor 3D (posição e rotação) com os botões de cursor, X-ray, sombreamento, wireframe e os painéis. Arrastar um número muda o valor (um passo de desfazer); clicar sem arrastar pede o número; as escolhas abrem menus nativos. **Outliner** (Ver > 3D Outliner, ou o botão na aba View) num painel à direita: View Layer (cena, objetos com a malha, câmeras), Data Blocks (categorias com o número de usuários) e Orphan Data (nomes de objetos apagados) com Purge; seleção ligada à visão 3D (clique, Ctrl, Shift, caixa, A / Alt+A, setas), abrir e fechar níveis (seta, Shift+seta, Numpad +/-, Home, ponto), busca, renomear (F2 ou duplo clique, nomes únicos), apagar (X), menu do botão direito, câmera ativa; colunas de olho, câmera de render e seleção (Ctrl+olho isola, Shift inclui os filhos). Na visão 3D, H esconde os objetos selecionados, Shift+H os outros e Alt+H mostra todos. A hierarquia (pai e filho) e arrastar itens no Outliner entram com a fase 7, porque ficam nos dados da animação. 19 testes do editor e o teste do programa abre e fecha o Outliner. |
| 7. Animação | Pronta. **Núcleo** (`anim.*`, sem interface): matrizes, canais com Bezier, keyframes de localização, rotação e escala, hierarquia de objetos e de ossos, ossos com pose, IK (cadeia, pole, stretch, limites, planos 2D, influência), Auto IK, pesos (automáticos e pintados, skinning linear), expressões estilo PS1 (células de UV), visibilidade com keyframes e faixas (actions); mesmo formato de texto da versão Lua, conferido byte a byte e na pose de 12 frames. **Editor**: Pose Mode (Ctrl+Tab), Bone Edit e Weight Paint no menu de modo; clicar em ossos e objetos, G / R / S com trava de eixo, I / Alt+I, Alt+G / Alt+R / Alt+S, Auto Keying, Ctrl+P / Alt+P (objetos e ossos); Shift+A, E (extrudar), G, X nos ossos; pincel de pesos (Shift tira); ossos desenhados nos 5 formatos, com nomes e wireframe; **linha do tempo** embaixo da vista (botões, quadro, diamantes dos keyframes, arrastar keyframes, setas e Space toca no tempo de cada quadro do sprite); a vista 3D segue o quadro do editor do sprite; aba **Anim** na barra lateral (modo, quadro, interpolação, faixas, pai, visibilidade, armature, osso com IK e limites, pesos, expressões). **Auto IK** ao arrastar um osso (comprimento da cadeia e plano 2D), **Graph Editor** acima da linha do tempo (canais, curvas, arrastar keyframes em valor e quadro, T troca a interpolação, clicar muda o quadro), H / Alt+H escondem e mostram objetos a partir do quadro, "Parent to Bone, Rigid". **Outliner**: objetos na hierarquia (arrastar um item sobre outro cria o pai; sobre a cena, tira), Armature com os ossos em árvore, expressões sob o objeto, faixa ativa; Data Blocks com Actions (usuários e escudo de fake user), Armatures e Expressions; Orphan Data e Purge incluem faixas sem uso e expressões sem faces; renomear e apagar ossos, faixas e expressões. A fonte pequena ganhou as letras. 24 testes do editor e 4 da animação. |
| 8. Câmeras | Pronta. **Núcleo** (`camera.*`): base e posição da câmera, rolagem (roll), keyframes de posição, rotação e lente com transição suave, vista e render pela câmera em qualquer quadro. **Editor**: Shift+A > Camera (alinhada à vista, nomes únicos), clicar para selecionar, G / R / S (mover, girar em torno do olho, tamanho) com gizmo e trava de eixo, I / Alt+I, X apaga; **Camera View** (Numpad 0) com moldura, nome, resolução e passepartout, Ctrl+Numpad 0 (câmera ativa), Ctrl+Alt+Numpad 0 (alinhar à vista), **Lock Camera to View**; **Render Region** (Ctrl+B / Ctrl+Alt+B, recortar ou não); aba Item com as propriedades da câmera e aba View com Camera e Output (resolução, render de imagem, animação ou keyframes). **Programa**: painel **Camera Preview** (Ver > 3D Camera Preview ou aba View) com o que a câmera ativa vê ao vivo, seletor de câmera, **Capture Image** e **Render Animation**; o render cria um sprite novo, quadro a quadro, com a posição e a lente de cada quadro e a duração dos quadros. Comando `Model3DAction` (ação da visão 3D por id) para scripts e atalhos. O Outliner seleciona a câmera na visão 3D. 26 testes do editor e o teste do programa adiciona uma câmera, abre o painel, entra na Camera View e captura um quadro. |
| 9. Exportação | Pronta. Exportação glTF/GLB, FBX 7.4, DAE, OBJ, STL e PLY, com materiais/texturas (sprites próprios dos materiais embutidos ou como PNG), armadura/ações no glTF/GLB/FBX, opções de objetos selecionados, só malhas ou só armadura. **Render Turntable** (órbita completa de 24 quadros em volta do modelo, pela vista atual) na aba View > Output. |
| 10. Acabamento | Pronta. Manuais PT/EN e catálogo de funcionalidades atualizados (arquivo de modelo `.ase3d`), pacotes Windows e Linux gerados a partir desta árvore, versão `1.0.0` e release `v1.0.0`. |

## O que depende do usuário

- **Repositório no GitHub**: pronto — <https://github.com/SauloDanielArts/Libre-3D-Modeler>.
- **Dependências no WSL**: instaladas (12/12/2026):

      sudo apt-get install cmake g++ libfreetype6-dev libgif-dev libgtest-dev libjpeg-dev libpixman-1-dev libpng-dev libsdl2-dev libsdl2-image-dev libtinyxml2-dev libnode-dev ninja-build zlib1g-dev libarchive-dev

- **Windows**: instalar o MSYS2 (ambiente UCRT64), que o LibreSprite usa para compilar no
  Windows. O disco C: tem pouco espaço livre (cerca de 7 GB).
