# Compilar (Windows)
Opción A: sube esta carpeta (incluida .github) a un repositorio de GitHub > Actions > "VST3 Windows" > descarga el artefacto VST3.
Opción B: con Visual Studio 2022 (C++) y CMake:
    cmake -B build -A x64
    cmake --build build --config Release

# Instalar
Copia la carpeta .vst3 a C:\Program Files\Common Files\VST3\ y en FL Studio: Options > Manage plugins > Find installed plugins.
