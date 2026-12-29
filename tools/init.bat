@echo off
setlocal EnableExtensions
cd /d "%~dp0.."

set "CPP_DIR=%~1"
if "%CPP_DIR%"=="" set "CPP_DIR=%CD%\Game"
for %%I in ("%CPP_DIR%") do set "CPP_DIR=%%~fI"

call "%CD%\tools\setup_python.bat"
if errorlevel 1 exit /b %errorlevel%

"%CD%\.venv\Scripts\python.exe" "%CD%\tools\build_toolchain.py" editor-sdk
if errorlevel 1 exit /b %errorlevel%

"%CD%\.venv\Scripts\python.exe" "%CD%\tools\build_toolchain_bundle.py"
if errorlevel 1 exit /b %errorlevel%

"%CD%\.tools\Toolchain\ludork-toolchain.exe" build sample-entry "%CD%\Game"
if errorlevel 1 exit /b %errorlevel%

"%CD%\.tools\Toolchain\ludork-toolchain.exe" build dependencies "%CPP_DIR%" --repository-root "%CD%"
if errorlevel 1 exit /b %errorlevel%

"%CD%\.venv\Scripts\python.exe" -B "%CD%\tools\luasf\initialize.py" "%CPP_DIR%"
if errorlevel 1 exit /b %errorlevel%

echo Toolchain and C++ dependencies are ready: %CPP_DIR%
exit /b 0
