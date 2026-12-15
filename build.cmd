@echo off
chcp 936 >nul
title 构建 AE 多边形拉线标注插件

powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\build.ps1"
if errorlevel 1 (
    echo.
    echo [失败] 构建没有完成，请看上面的输出。
    echo.
    pause
    exit /b 1
)

echo.
echo 产物: %~dp0Release\PolyAnnotate_v1.0.aex
echo 现在可以运行 install_to_AE2024.bat 安装到 After Effects。
echo.
pause
