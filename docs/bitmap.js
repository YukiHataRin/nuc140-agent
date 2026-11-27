"use strict";

function decodeBMP(buffer) {
    const view = new DataView(buffer);
    const u16 = (offset) => view.getUint16(offset, true);
    const u32 = (offset) => view.getUint32(offset, true);
    const i32 = (offset) => view.getInt32(offset, true);
    if (view.byteLength < 54 || u16(0) !== 0x4d42) throw Error("這個檔案沒有有效的 BMP 標頭");
    const headerSize = u32(14);
    const offset = u32(10);
    if (headerSize < 40 || offset < 14 + headerSize || offset > view.byteLength) {
        throw Error("BMP 標頭或像素位置不支援");
    }
    const width = i32(18);
    const signedHeight = i32(22);
    const height = Math.abs(signedHeight);
    const depth = u16(28);
    if (width < 1 || width > 128 || height < 1 || height > 64) throw Error("圖片尺寸需在 1×1 到 128×64 之間");
    if (u16(26) !== 1 || u32(30) !== 0 || ![1, 4, 8, 24, 32].includes(depth)) {
        throw Error("請使用未壓縮 BI_RGB 的 1、4、8、24 或 32 位元 BMP");
    }
    const stride = Math.ceil(width * depth / 32) * 4;
    if (offset + stride * height > view.byteLength) throw Error("BMP 像素資料不完整");
    const paletteBase = 14 + headerSize;
    const paletteSize = depth <= 8 ? (u32(46) || (1 << depth)) : 0;
    if (depth <= 8 && (paletteSize > (1 << depth) || paletteBase + 4 * paletteSize > offset)) {
        throw Error("BMP 色盤資料不完整");
    }
    const gray = new Uint8Array(width * height);
    for (let y = 0; y < height; y++) {
        const fileY = signedHeight < 0 ? y : height - 1 - y;
        const row = offset + stride * fileY;
        for (let x = 0; x < width; x++) {
            let pixel;
            if (depth <= 8) {
                const perByte = 8 / depth;
                const value = view.getUint8(row + Math.floor(x / perByte));
                const index = (value >> (8 - depth * (1 + x % perByte))) & ((1 << depth) - 1);
                if (index >= paletteSize) throw Error("BMP 像素引用了不存在的色盤項目");
                pixel = paletteBase + 4 * index;
            } else {
                pixel = row + x * (depth / 8);
            }
            gray[y * width + x] = Math.round((29 * view.getUint8(pixel) +
                150 * view.getUint8(pixel + 1) + 77 * view.getUint8(pixel + 2)) / 256);
        }
    }
    return {width, height, gray};
}

const element = (id) => document.getElementById(id);
const lcd = element("lcd");
const ctx = lcd.getContext("2d");
const sprites = [];
let chosen = null;
let drag = null;
const fieldNames = ["x", "y", "tipX", "tipY", "threshold", "symbol", "invert", "transparent"];
const cReserved = new Set(("auto break case char const continue default do double else enum extern float for goto " +
    "if inline int long register restrict return short signed sizeof static struct switch typedef union unsigned void " +
    "volatile while Bitmap ExBitmap uint8_t uint16_t uint32_t int16_t main").split(" "));
const normalizeSymbol = (name) => {
    const cleaned = name.trim().replace(/[^a-zA-Z0-9_]+/g, "_").replace(/^_+/, "");
    return /^[a-zA-Z]/.test(cleaned) && !cReserved.has(cleaned) ? cleaned : "sprite_" + (cleaned || "image");
};
const isBlack = (sprite, x, y) =>
    (sprite.gray[y * sprite.width + x] < sprite.threshold) !== sprite.invert;

function codeFor(sprite) {
    const name = normalizeSymbol(sprite.symbol);
    const useEx = element("exportFormat").value === "ex";
    const bitmapType = useEx ? "ExBitmap" : "Bitmap";
    const include = useEx ? '#include "core/exam_gfx.h"' : '#include "lab_support.h"';
    const prefix = "ASSET_" + name.toUpperCase();
    const packed = new Uint8Array(sprite.width * Math.ceil(sprite.height / 8));
    for (let y = 0; y < sprite.height; y++) {
        for (let x = 0; x < sprite.width; x++) {
            if (isBlack(sprite, x, y)) packed[x + Math.floor(y / 8) * sprite.width] |= 1 << (y % 8);
        }
    }
    const rows = [];
    for (let i = 0; i < packed.length; i += 12) {
        rows.push("    " + Array.from(packed.slice(i, i + 12), (n) => "0x" + n.toString(16).padStart(2, "0")).join(", ") + ",");
    }
    const expectedBytes = useEx ? `EX_BITMAP_BYTES(${sprite.width}u, ${sprite.height}u)` : `${packed.length}u`;
    return [
        "#ifndef " + prefix + "_H", "#define " + prefix + "_H", include, "",
        "static const uint8_t " + name + "_bits[] = {", ...rows, "};",
        `typedef char ${name}_size_check[(sizeof(${name}_bits) == ${expectedBytes}) ? 1 : -1];`,
        "static const " + bitmapType + " " + name + " = {" + sprite.width + "u, " + sprite.height + "u, " + name + "_bits};",
        "#define " + prefix + "_X (" + sprite.x + ")", "#define " + prefix + "_Y (" + sprite.y + ")",
        "#define " + prefix + "_TIP_X (" + sprite.tipX + ")", "#define " + prefix + "_TIP_Y (" + sprite.tipY + ")",
        "", "#endif", ""
    ].join("\n");
}

function draw() {
    ctx.fillStyle = "#c9d7b5";
    ctx.fillRect(0, 0, 128, 64);
    for (const sprite of sprites) {
        for (let y = 0; y < sprite.height; y++) {
            for (let x = 0; x < sprite.width; x++) {
                const black = isBlack(sprite, x, y);
                if (!black && sprite.transparent) continue;
                ctx.fillStyle = black ? "#142a22" : "#c9d7b5";
                ctx.fillRect(sprite.x + x, sprite.y + y, 1, 1);
            }
        }
    }
    if (element("guides").checked) {
        ctx.fillStyle = "#869874";
        for (let x = 0; x < 128; x += 2) ctx.fillRect(x, 15, 1, 1);
        if (chosen) {
            ctx.strokeStyle = "#aa5200";
            ctx.strokeRect(chosen.x - 0.5, chosen.y - 0.5, chosen.width + 1, chosen.height + 1);
            ctx.fillStyle = "#aa5200";
            ctx.fillRect(chosen.x + chosen.tipX, chosen.y + chosen.tipY, 1, 1);
        }
    }
    element("readout").textContent = chosen ?
        `${chosen.name}　${chosen.width}×${chosen.height}　${chosen.width * Math.ceil(chosen.height / 8)} bytes　位置 (${chosen.x}, ${chosen.y})　作用點 (${chosen.x + chosen.tipX}, ${chosen.y + chosen.tipY})` :
        "選擇 BMP 後開始預覽";
    element("code").value = chosen ? codeFor(chosen) : "";
}

function syncFields() {
    element("settings").disabled = !chosen;
    element("save").disabled = !chosen;
    element("selectCode").disabled = !chosen;
    if (chosen) {
        element("tipX").max = chosen.width - 1;
        element("tipY").max = chosen.height - 1;
        for (const field of fieldNames) {
            const control = element(field);
            if (control.type === "checkbox") control.checked = chosen[field];
            else control.value = chosen[field];
        }
    }
    draw();
}

function syncList() {
    element("images").replaceChildren(...sprites.map((sprite, index) => new Option(sprite.name, index)));
    element("images").value = chosen ? String(sprites.indexOf(chosen)) : "";
    syncFields();
}

element("files").addEventListener("change", async (event) => {
    const errors = [];
    const files = Array.from(event.target.files);
    for (const file of files) {
        try {
            const image = decodeBMP(await file.arrayBuffer());
            const symbol = normalizeSymbol(file.name.replace(/\.bmp$/i, ""));
            chosen = {...image, name: file.name, symbol, x: Math.min(120, sprites.length * 16), y: 16,
                tipX: 0, tipY: image.height - 1, threshold: 128, invert: false, transparent: true};
            sprites.push(chosen);
        } catch (error) {
            errors.push(file.name + "：" + error.message);
        }
    }
    element("status").textContent = errors.length ? errors.join("。") : `已載入 ${files.length} 張 BMP`;
    event.target.value = "";
    syncList();
});
element("images").addEventListener("change", () => {
    chosen = sprites[Number(element("images").value)] || null;
    syncFields();
});
for (const field of fieldNames) {
    const control = element(field);
    const commit = () => {
        if (!chosen) return;
        if (control.type === "number") {
            if (!Number.isFinite(control.valueAsNumber)) return;
            chosen[field] = Math.max(Number(control.min), Math.min(Number(control.max), Math.trunc(control.valueAsNumber)));
        } else if (control.type === "checkbox") chosen[field] = control.checked;
        else chosen[field] = control.value;
        draw();
    };
    control.addEventListener("input", commit);
    control.addEventListener("change", syncFields);
}
element("guides").addEventListener("change", draw);
element("front").addEventListener("click", () => {
    sprites.splice(sprites.indexOf(chosen), 1);
    sprites.push(chosen);
    syncList();
});
element("remove").addEventListener("click", () => {
    sprites.splice(sprites.indexOf(chosen), 1);
    chosen = sprites.at(-1) || null;
    syncList();
});
function pointer(event) {
    const box = lcd.getBoundingClientRect();
    return [(event.clientX - box.left) * 128 / box.width, (event.clientY - box.top) * 64 / box.height];
}
lcd.addEventListener("pointerdown", (event) => {
    const [x, y] = pointer(event);
    const hit = [...sprites].reverse().find((sprite) =>
        x >= sprite.x && x < sprite.x + sprite.width && y >= sprite.y && y < sprite.y + sprite.height);
    if (!hit) return;
    chosen = hit;
    drag = {id: event.pointerId, dx: x - hit.x, dy: y - hit.y};
    lcd.setPointerCapture(event.pointerId);
    syncList();
});
lcd.addEventListener("pointermove", (event) => {
    if (!drag || event.pointerId !== drag.id) return;
    const [x, y] = pointer(event);
    chosen.x = Math.max(-127, Math.min(127, Math.round(x - drag.dx)));
    chosen.y = Math.max(-63, Math.min(63, Math.round(y - drag.dy)));
    syncFields();
});
for (const event of ["pointerup", "pointercancel", "lostpointercapture"]) {
    lcd.addEventListener(event, () => { drag = null; });
}
element("exportFormat").addEventListener("change", draw);
element("save").addEventListener("click", () => {
    const url = URL.createObjectURL(new Blob([codeFor(chosen)], {type: "text/plain"}));
    const link = document.createElement("a");
    link.href = url;
    link.download = normalizeSymbol(chosen.symbol) + ".h";
    link.click();
    setTimeout(() => URL.revokeObjectURL(url), 1000);
});
element("selectCode").addEventListener("click", () => {
    element("code").focus();
    element("code").select();
});
syncList();
