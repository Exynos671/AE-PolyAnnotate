/*
 * 检查 .aex 的 PE 资源目录，确认 PiPL 资源是否正确嵌入，
 * 并把 PiPL 里的属性（效果名 / 分类 / 匹配名）解出来。
 *
 * 用法: node tools/inspect_aex.js build\PolyAnnotate.aex
 */
const fs = require("fs");
const path = require("path");

const file = process.argv[2] || path.join(__dirname, "..", "build", "PolyAnnotate.aex");
const buf = fs.readFileSync(file);

function u16(o) { return buf.readUInt16LE(o); }
function u32(o) { return buf.readUInt32LE(o); }

/* ---- 定位 PE 头与节表 ---------------------------------------------------- */
const peOff = u32(0x3c);
if (buf.toString("latin1", peOff, peOff + 4) !== "PE\u0000\u0000") {
    throw new Error("not a PE file");
}
const numSections = u16(peOff + 6);
const optSize = u16(peOff + 20);
const optOff = peOff + 24;
const magic = u16(optOff);
const is64 = magic === 0x20b;
const ddOff = optOff + (is64 ? 112 : 96);
const resRva = u32(ddOff + 2 * 8);
const resSize = u32(ddOff + 2 * 8 + 4);

const sections = [];
for (let i = 0; i < numSections; i++) {
    const s = peOff + 24 + optSize + i * 40;
    sections.push({
        name: buf.toString("latin1", s, s + 8).replace(/\0+$/, ""),
        vaddr: u32(s + 12),
        vsize: u32(s + 8),
        rawPtr: u32(s + 20),
        rawSize: u32(s + 16)
    });
}
function rvaToOff(rva) {
    for (const s of sections) {
        if (rva >= s.vaddr && rva < s.vaddr + Math.max(s.vsize, s.rawSize)) {
            return s.rawPtr + (rva - s.vaddr);
        }
    }
    return -1;
}

console.log("文件      : " + file);
console.log("PE 格式   : " + (is64 ? "PE32+ (64-bit)" : "PE32 (32-bit)"));
console.log("资源目录  : RVA 0x" + resRva.toString(16) + "  size " + resSize);
console.log("节        : " + sections.map(s => s.name).join(", "));
console.log("");

/* ---- 导出表（AE 靠它找 EffectMain / PluginDataEntryFunction） ------------ */
const expRva = u32(ddOff + 0 * 8);
const expSize = u32(ddOff + 0 * 8 + 4);
console.log("=== 导出表 ===");
if (!expRva) {
    console.log("  !! 没有导出表 —— AE 找不到入口函数");
} else {
    const e = rvaToOff(expRva);
    const numNames = u32(e + 24);
    const namesRva = u32(e + 32);
    const ordRva = u32(e + 36);
    console.log("  导出函数名数量: " + numNames);
    const names = [];
    for (let i = 0; i < numNames; i++) {
        const no = rvaToOff(namesRva) + i * 4;
        const so = rvaToOff(u32(no));
        let s = "";
        for (let k = so; buf[k] !== 0; k++) s += String.fromCharCode(buf[k]);
        names.push(s);
    }
    names.forEach(n => {
        const mark = /^(EffectMain|PluginDataEntryFunction2?|DllMain)$/.test(n) ? "  <== AE 需要" : "";
        console.log("    " + n + mark);
    });
    for (const need of ["EffectMain", "PluginDataEntryFunction", "PluginDataEntryFunction2"]) {
        if (!names.includes(need)) {
            console.log("  !! 缺少导出: " + need);
        }
    }
}
console.log("");

if (!resRva) { console.log("!! 没有资源目录"); process.exit(1); }
const resBase = rvaToOff(resRva);

/* ---- 遍历资源目录 -------------------------------------------------------- */
function readDirName(entryOff) {
    const nameField = u32(entryOff);
    if (!(nameField & 0x80000000)) { return null; }
    const so = rvaToOff(resRva + (nameField & 0x7fffffff));
    const len = u16(so);
    return buf.toString("utf16le", so + 2, so + 2 + len * 2);
}

function listDir(dirOff, depth, prefix) {
    const named = u16(dirOff + 12);
    const ids = u16(dirOff + 14);
    const total = named + ids;
    const out = [];
    for (let i = 0; i < total; i++) {
        const e = dirOff + 16 + i * 8;
        const nameField = u32(e);
        const offField = u32(e + 4);
        const label = (nameField & 0x80000000)
            ? '"' + readDirName(e) + '"'
            : String(nameField);
        if (offField & 0x80000000) {
            /* 注意：资源目录条目里的偏移一律相对「资源目录起点」，不是相对父目录 */
            out.push({ type: label, sub: resBase + (offField & 0x7fffffff), isDir: true });
        } else {
            out.push({ type: label, leaf: offField, isDir: false });
        }
    }
    return out;
}

console.log("=== 资源类型 ===");
const top = listDir(resBase, 0, "");
let piplDataOff = -1;
function readLeaf(leafOff, label) {
    const d = rvaToOff(resRva + leafOff);
    const size = u32(d + 4);
    const off = rvaToOff(u32(d));
    console.log("      " + label + "  -> " + size + " bytes");
    return off;
}
for (const t of top) {
    console.log("  " + t.type);
    if (t.type.replace(/"/g, "").toUpperCase() === "PIPL" && t.isDir) {
        for (const id of listDir(t.sub, 1, "")) {
            if (id.isDir) {
                /* Type -> Id -> Language -> leaf */
                for (const lang of listDir(id.sub, 2, "")) {
                    if (!lang.isDir) {
                        piplDataOff = readLeaf(lang.leaf, "id " + id.type + " lang " + lang.type);
                    }
                }
            } else {
                piplDataOff = readLeaf(id.leaf, "id " + id.type);
            }
        }
    }
}

if (piplDataOff < 0) {
    console.log("");
    console.log("!! 未找到 PiPL 资源 —— AE 将无法识别这个插件");
    process.exit(1);
}

/* ---- 解析 PiPL ----------------------------------------------------------- */
console.log("");
console.log("=== PiPL 内容 ===");
let o = piplDataOff;
const v0 = buf[o++], v1 = buf[o++];
const propsVer = u32(o); o += 4;
const count = u32(o); o += 4;
console.log("  version bytes " + v0 + "," + v1 + "  propsVersion " + propsVer + "  count " + count);

function pad4(n) { return (n + 3) & ~3; }
for (let i = 0; i < count; i++) {
    const sig = buf.toString("latin1", o, o + 4); o += 4;
    const key = buf.toString("latin1", o, o + 4); o += 4;
    o += 4;                       // u32 0
    const len = u32(o); o += 4;
    const body = buf.slice(o, o + len);
    o += pad4(len);
    let shown;
    if (key === "name" || key === "catg" || key === "eMNA" || key === "eURL") {
        const n = body[0];
        const raw = body.slice(1, 1 + n);
        shown = JSON.stringify(raw.toString("latin1")) +
                "   GBK解码=" + JSON.stringify(new TextDecoder("gbk").decode(raw));
    } else if (key === "8664") {
        shown = JSON.stringify(body.slice(0, body.indexOf(0) < 0 ? body.length : body.indexOf(0)).toString("latin1"));
    } else if (key === "kind") {
        shown = JSON.stringify(body.toString("latin1"));
    } else {
        shown = body.length === 4 ? "0x" + body.readUInt32LE(0).toString(16)
             : body.length === 2 ? String(body.readUInt16LE(0))
             : body.toString("hex");
    }
    console.log("  [" + sig + "] " + key.padEnd(6) + " len=" + String(len).padStart(3) + "  " + shown);
    if (sig !== "8BIM") { console.log("  !! 属性签名不是 8BIM"); }
}
console.log("");
console.log("PiPL OK");
