/*
 * 生成 Windows 下 After Effects / Premiere 效果插件所需的 PiPL 资源。
 *
 * Windows PiPL 布局(与 virtualritz/after-effects 的 pipl crate 一致)：
 *   u8 1, u8 0, u32 kPIPropertiesVersion(0), u32 count
 *   每个属性: "8BIM" + key(4) + u32 0 + u32 length + content
 *   全部小端；pstring / cstring 补齐到 4 字节。
 *
 * 注意：PiPL 里的 name / catg 这里刻意只用 **ASCII**。
 *
 *   原因：PiPL 是给旧宿主(CC 2015 以前)和加载器认文件类型用的；在 AE 2024 上，
 *   界面上显示的效果名/分类完全来自 PluginDataEntryFunction 的回调参数，
 *   PiPL 里的名字不参与 UI。这一点可以用本机那个能正常工作的「长度标尺」插件证明
 *   —— 它连 PiPL 资源都没有，界面上照样显示中文。
 *
 *   而 PiPL 字符串的编码在不同 AE 版本/平台上的解释并不一致（Adobe 文档说是
 *   应用程序区域设置的多字节编码，但新版代码整体是 UTF-8 取向）。ASCII 在
 *   UTF-8 / GBK 两种解释下都合法，绝不会产生非法字节序列，所以最安全。
 *   中文名走 PluginDataEntryFunction 那边的 UTF-8 字面量。
 */
const fs = require("fs");
const path = require("path");

function u8(v) { const b = Buffer.alloc(1); b.writeUInt8(v & 0xff, 0); return b; }
function u16(v) { const b = Buffer.alloc(2); b.writeUInt16LE(v & 0xffff, 0); return b; }
function u32(v) { const b = Buffer.alloc(4); b.writeUInt32LE(v >>> 0, 0); return b; }
function fourcc(s) { return Buffer.from(s, "latin1"); }
function pad4(buf) { while (buf.length % 4) { buf = Buffer.concat([buf, Buffer.from([0])]); } return buf; }

/* 从 GBK 十六进制串造字符串 */
function gbkHex(hex) { return Buffer.from(hex.replace(/\s+/g, ""), "hex"); }
/* PiPL pstring：长度字节 + 内容，补到 4 字节 */
function pstringBytes(bytes) {
  return pad4(Buffer.concat([u8(bytes.length), bytes]));
}
function pstringAscii(s) { return pstringBytes(Buffer.from(s, "latin1")); }
/* cstring：以 0 结尾，补到 4 字节 */
function cstringAscii(s) { return pad4(Buffer.concat([Buffer.from(s, "latin1"), Buffer.from([0])])); }

function prop(key, content) {
  content = pad4(content);
  return Buffer.concat([fourcc("8BIM"), fourcc(key), u32(0), u32(content.length), content]);
}

/* PF_VERSION(vers, subvers, bugvers, stage, build) —— 与 AE_Effect.h 一致 */
function pfVersion(vers, subvers, bugvers, stage, build) {
  return ((((vers & 0x7) << 19) |
           ((subvers & 0xf) << 15) |
           ((bugvers & 0xf) << 11) |
           ((stage & 0x3) << 9) |
           (build & 0x1ff)) >>> 0);
}

/* PiPL 里只用 ASCII（见文件头说明）。中文效果名在 plugin\AE_PolyAnnotate.cpp
   的 PA_FX_NAME / PA_FX_CAT（UTF-8）里，由 PluginDataEntryFunction 交给 AE。 */
const NAME_ASCII  = "Polyline Annotation";
const CATG_ASCII  = "AE Annotation";
const MATCH_NAME  = "PAAN_PolyAnnotate";
const ENTRY_POINT = "EffectMain";

const props = [
  prop("kind", fourcc("eFKT")),                       // 效果插件
  prop("name", pstringAscii(NAME_ASCII)),             // ASCII，避免编码解释不一致
  prop("catg", pstringAscii(CATG_ASCII)),             // ASCII
  prop("8664", cstringAscii(ENTRY_POINT)),            // 入口函数名
  prop("ePVR", Buffer.concat([u16(2), u16(0)])),      // PiPL 版本 2.0
  prop("eSVR", Buffer.concat([u16(13), u16(28)])),    // 插件 API 版本 13.28
  prop("eVER", u32(pfVersion(1, 2, 0, 3 /*Release*/, 1))),
  prop("eINF", u32(0)),
  prop("eGLO", u32(0)),
  prop("eGL2", u32(0)),
  prop("eMNA", pstringAscii(MATCH_NAME)),             // 匹配名(脚本里用它)
  prop("aeFL", u32(8)),
  prop("eURL", pstringAscii(""))
];

const body = Buffer.concat([u8(1), u8(0), u32(0), u32(props.length), ...props]);
const out = path.join(__dirname, "..", "plugin", "pipl.bin");
fs.writeFileSync(out, body);
console.log("[pipl] wrote " + out + "  " + body.length + " bytes, " +
            props.length + " properties");
console.log("[pipl] name=多边形拉线标注(GBK)  category=标注工具(GBK)  matchName=" + MATCH_NAME);
