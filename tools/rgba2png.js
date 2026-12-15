/*
 * 把 harness 输出的裸 RGBA 文件转成 PNG。
 * 文件格式: int32 width, int32 height, 然后是 width*height*4 字节 RGBA。
 *
 * 用法: node tools/rgba2png.js test\out\montage.rgba test\out\montage.png
 */
const fs = require("fs");
const zlib = require("zlib");
const path = require("path");

const inPath = process.argv[2];
const outPath = process.argv[3];
if (!inPath || !outPath) {
    console.error("usage: node tools/rgba2png.js <in.rgba> <out.png>");
    process.exit(2);
}

const buf = fs.readFileSync(inPath);
const W = buf.readInt32LE(0);
const H = buf.readInt32LE(4);
const px = buf.subarray(8);
if (px.length < W * H * 4) {
    throw new Error(`rgba too short: ${px.length} < ${W * H * 4}`);
}

/* 每行前面加一个 filter 字节(0 = None)，并把 RGBA 转成 RGB */
const stride = W * 3 + 1;
const raw = Buffer.alloc(stride * H);
for (let y = 0; y < H; y++) {
    const o = y * stride;
    raw[o] = 0;
    for (let x = 0; x < W; x++) {
        const s = (y * W + x) * 4;
        const d = o + 1 + x * 3;
        raw[d] = px[s];
        raw[d + 1] = px[s + 1];
        raw[d + 2] = px[s + 2];
    }
}

/* ---- PNG 封装 ---- */
const CRC_TABLE = (() => {
    const t = new Int32Array(256);
    for (let n = 0; n < 256; n++) {
        let c = n;
        for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1;
        t[n] = c;
    }
    return t;
})();
function crc32(b) {
    let c = 0xffffffff;
    for (let i = 0; i < b.length; i++) c = CRC_TABLE[(c ^ b[i]) & 0xff] ^ (c >>> 8);
    return (c ^ 0xffffffff) >>> 0;
}
function chunk(type, data) {
    const len = Buffer.alloc(4);
    len.writeUInt32BE(data.length, 0);
    const td = Buffer.concat([Buffer.from(type, "latin1"), data]);
    const crc = Buffer.alloc(4);
    crc.writeUInt32BE(crc32(td), 0);
    return Buffer.concat([len, td, crc]);
}

const ihdr = Buffer.alloc(13);
ihdr.writeUInt32BE(W, 0);
ihdr.writeUInt32BE(H, 4);
ihdr[8] = 8;   // bit depth
ihdr[9] = 2;   // color type: truecolor RGB
ihdr[10] = 0;  // compression
ihdr[11] = 0;  // filter
ihdr[12] = 0;  // interlace

const png = Buffer.concat([
    Buffer.from([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]),
    chunk("IHDR", ihdr),
    chunk("IDAT", zlib.deflateSync(raw, { level: 9 })),
    chunk("IEND", Buffer.alloc(0))
]);

fs.mkdirSync(path.dirname(outPath), { recursive: true });
fs.writeFileSync(outPath, png);
console.log(`[png] ${outPath}  ${W}x${H}  ${png.length} bytes`);
