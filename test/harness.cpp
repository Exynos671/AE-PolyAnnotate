/*
 * 离线测试台：直接 LoadLibrary 加载 PolyAnnotate.aex，按 AE 的方式调用
 * EffectMain（GLOBAL_SETUP / PARAMS_SETUP / RENDER），把若干典型场景渲染成
 * 一张拼图并写成裸 RGBA 文件，由 tools\rgba2png.js 转成 PNG。
 *
 * 这样不用启动 After Effects、也不用往 Program Files 里装插件，
 * 就能验证参数表、几何计算与光栅化是否正确。
 *
 * 用法: harness.exe <aex 路径> <输出 .rgba 路径> [current_time] [time_scale]
 */
#define NOMINMAX
#include "AE_Effect.h"
#include "AE_EffectCB.h"
#include "AE_EffectVers.h"
#include "AE_Macros.h"
#include "AE_PluginData.h"
#include "Param_Utils.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#ifdef small
#undef small
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <vector>

/* 必须与 plugin\AE_PolyAnnotate.cpp 里的枚举保持一致 */
enum {
    T_INPUT = 0,
    T_COUNT,
    T_TOPIC_PTS,
    T_PT0,
    T_TOPIC_PTS_END = T_PT0 + 16,
    T_WEIGHT,
    T_COLOR,
    T_CORNER,
    T_JOIN,
    T_CAP,
    T_DOT,
    T_DOTSIZE,
    T_TOPIC_DASH,
    T_DASH,
    T_DASHLEN,
    T_DASHGAP,
    T_DASHOFF,
    T_TOPIC_DASH_END,
    T_HALO,
    T_HALOW,
    T_HALOCOLOR,
    T_TRANSPARENT,
    T_TOPIC_TRIM,
    T_TRIM,
    T_TRIMSTART,
    T_TRIMEND,
    T_TRIMOFFSET,
    T_TRIMDIR,
    T_TOPIC_TRIM_END,
    T_GROW,
    T_GROWDELAY,
    T_GROWDUR,
    T_NUM_PARAMS
};

typedef PF_Err (*EffectMainFn)(PF_Cmd, PF_InData*, PF_OutData*, PF_ParamDef*[],
                               PF_LayerDef*, void*);

#define PA_PI_ 3.14159265358979323846

static std::vector<PF_ParamDef> g_defs;

/* AE 的 PF_ADD_* 宏内部通过 in_data->utils->ansi.strcpy 复制参数名，
   测试台必须提供这套 ANSI 回调，否则会空指针崩溃。 */
static PF_UtilCallbacks g_utils;

static void initUtils() {
    memset(&g_utils, 0, sizeof(g_utils));
    g_utils.ansi.atan    = atan;
    g_utils.ansi.atan2   = atan2;
    g_utils.ansi.ceil    = ceil;
    g_utils.ansi.cos     = cos;
    g_utils.ansi.exp     = exp;
    g_utils.ansi.fabs    = fabs;
    g_utils.ansi.floor   = floor;
    g_utils.ansi.fmod    = fmod;
    g_utils.ansi.hypot   = hypot;
    g_utils.ansi.log     = log;
    g_utils.ansi.log10   = log10;
    g_utils.ansi.pow     = pow;
    g_utils.ansi.sin     = sin;
    g_utils.ansi.sqrt    = sqrt;
    g_utils.ansi.tan     = tan;
    g_utils.ansi.sprintf = sprintf;
    g_utils.ansi.strcpy  = strcpy;
    g_utils.ansi.asin    = asin;
    g_utils.ansi.acos    = acos;
}

static PF_Err stub_add_param(PF_ProgPtr, PF_ParamIndex, PF_ParamDefPtr def) {
    g_defs.push_back(*def);
    return PF_Err_NONE;
}

/* ---- 参数设置小工具 ------------------------------------------------------
   注意：g_defs[0] 对应 param 1（param 0 是隐式输入图层，不在 g_defs 里），
   所以所有 setter 都要用 i-1。 */
static void setFloat(int i, double v)      { g_defs[i - 1].u.fs_d.value = v; }
static void setCheck(int i, bool v)        { g_defs[i - 1].u.bd.value = v ? 1 : 0; }
static void setPopup(int i, int v)         { g_defs[i - 1].u.pd.value = v; }
static void setPoint(int i, double x, double y) {
    g_defs[i - 1].u.td.x_value = (PF_Fixed)(x * 65536.0);
    g_defs[i - 1].u.td.y_value = (PF_Fixed)(y * 65536.0);
}
static void setColor(int i, int r, int g, int b) {
    g_defs[i - 1].u.cd.value.red   = (A_u_char)r;
    g_defs[i - 1].u.cd.value.green = (A_u_char)g;
    g_defs[i - 1].u.cd.value.blue  = (A_u_char)b;
    g_defs[i - 1].u.cd.value.alpha = 255;
}

/* ---- 拼图 ---------------------------------------------------------------- */
static const int CELL_W = 480;
static const int CELL_H = 270;
static const int COLS = 3;
static const int ROWS = 5;

static std::vector<unsigned char> g_montage; /* RGBA */

static void montageInit() {
    g_montage.assign((size_t)(CELL_W * COLS) * (CELL_H * ROWS) * 4, 0);
    /* 浅灰底，方便看清透明区域 */
    for (int y = 0; y < CELL_H * ROWS; ++y) {
        for (int x = 0; x < CELL_W * COLS; ++x) {
            unsigned char* p = &g_montage[((size_t)y * CELL_W * COLS + x) * 4];
            int chk = (((x / 24) + (y / 24)) & 1) ? 118 : 96;
            p[0] = p[1] = p[2] = (unsigned char)chk;
            p[3] = 255;
        }
    }
}

/* 把一格渲染结果(预乘 RGBA)压在浅灰棋盘上贴进拼图 */
static void montagePlace(int idx, const PF_LayerDef* out) {
    int cx = (idx % COLS) * CELL_W;
    int cy = (idx / COLS) * CELL_H;
    for (int y = 0; y < CELL_H && y < out->height; ++y) {
        const unsigned char* src = (const unsigned char*)out->data + (size_t)y * out->rowbytes;
        for (int x = 0; x < CELL_W && x < out->width; ++x) {
            /* PF_Pixel8 的内存顺序是 alpha, red, green, blue */
            int a = src[x * 4 + 0];
            int r = src[x * 4 + 1], g = src[x * 4 + 2], b = src[x * 4 + 3];
            unsigned char* dst = &g_montage[(((size_t)(cy + y)) * CELL_W * COLS + (cx + x)) * 4];
            /* 预乘 -> 直接加到背景上 */
            int dr = r + dst[0] * (255 - a) / 255;
            int dg = g + dst[1] * (255 - a) / 255;
            int db = b + dst[2] * (255 - a) / 255;
            if (dr > 255) dr = 255;
            if (dg > 255) dg = 255;
            if (db > 255) db = 255;
            dst[0] = (unsigned char)dr;
            dst[1] = (unsigned char)dg;
            dst[2] = (unsigned char)db;
            dst[3] = 255;
        }
    }
    /* 格线 */
    for (int y = 0; y < CELL_H; ++y) {
        unsigned char* dst = &g_montage[(((size_t)(cy + y)) * CELL_W * COLS + cx) * 4];
        dst[0] = dst[1] = dst[2] = 40;
    }
    for (int x = 0; x < CELL_W; ++x) {
        unsigned char* dst = &g_montage[(((size_t)(cy)) * CELL_W * COLS + (cx + x)) * 4];
        dst[0] = dst[1] = dst[2] = 40;
    }
}

/* ---- 主流程 -------------------------------------------------------------- */

static PF_InData  g_in;
static PF_OutData g_out;
static PF_ParamDef* g_pp[T_NUM_PARAMS];

/* 每个场景渲染一次 */
static std::vector<unsigned char> g_layerBuf;
static PF_LayerDef g_output;
static PF_ParamDef  g_inputDef;

static void renderScene(EffectMainFn fn, int idx) {
    printf("  scene %d: render ...", idx);
    if (g_layerBuf.size() < (size_t)CELL_W * CELL_H * 4) {
        g_layerBuf.assign((size_t)CELL_W * CELL_H * 4, 0);
    }
    memset(g_layerBuf.data(), 0, (size_t)CELL_W * CELL_H * 4);

    /* 输入图层：画个渐变，方便看「非透明背景」场景是否原样保留 */
    for (int y = 0; y < CELL_H; ++y) {
        for (int x = 0; x < CELL_W; ++x) {
            unsigned char* p = &g_layerBuf[((size_t)y * CELL_W + x) * 4];
            p[0] = (unsigned char)(60 + x * 80 / CELL_W);
            p[1] = (unsigned char)(70 + y * 60 / CELL_H);
            p[2] = 150;
            p[3] = 255;
        }
    }

    memset(&g_inputDef, 0, sizeof(g_inputDef));
    g_inputDef.u.ld.data = (PF_PixelPtr)g_layerBuf.data();
    g_inputDef.u.ld.rowbytes = CELL_W * 4;
    g_inputDef.u.ld.width = CELL_W;
    g_inputDef.u.ld.height = CELL_H;
    g_pp[T_INPUT] = &g_inputDef;

    memset(&g_output, 0, sizeof(g_output));
    g_output.data = (PF_PixelPtr)g_layerBuf.data();
    g_output.rowbytes = CELL_W * 4;
    g_output.width = CELL_W;
    g_output.height = CELL_H;

    PF_Err e = fn(PF_Cmd_RENDER, &g_in, &g_out, g_pp, &g_output, NULL);
    if (e != PF_Err_NONE) {
        printf(" EffectMain(RENDER) returned %d", (int)e);
    }
    printf(" ok\n");
    /* 打印原始输出的一小段横切面，用来确认插件真正写出的 RGBA(含 alpha) */
    if (idx == 0) {
        printf("    raw output cross-section at x=155, y=133..152:  A,R,G,B\n");
        const unsigned char* src = (const unsigned char*)g_output.data;
        for (int y = 133; y <= 152; ++y) {
            const unsigned char* p = src + (size_t)y * g_output.rowbytes + 155 * 4;
            printf("      y=%3d  %3d,%3d,%3d,%3d\n", y, p[0], p[1], p[2], p[3]);
        }
    }
    montagePlace(idx, &g_output);
}

int main(int argc, char** argv) {
    setvbuf(stdout, NULL, _IONBF, 0);   /* 崩溃时也要能看到进度 */
    if (argc < 3) {
        printf("usage: harness.exe <aex> <out.rgba> [current_time] [time_scale]\n");
        return 2;
    }
    const char* aexPath = argv[1];
    const char* outPath = argv[2];

    HMODULE h = LoadLibraryA(aexPath);
    if (!h) {
        printf("LoadLibrary failed: %lu\n", GetLastError());
        return 3;
    }
    EffectMainFn fn = (EffectMainFn)GetProcAddress(h, "EffectMain");
    if (!fn) {
        printf("GetProcAddress(EffectMain) failed\n");
        return 4;
    }
    printf("plug-in loaded OK: %s\n", aexPath);

    /* ---- GLOBAL_SETUP ---- */
    memset(&g_in, 0, sizeof(g_in));
    memset(&g_out, 0, sizeof(g_out));
    initUtils();
    g_in.utils = &g_utils;
    g_in.inter.add_param = stub_add_param;
    g_in.time_scale = (argc > 4) ? (A_u_long)atoi(argv[4]) : 30;
    g_in.current_time = (argc > 3) ? atoi(argv[3]) : 0;

    PF_Err e = fn(PF_Cmd_GLOBAL_SETUP, &g_in, &g_out, NULL, NULL, NULL);
    printf("GLOBAL_SETUP -> %d (my_version=0x%08x out_flags=0x%08x)\n",
           (int)e, (unsigned)g_out.my_version, (unsigned)g_out.out_flags);

    /* ---- PARAMS_SETUP ---- */
    memset(&g_out, 0, sizeof(g_out));
    e = fn(PF_Cmd_PARAMS_SETUP, &g_in, &g_out, NULL, NULL, NULL);
    printf("PARAMS_SETUP -> %d, params added = %d, num_params = %d\n",
           (int)e, (int)g_defs.size(), (int)g_out.num_params);
    /* AE 的 num_params 把隐式输入图层算作 param 0，所以 add_param 只会被调用
       T_NUM_PARAMS-1 次；g_defs[k] 对应 g_pp[k+1]。 */
    if ((int)g_defs.size() != T_NUM_PARAMS - 1) {
        printf("  !! expected %d added params, got %d\n",
               T_NUM_PARAMS - 1, (int)g_defs.size());
        return 5;
    }
    for (int i = 1; i < T_NUM_PARAMS; ++i) { g_pp[i] = &g_defs[i - 1]; }

    /* 打印参数名，顺便确认 GBK 转换没出问题 */
    printf("param names (raw bytes):\n");
    for (int i = 1; i < T_NUM_PARAMS; ++i) {
        printf("  [%2d] type=%2d  %s\n", i, (int)g_defs[i - 1].param_type,
               (const char*)g_defs[i - 1].name);
    }

    /* 保留一份默认值 */
    std::vector<PF_ParamDef> defaults = g_defs;

    montageInit();
    printf("montage buffer: %d bytes\n", (int)g_montage.size());

    /* ---- 场景 ---------------------------------------------------------- */

    /* 0. 默认：3 顶点、尖角、红、粗细 8、有轮廓、透明背景、无修剪 */
    g_defs = defaults;
    setPoint(T_PT0 + 0,  70, 215);
    setPoint(T_PT0 + 1, 240,  70);
    setPoint(T_PT0 + 2, 410, 200);
    renderScene(fn, 0);

    /* 1. 圆角程度 60（真正的圆弧倒角），尖角连接 */
    g_defs = defaults;
    setPoint(T_PT0 + 0,  70, 215);
    setPoint(T_PT0 + 1, 240,  70);
    setPoint(T_PT0 + 2, 410, 200);
    setFloat(T_CORNER, 60);
    renderScene(fn, 1);

    /* 2. 4 顶点 + 圆角 40 + 圆角连接 + 圆头端点 */
    g_defs = defaults;
    setFloat(T_COUNT, 4);
    setPoint(T_PT0 + 0,  60,  60);
    setPoint(T_PT0 + 1, 180, 210);
    setPoint(T_PT0 + 2, 300,  60);
    setPoint(T_PT0 + 3, 420, 210);
    setFloat(T_CORNER, 40);
    setPopup(T_JOIN, 2); /* 圆角 */
    setPopup(T_CAP, 2);  /* 圆头 */
    renderScene(fn, 2);

    /* 3. 斜角连接 + 方头端点 + 粗线 */
    g_defs = defaults;
    setFloat(T_COUNT, 4);
    setPoint(T_PT0 + 0,  60,  60);
    setPoint(T_PT0 + 1, 180, 210);
    setPoint(T_PT0 + 2, 300,  60);
    setPoint(T_PT0 + 3, 420, 210);
    setPopup(T_JOIN, 3); /* 斜角 */
    setPopup(T_CAP, 3);  /* 方头 */
    setFloat(T_WEIGHT, 26);
    renderScene(fn, 3);

    /* 4. 修剪路径：起点 20% 终点 70% */
    g_defs = defaults;
    setFloat(T_COUNT, 4);
    setPoint(T_PT0 + 0,  60, 135);
    setPoint(T_PT0 + 1, 180, 135);
    setPoint(T_PT0 + 2, 180,  60);
    setPoint(T_PT0 + 3, 420,  60);
    setCheck(T_TRIM, true);
    setFloat(T_TRIMSTART, 20);
    setFloat(T_TRIMEND, 70);
    renderScene(fn, 4);

    /* 5. 修剪 + 偏移 40%（区间整体沿路径前移） */
    g_defs = defaults;
    setFloat(T_COUNT, 4);
    setPoint(T_PT0 + 0,  60, 135);
    setPoint(T_PT0 + 1, 180, 135);
    setPoint(T_PT0 + 2, 180,  60);
    setPoint(T_PT0 + 3, 420,  60);
    setCheck(T_TRIM, true);
    setFloat(T_TRIMSTART, 0);
    setFloat(T_TRIMEND, 30);
    setFloat(T_TRIMOFFSET, 40);
    renderScene(fn, 5);

    /* 6. 修剪方向 = 从尾到头（几何一样，起点跑到另一端） */
    g_defs = defaults;
    setFloat(T_COUNT, 4);
    setPoint(T_PT0 + 0,  60, 135);
    setPoint(T_PT0 + 1, 180, 135);
    setPoint(T_PT0 + 2, 180,  60);
    setPoint(T_PT0 + 3, 420,  60);
    setCheck(T_TRIM, true);
    setFloat(T_TRIMSTART, 0);
    setFloat(T_TRIMEND, 30);
    setPopup(T_TRIMDIR, 2); /* 从尾到头 */
    renderScene(fn, 6);

    /* 7. 回归：起点 30 / 终点 100 —— 终点拖到 100 时必须只画剩下的 70%，
          不能变回完整未修剪的整条线（v1.1 的 bug） */
    g_defs = defaults;
    setFloat(T_COUNT, 2);
    setPoint(T_PT0 + 0,  60, 135);
    setPoint(T_PT0 + 1, 420, 135);
    setCheck(T_TRIM, true);
    setFloat(T_TRIMSTART, 30);
    setFloat(T_TRIMEND, 100);
    renderScene(fn, 7);

    /* 8. 自动生长：图层时间 0.5s / 时长 1.5s（平滑曲线后约 26%，
          而且延迟期内不能先闪一下整条线） */
    g_defs = defaults;
    setFloat(T_COUNT, 3);
    setPoint(T_PT0 + 0,  70, 135);
    setPoint(T_PT0 + 1, 240, 135);
    setPoint(T_PT0 + 2, 410, 135);
    setCheck(T_GROW, true);
    setFloat(T_GROWDELAY, 0);
    setFloat(T_GROWDUR, 1.5);
    renderScene(fn, 8);

    /* 9. 顶点圆点 + 黄线黑轮廓（典型的视频拉线标注） */
    g_defs = defaults;
    setFloat(T_COUNT, 2);
    setPoint(T_PT0 + 0,  90, 200);
    setPoint(T_PT0 + 1, 390,  70);
    setCheck(T_DOT, true);
    setFloat(T_DOTSIZE, 18);
    setColor(T_COLOR, 255, 214, 0);
    setFloat(T_WEIGHT, 7);
    setFloat(T_HALOW, 4);
    renderScene(fn, 9);

    /* 10. 退化区间：起点 30% > 终点 20% —— 长度为 0，应当什么都不画
           （v1.1 这里会画出整条路径） */
    g_defs = defaults;
    setFloat(T_COUNT, 4);
    setPoint(T_PT0 + 0,  60, 135);
    setPoint(T_PT0 + 1, 180, 135);
    setPoint(T_PT0 + 2, 180,  60);
    setPoint(T_PT0 + 3, 420,  60);
    setCheck(T_TRIM, true);
    setFloat(T_TRIMSTART, 30);
    setFloat(T_TRIMEND, 20);
    renderScene(fn, 10);

    /* 11. 透明背景 = 关：应当原样保留输入图层 */
    g_defs = defaults;
    setCheck(T_TRANSPARENT, false);
    setPoint(T_PT0 + 0, 480, 480);   /* 顶点放在图层外也不会出错 */
    setPoint(T_PT0 + 1, 240, 135);
    setPoint(T_PT0 + 2, 600, 135);
    renderScene(fn, 11);

    /* 11. 16 顶点全用 + 大圆角 + 圆点 */
    g_defs = defaults;
    setFloat(T_COUNT, 16);
    for (int i = 0; i < 16; ++i) {
        double ang = -PA_PI_ * 2.0 * i / 16.0 + PA_PI_ * 0.5;
        double rr = (i % 2 == 0) ? 105.0 : 55.0;
        setPoint(T_PT0 + i, 240 + cos(ang) * rr, 135 + sin(ang) * rr);
    }
    setFloat(T_CORNER, 14);
    setPopup(T_JOIN, 2);
    setPopup(T_CAP, 2);
    setCheck(T_DOT, true);
    setFloat(T_DOTSIZE, 7);
    setFloat(T_WEIGHT, 5);
    renderScene(fn, 11);

    /* 12. 虚线（平头端点） */
    g_defs = defaults;
    setFloat(T_COUNT, 3);
    setPoint(T_PT0 + 0,  60, 135);
    setPoint(T_PT0 + 1, 240, 135);
    setPoint(T_PT0 + 2, 420, 135);
    setCheck(T_DASH, true);
    setFloat(T_DASHLEN, 30);
    setFloat(T_DASHGAP, 16);
    setPopup(T_CAP, 1);          /* 平头 */
    renderScene(fn, 12);

    /* 13. 虚线 + 圆头端点 + 圆角，看起来是一串圆点 */
    g_defs = defaults;
    setFloat(T_COUNT, 3);
    setPoint(T_PT0 + 0,  60, 135);
    setPoint(T_PT0 + 1, 240, 135);
    setPoint(T_PT0 + 2, 420, 135);
    setCheck(T_DASH, true);
    setFloat(T_DASHLEN, 0.1);
    setFloat(T_DASHGAP, 26);
    setPopup(T_CAP, 2);          /* 圆头 */
    setFloat(T_WEIGHT, 10);
    renderScene(fn, 13);

    /* 14. 虚线 + 修剪 + 偏移：虚线沿路径爬行 */
    g_defs = defaults;
    setFloat(T_COUNT, 4);
    setPoint(T_PT0 + 0,  60, 200);
    setPoint(T_PT0 + 1, 200, 200);
    setPoint(T_PT0 + 2, 200,  70);
    setPoint(T_PT0 + 3, 420,  70);
    setCheck(T_DASH, true);
    setFloat(T_DASHLEN, 22);
    setFloat(T_DASHGAP, 12);
    setFloat(T_DASHOFF, 17);
    setCheck(T_TRIM, true);
    setFloat(T_TRIMSTART, 10);
    setFloat(T_TRIMEND, 85);
    setCheck(T_DOT, true);
    setFloat(T_DOTSIZE, 12);
    renderScene(fn, 14);

    /* ---- 写文件 ---- */
    int W = CELL_W * COLS, H = CELL_H * ROWS;
    FILE* f = fopen(outPath, "wb");
    if (!f) { printf("cannot open %s\n", outPath); return 6; }
    int hdr[2] = { W, H };
    fwrite(hdr, sizeof(int), 2, f);
    fwrite(g_montage.data(), 1, g_montage.size(), f);
    fclose(f);
    printf("wrote %s  (%dx%d)\n", outPath, W, H);

    FreeLibrary(h);
    return 0;
}
