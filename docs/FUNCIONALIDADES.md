# Funcionalidades do Libre 3D Modeler

*English version: [FEATURES.md](FEATURES.md).* Para aprender a usar, veja o
[Manual do usuário](MANUAL-DO-USUARIO.md).

O Libre 3D Modeler é um editor de pixel art com um editor 3D low-poly embutido. Cada sprite pode
guardar um modelo 3D que usa o próprio sprite como textura. Assim você modela, faz o UV, pinta no
modelo com as ferramentas de pixel art, monta ossos, anima e renderiza o resultado de volta em
quadros do sprite, sem sair do programa.

Este catálogo lista o que a **versão 1.0** faz. O andamento detalhado está em
[model3d/PLANO-MIGRACAO.md](model3d/PLANO-MIGRACAO.md).

## Sumário

1. [Editor de pixel art (2D)](#1-editor-de-pixel-art-2d)
2. [Modelo 3D no sprite](#2-modelo-3d-no-sprite)
3. [Visão 3D e navegação](#3-visão-3d-e-navegação)
4. [Seleção](#4-seleção)
5. [Transformações e gizmo](#5-transformações-e-gizmo)
6. [Modelagem](#6-modelagem)
7. [UV e pintura na textura](#7-uv-e-pintura-na-textura)
8. [Barra lateral (N)](#8-barra-lateral-n)
9. [Outliner](#9-outliner)
10. [Animação](#10-animação)
11. [Câmeras e render](#11-câmeras-e-render)
12. [Importação e exportação](#12-importação-e-exportação)
13. [Scripts e automação](#13-scripts-e-automação)
14. [Atalhos principais](#14-atalhos-principais)
15. [Brush Manager](#15-brush-manager)
16. [Idiomas](#16-idiomas)
17. [Qualidade e testes](#17-qualidade-e-testes)
18. [Tablets Android (experimental)](#18-tablets-android-experimental)

## 1. Editor de pixel art (2D)

O programa mantém todas as ferramentas do editor em que se baseia:

- Sprites com camadas, quadros (frames), tags de animação e cels.
- Ferramentas de pixel art: lápis, borracha, balde, conta-gotas, linhas, curvas, formas,
  spray, contorno preenchido, polígono, modo de sombreamento e desenho lado a lado (tiled).
- Paletas prontas ou próprias, modos RGB, indexado e tons de cinza.
- Onion skin e pré-visualização da animação em tempo real.
- Vários sprites abertos ao mesmo tempo, em abas.
- Abrir e salvar vários formatos (ASE, PNG, GIF, JPEG, WEBP, BMP, PCX, TGA, FLIC, folhas de sprites).
- **Pincéis animados**: **Editar > Novo Pincel Animado** pega a seleção em cada quadro (os quadros
  selecionados na timeline, ou todos). Na barra de contexto, *carimbar nos próximos quadros* põe os
  quadros do pincel, com um clique, neste quadro e nos seguintes (um passo de desfazer); *próximo
  quadro ao longo do traço* troca o quadro a cada carimbo do traço, a um tamanho de pincel um do
  outro. As cores seguem a opção de padrão do pincel: *Paint brush* mantém as cores do pincel onde
  você clica.
- Modo de mistura de camada **Erase** (**Propriedades da Camada**): o que é pintado na camada deixa
  transparentes as camadas abaixo dela, sem alterá-las, como uma máscara.
- **Caneta** (**Editar > Preferências > Caneta**): o botão lateral pode ser o clique direito,
  pintar com a cor de fundo, pegar a cor de primeiro plano ou de fundo, apagar ou rolar a tela; a
  ponta de borracha apaga ou age como a ponta. Windows (Windows Ink e Wintab), Linux e Android.

A documentação dessas ferramentas é a do projeto original (menu **Ajuda > 2D Editor
Documentation**).

## 2. Modelo 3D no sprite

- **Arquivo > New 3D Model** cria um sprite com textura de 128 x 128 e um cubo.
- **Ver > 3D View** (Ctrl+Shift+M) abre a visão 3D de qualquer sprite. Um sprite sem modelo
  ganha um cubo.
- O modelo fica dentro do sprite e é salvo no arquivo `.ase3d` (o mesmo formato, com a extensão
  própria dos modelos 3D, para não confundir com sprites comuns de outros editores da família).
- O programa abre arquivos `.ase3d` pelo gerenciador de arquivos (clique duplo ou **Abrir com**): o
  instalador, o pacote Linux e o app Android registram o tipo, e o programa o registra de novo ao abrir.
- Cada mudança no modelo é um passo de desfazer e refazer do sprite.
- A textura acompanha o desenho do sprite no quadro atual.
- Arquivos feitos com a versão antiga por script (extensão Model Maker 3D) são importados.

## 3. Visão 3D e navegação

A visão 3D abre numa aba ao lado do editor do sprite.

- **Orbitar**: botão do meio. **Arrastar a vista**: Shift + botão do meio. **Zoom**: roda do mouse.
- **Vistas do teclado numérico** (ou números do teclado): 1 frente, 3 direita, 7 topo; com Ctrl,
  trás, esquerda e baixo; 5 alterna perspectiva e ortográfica. O giro até a vista é suave.
- **Home** ou **ponto** enquadram a seleção (sem seleção, o modelo todo).
- **Gizmo de navegação** no canto: as bolinhas dos eixos viram a vista.
- **Cursor 3D**: Shift + botão direito o coloca; Shift+C o devolve à origem.
- **Sombreamento**: Solid, Flat (só a textura) e Wireframe; **X-ray** (Z); sobreposição
  **Face Orientation** (frente azul, verso vermelho).
- Piso de referência sempre na origem (0, 0, 0): **grade de linhas** com o eixo X em vermelho e o Y
  em verde (padrão) ou **xadrez** (menu de sombreamento ou "Checkerboard Floor" na barra lateral);
  a grade de snap pode ser maior ou menor ou ter um tamanho escolhido. O piso à frente de um modelo
  (um modelo que passa abaixo do chão) é desenhado por cima dele, e o modelo fica "dentro" do piso.
- As opções da vista ficam salvas nas preferências.
- **Os painéis abertos seguem o foco**: ao trocar para outro modelo 3D, os painéis abertos de UV
  Editing, Outliner e Camera Preview passam para ele (os mesmos painéis, novo modelo), então
  mostram sempre o projeto em foco.

## 4. Seleção

- **Object Mode** e **Edit Mode** (Tab), com seleção de **vértice, aresta ou face** pelos botões da
  barra do topo ou pela aba Tool.
- Clique seleciona; Shift + clique acrescenta ou tira.
- **Seleção por caixa**: arrastar no vazio.
- **A** (ou Ctrl+A) seleciona tudo; **Alt+A** nada; **L** seleciona o que está ligado.
- **Loops, como no Blender** (Edit Mode): **Alt+clique** numa aresta seleciona o **loop de
  arestas**, **Ctrl+Alt+clique** o **anel de arestas**, e com **Shift** o loop é acrescentado (ou
  tirado, quando já está todo selecionado). No modo de seleção de faces, Alt+clique perto da borda
  de uma face seleciona o **loop de faces** que segue para aquele lado. **Mesh > Select > Edge
  Loops / Edge Rings** estende as arestas selecionadas. A seleção é de vértices, então um anel
  mostra também as arestas entre os seus degraus.
- **H** esconde os objetos selecionados, **Shift+H** os outros e **Alt+H** mostra todos.
- No **Edit Mode**, H esconde as faces que a seleção toca (um vértice, aresta ou face
  selecionado), Shift+H as faces não selecionadas e Alt+H mostra de novo, selecionadas; vértices e
  arestas que só estão em faces escondidas somem junto. Ficam escondidas (salvas) até serem
  mostradas; o Object Mode mostra tudo. Também nos menus Object e Mesh (Hide Selected / Hide
  Unselected / Reveal Hidden).

## 5. Transformações e gizmo

- **G / R / S**: mover, girar e escalar. **X / Y / Z** travam um eixo; Shift + eixo trava o plano.
  Clique ou Enter confirma; botão direito ou Esc cancela.
- **Gizmo** de mover, girar, escalar ou todos juntos (T alterna), com setas, anéis e quadrados de
  plano.
- **Orientações da transformação**: Global, Local, Normal, Gimbal, View, Cursor e Parent. Elas
  valem no gizmo e nas travas X/Y/Z (1º toque: a orientação escolhida; 2º: Global; 3º: solta),
  para malhas, câmeras (Local: os eixos da própria câmera) e bones (Local: os eixos do bone,
  também no Bone Edit).
- **Menu Mesh** em submenus, como no Blender (Transform, Extrude, Deform, Split, Merge, Normals,
  Select, Show/Hide), para caber em telas pequenas.
- **Uma ferramenta de malha por vez**: iniciar uma ferramenta encerra o Poly Build e o Loop Cut.
- **Gizmo e G/R/S nos ossos**: no Pose Mode movem, giram e escalam os ossos e objetos selecionados
  (o gizmo acompanha o osso); no Bone Edit movem, giram e escalam as juntas. Local, Gimbal e Parent
  seguem o osso ou objeto ativo posado. Os eixos **Local** de um osso têm o **Z ao longo do osso,
  da base para a ponta** (a extremidade menor), no Pose Mode e no Bone Edit.
- **Eixos do objeto**: cada objeto de malha guarda seus próprios eixos, que giram junto quando ele
  é rotacionado (R, gizmo, barra lateral, giros de 90°) e são salvos com o modelo. Local e Gimbal
  (e Normal no Object Mode) usam os eixos do objeto ativo; Parent usa os do pai.
- **Ferramenta inicial**: o painel de modelo 3D abre com a ferramenta de seleção e o gizmo Move ativos.
- **Pivô**: centro da seleção, origem ou cursor 3D.
- **Snap** na grade (Ctrl inverte), inclusive ao longo de eixos e planos inclinados.
- **Espelho X / Y e Z** com deslocamento (como o modificador Mirror do Blender): mover, girar,
  escalar, extrudar, apagar, duplicar, preencher, juntar, inverter, empurrar e o **loop cut**
  (o anel espelhado é cortado junto e desliza no sentido espelhado) valem para os dois lados.
  **Merge Distance** (aba Tool): vértices espelhados a essa distância do plano são soldados
  nele. **Clipping**: vértices param no plano em vez de atravessá-lo ao mover. **Bisect Mirror
  Plane** (menus Mesh/Object): corta as faces no plano do espelho, remove o lado de lá e
  preenche a abertura.
- **Setas do teclado** empurram a seleção um passo da grade.

## 6. Modelagem

- **Primitivas** (Shift+A): cubo, plano, parede, pirâmide, cilindro, cone, prisma e esfera, com
  número de lados ajustável. Ao criar uma, um **painel flutuante** (como o painel do operador no
  Blender) permite ajustar na hora as propriedades dela — Size; em cilindro/cone/prisma,
  Vertices, Radius e Depth (no cone, Radius 2 trunca a ponta); na esfera, Segments, Ring Count e
  Radius — até a próxima edição, que o fecha. Os valores se editam no próprio painel (clique, digite, Enter).
- **Extrudar** (E), **Loop Cut** (Ctrl+R) com deslize, **Preencher** (F), **Apagar** (X),
  **Duplicar** (Shift+D ou Ctrl+D), **Juntar** (Ctrl+J), **Separar** (P).
- **Variantes da extrusão** (Alt+E): Extrude Region, Region Along Normals (ao longo das normais),
  Individual Faces (cada face), Edges (arestas) e Vertices (vértices); o E sozinho extruda
  arestas ou vértices soltos quando nenhuma face inteira está selecionada.
- **Botões das ferramentas** no Edit Mode: uma coluna à esquerda da visão 3D, abaixo dos botões
  do gizmo (mover / girar / escalar), com Extrude, Inset, Bevel (arestas / vértices), Loop Cut, Knife, Poly Build, Smooth,
  Edge Slide, Vertex Slide, Shrink/Fatten, Rip e Rip Fill; a ferramenta ativa fica acesa e o mouse
  parado num botão mostra o nome, o atalho e o que ela faz. Numa visão baixa a coluna se divide.
- Ferramentas que seguem o mouse (clique: confirma; botão direito / Esc: cancela):
  - **Inset Faces** (I): um anel de faces dentro da borda da seleção, mais grosso quando o
    mouse vai em direção ao centro; I de novo: cada face.
  - **Bevel** (Ctrl+B arestas, Ctrl+Shift+B vértices): mais largo quando o mouse se afasta; a roda ou +/- adicionam segmentos
    arredondados; V alterna arestas / vértices.
  - **Knife** (K, faca): clique os pontos do corte, Enter corta as faces visíveis ao longo da
    linha, Backspace tira o último ponto, Z corta através do modelo todo.
  - **Poly Build** (menu Mesh): Ctrl+clique perto de uma aresta de borda cria uma face até o
    mouse, Ctrl+clique num vértice preenche até ele, Shift+clique apaga uma face, o clique simples
    seleciona e move, Esc sai.
  - **Smooth Vertices** (menu Mesh, suavizar): o mouse define a força e a roda as repetições.
  - **Edge Slide** (G G) e **Vertex Slide** (Shift+V): deslizam pelas faces / arestas ao lado.
  - **Shrink/Fatten** (Alt+S): encolhe / engorda ao longo das normais.
  - **Rip** (V) e **Rip Fill** (Alt+V): a seleção se rasga (o lado mais perto do mouse se move);
    com Rip Fill uma face fecha a abertura.
- Faces que não são convexas (depois de um corte da faca) são desenhadas e exportadas certas.
- **Menu Merge** (como o do Blender): **Merge at Center**, **Merge at Cursor** (o cursor 3D),
  **Merge First** e **Merge Last** (o primeiro/último vértice selecionado), **Collapse Edges and
  Faces** (arestas selecionadas colapsam ao ponto médio, faces ao centro) e **Weld by Distance**
  (a distância é ajustável na aba Tool, em Weld Distance). Todos respeitam o espelho ativo.
  **Inverter normais** (Shift+N), **Dupla face**.
- **Recalcular normais para fora** (Alt+Shift+N) / **para dentro**: cada parte conectada recebe um
  sentido único e todas as suas faces passam a apontar para fora (ou para dentro); vale para as
  faces selecionadas ou, no Object Mode, para os objetos selecionados (menus Mesh e Object).
- **Girar 90°** e **Espelhar** a seleção.
- Arrastar uma face com o mouse a move direto.
- **Shade Smooth / Shade Auto Smooth / Shade Flat** (menu Object, aba Modifiers, ou
  **Mesh > Shading** para as faces selecionadas): numa face suave, a luz varia ao longo dela, pelas
  faces em volta de cada canto, nos mesmos 16 níveis do sombreamento plano. O Auto Smooth mantém
  duras as quinas mais fechadas que o seu ângulo (30° por padrão, ajustado na aba Modifiers). As
  normais suaves vão para as exportações glTF, GLB, FBX, OBJ, DAE e PLY. Salvo com o modelo.
- **Modificadores** (aba **Modifiers**, ou **Object > Add Mirror / Subdivision / Boolean Modifier**): o
  modelo guarda as faces como são editadas, e a vista 3D, os renders e as exportações mostram o
  resultado. Cada objeto tem a sua lista, aplicada em ordem; cada modificador pode aparecer ou não
  na vista e no render, subir ou descer, ser **aplicado** (o resultado vira as faces do modelo) ou
  removido. Salvo com o modelo, com desfazer.
  - **Mirror**: uma cópia espelhada do objeto nos eixos X, Y e / ou Z dele, pela origem dele
    (**Center to 3D Cursor** a muda). **Merge** junta os vértices do plano, **Bisect** corta antes a
    metade do lado de menos (**Flip**: a do lado de mais), **Clipping** mantém no plano os vértices
    que estão nele e para os outros no plano, no Edit Mode, e **Mirror Bones** dá à cópia os ossos do
    outro lado (`.L` / `.R`, `_L` / `_R`, `Left` / `Right`).
  - **Subdivision Surface** (Catmull-Clark): arredonda o objeto criando faces, com um nível para a
    vista (0 a 4) e outro para renders e exportações (0 a 6). As UVs são cortadas em linha reta, e
    as texturas de pixel art não deformam; os pesos dos ossos e os materiais seguem as faces novas.
  - **Boolean**: o objeto cortado por outro objeto (**Difference**), unido a ele (**Union**) ou só a
    parte dentro dos dois (**Intersect**). O outro objeto (o operando) é escolhido na aba (por padrão,
    outro objeto selecionado) e continua editável; **Hide Operand** o esconde na vista e no render.
    As faces cortadas mantêm UVs, material e pesos dos ossos; as faces vindas do operando ficam com
    o material dele. Os dois objetos precisam ser fechados. O corte gera mais faces, menores.
  - Os modificadores agem no modelo em repouso, e a pose (ossos) move o resultado. Cliques e
    pintura numa face criada pelos modificadores vão para a face de onde ela veio.

## 7. UV e pintura na textura

- **UV automático** do modelo todo (U), **Desdobrar** a seleção e **Projetar da vista**.
- **Pixel Density** (densidade de pixel, aba Tool): quantos pixels de textura uma unidade do modelo
  recebe (o tamanho de um pixel no modelo). Fica salva no modelo e é usada por toda UV nova
  (formas novas, extrusões, desdobramentos). **Presets**: Chunky 8, Standard 16, Fine 32, Detailed
  64. **UVs Now** mede a densidade que as UVs da seleção (ou do modelo inteiro) têm, e **Use the
  Density of the UVs** a adota. **Needed** mostra o tamanho de textura que cada material precisa
  nessa densidade (**Default Material**: as faces sem material, só os UVs delas).
- **Pixel Art Unwrap** (aba Tool ou menu UV): deita as faces selecionadas (ou todas) planas, no
  formato real, na densidade: faces num mesmo plano ficam juntas, faces inclinadas não são
  achatadas, nenhum pixel estica e o alto do mundo fica para cima. Nunca encolhe as UVs: quando
  não cabem, diz o tamanho necessário. **Fit Texture and Unwrap** aumenta o sprite de textura de
  cada material para esse tamanho (nunca diminui) e desdobra o modelo inteiro num passo de
  desfazer. Faces que dividem um sprite de textura dividem o espaço dele; a pintura acompanha as
  novas UVs.
- **Grupos de UV** (menu UV, Edit Mode), guardados no arquivo e mantidos por todo Pixel Art Unwrap:
  - **Stack UVs** (empilhar): as faces selecionadas vão para um mesmo lugar da textura e pintam
    os mesmos pixels (os dois lados de um caixote, as rodas de uma carroça). **Unstack UVs** as
    tira do grupo (as UVs ficam).
  - **Keep UVs Together (Join)** (manter juntas): faces vizinhas de planos diferentes viram uma
    ilha só, desdobrada pelas arestas que dividem (também faces que só se tocam, com os cantos não
    soldados na malha); uma seleção em vários pedaços vira um grupo por pedaço, e uma face que não
    toca nenhuma das outras fica de fora. **Release Joined Faces** as solta (as UVs ficam).
  - **Select Linked UV Faces** adiciona à seleção as faces empilhadas ou unidas com as selecionadas.
  - O painel **Pixel Density** lista as **Stacked Faces** e as **Joined Faces**: cada grupo
    seleciona as faces dele, as adiciona à seleção ou é desfeito; **Unstack All Faces** e
    **Release All Joined Faces** desfazem todos os grupos.
- **Texture Edges** (bordas da textura, no painel Pixel Density), para nenhuma emenda aparecer onde
  uma ilha de UV termina:
  - **Dilate Selected Layer** preenche os texels transparentes em volta da arte da layer
    selecionada no sprite do material ativo (no frame selecionado) com a cor do texel pintado mais
    próximo; **Dilate Whole Texture** faz isso com o que todas as layers visíveis mostram, numa
    layer nova (**Dilation**) por baixo das outras, e a arte fica como está. **Dilation Radius**
    diz até onde as cores chegam; **Dilation Crop** antes limpa os texels pintados a essa
    distância de um transparente (uma borda suave ou suja) e os preenche de novo com o que está
    mais para dentro. Um passo de desfazer.
  - **Fill Bleed** (sangria, de 0 a 16 texels): o balde no modelo, e o preenchimento das faces
    selecionadas, vão essa distância além da borda das faces, sem nunca pintar as outras faces da
    mesma textura.
- Quando as UVs mudam, a pintura vai junto **em todos os quadros** (inclusive os quadros de arte),
  e cada sprite de textura só com as faces que o usam.
- Girar, espelhar, aumentar e diminuir UVs; remapear a textura quando o UV muda.
- **UV Editing** (botão na barra ou **Ver > 3D UV Editing**) num painel à direita: os UVs sobre o
  **sprite de textura do material ativo** (no tamanho dele; nenhum para o material padrão),
  seleção de faces ou de cantos, caixa de seleção, mover UVs em texels inteiros, zoom e pan. A
  pintura aparece na hora, durante o traço, no UV Editing e no modelo.
- **Modos do UV Editing** (botão **Mode** no topo do painel):
  - **UV**: selecionar e mover UVs (faces ou cantos), como acima. As ferramentas de pintura
    (lápis, borracha, balde) não alteram nada aqui: elas pintam no modo **Paint**. O conta-gotas pega cores.
  - **Paint**: o sprite de textura do material ativo no próprio editor de sprites 2D do programa
    (sem material ativo, uma mensagem pede para atribuir um), com os UVs desenhados por
    cima (as faces selecionadas em laranja). Todas as ferramentas funcionam como no editor de
    sprites: lápis, borracha, linha, curva, retângulo, elipse, contorno, polígono, spray, blur,
    jumble, balde, conta-gotas, seleções, mover, texto, simetria, pincéis e tintas, zoom, rolagem
    e a timeline. Cada traço é um passo de desfazer e a visão 3D mostra o traço enquanto ele é
    desenhado. O painel abre sempre no modo UV: só o botão **Mode** troca para Paint. Depois de
    um clique no painel, o editor 2D recebe o teclado:
    os atalhos das ferramentas (B, E, G, U, L...), Alt, Shift, Espaço, as setas e Enter funcionam
    como na aba do sprite (as teclas de UV só no modo UV). Uma layer com o olho desligado também
    fica oculta aqui e não é pintada (como na visão 3D); o sprite de textura mantém a paleta que o
    programa mostra (nunca uma feita das cores da arte, que tomava o lugar das cores depois de um
    desfazer). Selecionar um objeto (ou faces), ou atribuir um material, torna o material dele o
    ativo: o painel e a pintura vão para o sprite dele. A textura fica centralizada no painel
    quando ele muda de tamanho.
- **Pintar no modelo**: a ferramenta ativa do programa decide o clique na visão 3D. Também
  funciona no Pose Mode e no Bone Edit, sobre o modelo posado. Só faces com material recebem
  tinta (o sprite de textura do material); faces sem material usam o material padrão, um cinza
  fixo que não é pintado, e uma mensagem pede para atribuir um material antes.
  - Lápis e as outras ferramentas de pintar pintam; a borracha apaga.
  - O balde preenche a área da mesma cor dentro do UV da face, ou as faces selecionadas.
  - O conta-gotas pega a cor (botão direito: cor de fundo).
  - A mão arrasta a vista e a lupa aproxima.
- A pintura usa o pincel, as cores, a camada e o quadro ativos; o espelho pinta o outro lado.
- **Só o objeto selecionado recebe tinta** (no Edit Mode, os objetos em edição): traços, balde e
  espelho param nas bordas dele, e ele mantém o contorno pontilhado durante a pintura. Sem nada
  selecionado, começar a pintar na malha de um objeto o seleciona e o torna o **objeto ativo**.
- Os planos do **espelho** e onde cortam o modelo também aparecem durante a pintura.
- Os **pincéis de textura** do Brush Manager também funcionam no modelo: traços e balde pintam o
  tile do pincel alinhado à origem da textura, igual ao 2D, e tiles de uma cor só usam a cor
  principal. A borracha usa só o formato da ponta.
- **UV > Paint Faces with Brush** pinta as faces selecionadas (ou todas, se nenhuma) com o pincel.
- Com uma ferramenta de pintura, o **contorno do pincel** aparece sobre a superfície, no tamanho que ele
  vai pintar naquela face, e uma **cruz** marca o ponto da malha sob o cursor. O balde e o conta-gotas
  mostram só a cruz.

### Materiais

Os materiais funcionam como os do Blender e das engines de jogos (glTF PBR, Unity, Godot), de um
jeito simples para pixel art: **cada material tem o seu próprio sprite de textura** (as layers do
sprite do modelo não são texturas).

- Uma face tem um material, ou nenhum: aí usa o **material padrão**, um cinza neutro fixo só para
  ver a forma; ele não pode ser editado nem pintado. O sprite do próprio modelo (o que a
  timeline mostra para ele) não aceita layers novas: New Layer, New Layer Set e Duplicate Layer ficam
  desligados ali; a arte vai para os sprites próprios dos materiais. Esse sprite fica na memória
  como o editor ligado à vista 3D e **não abre aba 2D**: um modelo novo ou importado mostra só a
  aba 3D, até que o sprite de textura de um material seja aberto.
- **New Material** pergunta o **tamanho da textura** (tamanhos prontos de 16×16 a 2048×2048, o
  tamanho do sprite do modelo ou um personalizado) e cria o material e o seu sprite nesse
  tamanho, preenchido com a cor base, num passo de desfazer; **Duplicate Material** copia o sprite também;
  apagar um material (ou **Remove Unused**) tira o sprite dele do arquivo.
- **Base Color**: a cor (R G B e opacidade A) multiplica o **sprite de textura**; branco deixa a
  textura como foi pintada.
- **Blend Mode**: **Opaque**, **Alpha Clip** (texels abaixo do limite viram buracos: folhas,
  cercas, cabelo) ou **Alpha Blend** (translúcido). Um **material novo usa Alpha Blend**: a
  transparência da textura aparece no modelo, pixels apagados viram buracos e pixels
  semitransparentes se misturam com o que está atrás (essas faces são desenhadas por último, da
  mais distante para a mais próxima).
- **Backface Culling** esconde o verso das faces; **Unlit** mostra a textura como foi pintada, sem
  luz nem sombra (`KHR_materials_unlit` no glTF).
- **Metallic**, **Roughness**, **Normal Map** (uma layer, com a intensidade), **Emission** (cor,
  intensidade e uma layer de mapa de emissão): mostrados ou guardados para as engines.
- **Texture Filter**: **Nearest** (pixels nítidos, o padrão) ou **Linear**; **Extension**:
  **Repeat**, **Clamp** ou **Mirror** além da borda da textura.
- Pintar uma face com material pinta o sprite de textura dele; uma face sem material não é
  pintada. A animação 3D guarda a sua própria quantidade de quadros no modelo, separada dos quadros
  do sprite; ao trocar o quadro ativo do sprite na timeline 2D, ele vira uma chave de arte na
  timeline 3D. **Key Sprite Frames** na aba Material desliga essa gravação automática.
- **A lista**: cada material é uma linha com **miniatura** da textura (vezes a cor), o **ativo**
  destacado, o **uso** (quantas faces e quais objetos, ou "não usado") e, quando tem chaves, os
  **quadros de arte** que mostra; um ponto laranja marca os materiais que a seleção usa.
- **Art Timeline** (timeline de arte): cada material pode mostrar o seu próprio quadro do sprite.
  **Art Frame** é o quadro do sprite de textura mostrado no quadro atual da animação; mudá-lo (ou
  **Key Art Frame**, **I** na aba Material) cria uma chave ali, então cada material tem a sua
  trilha de chaves (segura o valor, passo a passo) que aparece na linha do tempo enquanto a aba
  Material está aberta. **Delete Art Key** (**Alt+I**) e **Follow the Timeline** tiram chaves; um
  material sem chaves mostra o quadro em que a animação está. Cada action guarda as suas chaves de
  arte, e elas são salvas no arquivo. Pintar uma face pinta o quadro de arte que o material dela
  mostra agora.
- **Texture Sprite** (sprite próprio do material): a textura de cada material, guardada dentro do
  arquivo do modelo (não é uma layer do sprite do modelo). Ele tem tamanho, layers e quadros próprios: a sua própria timeline 2D. **Edit Texture
  Sprite** abre o sprite numa aba própria, com todas as ferramentas 2D; as mudanças vão para o
  modelo (fechar a aba as mantém, salvar o modelo as salva). Os quadros dele se repetem ao longo
  da animação, e as chaves de arte do material escolhem um deles. Pintar as faces dele na vista 3D
  pinta o sprite (Ctrl+Z desfaz ali), mudanças de UV movem os pixels dele também, e a exportação o
  grava como a textura do material. **Fit Texture and Unwrap** (Pixel Density) aumenta o sprite
  próprio do material quando falta espaço, e não a textura do modelo. O UV Editing no modo
  **Paint** mostra e pinta o sprite próprio do material ativo, no quadro que ele mostra (a aba dele
  abre atrás da vista 3D). Um clique nele o torna a vista ativa: a timeline, as layers e comandos
  como **New Layer** trabalham no sprite do material, e as ferramentas de pintura pintam a layer
  ativa dele; um clique na vista 3D volta ao modelo. Pintar as faces dele na vista 3D pinta a
  **layer e o frame selecionados** no sprite do material (modo Paint do UV Editing ou a aba dele):
  sem nenhum dos dois aberto, ou com essa layer escondida ou travada, uma mensagem diz o que
  fazer. A textura são as layers visíveis na ordem da timeline dele, então uma layer nova fica por
  cima ou por baixo das outras conforme a posição dela ali.
- **Chaves de layer**: clicar no olho de uma layer no sprite do material grava uma chave no frame
  atual da animação 3D (mostrada ou escondida dali em diante; a primeira chave mantém os frames
  anteriores como estavam). As chaves ficam salvas no modelo e em cada track, os olhos as seguem
  quando o frame muda, e a vista 3D e os frames renderizados mostram as layers de cada frame. A
  aba Material as conta (**Layer Keys**) e **Clear Layer Keys** devolve a decisão aos olhos. Uma seleção ali e **Delete** apagam os pixels dela (transparentes); **Recortar**,
  **Copiar** e **Colar** também funcionam nele.

## 8. Barra lateral (N)

Painel do lado direito da visão 3D, com nove abas verticais. O botão **▸** embaixo das abas
recolhe o painel numa alça fina (**◂** abre de novo), e o gizmo de navegação volta para a borda da
vista. O painel termina acima da linha do tempo e nunca a cobre.

- **Item**: nome do objeto; localização, rotação, escala e dimensões; dados da malha. Com uma
  câmera selecionada, mostra as propriedades da câmera.
- **Tool**: modo, seleção, gizmo, pivô, orientação, snap, grade, espelho, lados das formas
  redondas e **Pixel Density** (densidade, presets, Pixel Art Unwrap, Fit Texture).
- **View**: projeção, lente, clipping, distância, cursor 3D, X-ray, sombreamento, wireframe,
  **Camera** (Camera View, Lock Camera to View, passepartout), **Output** (resolução, região,
  render) e os painéis.
- **Anim**: modo de animação, quadro, keyframes, interpolação, faixas e pai do objeto.
- **Rig**: armature, exibição dos ossos, osso, IK, pesos e Weight Paint.
- **Face**: expressões estilo PS1 (passo a passo, seletor de células com miniaturas, grade de
  células), visibilidade com keyframes e peças rígidas.
- **Material**: os materiais do modelo (linhas com miniatura, uso e quadros de arte; um ponto
  marca os que a seleção usa; um clique torna o material ativo, mostrado no UV Editing): **New**
  (com o seu sprite de textura), **Duplicate**, **Delete**, **Remove
  Unused**, **Assign** às faces selecionadas (Object Mode: aos objetos selecionados), **Select** /
  **Deselect** as faces dele, **Remove Material from Selection**; **Surface** (nome, cor base,
  **Base Color from Foreground**, sprite de textura e **Edit Texture Sprite**, metallic,
  roughness, normal map), **Emission** e **Settings** (modo de
  mistura, limite do alpha clip, backface culling, unlit, filtro da textura, extensão).
- **Effects**: os efeitos da câmera que renderiza (veja Câmeras e render).
- **Modifiers**: os modificadores do objeto ativo (Mirror, Subdivision Surface, Boolean) e o sombreamento
  dele (veja Modelagem).

Arrastar um número muda o valor; um clique pede o número; as escolhas abrem menus, e as setas
◂ ▸ passam pelas opções. Botões e campos acompanham a escala da interface.

## 9. Outliner

Painel à direita (**Ver > 3D Outliner** ou aba View) com a cena em árvore.

- **Modos**: View Layer (cena com objetos, malhas, câmeras, armature, ossos e faixa ativa), Data
  Blocks (categorias com o número de usuários) e Orphan Data (dados sem uso, com **Purge**).
- **Seleção ligada à visão 3D**: clique, Ctrl, Shift, caixa, A / Alt+A e as setas.
- Abrir e fechar níveis, busca, renomear (F2 ou duplo clique), apagar (X), menu do botão direito.
- **Arrastar** um item sobre outro cria o pai; sobre a cena, tira.
- Os filhos da armature (Ctrl+P para a armature) aparecem **dentro da armature**, depois dos
  ossos; arrastar um objeto sobre a armature o torna filho dela.
- Colunas de **olho** (esconder), **câmera de render** e seleção; Ctrl + olho isola. Câmeras têm as
  três (a coluna da câmera é salva, mas câmeras nunca aparecem no render); ossos têm o olho e a seta
  (o olho é o mesmo do H no Pose Mode, e é salvo com o arquivo).
- **Fake user** nas faixas de animação.

## 10. Animação

- **Select All Bones** (**L**, menus Pose / Armature, aba Rig): todos os ossos da armature e só os
  ossos (não os escondidos); no Object Mode, com a armature selecionada, entra no Pose Mode.
- **Modos**: Pose Mode (Ctrl+Tab), Bone Edit e Weight Paint (sliders Weight e Radius no topo da aba Rig;
  **[** / **]** mudam o tamanho do pincel).
- **Keyframes** de localização, rotação e escala (I insere, Alt+I apaga). Keyframes de objetos,
  ossos, câmeras e visibilidade só são inseridos **no Pose Mode**: nos outros modos, as edições
  nunca mudam a animação. O **Auto Keying** (desligado sempre que o programa abre) também só
  chaveia no Pose Mode; com ele
  ligado, ao terminar uma pintura (traço ou balde) o key frame do objeto pintado é inserido no
  quadro atual na hora, e se a textura do quadro estava ligada a outros ele ganha uma **cópia
  própria** (os outros quadros mantêm a sua). Editar uma variável no painel lateral (abas Item,
  Tool, Anim, Rig, Face ou Material) também chaveia o pose e a câmera no quadro atual; no Pose
  Mode, localização, rotação e escala do Item posam pelos overrides, como um arrasto do gizmo.
- **Linha do tempo** embaixo da vista: botão de recolher (▾), primeiro/anterior/tocar/próximo/
  último (o Play vira Pause enquanto toca e passa para o Pose Mode, onde a animação aparece), **Insert Key** (guarda a pose atual, como o I), **Delete Key** (Alt+I), **Auto Key**,
  **New Frame** (Alt+N, copia o quadro atual logo depois dele) e **Remove Frame** (Alt+Shift+C),
  o quadro atual (clique para digitar), a **taxa de quadros** (menu com 6 a 60 fps ou um valor
  próprio; também na aba Anim; os modelos novos começam com **12 fps**), a faixa ativa e **Graph**.
  Os botões são ícones: parando o
  mouse sobre eles aparece uma dica com o nome, o atalho e o que fazem (os botões do topo da vista
  também têm dicas). Ao criar ou remover um quadro, os keyframes seguintes andam junto. O quadro
  novo não copia a textura: seus cels ficam **ligados** (Link Cels) aos do quadro anterior, e
  **Link Repeated Textures** (aba Anim) liga os quadros cuja textura é igual à anterior ou está
  vazia. As mensagens das ações e o estado da visão (modo, quadro, seleção) aparecem na
  barra de status do programa, no rodapé da janela principal; diamantes dos keyframes,
  arrastar keyframes, setas e Space. Os quadros têm largura fixa e começam à esquerda; com muitos
  quadros a roda do mouse rola a linha do tempo, que acompanha o quadro atual. Um botão no topo da
  vista mostra ou esconde a linha do tempo. Ela segue os quadros e a duração dos quadros do sprite.
- **Keyframes na linha do tempo**: clique num losango seleciona as keyframes daquele quadro
  (laranja), Shift + clique acrescenta ou tira, Ctrl+A (sobre a linha do tempo) seleciona todas;
  **arrastar** move todas as selecionadas juntas; **Ctrl+C / Ctrl+V** copiam e colam no quadro
  atual (mantendo o espaçamento); **Delete / X** sobre a linha do tempo apagam; o **botão direito**
  abre um menu com essas ações. Valem para objetos, ossos, IK, expressões e visibilidade.
- **Graph Editor**: curvas dos canais, arrastar keyframes em valor e quadro, T troca a
  interpolação.
- **Hierarquia (Ctrl+P, como no Blender)**: o pai é o item ativo (o último selecionado).
  Os filhos são relativos ao pai: no Object Mode eles se movem, giram e escalam com ele (G / R / S,
  gizmo, aba Item), e a aba Item de um filho mostra o Parent e a Location a partir do pai, nos
  eixos do pai (Rotation e Scale também nesses eixos).
  - Object Mode e Pose Mode: **Object** (objetos no objeto ativo), **Bone** (objetos presos ao osso
    ativo), **Armature Deform: With Automatic Weights** (as malhas passam a seguir os ossos) e
    **With Empty Groups** (sem pesos, para pintar no Weight Paint). Com vários ossos selecionados no
    Pose Mode: **Bones: Keep Offset / Connected**.
  - Bone Edit: **Connected** (a cabeça vai para a ponta do pai) ou **Keep Offset**.
  - **Malha na armature, como no Blender**: clique na malha, Shift+clique na armature (um osso) por
    último, Ctrl+P. **Object**, **Armature Deform** (Automatic Weights / Empty Groups) e **Bone**
    tornam as malhas filhas da armature: mover, girar ou escalar a armature no Object Mode as leva
    junto (e todo vértice que os ossos deformam). Fica salvo no arquivo.
  - **Ctrl+G** no Edit Mode (também Mesh > Bone Weights): **Assign to Bone (100%)**, **Remove from
    Bone**, **Remove from All Bones** para os vértices selecionados (peças rígidas depois do Empty
    Groups).
  - **Alt+P**: Clear Parent (também da armature) e Disconnect Bone.
- **Ossos**: o menu Add (**Shift+A**) tem **Armature** (nova armadura: um osso no cursor 3D) e
  **Bone** (um osso emendado na ponta do osso ativo); os mesmos comandos estão no menu Armature e
  nas abas Rig e Tool da barra lateral. E extruda, G/R/S movem, giram e escalam as juntas, X apaga.
  Os menus **Pose** e **Armature** no topo da vista reúnem os comandos de cada modo. Exibição
  Octahedral, Stick, B-Bone, Envelope ou Wire, com nomes e modo wireframe.
- **IK**: cadeia, pole, stretch, limites de rotação, planos 2D e influência; **Auto IK** ao
  arrastar um osso (ligado por padrão; um osso sem pai só se move).
- **A armadura é um objeto no Object Mode**: um clique num osso (ou caixa, A, ou a linha dela no
  Outliner) a seleciona, desenhada em laranja; G/R/S e o gizmo movem, giram e escalam todos os
  ossos; X a apaga; Tab abre os ossos (Bone Edit) e Tab de novo volta com ela selecionada.
- Um osso filho afastado do pai mostra uma **linha pontilhada** da cabeça dele até a ponta do pai.
- **Todo botão tem popup**: parar o mouse sobre qualquer botão da barra superior, da timeline, da
  barra lateral (abas e linhas) ou do Outliner (controles e olho / câmera / seta de cada linha)
  mostra o nome, o atalho e o que ele faz; os rótulos ficam curtos.
- **Pesos**: automáticos ou pintados com o pincel (Shift tira); **Parent to Bone, Rigid** para
  peças inteiras.
- **Expressões estilo PS1 / N64** (aba **Face**): como nos jogos de PS1 e N64, os olhos ou a boca
  são poucas faces cujo UV "pula" para outro desenho (célula) de uma grade na textura, quadro a
  quadro, sem mexer nos vértices.
  1. No **Edit Mode**, selecione as faces dos olhos ou da boca e clique em **New Expression**: a
     área atual do UV vira a célula 1 e são criadas 4 células em linha, à direita dela. As
     células vazias começam como **cópia do desenho** (o mesmo ao aumentar **Cells**), então cada
     uma só precisa da sua mudança; células que já têm desenho são mantidas.
  2. Em **Cell Grid**, ajuste **Cells** (quantas), **Columns** (quantas por linha) e **Width /
     Height** (o tamanho de cada célula, em pixels da textura). Com a aba Face aberta, o editor de
     UV mostra as células numeradas, com a atual destacada.
  3. Clique numa **miniatura** do seletor (ou em **Previous / Next Cell**): ela passa a valer a
     partir do quadro atual (um key de passo, sem interpolação), e a vista entra no **Pose
     Mode**, onde as expressões aparecem.
  4. Pinte o desenho direto no modelo (ou no editor de UV): no Pose Mode, pintar as faces da
     expressão pinta a célula mostrada. Esses desenhos são compartilhados por todos os quadros:
     mesmo com Auto Keying, eles não criam key nem cópia da textura. **Copy to Next Cell** copia
     o desenho mostrado para a próxima célula e a mostra a partir do quadro atual: pinte a mudança
     (para uma piscada, célula a célula).
  - Os keys das expressões (e de visibilidade) aparecem na timeline com os do objeto, e
    **Alt+I** os apaga no quadro atual; **Select Its Faces** volta ao Edit Mode com as faces da
    expressão selecionadas.
- **Visibilidade com keyframes**: **Hide / Show from This Frame** (aba Face) escondem e mostram os
  objetos selecionados a partir do quadro atual; ao entrar no Pose Mode, o editor avisa quantos
  objetos essas chaves escondem. No Pose Mode, como no Blender, **H** esconde os ossos
  selecionados e **Alt+H** os mostra (só na vista), então os outros objetos nunca somem por engano.
- **Faixas (actions)**, com fake user.
- Na linha do tempo só aparecem as chaves dos objetos **selecionados** (e dos seus ossos): sem nada
  selecionado, ela não mostra chaves de objetos nem de ossos.

### Áudio

- Um **banco de sons** no modelo e uma **linha do tempo de áudio** com várias faixas, para fazer
  animações com som. Os sons ficam guardados dentro do arquivo `.ase3d`.
- **Formatos**: WAV, OGG (Vorbis), MP3, FLAC e MIDI (`.mid`, `.midi`). Os arquivos MIDI tocam com o
  SoundFont General MIDI que vem com o programa (TimGM6mb).
- Aba **Audio** da barra lateral: **Import Sound...** (também põe um clipe no quadro atual), a lista
  de sons (**Place at Frame**, **Remove**), as faixas (nome, volume, **Mute**, **Solo**, **Add Track**,
  **Remove Track**) e o clipe selecionado (quadro inicial, deslocamento, duração, volume, fade in e
  fade out, **Split**, **Delete**), e **Export Audio...** (um WAV da mixagem toda).
- **Painel de áudio** embaixo da linha do tempo (o botão **Audio** no topo da linha do tempo mostra
  ou esconde, e o botão **Hide** do painel o esconde): uma linha por faixa, com a forma de onda de cada clipe. Arraste um clipe para movê-lo
  (também para outra faixa), arraste a borda esquerda ou direita para cortar o começo ou o fim. **K**
  divide o clipe selecionado no quadro atual, **X** ou **Delete** o apaga, **Esc** cancela um
  arrasto. Os botões **M** e **S** de uma linha a silenciam ou tocam só ela. O botão direito abre um
  menu. Uma **linha vermelha** mostra onde o som está (enquanto toca, também entre os quadros). Um
  clique num clipe (sem arrastar) também vai para aquele quadro; arrastar na parte vazia de uma faixa
  percorre os quadros. O painel mostra no máximo 6 faixas, e menos numa janela pequena, para nunca
  cobrir as abas da barra lateral; a roda do mouse rola as outras (uma barra à direita mostra onde).
  Tudo pode ser desfeito.
- **Barra do painel de áudio**, como nos editores de vídeo:
  - **Ferramentas**: **Select** (mover e cortar pelas bordas, como acima), **Razor** (um clique corta
    o clipe ali), **Spacer** (arraste para mover todos os clipes depois do ponto, abrindo ou fechando
    um espaço; com Shift, só os clipes daquela faixa), **Ripple** (cortar uma borda move junto os
    clipes seguintes da faixa) e **Slip** (arrastar um clipe desliza o som dentro dele; o lugar e a
    duração ficam).
  - **Snap** (ímã): as bordas dos clipes encaixam nas bordas de outros clipes e no quadro atual.
  - **Split**, **Delete**, **Duplicate** (uma cópia logo depois do clipe), **Fade In** e **Fade Out**
    (ligado: meio segundo; desligado: nenhum) para o clipe selecionado.
  - **− / Vol / +**: o volume da faixa selecionada, de 10% em 10% (clique em Vol para 100%).
  - O **tempo** (horas:minutos:segundos:quadros) do quadro atual e da animação; clique nele para
    digitar um quadro.
  - Com a janela estreita aparecem menos botões; o menu do botão direito tem todos.
- **Reprodução**: o Play toca o som junto com a animação, e o quadro segue o som. Ir a um quadro na
  mão (clique, setas) toca um pedacinho do som ali (scrub).
- **Vídeos com som**: o Render Animation põe a mixagem no vídeo (AVI: PCM; MP4: AAC). No Linux o som
  do MP4 precisa do ffmpeg, como o vídeo MP4.

## 11. Câmeras e render

- **Shift+A > Camera** cria uma câmera alinhada à vista.
- Selecione com um clique; **G / R / S** movem, giram e mudam o tamanho, com gizmo e travas.
- **Camera View** (Numpad 0) com moldura, nome, resolução e passepartout.
  **Ctrl+Numpad 0** torna a câmera selecionada a ativa; **Ctrl+Alt+Numpad 0** alinha a ativa à vista.
- **Lock Camera to View**: navegar na Camera View move a câmera.
- **Keyframes de câmera** (I / Alt+I): posição, rotação, lente, tipo (perspectiva/ortográfica) e
  clips, com transição suave (inseridos só no Pose Mode). Com o Auto Keying ligado, mover a câmera (inclusive os campos do
  painel) a chaveia sozinha. Uma câmera nova não tem key (mesmo com Auto Keying), então ela fica
  onde for movida até receber uma key. Com keys selecionadas na timeline, X / Delete apagam as
  keys, não a câmera.
- **Câmeras no Pose Mode**: um clique também seleciona a câmera lá, e sem nada posando o gizmo e
  o G / R / S são dela (ossos/objetos posando ficam com eles); o I chaveia a câmera junto do pose.
- **Render Region**: Ctrl+B marca, Ctrl+Alt+B apaga; recortar ou não a imagem.
- **Camera Preview** (**Ver > 3D Camera Preview** ou aba View): painel à direita com **Capture
  Image** e **Render Animation**, o tamanho da saída, a **lista das câmeras da cena** (um clique
  escolhe a câmera do render; **+ Add** adiciona uma) e o que a câmera escolhida vê, ao vivo.
- **Tamanhos de saída prontos** (botão Size do painel ou Output da aba View): as resoluções
  padrão do mercado, por grupo: retrô (160x144, 256x224, 320x240), PC (VGA até 3440x1440
  ultrawide), TV / vídeo (720p, 1080p, 1440p, 4K), celular / tablet (retrato 720x1280 até
  1080x2400, tablet 2048x1536) e redes sociais (1080x1080, 1080x1350), ou o tamanho do sprite.
- **Ver > Duplicate View** abre uma segunda visão 3D do mesmo modelo, com a mesma vista; as duas
  acompanham todas as edições.
- **Render** para um sprite novo: a imagem do quadro atual, **todos os quadros** (**Render Frames
  to Sprite**, no painel da câmera e na Camera Preview: uma folha de sprites com as
  colunas e linhas que você escolher) ou só os quadros com keyframes.
  O **Render Animation** grava um **vídeo** da timeline inteira pela câmera do render (cada quadro
  posado como vai, na taxa de quadros da própria animação: 24 fps dá um vídeo de 24 fps, e não
  de 23,8). O formato escolhido é respeitado: MP4 (H.264,
  faststart — roda na web e sobe no YouTube) é codificado pelo próprio Windows (Media
  Foundation) e pelo próprio Android (MediaCodec); no Linux precisa do ffmpeg ao lado do programa ou no PATH;
  AVI é codificado pelo ffmpeg quando ele existe, senão gravado sem compressão pelo próprio
  programa — na resolução da saída, com posição e lente da câmera em cada quadro. O FFmpeg é
  software livre (LGPL/GPL, e seus encoders libx264/mpeg4 são software livre com licença que
  permite a distribuição); o programa apenas o chama como processo externo e não o distribui.
  Escolher .ase renderiza os quadros num arquivo do Aseprite. Exportar sobre um arquivo existente
  pergunta antes, e uma barra de progresso aparece durante a renderização (Esc cancela).
- **Efeitos de câmera** (aba **Effects** da barra lateral): visual PS1 / N64 e paletas na imagem
  de uma câmera. Cada câmera tem os seus efeitos, salvos com o arquivo e desfeitos com Ctrl+Z.
  Eles mudam Render Image / Animation / Keyframes / Turntable, o Camera Preview e o comando
  `render`; a vista 3D fica como está.
  - **Presets**: PS1, PS1 Hi-Res, N64, Game Boy, CRT, Toon, Fisheye, Cel Shading, VHS, Film Noir e
    Comic. Mudar um valor depois torna o preset Custom.
  - **Tela**: tamanho do pixel (a imagem é desenhada menor e ampliada em pixels quadrados), bits
    de cor com o pontilhado 4x4 do PS1 ou um pontilhado 2x2, saturação, tingimento (da cor de
    frente) e linhas de CRT.
  - **Geometria**: tremor de vértices (o modelo pula numa grade de pixels), textura afim (ela
    deforma), o filtro de 3 pontos do N64, bits da textura e distância de desenho.
  - **Névoa**: névoa linear de Fog Start até Fog End, numa cor tirada da cor de frente.
  - **Paleta**: cada pixel pega a cor mais próxima de uma paleta, ou os tons da paleta do escuro ao
    claro (2 a 8 tons, como num Game Boy). As paletas são as do programa e do usuário, ou a do
    sprite.
  - **Contorno** (Outline): linhas de desenho animado numa cor tirada da cor de frente, com 1 a 8
    pixels da imagem de espessura. Lines On: Silhouette (em volta do modelo), Objects (também onde
    dois objetos se encontram) ou All Edges (também nas quinas, a partir de um Crease Angle, e nos
    saltos de profundidade). Position: Outside (o modelo mantém o tamanho) ou Inside.
  - **Lente** (Lens): distorção Barrel (barril), Pincushion (almofada) ou Fisheye (olho de peixe,
    curvas fortes que ocupam a imagem inteira) com uma intensidade (Amount), aberração cromática (vermelho e azul se afastam
    em direção aos cantos) e vinheta.
  - **Cor** (Color): brilho, contraste e gama.
  - **Sombreamento** (Shading): cel shading (a luz em 2 a 8 faixas), oclusão de ambiente (cantos e
    quinas mais escuros, com um raio) e silhueta (o modelo numa cor só, tirada da cor de frente).
  - **Neblina por altura** (Height Fog): névoa perto do chão, na cor da névoa, até uma altura e
    sumindo ao longo de outra.
  - **Profundidade de campo** (Depth of Field): o que está longe da distância de foco (além da
    faixa nítida) fica desfocado.
  - **Bloom**: as partes mais claras que um limite brilham em volta.
  - **Filme** (Film): grão (novo a cada quadro), visual de fita VHS (linhas que tremem, uma faixa
    que rasga, cor borrada) e desfoque de movimento nos renders de animação (momentos do último
    meio quadro misturados).
  - **Tinta** (Ink): meio-tom (pontos) ou hachura (linhas), mais denso onde a imagem é escura.
  - **Moldura** (Frame): faixas de cinema (4:3, 16:9, 1.85:1, 2.35:1, 2.76:1) e uma borda numa cor
    tirada da cor de frente.
- **Render Turntable** (aba View > Output): uma órbita completa de 24 quadros em volta do modelo
  (15° por quadro), com o enquadramento da vista atual, num sprite novo — a pose do quadro atual.

### Luzes e fundo

- **Luzes** como as do Blender: **Add > Light > Point** (lâmpada), **Sun** (sol: uma direção, igual
  em toda parte) e **Spot** (holofote: um cone com borda suave). Cada luz é um objeto no Outliner
  (ocultar, não renderizar, não selecionar, renomear, apagar) e na aba **Light** da barra lateral:
  tipo, cor (da cor de frente), potência em watts (força, no sol), tamanho e borda do cone, posição,
  rotação, **Point at the 3D Cursor** (apontar para o cursor 3D) e o tamanho desenhado.
- Na visão 3D, a luz selecionada se move com **G** e gira com **R** (X, Y, Z travam um eixo, Ctrl
  arredonda o ângulo); **X** apaga.
- **Sombras**: cada luz tem a opção **Shadow**, ligada (sombras duras, que combinam com pixel art e
  com o visual PS1) ou desligada (mais rápido: a luz só clareia as faces voltadas para ela).
- **World**: uma luz ambiente (cor e força) que chega em todas as superfícies.
- A luz cai em 16 degraus, como a luz fixa, ou nas faixas do efeito cel shading.
- **Onde aparecem**: o render da câmera, as imagens e os vídeos sempre usam as luzes da cena (a luz
  fixa quando a cena não tem nenhuma). A visão 3D continua com a luz fixa para editar; **Shading >
  Rendered (Shift+Z)** mostra as luzes da cena nela também.
- **Keyframes das luzes** (Pose Mode, **I** com a luz selecionada, ou Auto Keying): posição,
  rotação, cor, potência, cone e sombra. Os valores mudam suavemente entre as chaves, então uma cena
  pode ir do dia para a noite; a sombra liga ou desliga na chave. As chaves aparecem na timeline,
  onde se movem e se apagam como as outras. O **World** tem chaves próprias (cor e força da luz
  ambiente) na aba Light.
- Exportadas no glTF e GLB (`KHR_lights_punctual`, lido por Unity, Godot, Three.js e Sketchfab).
  Salvas com o modelo.
- **Fundo do render** (aba View > Output): **Transparente**, uma **Cor**, um degradê **Linear** ou
  **Radial** de duas cores, ou um preset: Studio White (estúdio branco), Studio Gray, Dark Infinity
  (fundo infinito escuro), Showcase Spotlight (vitrine), Warm Paper, Sky (céu), Sunset (pôr do sol),
  Night, Green Screen, Blue Screen e Black. Vale para imagens, vídeos e turntables; a névoa não o
  muda.

## 12. Importação e exportação

- O modelo é salvo no `.ase3d` junto com o sprite.
- Renders viram sprites comuns, que podem ser exportados em qualquer formato do editor (PNG,
  GIF, folha de sprites...).
- **File > Import 3D Model...**: glTF 2.0 (`.gltf`, `.glb`), FBX (binário e texto), COLLADA
  (`.dae`), Wavefront OBJ (com o `.mtl`), STL e PLY. Cada malha vira um objeto com seu nome; as
  transformações dos nós são aplicadas, vértices no mesmo lugar são unidos, arquivos Z-up viram
  Y-up e modelos grandes ou pequenos demais são escalados para caber.
- **Materiais e texturas**: cada material do arquivo vem com suas faces e ajustes (glTF: cor base,
  modo e limite do alfa, dupla face, metallic, roughness, emissão, normal map, unlit, filtro e
  repetição do sampler; OBJ/MTL: Kd, d, Ke, Pm, Pr, map_Kd, map_Bump, map_Ke; FBX e DAE: difusa,
  opacidade, emissão e suas texturas). **Cada textura vai para o sprite de textura próprio do seu
  material** (arquivos ao lado do modelo ou embutidos, cada imagem uma vez só); mapas de normal e
  de emissão chegam como layers. Um material sem textura ganha um sprite preenchido com a cor
  dele, pronto para pintar. Um modelo sem materiais usa o material padrão (cinza); importado **num
  arquivo que já tem modelo**, as faces dele ganham um material e um sprite de textura próprios
  (com o nome do arquivo).
- **Esqueletos e animações** (glTF / GLB e FBX): as juntas viram ossos (hierarquia, cabeças,
  pontas e ossos conectados; juntas "_end" só dizem onde um osso termina), os pesos da skin vão
  para os vértices e cada animação (animação do glTF, animation stack do FBX) vira uma **ação**
  com keyframes (só os quadros que uma linha reta não dá). O sprite ganha um quadro por quadro
  da ação mais longa, na taxa de quadros do arquivo (cels ligados).
- **Arquivos danificados ou inválidos** são recusados com uma mensagem dizendo o motivo: a
  importação nunca lê além do fim do arquivo, nunca pede memória gigante e não trava numa
  hierarquia quebrada.
- **Arquivos só com esqueleto** (sem malha) também são importados: os ossos e suas ações, prontos
  para malhas novas (**Ctrl+P > With Automatic Weights** ou **Weight Paint > Automatic Weights**).
- **File > Import 3D Model into This File...** (Ctrl+Alt+M) importa para o arquivo em foco: um
  arquivo com modelo 3D ganha os novos objetos e materiais (como abaixo); um arquivo sem modelo
  mantém o sprite e o modelo importado passa a ser o modelo dele. As texturas vão para os sprites
  de textura próprios dos materiais (a tela não muda).
- **Shift+A > Import Model...** na visão 3D junta os objetos de um arquivo ao modelo aberto, com
  os ossos (depois dos do modelo), pesos e ações: uma ação de mesmo nome recebe as novas chaves e
  as outras são acrescentadas; o sprite ganha os quadros que as ações precisam.
- **File > Export 3D Model...** (também **Shift+A > Export Model...**): glTF / GLB, FBX (binário
  7.4), DAE, OBJ, STL e PLY, com as opções:
  - **Only the selected objects** (só os objetos selecionados); scripts também aceitam `noObjects`
    (só a armadura, sem nenhuma malha: glTF, GLB e FBX) e `armature: 0` (só as malhas, sem ossos nem
    pesos);
  - **Bones and animations** (glTF, GLB e FBX): a armadura como skin e todas as ações gravadas
    quadro a quadro, na taxa de quadros do sprite;
  - **Texture and materials**: cada material com seus ajustes (glTF: valores PBR, modo do alfa,
    dupla face, emissão e sua intensidade, normal map, unlit, sampler Nearest/Linear e repetição;
    OBJ: o `.mtl` com Kd, d, Ke, Pm, Pr e os mapas; FBX e DAE: cores, opacidade, emissão e as
    texturas). Cada sprite de textura vira uma imagem (no tamanho dele): embutida no glTF / GLB /
    FBX e gravada como PNG ao lado do OBJ, DAE e FBX. Faces sem material recebem o cinza do
    material padrão.
- Scripts: `command.ImportModel3D({filename, into})` e
  `command.ExportModel3D({filename, selected, noObjects, armature, animation, materials})`.

## 13. Scripts e automação

- Scripts em JavaScript (menu **Scripts**), com console de desenvolvimento. **Scripts > Importar
  Script** copia um arquivo `.js` para a sua pasta de scripts; **Abrir Pasta** a abre (no Android
  diz onde ela fica: uma pasta que o aparelho mostra pelo USB).
- Comandos da visão 3D para scripts e atalhos:

  | Comando | O que faz |
  |---|---|
  | `NewModel3D` | Cria um sprite com um modelo 3D |
  | `Model3DView` | Abre a visão 3D do sprite ativo |
  | `Model3DUVView` | Abre ou fecha o UV Editing |
  | `Model3DOutliner` | Abre ou fecha o Outliner |
  | `Model3DCameraPreview` | Abre ou fecha o Camera Preview |
  | `Model3DAction` | Executa uma ação da visão 3D pelo id (parâmetro `action`, por exemplo `add:Camera`, `side:cam.view`, `side:cam.renderImage`; `uvlayer:<nome>` escolhe a layer que o UV Editing mostra, `uvlayer:` todas; `uvmode:paint` / `uvmode:uv` o modo dele) |
  | `Model3DRun` | Executa comandos de texto no modelo 3D ativo (parâmetro `do`): `info`, `actions`, `run`, `key`, `select`, `set`, `click`, `screenshot`, `export`... Cada um imprime uma linha de JSON |

- `app.selectTool(id)` torna ativa uma ferramenta da barra (`"pencil"`, `"line"`,
  `"paint_bucket"`...) e `app.mouse(tipo, x, y, botão)` envia um evento de mouse (`"move"`,
  `"down"`, `"up"`) como se viesse da janela, para testes da interface sem tela.
- Servidor MCP de exemplo (`data/scripts/mcp-server.js`) para controlar o programa por um assistente;
  a ferramenta `model3d` dele executa os comandos do `Model3DRun` e devolve o JSON.
- Para agentes de IA e scripts na linha de comando: `--model3d "<comandos>"` executa os mesmos
  comandos no último modelo aberto, também sem janela (`--batch`). Veja [AGENTES-DE-IA.md](AGENTES-DE-IA.md).

## 14. Atalhos principais

| Atalho | Ação |
|---|---|
| Ctrl+Shift+M | Abrir a visão 3D |
| Ctrl+Alt+M | Importar um modelo 3D no arquivo em foco |
| Tab | Object Mode / Edit Mode |
| Ctrl+Tab | Pose Mode |
| G / R / S | Mover / girar / escalar |
| X / Y / Z | Travar eixo (durante G/R/S) |
| E | Extrudar |
| U | UV automático |
| Shift+N | Inverter normais |
| Alt+Shift+N | Recalcular normais para fora |
| P | Separar |
| Ctrl+R | Loop Cut |
| Alt+E | Menu de extrusão |
| I | Inset Faces |
| Ctrl+B / Ctrl+Shift+B | Bevel de arestas / vértices |
| K | Knife (faca) |
| G G / Shift+V | Edge Slide / Vertex Slide |
| Alt+S | Shrink/Fatten |
| V / Alt+V | Rip / Rip Fill |
| F | Preencher |
| Shift+D | Duplicar |
| Ctrl+J | Juntar |
| X / Delete | Apagar |
| Shift+A | Adicionar (primitivas, câmera, ossos) |
| Ctrl+P / Alt+P | Menu de parentesco / limpar parentesco |
| Ctrl+G (Edit Mode) | Pesos de osso dos vértices selecionados |
| Alt+N / Alt+Shift+C | Novo quadro / remover quadro |
| A / Alt+A | Selecionar tudo / nada |
| Alt+clique / Ctrl+Alt+clique | Loop de arestas (ou de faces) / anel de arestas; Shift acrescenta ou tira |
| Ctrl + outras letras | Do programa (Ctrl+S salva, Ctrl+O abre...): S, G, R... não as capturam |
| L | Selecionar ligado (Edit Mode); todos os ossos da armature (Pose Mode, Bone Edit, armature selecionada) |
| H / Shift+H / Alt+H | Esconder / esconder os outros / mostrar tudo |
| Z | X-ray |
| T | Trocar o gizmo |
| N | Barra lateral |
| I / Alt+I | Inserir / apagar keyframe |
| Ctrl+C / Ctrl+V (linha do tempo) | Copiar / colar keyframes |
| Delete ou X / Ctrl+A (sobre a linha do tempo) | Apagar / selecionar keyframes |
| Space | Tocar a animação |
| Numpad 0 | Camera View |
| Ctrl+Numpad 0 | Câmera ativa |
| Ctrl+Alt+Numpad 0 | Alinhar a câmera à vista |
| Ctrl+B / Ctrl+Alt+B | Render Region / apagar a região |
| 1 / 3 / 7 (Ctrl inverte) | Frente / direita / topo |
| 5 | Perspectiva / ortográfica |
| Home ou ponto | Enquadrar a seleção |
| Shift+C | Cursor 3D na origem |

## 15. Brush Manager

Uma biblioteca de pincéis de textura (dithers, padrões, tiles) numa aba: **Ver > Brush Manager**. Ela
abre ao lado do sprite, e o sprite continua sendo o documento ativo, então você pinta com ela aberta.

- **Biblioteca**: os dithers incluídos e os seus pincéis, em arquivos PNG com o nome
  `NN_Nome #tag1 #tag2.png` (os seus vão para `brushes/` na pasta de configurações). Busca por nome
  ou tag e filtro por tag.
- **Grade de miniaturas**: clique num pincel para usá-lo (moldura dourada); clique de novo para
  voltar ao pincel normal. O número de cada pincel fica no canto.
- **Textura sem emendas**: o pincel pinta o tile alinhado à origem do canvas (0, 0), então traços de
  qualquer tamanho e em qualquer lugar se encaixam. Funciona com o lápis, as formas e o balde.
- **Ponta**: tamanho de 1 a 64 (botões - / +, ou + e - com a aba em foco), quadrada ou redonda.
- **Cor**: *Auto color* pinta os pincéis de uma cor só (dithers) com a cor principal e mantém as
  cores dos outros; *Original* sempre mantém; *Main color* sempre troca pela cor principal.
- **Botões rápidos**: R gira 90°, H e V espelham, E escolhe a borracha, B o lápis com o pincel, X
  volta ao pincel normal.
- **Dinâmica**: zoom da textura 1x, 2x ou 3x; a **variação (jitter)** dá rotação e/ou espelho
  aleatórios depois de cada traço; Reset tira rotação, espelhos e zoom.
- **Prévia do mosaico**: a textura repetida como ela pinta, com as bordas do tile.
- **Ferramentas da biblioteca**: novo pincel **da seleção** (nome e tags), **fatiar um tileset** em
  pincéis (tamanho do tile, borda, espaçamento, deslocamento; tiles vazios são pulados; tag
  `#tileset`), importar imagem, remover um pincel seu, abrir a pasta dos pincéis e recarregar.
- **Nos modelos 3D**: os mesmos pincéis pintam a textura do modelo na visão 3D (veja a seção 7).
- As configurações ficam salvas entre as sessões; a interface segue o idioma do programa (seção 16).

## 16. Idiomas

A interface, incluindo o editor 3D, está em **inglês, árabe, chinês, francês, alemão, hindi,
indonésio, italiano, japonês, coreano, polonês, português, russo e espanhol**. Escolha o idioma em
**Editar > Preferências > Geral > Idioma** e reinicie o programa.

- **O editor 3D inteiro é traduzido**: menus do cabeçalho, nomes de modos e de sombreamento,
  abas, campos, botões e dicas da barra lateral, a barra de status e as mensagens, a linha do
  tempo, o Outliner, as abas de UV e de câmera, as janelas de importar e exportar e os nomes dos
  passos em Desfazer.
- Os nomes que você dá às coisas (objetos, ossos, câmeras, trilhas, expressões, camadas) ficam
  como você escreveu.
- Os textos de ajuda longos são quebrados de novo na largura do novo idioma.
- O **árabe** é desenhado da direita para a esquerda, com as letras ligadas; palavras latinas,
  números e atalhos dentro dele continuam da esquerda para a direita. O **hindi** põe o sinal do
  i curto (ि) no lugar certo.
- Os nomes de resoluções de tela (Full HD 1080p, 4K UHD...) e alguns termos técnicos (UV, IK,
  glTF, B-Bone) ficam iguais em todos os idiomas.
- Os arquivos de idioma são `data/languages/<código>.json`: cada um liga um texto em inglês à sua
  tradução. Um texto que falta no arquivo aparece em inglês.

## 17. Qualidade e testes

- Testes automáticos cobrem o núcleo 3D (editor, animação, malha, modelagem, importação /
  exportação, formato do arquivo, render), o programa inteiro sem tela (menus, painéis, arquivos,
  pincéis) e as bibliotecas de base herdadas (imagens, sprites, paletas, render, cores, arquivos,
  textos).
- O **V** (valor) do seletor de cores agora usa a escala HSV de 0 a 100 nos sliders, na roda de
  cores, no espectro e no editor de paleta (antes recebia o brilho de 0 a 255).

## 18. Tablets Android (experimental)

O mesmo programa roda em tablets com Android 8.0 ou mais novo (ARM de 64 bits). Instalação e
compilação em [INSTALL.md](INSTALL.md#android-experimental-1) e
[android/README.md](../android/README.md).

- **Toque:** um dedo toca e clica; um toque longo é o clique direito; dois dedos fazem pinça
  (zoom) e deslizam para rolar a tela ou girar a vista 3D; três dedos deslizam para mover a vista
  3D; um toque rápido com dois dedos desfaz e com três refaz.
- **Caneta:** desenha com pressão e mostra o pincel ao pairar; a ponta de borracha apaga; com o
  botão lateral pressionado faz o clique direito. Ao mover, girar, escalar, Extrudar ou usar uma
  ferramenta de malha, a caneta só muda a malha enquanto toca a tela, e levantar confirma.
- **Rejeição de palma:** depois que a caneta é usada, um dedo sozinho não desenha mais. Um contato
  maior que um dedo, um contato que o Android marca como palma e os dedos que tocam enquanto a
  caneta está perto da tela (e até 0,6 s depois) são ignorados.
- **Barra de teclas** na borda direita: Shift, Ctrl e Alt ficam presos até um novo toque; Esc,
  Tab, Del, desfazer, refazer e o teclado da tela. A seta no topo recolhe a barra.
- **Arquivos:** abrir, salvar, importar e exportar usam o seletor de arquivos do Android (qualquer
  pasta, Google Drive e outros provedores). **Arquivo > Compartilhar** envia o arquivo pelo menu
  de compartilhamento do Android.
- **Vídeo MP4 (H.264)** do Render Animation pelo codificador do próprio Android (MediaCodec).
- **Tela cheia:** as barras do sistema ficam escondidas; deslize da borda para vê-las.
- Limites: uma exportação que grava arquivos extras ao lado do escolhido (a textura PNG do FBX,
  OBJ ou DAE) deixa esses arquivos só na pasta do app (use GLB); o `fetch()` de scripts não
  acessa https.

## Créditos e inspiração

- Inspirado nas funcionalidades do plugin
  [Aseprite Model Maker](https://puszke.itch.io/asepritemodelmaker), criado por **Puck**
  ([X: @puck_psx](https://x.com/puck_psx) · [itch.io: puszke](https://itch.io/profile/puszke)).
- Inspirado no [Blender](https://www.blender.org): modos, atalhos, painéis e o fluxo de trabalho 3D.
- O Brush Manager vem do plugin **SD - Brush Manager**.
- Baseado no [LibreSprite](https://github.com/LibreSprite/LibreSprite) (GPLv2).
