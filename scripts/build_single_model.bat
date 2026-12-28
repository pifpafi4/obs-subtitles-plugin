@echo off
setlocal
rem Build the plugin with the single base model (en-ru-uk: ru / uk / en).
rem Output: output\obs-subtitles-plugin-en-ru-uk.zip (+ folder for inspection).
cd /d "%~dp0.."
call "%~dp0..\tools\build_plugin.bat" || exit /b 1
python "%~dp0..\tools\package_plugin.py" --variant en-ru-uk --models base || exit /b 1
echo.
echo Release package: output\obs-subtitles-plugin-en-ru-uk.zip
endlocal
