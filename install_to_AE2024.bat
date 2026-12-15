@echo off
chcp 936 >nul
setlocal enabledelayedexpansion
title AE 多边形拉线标注 - 安装

rem ---- 自动请求管理员权限（要写入 Program Files） ----
net session >nul 2>&1
if errorlevel 1 (
    echo 需要管理员权限，正在弹出 UAC 确认框...
    powershell -NoProfile -Command "Start-Process -FilePath '%~f0' -Verb RunAs"
    exit /b
)

set "SRC=%~dp0Release\PolyAnnotate.aex"
if not exist "%SRC%" set "SRC=%~dp0build\PolyAnnotate.aex"
if not exist "%SRC%" (
    echo [错误] 找不到 PolyAnnotate.aex
    echo        请先运行 build.cmd 生成插件。
    echo.
    pause
    exit /b 1
)

echo ============================================================
echo   AE 多边形拉线标注  安装程序
echo ============================================================
echo.

rem ---- 等待 After Effects 退出，否则文件被占用无法覆盖 ----
:wait_ae
tasklist /FI "IMAGENAME eq AfterFX.exe" 2>nul | find /I "AfterFX.exe" >nul
if not errorlevel 1 (
    echo 检测到 After Effects 正在运行，请先关闭它...
    timeout /t 3 /nobreak >nul
    goto wait_ae
)

rem ---- 逐个候选目录安装（本机存在哪个就装哪个） ----
set "INSTALLED=0"
for %%V in (2024 2023 2022 2021 2020) do (
    set "DIR=C:\Program Files\Adobe\Adobe After Effects %%V\Support Files\Plug-ins"
    if exist "!DIR!" (
        copy /Y "%SRC%" "!DIR!\PolyAnnotate.aex" >nul
        if not errorlevel 1 (
            echo [OK] 已安装到  Adobe After Effects %%V
            set "INSTALLED=1"
        ) else (
            echo [失败] 无法写入  !DIR!
        )
    )
)

if "%INSTALLED%"=="0" (
    echo [错误] 没有找到可用的 After Effects 插件目录。
    echo        如果你装在别的路径，请手动把下面这个文件复制过去：
    echo        %SRC%
    echo        目标目录一般是 "...\Adobe After Effects 20xx\Support Files\Plug-ins\"
    echo.
    pause
    exit /b 1
)

echo.
echo ------------------------------------------------------------
echo  安装完成。启动 After Effects 后这样使用：
echo.
echo    1. 新建合成，添加一个纯色层（图层 ^> 新建 ^> 纯色）
echo    2. 选中纯色层：效果 ^> 标注工具 ^> 多边形拉线标注
echo    3. 在「顶点数」里设定顶点个数，展开「顶点坐标」拖动各顶点
echo        （也可以直接在合成窗口里拖十字准星）
echo.
echo  在「效果控件」里可以调：线条粗细 / 颜色 / 拐角圆角程度 /
echo  拐角连接方式 / 端点样式 / 轮廓描边 / 修剪路径 / 自动生长
echo ------------------------------------------------------------
echo.
pause
