@echo off
rem Instala o pacote dist\CubeWorldExpanded sem perguntas (pasta do jogo detectada) e abre o jogo.
rem A saida do instalador vai para dist\instalacao.log.
cd /d "%~dp0..\dist\CubeWorldExpanded"
cwe-install.exe --yes --launch %* > "..\instalacao.log" 2>&1
