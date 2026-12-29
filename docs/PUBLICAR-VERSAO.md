# Publicar uma versão do Libre 3D Modeler

Este guia gera os pacotes de uma versão nova (Windows, Linux e Android) e publica a release no
GitHub, sem ajuda de agente. A instalação das ferramentas está no
[AMBIENTE-DE-DESENVOLVIMENTO.md](AMBIENTE-DE-DESENVOLVIMENTO.md).

## 1. O que precisa estar instalado (uma vez só)

| Pacote  | Ferramentas                                                            | Onde está explicado                         |
|---------|------------------------------------------------------------------------|---------------------------------------------|
| Windows | MSYS2 com as dependências (`build-windows.bat deps`)                   | seções 2.2 e 2.3                            |
| Linux   | WSL com Ubuntu e os pacotes do `apt install` da seção 3                | seção 3                                     |
| Android | Android SDK, NDK 27, JDK 17 e a chave em `signing/`                    | seção 9                                     |
| Release | [GitHub CLI](https://cli.github.com/) com `gh auth login`, ou um login do git no GitHub | —                          |

A chave do Android (`signing/libre3dmodeler.jks` e `signing/libre3dmodeler-keystore.properties`) não vai para o
Git. Guarde uma cópia: sem ela, o APK novo não instala por cima do antigo.

## 2. Antes de gerar

1. Faça o commit de tudo. O script recusa rodar com mudanças sem commit, para que os pacotes
   correspondam à tag.
2. Escolha o número da versão `X.Y.Z`, maior que o da última release.
3. Se quiser, escreva o texto da release (Markdown, em inglês) em `builds/notes-X.Y.Z.md`.
   Sem esse arquivo, a release leva um texto curto que aponta para o `docs/INSTALL.md`.

## 3. Gerar os pacotes

No **Git Bash** (ou no terminal do MSYS2), na pasta do repositório:

```sh
bash packaging/release.sh 1.2.3
```

O script compila, roda os testes e deixa em `builds/`:

- `Libre3DModeler-1.2.3-windows-x64.zip`
- `Libre3DModeler-1.2.3-linux-x86_64.tar.gz`
- `Libre3DModeler-1.2.3-android.apk`

Leva cerca de 2 horas num PC com pouca memória (Windows ~40 min, Linux ~40 min, Android ~1 h).

Opções:

| Opção | Efeito |
|-------|--------|
| `--no-windows`, `--no-linux`, `--no-android` | pula um pacote |
| `--jobs N` | compilações em paralelo (padrão 2; use mais com 16 GB de memória ou mais) |
| `--publish` | depois dos pacotes, envia o commit, cria a tag `v1.2.3` e publica a release |
| `--notes arquivo.md` | texto da release |

Confira o resultado:

- `builds/windows/Libre3DModeler.exe --version` mostra `1.2.3`;
- no fim da parte do Android, o script mostra `versionCode` (1.2.3 → `10203`) e o SHA-256 do
  certificado, que deve ser sempre o mesmo das versões anteriores.

## 4. Publicar

Tudo de uma vez:

```sh
bash packaging/release.sh 1.2.3 --publish
```

Ou, com os pacotes já prontos, só a publicação:

```sh
git push origin main
git tag v1.2.3 && git push origin v1.2.3
gh release create v1.2.3 builds/Libre3DModeler-1.2.3-* --title "Libre 3D Modeler 1.2.3" --notes-file builds/notes-1.2.3.md
```

Para apagar uma release antiga: `gh release delete v1.2.2 --cleanup-tag`.

## 5. Um pacote só

| Pacote  | Comando |
|---------|---------|
| Windows | `set RELEASE_VERSION=1.2.3` e `build-windows.bat` (no `cmd`) |
| Linux   | `wsl bash packaging/linux/build-release.sh 1.2.3` (ou direto num Linux) |
| Android | `cd android && RELEASE_VERSION=1.2.3 ./build.sh`, depois copie `android/out/*.apk` para `builds/` |
| Play Store | `cd android && RELEASE_VERSION=1.2.3 ./build.sh bundle` gera `android/out/*.aab`, que é enviado pelo Play Console |
| Web / Itch.io | o workflow *Web (wasm)* gera o zip em cada tag. No Itch.io: tipo *HTML*, marque *This file will be played in the browser* e *SharedArrayBuffer support* |

Sem `RELEASE_VERSION` (ou sem a versão no Linux), o pacote leva a data no nome e o programa
mostra a versão de desenvolvimento.

## 6. Problemas comuns

- **"out of memory" ou "cannot allocate" ao compilar:** feche programas e rode de novo com
  `--jobs 1`. A compilação continua de onde parou.
- **Linux: "rsync: command not found":** `sudo apt install rsync` no WSL.
- **Android: "Android SDK not found":** defina `ANDROID_HOME` (veja `android/scripts/env.sh`).
- **Release: "tag already exists":** a tag já foi criada; publique só a release (seção 4).
- **macOS:** ainda não há pacote. Ele precisa de um Mac para compilar.
