@echo off
cd /d "%~dp0"
cmake -B build -A x64 || goto error
cmake --build build --config Release --target DragonCello_VST3 || goto error
echo LISTO: copia "build\DragonCello_artefacts\Release\VST3\Dragon Cello PRO.vst3" a "C:\Program Files\Common Files\VST3"
pause
exit /b 0
:error
echo FALLO la compilacion. Copia el error de arriba.
pause
