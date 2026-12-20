# Libre 3D Modeler — Install / Instalação

[English](#english) · [Português](#português)

## English

**How to install and run Libre 3D Modeler**

On Windows and Linux there is no installer. Just extract the downloaded file and run the program. On Android, install the APK.

### Windows (10 or 11, 64-bit)

1. Download `Libre3DModeler-…-windows-x64.zip`.
2. Right-click the file and choose **Extract All**.
3. Open the extracted folder and double-click **Libre3DModeler.exe**.
4. Windows may show "Windows protected your PC". If it does, click **More info** and then **Run anyway**. The warning appears because the program has no digital signature.

You don't need to install any other library or program. Keep the **app** folder next to Libre3DModeler.exe, because it holds the program and its data.

### Linux (x86_64)

1. Download `Libre3DModeler-…-linux-x86_64.tar.gz`.
2. Extract it:
   ```
   tar -xzf Libre3DModeler-*-linux-x86_64.tar.gz
   ```
3. Install the required libraries. On Ubuntu 26.04 and distributions based on it, run:
   ```
   sudo apt install libarchive13t64 libfreetype6 libgif7 libjpeg-turbo8 libpixman-1-0 libpng16-16t64 libsdl2-classic libsdl2-image-2.0-0 libssl3t64 libtinyxml2-11 libwebp7 libxcb1 libxi6
   ```
   On other distributions, install the equivalent packages: SDL2, SDL2_image, libarchive, tinyxml2, libpng, libjpeg, libgif, libwebp, freetype, pixman, OpenSSL 3, libxcb and libXi.
4. Run the program:
   ```
   ./Libre3DModeler/Libre3DModeler
   ```
5. Optional: to add the program to your system menu, use the `app/libre3dmodeler.desktop` file.

### Android (experimental)

For tablets with Android 8.0 or newer and a 64-bit processor (ARM or x86_64).

1. On the tablet, download `Libre3DModeler-…-android.apk`.
2. Open the downloaded file. Android asks to allow installs from the browser or the file manager: allow it, go back and tap **Install**.
3. Open **Libre 3D Modeler** from the app list.

New versions install over the old one, and your files are kept.

The APK is not from the Play Store, so Play Protect may show a warning: tap **Install anyway**. Files are opened and saved through the Android file picker. The touch gestures, the stylus and the key bar are described in [FEATURES.md](FEATURES.md#18-android-tablets-experimental).

### Notes

- To export MP4 video on Linux, you need **ffmpeg** (`sudo apt install ffmpeg`). On Windows and Android, MP4 export works with no extra programs.
- `.ase3d` files open in the program with a double click: the program registers the file type when it starts (Windows, Linux) or when it is installed (Windows installer, Android).
- To export MP4 video **with sound** on Linux, ffmpeg is needed too.
- To change the language, go to **Edit > Preferences > General > Language** and restart the program.

## Português

**Como instalar e executar o Libre 3D Modeler**

No Windows e no Linux o programa não tem instalador. Basta extrair o arquivo baixado e executar. No Android, instale o APK.

### Windows (10 ou 11, 64 bits)

1. Baixe o arquivo `Libre3DModeler-…-windows-x64.zip`.
2. Clique com o botão direito no arquivo e escolha **Extrair tudo**.
3. Abra a pasta extraída e dê dois cliques em **Libre3DModeler.exe**.
4. O Windows pode mostrar o aviso "O Windows protegeu o computador". Se mostrar, clique em **Mais informações** e depois em **Executar assim mesmo**. O aviso aparece porque o programa não tem assinatura digital.

Não precisa instalar nenhuma outra biblioteca ou programa. Mantenha a pasta **app** junto do Libre3DModeler.exe, porque ela guarda o programa e os dados dele.

### Linux (x86_64)

1. Baixe o arquivo `Libre3DModeler-…-linux-x86_64.tar.gz`.
2. Extraia o arquivo:
   ```
   tar -xzf Libre3DModeler-*-linux-x86_64.tar.gz
   ```
3. Instale as bibliotecas necessárias. No Ubuntu 26.04 e em distribuições derivadas, use:
   ```
   sudo apt install libarchive13t64 libfreetype6 libgif7 libjpeg-turbo8 libpixman-1-0 libpng16-16t64 libsdl2-classic libsdl2-image-2.0-0 libssl3t64 libtinyxml2-11 libwebp7 libxcb1 libxi6
   ```
   Em outras distribuições, instale os pacotes equivalentes: SDL2, SDL2_image, libarchive, tinyxml2, libpng, libjpeg, libgif, libwebp, freetype, pixman, OpenSSL 3, libxcb e libXi.
4. Execute o programa:
   ```
   ./Libre3DModeler/Libre3DModeler
   ```
5. Opcional: para colocar o programa no menu do sistema, use o arquivo `app/libre3dmodeler.desktop`.

### Android (experimental)

Para tablets com Android 8.0 ou mais novo e processador de 64 bits (ARM ou x86_64).

1. No tablet, baixe o arquivo `Libre3DModeler-…-android.apk`.
2. Abra o arquivo baixado. O Android pede para permitir instalações pelo navegador ou pelo gerenciador de arquivos: permita, volte e toque em **Instalar**.
3. Abra o **Libre 3D Modeler** na lista de apps.

Versões novas instalam por cima da antiga, e seus arquivos são mantidos.

O APK não vem da Play Store, por isso o Play Protect pode mostrar um aviso: toque em **Instalar mesmo assim**. Os arquivos são abertos e salvos pelo seletor de arquivos do Android. Os gestos de toque, a caneta e a barra de teclas estão em [FUNCIONALIDADES.md](FUNCIONALIDADES.md#18-tablets-android-experimental).

### Observações

- Para exportar vídeo em MP4 no Linux, é preciso ter o **ffmpeg** instalado (`sudo apt install ffmpeg`). No Windows e no Android, o MP4 funciona sem programas extras.
- Os arquivos `.ase3d` abrem no programa com um clique duplo: o programa registra o tipo de arquivo quando abre (Windows, Linux) ou quando é instalado (instalador do Windows, Android).
- Para exportar vídeo MP4 **com som** no Linux, também é preciso o ffmpeg.
- Para mudar o idioma, vá em **Editar > Preferências > Geral > Idioma** e reinicie o programa.
