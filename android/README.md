# Libre 3D Modeler para Android (experimental) / for Android (experimental)

[Português](#português) · [English](#english)

## Português

Esta pasta tem a versão experimental para tablets Android. É o mesmo programa do desktop, compilado para Android, com:

- **Toque:** um dedo toca e clica; um toque longo é o clique direito (menus); dois dedos fazem pinça (zoom) e deslizam (rolam a tela, giram a vista 3D); três dedos deslizam para mover a vista 3D; dois toques rápidos com dois dedos desfazem e com três refazem.
- **Caneta:** desenha com pressão e mostra o pincel ao pairar sobre a tela. A ponta de borracha apaga, e com o botão lateral pressionado a caneta faz o clique direito. Ao mover, girar, escalar, Extrudar ou usar uma ferramenta de malha, a caneta só muda a malha enquanto toca a tela, e levantar confirma.
- **Rejeição de palma:** depois que a caneta é usada, um dedo sozinho não desenha mais. Um contato maior que um dedo (a palma), um contato que o Android marca como palma e os dedos que tocam enquanto a caneta está perto da tela (e até 0,6 s depois) são ignorados.
- **Tela cheia:** as barras do sistema ficam escondidas; deslize da borda para vê-las.
- **Barra de teclas** na borda direita, ao lado da tela do programa (não a cobre): Shift, Ctrl e Alt ficam presos até um novo toque; Esc, Tab, Del, desfazer, refazer e o teclado da tela.
- **Arquivos:** abrir, salvar, importar e exportar usam o seletor de arquivos do Android. O programa trabalha numa cópia local e grava de volta no documento escolhido a cada mudança.
- **Vídeo MP4 (H.264)** pelo codificador do próprio Android (MediaCodec).
- **Compartilhar** pelo menu de compartilhamento do Android.

Requisitos do aparelho: Android 8.0 ou mais novo, processador ARM de 64 bits (arm64-v8a). O APK também roda no emulador x86_64.

Limites conhecidos:
- Uma exportação que grava arquivos ao lado do escolhido (a textura PNG do FBX, OBJ ou DAE) deixa esses arquivos só na pasta do app. Use GLB, que leva tudo num arquivo só.
- `fetch()` de scripts não acessa endereços https (o build Android não tem OpenSSL).
- A interface é a do desktop: em celulares fica pequena. Ajuste em **Editar > Preferências > Geral > Escala da tela**.

### Compilar

Ferramentas: Android SDK (plataforma 37, build-tools 36), NDK r27, JDK 17, CMake 4.1 ou mais novo, Ninja, Git Bash ou bash, e um compilador C++ do computador (MSYS2 UCRT64 no Windows, g++ no Linux) para a ferramenta `gen`.

```
cd android
./build.sh            # APK release em android/out/
./build.sh debug      # APK de depuração
```

`scripts/env.sh` acha sozinho o SDK do Android Studio (`%LOCALAPPDATA%\Android\Sdk` ou `~/Android/Sdk`) ou o de uma instalação do Unity. Para outros lugares, defina `ANDROID_HOME`, `ANDROID_NDK_HOME`, `JAVA_HOME`, `CMAKE` e `NINJA`.

Etapas (cada uma pode rodar sozinha):

| Script | O que faz |
|---|---|
| `scripts/fetch-deps.sh` | Baixa SDL2, SDL2_image, libpng, libjpeg-turbo, giflib, freetype e libarchive (com checksum) em `.cache/src` |
| `scripts/build-deps.sh` | Compila as bibliotecas para cada ABI em `.cache/prefix/<abi>` |
| `scripts/build-native.sh` | Compila o `gen` para o computador, depois o programa (`libmain.so`) para cada ABI em `app/src/main/jniLibs`, e copia `data/` para os assets |
| `./gradlew assembleRelease` | Monta o APK |

`RELEASE_VERSION=1.2.3 ./build.sh` define a versão. `ABIS=arm64-v8a ./build.sh` compila só uma ABI. `RELEASE_VERSION=1.2.3 ./build.sh bundle` gera o App Bundle (`.aab`) da Play Store e exige a chave de assinatura.

Assinatura: o APK release usa a chave descrita em `~/.android/libre3dmodeler-keystore.properties` (ou no arquivo de `L3D_KEYSTORE_PROPERTIES`) ou, na falta dela, em `signing/libre3dmodeler-keystore.properties` na raiz do repositório (fora do Git), com `storeFile`, `storePassword`, `keyAlias` e `keyPassword`. Sem esse arquivo, ele é assinado com a chave de depuração.

### Organização

| Caminho | Conteúdo |
|---|---|
| `app/src/main/java/org/libre3dmodeler/android/` | A atividade (pasta de dados, seletor de arquivos, compartilhar, tela cheia), a view de toque e caneta (rejeição de palma), a barra de teclas, a cópia de volta para os documentos e o provedor de arquivos |
| `../src/she/android/` | O lado nativo: pastas, ponte JNI, seletor de arquivos |
| `../src/she/sdl2/she.cpp` | Os gestos de toque (os mesmos da versão web) |
| `../src/model3d/video.cpp` | O MP4 pelo MediaCodec |
| `cmake/` | Builds CMake para o giflib e para as cópias de pixman e tinyxml2 do repositório |

## English

This folder holds the experimental version for Android tablets. It is the desktop program compiled for Android, with:

- **Touch:** one finger taps and clicks; a long press is a right click (menus); two fingers pinch (zoom) and slide (scroll the canvas, turn the 3D view); three fingers slide to move the 3D view; a quick two-finger tap undoes and a three-finger tap redoes.
- **Stylus:** draws with pressure and shows the brush while it hovers. The eraser end erases, and with the side button held the stylus makes a right click. In a move, rotate, scale, Extrude or mesh tool, the stylus changes the mesh only while it touches, and lifting it confirms.
- **Palm rejection:** once the stylus has been used, a lone finger no longer draws. A contact larger than a finger (the palm), a contact that Android marks as a palm, and fingers that touch while the stylus is near the screen (and up to 0.6 s after) are ignored.
- **Full screen:** the system bars stay hidden; swipe from the edge to show them.
- **Key bar** on the right edge, beside the program's screen (it does not cover it): Shift, Ctrl and Alt stay held until tapped again; Esc, Tab, Del, undo, redo and the on-screen keyboard.
- **Files:** open, save, import and export use the Android file picker. The program works on a local copy and writes it back to the picked document after each change.
- **MP4 video (H.264)** through Android's own encoder (MediaCodec).
- **Share** through the Android share sheet.

Device requirements: Android 8.0 or newer, 64-bit ARM processor (arm64-v8a). The APK also runs in the x86_64 emulator.

Known limits:
- An export that writes files next to the chosen one (the PNG texture of FBX, OBJ or DAE) leaves those files in the app's folder only. Use GLB, which keeps everything in one file.
- Script `fetch()` cannot reach https addresses (the Android build has no OpenSSL).
- The interface is the desktop one: on phones it is small. Change it in **Edit > Preferences > General > Screen Scaling**.

### Building

Tools: Android SDK (platform 37, build-tools 36), NDK r27, JDK 17, CMake 4.1 or newer, Ninja, Git Bash or bash, and a C++ compiler for the computer (MSYS2 UCRT64 on Windows, g++ on Linux) for the `gen` tool.

```
cd android
./build.sh            # release APK in android/out/
./build.sh debug      # debug APK
```

`scripts/env.sh` finds the Android Studio SDK (`%LOCALAPPDATA%\Android\Sdk` or `~/Android/Sdk`) or the one of a Unity install. For other places, set `ANDROID_HOME`, `ANDROID_NDK_HOME`, `JAVA_HOME`, `CMAKE` and `NINJA`.

Steps (each one can run alone):

| Script | What it does |
|---|---|
| `scripts/fetch-deps.sh` | Downloads SDL2, SDL2_image, libpng, libjpeg-turbo, giflib, freetype and libarchive (checksummed) into `.cache/src` |
| `scripts/build-deps.sh` | Builds the libraries for each ABI into `.cache/prefix/<abi>` |
| `scripts/build-native.sh` | Builds `gen` for the computer, then the program (`libmain.so`) for each ABI into `app/src/main/jniLibs`, and copies `data/` to the assets |
| `./gradlew assembleRelease` | Packages the APK |

`RELEASE_VERSION=1.2.3 ./build.sh` sets the version. `ABIS=arm64-v8a ./build.sh` builds one ABI only. `RELEASE_VERSION=1.2.3 ./build.sh bundle` makes the App Bundle (`.aab`) for Google Play and needs the signing key.

Signing: the release APK uses the key described in `~/.android/libre3dmodeler-keystore.properties` (or the file in `L3D_KEYSTORE_PROPERTIES`), else in `signing/libre3dmodeler-keystore.properties` at the root of the repository (not in Git), with `storeFile`, `storePassword`, `keyAlias` and `keyPassword`. Without that file it is signed with the debug key.

### Layout

| Path | Contents |
|---|---|
| `app/src/main/java/org/libre3dmodeler/android/` | The activity (data folder, file picker, share, full screen), the touch and stylus view (palm rejection), the key bar, the write-back to documents and the file provider |
| `../src/she/android/` | The native side: folders, JNI bridge, file picker |
| `../src/she/sdl2/she.cpp` | The touch gestures (the same as the web version) |
| `../src/model3d/video.cpp` | MP4 through MediaCodec |
| `cmake/` | CMake builds for giflib and for the repository's copies of pixman and tinyxml2 |
