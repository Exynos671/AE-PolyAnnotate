/*
 * AE 多边形拉线标注 / Polyline Annotation —— After Effects 效果插件(.aex)
 * ---------------------------------------------------------------------------
 * 用在纯色层(或任何图层)上做视频拉线标注：
 *   · 自定义顶点数(2~16)，顶点可在合成窗口里用十字准星直接拖拽，可打关键帧
 *   · 按顶点顺序连线，支持尖角 / 圆角 / 斜角连接与平头 / 圆头 / 方头端点
 *   · 可调线条粗细、颜色；拐角可做真正的圆弧倒角(圆角程度)
 *   · 虚线样式：长度 / 间隔 / 偏移(可打关键帧，做虚线爬行动画)
 *   · 可选深色外轮廓(描边)，保证压在复杂画面上也看得清
 *   · 修剪路径：起点 / 终点 / 偏移 全部可打关键帧，方向可从头到尾或反向；
 *     另有「自动生长」一键做出线条自己画出来的动画
 *
 * 渲染方式：本插件自带一个抗锯齿矢量光栅化器。
 *   1) 顶点 -> 倒角后的中心线折线(圆弧按 2px 一段细分)
 *   2) 按修剪区间裁出可见段
 *   3) 需要虚线时，再把可见段按「长度/间隔/偏移」切成一段段
 *   4) 把线宽展开成「矩形段 + 圆盘(圆头/圆角) + 三角补角(尖角/斜角)」
 *   5) 所有图元共用一块覆盖度缓冲、逐像素取 max，最后一次性合成到图层，
 *      所以同一笔画内部的重叠不会叠出接缝
 *
 * 兼容性：同时提供 PiPL 资源与 PluginDataEntryFunction/2 两套注册入口，
 *         AE CC 2015 ~ 2025 均可加载；API 版本沿用 13.28。
 *
 * 版本：1.2.0 —— 修正修剪区间在「长度为 0」和「长度为 1」两端的错误：
 *                  1) 终点 <= 起点（例如把「终点 (%)」从 0 一路拖到 100，
 *                     中途必然经过 起点 == 终点）以前被当成整条路径，
 *                     现象是终点拖到 100 后线条变回完整未修剪的样子；
 *                     现在长度为 0 就是不画任何东西。
 *                  2) 终点 = 100 时以前会走「整条路径」捷径，把「起点 (%)」
 *                     和「偏移 (%)」一起忽略掉；现在只有起点 0 / 偏移 0
 *                     才走捷径，否则正常按区间取段并绕回。
 *                  3) 自动生长在 t <= 延迟 时长度为 0，以前会闪一下整条线，
 *                     现在从空开始平滑长到整条。
 *        1.1.0 —— 修正 PluginDataEntryFunction 里效果名/分类的编码：
 *                  必须传 UTF-8，不能传系统 ANSI(GBK)。传 GBK 会让 AE 收到
 *                  非法 UTF-8 而注册失败（现象：插件被加载但效果不出现在菜单里）
 *        1.0.0 —— 初版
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
#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif

#include <list>
#include <string>
#include <vector>
#include <algorithm>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef TRUE
#define TRUE 1
#endif
#ifndef FALSE
#define FALSE 0
#endif

#define PA_PI 3.14159265358979323846

#ifdef PA_DEBUG_TRACE
#include <stdio.h>
#define PATRACE(...) do { printf(__VA_ARGS__); fflush(stdout); } while (0)
#else
#define PATRACE(...) ((void)0)
#endif

/* 顶点数量上限。AE 效果插件的参数表在建立后无法动态增删，
   所以这里固定给出 16 个「顶点」参数，用「顶点数」控制实际生效的个数，
   多余的自动灰显。 */
#define PA_MAXPTS 16

/* ------------------------------------------------------------------ 参数表 */

enum {
    PA_INPUT = 0,            /* 隐式输入图层 */
    PA_COUNT,                /* 顶点数 */

    PA_TOPIC_PTS,            /* ┐ 顶点坐标(可折叠分组) */
    PA_PT0,                  /* │ 顶点 1 ... 顶点 16 */
    PA_TOPIC_PTS_END = PA_PT0 + PA_MAXPTS,
                             /* ┘ */

    PA_WEIGHT,               /* 线条粗细 */
    PA_COLOR,                /* 线条颜色 */
    PA_CORNER,               /* 拐角圆角程度(倒角半径,像素) */
    PA_JOIN,                 /* 拐角连接方式 */
    PA_CAP,                  /* 端点样式 */
    PA_DOT,                  /* 顶点圆点 */
    PA_DOTSIZE,              /* 圆点大小 */

    PA_TOPIC_DASH,           /* ┐ 虚线(可折叠分组) */
    PA_DASH,                 /* │ 启用虚线 */
    PA_DASHLEN,              /* │ 虚线长度 */
    PA_DASHGAP,              /* │ 虚线间隔 */
    PA_DASHOFF,              /* │ 虚线偏移 */
    PA_TOPIC_DASH_END,       /* ┘ */

    PA_HALO,                 /* 轮廓描边 */
    PA_HALOW,                /* 轮廓宽度 */
    PA_HALOCOLOR,            /* 轮廓颜色 */

    PA_TRANSPARENT,          /* 透明背景 */

    PA_TOPIC_TRIM,           /* ┐ 修剪路径(可折叠分组) */
    PA_TRIM,                 /* │ 启用修剪 */
    PA_TRIMSTART,            /* │ 起点 (%) */
    PA_TRIMEND,              /* │ 终点 (%) */
    PA_TRIMOFFSET,           /* │ 偏移 (%) */
    PA_TRIMDIR,              /* │ 修剪方向 */
    PA_TOPIC_TRIM_END,       /* ┘ */

    PA_GROW,                 /* 自动生长 */
    PA_GROWDELAY,            /* 生长延迟(秒) */
    PA_GROWDUR,              /* 生长时长(秒) */

    PA_NUM_PARAMS
};

/* ------------------------------------------------------------------- 工具 */

static inline double pa_clampd(double v, double a, double b) {
    return v < a ? a : (v > b ? b : v);
}
static inline double pa_maxd(double a, double b) { return a > b ? a : b; }
static inline double pa_mind(double a, double b) { return a < b ? a : b; }

/* UTF-8 -> 系统 ANSI(中文系统为 GBK)。
 * AE 在 Windows 上按「应用程序当前区域设置」的多字节编码解释效果名、参数名与
 * popup 选项，直接传 UTF-8 会显示成乱码；这里统一在运行时转换。
 * 转换结果放进静态池，保证指针在整个插件生命周期内有效。 */
static std::list<std::string>& pa_gbkPool() {
    static std::list<std::string> pool;
    return pool;
}

static const char* gbk(const char* utf8) {
    if (!utf8 || !*utf8) { return ""; }
    int wn = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, NULL, 0);
    if (wn <= 0) { return utf8; }
    std::vector<wchar_t> w((size_t)wn);
    if (MultiByteToWideChar(CP_UTF8, 0, utf8, -1, w.data(), wn) <= 0) { return utf8; }
    /* Adobe 文档说明：非 Unicode 字符串按应用区域设置解释，Windows 上用 CP_OEMCP */
    int an = WideCharToMultiByte(CP_OEMCP, 0, w.data(), -1, NULL, 0, NULL, NULL);
    if (an <= 0) {
        an = WideCharToMultiByte(CP_ACP, 0, w.data(), -1, NULL, 0, NULL, NULL);
        if (an <= 0) { return utf8; }
        std::string a2((size_t)an, '\0');
        WideCharToMultiByte(CP_ACP, 0, w.data(), -1, &a2[0], an, NULL, NULL);
        if (!a2.empty() && a2[a2.size() - 1] == '\0') { a2.resize(a2.size() - 1); }
        std::list<std::string>& pool2 = pa_gbkPool();
        pool2.push_back(a2);
        return pool2.back().c_str();
    }
    std::string a((size_t)an, '\0');
    WideCharToMultiByte(CP_OEMCP, 0, w.data(), -1, &a[0], an, NULL, NULL);
    if (!a.empty() && a[a.size() - 1] == '\0') { a.resize(a.size() - 1); }
    std::list<std::string>& pool = pa_gbkPool();
    pool.push_back(a);
    return pool.back().c_str();
}

/* ---- 刷新单个参数的 UI 状态(用于按条件灰显) ----------------------------
 * 通过 PF_ParamUtilsSuite3::PF_UpdateParamUI 实现；SPBasicSuite 只用到前两个
 * 方法(AcquireSuite / ReleaseSuite)，这里做最小声明，避免依赖 SPBasic.h。 */
typedef struct {
    PF_Err (*PF_UpdateParamUI)(PF_ProgPtr, PF_ParamIndex, const PF_ParamDef*);
} PA_ParamUtilsSuite3;

typedef struct PA_SPBasicSuite_Min {
    int32_t (*AcquireSuite)(const char*, int32_t, const void**);
    int32_t (*ReleaseSuite)(const char*, int32_t);
} PA_SPBasicSuite_Min;

static PF_Err pa_refreshParamUI(PF_InData* in_data, PF_ParamIndex idx,
                                const PF_ParamDef* def) {
    if (!in_data || !in_data->pica_basicP || !def) { return PF_Err_NONE; }
    PA_SPBasicSuite_Min* basic = (PA_SPBasicSuite_Min*)in_data->pica_basicP;
    const void* suiteP = NULL;
    if (basic->AcquireSuite("PF Param Utils Suite", 3, &suiteP) != 0 || !suiteP) {
        return PF_Err_NONE;
    }
    PA_ParamUtilsSuite3* pus = (PA_ParamUtilsSuite3*)suiteP;
    PF_Err e = pus->PF_UpdateParamUI(in_data->effect_ref, idx, def);
    basic->ReleaseSuite("PF Param Utils Suite", 3);
    return e;
}

static void pa_setDisabled(PF_InData* in_data, PF_ParamDef* params[],
                           PF_ParamIndex idx, bool disabled) {
    if (!params || !params[idx]) { return; }
    PF_ParamDef pd = *params[idx];
    if (disabled) { pd.ui_flags |= PF_PUI_DISABLED; }
    else { pd.ui_flags &= ~((A_u_long)PF_PUI_DISABLED); }
    pa_refreshParamUI(in_data, idx, &pd);
}

/* -------------------------------------------------------- 图层像素与混合 */

struct Img {
    char*  base;
    A_long rowbytes;
    A_long width;
    A_long height;

    PF_Pixel8* at(int x, int y) const {
        return (PF_Pixel8*)(base + (size_t)y * (size_t)rowbytes + (size_t)x * 4);
    }
};

/* 预乘 alpha 的 source-over 混合；rgb / cov 取 0..1。 */
static inline void pa_blend(PF_Pixel8* p, double r, double g, double b, double cov) {
    if (cov <= 0.0) { return; }
    if (cov > 1.0) { cov = 1.0; }
    double ia = 1.0 - cov;
    double dr = p->red / 255.0, dg = p->green / 255.0, db = p->blue / 255.0;
    double na = cov + (p->alpha / 255.0) * ia;
    double nr = r * cov + dr * ia;
    double ng = g * cov + dg * ia;
    double nb = b * cov + db * ia;
    p->red   = (A_u_char)(pa_clampd(nr, 0, 1) * 255.0 + 0.5);
    p->green = (A_u_char)(pa_clampd(ng, 0, 1) * 255.0 + 0.5);
    p->blue  = (A_u_char)(pa_clampd(nb, 0, 1) * 255.0 + 0.5);
    p->alpha = (A_u_char)(pa_clampd(na, 0, 1) * 255.0 + 0.5);
}

/* ------------------------------------------------------------ 覆盖度缓冲 */
/* 同一笔画的各段会有重叠，如果每段直接混色，抗锯齿边缘会叠出接缝。
   这里先把所有图元的覆盖率取 max 存成缓冲，最后一次合成，接缝自然消失。 */

#define PA_SS 4 /* 每像素 4x4 = 16 个超采样点 */

struct PaCov {
    std::vector<A_u_char> bits;
    int x0 = 0, y0 = 0, w = 0, h = 0;   /* 必须初始化：未使用的缓冲靠 w/h<=0 判定 */

    void mark(int x, int y, int v) {
        if (x < x0 || y < y0 || x >= x0 + w || y >= y0 + h) { return; }
        A_u_char* p = &bits[(size_t)(y - y0) * (size_t)w + (size_t)(x - x0)];
        if ((int)(*p) < v) { *p = (A_u_char)v; }
    }
};

/* 圆盘(也是圆头端点 / 圆角连接) */
static void pa_covDisc(PaCov& cv, double cx, double cy, double r) {
    if (r <= 0.0) { return; }
    int x0 = (int)floor(cx - r) - 1, x1 = (int)ceil(cx + r) + 1;
    int y0 = (int)floor(cy - r) - 1, y1 = (int)ceil(cy + r) + 1;
    if (x0 < cv.x0) x0 = cv.x0;
    if (y0 < cv.y0) y0 = cv.y0;
    if (x1 > cv.x0 + cv.w - 1) x1 = cv.x0 + cv.w - 1;
    if (y1 > cv.y0 + cv.h - 1) y1 = cv.y0 + cv.h - 1;
    double r2 = r * r;
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            int hit = 0;
            for (int sy = 0; sy < PA_SS; ++sy) {
                double py = y + (sy + 0.5) / PA_SS;
                double dy = py - cy;
                for (int sx = 0; sx < PA_SS; ++sx) {
                    double px = x + (sx + 0.5) / PA_SS;
                    double dx = px - cx;
                    if (dx * dx + dy * dy <= r2) { ++hit; }
                }
            }
            if (hit) { cv.mark(x, y, hit * 255 / (PA_SS * PA_SS)); }
        }
    }
}

/* 粗线段：以 (ax,ay)-(bx,by) 为轴、半宽 hw 的矩形；
   e0 / e1 为两端沿轴向额外延伸的长度(方头端点用 hw)。 */
static void pa_covRect(PaCov& cv, double ax, double ay, double bx, double by,
                       double hw, double e0, double e1) {
    if (hw <= 0.0) { return; }
    double dx = bx - ax, dy = by - ay;
    double len = sqrt(dx * dx + dy * dy);
    if (len < 1e-9) { return; }
    double ux = dx / len, uy = dy / len;

    double minx = pa_mind(ax, bx) - hw - 1, maxx = pa_maxd(ax, bx) + hw + 1;
    double miny = pa_mind(ay, by) - hw - 1, maxy = pa_maxd(ay, by) + hw + 1;
    if (e0 > 0) { minx -= e0; maxx += e0; miny -= e0; maxy += e0; }
    if (e1 > 0) { minx -= e1; maxx += e1; miny -= e1; maxy += e1; }

    int x0 = (int)floor(minx), x1 = (int)ceil(maxx);
    int y0 = (int)floor(miny), y1 = (int)ceil(maxy);
    if (x0 < cv.x0) x0 = cv.x0;
    if (y0 < cv.y0) y0 = cv.y0;
    if (x1 > cv.x0 + cv.w - 1) x1 = cv.x0 + cv.w - 1;
    if (y1 > cv.y0 + cv.h - 1) y1 = cv.y0 + cv.h - 1;

    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            int hit = 0;
            for (int sy = 0; sy < PA_SS; ++sy) {
                double py = y + (sy + 0.5) / PA_SS;
                for (int sx = 0; sx < PA_SS; ++sx) {
                    double px = x + (sx + 0.5) / PA_SS;
                    double rx = px - ax, ry = py - ay;
                    double t = rx * ux + ry * uy;         /* 轴向投影 */
                    if (t < -e0 || t > len + e1) { continue; }
                    double c = rx * uy - ry * ux;         /* 垂距(带符号) */
                    if (c < 0) { c = -c; }
                    if (c <= hw) { ++hit; }
                }
            }
            if (hit) { cv.mark(x, y, hit * 255 / (PA_SS * PA_SS)); }
        }
    }
}

/* 实心三角形：用于尖角(斜接)与斜角连接的补角 */
static void pa_covTri(PaCov& cv, double ax, double ay, double bx, double by,
                      double cx, double cy) {
    double minx = pa_mind(ax, pa_mind(bx, cx)) - 1, maxx = pa_maxd(ax, pa_maxd(bx, cx)) + 1;
    double miny = pa_mind(ay, pa_mind(by, cy)) - 1, maxy = pa_maxd(ay, pa_maxd(by, cy)) + 1;
    int x0 = (int)floor(minx), x1 = (int)ceil(maxx);
    int y0 = (int)floor(miny), y1 = (int)ceil(maxy);
    if (x0 < cv.x0) x0 = cv.x0;
    if (y0 < cv.y0) y0 = cv.y0;
    if (x1 > cv.x0 + cv.w - 1) x1 = cv.x0 + cv.w - 1;
    if (y1 > cv.y0 + cv.h - 1) y1 = cv.y0 + cv.h - 1;

    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            int hit = 0;
            for (int sy = 0; sy < PA_SS; ++sy) {
                double py = y + (sy + 0.5) / PA_SS;
                for (int sx = 0; sx < PA_SS; ++sx) {
                    double px = x + (sx + 0.5) / PA_SS;
                    double d1 = (px - bx) * (ay - by) - (ax - bx) * (py - by);
                    double d2 = (px - cx) * (by - cy) - (bx - cx) * (py - cy);
                    double d3 = (px - ax) * (cy - ay) - (cx - ax) * (py - ay);
                    bool neg = (d1 < 0) || (d2 < 0) || (d3 < 0);
                    bool pos = (d1 > 0) || (d2 > 0) || (d3 > 0);
                    if (!(neg && pos)) { ++hit; }
                }
            }
            if (hit) { cv.mark(x, y, hit * 255 / (PA_SS * PA_SS)); }
        }
    }
}

static void pa_composite(const Img& img, const PaCov& cv,
                         double r, double g, double b) {
    if (cv.w <= 0 || cv.h <= 0) { return; }
    for (int y = 0; y < cv.h; ++y) {
        int py = cv.y0 + y;
        if (py < 0 || py >= img.height) { continue; }
        for (int x = 0; x < cv.w; ++x) {
            int v = cv.bits[(size_t)y * (size_t)cv.w + (size_t)x];
            if (!v) { continue; }
            int px = cv.x0 + x;
            if (px < 0 || px >= img.width) { continue; }
            pa_blend(img.at(px, py), r, g, b, v / 255.0);
        }
    }
}

/* ------------------------------------------------------------- 路径构造 */

struct PaPt { double x, y; };

struct PaPath {
    std::vector<PaPt>      p;   /* 中心线折线 */
    std::vector<A_u_char>  vtx; /* 1 = 该点正好落在一个原始顶点上(用于画圆点) */
    std::vector<double>    s;   /* 累积弧长，s[0] = 0 */
};

static inline double pa_dist(const PaPt& a, const PaPt& b) {
    double dx = a.x - b.x, dy = a.y - b.y;
    return sqrt(dx * dx + dy * dy);
}
static inline PaPt pa_lerp(const PaPt& a, const PaPt& b, double t) {
    PaPt r; r.x = a.x + (b.x - a.x) * t; r.y = a.y + (b.y - a.y) * t; return r;
}

/* 把顶点 cur 处的尖角换成半径为 R 的圆弧倒角，结果追加到 out。
   prev / cur / next 是相邻的三个原始顶点。 */
static void pa_appendFillet(std::vector<PaPt>& out, std::vector<A_u_char>& vf,
                            const PaPt& prev, const PaPt& cur, const PaPt& next,
                            double R) {
    double v1x = prev.x - cur.x, v1y = prev.y - cur.y;
    double v2x = next.x - cur.x, v2y = next.y - cur.y;
    double l1 = sqrt(v1x * v1x + v1y * v1y);
    double l2 = sqrt(v2x * v2x + v2y * v2y);
    if (l1 < 1e-9 || l2 < 1e-9) { out.push_back(cur); vf.push_back(1); return; }
    v1x /= l1; v1y /= l1; v2x /= l2; v2y /= l2;

    double cosA = v1x * v2x + v1y * v2y;
    if (cosA > 1.0) cosA = 1.0;
    if (cosA < -1.0) cosA = -1.0;
    double ang = acos(cosA);                       /* 0..PI，直线时 = PI */
    if (R <= 1e-6 || ang < 1e-3 || ang > PA_PI - 1e-3) {
        out.push_back(cur); vf.push_back(1); return; /* 半径 0 / 近乎直线 / 完全折返 */
    }

    double half = ang * 0.5;
    double t = R / tan(half);                      /* 切点到顶点的距离 */
    double tmax = 0.5 * pa_mind(l1, l2);           /* 不许吃掉超过一半的邻边 */
    if (t > tmax) { t = tmax; }
    if (t < 1e-6) { out.push_back(cur); vf.push_back(1); return; }
    double Reff = t * tan(half);                   /* 被邻边长度限制后的实际半径 */

    PaPt T1, T2;
    T1.x = cur.x + v1x * t; T1.y = cur.y + v1y * t;
    T2.x = cur.x + v2x * t; T2.y = cur.y + v2y * t;

    double bx = v1x + v2x, by = v1y + v2y;
    double bl = sqrt(bx * bx + by * by);
    if (bl < 1e-9) { out.push_back(cur); vf.push_back(1); return; }
    bx /= bl; by /= bl;
    double d = Reff / sin(half);                   /* 圆心到顶点的距离 */
    PaPt C; C.x = cur.x + bx * d; C.y = cur.y + by * d;

    double a0 = atan2(T1.y - C.y, T1.x - C.x);
    double a1 = atan2(T2.y - C.y, T2.x - C.x);
    double da = a1 - a0;
    while (da >  PA_PI) { da -= 2.0 * PA_PI; }
    while (da < -PA_PI) { da += 2.0 * PA_PI; }

    double arcLen = fabs(da) * Reff;
    int k = (int)ceil(arcLen / 2.0);               /* 约 2 像素一段 */
    if (k < 2) { k = 2; }
    if (k > 512) { k = 512; }

    out.push_back(T1); vf.push_back(0);
    for (int i = 1; i < k; ++i) {
        double a = a0 + da * (double)i / (double)k;
        PaPt q; q.x = C.x + cos(a) * Reff; q.y = C.y + sin(a) * Reff;
        out.push_back(q); vf.push_back(0);
    }
    out.push_back(T2); vf.push_back(0);
}

static void pa_buildPath(const std::vector<PaPt>& v, double R, PaPath& path) {
    path.p.clear(); path.vtx.clear(); path.s.clear();
    size_t n = v.size();
    if (n < 2) { return; }

    path.p.push_back(v[0]);          path.vtx.push_back(1);
    for (size_t i = 1; i + 1 < n; ++i) {
        pa_appendFillet(path.p, path.vtx, v[i - 1], v[i], v[i + 1], R);
    }
    path.p.push_back(v[n - 1]);      path.vtx.push_back(1);

    /* 去重(合并标记) */
    std::vector<PaPt>     rp;
    std::vector<A_u_char> rv;
    for (size_t i = 0; i < path.p.size(); ++i) {
        if (!rp.empty() && pa_dist(rp.back(), path.p[i]) < 1e-9) {
            if (path.vtx[i]) { rv.back() = 1; }
            continue;
        }
        rp.push_back(path.p[i]);
        rv.push_back(path.vtx[i]);
    }
    path.p.swap(rp);
    path.vtx.swap(rv);

    path.s.assign(path.p.size(), 0.0);
    for (size_t i = 1; i < path.p.size(); ++i) {
        path.s[i] = path.s[i - 1] + pa_dist(path.p[i - 1], path.p[i]);
    }
}

/* 按弧长区间 [a,b] 裁出子路径 */
static void pa_extract(const PaPath& src, double a, double b, PaPath& out) {
    out.p.clear(); out.vtx.clear(); out.s.clear();
    if (src.p.size() < 2) { return; }
    double L = src.s.back();
    if (a < 0) a = 0;
    if (b > L) b = L;
    if (b - a < 1e-9) { return; }

    size_t i = 0;
    while (i + 1 < src.s.size() && src.s[i + 1] < a) { ++i; }
    if (i + 1 >= src.s.size()) { return; }
    double seg = src.s[i + 1] - src.s[i];
    double t0 = (seg > 1e-12) ? (a - src.s[i]) / seg : 0.0;
    out.p.push_back(pa_lerp(src.p[i], src.p[i + 1], t0));
    out.vtx.push_back(((t0 < 1e-9 && src.vtx[i]) ||
                       (t0 > 1.0 - 1e-9 && src.vtx[i + 1])) ? 1 : 0);

    size_t j = i + 1;
    for (; j < src.p.size(); ++j) {
        if (src.s[j] >= b) { break; }
        if (src.s[j] > a + 1e-9) {
            out.p.push_back(src.p[j]);
            out.vtx.push_back(src.vtx[j]);
        }
    }
    if (j < src.p.size()) {
        double seg2 = src.s[j] - src.s[j - 1];
        double t1 = (seg2 > 1e-12) ? (b - src.s[j - 1]) / seg2 : 0.0;
        out.p.push_back(pa_lerp(src.p[j - 1], src.p[j], t1));
        out.vtx.push_back((t1 > 1.0 - 1e-9 && src.vtx[j]) ? 1 : 0);
    }

    out.s.assign(out.p.size(), 0.0);
    for (size_t k = 1; k < out.p.size(); ++k) {
        out.s[k] = out.s[k - 1] + pa_dist(out.p[k - 1], out.p[k]);
    }
}

/* --------------------------------------------------------------- 描边 */

/* join: 0=尖角(斜接) 1=圆角 2=斜角   cap: 0=平头 1=圆头 2=方头
   把一条折线画进「已经分配好缓冲」的覆盖度缓冲里。 */
static void pa_strokeOne(PaCov& cv, const PaPath& q, double halfW, int join, int cap) {
    size_t m = q.p.size();
    if (m < 1 || halfW <= 0.0) { return; }

    double capExt = (cap == 2) ? halfW : 0.0;

    for (size_t i = 0; i + 1 < m; ++i) {
        double e0 = (i == 0) ? capExt : 0.0;
        double e1 = (i + 2 == m) ? capExt : 0.0;
        pa_covRect(cv, q.p[i].x, q.p[i].y, q.p[i + 1].x, q.p[i + 1].y,
                   halfW, e0, e1);
    }
    if (m == 1) {
        pa_covDisc(cv, q.p[0].x, q.p[0].y, halfW);
    }

    if (cap == 1) {
        pa_covDisc(cv, q.p[0].x, q.p[0].y, halfW);
        pa_covDisc(cv, q.p[m - 1].x, q.p[m - 1].y, halfW);
    }

    /* 内部顶点的连接 */
    for (size_t i = 1; i + 1 < m; ++i) {
        const PaPt& P = q.p[i];
        const PaPt& A0 = q.p[i - 1];
        const PaPt& B0 = q.p[i + 1];
        double d1x = P.x - A0.x, d1y = P.y - A0.y;
        double d2x = B0.x - P.x, d2y = B0.y - P.y;
        double l1 = sqrt(d1x * d1x + d1y * d1y);
        double l2 = sqrt(d2x * d2x + d2y * d2y);
        if (l1 < 1e-9 || l2 < 1e-9) { continue; }
        d1x /= l1; d1y /= l1; d2x /= l2; d2y /= l2;

        if (join == 1) { pa_covDisc(cv, P.x, P.y, halfW); continue; }

        double cross = d1x * d2y - d1y * d2x;
        if (fabs(cross) < 1e-9) { continue; }   /* 共线，无需补角 */

        /* 左法线 L(d) = (-dy, dx)；左转(cross>0)时外侧在右 */
        double n1x, n1y, n2x, n2y;
        if (cross > 0) {
            n1x =  d1y; n1y = -d1x;
            n2x =  d2y; n2y = -d2x;
        } else {
            n1x = -d1y; n1y =  d1x;
            n2x = -d2y; n2y =  d2x;
        }
        PaPt A; A.x = P.x + n1x * halfW; A.y = P.y + n1y * halfW;
        PaPt B; B.x = P.x + n2x * halfW; B.y = P.y + n2y * halfW;

        double mx = n1x + n2x, my = n1y + n2y;
        double ml = sqrt(mx * mx + my * my);
        if (ml < 1e-9) { pa_covTri(cv, A.x, A.y, P.x, P.y, B.x, B.y); continue; }
        mx /= ml; my /= ml;
        double cosHalf = mx * n1x + my * n1y;  /* = cos(半转角) */
        if (cosHalf < 1e-6) { pa_covTri(cv, A.x, A.y, P.x, P.y, B.x, B.y); continue; }
        double miterScale = 1.0 / cosHalf;
        if (join == 2 || miterScale > 4.0) {   /* 斜角，或斜接超过限制 */
            pa_covTri(cv, A.x, A.y, P.x, P.y, B.x, B.y);
        } else {
            PaPt T; T.x = P.x + mx * halfW * miterScale;
                    T.y = P.y + my * halfW * miterScale;
            pa_covTri(cv, A.x, A.y, T.x, T.y, B.x, B.y);
        }
    }
}

/* 把若干条路径(修剪后的可见段 / 一段段虚线)和一组圆点一次性画进同一块覆盖度缓冲。
   共用缓冲、最后一次合成，所以重叠处不会叠出接缝。 */
static void pa_buildStroke(const Img& img,
                           const std::vector<PaPath>& paths,
                           const std::vector<PaPt>& dots,
                           double halfW, int join, int cap, double dotR,
                           PaCov& cv) {
    cv.bits.clear(); cv.x0 = 0; cv.y0 = 0; cv.w = 0; cv.h = 0;

    bool any = false;
    double minx = 0, maxx = 0, miny = 0, maxy = 0;
    for (size_t k = 0; k < paths.size(); ++k) {
        const PaPath& q = paths[k];
        for (size_t i = 0; i < q.p.size(); ++i) {
            if (!any) { minx = maxx = q.p[i].x; miny = maxy = q.p[i].y; any = true; }
            else {
                minx = pa_mind(minx, q.p[i].x); maxx = pa_maxd(maxx, q.p[i].x);
                miny = pa_mind(miny, q.p[i].y); maxy = pa_maxd(maxy, q.p[i].y);
            }
        }
    }
    for (size_t i = 0; i < dots.size(); ++i) {
        if (!any) { minx = maxx = dots[i].x; miny = maxy = dots[i].y; any = true; }
        else {
            minx = pa_mind(minx, dots[i].x); maxx = pa_maxd(maxx, dots[i].x);
            miny = pa_mind(miny, dots[i].y); maxy = pa_maxd(maxy, dots[i].y);
        }
    }
    if (!any || halfW <= 0.0) { return; }

    /* 尖角补角会伸出 halfW * miterScale(限 4 倍)，外扩要留够 */
    double pad = halfW * ((join == 0) ? 4.5 : 1.5) + 3.0;
    if (dotR + 2.0 > pad) { pad = dotR + 2.0; }

    int x0 = (int)floor(minx - pad), x1 = (int)ceil(maxx + pad);
    int y0 = (int)floor(miny - pad), y1 = (int)ceil(maxy + pad);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > img.width - 1) x1 = (int)img.width - 1;
    if (y1 > img.height - 1) y1 = (int)img.height - 1;
    if (x1 < x0 || y1 < y0) { return; }

    cv.x0 = x0; cv.y0 = y0; cv.w = x1 - x0 + 1; cv.h = y1 - y0 + 1;
    cv.bits.assign((size_t)cv.w * (size_t)cv.h, 0);

    for (size_t k = 0; k < paths.size(); ++k) {
        pa_strokeOne(cv, paths[k], halfW, join, cap);
    }
    if (dotR > 0.0) {
        for (size_t i = 0; i < dots.size(); ++i) {
            pa_covDisc(cv, dots[i].x, dots[i].y, dotR);
        }
    }
}

/* 把一条路径按「虚线长度 / 间隔 / 偏移」切成若干段。
   实线区间为 s ∈ [k*P - off, k*P - off + dashLen]，P = 长度 + 间隔。 */
static void pa_dashSplit(const PaPath& src, double dashLen, double gap, double offset,
                         std::vector<PaPath>& out) {
    if (src.p.size() < 2) { return; }
    double L = src.s.back();
    if (L <= 1e-6) { return; }
    double P = dashLen + gap;
    if (dashLen <= 0.01 || P <= 0.01) { out.push_back(src); return; }

    double off = offset - floor(offset / P) * P;   /* 归一化到 [0, P) */
    for (double s0 = -off; s0 < L; s0 += P) {
        double a = s0, b = s0 + dashLen;
        if (b <= 0.0) { continue; }
        if (a < 0.0) { a = 0.0; }
        if (b > L) { b = L; }
        if (b - a < 0.05) { continue; }
        PaPath q;
        pa_extract(src, a, b, q);
        if (q.p.size() >= 2) { out.push_back(q); }
    }
}

/* --------------------------------------------------------------- 消息处理 */

static PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    (void)in_data; (void)params; (void)output;
    out_data->my_version = PF_VERSION(1, 2, 0, PF_Stage_RELEASE, 1);
    /* 让 AE 在参数变化后回调 UPDATE_PARAMS_UI，用于按条件灰显 */
    out_data->out_flags = PF_OutFlag_SEND_UPDATE_PARAMS_UI;
    out_data->out_flags2 = 0;
    return PF_Err_NONE;
}

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    (void)params; (void)output;
    PF_ParamDef def;

    /* ---- 顶点数 -------------------------------------------------------- */
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDER(gbk("顶点数"), 2, PA_MAXPTS, 2, PA_MAXPTS, 0, 3, 0, 0, FALSE, PA_COUNT);

    /* ---- 顶点坐标(可折叠分组) ------------------------------------------ */
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC(gbk("顶点坐标"), PA_TOPIC_PTS);

    for (int i = 0; i < PA_MAXPTS; ++i) {
        char name[32];
        snprintf(name, sizeof(name), "顶点 %d", i + 1);
        int dx = 620 + i * 150;
        int dy = 820 - i * 130;
        if (dy < 60) { dy = 60; }
        AEFX_CLR_STRUCT(def);
        PF_ADD_POINT(gbk(name), dx, dy, FALSE, PA_PT0 + i);
    }

    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PA_TOPIC_PTS_END);

    /* ---- 线条外观 ------------------------------------------------------ */
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDER(gbk("线条粗细"), 0.1, 500, 0.5, 200, 0, 8, 2, 0, FALSE, PA_WEIGHT);

    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR(gbk("线条颜色"), 255, 45, 45, PA_COLOR);

    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDER(gbk("拐角圆角程度"), 0, 1000, 0, 300, 0, 0, 1, 0, FALSE, PA_CORNER);

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP(gbk("拐角连接方式"), 3, 1, gbk("尖角|圆角|斜角"), PA_JOIN);

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP(gbk("端点样式"), 3, 2, gbk("平头|圆头|方头"), PA_CAP);

    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOX(gbk("顶点圆点"), "", FALSE, 0, PA_DOT);

    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDER(gbk("圆点大小"), 0, 500, 0, 100, 0, 16, 1, 0, FALSE, PA_DOTSIZE);

    /* ---- 虚线 ---------------------------------------------------------- */
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC(gbk("虚线"), PA_TOPIC_DASH);

    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOX(gbk("启用虚线"), "", FALSE, 0, PA_DASH);

    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDER(gbk("虚线长度"), 0.1, 5000, 1, 300, 0, 24, 1, 0, FALSE, PA_DASHLEN);

    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDER(gbk("虚线间隔"), 0, 5000, 0, 300, 0, 14, 1, 0, FALSE, PA_DASHGAP);

    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDER(gbk("虚线偏移"), -5000, 5000, -300, 300, 0, 0, 1, 0, FALSE, PA_DASHOFF);

    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PA_TOPIC_DASH_END);

    /* ---- 外轮廓(压在复杂画面上更清楚) ---------------------------------- */
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOX(gbk("轮廓描边"), "", TRUE, 0, PA_HALO);

    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDER(gbk("轮廓宽度"), 0, 200, 0, 60, 0, 4, 1, 0, FALSE, PA_HALOW);

    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR(gbk("轮廓颜色"), 0, 0, 0, PA_HALOCOLOR);

    /* ---- 背景 ---------------------------------------------------------- */
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOX(gbk("透明背景"), "", TRUE, 0, PA_TRANSPARENT);

    /* ---- 修剪路径 ------------------------------------------------------ */
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC(gbk("修剪路径"), PA_TOPIC_TRIM);

    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOX(gbk("启用修剪"), "", FALSE, 0, PA_TRIM);

    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDER(gbk("起点 (%)"), 0, 100, 0, 100, 0, 0, 1, 0, FALSE, PA_TRIMSTART);

    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDER(gbk("终点 (%)"), 0, 100, 0, 100, 0, 100, 1, 0, FALSE, PA_TRIMEND);

    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDER(gbk("偏移 (%)"), -100, 100, -100, 100, 0, 0, 1, 0, FALSE, PA_TRIMOFFSET);

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP(gbk("修剪方向"), 2, 1, gbk("从头到尾|从尾到头"), PA_TRIMDIR);

    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PA_TOPIC_TRIM_END);

    /* ---- 自动生长 ------------------------------------------------------ */
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOX(gbk("自动生长"), "", FALSE, 0, PA_GROW);

    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDER(gbk("生长延迟 (秒)"), 0, 3600, 0, 30, 0, 0, 2, 0, FALSE, PA_GROWDELAY);

    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDER(gbk("生长时长 (秒)"), 0, 3600, 0, 30, 0, 1.5, 2, 0, FALSE, PA_GROWDUR);

    out_data->num_params = PA_NUM_PARAMS;
    (void)in_data;
    return PF_Err_NONE;
}

/* ----------------------------------------------------------------- 渲染 */

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data,
                     PF_ParamDef* params[], PF_LayerDef* output) {
    (void)out_data;
    PATRACE("[render] enter\n");
    PF_LayerDef* input = &params[PA_INPUT]->u.ld;

    /* ---- 背景：清空成全透明，或直接沿用输入图层 ------------------------ */
    if (params[PA_TRANSPARENT]->u.bd.value) {
        memset(output->data, 0, (size_t)output->rowbytes * (size_t)output->height);
    } else {
        A_long copyBytes = output->width * 4;
        for (A_long y = 0; y < output->height; ++y) {
            memcpy((char*)output->data + (size_t)y * output->rowbytes,
                   (char*)input->data + (size_t)y * input->rowbytes,
                   (size_t)copyBytes);
        }
    }

    Img img;
    img.base = (char*)output->data;
    img.rowbytes = output->rowbytes;
    img.width = output->width;
    img.height = output->height;

    /* ---- 取参数 -------------------------------------------------------- */
    int count = (int)floor(params[PA_COUNT]->u.fs_d.value + 0.5);
    if (count < 2) { count = 2; }
    if (count > PA_MAXPTS) { count = PA_MAXPTS; }

    double ox = (double)output->origin_x;
    double oy = (double)output->origin_y;

    std::vector<PaPt> verts;
    verts.reserve((size_t)count);
    for (int i = 0; i < count; ++i) {
        PaPt p;
        p.x = params[PA_PT0 + i]->u.td.x_value / 65536.0 - ox;
        p.y = params[PA_PT0 + i]->u.td.y_value / 65536.0 - oy;
        verts.push_back(p);
    }

    /* 修剪方向：从尾到头 => 直接把顶点顺序倒过来，
       这样「起点/终点/偏移/生长」全都跟着反向，语义最简单。 */
    bool reverse = (params[PA_TRIMDIR]->u.pd.value == 2);
    if (reverse) { std::reverse(verts.begin(), verts.end()); }

    double weight   = params[PA_WEIGHT]->u.fs_d.value;
    if (weight < 0.1) { weight = 0.1; }
    double halfW    = weight * 0.5;
    double cornerR  = params[PA_CORNER]->u.fs_d.value;
    if (cornerR < 0) { cornerR = 0; }
    int join = (int)params[PA_JOIN]->u.pd.value - 1;
    if (join < 0 || join > 2) { join = 0; }
    int cap = (int)params[PA_CAP]->u.pd.value - 1;
    if (cap < 0 || cap > 2) { cap = 1; }

    double lcR = params[PA_COLOR]->u.cd.value.red   / 255.0;
    double lcG = params[PA_COLOR]->u.cd.value.green / 255.0;
    double lcB = params[PA_COLOR]->u.cd.value.blue  / 255.0;

    bool   haloOn = params[PA_HALO]->u.bd.value != 0;
    double haloW  = params[PA_HALOW]->u.fs_d.value;
    if (haloW < 0) { haloW = 0; }
    double hcR = params[PA_HALOCOLOR]->u.cd.value.red   / 255.0;
    double hcG = params[PA_HALOCOLOR]->u.cd.value.green / 255.0;
    double hcB = params[PA_HALOCOLOR]->u.cd.value.blue  / 255.0;

    bool   dotsOn = params[PA_DOT]->u.bd.value != 0;
    double dotR   = params[PA_DOTSIZE]->u.fs_d.value * 0.5;
    if (dotR < 0) { dotR = 0; }

    /* ---- 中心线 -------------------------------------------------------- */
    PATRACE("[render] verts=%d weight=%.2f corner=%.2f join=%d cap=%d halo=%d/%.2f dots=%d/%.2f\n",
            count, weight, cornerR, join, cap, (int)haloOn, haloW, (int)dotsOn, dotR);
    PaPath center;
    pa_buildPath(verts, cornerR, center);
    if (center.p.size() < 2) { return PF_Err_NONE; }
    double L = center.s.back();
    PATRACE("[render] centerline pts=%d len=%.2f\n", (int)center.p.size(), L);

    /* ---- 修剪区间 ------------------------------------------------------ */
    bool trimOn = params[PA_TRIM]->u.bd.value != 0;
    bool growOn = params[PA_GROW]->u.bd.value != 0;

    double S = params[PA_TRIMSTART]->u.fs_d.value / 100.0;
    double E = params[PA_TRIMEND]->u.fs_d.value / 100.0;
    double O = params[PA_TRIMOFFSET]->u.fs_d.value / 100.0;

    if (growOn) {
        double now   = in_data->current_time / (double)in_data->time_scale;
        double delay = params[PA_GROWDELAY]->u.fs_d.value;
        double dur   = params[PA_GROWDUR]->u.fs_d.value;
        double t;
        if (dur <= 1e-4) { t = (now >= delay) ? 1.0 : 0.0; }
        else { t = (now - delay) / dur; }
        t = pa_clampd(t, 0.0, 1.0);
        t = t * t * (3.0 - 2.0 * t);       /* 平滑起停 */
        S = 0.0;
        E = t;
        O = 0.0;
    } else if (!trimOn) {
        S = 0.0; E = 1.0; O = 0.0;
    }

    S = pa_clampd(S, 0.0, 1.0);
    E = pa_clampd(E, 0.0, 1.0);

    /* 可见长度 = 终点 - 起点。终点 <= 起点 就是长度为 0，也就是什么都不画。
     *
     * 长度为 0 绝不能当成「整条路径」：把「终点 (%)」从 0 一路拖到 100 时
     * 中间必然经过 起点 == 终点，早期版本在这里写的是
     *     if (segLen <= 0.0) { segLen += 1.0; }
     * 于是终点一拖到 100 整条线又变回未修剪的状态，看起来像
     * 「进度条拖满就复原」。自动生长在 t <= 延迟 时同样是 0 长度，
     * 也会先闪一下整条线再缩回去。 */
    double segLen = E - S;
    if (segLen < 0.0) { segLen = 0.0; }

    if (!trimOn && !growOn) {
        /* 没开修剪也没开自动生长：整条路径原样画出来 */
        segLen = 1.0;
        S = 0.0;
        O = 0.0;
    }

    /* 只有真的覆盖整条路径才能走「整条路径」的捷径。偏移不为 0 时
       可见区间要沿路径平移并绕回，不能用捷径，否则偏移会被悄悄忽略。 */
    bool fullPath = (segLen >= 1.0 - 1e-9) && (fabs(O) < 1e-9);

    double a01 = S + O;
    a01 = a01 - floor(a01);                 /* 归一化到 [0,1) */
    double b01 = a01 + segLen;

    std::vector<PaPath> pieces;
    PATRACE("[render] trim: S=%.3f E=%.3f O=%.3f segLen=%.3f full=%d\n",
            S, E, O, segLen, (int)fullPath);
    if (fullPath) {
        pieces.resize(1);
        pieces[0] = center;
    } else if (segLen <= 1e-9) {
        /* 空区间：终点 <= 起点，什么都不画 */
    } else if (b01 <= 1.0 + 1e-9) {
        PaPath q;
        pa_extract(center, a01 * L, pa_mind(b01, 1.0) * L, q);
        if (q.p.size() >= 2) { pieces.push_back(q); }
    } else {
        PaPath q1, q2;
        pa_extract(center, a01 * L, L, q1);
        pa_extract(center, 0.0, (b01 - 1.0) * L, q2);
        if (q1.p.size() >= 2) { pieces.push_back(q1); }
        if (q2.p.size() >= 2) { pieces.push_back(q2); }
    }

    /* ---- 顶点圆点：按「修剪后」的顶点算，虚线不应该让圆点消失 ---------- */
    std::vector<PaPt> dotPts;
    if (dotsOn && dotR > 0.0) {
        for (size_t i = 0; i < pieces.size(); ++i) {
            const PaPath& q = pieces[i];
            for (size_t k = 0; k < q.p.size(); ++k) {
                if (q.vtx[k]) { dotPts.push_back(q.p[k]); }
            }
        }
    }

    /* ---- 虚线：把可见段再切成一段段，作为真正要描边的路径 -------------- */
    bool dashOn = params[PA_DASH]->u.bd.value != 0;
    double dashLen = params[PA_DASHLEN]->u.fs_d.value;
    double dashGap = params[PA_DASHGAP]->u.fs_d.value;
    double dashOff = params[PA_DASHOFF]->u.fs_d.value;
    if (dashGap < 0) { dashGap = 0; }

    std::vector<PaPath> strokePaths;
    if (dashOn && dashLen > 0.01 && (dashLen + dashGap) > 0.01) {
        for (size_t i = 0; i < pieces.size(); ++i) {
            pa_dashSplit(pieces[i], dashLen, dashGap, dashOff, strokePaths);
        }
    } else {
        strokePaths = pieces;
    }

    /* ---- 先画轮廓，再画主线 -------------------------------------------- */
    PATRACE("[render] pieces=%d strokePaths=%d dots=%d dash=%d\n",
            (int)pieces.size(), (int)strokePaths.size(), (int)dotPts.size(), (int)dashOn);

    if (haloOn && haloW > 0.0) {
        PaCov cvHalo;
        pa_buildStroke(img, strokePaths, dotPts, halfW + haloW, join, cap,
                       dotPts.empty() ? 0.0 : dotR + haloW, cvHalo);
        PATRACE("[render] halo cov %dx%d at %d,%d\n", cvHalo.w, cvHalo.h, cvHalo.x0, cvHalo.y0);
        pa_composite(img, cvHalo, hcR, hcG, hcB);
    }
    PATRACE("[render] halo done\n");

    PaCov cvMain;
    pa_buildStroke(img, strokePaths, dotPts, halfW, join, cap, dotR, cvMain);
    PATRACE("[render] main cov %dx%d at %d,%d\n", cvMain.w, cvMain.h, cvMain.x0, cvMain.y0);
    pa_composite(img, cvMain, lcR, lcG, lcB);
    PATRACE("[render] done\n");

    return PF_Err_NONE;
}

/* 按当前参数把不该编辑的项灰显，界面随「顶点数 / 各种开关」即时变化。 */
static PF_Err UpdateParamsUI(PF_InData* in_data, PF_OutData* out_data,
                             PF_ParamDef* params[], PF_LayerDef* output) {
    (void)out_data; (void)output;

    int count = (int)floor(params[PA_COUNT]->u.fs_d.value + 0.5);
    if (count < 2) { count = 2; }
    if (count > PA_MAXPTS) { count = PA_MAXPTS; }
    for (int i = 0; i < PA_MAXPTS; ++i) {
        pa_setDisabled(in_data, params, (PF_ParamIndex)(PA_PT0 + i), i >= count);
    }

    bool dotsOn = params[PA_DOT]->u.bd.value != 0;
    pa_setDisabled(in_data, params, PA_DOTSIZE, !dotsOn);

    bool dashOn = params[PA_DASH]->u.bd.value != 0;
    pa_setDisabled(in_data, params, PA_DASHLEN, !dashOn);
    pa_setDisabled(in_data, params, PA_DASHGAP, !dashOn);
    pa_setDisabled(in_data, params, PA_DASHOFF, !dashOn);

    bool haloOn = params[PA_HALO]->u.bd.value != 0;
    pa_setDisabled(in_data, params, PA_HALOW, !haloOn);
    pa_setDisabled(in_data, params, PA_HALOCOLOR, !haloOn);

    bool trimOn = params[PA_TRIM]->u.bd.value != 0;
    bool growOn = params[PA_GROW]->u.bd.value != 0;
    bool trimUI = trimOn || growOn;
    pa_setDisabled(in_data, params, PA_TRIMSTART, !trimUI || growOn);
    pa_setDisabled(in_data, params, PA_TRIMEND,   !trimUI || growOn);
    pa_setDisabled(in_data, params, PA_TRIMOFFSET, !trimUI || growOn);
    pa_setDisabled(in_data, params, PA_TRIMDIR, false);

    pa_setDisabled(in_data, params, PA_GROWDELAY, !growOn);
    pa_setDisabled(in_data, params, PA_GROWDUR,   !growOn);

    return PF_Err_NONE;
}

/* ------------------------------------------------------------ 入口与注册 */

#ifdef MSWindows
#define PA_EXPORT __declspec(dllexport)
#else
#define PA_EXPORT __attribute__((visibility("default")))
#endif

/* ---- 效果名 / 分类：必须是 UTF-8，不是系统 ANSI！ --------------------------
 * PF_PluginDataCB 的 inNamePtr / inCategoryPtr 按 **UTF-8** 解释。
 * 这一点在本机用可正常工作的「长度标尺」插件验证过：它连 PiPL 资源都没有
 * （build 时只编了对话框资源），AE 界面上的中文完全来自 PluginDataEntryFunction，
 * 而那里传的正是 UTF-8 字节。
 *
 * 传 GBK 的话，那些高位字节对 AE 来说是非法的 UTF-8 序列，名字转换会失败，
 * 结果就是「插件文件被加载、但效果不出现在效果菜单里」。
 *
 * 注意与参数名区分开：参数名(PF_ADD_*)是**系统 ANSI 编码**，仍然要用 gbk()。
 * 这里用 \x 转义写死，免得受源码文件编码影响。 */
#define PA_FX_NAME "\xE5\xA4\x9A\xE8\xBE\xB9\xE5\xBD\xA2\xE6\x8B\x89\xE7\xBA\xBF\xE6\xA0\x87\xE6\xB3\xA8" /* 多边形拉线标注 */
#define PA_FX_CAT  "\xE6\xA0\x87\xE6\xB3\xA8\xE5\xB7\xA5\xE5\x85\xB7"                                     /* 标注工具 */

extern "C" PA_EXPORT PF_Err EffectMain(PF_Cmd inCmd,
                                       PF_InData* in_data,
                                       PF_OutData* out_data,
                                       PF_ParamDef* params[],
                                       PF_LayerDef* output,
                                       void* extra) {
    (void)extra;
    switch (inCmd) {
        case PF_Cmd_GLOBAL_SETUP:        return GlobalSetup(in_data, out_data, params, output);
        case PF_Cmd_PARAMS_SETUP:        return ParamsSetup(in_data, out_data, params, output);
        case PF_Cmd_RENDER:              return Render(in_data, out_data, params, output);
        case PF_Cmd_UPDATE_PARAMS_UI:    return UpdateParamsUI(in_data, out_data, params, output);
        default:                         return PF_Err_NONE;
    }
}

#define PA_KIND_EFKT 0x65464B54L /* 'eFKT' */

extern "C" PA_EXPORT A_Err PluginDataEntryFunction(
    PF_PluginDataPtr inPtr,
    PF_PluginDataCB inPluginDataCallBackPtr,
    struct SPBasicSuite* inSPBasicSuitePtr,
    const char* inHostName,
    const char* inHostVersion) {
    (void)inSPBasicSuitePtr; (void)inHostName; (void)inHostVersion;
    return inPluginDataCallBackPtr(
        inPtr,
        (const A_u_char*)PA_FX_NAME,
        (const A_u_char*)"PAAN_PolyAnnotate",
        (const A_u_char*)PA_FX_CAT,
        (const A_u_char*)"EffectMain",
        (A_long)PA_KIND_EFKT,
        (A_long)PF_AE_PLUG_IN_VERSION,
        (A_long)PF_AE_PLUG_IN_SUBVERS,
        (A_long)8);
}

extern "C" PA_EXPORT A_Err PluginDataEntryFunction2(
    PF_PluginDataPtr inPtr,
    PF_PluginDataCB2 inPluginDataCallBackPtr,
    struct SPBasicSuite* inSPBasicSuitePtr,
    const char* inHostName,
    const char* inHostVersion) {
    (void)inSPBasicSuitePtr; (void)inHostName; (void)inHostVersion;
    return inPluginDataCallBackPtr(
        inPtr,
        (const A_u_char*)PA_FX_NAME,
        (const A_u_char*)"PAAN_PolyAnnotate",
        (const A_u_char*)PA_FX_CAT,
        (const A_u_char*)"EffectMain",
        (A_long)PA_KIND_EFKT,
        (A_long)PF_AE_PLUG_IN_VERSION,
        (A_long)PF_AE_PLUG_IN_SUBVERS,
        (A_long)8,
        (const A_u_char*)"");
}

BOOL WINAPI DllMain(HINSTANCE hInst, DWORD ul_reason_for_call, LPVOID lpReserved) {
    (void)hInst; (void)lpReserved;
    (void)ul_reason_for_call;
    return TRUE;
}
