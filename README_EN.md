# AE Polyline Annotation

**English** | [中文](README.md)

[![Latest Release](https://img.shields.io/github/v/release/Exynos671/AE-PolyAnnotate?label=release)](https://github.com/Exynos671/AE-PolyAnnotate/releases/latest)
[![Platform](https://img.shields.io/badge/platform-After%20Effects%202024%20%7C%20CC%202015%2B-blue)](https://github.com/Exynos671/AE-PolyAnnotate)
[![Windows x64](https://img.shields.io/badge/Windows-x64-lightgrey)](https://github.com/Exynos671/AE-PolyAnnotate/releases/latest)

A native Adobe After Effects effect plug-in (`.aex`) for drawing **polyline callout annotations** over video and stills. Apply it to a solid layer, drag its keyframeable vertices to build a polyline, and control line width, color, corner radius and caps. It also supports a **trim path animation** so the line can draw itself on screen.

The on-screen effect UI is in Chinese:

```
Effect > 标注工具 > 多边形拉线标注
```

![Test montage](test/out/montage.png)

---

## 1. Installation

### Option 1 (recommended): run the installer

Double-click **`install_to_AE2024.bat`**.

- The script requests administrator rights through UAC (it copies into `Program Files`).
- It auto-detects installed After Effects versions (2024 / 2023 / 2022 / 2021 / 2020).
- If After Effects is running, it waits until you close it before copying.
- After installation, start AE and find **多边形拉线标注** under **Effect > 标注工具**.

### Option 2: manual copy

Copy **`Release\PolyAnnotate_v1.2.aex`** to:

```
C:\Program Files\Adobe\Adobe After Effects 2024\Support Files\Plug-ins\
```

(Replace `2024` with your AE version; older versions use the same folder layout.)

> The compiled binary is published in three places:
> - `Release\PolyAnnotate_v1.2.aex` — versioned copy for archiving
> - `Release\PolyAnnotate.aex` — unversioned copy for easy overwrite installs
> - `build\PolyAnnotate.aex` — intermediate build output with identical content
>
> ⚠️ These files are **the same plug-in** (same matchName). Keep only one of them inside `Plug-ins`, otherwise AE registers it twice.

---

## 2. Quick start

1. Create a composition, then **Layer > New > Solid** (any color; the effect clears the background to transparent by default).
2. Select the solid and apply **Effect > 标注工具 > 多边形拉线标注**.
3. In the Effect Controls panel:
   - **顶点数 (Vertex Count)**: set the number of active vertices (2–16).
   - Expand **顶点坐标 (Vertex Positions)** and drag **顶点 1…16**.
   - You can also drag the crosshair handles directly in the Composition viewer, just like AE's built-in point parameters.
4. For a "line draws itself" effect, enable **自动生长 (Auto Grow)**.

> Vertices form an ordered open polyline (not a closed polygon). Unused vertex parameters are greyed out automatically so they don't get in the way.

---

## 3. Parameters

### Vertices

| Parameter | Description |
|---|---|
| **顶点数 (Vertex Count)** | Number of vertices used for the line, 2–16. Unused vertex parameters are disabled automatically when lowered. |
| **顶点坐标 > 顶点 1…16 (Vertex Positions)** | X/Y coordinates for each vertex (layer space, in pixels). Keyframeable and draggable directly in the Composition viewer. |

### Line appearance

| Parameter | Default | Description |
|---|---|---|
| **线条粗细 (Line Width)** | 8 | Stroke width in pixels. 0.1–500. |
| **线条颜色 (Line Color)** | Red | Stroke color. |
| **拐角圆角程度 (Corner Roundness)** | 0 | Radius in pixels for **real circular arc** corner fillets. 0 = sharp corner; larger values replace each corner with an arc. |
| **拐角连接方式 (Join Style)** | Sharp | Stroke join style: `尖角` (miter) / `圆角` (round) / `斜角` (bevel). Excessively long miters fall back to bevel to avoid spikes. |
| **端点样式 (Cap Style)** | Round | Line end caps: `平头` (butt) / `圆头` (round) / `方头` (square). |
| **顶点圆点 (Vertex Dots)** | Off | Draw a dot at every vertex (useful for highlighting annotated points). |
| **圆点大小 (Dot Size)** | 16 | Dot diameter in pixels. |

### Dashes

| Parameter | Default | Description |
|---|---|---|
| **启用虚线 (Enable Dashes)** | Off | Turn the stroke into a dashed line. |
| **虚线长度 (Dash Length)** | 24 | Length of each dash in pixels. |
| **虚线间隔 (Dash Gap)** | 14 | Gap between dashes in pixels. |
| **虚线偏移 (Dash Offset)** | 0 | Shifts the dash pattern along the path. **Keyframeable** for marching-dash animation. |

> - Set **Dash Length** very small (0.1) with **Cap Style = 圆头 (Round)** to get a string of **dots**.
> - **Cap Style** applies to every dash as well: butt = crisp rectangular dashes; round = rounded short lines.
> - Corners inside dashes still respect **Join Style** and **Corner Roundness**.
> - **Vertex dots are unaffected by dashes**: as long as a vertex is inside the trimmed range, its dot is drawn.

### Outer halo (keeps the line readable over busy footage)

| Parameter | Default | Description |
|---|---|---|
| **轮廓描边 (Outline Halo)** | On | Draws a thicker stroke underneath the main line. |
| **轮廓宽度 (Outline Width)** | 4 | Extra width added to each side of the main line. |
| **轮廓颜色 (Outline Color)** | Black | Color of the outer outline. |

### Background

| Parameter | Default | Description |
|---|---|---|
| **透明背景 (Transparent Background)** | On | On = everything except the annotation is transparent.<br>Off = keeps the input layer image and draws the line on top. |

### Trim Path (keyframeable)

| Parameter | Default | Description |
|---|---|---|
| **启用修剪 (Enable Trim)** | Off | Enables the settings below. |
| **起点 (%) (Start %)** | 0 | **start offset**: where along the path drawing begins. |
| **终点 (%) (End %)** | 100 | **end offset**: where along the path drawing ends. |
| **偏移 (%) (Offset %)** | 0 | Shifts the whole visible interval along the path (like AE's Trim Paths offset). Values beyond 100% wrap around to the start. |
| **修剪方向 (Trim Direction)** | Head to tail | `从头到尾` (head to tail) / `从尾到头` (tail to head). Reverses the vertex order, so start, end and growth direction all reverse with it. |

> **Visible length = End − Start**:
> - `Start 0 / End 100` is the complete line.
> - `Start 30 / End 100` draws only the last 70% (**dragging End to 100 does not snap back to the full line**).
> - `Start 30 / End 30` has zero length and **draws nothing** (this is also the first frame when animating End from 0 → 100).

**Two ways to animate**

- **Manual**: keyframe **Start (%)** or **End (%)** — move whichever end should grow (use **Trim Direction** to switch ends). The most common growth animation is simply **keyframing End (%) from 0 → 100**.
- **One click**: enable **自动生长 (Auto Grow)** below.

### Auto Grow

| Parameter | Default | Description |
|---|---|---|
| **自动生长 (Auto Grow)** | Off | Automatically animates the line drawing over time; no keyframes needed. |
| **生长延迟 (秒) (Grow Delay, s)** | 0 | Layer-time seconds before growth begins (the line is **not drawn at all** before that). |
| **生长时长 (秒) (Grow Duration, s)** | 1.5 | How long growth takes, with smooth ease in/out: 0% at `delay`, 100% at `delay + duration`. |

> - When **Auto Grow** is enabled it takes over Start/End (they are greyed out); **Trim Direction** still chooses which end grows.
> - For **precise control** (following a cue point or combining with other animation), use manual keyframes on Start/End and leave **Auto Grow** off.
> - If both **Enable Trim** and **Auto Grow** are on, **Auto Grow** wins (it takes over Start/Offset).

---

## 4. Typical workflow: callout lines over video

1. Put your composition over the footage and add a solid (composition-sized) on top.
2. Apply **多边形拉线标注** and set **顶点数 = 2**.
3. Drag vertex 1 to the target being annotated and vertex 2 to an empty area where the caption will go.
4. Use a bright yellow or red line color, keep the black outline on, and set line width around 6–10.
5. To follow a moving target, **keyframe the vertices**, or parent the solid to an AE tracker/null via expressions.
6. To grow the line progressively, enable **自动生长** or keyframe **终点 (%)** from 0 → 100.

---

## 5. Compatibility

| Item | Details |
|---|---|
| Target host | After Effects 2024 (installation path detection tested locally) |
| Backward compatibility | Provides both a PiPL resource and the `PluginDataEntryFunction`/`2` registration entry points; plug-in API version 13.28, so **AE CC 2015 and later** can load it |
| Architecture | 64-bit (AE CC and later are 64-bit only; one binary works across versions) |
| Runtime | Statically linked; no extra MinGW DLLs are required, only the system UCRT and KERNEL32 |

> Legacy AE interprets effect/parameter names using the application's current ANSI code page (GBK on Chinese systems). The plug-in converts UTF-8 strings to GBK at runtime before passing them to AE, so Chinese text does not become mojibake.

---

## 6. Building from source

The repository ships with a **portable** C++ toolchain workflow — no Visual Studio and no administrator rights required.

```bat
rem First time: download the toolchain (~180 MB, extracted to toolchain\)
node tools\fetch-toolchain.js

rem Build after that
build.cmd
```

Output: `build\PolyAnnotate.aex`

### Layout

```
plugin\AE_PolyAnnotate.cpp     All plug-in source (parameter table + geometry + AA rasterizer)
plugin\pipl.rc                 Resource script (embeds PiPL into the .aex)
plugin\sdk_stubs\              Fills in missing adobesdk/config headers from the SDK
sdk\Headers\                   Adobe After Effects SDK headers
tools\fetch-toolchain.js       Downloads portable llvm-mingw (clang + lld + windres)
tools\make_pipl.js             Generates PiPL (Chinese effect name encoded as GBK)
tools\build.ps1                Full build pipeline
tools\inspect_aex.js           Validates PE resources and PiPL content
tools\rgba2png.js              Converts raw RGBA from the test bench to PNG
test\harness.cpp               Offline test bench (renders a montage without AE)
test\probe.cpp                 Quantitative probe (prints the visible interval per scene)
test\ae_test.jsx               Acceptance test script run inside AE (optional)
Release\PolyAnnotate_v1.2.aex  Build output (versioned)
Release\PolyAnnotate.aex       Build output (unversioned, for overwrite installs)
build\PolyAnnotate.aex         Intermediate build output
```

### Implementation notes

- **Parameter table**: AE effect parameters cannot be added or removed dynamically after construction, so the plug-in always defines 16 vertex parameters and uses **Vertex Count** to choose how many are active; the rest are greyed out with `PF_UpdateParamUI` + `PF_PUI_DISABLED`. Vertices and dashes are collapsed into foldable topics with `PF_ADD_TOPIC`.
- **Rendering**: a self-contained 4×4 supersampled anti-aliased vector rasterizer:
  1. vertices → centerline polyline with circular-arc corner fillets (arcs tessellated at about 2 px)
  2. clip to the trim interval (supports wrap-around, split into two pieces)
  3. if dashing, split the visible pieces by length / gap / offset
  4. expand stroke width into rectangles + discs (round caps/joins) + triangle wedges (miter/bevel)
  5. all primitives max-combine coverage into one buffer and composite once, so overlaps within a stroke never show seams
- **Chinese text**: `gbk()` converts UTF-8 strings to `CP_OEMCP` (GBK on Chinese systems) before giving them to AE; effect name/category in PiPL are GBK bytes too.

---

## 7. Verification

`test\harness.cpp` loads the `.aex` with `LoadLibrary`, calls `EffectMain` the same way AE does (GLOBAL_SETUP / PARAMS_SETUP / RENDER), and renders 15 representative scenes into a montage (3 columns × 5 rows). **All 15 scenes pass**:

| # | Scene | Result |
|---|---|---|
| 0 | 3 vertices, sharp corners, black outline | Correct miter, see `test\out\montage.png` |
| 1 | Corner roundness 60 | Corners become arcs |
| 2 | 4 vertices + roundness 40 + round join + round caps | Smooth S curve |
| 3 | Bevel join + square caps + thick line | Flat-cut corners, square ends |
| 4 | Trim 20%–70% | Only the middle segment is drawn |
| 5 | Trim + offset 40% | Visible interval slides along the path |
| 6 | Trim direction = tail to head | Start switches to the other end |
| 7 | **Regression**: Start 30% / End 100% | Only the last 70% is drawn; no longer snaps back to full line (v1.1 bug) |
| 8 | Auto Grow (layer 0.5 s / duration 1.5 s) | About 26%, nothing drawn during the delay (no full-line flash) |
| 9 | Yellow line + black outline + dots | Typical callout style |
| 10 | **Regression**: Start 30% > End 20% (zero length) | Blank — nothing drawn (v1.1 drew the whole line) |
| 11 | Transparent background off + vertices outside layer | Keeps input image, no crash for out-of-bounds vertices |
| 12 | 16 vertices enabled + large roundness | Normal |
| 13 | Dashes (butt caps) | Evenly spaced dashes |
| 14 | Dash length 0.1 + round caps | Becomes a string of dots |

> Scene 14 is the combined "dash + trim + offset + vertex dots" case. The trim interval itself also has per-case quantitative checks in `test\probe.cpp` below.

### Quantitative probe `test\probe.cpp`

`test\harness.cpp` answers "does it look right"; `test\probe.cpp` answers "exactly which segment is drawn". It samples each path at 40 points by arc length and prints an occupancy signature of `#` / `.`, making wrapped, offset and degenerate intervals immediately visible.

```bat
clang++ -O1 -std=c++17 -static -I sdk\Headers -I plugin\sdk_stubs ^
        test\probe.cpp -o test\probe.exe -luser32
test\probe.exe build\PolyAnnotate.aex 30
```

Key regression results (measured with v1.2.0):

| Case | Signature | Meaning |
|---|---|---|
| Start 0 / End 0 | `................................` | Zero length → draw nothing |
| Start 30 / End 30 | `................................` | Same (v1.1 drew the full line) |
| Start 30 / End 10 | `................................` | End < Start → draw nothing |
| Start 30 / End 100 | `.......#########################` | Draw only the remaining 70% (v1.1 drew 100%) |
| Start 50 / End 100 | `...................#############` | Draw only the remaining 50% |
| Start 10 / End 70 / Offset 50 | `########................########` | Interval slides along the path and wraps correctly |
| Auto Grow t=0 | `................................` | Nothing during delay (v1.1 flashed full line) |
| Auto Grow t=0.5 (duration 1.5) | `###########.....................` | About 26%, smooth growth |

Regenerate the montage:

```bat
node tools\fetch-toolchain.js          rem first time only
powershell -ExecutionPolicy Bypass -File tools\build.ps1
powershell -ExecutionPolicy Bypass -File test\run_tests.ps1
rem result: test\out\montage.png
```

---

## Version history

| Version | Changes |
|---|---|
| **1.2.0** | Fixed two edge-case bugs in the trim interval: <br>① End ≤ Start (zero length) used to be treated as "the whole path", so dragging **End (%)** to 100 made the line **snap back to the full untrimmed path**; now zero length draws nothing.<br>② End = 100 used to take a "whole path" shortcut that silently ignored **Start (%)** and **Offset (%)**; the shortcut is now used only when Start = 0 and Offset = 0, otherwise the interval is extracted normally with wrap-around.<br>③ Auto Grow had zero length for t ≤ delay and used to flash the full line before shrinking back; it now grows smoothly from nothing to the full path. |
| 1.1.0 | Fixed encoding of effect name/category in `PluginDataEntryFunction`: must be UTF-8 (not system ANSI/GBK), otherwise the plug-in loads but the effect does not appear in the menu |
| 1.0.0 | Initial release |

---

## 8. Installed, but the effect is missing from the menu?

**Use v1.1 or newer.** v1.0 had a real bug: the effect name/category were passed to AE encoded as system ANSI (GBK), while AE's `PluginDataEntryFunction` callback interprets those strings as **UTF-8**. GBK bytes are invalid UTF-8, so name conversion failed and the result was: **the plug-in file loaded, but the effect never appeared in the menu**.

Troubleshooting:

1. **Make sure only one `.aex` is installed.** `PolyAnnotate.aex` and `PolyAnnotate_v1.x.aex` are the same plug-in (same matchName); installing both makes AE register it twice. Keep only one.
2. **Check the folder**: `...\Adobe After Effects 2024\Support Files\Plug-ins\`
3. Close and restart AE (AE caches the plug-in list).
4. Check AE's plug-in loading log to see whether the file was recognized:
   ```
   %APPDATA%\Adobe\After Effects\24.6\Plugin Loading.log
   ```
   Search for `PolyAnnotate`. `This plugin was recognized by loader ...` means the file was recognized; if there is no success line below it, go to the next step.
5. If it is still missing, run the diagnostic script, which prints the effect name / parameter table AE actually sees:
   ```bat
   "C:\Program Files\Adobe\Adobe After Effects 2024\Support Files\AfterFX.exe" ^
       -r "<this repo>\test\ae_diag.jsx"
   ```
   The result is in `test\out\ae\ae_diag.txt`.

> Counter-intuitive but true: **the PiPL resource does not determine the UI effect name in AE 2024.** The working local "长度标尺" plug-in did not even have a PiPL resource and still showed a Chinese name — the name came entirely from `PluginDataEntryFunction`. That is why this plug-in also puts the Chinese name there (as UTF-8), while keeping PiPL ASCII-only to avoid encoding ambiguity.

---

## 9. Known limitations

- Maximum of 16 vertices. AE effect parameter tables are static, so the count cannot be "add as many as you like"; if you need more vertices, use an AE **mask path** with a shape-layer stroke, or change `PA_MAXPTS` in the source and rebuild (more parameters make the UI longer).
- The line is single-color (solid or dashed) with no gradients and no arrowheads. For arrowheads, overlay a shape layer on the same solid, or request the feature.
- Vertices use **layer coordinates**. If the solid layer is scaled or moved, the vertices move with it; for callouts, keep the solid at 100% scale and position 0,0.
- Vertex dots are not drawn at filleted corners (the original vertex no longer exists there) — this is intentional.
- Dashes have a single equal-length pattern (length / gap); there is no multi-segment custom dash array like AE shape layers.
