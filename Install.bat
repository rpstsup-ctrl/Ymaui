@echo off
setlocal EnableExtensions EnableDelayedExpansion

rem Usage: Install.bat [tag] [install_dir] [nolaunch] [noshortcut] [shortcut_name]

set "REPO=rpstsup-ctrl/Ymaui"
set "TAG=%~1"
set "INSTALL_DIR=%~2"
set "NO_LAUNCH=%~3"
set "NO_SHORTCUT=%~4"
set "SHORTCUT_NAME=%~5"
if not defined SHORTCUT_NAME set "SHORTCUT_NAME=Ymaui"
set "CURL=%SystemRoot%\System32\curl.exe"
set "TAR=%SystemRoot%\System32\tar.exe"
set "RESULT=1"
set "TMP="

echo.
echo   Ymaui installer
echo   ---------------
echo.

if not defined INSTALL_DIR set "INSTALL_DIR=%LOCALAPPDATA%\Programs\Ymaui"
if not exist "%CURL%" (
    echo   curl.exe was not found. Windows 10 1803 or newer is required.
    goto :done
)
if not exist "%TAR%" (
    echo   tar.exe was not found. Windows 10 1803 or newer is required.
    goto :done
)
if not defined TAG (
    for /f "usebackq delims=" %%U in (`""%CURL%" -fsSL --ssl-no-revoke -o NUL -w "%%{url_effective}" "https://github.com/%REPO%/releases/latest""`) do set "REL=%%U"
    if not defined REL (
        echo   Could not determine the latest release on GitHub.
        goto :done
    )
    set "TAG=!REL:*/tag/=!"
)
if not defined TAG (
    echo   Could not determine the release tag.
    goto :done
)
if /i not "!TAG:~0,1!"=="v" (
    echo   Could not determine the latest release version.
    goto :done
)
set "VER=!TAG:~1!"
echo   Version: !VER!

tasklist /FI "IMAGENAME eq Ymaui.exe" 2>nul | findstr /I "Ymaui.exe" >nul
if not errorlevel 1 (
    echo   Ymaui is running. Close it and run the installer again.
    goto :done
)

set "ZIP_URL=https://github.com/%REPO%/releases/download/!TAG!/Ymaui-!VER!-win64.zip"
set "SHA_URL=!ZIP_URL!.sha256"
set "TMP=%TEMP%\Ymaui-install-!RANDOM!!RANDOM!"
mkdir "!TMP!" >nul 2>nul
if errorlevel 1 (
    echo   Could not create a temporary folder.
    goto :done
)
set "ZIP=!TMP!\Ymaui-!VER!-win64.zip"
echo   Downloading archive...
"%CURL%" -fL --ssl-no-revoke --retry 3 -sS -o "!ZIP!" "!ZIP_URL!"
if errorlevel 1 (
    echo   Could not download the release archive.
    goto :done
)
echo   Downloading SHA-256...
"%CURL%" -fL --ssl-no-revoke --retry 3 -sS -o "!ZIP!.sha256" "!SHA_URL!"
if errorlevel 1 (
    echo   Could not download the SHA-256 file.
    goto :done
)

set "EXPECTED="
set /p EXPECTED=<"!ZIP!.sha256"
for /f "tokens=1" %%H in ("!EXPECTED!") do set "EXPECTED=%%H"
set "ACTUAL="
for /f "usebackq delims=" %%H in (`certutil -hashfile "!ZIP!" SHA256 ^| findstr /v ":"`) do set "ACTUAL=%%H"
set "ACTUAL=!ACTUAL: =!"
if not defined EXPECTED (
    echo   The SHA-256 file is empty.
    goto :done
)
if /i not "!ACTUAL!"=="!EXPECTED!" (
    echo   SHA-256 mismatch. Installation stopped.
    goto :done
)
echo   SHA-256 verified.

set "STAGE=!TMP!\stage"
mkdir "!STAGE!" >nul 2>nul
"%TAR%" -xf "!ZIP!" -C "!STAGE!" 2>nul
if errorlevel 1 (
    echo   Could not extract the archive.
    goto :done
)
if not exist "!STAGE!\Ymaui.exe" (
    echo   The archive does not contain Ymaui.exe.
    goto :done
)
if not exist "!INSTALL_DIR!" mkdir "!INSTALL_DIR!" >nul 2>nul
if errorlevel 1 (
    echo   Could not create the install folder: !INSTALL_DIR!
    goto :done
)
echo   Installing to !INSTALL_DIR!
xcopy "!STAGE!\*" "!INSTALL_DIR!\" /E /I /Y /Q >nul
if errorlevel 1 (
    echo   Could not copy the files.
    goto :done
)

if /i "!NO_SHORTCUT!"=="noshortcut" goto :after_shortcut
set "LNK=!APPDATA!\Microsoft\Windows\Start Menu\Programs\!SHORTCUT_NAME!.lnk"
set "EXE=!INSTALL_DIR!\Ymaui.exe"
if not exist "!APPDATA!\Microsoft\Windows\Start Menu\Programs" mkdir "!APPDATA!\Microsoft\Windows\Start Menu\Programs" >nul 2>nul
set "YMAUI_LNK=!LNK!"
set "YMAUI_EXE=!EXE!"
set "YMAUI_DIR=!INSTALL_DIR!"
"%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoLogo -NoProfile -NonInteractive -Command "$w = New-Object -ComObject WScript.Shell; $s = $w.CreateShortcut($env:YMAUI_LNK); $s.TargetPath = $env:YMAUI_EXE; $s.WorkingDirectory = $env:YMAUI_DIR; $s.Description = 'Ymaui'; $s.IconLocation = $env:YMAUI_EXE + ',0'; $s.Save()"
set "YMAUI_LNK="
set "YMAUI_EXE="
set "YMAUI_DIR="
if errorlevel 1 (
    echo   Could not create the Start menu shortcut.
) else (
    echo   Start menu shortcut created.
)
:after_shortcut

echo.
echo   Done. Ymaui !VER! is installed.
echo   Launch: !INSTALL_DIR!\Ymaui.exe
echo.
set "RESULT=0"
if /i not "!NO_LAUNCH!"=="nolaunch" (
    start "" "!INSTALL_DIR!\Ymaui.exe"
)

:done
if defined TMP if exist "!TMP!" rmdir /s /q "!TMP!" >nul 2>nul
if "!RESULT!"=="0" exit /b 0
exit /b 1
