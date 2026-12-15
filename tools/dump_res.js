/*
 * 原样 dump PE 资源目录树，用来和能正常工作的插件对比资源类型/ID/大小。
 * 用法: node tools/dump_res.js <aex 路径>
 */
const fs = require("fs");

function dump(file) {
    const buf = fs.readFileSync(file);
    const u16 = (o) => buf.readUInt16LE(o);
    const u32 = (o) => buf.readUInt32LE(o);
    const pe = u32(0x3c);
    const nsec = u16(pe + 6);
    const optsz = u16(pe + 20);
    const opt = pe + 24;
    const is64 = u16(opt) === 0x20b;
    const dd = opt + (is64 ? 112 : 96);
    const resRva = u32(dd + 16);

    const secs = [];
    for (let i = 0; i < nsec; i++) {
        const s = pe + 24 + optsz + i * 40;
        secs.push({
            va: u32(s + 12), vs: u32(s + 8), rp: u32(s + 20), rs: u32(s + 16)
        });
    }
    const r2o = (r) => {
        for (const s of secs) {
            if (r >= s.va && r < s.va + Math.max(s.vs, s.rs)) return s.rp + (r - s.va);
        }
        return -1;
    };
    const base = r2o(resRva);

    console.log("=== " + file.split("\\").pop() + "   resRva=0x" + resRva.toString(16) + " ===");

    function nameOf(e) {
        const nf = u32(e);
        if (!(nf & 0x80000000)) return null;
        const o = r2o(resRva + (nf & 0x7fffffff));
        const l = u16(o);
        return buf.toString("utf16le", o + 2, o + 2 + l * 2);
    }
    function walk(dir, level) {
        if (level > 2) return;
        const named = u16(dir + 12), ids = u16(dir + 14);
        for (let i = 0; i < named + ids; i++) {
            const e = dir + 16 + i * 8;
            const nf = u32(e), of = u32(e + 4);
            const isStr = !!(nf & 0x80000000);
            const tag = isStr ? ('"' + nameOf(e) + '"') : ("#" + nf);
            const pad = "  ".repeat(level);
            if (of & 0x80000000) {
                console.log(pad + tag + "/");
                walk(base + (of & 0x7fffffff), level + 1);
            } else {
                const d = r2o(resRva + of);
                console.log(pad + tag + "  -> " + u32(d + 4) + " bytes");
            }
        }
    }
    walk(base, 0);
    console.log("");
}

for (const f of process.argv.slice(2)) dump(f);
