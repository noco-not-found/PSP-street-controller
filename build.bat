@echo off
pushd "%~dp0"
wsl bash ./build.sh
popd
pause
