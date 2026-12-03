@echo off
rem Measures how MMOpenGL's frames reach the screen, with PresentMon. See README.txt.
powershell -NoProfile -ExecutionPolicy Bypass -STA -File "%~dp0PresentTest.ps1"
