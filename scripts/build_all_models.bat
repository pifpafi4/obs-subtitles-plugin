@echo off
setlocal
rem Build the plugin with the base model + ALL other language models (~1.5 GB).
rem Output: output\obs-subtitles-plugin-all.zip (+ folder for inspection).
cd /d "%~dp0.."
call "%~dp0..\tools\build_plugin.bat" || exit /b 1
python "%~dp0..\tools\package_plugin.py" --variant all --models all || exit /b 1
echo.
echo Release package: output\obs-subtitles-plugin-all.zip
endlocal
