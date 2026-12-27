@echo off
setlocal EnableExtensions
title Chrony - Envoi vers GitHub
cd /d "%~dp0"
set G=git -c safe.directory="%CD%" -c http.sslBackend=openssl
set DEPOT=https://github.com/Moretro3D/Chrony.git

echo Chrony - envoi vers Moretro3D/Chrony
echo.
where git >nul 2>nul
if errorlevel 1 (
  echo ERREUR : Git pour Windows est introuvable.
  pause
  exit /b 1
)
if not exist ".git\HEAD" git init
%G% config user.name >nul 2>nul || %G% config user.name "Moretro3D"
%G% config user.email >nul 2>nul || %G% config user.email "contact@moretro3d.fr"
%G% branch -M main
%G% remote remove origin >nul 2>nul
%G% remote add origin %DEPOT%

rem Reprend l'historique du depot s'il n'est pas vide. Rien n'est ecrase de force.
%G% ls-remote --exit-code --heads origin main >nul 2>nul
if errorlevel 2 goto :envoi
if errorlevel 1 goto :echec
%G% fetch origin main
if errorlevel 1 goto :echec
%G% reset --mixed origin/main
if errorlevel 1 goto :echec

:envoi
%G% add -A
%G% diff --cached --quiet
if errorlevel 1 (
  %G% commit -m "Chrony : ecran 0.9.4, radar 0.3"
  if errorlevel 1 goto :echec
)
%G% push -u origin main
if errorlevel 1 goto :echec
echo.
echo TERMINE : ouvre https://github.com/Moretro3D/Chrony/actions
echo Quand l'action est verte, la page est sur https://moretro3d.github.io/Chrony/
pause
exit /b 0

:echec
echo.
echo ECHEC : lis le message juste au-dessus. Rien n'a ete efface.
pause
exit /b 1
