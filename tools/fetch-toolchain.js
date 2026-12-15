/*
 * Downloads a self-contained C/C++ toolchain into ./toolchain without needing
 * admin rights. Prefers llvm-mingw (clang + mingw-w64 + lld, UCRT build).
 *
 * Usage: node tools/fetch-toolchain.js
 */
const https = require("https");
const fs = require("fs");
const path = require("path");
const { execSync } = require("child_process");

const ROOT = path.resolve(__dirname, "..");
const DL = path.join(ROOT, "toolchain");
const CACHE = path.join(DL, "_cache");

function mkdir(p) { fs.mkdirSync(p, { recursive: true }); }

function request(url, opts = {}, depth = 0) {
  return new Promise((resolve, reject) => {
    if (depth > 8) return reject(new Error("too many redirects"));
    https
      .get(url, { headers: { "User-Agent": "ae-plugin-toolchain-fetch", ...(opts.headers || {}) } }, (res) => {
        if ([301, 302, 303, 307, 308].includes(res.statusCode)) {
          res.resume();
          return resolve(request(new URL(res.headers.location, url).toString(), opts, depth + 1));
        }
        resolve(res);
      })
      .on("error", reject);
  });
}

function getJson(url) {
  return request(url).then(
    (res) =>
      new Promise((resolve, reject) => {
        let b = "";
        res.setEncoding("utf8");
        res.on("data", (c) => (b += c));
        res.on("end", () => {
          try { resolve(JSON.parse(b)); } catch (e) { reject(new Error("bad json: " + b.slice(0, 200))); }
        });
      })
  );
}

function download(url, dest) {
  return request(url).then(
    (res) =>
      new Promise((resolve, reject) => {
        if (res.statusCode !== 200) return reject(new Error("HTTP " + res.statusCode + " for " + url));
        const total = parseInt(res.headers["content-length"] || "0", 10);
        let got = 0;
        let lastPct = -1;
        const out = fs.createWriteStream(dest);
        res.on("data", (c) => {
          got += c.length;
          if (total) {
            const pct = Math.floor((got / total) * 100);
            if (pct >= lastPct + 10) { lastPct = pct; console.log(`  ${pct}%  ${(got / 1048576).toFixed(1)}/${(total / 1048576).toFixed(1)} MB`); }
          }
        });
        res.pipe(out);
        out.on("finish", () => out.close(() => resolve(dest)));
        out.on("error", reject);
      })
  );
}

async function main() {
  mkdir(CACHE);
  console.log("[1/3] Querying llvm-mingw releases ...");
  const rel = await getJson("https://api.github.com/repos/mstorsjo/llvm-mingw/releases/latest");
  console.log("      tag:", rel.tag_name);

  const assets = rel.assets || [];
  // Prefer a UCRT x86_64 build; fall back to msvcrt.
  const pick =
    assets.find((a) => /ucrt-x86_64\.zip$/i.test(a.name)) ||
    assets.find((a) => /x86_64\.zip$/i.test(a.name) && !/arm|aarch/i.test(a.name));
  if (!pick) {
    console.log("      available assets:");
    assets.forEach((a) => console.log("       -", a.name));
    throw new Error("no suitable x86_64 zip asset found");
  }
  console.log("      chosen:", pick.name, `(${(pick.size / 1048576).toFixed(1)} MB)`);

  const zipPath = path.join(CACHE, pick.name);
  if (fs.existsSync(zipPath) && fs.statSync(zipPath).size === pick.size) {
    console.log("[2/3] Using cached", zipPath);
  } else {
    console.log("[2/3] Downloading ...");
    await download(pick.browser_download_url, zipPath);
  }

  console.log("[3/3] Extracting ...");
  const dest = path.join(DL, "llvm-mingw");
  fs.rmSync(dest, { recursive: true, force: true });
  mkdir(dest);
  execSync(
    `powershell -NoProfile -Command "Expand-Archive -LiteralPath '${zipPath}' -DestinationPath '${dest}' -Force"`,
    { stdio: "inherit" }
  );

  // Locate bin dir (the zip has a single top-level folder).
  const tops = fs.readdirSync(dest);
  const binRel = tops
    .map((t) => path.join(dest, t, "bin"))
    .find((p) => fs.existsSync(p));
  const binDir = binRel || path.join(dest, "bin");
  console.log("\nDONE. Toolchain bin dir:\n  " + binDir);
  for (const exe of ["clang.exe", "clang++.exe", "lld-link.exe", "windres.exe", "llvm-rc.exe"]) {
    console.log(`  ${exe}: ${fs.existsSync(path.join(binDir, exe)) ? "OK" : "MISSING"}`);
  }
  fs.writeFileSync(path.join(DL, "bin-dir.txt"), binDir);
}

main().catch((e) => { console.error("FAILED:", e.message); process.exit(1); });
