## AE 多边形拉线标注 v1.2.0

### 修复
- **修剪路径拖到 100 不再变回完整路径**：修正 `终点 ≤ 起点`（长度为 0）被误判为“整条路径”的问题。
- **终点 = 100 时不再忽略起点和偏移**：只有 起点 0 / 偏移 0 才走整条路径捷径，否则按区间取段并正确绕回。
- **自动生长（自动修剪）现在从空白开始平滑长出**，延迟期内不再先闪一下整条线。

### 下载
- `PolyAnnotate_v1.2.aex`：带版本号的插件（推荐）
- `PolyAnnotate.aex`：不带版本号，方便覆盖安装
- `PolyAnnotate-v1.2.0-win64.zip`：插件 + 安装脚本 + 中英文 README，解压后运行 `install_to_AE2024.bat`

### 安装
把 `.aex` 复制到 `C:\Program Files\Adobe\Adobe After Effects 2024\Support Files\Plug-ins\`，或双击 `install_to_AE2024.bat`。`Plug-ins` 里只保留一个 `PolyAnnotate*.aex`。

---

## AE Polyline Annotation v1.2.0

### Fixes
- **Trim End at 100% no longer snaps back to the full path**: zero-length intervals (`End <= Start`) are no longer treated as the whole path.
- **End = 100% no longer ignores Start and Offset**: the whole-path shortcut is now used only for Start 0 / Offset 0; otherwise the interval is extracted and wrapped correctly.
- **Auto Grow now animates smoothly from blank** without flashing the full line during the delay.

### Downloads
- `PolyAnnotate_v1.2.aex` — versioned plug-in (recommended)
- `PolyAnnotate.aex` — unversioned plug-in for overwrite installs
- `PolyAnnotate-v1.2.0-win64.zip` — plug-in + installer + bilingual README; unzip and run `install_to_AE2024.bat`

### Compatibility
After Effects CC 2015+ / AE 2024, Windows x64. Static runtime; no extra DLLs required.

### Verification
Offline harness (15 scenes) and quantitative probe (trim interval signatures) pass; see `test\out\montage.png` and `test\probe.cpp` in the repository.
