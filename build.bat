@echo off
rem Compila com o Visual Studio 2019/2022 (precisa do CMake, que vem com o VS).
rem Uso: build.bat   (gera dist\CubeWorldExpanded)
setlocal
cd /d "%~dp0"
rem Apaga o pacote antigo antes: se a compilacao falhar, nao da para instalar uma versao velha sem querer.
set OUT=dist\CubeWorldExpanded
if exist "%OUT%" rmdir /s /q "%OUT%"
cmake -S . -B build-vs -A Win32 || goto :error
cmake --build build-vs --config Release || goto :error
mkdir "%OUT%\files" "%OUT%\assets"
copy /y build-vs\Release\dinput8.dll "%OUT%\files\" >nul
copy /y build-vs\Release\cwe-install.exe "%OUT%\" >nul
copy /y assets\cwe.ini "%OUT%\files\cwe.ini" >nul
copy /y assets\background.jpg "%OUT%\files\" >nul
xcopy /e /i /q /y assets\lang "%OUT%\assets\lang" >nul
xcopy /e /i /q /y assets\overrides "%OUT%\assets\overrides" >nul
copy /y docs\LEIA-ME.txt "%OUT%\LEIA-ME.txt" >nul
echo Pacote pronto em %OUT%
exit /b 0
:error
echo Falhou. Veja as mensagens acima.
exit /b 1
