# Ambiente de desenvolvimento do Libre 3D Modeler

Como preparar o computador, compilar, testar e empacotar o Libre 3D Modeler no **Windows**
(MSYS2) e no **Linux** (Ubuntu/Debian, inclusive pelo WSL), e o APK para **Android** (experimental).

## Sumário

1. [Visão geral](#1-visão-geral)
2. [Windows](#2-windows)
   - [2.1 Instalar o Git](#21-instalar-o-git)
   - [2.2 Instalar o MSYS2](#22-instalar-o-msys2)
   - [2.3 Instalar as dependências](#23-instalar-as-dependências)
   - [2.4 Baixar o código](#24-baixar-o-código)
   - [2.5 Compilar com o build-windows.bat](#25-compilar-com-o-build-windowsbat)
   - [2.6 Compilar à mão](#26-compilar-à-mão)
3. [Linux e WSL](#3-linux-e-wsl)
4. [Testes](#4-testes)
5. [Pacotes para distribuir](#5-pacotes-para-distribuir)
6. [Organização do código](#6-organização-do-código)
7. [Editor e depuração](#7-editor-e-depuração)
8. [Problemas comuns](#8-problemas-comuns)
9. [Android (experimental)](#9-android-experimental)

---

## 1. Visão geral

| Item | Uso |
|---|---|
| **CMake** (3.x ou 4.x) | gera a build |
| **Ninja** | compila |
| **GCC** com C++20 | compilador (MinGW UCRT64 no Windows) |
| **SDL2**, SDL2_image, FreeType, libpng, libjpeg, giflib, libwebp, pixman | janela, fontes e imagens |
| **tinyxml2**, **zlib**, libarchive | XML (menus, COLLADA), compressão (FBX, PNG), arquivos |
| **Node.js** | motor de scripts (QuickJS embutido) e script de empacotamento no Windows |
| **GoogleTest** | testes automáticos |
| **Git** | código e submódulos (`third_party/simpleini`, `src/flic`) |

Pastas geradas (não vão para o git):

- `build/`: a compilação (programa em `build/bin/libre3dmodeler(.exe)` e os testes ao lado);
- `builds/`: os pacotes prontos (`builds/windows`, `builds/linux` e os `.zip`/`.tar.gz`).

---

## 2. Windows

### 2.1 Instalar o Git

Instale o [Git for Windows](https://git-scm.com/download/win) e deixe-o no PATH (opção padrão do
instalador). O `build-windows.bat` usa esse git para baixar os submódulos.

### 2.2 Instalar o MSYS2

1. Baixe e instale o [MSYS2](https://www.msys2.org/) na pasta padrão **`C:\msys64`**.
   - Se instalar em outra pasta, defina a variável de ambiente `MSYS2_ROOT` (por exemplo
     `set MSYS2_ROOT=D:\msys64`) antes de rodar o `.bat`.
2. Abra o atalho **MSYS2 UCRT64** e atualize o sistema (pode pedir para fechar e abrir de novo):

   ```sh
   pacman -Syu
   ```

> Use sempre o ambiente **UCRT64** (prompt com `UCRT64` em roxo). O `build-windows.bat` já faz
> isso sozinho (`MSYSTEM=UCRT64`).

### 2.3 Instalar as dependências

O jeito mais simples:

```bat
build-windows.bat deps
```

Ou à mão, no shell **MSYS2 UCRT64**:

```sh
pacman -S --needed base-devel \
  mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-make \
  mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-openssl mingw-w64-ucrt-x86_64-freetype \
  mingw-w64-ucrt-x86_64-giflib mingw-w64-ucrt-x86_64-libjpeg-turbo mingw-w64-ucrt-x86_64-libpng \
  mingw-w64-ucrt-x86_64-libwebp mingw-w64-ucrt-x86_64-pixman mingw-w64-ucrt-x86_64-SDL2 \
  mingw-w64-ucrt-x86_64-SDL2_image mingw-w64-ucrt-x86_64-tinyxml2 mingw-w64-ucrt-x86_64-zlib \
  mingw-w64-ucrt-x86_64-libarchive mingw-w64-ucrt-x86_64-gtest mingw-w64-ucrt-x86_64-nodejs
```

Versões com que o projeto foi compilado por último: GCC 16.2, CMake 4.5, Ninja 1.13, Node 26.
No MSYS2 o pacote `SDL2` é o `sdl2-compat`, que carrega o `SDL3.dll` ao abrir o programa (o
empacotador já copia os dois).

### 2.4 Baixar o código

```bat
git clone --recursive https://github.com/SauloDanielArts/Libre-3D-Modeler.git
cd Libre-3D-Modeler
```

Num clone já existente, depois de um `git pull`:

```bat
git submodule update --init --recursive
```

### 2.5 Compilar com o build-windows.bat

Na raiz do projeto, num **Prompt de Comando** ou **PowerShell** (não precisa abrir o MSYS2):

```bat
build-windows.bat
```

Ele faz, em ordem:

1. (com `deps`) instala as dependências com o `pacman`;
2. confere se `gcc`, `cmake`, `ninja`, `node` e `windres` existem;
3. atualiza os submódulos do git;
4. configura com o CMake (`build/`, Ninja, Release, testes ligados);
5. compila o programa e os testes do módulo 3D;
6. roda os testes e mostra quantos passaram;
7. monta `builds\windows` (programa, DLLs, dados e o lançador `Libre3DModeler.exe`) e gera
   `builds\Libre3DModeler-AAAAMMDD-windows-x64.zip`.

Opções (podem ser combinadas):

| Opção | Efeito |
|---|---|
| `deps` | instala/atualiza as dependências do MSYS2 |
| `clean` | apaga `build/` e compila do zero |
| `debug` | compila em Debug (para o gdb) |
| `notests` | não compila nem roda os testes |
| `nopack` | não monta `builds\windows` nem o `.zip` |
| `nozip` | monta `builds\windows`, mas não o `.zip` |
| `help` | mostra a ajuda |

Exemplos:

```bat
build-windows.bat deps clean      :: primeira vez num computador novo
build-windows.bat nopack          :: o dia a dia: compila e testa
build-windows.bat notests nozip   :: só o programa, rápido
```

O programa fica em `builds\windows\Libre3DModeler.exe` (ou `build\bin\libre3dmodeler.exe` com
`nopack`). A primeira build leva vários minutos; as seguintes só recompilam o que mudou.

### 2.6 Compilar à mão

No shell **MSYS2 UCRT64**, na pasta do projeto:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DENABLE_TESTS=ON
ninja -C build libre3dmodeler          # só o programa
ninja -C build                         # tudo, inclusive todos os testes
./build/bin/libre3dmodeler.exe
```

Rodando a partir de `build/bin`, o programa acha as DLLs pelo PATH do MSYS2. Para rodar fora do
MSYS2, use o pacote de `builds\windows`, que leva as DLLs junto.

---

## 3. Linux e WSL

Ubuntu/Debian (testado no Ubuntu 26.04, também dentro do WSL):

```sh
sudo apt install git cmake ninja-build g++ pkg-config \
  libfreetype-dev libgif-dev libjpeg-dev libpng-dev libwebp-dev libpixman-1-dev \
  libsdl2-dev libsdl2-image-dev libtinyxml2-dev zlib1g-dev libarchive-dev \
  libnode-dev libxi-dev libgtest-dev \
  xvfb rsync          # testes do programa sem tela e cópia do WSL
```

Fedora:

```sh
sudo dnf install git cmake ninja-build gcc-c++ freetype-devel giflib-devel libjpeg-devel \
  libpng-devel libwebp-devel pixman-devel SDL2-devel SDL2_image-devel tinyxml2-devel \
  zlib-devel libarchive-devel nodejs-devel libXi-devel gtest-devel xorg-x11-server-Xvfb
```

Compilar:

```sh
git clone --recursive https://github.com/SauloDanielArts/Libre-3D-Modeler.git
cd Libre-3D-Modeler
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DENABLE_TESTS=ON
ninja -C build
./build/bin/libre3dmodeler
```

**WSL:** compile numa cópia dentro do Linux (`~/...`), não direto em `/mnt/c` ou `/mnt/d`: o
acesso aos discos do Windows é muitas vezes mais lento. Por exemplo:

```sh
rsync -a --delete --exclude .git --exclude build /mnt/d/caminho/Libre-3D-Modeler/ ~/l3d/src/
cmake -S ~/l3d/src -B ~/l3d/build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DENABLE_TESTS=ON
ninja -C ~/l3d/build
```

---

## 4. Testes

### Testes do núcleo 3D (GoogleTest)

Ficam em `src/model3d/*_tests.cpp` e viram executáveis em `build/bin`:

| Executável | O que testa |
|---|---|
| `model3d_editor_tests` | o editor 3D: seleção, gizmo, ferramentas, menus, desenho na tela |
| `model3d_anim_tests` | animação: keyframes, ossos, IK, ações |
| `model3d_mesh_tests` | malha, objetos, primitivas |
| `model3d_ops_tests` | operações de modelagem e exportação OBJ |
| `model3d_import_tests` | importação e exportação (glTF/GLB, FBX, DAE, OBJ, STL, PLY) |
| `model3d_serialize_tests` | o formato de texto do modelo dentro do `.ase` |
| `model3d_render_tests` | o renderizador por software |

```sh
ninja -C build model3d_editor_tests && ./build/bin/model3d_editor_tests
./build/bin/model3d_editor_tests --gtest_filter='*Armature*'   # só alguns
```

Com a variável `MODEL3D_SHOTS=<pasta>`, os testes do editor salvam capturas PNG da vista 3D
nessa pasta, úteis para conferir o desenho.

### Testes da base herdada (GoogleTest)

As bibliotecas de base também têm testes, em `src/base`, `src/gfx`, `src/css`, `src/doc`,
`src/render`, `src/app` e `src/app/file` (`*_tests.cpp`). Cada um vira um executável em
`build/bin` com o mesmo nome (`image_tests`, `render_tests`, `color_tests`...). Eles ligam com o
programa inteiro e, no Linux, precisam de tela: rode com `xvfb-run -a`.

```sh
ninja -C build image_tests && xvfb-run -a ./build/bin/image_tests
for t in build/bin/*_tests; do xvfb-run -a "$t" | tail -1; done   # todos
```

### Testes do programa inteiro (sem tela)

Abrem o programa com `--batch --script` e conferem menus, painéis e arquivos. No Linux usam o
`xvfb-run`:

```sh
xvfb-run -a bash tests/model3d/run-app-tests.sh build/bin/libre3dmodeler
xvfb-run -a bash tests/model3d/run-import-export-tests.sh build/bin/libre3dmodeler
xvfb-run -a bash tests/brushes/run-brush-tests.sh build/bin/libre3dmodeler
```

Cada um termina com `PASSED` ou `FAILED`. Rode um de cada vez: duas builds ou dois testes do
programa ao mesmo tempo disputam a mesma pasta `build/` e as configurações do usuário.

---

## 5. Pacotes para distribuir

Para uma release completa (os três pacotes e a publicação no GitHub), use
`bash packaging/release.sh X.Y.Z`: veja o [PUBLICAR-VERSAO.md](PUBLICAR-VERSAO.md). Abaixo, o que
cada pacote faz por dentro.

### Windows

O `build-windows.bat` já gera tudo. Por dentro ele:

1. copia `build/bin/libre3dmodeler.exe` e `build/bin/data` para `builds/windows/app/`;
2. roda `node packaging/windows/package_win.js` para copiar as DLLs de que o programa precisa;
3. compila o lançador `packaging/windows/launcher.c` em `builds/windows/Libre3DModeler.exe`;
4. compacta em `builds/Libre3DModeler-AAAAMMDD-windows-x64.zip`.

Há também um script do [Inno Setup](https://jrsoftware.org/isinfo.php) para um instalador:
`packaging/windows/WindowsInstaller.iss`.

### Android

`RELEASE_VERSION=1.2.3 android/build.sh` gera `android/out/Libre3DModeler-1.2.3-android.apk`
(veja a [seção 9](#9-android-experimental)).

### Linux

```sh
OUT=builds/linux; rm -rf $OUT; mkdir -p $OUT/app
cp -r build/bin/data $OUT/app/
strip -o $OUT/app/libre3dmodeler build/bin/libre3dmodeler
cp desktop/icons/hicolor/256x256/apps/libre3dmodeler.png $OUT/app/
sed 's|^Exec=.*|Exec=libre3dmodeler %U|' desktop/libre3dmodeler.desktop > $OUT/app/libre3dmodeler.desktop
cp packaging/linux/launcher.sh $OUT/Libre3DModeler
chmod 755 $OUT/Libre3DModeler $OUT/app/libre3dmodeler
tar -czf builds/Libre3DModeler-$(date +%Y%m%d)-linux-x86_64.tar.gz \
  --transform 's|^builds/linux|Libre3DModeler|' builds/linux
```

Gere o `.tar.gz` **no Linux** (não no Windows), para manter a permissão de execução. Para uma
AppImage, veja `packaging/linux/package_linux.sh`.

---

## 6. Organização do código

| Pasta | Conteúdo |
|---|---|
| `src/model3d/` | o núcleo 3D em C++ puro, sem interface: malha, editor, animação, UV, render, importação/exportação e os testes |
| `src/app/ui/model3d_*.cpp` | a ligação do editor 3D com o programa: visão 3D, UV, Outliner, câmera |
| `src/app/commands/cmd_model3d.cpp` | os comandos de menu (New/Import/Export 3D Model, 3D View...) |
| `data/gui.xml` | os menus e atalhos do programa |
| `tests/` | testes do programa inteiro (scripts `.js` + `run-*.sh`) |
| `docs/` | manuais (`MANUAL-DO-USUARIO.md`, `FUNCIONALIDADES.md` e as versões em inglês) |
| `packaging/` | empacotamento para Windows e Linux |
| `android/` | o projeto Gradle do Android, os scripts que compilam as dependências e a parte Java (toque, caneta, seletor de arquivos) |
| `src/she/android/` | a ponte nativa com o Android (JNI): pastas, toques, seletor de arquivos, compartilhar |
| `third_party/` | bibliotecas embutidas (QuickJS, simpleini, etc.) |

O núcleo em `src/model3d` não depende da interface: dá para testar quase tudo pelos testes
GoogleTest, sem abrir o programa.

---

## 7. Editor e depuração

- **VS Code**: instale as extensões *C/C++* e *CMake Tools*. No Windows, aponte o kit do CMake
  para `C:\msys64\ucrt64\bin\gcc.exe` e o gerador para Ninja.
- **Depurar**: compile com `build-windows.bat debug nopack` (ou `-DCMAKE_BUILD_TYPE=Debug`) e
  use o `gdb` (`pacman -S mingw-w64-ucrt-x86_64-gdb` no Windows, `sudo apt install gdb` no Linux).
- **Fim de linha**: os arquivos do projeto usam LF. Configure o git com
  `git config core.autocrlf input` para não converter para CRLF. A exceção é o
  `build-windows.bat`, que usa CRLF.

---

## 8. Problemas comuns

| Problema | Solução |
|---|---|
| `MSYS2 nao encontrado` | instale em `C:\msys64` ou defina `MSYS2_ROOT` |
| `Falta: cmake` (ou ninja, node...) | `build-windows.bat deps` |
| `Could NOT find ...` no CMake | falta a dependência correspondente; reinstale com `deps` (ou o `apt` do Linux) e rode com `clean` |
| Erro estranho depois de atualizar o MSYS2 | `build-windows.bat clean` |
| O programa não abre fora do MSYS2 (`*.dll não encontrado`) | use o pacote `builds\windows` (ele leva as DLLs), não o `build\bin` |
| Disco C: cheio | a pasta `build/` passa de 1 GB; mantenha o projeto em outro disco e apague `build/` e `builds/` quando não precisar. O MSYS2 guarda pacotes baixados em `C:\msys64\var\cache\pacman\pkg` (limpe com `pacman -Scc`) |
| Os submódulos estão vazios | `git submodule update --init --recursive` |
| Teste do programa falha uma vez e passa na seguinte | os testes sem tela dependem de tempo; rode de novo, um de cada vez |
| `windres` ou `gcc` não acha o arquivo do lançador | rode o `.bat` da raiz do projeto (ele entra na própria pasta) |
| Android: `The C compiler ... is not able to compile` no `host-gen` | o compilador do MSYS2 não acha as DLLs dele; o `env.sh` põe `C:\msys64\ucrt64\bin` no PATH. Se o MSYS2 estiver em outro lugar, ponha a pasta `ucrt64\bin` no PATH e apague `android/.cache/host-gen` |
| Android: `SDK location not found` ou `NDK not found` | defina `ANDROID_HOME` e `ANDROID_NDK_HOME` (o `env.sh` só procura o Android Studio e o Unity) |
| Android: `adb` não vê o aparelho | ative **Opções do desenvolvedor > Depuração USB** no tablet e aceite a chave do computador |
| Android: o APK release não instala sobre o de depuração | as assinaturas são diferentes: desinstale o outro antes (`adb uninstall org.libre3dmodeler.android`) |

---

## 9. Android (experimental)

O APK para tablets sai do mesmo código. Os detalhes (etapas, assinatura, organização) estão em
[android/README.md](../android/README.md).

### 9.1 Ferramentas

| Item | Uso |
|---|---|
| **Android SDK** (plataforma 37, build-tools 36) | monta o APK |
| **Android NDK r27** | compila o C++ para arm64-v8a e x86_64 |
| **JDK 17** | roda o Gradle (o wrapper `android/gradlew` baixa o Gradle 9.9) |
| **CMake 4.1+** e **Ninja** | os mesmos do desktop |
| **MSYS2 UCRT64** (Windows) ou **g++** (Linux) | compila o `gen` para o computador |
| **bash** | os scripts (`Git Bash` no Windows) |

O jeito mais simples é instalar o [Android Studio](https://developer.android.com/studio) e, no SDK
Manager, marcar *Android SDK Platform 37.0*, *Build-Tools 36*, *NDK (Side by side) 27* e
*Command-line Tools*. O `android/scripts/env.sh` acha o SDK em `%LOCALAPPDATA%\Android\Sdk` (ou
`~/Android/Sdk`) e o JDK do Android Studio; uma instalação do Unity com o módulo Android também
serve. Para outros lugares, defina `ANDROID_HOME`, `ANDROID_NDK_HOME`, `JAVA_HOME`, `CMAKE` e
`NINJA`.

### 9.2 Compilar

```sh
cd android
./build.sh debug                        # APK de depuração
RELEASE_VERSION=1.2.3 ./build.sh        # APK release em android/out/
ABIS=x86_64 bash scripts/build-native.sh && ./gradlew assembleDebug   # só o emulador, mais rápido
```

A primeira vez baixa e compila as dependências (SDL2, SDL2_image, libpng, libjpeg-turbo, giflib,
freetype, libarchive) em `android/.cache` — uns 10 minutos. Depois só o programa é recompilado.

### 9.3 Testar no emulador ou no tablet

```sh
adb install -r android/app/build/outputs/apk/debug/app-debug.apk
adb shell am start -n org.libre3dmodeler.android/.L3DActivity
adb logcat -s SDL SDL/APP Libre3DModeler
```

Para o emulador, crie no Android Studio (Device Manager) um tablet com imagem *x86_64* e API 35.
Com `adb root`, gestos de vários dedos e a caneta podem ser simulados com `sendevent` no
dispositivo `virtio_input_multi_touch_1` (`ABS_MT_TOOL_TYPE` 0 dedo, 1 caneta, 2 palma).

### 9.4 Assinatura

O APK release usa a chave de `~/.android/libre3dmodeler-keystore.properties` (ou do arquivo em
`L3D_KEYSTORE_PROPERTIES`), com `storeFile`, `storePassword`, `keyAlias` e `keyPassword`. Crie a
chave uma vez:

```sh
keytool -genkeypair -v -keystore ~/.android/libre3dmodeler.jks -alias libre3dmodeler \
  -keyalg RSA -keysize 4096 -validity 36500
```

**Guarde uma cópia da chave e das senhas fora do computador**: sem a mesma chave, uma versão nova
não instala por cima da antiga. No GitHub Actions (`.github/workflows/cmakeAndroid.yml`), a chave
vem dos secrets `ANDROID_KEYSTORE_B64` (o .jks em base64), `ANDROID_KEYSTORE_PASS`, `ANDROID_KEY_ALIAS` e
`ANDROID_KEY_PASS`; sem eles o APK sai com a chave de depuração.
