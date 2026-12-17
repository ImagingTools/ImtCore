@echo off
rem Build check of imtmqtt: configures and builds Docs/Mqtt/WaveCheck in %MQTT_CHECK_BUILD_DIR%
rem (default: %TEMP%\ImtMqttWaveCheck) and runs imtmqttTest. The exit code is the number of failed tests.
rem Variables with defaults: QTDIR (C:\Qt\6.11.1\msvc2022_64), CMAKE_EXE, NINJA_EXE, MQTT_CHECK_BUILD_DIR.
setlocal

if "%QTDIR%"=="" set "QTDIR=C:\Qt\6.11.1\msvc2022_64"
if "%CMAKE_EXE%"=="" set "CMAKE_EXE=C:\Qt\Tools\CMake_64\bin\cmake.exe"
if "%NINJA_EXE%"=="" set "NINJA_EXE=C:\Qt\Tools\Ninja\ninja.exe"
if "%MQTT_CHECK_BUILD_DIR%"=="" set "MQTT_CHECK_BUILD_DIR=%TEMP%\ImtMqttWaveCheck"

set "PATH=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer;%PATH%"
for /f "usebackq tokens=*" %%i in (`vswhere -latest -property installationPath`) do set "VSDIR=%%i"
call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 100
set "PATH=%QTDIR%\bin;%PATH%"

"%CMAKE_EXE%" -S "%~dp0." -B "%MQTT_CHECK_BUILD_DIR%" -G Ninja "-DCMAKE_MAKE_PROGRAM=%NINJA_EXE%" -DCMAKE_BUILD_TYPE=Debug "-DCMAKE_PREFIX_PATH=%QTDIR%" || exit /b 101
"%CMAKE_EXE%" --build "%MQTT_CHECK_BUILD_DIR%" %* || exit /b 102

"%MQTT_CHECK_BUILD_DIR%\imtmqttTest.exe" -o "%MQTT_CHECK_BUILD_DIR%\imtmqttTest.txt,txt"
set "TEST_EXIT=%ERRORLEVEL%"
echo imtmqttTest failures: %TEST_EXIT%
exit /b %TEST_EXIT%
