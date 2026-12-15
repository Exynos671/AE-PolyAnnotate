/*
 * AE 多边形拉线标注 —— 诊断脚本
 *
 * 用途：当插件装进 AE 但「效果」菜单里找不到时，用它在 AE 里跑一遍，
 *       把 AE 实际看到的东西写成文本，方便定位。
 *
 * 怎么跑（在 Windows 上）：
 *   1. 完全关闭 After Effects
 *   2. 按 Win+R，粘贴下面这一行（把路径换成你自己的），回车：
 *      "C:\Program Files\Adobe\Adobe After Effects 2024\Support Files\AfterFX.exe" -r "C:\Users\Exyn0\OneDrive\Files\Code\20260918_AE多边形标注工具\test\ae_diag.jsx"
 *   3. AE 会启动、跑几秒、自动退出
 *   4. 结果在 test\out\ae\ae_diag.txt
 */
(function () {
    var OUT = "C:/Users/Exyn0/OneDrive/Files/Code/20260918_AE多边形标注工具/test/out/ae";
    var MATCH = "PAAN_PolyAnnotate";

    var log = [];
    function L(s) { log.push(s); }

    function save() {
        try {
            var d = new Folder(OUT);
            if (!d.exists) { d.create(); }
            var f = new File(OUT + "/ae_diag.txt");
            f.encoding = "UTF-8";
            f.open("w");
            f.write(log.join("\n"));
            f.close();
        } catch (e) {}
    }

    try {
        L("AE 版本: " + app.version);
        L("");

        app.newProject();
        var comp = app.project.items.addComp("diag", 320, 240, 1, 1, 30);
        var solid = comp.layers.addSolid([0, 0, 0], "s", 320, 240, 1);
        var parade = solid.property("ADBE Effect Parade");

        /* ---- 1. 按匹配名添加 ---- */
        L("=== 1. 按 matchName 添加 ===");
        try {
            var fx = parade.add(MATCH);
            if (fx) {
                L("  成功: 效果显示名 = \"" + fx.name + "\"");
                L("        matchName   = " + fx.matchName);
                L("        参数个数     = " + fx.numProperties);
                L("  ---- 参数表 ----");
                for (var i = 1; i <= fx.numProperties; i++) {
                    var p = fx.property(i);
                    L("    [" + i + "] " + p.name);
                }
            } else {
                L("  add() 返回 null（AE 不认识这个 matchName）");
            }
        } catch (e) {
            L("  失败: " + e.toString());
        }
        L("");

        /* ---- 2. 按各种可能的显示名添加 ---- */
        L("=== 2. 按显示名添加 ===");
        var names = [
            "多边形拉线标注",
            "标注工具",
            "Polyline Annotation",
            "AE Annotation",
            "PAAN_PolyAnnotate"
        ];
        for (var k = 0; k < names.length; k++) {
            try {
                var fx2 = parade.add(names[k]);
                L("  \"" + names[k] + "\" -> " + (fx2 ? ("成功，显示名 " + fx2.name) : "null"));
            } catch (e2) {
                L("  \"" + names[k] + "\" -> 失败: " + e2.toString());
            }
        }
        L("");

        /* ---- 3. 效果菜单里找这些字符串 ---- */
        L("=== 3. app.findMenuCommandId 探测（非 0 表示菜单里有这一项）===");
        var probes = [
            "多边形拉线标注", "标注工具", "PAAN_PolyAnnotate",
            "Polyline Annotation", "AE Annotation",
            "长度标尺", "AE 长度标尺", "Saber", "Element"
        ];
        for (var m = 0; m < probes.length; m++) {
            var id = 0;
            try { id = app.findMenuCommandId(probes[m]); } catch (e3) { id = -1; }
            L("  \"" + probes[m] + "\" -> " + id);
        }
        L("");

        L("=== 结束 ===");
    } catch (err) {
        L("!! 顶层异常: " + err.toString() + "  line " + err.line);
    }

    save();
    app.quit();
})();
