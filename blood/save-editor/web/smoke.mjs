import fs from "node:fs";

const wasmPath = process.argv[2] ?? new URL("./yoshi_save.wasm", import.meta.url);
const savePath = process.argv[3];
if (!savePath) {
  console.error("usage: node smoke.mjs <yoshi_save.wasm> <Slot00.copy>");
  process.exit(2);
}

const bytes = fs.readFileSync(wasmPath);
const save = fs.readFileSync(savePath);
const { instance } = await WebAssembly.instantiate(bytes, {});
const e = instance.exports;
if (e.__wasm_call_ctors) e.__wasm_call_ctors();

console.log("wasm_bytes:", bytes.length);
console.log("exports:", Object.keys(e).filter((k) => k.startsWith("yoshi_save") || k.startsWith("blood_") || k === "memory"));
console.log("expected_size:", e.yoshi_save_expected_size());

const mem = () => new Uint8Array(e.memory.buffer);
const allocBytes = (buf) => {
  const p = e.blood_alloc(buf.length, 16) >>> 0;
  if (!p) throw new Error("blood_alloc failed");
  mem().set(buf, p);
  return p;
};
const readJson = (p, len) => {
  const cap = 1024;
  const out = e.blood_alloc(cap, 16) >>> 0;
  const n = e.yoshi_save_summary_json(p, len, out, cap);
  const text = new TextDecoder().decode(mem().subarray(out, out + Math.min(n, cap)));
  e.blood_free(out, cap);
  return JSON.parse(text);
};

const p = allocBytes(save);
const before = readJson(p, save.length);
console.log("before:", JSON.stringify(before));
if (!before.valid || e.yoshi_save_validate(p, save.length) !== 1) throw new Error("expected valid Slot00");

const color = Buffer.from("Orange");
const cp = allocBytes(color);
const rc1 = e.yoshi_save_set_p1_color(p, save.length, cp, color.length);
e.blood_free(cp, color.length);
const area = Buffer.from("Area01");
const ap = allocBytes(area);
const rc2 = e.yoshi_save_set_area(p, save.length, ap, area.length);
e.blood_free(ap, area.length);
const rc3 = e.yoshi_save_set_playtime_secs(p, save.length, 999n);
const rc4 = e.yoshi_save_set_counter_28(p, save.length, 42);
console.log("edit_rc:", { rc1, rc2, rc3, rc4 });

const after = readJson(p, save.length);
console.log("after:", JSON.stringify(after));
if (rc1 || rc2 || rc3 || rc4 || !after.valid || after.p1_color !== "Orange" || after.area !== "Area01" || after.playtime_secs !== 999 || after.counter_28 !== 42) {
  throw new Error("round-trip mismatch");
}
e.blood_free(p, save.length);
console.log("WASM_SMOKE: passed");
