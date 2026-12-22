Extremis RE v0.5.4 — instalación de los archivos originales
====================================================

Extremis RE requiere una copia propia y legítima de In Extremis (1993).
El paquete no incluye GAME.LAB, EXTREMIS.EXE ni la carpeta DATA.

macOS: extrae el ZIP. Copia GAME.LAB, EXTREMIS.EXE y DATA junto a
EXTREMIS-RE.app, o dentro de una subcarpeta (por ejemplo,
"InExtremis original/GAME.LAB", "InExtremis original/EXTREMIS.EXE" y
"InExtremis original/DATA/..."). Abre EXTREMIS-RE.app desde Finder.

Windows: extrae el ZIP. Copia esos mismos archivos junto a
EXTREMIS-RE.exe, o dentro de una subcarpeta del paquete. Abre el .exe
con doble clic. Mantén SDL3.dll junto al .exe.

El juego presenta imagen SDR. Con HDR activo en Windows, el ajuste
de brillo del contenido SDR puede hacer que se vea más clara. Para
comparar la iluminación, utiliza la misma pantalla en modo SDR.

También se admite una instalación anidada hasta cuatro subcarpetas bajo
el ejecutable, por ejemplo "Juegos/DOS/InExtremis/GAME.LAB". En macOS
se busca asimismo bajo la carpeta que contiene el paquete .app.

La búsqueda no depende del directorio de trabajo. Primero se comprueba
la carpeta del ejecutable y después cada nivel de subcarpetas hasta
cuatro niveles. Dentro de un nivel, el orden es alfabético. En macOS
se repite el criterio desde la carpeta que contiene el .app. Solo se
elige una instalación que supere la validación completa; las carpetas
incompletas no tienen prioridad. No se siguen enlaces simbólicos.

Para desarrollo se puede pasar una ruta explícita a GAME.LAB. Una ruta
explícita inválida muestra su propio error y no activa la búsqueda.

Si aparece un error de datos, comprueba que DATA esté junto a GAME.LAB,
que EXTREMIS.EXE esté en la misma carpeta y que los archivos originales
no estén dañados. No cambies los nombres de los archivos.

Validación de Windows: el workflow `.github/workflows/windows-package.yml`
compila en `windows-2022`, ejecuta CTest y publica
`Extremis-RE-Windows.zip` como artefacto. La compilación, las pruebas
automatizadas y el empaquetado Windows han finalizado correctamente.
Las betas 0.2.0 incorporan correcciones derivadas de pruebas nativas
con Direct3D 12.

Construcción de paquetes desde el código fuente
-----------------------------------------------

Desde la raíz de una copia limpia de la versión elegida, inicializa
el submódulo del motor que utiliza el empaquetado oficial.

    git submodule update --init --recursive

macOS requiere CMake 3.21 o posterior, SDL 3.4 o posterior y las herramientas de desarrollo de Apple.

    cmake -S . -B build/package-macos -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF -DEXTREMIS_MACOS_BUNDLE=ON -DVORTEX_ENABLE_GPU=ON -DEXTREMIS_VORTEX_SOURCE_DIR=external/Vortex-Engine
    cmake --build build/package-macos --target InExtremisPort
    cpack --config build/package-macos/CPackConfig.cmake -B build/package-macos

El resultado es build/package-macos/Extremis-RE-macOS.zip. Incluye
EXTREMIS-RE.app, SDL3 dentro del paquete y README.txt. La firma es
local (ad hoc); falta la firma de distribución y notarización de Apple.

En Windows, usa PowerShell, Visual Studio 2022 con C++, CMake 3.21 o posterior y vcpkg inicializado. Estos comandos usan VCPKG_ROOT para localizar vcpkg, SDL 3.4 o posterior y el compilador DXC x64.

    & "$env:VCPKG_ROOT/vcpkg.exe" install 'sdl3[vulkan]:x64-windows' directx-dxc:x64-windows

    cmake -S . -B build/package-windows -G "Visual Studio 17 2022" -A x64 -DCMAKE_TOOLCHAIN_FILE="$env:VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" -DVORTEX_DXC="$env:VCPKG_ROOT/installed/x64-windows/tools/directx-dxc/dxc.exe" -DBUILD_TESTING=OFF -DVORTEX_ENABLE_GPU=ON -DEXTREMIS_VORTEX_SOURCE_DIR=external/Vortex-Engine
    cmake --build build/package-windows --config Release --target InExtremisPort
    cpack --config build/package-windows/CPackConfig.cmake -C Release -B build/package-windows

El ZIP incluye EXTREMIS-RE.exe, SDL3.dll y README.txt.
La validación de compatibilidad y estabilidad durante partidas
prolongadas continúa durante la fase beta.

Los paquetes oficiales incluyen Vortex GPU y Vortex CPU. Automatic intenta iniciar la GPU y recurre a CPU si la inicialización falla. En Windows, la función pública `vortex_embed_shader` de Vortex compila los shaders con DXC a DXIL y SPIR-V y los incorpora al binario. En macOS incorpora el código Metal. Para una distribución exclusivamente CPU, configura otro directorio de compilación con `-DVORTEX_ENABLE_GPU=OFF`; en Windows basta instalar SDL y omitir `-DVORTEX_DXC`.
