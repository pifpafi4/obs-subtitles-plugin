@echo off
setlocal
rem Build the plugin with the base model + several extra language models.
rem Edit MODELS below, or pass model names as arguments:
rem   scripts\build_multi_models.bat fr-de zh en-es-it-pt
rem Model names are file names from third_party\tinyasr\models without .tzf/.gz
rem (see the model table in README.md).
set "MODELS=fr-de zh"
if not "%~1"=="" set "MODELS=%*"
cd /d "%~dp0.."
call "%~dp0..\tools\build_plugin.bat" || exit /b 1
python "%~dp0..\tools\package_plugin.py" --variant multi --models %MODELS% || exit /b 1
echo.
echo Release package: output\obs-subtitles-plugin-multi.zip
endlocal
