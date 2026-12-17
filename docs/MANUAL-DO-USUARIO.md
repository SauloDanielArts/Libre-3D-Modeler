# Manual do usuário do Libre 3D Modeler

[English](USER-MANUAL.md) | **Português**

Este manual (versão 1.0) ensina a usar o editor 3D do Libre 3D Modeler: modelar, pintar a textura com as
ferramentas de pixel art, animar e renderizar modelos low-poly sem sair do programa. A lista
completa de funções e atalhos está em [FUNCIONALIDADES.md](FUNCIONALIDADES.md).

No macOS, use **Cmd** onde este manual diz **Ctrl**.

---

## Sumário

1. [Começando](#1-começando)
2. [A tela da visão 3D](#2-a-tela-da-visão-3d)
3. [Navegar na vista](#3-navegar-na-vista)
   - [Num tablet Android](#num-tablet-android)
4. [Objetos e modelagem](#4-objetos-e-modelagem)
5. [UV e pintura](#5-uv-e-pintura)
6. [Barra lateral (N) e Outliner](#6-barra-lateral-n-e-outliner)
7. [Animação](#7-animação)
   - [Conceitos](#71-conceitos)
   - [Tutorial: animar um objeto](#72-tutorial-animar-um-objeto)
   - [Linha do tempo](#73-linha-do-tempo)
   - [Trabalhar com keyframes na linha do tempo](#74-trabalhar-com-keyframes-na-linha-do-tempo)
   - [Quadros e texturas](#75-quadros-e-texturas)
   - [Graph Editor](#76-graph-editor)
   - [Hierarquia (pai e filho)](#77-hierarquia-pai-e-filho)
   - [Tutorial: esqueleto (ossos)](#78-tutorial-esqueleto-ossos)
   - [Pesos e IK](#79-pesos-e-ik)
   - [Faixas (tracks)](#710-faixas-tracks)
8. [Rosto estilo PS1 / N64 (expressões)](#8-rosto-estilo-ps1--n64-expressões)
9. [Câmeras e render](#9-câmeras-e-render)
10. [Atalhos](#10-atalhos)
11. [Problemas comuns](#11-problemas-comuns)

---

## 1. Começando

**Abrir o programa**

- **Windows**: abra a pasta do programa e dê dois cliques em **Libre3DModeler.exe**. A pasta
  `app` guarda o programa, as bibliotecas e os dados: mantenha-a junto do lançador.
- **Linux**: execute **Libre3DModeler** na pasta do programa (o programa e os dados ficam em
  `app/`). O arquivo `app/libre3dmodeler.desktop` serve para pôr o programa no menu do sistema.

**Escolher o idioma**

- **Editar > Preferências > Geral > Idioma**, depois reinicie o programa. São 14 idiomas (inglês,
  árabe, chinês, francês, alemão, hindi, indonésio, italiano, japonês, coreano, polonês,
  português, russo e espanhol), e o editor 3D segue o escolhido. Com o programa em português, os
  menus e botões aparecem como **Arquivo > Novo Modelo 3D**, **Visualizar > Vista 3D** e assim por
  diante; este manual cita também os nomes em inglês quando eles ajudam a achar o comando.

**Criar um modelo**

- **Arquivo > New 3D Model** cria um sprite com uma textura de 128 x 128 e um cubo.
- **Ver > 3D View** (Ctrl+Shift+M) abre a visão 3D de qualquer sprite; um sprite sem modelo
  ganha um cubo.

O modelo 3D fica guardado dentro do sprite: a imagem do sprite é a textura, e o arquivo `.ase3d`
salva os dois. Cada mudança no modelo pode ser desfeita (Ctrl+Z) e refeita como qualquer
mudança no desenho.

---

## 2. A tela da visão 3D

A visão 3D abre numa aba ao lado do editor do sprite.

| Onde | O que é |
|---|---|
| Barra do topo | Menu de **modo** (Object, Edit, Pose...), seleção por vértice / aresta / face, **Add**, menus do modo, **UV Editing**, orientação da transformação, snap, tamanho da grade, espelho e sombreamento |
| Esquerda | Botões do **gizmo**: mover, girar, escalar ou todos (T alterna) |
| Canto superior direito | **Gizmo de navegação**: clique num eixo para olhar por ele |
| Direita | **Barra lateral** (N), com as abas Item, Tool, View, Anim, Rig e Face |
| Embaixo | **Linha do tempo** da animação |
| Rodapé da janela | **Barra de status**: as mensagens das ações e o estado da vista (modo, quadro, seleção) |

Parando o mouse sobre um botão aparece uma dica com o nome, o atalho e o que ele faz.

Cores dos eixos, como no Blender: **X vermelho**, **Y verde**, **Z azul** (para cima).

**O piso de referência** fica sempre na origem (0, 0, 0). O padrão é uma grade de linhas, com o
eixo X em vermelho e o Y em verde. Para trocar por um xadrez, use o menu de sombreamento
(*Floor: Checkerboard*) ou a opção *Checkerboard Floor* da aba View.

**Sombreamento**: *Solid* (com luz), *Flat* (só a textura) e *Wireframe*; **Z** liga o X-ray
(ver e selecionar através do modelo).

**Face Orientation** (menu de sombreamento ou aba View) pinta a frente de cada face de azul e o verso
de vermelho. Um modelo fechado deve aparecer todo azul por fora; vermelho mostra uma face virada do
lado errado.

---

## 3. Navegar na vista

| Ação | Como |
|---|---|
| Orbitar | Botão do meio do mouse |
| Arrastar a vista | Shift + botão do meio |
| Zoom | Roda do mouse |
| Frente / direita / topo | 1 / 3 / 7 (Ctrl: trás / esquerda / baixo) |
| Perspectiva / ortográfica | 5 |
| Enquadrar a seleção | Home ou ponto |
| Colocar o cursor 3D | Shift + botão direito (Shift+C volta à origem) |

O cursor 3D é onde as formas novas, os ossos e as câmeras aparecem.

### Num tablet Android

A versão experimental para Android ([INSTALL.md](INSTALL.md#android-experimental-1)) funciona pelo toque:

| Ação | Como |
|---|---|
| Clicar / selecionar | Toque com um dedo |
| Clique direito (menus) | Toque longo, ou a caneta com o botão lateral pressionado |
| Orbitar (vista 3D) / rolar (tela) | Deslize dois dedos |
| Zoom | Pinça com dois dedos |
| Arrastar a vista 3D | Deslize três dedos |
| Desfazer / refazer | Toque rápido com dois / três dedos, ou ↶ / ↷ na barra de teclas |
| Desenhar e pintar | A caneta, com pressão; a ponta de borracha apaga |
| Mover, girar, escalar, Extrudar e as ferramentas de malha | Com a caneta: encoste e arraste; levante para confirmar (a caneta que paira não move nada) |
| Shift, Ctrl, Alt, Esc, Tab, Del | A barra de teclas na borda direita (Shift, Ctrl e Alt ficam presos até um novo toque) |
| Teclado da tela | ⌨ na barra de teclas |

Depois que a caneta é usada, um dedo sozinho não desenha mais, e a mão apoiada na tela é ignorada
(rejeição de palma). Os arquivos são abertos e salvos pelo seletor de arquivos do Android, e
**Arquivo > Compartilhar** envia o arquivo para outros apps.

---

## 4. Objetos e modelagem

**Modos**: **Object Mode** trabalha com objetos inteiros; **Edit Mode** (Tab) com vértices,
arestas e faces.

**Seleção**: clique seleciona, Shift + clique acrescenta ou tira, arrastar no vazio faz uma
caixa. **A** seleciona tudo, **Alt+A** nada, **L** o que está ligado ao que está sob o mouse.

**Adicionar formas**: **Shift+A** abre o menu Add (cubo, plano, parede, pirâmide, cilindro,
cone, prisma, esfera, câmera e osso). O número de lados das formas redondas fica na aba Tool.

**Transformar**:

1. **G** move, **R** gira, **S** escala.
2. Durante o movimento, **X / Y / Z** travam um eixo e Shift + eixo trava um plano.
3. Clique ou Enter confirma; botão direito ou Esc cancela.

Ao abrir um painel de modelo 3D, a ferramenta de seleção e o gizmo Move já vêm ativos.
O gizmo faz o mesmo com o mouse. A **orientação** (Global, Local, Normal, Gimbal, View, Cursor,
Parent) decide para onde apontam os eixos (Local segue os eixos do próprio objeto, que giram
quando você rotaciona o objeto; num osso, o **Z do Local aponta ao longo do osso, da base para a
ponta fina**); o **pivô** (seleção, origem ou cursor 3D) é o centro
dos giros. O **snap** (ímã) prende o movimento na grade; Ctrl inverte enquanto você move.

**Modelar no Edit Mode**:

| Tecla | Ação |
|---|---|
| E | Extrudar |
| Ctrl+R | Loop Cut (corte em volta), com deslize |
| F | Preencher (criar face) |
| X / Delete | Apagar |
| Shift+D | Duplicar |
| Ctrl+J / P | Juntar objetos / separar a seleção |
| Shift+N | Inverter normais |
| Alt+Shift+N | Recalcular normais para fora (o menu Mesh também tem *Inside*, para dentro) |
| Alt+E | Menu de extrusão: região, ao longo das normais, cada face, arestas, vértices |
| I | Inset Faces (I de novo: cada face separada) |
| Ctrl+B / Ctrl+Shift+B | Bevel de arestas / vértices (roda ou +/-: segmentos) |
| K | Knife (faca): clique os pontos, Enter corta, Z corta através, Backspace tira um ponto |
| G G / Shift+V | Edge Slide / Vertex Slide (deslizar aresta / vértice) |
| Alt+S | Shrink/Fatten (encolher / engordar) |
| V / Alt+V | Rip / Rip Fill (rasgar / rasgar e preencher) |
| H / Shift+H / Alt+H | Esconder o que a seleção toca / esconder o resto / mostrar de novo |

No Edit Mode cada ferramenta também tem um **botão** na coluna à esquerda da visão, abaixo dos
botões do gizmo (mover / girar / escalar): pare o mouse num deles para ver o nome e o atalho e clique para começar.

As ferramentas que seguem o mouse (Inset, Bevel, Smooth, deslizes, Shrink/Fatten, variantes da
extrusão) terminam com um clique ou Enter; botão direito ou Esc devolve a malha como estava. O
menu Mesh também tem **Smooth Vertices** (suavizar) e **Poly Build**: com o Poly Build ligado,
Ctrl+clique perto de uma aresta de borda cria uma face até o mouse, Ctrl+clique num vértice preenche um
triângulo até ele, Shift+clique apaga uma face e Esc desliga. As faces escondidas continuam
escondidas ao salvar; o Object Mode mostra todas.

O **espelho** (barra do topo ou aba Tool) repete as edições do outro lado do eixo X ou Y.

---

## 5. UV e pintura

O **UV** diz qual parte da textura aparece em cada face.

- **U** faz o UV automático do modelo todo. O menu UV também desdobra a seleção e projeta da
  vista.
- **UV Editing** (botão da barra) abre os UVs num painel à direita, sobre a textura do
  **material ativo** (o sprite de textura próprio dele, no tamanho dele): selecione faces ou
  cantos e mova os UVs em pixels inteiros. Sem material (o material padrão, cinza) não há
  textura atrás dos UVs. A pintura aparece na hora, enquanto você desenha, no painel e no modelo.
- O botão **Mode** no topo troca o painel entre **UV** (selecionar e mover UVs; as ferramentas
  de pintura não alteram nada ali) e **Paint**. No Paint o sprite de textura do material ativo
  abre no mesmo editor 2D da aba do sprite, com os UVs desenhados por cima: use qualquer
  ferramenta da barra exatamente como num sprite (lápis, linha, retângulo, balde, seleção,
  mover, texto...), com os atalhos delas depois de um clique no painel. A visão 3D mostra cada
  traço enquanto você desenha. Uma layer com o olho desligado fica oculta ali e não é pintada.
  Selecionar um objeto torna o material dele o ativo, e o painel mostra o sprite desse material.
  Sem material ativo, o painel pede para você atribuir um.

**Densidade de pixel: o mesmo tamanho de pixel no modelo todo.** Na aba **Tool**, o painel
**Pixel Density** diz o tamanho de um pixel no modelo:

1. Escolha um **Preset** (Chunky 8, Standard 16, Fine 32, Detailed 64 pixels por unidade) ou
   digite **Pixels per Unit**. Formas novas, extrusões e desdobramentos usam esse valor, e ele é
   salvo no arquivo.
2. **Needed** diz, para cada material, o tamanho de textura que ele precisa nessa densidade
   (**Default Material** é o das faces sem material: só os UVs delas são organizados).
3. Aperte **Fit Texture and Unwrap**: o sprite de textura de cada material cresce para esse
   tamanho (nunca diminui) e cada face fica plana, no formato real, com pixels quadrados em todo
   lugar e o alto do mundo para cima. Ou aperte **Pixel Art Unwrap** para desdobrar só a seleção
   nas texturas que você já tem.
4. Para testar outro tamanho de pixel num modelo pintado, mude a densidade e desdobre de novo: a
   pintura acompanha as novas UVs (redimensionada), em todos os quadros. **Ctrl+Z** traz de volta
   o que você tinha.
5. Num modelo feito em outro lugar, **UVs Now** mostra a densidade das UVs dele; **Use the Density
   of the UVs** a adota, para as partes novas ganharem o mesmo tamanho de pixel.
6. Faces que devem ficar iguais (os dois lados de um caixote) podem dividir os pixels: selecione-as
   no Edit Mode e use **UV > Stack UVs**. Faces vizinhas que devem ser pintadas como uma imagem só
   (dobrando uma quina) viram uma ilha com **UV > Keep UVs Together (Join)**. Os dois continuam
   valendo em todo Pixel Art Unwrap; **Unstack UVs** e **Release Joined Faces** os desfazem,
   **Select Linked UV Faces** acha o resto de um grupo, e o painel Pixel Density lista todos os
   grupos.
7. Uma linha fina de outra cor nas bordas das faces é uma emenda: a textura acaba bem na borda das
   UVs. Em **Texture Edges**, **Dilate Whole Texture** espalha as cores da arte nos texels vazios em
   volta (numa layer nova, a arte fica como está), ou **Dilate Selected Layer** faz isso na layer
   selecionada no sprite do material. **Fill Bleed** faz o balde ir alguns texels além das faces
   que ele preenche.

**Pintar no modelo**: escolha uma ferramenta do programa e use-a na visão 3D. Só faces **com
material** recebem tinta (cada uma pinta o sprite de textura do seu material); as faces sem
material usam o material padrão, um cinza fixo que nunca é pintado, e uma mensagem pede para você
atribuir um material antes. Pelo mesmo motivo, nenhuma layer pode ser adicionada ao sprite do
próprio modelo na timeline: adicione layers no sprite de um material.

- Lápis e as outras ferramentas de pintar pintam; a borracha apaga.
- O balde preenche a área da mesma cor dentro do UV da face (ou as faces selecionadas).
- O conta-gotas pega a cor; com o botão direito, a cor de fundo.
- A pintura usa o pincel, as cores, a camada e o quadro ativos. O contorno do pincel aparece sobre
  a superfície, no tamanho que ele vai pintar.
- Só o **objeto selecionado** recebe tinta, e ele mantém o contorno pontilhado enquanto você pinta.
  Para pintar outro, selecione-o antes (sem nada selecionado, o primeiro traço escolhe o objeto).
- Com o **espelho** ligado, os planos dele também aparecem durante a pintura.
- Também dá para pintar no **Pose Mode**, sobre o modelo posado.
- Os pincéis de textura do **Brush Manager** (Ver > Brush Manager) pintam o modelo também.

### Materiais (a aba Material)

Um **material** diz como um grupo de faces aparece: a cor, a textura e alguns ajustes que as
engines de jogos (Unity, Godot, qualquer visualizador glTF) entendem. **Cada material tem o seu
próprio sprite de textura**, guardado dentro do arquivo do modelo, com tamanho, layers e quadros
próprios. As layers do sprite do modelo não são texturas. Faces sem material usam o **material
padrão**: um cinza neutro fixo, só para ver a forma, que não pode ser editado nem pintado. O sprite
dele fica na memória como o editor da vista 3D: um modelo novo ou importado não abre aba 2D para
ele, só a aba 3D.

1. Abra a barra lateral (**N**) e a aba **Material**.
2. No Edit Mode selecione algumas faces (ou, no Object Mode, os objetos) e aperte **New
   Material**: as faces sem material já o recebem, e o material ganha o seu sprite de textura,
   preenchido com a cor base, do tamanho do sprite do modelo (um passo de desfazer).
3. Pinte as faces (na visão 3D ou no UV Editing, modo Paint): a tinta vai para o sprite de
   textura do material.

Outros ajustes úteis:

- **Base Color** multiplica a textura (branco a deixa como foi pintada); **Base Color from
  Foreground** pega a cor da barra de cores.
- **Blend Mode**: **Alpha Clip** para recortes (folhas, cercas, cabelo; pixels abaixo do limite
  viram buracos) ou **Alpha Blend** para vidro e água. Materiais novos começam em **Alpha Blend**:
  apague pixels da textura e o modelo mostra um buraco ali; pixels meio transparentes deixam ver
  o que está atrás.
- **Backface Culling** esconde o verso das faces; **Unlit** mostra a textura sem sombreamento,
  ideal para pixel art.
- **Texture Filter**: mantenha **Nearest** para pixels nítidos nas engines.
- **Metallic**, **Roughness**, **Normal Map** e **Emission** vão para as engines na exportação.
- **Assign** dá o material ativo à seleção; **Select** / **Deselect** escolhem as faces dele;
  **Remove Material from Selection** devolve as faces ao material padrão; **Remove Unused** apaga
  os materiais que nenhuma face usa (e os sprites de textura deles).
- **Duplicate Material** faz uma cópia com uma cópia do sprite de textura.

**A lista.** Cada material é uma linha: uma miniatura da textura, o nome (com um ponto laranja
quando a seleção o usa), quantas faces o usam e em quais objetos, e os quadros de arte. O
material ativo fica destacado; clicar numa linha o torna ativo, e o UV Editing mostra a textura
dele.

**Dando a cada malha o seu material.**

- Um objeto inteiro: no **Object Mode** selecione o(s) objeto(s), clique no material da lista e
  aperte **Assign to Objects** (todas as faces dos objetos selecionados o recebem).
- Parte de uma malha: aperte **Tab** (Edit Mode), selecione as faces (seleção de faces, **3**),
  clique no material e aperte **Assign**. **Select** mostra quais faces o têm.
- **New Material** com faces ou objetos selecionados dá o material novo aos que não têm nenhum.

**Art Timeline: cada material com os seus quadros de arte.** Os quadros do sprite podem servir
de arte: quadro 1 um rosto, quadro 2 outro, e assim por diante. Cada material escolhe qual quadro
do seu sprite de textura mostra, ao longo da animação. A animação 3D tem a sua própria contagem
de quadros, guardada no modelo; escolher um quadro na timeline 2D do sprite grava uma chave de arte
nela. Desligue **Key Sprite Frames** na aba Material se não quiser isso:

1. Clique no material na lista e vá ao painel **Art Timeline**.
2. Vá a um quadro da animação e defina **Art Frame** (ou aperte **Key Art Frame**, **I**): uma
   chave é criada ali. As chaves do material aparecem na linha do tempo enquanto a aba Material
   está aberta.
3. Vá a outro quadro e defina outro quadro de arte. O material mantém o quadro de arte até a
   próxima chave, então uma face pode piscar, falar ou trocar de roupa enquanto outro material
   fica igual.
4. **Delete Art Key** (**Alt+I**) apaga a chave deste quadro; **Follow the Timeline** apaga todas, e
   o material volta a mostrar o quadro em que a animação está (como um material sem chaves).

Cada action tem as suas chaves de arte. Pintar uma face pinta o quadro de arte que o material
dela mostra agora.

**Texture Sprite: o sprite próprio do material.** A textura de cada material é um sprite só dele,
com tamanho, layers e quadros próprios, guardado dentro do arquivo do modelo:

1. O **New Material** o cria, preenchido com a cor do material.
2. Aperte **Edit Texture Sprite**: o sprite abre numa aba própria, com a sua própria timeline.
   Desenhe com qualquer ferramenta 2D, crie layers e quadros. A vista 3D mostra as mudanças.
3. Feche a aba quando quiser: as mudanças ficam no modelo. **Salvar** (em qualquer das abas) salva
   o modelo com os seus sprites de textura.
4. Os quadros do sprite se repetem ao longo da animação; as chaves da **Art Timeline** do material
   escolhem um quadro do sprite.
5. Pintar as faces do material na vista 3D pinta o sprite dele (Ctrl+Z desfaz na vista 3D; com a
   aba dele aberta, na aba). Apagar o material tira o sprite dele do arquivo.
6. O UV Editing no modo **Paint** mostra o sprite próprio do material ativo: pinte ali com as
   ferramentas 2D, sobre as UVs. Clique nele antes: a timeline e as layers passam a mostrar o
   sprite do material, então **New Layer** cria a layer no material e as ferramentas pintam a
   layer ativa. Clique na vista 3D para voltar ao modelo. **Fit Texture and Unwrap** aumenta o sprite próprio do material
   quando ele é pequeno demais para a densidade. Selecione uma área ali e aperte **Delete** para
   apagar os pixels dela (ficam transparentes: um buraco no modelo).
7. Pintar na visão 3D vai para a **layer e o frame selecionados** no sprite do material, então
   deixe-o aberto (modo Paint do UV Editing ou **Edit Texture Sprite**) e escolha os dois antes.
   As layers se empilham como na timeline dele: suba ou desça uma layer nova ali para ela ficar
   por cima ou por baixo das outras.
8. Para mostrar uma layer só em parte da animação (uma piscada, uma cicatriz), vá até o frame na
   timeline 3D e clique no olho da layer no sprite do material: a chave fica gravada ali. Os
   olhos seguem as chaves quando o frame muda, e os renders as usam. **Clear Layer Keys** (aba
   Material) as apaga.

---

## 6. Barra lateral (N) e Outliner

**N** mostra ou esconde a barra lateral. O botão ▸ embaixo das abas a recolhe numa alça fina.

| Aba | Para quê |
|---|---|
| Item | Nome, posição, rotação, escala e medidas do objeto (ou da câmera selecionada) |
| Tool | Modo, seleção, gizmo, pivô, orientação, snap, grade, espelho, lados das formas, densidade de pixel |
| View | Projeção, lente, cursor 3D, sombreamento, piso, câmera, saída do render e painéis |
| Anim | Modo de animação, quadro, frame rate, keyframes, faixas e pai do objeto |
| Rig | Ossos: exibição, IK, pesos |
| Face | Expressões estilo PS1 e visibilidade |
| Material | Materiais: faces, cor, sprites de textura, alfa, emissão e ajustes para engines ([5](#materiais-a-aba-material)) |

Nos campos de número, arraste para mudar o valor ou clique para digitar. As setas ◂ ▸ dos campos
de escolha passam pelas opções.

O **Outliner** (Ver > 3D Outliner) mostra a cena em árvore: selecione, renomeie (F2), esconda
(olho), arraste um item sobre outro para criar o pai. Os objetos filhos da armature aparecem
dentro dela, depois dos ossos.

---

## 7. Animação

### 7.1 Conceitos

- **Quadros**: os quadros (frames) do sprite são os quadros da animação. A duração de cada um
  vem do sprite.
- **Keyframe**: guarda a posição, a rotação e a escala de um objeto ou osso num quadro. Entre
  duas keyframes o programa calcula o movimento sozinho.
- **Pose de descanso**: o modelo como você modelou. A animação fica guardada à parte e nunca a
  altera.
- **Não precisa de ossos**: qualquer objeto pode ser animado. Ossos servem para dobrar a malha.

| Modo | Como entrar | Para quê |
|---|---|---|
| Pose Mode | Ctrl+Tab ou menu de modo | Posar objetos e ossos e criar keyframes |
| Bone Edit | Menu de modo | Criar e editar o esqueleto |
| Weight Paint | Menu de modo | Pintar quanto cada osso move a malha |

**Tab** volta ao Edit Mode, e o menu de modo volta a qualquer modo.

### 7.2 Tutorial: animar um objeto

Exemplo: uma caixa que sobe e desce.

1. Selecione a caixa no Object Mode.
2. Crie quadros: **Alt+N** (ou o botão *New Frame* da linha do tempo) adiciona um quadro depois
   do atual. Crie uns 12.
3. No quadro 1, pressione **I**: uma keyframe aparece como um losango na linha do tempo.
4. Clique no quadro 7 da linha do tempo, pressione **G**, depois **Z**, mova e clique.
5. Pressione **I** de novo.
6. No quadro 12, devolva a caixa para baixo e pressione **I**.
7. **Space** (ou ▶) toca a animação; o botão vira ❚❚ (pausa) enquanto toca.

Dicas:

- Mudanças sem **I** são temporárias e somem ao trocar de quadro.
- Com o **Auto Keying** ligado (ponto vermelho na linha do tempo), mover, girar ou escalar já
  grava a keyframe. Terminar uma pintura também grava a keyframe do objeto pintado.
- **Alt+I** apaga as keyframes do quadro atual.

### 7.3 Linha do tempo

Botões, da esquerda para a direita (pare o mouse sobre eles para ver a dica):

| Botão | Ação |
|---|---|
| ▾ | Recolher a linha do tempo |
| ⏮ ◀ ▶ ▶ ⏭ | Primeiro, anterior, tocar / pausar (Space), próximo, último quadro |
| ◆ | Insert Keyframe (I) |
| ◆ riscado | Delete Keyframe (Alt+I) |
| ● | Auto Keying |
| New Frame / Remove Frame | Novo quadro depois do atual (Alt+N) / remover o atual (Alt+Shift+C) |
| Frame | O quadro atual: clique para digitar |
| fps | A **taxa de quadros** (padrão 12 fps): um menu com valores comuns ou um valor seu |
| Faixa e Graph | A faixa ativa e o Graph Editor |

Os quadros têm largura fixa e começam à esquerda; a roda do mouse sobre a linha do tempo a rola
quando há muitos quadros. Nos modos de animação, as teclas **←/→** trocam de quadro (Shift:
primeiro / último) e **↑/↓** pulam para a próxima / anterior keyframe.

Os losangos mostram as keyframes do que está selecionado (de tudo, se nada estiver), incluindo
expressões e visibilidade.

### 7.4 Trabalhar com keyframes na linha do tempo

| Ação | Como |
|---|---|
| Selecionar as keyframes de um quadro | Clique no losango (ele fica laranja) |
| Acrescentar ou tirar da seleção | Shift + clique no losango |
| Selecionar todas | Ctrl+A com o mouse sobre a linha do tempo |
| Mover | Arraste um losango selecionado: todos os selecionados andam juntos |
| Copiar | **Ctrl+C** (sem seleção, copia as do quadro atual) |
| Colar | Vá ao quadro de destino e **Ctrl+V**: a primeira keyframe copiada vai para o quadro atual e as outras mantêm a distância |
| Apagar | **Delete** ou **X** com o mouse sobre a linha do tempo (sem seleção: as do quadro atual) |
| Menu | Botão direito sobre os quadros: Copy, Paste Here, Delete, Select All, Deselect |

Mover, colar e apagar valem para todas as linhas mostradas: objetos, ossos, IK, expressões e
visibilidade. Cada ação é um passo de desfazer.

### 7.5 Quadros e texturas

- **New Frame** copia a duração do quadro atual e **liga** (Link Cels) as texturas do quadro
  novo às do anterior: a textura não é duplicada.
- **Remove Frame** apaga o quadro atual. As keyframes depois dele andam junto, nos dois casos.
- **Link Repeated Textures** (aba Anim) liga os quadros cuja textura é igual à do quadro
  anterior ou está vazia, para economizar memória.
- Com o **Auto Keying** ligado, pintar um quadro cuja textura está ligada a outros dá a ele uma
  **cópia própria**: só aquele quadro muda.
- A **taxa de quadros** (fps) muda a duração de todos os quadros do sprite.

### 7.6 Graph Editor

O botão **Graph** abre as curvas (posição, rotação e escala) do objeto ou osso ativo acima da
linha do tempo. Arraste um ponto para mudar o valor e o quadro. **T** troca a interpolação:
**Constant** (pula, bom para pixel art), **Linear** ou **Bezier** (acelera e freia suave).

### 7.7 Hierarquia (pai e filho)

Um filho acompanha o pai. Selecione os filhos e, por último, o pai (o item ativo), e pressione
**Ctrl+P**:

- **Object**: os objetos viram filhos do objeto ativo.
- **Bone**: os objetos ficam presos ao osso ativo.
- **Armature Deform: With Automatic Weights**: as malhas passam a dobrar com os ossos.
- **With Empty Groups**: o mesmo, sem pesos, para pintar no Weight Paint.
- No Bone Edit: **Connected** (a base vai para a ponta do pai) ou **Keep Offset**.

A posição, a rotação e a escala de um filho são **relativas ao pai**, como no Blender:

- mover, girar ou escalar o pai no Object Mode (G / R / S, o gizmo ou a aba Item) leva junto os
  filhos, e os filhos deles;
- a aba **Item** de um filho mostra o **Parent** e a **Location (from parent)**: a distância do
  centro do pai, ao longo dos eixos do pai. **Rotation** e **Scale** giram e esticam o filho nos
  eixos do pai;
- no Pose Mode, os keys de um filho ficam no espaço do pai, então acompanham a animação do pai.

**Malha e armature, como no Blender**: no Object Mode clique na malha, **Shift+clique** num osso
da armature (a armature fica por último) e pressione **Ctrl+P**:

- **Armature Deform: With Automatic Weights**: a malha dobra com os ossos (a escolha comum).
- **With Empty Groups**: ligada, sem pesos. Para peças rígidas (robôs, armaduras), vá ao Edit
  Mode, selecione os vértices de uma peça, pressione **Ctrl+G > Assign to Bone (100%)** e escolha
  o osso.
- **Bone**: a malha segue o osso ativo inteira, sem dobrar (espadas, acessórios).
- **Object**: a malha segue a armature sem dobrar.

Depois de qualquer uma, mover, girar ou escalar a armature no Object Mode leva a malha junto.

**Alt+P** desfaz o parentesco.

### 7.8 Tutorial: esqueleto (ossos)

Exemplo: um braço que dobra.

1. Coloque o cursor 3D no ombro (Shift + botão direito).
2. Pressione **Shift+A > Armature**: o Bone Edit abre com um osso no cursor (**Shift+A > Bone**
   cria um osso emendado na ponta do osso ativo).
3. Clique na ponta do osso e use **G** para levá-la ao cotovelo.
4. **E** extruda um osso emendado: leve-o ao pulso e clique.
5. Volte ao Object Mode, selecione a malha e pressione **Ctrl+P > Armature Deform: With
   Automatic Weights** (ou **Automatic Weights** na aba Rig).
6. **Ctrl+Tab** (Pose Mode): clique no segundo osso, **R** para girar e **I** para gravar.
7. Troque de quadro, gire de novo e **I**.

No Bone Edit, **G / R / S** movem, giram e escalam as juntas, **E** extruda e **X** apaga. A aba
Rig muda a exibição dos ossos (Octahedral, Stick, B-Bone, Envelope, Wire), mostra nomes e liga o
modo wireframe.

### 7.9 Pesos e IK

- **Weight Paint**: as faces mostram o peso do osso ativo, de azul (0) a vermelho (1). Pinte com
  o pincel; Shift tira. No topo da aba Rig: os sliders *Weight* e *Radius* (arraste ao longo da barra;
  *Radius* é o tamanho do pincel, o círculo na vista), **Automatic Weights** e **Clear Weights**.
  **[** e **]** na vista diminuem e aumentam o pincel.
- **Parent to Bone, Rigid** (aba Face) prende peças inteiras a um osso, sem dobrar.
- **IK**: na aba Rig, escolha um *IK Target* para o osso da ponta da cadeia; mover o alvo dobra a
  cadeia. Há *Chain Length*, *Pole*, *Influence*, *Stretch*, limites de rotação e planos 2D.
  **Auto IK** (ligado por padrão) faz o G num osso puxar a cadeia.
  Um osso filho que não está emendado mostra uma linha pontilhada até o pai.
- No **Object Mode** a armadura é um objeto: clique num osso para selecioná-la (laranja) e use
  G/R/S ou o gizmo para mover, girar ou escalar ela inteira, X para apagar, Tab para editar os ossos. Pare o mouse sobre qualquer
  botão (barra superior, timeline, barra lateral, Outliner) para ver o atalho e o que ele faz.

### 7.10 Faixas (tracks)

Uma faixa (action) é uma animação com nome: andar, correr, pular. Na aba Anim: escolha a faixa,
crie (*New Track*), duplique, apague e defina o comprimento. *Fake User* guarda uma faixa mesmo
sem uso.

---

## 8. Rosto estilo PS1 / N64 (expressões)

Nos jogos de PS1 e N64, os olhos e a boca não eram animados mexendo vértices: eram poucas faces
cujo UV "pulava" para outro desenho de uma grade na textura (piscar, olhar para o lado, surpresa,
dor). A aba **Face** faz isso.

**Preparar a textura**: desenhe a primeira expressão onde o UV das faces dos olhos (ou da boca)
já está. As outras expressões vão numa grade ao lado, cada uma do mesmo tamanho.

**Passo a passo**:

1. No **Edit Mode**, selecione as faces dos olhos (ou da boca).
2. Na aba **Face**, clique em **New Expression**. A área atual do UV vira a **célula 1**, e são
   criadas 4 células em linha, à direita dela. As células vazias já começam com uma **cópia do
   desenho** (os olhos abertos, por exemplo): basta pintar o que muda em cada uma. Células que já
   têm desenho nunca são apagadas.
3. Em **Cell Grid**, ajuste:
   - **Cells**: quantas expressões há;
   - **Columns**: quantas por linha (as outras descem para a linha de baixo);
   - **Width / Height**: a distância entre uma célula e a próxima, em pixels da textura.
   Com a aba Face aberta, o **UV Editing** mostra as células numeradas, com a atual em amarelo.
4. O **seletor** mostra uma miniatura de cada célula. Clique numa miniatura (ou em **Previous /
   Next Cell**): ela passa a valer **a partir do quadro atual**, e a vista entra no **Pose Mode**,
   onde as expressões aparecem.
5. Para desenhar uma célula vazia, escolha-a no seletor e **pinte direto no modelo** (ou no UV
   Editing). Esses desenhos valem para todos os quadros: mesmo com o Auto Keying, eles não criam
   keyframe nem cópia da textura.
   Dica: **Copy to Next Cell** copia a célula mostrada para a próxima e já a mostra; pinte só a
   diferença (olho meio fechado, depois fechado...).
6. Para animar, vá a cada quadro e clique na expressão desejada. A troca não tem transição: a
   célula muda de uma vez, como nos jogos.

Os keys das expressões aparecem na linha do tempo e podem ser movidos, copiados, colados e
apagados como os outros (seção 7.4). **Select Its Faces** volta ao Edit Mode com as faces da
expressão selecionadas, e **Delete Expression** a apaga.

**Visibilidade**: **Hide from This Frame** (aba Face) esconde os objetos selecionados a partir do
quadro atual e **Show from This Frame** os mostra de novo. Serve para trocar peças inteiras (uma
boca aberta e outra fechada, por exemplo). Objetos escondidos assim aparecem no Object Mode, mas
não no Pose Mode: ao entrar no Pose Mode, o editor avisa quantos objetos as chaves escondem. No
Pose Mode, **H** esconde os ossos selecionados e **Alt+H** os mostra de novo, como no Blender (só
na vista, sem chave).

**Selecionar todos os ossos**: **L** (ou **Select All Bones** nos menus Pose / Armature e na aba
Rig) seleciona todos os ossos da armature, e só eles, no Pose Mode e no Bone Edit; ossos escondidos
ficam de fora. No Object Mode, com a armature selecionada, o L entra no Pose Mode com todos os ossos.

---

## 9. Câmeras e render

1. **Shift+A > Camera** cria uma câmera alinhada à vista.
2. **Numpad 0** mostra a vista pela câmera ativa; **Ctrl+Numpad 0** torna a câmera selecionada a
   ativa; **Ctrl+Alt+Numpad 0** alinha a câmera à vista.
3. **Lock Camera to View** (aba View): navegar move a câmera.
4. **Ctrl+B** marca uma região do render; **Ctrl+Alt+B** a apaga.
5. **Camera Preview** (Ver > 3D Camera Preview) mostra ao vivo o que a câmera vê, com **Capture
   Image** (o quadro atual) e **Render Animation** (todos os quadros, ou só os com keyframes).
   A lista mostra todas as câmeras da cena: um clique escolhe a câmera do render. **Size**
   escolhe a saída entre as resoluções de tela comuns (720p, 1080p, 4K, celular em retrato,
   quadrado...).
6. **Ver > Duplicate View** abre outra visão 3D do modelo, por exemplo uma pela câmera e outra
   para trabalhar.

O render vira um **sprite novo**, que pode ser exportado como PNG, GIF ou folha de sprites. A
câmera também pode ter keyframes (I / Alt+I): posição, rotação e lente.

### Importar e exportar modelos 3D

- **File > Import 3D Model...** abre um `.glb`, `.gltf`, `.fbx`, `.dae`, `.obj`, `.stl` ou
  `.ply` como um modelo novo. Os **materiais** vêm junto (aba Material) e **cada textura vai para
  o sprite de textura próprio do seu material**; um material sem textura ganha um sprite
  preenchido com a cor dele, pronto para pintar. Importado num arquivo que já tem modelo, as faces
  sem material ganham um material e um sprite de textura próprios (com o nome do arquivo). Mapas
  de normal e de emissão chegam como layers do sprite. **Shift+A > Import Model...** junta os objetos de um arquivo ao modelo que está aberto.
- **File > Import 3D Model into This File...** (**Ctrl+Alt+M**) importa para o arquivo cuja
  janela está em foco, sem abrir outro: se ele tem modelo 3D, os novos objetos e materiais entram
  nele; se não tem, o modelo importado passa a ser o modelo dele. As texturas vão para os sprites
  de textura próprios dos materiais (a tela não muda).
- Do **glTF / GLB e do FBX** vêm o **esqueleto** (ossos, hierarquia e pesos) e as
  **animações**, cada uma como uma faixa ([7.10](#710-faixas-tracks)); o sprite ganha um quadro para cada
  quadro da animação mais longa.
- **Um arquivo só com esqueleto** (um rig de animação) também funciona. Para usá-lo com uma
  malha nova:
  1. abra ou crie o modelo com a malha e use **Shift+A > Import Model...** escolhendo o
     esqueleto: os ossos e as faixas dele entram no modelo (uma faixa de mesmo nome recebe as
     novas chaves);
  2. mova ou escale a malha para que ela caiba nos ossos;
  3. selecione a malha e use **Ctrl+P > With Automatic Weights** (ou **Automatic Weights** no
     Weight Paint) e, se precisar, ajuste os pesos com o pincel;
  4. escolha a faixa na aba Anim e aperte Play.
- **File > Export 3D Model...** (ou **Shift+A > Export Model...**): escolha o nome e o formato do
  arquivo e depois marque **Only the selected objects** (só os selecionados), **Bones and
  animations** (glTF, GLB e FBX) e **Texture and materials** (cada material com seus ajustes e
  cada sprite de textura como uma imagem; as faces sem material recebem o cinza padrão). Para motores de jogos, o **GLB** é a melhor escolha:
  um arquivo só com a malha, os materiais e suas texturas, o esqueleto e todas as ações. Scripts
  também podem exportar `noObjects: 1` (só a armadura, sem malhas) ou `armature: 0` (só as malhas,
  sem ossos).

---

## 10. Atalhos

| Atalho | Ação |
|---|---|
| Ctrl+Shift+M | Abrir a visão 3D |
| Ctrl+Alt+M | Importar um modelo 3D no arquivo em foco |
| Tab | Object Mode / Edit Mode |
| Ctrl+Tab | Pose Mode |
| G / R / S | Mover / girar / escalar |
| X / Y / Z | Travar eixo (durante G/R/S) |
| Shift+A | Adicionar (formas, câmera, ossos) |
| E / Ctrl+R / F | Extrudar / Loop Cut / preencher |
| Alt+E / I / Ctrl+B / K | Menu de extrusão / inset / bevel / faca |
| G G / Alt+S / V | Deslizar aresta / encolher-engordar / rasgar |
| X / Delete | Apagar |
| Shift+D / Ctrl+J / P | Duplicar / juntar / separar |
| U | UV automático |
| A / Alt+A / L | Selecionar tudo / nada / ligado (nos ossos, L seleciona todos os ossos da armature) |
| Ctrl+S, Ctrl+O... | Os atalhos do programa funcionam na visão 3D (Ctrl+S salva; não escala) |
| H / Shift+H / Alt+H | Esconder / esconder os outros / mostrar tudo |
| Z | X-ray |
| T | Trocar o gizmo |
| N | Barra lateral |
| Ctrl+P / Alt+P | Menu de parentesco / limpar |
| Ctrl+G (Edit Mode) | Pesos de osso dos vértices selecionados |
| I / Alt+I | Inserir / apagar keyframe |
| Space | Tocar / pausar |
| ← / → (Shift) | Quadro anterior / próximo (primeiro / último), nos modos de animação |
| ↑ / ↓ | Próxima / anterior keyframe, nos modos de animação |
| Alt+N / Alt+Shift+C | Novo quadro / remover quadro |
| Ctrl+C / Ctrl+V (linha do tempo) | Copiar / colar keyframes |
| Delete ou X / Ctrl+A (sobre a linha do tempo) | Apagar / selecionar keyframes |
| Numpad 0 | Vista da câmera |
| Ctrl+B / Ctrl+Alt+B | Região do render / apagar a região |
| 1 / 3 / 7 (Ctrl inverte), 5 | Vistas / perspectiva ou ortográfica |
| Home ou ponto | Enquadrar a seleção |
| Shift+C | Cursor 3D na origem |

---

## 11. Problemas comuns

**O V (valor) do seletor de cores parece errado.**
V é o valor HSV, de 0 (preto) a 100 (a versão mais clara da cor). Vermelho, verde ou azul puros
têm V 100, mesmo sem parecerem igualmente claros.

**Mexi no objeto, troquei de quadro e a mudança sumiu.**
Ela não foi gravada. Pressione **I** antes de trocar de quadro, ou ligue o **Auto Keying**.

**Troquei a expressão (ou a animação) e nada mudou na vista.**
As animações aparecem no **Pose Mode** (Ctrl+Tab). Clicar numa célula do seletor da aba Face já
entra nele.

**Ctrl+Tab não entra no Pose Mode.**
Use o menu de modo no canto superior esquerdo, ou o campo *Mode* da aba Anim.

**A malha não dobra com o osso.**
Faltam pesos: selecione a malha e o esqueleto e use **Ctrl+P > With Automatic Weights**, ou
**Automatic Weights** na aba Rig. Confira se o osso tem *Deform* ligado.

**Pintei um quadro e todos os outros mudaram.**
As texturas dos quadros estão ligadas (Link Cels). Ligue o **Auto Keying** antes de pintar: o
quadro pintado ganha uma cópia própria da textura.

**A animação está rápida ou lenta demais.**
Mude a **taxa de quadros** (botão fps da linha do tempo) ou afaste as keyframes arrastando os
losangos.

**Um arquivo de modelo não é importado.**
A mensagem diz o motivo (por exemplo "the file is cut" ou "a face uses a missing vertex"): o
arquivo está danificado ou usa algo que o importador não lê. Exporte-o de novo no programa que o
criou, de preferência como glTF / GLB. Um `.ase3d` com o modelo 3D danificado abre com os valores
sem sentido trazidos de volta aos seus limites.

**O programa não abre no Windows.**
Abra pelo **Libre3DModeler.exe** e mantenha a pasta `app` junto dele, com todos os arquivos.

**No Android, o dedo não desenha.**
Depois que a caneta é usada, um dedo sozinho só toca e clica, para a mão apoiada não deixar
marcas. Desenhe com a caneta, ou reabra o app para desenhar com o dedo de novo.

**No Android, as barras do sistema cobrem o app.**
Deslizar da borda mostra as barras por um momento; elas se escondem sozinhas. Voltar do seletor
de arquivos também as esconde.
