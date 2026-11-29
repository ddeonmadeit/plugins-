@echo off
rem Double-click to install the plug-in in this folder (runs Install.ps1 next to it; see README.txt).
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0Install.ps1"
