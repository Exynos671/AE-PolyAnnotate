/*
 * AE 多边形拉线标注 —— 在 After Effects 里做验收测试的脚本
 *
 * 用法（AE 已安装插件后）：
 *   "C:\Program Files\Adobe\Adobe After Effects 2024\Support Files\AfterFX.exe" ^
 *       -noui -r "<本文件路径>"
 *
 * 它会：
 *   1. 新建工程、建合成、在纯色层上应用 PAAN_PolyAnnotate
 *   2. 把效果名与全部参数名/类型/当前值写进 ae_report.txt
 *      （用来确认中文显示正常、参数表与插件一致）
 *   3. 设定几组参数各渲染一帧存成 PNG，肉眼比对插件的离屏渲染结果
 *   4. 退出 AE
 */
(function () {
    var OUT = "C:/Users/Exyn0/OneDrive/Files/Code/20260918_AE多边形标注工具/test/out/ae";
    var MATCH = "PAAN_PolyAnnotate";
    var W = 960, H = 540, FPS = 30;

    var log = [];
    function L(s) { log.push(s); }

    function writeReport() {
        var f = new File(OUT + "/ae_report.txt");
        f.encoding = "UTF-8";
        f.open("w");
        f.write(log.join("\n"));
        f.close();
    }

    function ensureDir() {
        var d = new Folder(OUT);
        if (!d.exists) { d.create(); }
    }

    try {
        ensureDir();
        app.newProject();

        var comp = app.project.items.addComp("标注测试", W, H, 1, 3, FPS);
        var solid = comp.layers.addSolid([0.1, 0.1, 0.12], "标注层", W, H, 1);
        L("合成与纯色层已建立");

        var parade = solid.property("ADBE Effect Parade");
        var fx = parade.add(MATCH);
        if (!fx) {
            L("!! 无法添加效果，matchName = " + MATCH);
            writeReport();
            return;
        }
        L("已应用效果");
        L("  effect.name      = " + fx.name);
        L("  effect.matchName = " + fx.matchName);
        L("  参数个数          = " + fx.numProperties);
        L("");

        L("=== 效果参数表 ===");
        for (var i = 1; i <= fx.numProperties; i++) {
            var p = fx.property(i);
            var v = "";
            try {
                if (p.propertyValueType === PropertyValueType.TwoD) {
                    var t = p.value;
                    v = "(" + Math.round(t[0]) + ", " + Math.round(t[1]) + ")";
                } else if (p.propertyValueType === PropertyValueType.COLOR) {
                    var c = p.value;
                    v = "rgb(" + Math.round(c[0] * 255) + "," +
                        Math.round(c[1] * 255) + "," + Math.round(c[2] * 255) + ")";
                } else {
                    v = String(p.value);
                }
            } catch (e) { v = "<" + e.toString() + ">"; }
            L("  [" + i + "] " + p.name + "  = " + v);
        }
        L("");

        /* ---- 逐场景渲染出图 ---- */
        function setVal(name, val) {
            for (var i = 1; i <= fx.numProperties; i++) {
                if (fx.property(i).name === name) {
                    fx.property(i).setValue(val);
                    return true;
                }
            }
            return false;
        }

        function shot(t, file) {
            comp.saveFrameToPng(t, new File(OUT + "/" + file));
            L("已渲染 " + file);
        }

        /* 场景 A：3 顶点折线，默认样式 */
        setVal("顶点数", 3);
        setVal("顶点 1", [180, 430]);
        setVal("顶点 2", [480, 140]);
        setVal("顶点 3", [790, 400]);
        shot(0, "ae_A_default.png");

        /* 场景 B：拐角圆角 60 */
        setVal("拐角圆角程度", 60);
        shot(0, "ae_B_round_corner.png");

        /* 场景 C：修剪路径 20% ~ 70% */
        setVal("拐角圆角程度", 0);
        setVal("启用修剪", true);
        setVal("起点 (%)", 20);
        setVal("终点 (%)", 70);
        shot(0, "ae_C_trim.png");

        /* 场景 D：自动生长，第 15 帧（0.5s / 1.5s） */
        setVal("启用修剪", false);
        setVal("自动生长", true);
        setVal("生长时长 (秒)", 1.5);
        shot(0.5, "ae_D_grow.png");

        /* 场景 E：黄线 + 圆点（典型拉线标注） */
        setVal("自动生长", false);
        setVal("顶点数", 2);
        setVal("顶点 1", [180, 400]);
        setVal("顶点 2", [780, 150]);
        setVal("线条颜色", [1, 0.84, 0]);
        setVal("线条粗细", 7);
        setVal("顶点圆点", true);
        setVal("圆点大小", 20);
        shot(0, "ae_E_leader.png");

        L("");
        L("=== 全部完成 ===");
    } catch (err) {
        L("!! 异常: " + err.toString() + "  line " + err.line);
    }

    try { writeReport(); } catch (e) {}

    app.quit();
})();
