@echo off
rem Transforma esta pasta num repositorio git com o historico do Cube World Expanded.
rem Precisa do Git for Windows (https://git-scm.com). Rode uma vez, com dois cliques.
cd /d "%~dp0.."
if exist .git (echo Ja e um repositorio git. & pause & exit /b 0)
git init -q -b main || (echo Git nao encontrado. Instale o Git for Windows. & pause & exit /b 1)
git fetch -q "%~dp0..\cube-world-expanded.bundle" main:refs/remotes/origem/main
git reset -q origem/main
git branch -q --set-upstream-to=origem/main main 2>nul
git status --short
echo.
echo Pronto. Historico:
git log --oneline -n 10
pause
