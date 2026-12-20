@echo off
rem ==========================================================================
rem  Libre 3D Modeler - build completa no Windows (MSYS2 UCRT64)
rem
rem  Uso:  build-windows.bat [opcoes]
rem
rem    deps      instala/atualiza as dependencias com o pacman do MSYS2
rem    clean     apaga a pasta build e compila do zero
rem    debug     compila em modo Debug (o padrao e Release)
rem    notests   nao compila nem roda os testes
rem    nopack    nao monta builds\windows nem o .zip
rem    nozip     monta builds\windows, mas nao gera o .zip
rem
rem  Variaveis opcionais:
rem    MSYS2_ROOT       pasta do MSYS2 (padrao C:\msys64)
rem    RELEASE_VERSION  versao de uma release (ex.: 1.2.3): o programa mostra essa
rem                     versao e o .zip leva esse nome em vez da data
rem    JOBS             compilacoes em paralelo (ex.: 2 com pouca memoria)
rem  Release completa (Windows, Linux e Android): packaging\release.sh
rem  Manual completo: docs\AMBIENTE-DE-DESENVOLVIMENTO.md
rem ==========================================================================
setlocal EnableExtensions DisableDelayedExpansion

cd /d "%~dp0"
set "REPO=%CD%"

rem ---- opcoes -------------------------------------------------------------
set DO_DEPS=0
set DO_CLEAN=0
set DO_TESTS=1
set DO_PACK=1
set DO_ZIP=1
set BUILD_TYPE=Release
for %%A in (%*) do (
  if /i "%%~A"=="deps"    set DO_DEPS=1
  if /i "%%~A"=="clean"   set DO_CLEAN=1
  if /i "%%~A"=="debug"   set BUILD_TYPE=Debug
  if /i "%%~A"=="notests" set DO_TESTS=0
  if /i "%%~A"=="nopack"  set DO_PACK=0& set DO_ZIP=0
  if /i "%%~A"=="nozip"   set DO_ZIP=0
  if /i "%%~A"=="help"    goto :usage
  if /i "%%~A"=="/?"      goto :usage
)

rem ---- MSYS2 --------------------------------------------------------------
if not defined MSYS2_ROOT set "MSYS2_ROOT=C:\msys64"
set "BASH=%MSYS2_ROOT%\usr\bin\bash.exe"
if not exist "%BASH%" (
  echo [ERRO] MSYS2 nao encontrado em "%MSYS2_ROOT%".
  echo        Instale de https://www.msys2.org/ ou defina MSYS2_ROOT.
  exit /b 1
)
rem o shell do MSYS2 abre nesta pasta, no ambiente UCRT64
set MSYSTEM=UCRT64
set CHERE_INVOKING=1

set "TEST_TARGETS=model3d_editor_tests model3d_anim_tests model3d_mesh_tests model3d_ops_tests model3d_import_tests model3d_serialize_tests model3d_render_tests"
if "%DO_TESTS%"=="1" (set "ENABLE_TESTS=ON") else (set "ENABLE_TESTS=OFF")

echo.
echo === Libre 3D Modeler: build %BUILD_TYPE% em %REPO%
echo.

rem ---- 1. dependencias (opcional) ----------------------------------------
if "%DO_DEPS%"=="1" (
  echo === [1/7] Instalando dependencias com o pacman...
  call :sh "pacman -S --needed --noconfirm base-devel mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-make mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-openssl mingw-w64-ucrt-x86_64-freetype mingw-w64-ucrt-x86_64-giflib mingw-w64-ucrt-x86_64-libjpeg-turbo mingw-w64-ucrt-x86_64-libpng mingw-w64-ucrt-x86_64-libwebp mingw-w64-ucrt-x86_64-pixman mingw-w64-ucrt-x86_64-SDL2 mingw-w64-ucrt-x86_64-SDL2_image mingw-w64-ucrt-x86_64-tinyxml2 mingw-w64-ucrt-x86_64-zlib mingw-w64-ucrt-x86_64-libarchive mingw-w64-ucrt-x86_64-gtest mingw-w64-ucrt-x86_64-nodejs" || goto :fail
) else (
  echo === [1/7] Dependencias: pulado ^(use "deps" para instalar^)
)

rem ---- 2. ferramentas -----------------------------------------------------
echo === [2/7] Conferindo as ferramentas...
call :sh "for t in gcc g++ cmake ninja node windres; do command -v $t >/dev/null || { echo Falta: $t - rode build-windows.bat deps; exit 1; }; done; gcc --version | head -1; cmake --version | head -1; echo ninja $(ninja --version); echo node $(node --version)" || goto :fail

rem ---- 3. submodulos ------------------------------------------------------
echo === [3/7] Submodulos do git...
where git >nul 2>nul
if errorlevel 1 (
  echo     git nao encontrado no PATH do Windows: pulei. Rode "git submodule update --init --recursive" depois.
) else (
  if exist ".git" (
    git submodule update --init --recursive || goto :fail
  ) else (
    echo     Esta pasta nao e um clone do git: pulei.
  )
)

rem ---- 4. configurar ------------------------------------------------------
if "%DO_CLEAN%"=="1" (
  echo === [4/7] Limpando a pasta build...
  if exist build rmdir /s /q build
)
echo === [4/7] Configurando com o CMake ^(Ninja, %BUILD_TYPE%, testes %ENABLE_TESTS%^)...
if defined RELEASE_VERSION (set "TAG=-DRELEASE_TAG=ON -DRELEASE_VERSION=%RELEASE_VERSION%") else (set "TAG=-DRELEASE_TAG=OFF")
call :sh "cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=%BUILD_TYPE% -DENABLE_TESTS=%ENABLE_TESTS% %TAG%" || goto :fail

rem ---- 5. compilar --------------------------------------------------------
echo === [5/7] Compilando...
set "TARGETS=libre3dmodeler"
if "%DO_TESTS%"=="1" set "TARGETS=libre3dmodeler %TEST_TARGETS%"
set "JOBSARG="
if defined JOBS set "JOBSARG=-j%JOBS%"
call :sh "ninja -C build %JOBSARG% %TARGETS%" || goto :fail

rem ---- 6. testes ----------------------------------------------------------
if "%DO_TESTS%"=="1" (
  echo === [6/7] Rodando os testes...
  call :sh "fail=0; for t in %TEST_TARGETS%; do build/bin/$t.exe > build/test-$t.log 2>&1; if grep -q '\[  PASSED  \]' build/test-$t.log && ! grep -q '\[  FAILED  \]' build/test-$t.log; then echo $t: $(grep '\[  PASSED  \]' build/test-$t.log); else echo $t: FALHOU; grep -E 'FAILED|Failure' build/test-$t.log | head -20; fail=1; fi; rm -f build/test-$t.log; done; exit $fail" || goto :fail
) else (
  echo === [6/7] Testes: pulado
)

rem ---- 7. pacote ----------------------------------------------------------
if "%DO_PACK%"=="0" (
  echo === [7/7] Pacote: pulado
  goto :done
)
echo === [7/7] Montando builds\windows...
call :sh "set -e; OUT=builds/windows; rm -rf $OUT; mkdir -p $OUT/app; cp build/bin/libre3dmodeler.exe $OUT/app/; cp -r build/bin/data $OUT/app/; node packaging/windows/package_win.js $OUT/app/libre3dmodeler.exe > build/package_win.log 2>&1 || { tail -20 build/package_win.log; exit 1; }; windres packaging/windows/launcher.rc -O coff -o build/launcher.res; gcc -O2 -s -municode -mwindows packaging/windows/launcher.c build/launcher.res -o $OUT/Libre3DModeler.exe; rm -f build/launcher.res; echo DLLs: $(ls $OUT/app/*.dll | wc -l); $OUT/app/libre3dmodeler.exe --version" || goto :fail

if "%DO_ZIP%"=="0" goto :done
for /f %%D in ('powershell -NoProfile -Command "Get-Date -Format yyyyMMdd"') do set "TODAY=%%D"
set "ZIP=builds\Libre3DModeler-%TODAY%-windows-x64.zip"
if defined RELEASE_VERSION set "ZIP=builds\Libre3DModeler-%RELEASE_VERSION%-windows-x64.zip"
echo === Gerando %ZIP%...
powershell -NoProfile -ExecutionPolicy Bypass -Command ^
  "$ErrorActionPreference='Stop';" ^
  "Remove-Item 'builds\_zip' -Recurse -Force -ErrorAction SilentlyContinue;" ^
  "New-Item -ItemType Directory -Force 'builds\_zip\Libre3DModeler' | Out-Null;" ^
  "Copy-Item 'builds\windows\*' 'builds\_zip\Libre3DModeler' -Recurse;" ^
  "Compress-Archive -Path 'builds\_zip\Libre3DModeler' -DestinationPath '%ZIP%' -Force;" ^
  "Remove-Item 'builds\_zip' -Recurse -Force;" ^
  "'{0:N1} MB' -f ((Get-Item '%ZIP%').Length / 1MB)" || goto :fail

:done
echo.
echo === Pronto.
if "%DO_PACK%"=="1" echo     Programa: builds\windows\Libre3DModeler.exe
if "%DO_ZIP%"=="1"  echo     Pacote:   %ZIP%
if "%DO_PACK%"=="0" echo     Programa: build\bin\libre3dmodeler.exe
endlocal
exit /b 0

:fail
echo.
echo [ERRO] A build parou no passo acima. Veja docs\AMBIENTE-DE-DESENVOLVIMENTO.md ^(Problemas comuns^).
endlocal
exit /b 1

:usage
echo Uso: build-windows.bat [deps] [clean] [debug] [notests] [nopack] [nozip]
echo   deps     instala as dependencias do MSYS2 ^(pacman^)
echo   clean    compila do zero
echo   debug    modo Debug
echo   notests  sem testes
echo   nopack   sem builds\windows e sem .zip
echo   nozip    sem .zip
exit /b 0

rem ---- roda um comando no shell UCRT64 do MSYS2, na pasta do projeto -----
:sh
"%BASH%" -lc "%~1"
exit /b %errorlevel%
