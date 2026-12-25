# EQ Perc 0.1

## Obtener el VST3 sin instalar nada
1. Crea un repositorio en GitHub y sube todo el contenido de esta carpeta (incluida .github).
2. Pestaña Actions > "VST3 Windows" > Run workflow.
3. Al terminar, descarga "EQPerc-VST3" y copia "EQ Perc.vst3" a C:\Program Files\Common Files\VST3
4. Reescanea plugins en Ableton Live o FL Studio.

## Compilar en tu PC (Visual Studio 2022 con C++, CMake y Git)
    cmake -B build -A x64
    cmake --build build --config Release

## Pendiente
Aspecto fiel a la imagen (imágenes, perillas metálicas, lista lateral), biblioteca completa de presets y
navegador, Low/High Cut globales, medidor de entrada, A/B, copiar/pegar, reset, selección múltiple, Solo,
Freeze, M/S y L/R, Auto Gain, oversampling, Settings y escala hasta 40 kHz.
