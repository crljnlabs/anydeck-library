#!/usr/bin/env node
// Renders the boot screen's pictures from anydeck's own web intro and writes
// them as src/anydeck/BootArt.cpp.
//
//   node tools/boot-art/make-boot-art.mjs \
//     --word-font ../anydeck/frontend/node_modules/@fontsource/ubuntu/files/ubuntu-latin-700-normal.woff2
//
// What it does:
//
//   1. Reads the key's artwork from the anydeck frontend (AnydeckIconArt.jsx,
//      anydeck-icon.css) and turns the JSX into plain SVG.
//   2. Lays it out in a page the way the web intro does - the word placed as
//      the header places it, scaled up - and has headless Chrome photograph
//      every picture the intro shows: the resting key with its cap at several
//      heights on the way onto the stem, the 13 drawings of the turn, and the
//      word. Transparent around them, at the device's own pixel size.
//   3. Gives every picture a palette of at most 256 colours with alpha and
//      run-length codes the palette indices (PackBits, as report 0x20 does).
//   4. Optionally (--preview <dir>) puts the frames together the way
//      BootScreen does on the device and writes them as PNGs, so the result
//      can be looked at without a board.
//
// Needs Node 22 or newer (WebSocket and fetch built in) and Google Chrome.
//
// The word is set in the face the app ships, Ubuntu (Ubuntu Font Licence),
// from the frontend's @fontsource/ubuntu; the web asks for weight 650 and
// draws it in Bold, so the tool does too. The A on the keycap comes out in
// whatever the artwork's font list finds first - Archivo Black, else Arial
// Black.

import { spawn } from 'node:child_process'
import { mkdtempSync, readFileSync, writeFileSync, mkdirSync, rmSync } from 'node:fs'
import { tmpdir } from 'node:os'
import { dirname, join, resolve } from 'node:path'
import { fileURLToPath, pathToFileURL } from 'node:url'
import { deflateSync, inflateSync } from 'node:zlib'

const here = dirname(fileURLToPath(import.meta.url))

// --- arguments ------------------------------------------------------------------

const args = Object.fromEntries(
  process.argv.slice(2).reduce((pairs, arg, i, all) => {
    if (arg.startsWith('--')) pairs.push([arg.slice(2), all[i + 1]])
    return pairs
  }, []),
)
const frontend = resolve(args.frontend ?? join(here, '../../../anydeck/frontend'))
const wordFont = args['word-font']
const out = resolve(args.out ?? join(here, '../../src/anydeck/BootArt.cpp'))
const preview = args.preview ? resolve(args.preview) : null
const chrome = args.chrome ?? '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome'
// The device's screen, and how wide the key and the word are together once
// the word is out.
const screenW = Number(args.width ?? 280)
const screenH = Number(args.height ?? 240)
const pairWidth = Number(args['pair-width'] ?? 240)
// Cap heights on the way onto the stem.
const seatSteps = Number(args['seat-steps'] ?? 8)

if (!wordFont) {
  console.error('--word-font <ubuntu-latin-700-normal.woff2> is required')
  process.exit(1)
}

// The intro's colours: the dark ground behind everything, the word on it.
const GROUND = '#101216'
const WORD_COLOUR = '#e5e7eb'
// From AnydeckIcon.jsx: how far the resting cap travels onto the stem.
const SEAT_X = -34.8
const SEAT_Y = 165.2
const CONTACT_Y = 20.1

// --- the artwork as SVG ----------------------------------------------------------

function artworkSvg() {
  const jsx = readFileSync(join(frontend, 'src/components/AnydeckIcon/AnydeckIconArt.jsx'), 'utf8')
  let svg = jsx.slice(jsx.indexOf('<svg'), jsx.lastIndexOf('</svg>') + '</svg>'.length)
  svg = svg
    .replace(/\{\/\*[\s\S]*?\*\/\}/g, '')
    // The tile behind the key: the intro shows the key without it.
    .replace(/\{background \? \([\s\S]*?\) : null\}/, '')
    .replace(/\{`url\(#\$\{uid\}([A-Za-z0-9]+)\)`\}/g, '"url(#$1)"')
    .replace(/\{`\$\{uid\}([A-Za-z0-9]+)`\}/g, '"$1"')
  const renames = {
    className: 'class',
    clipPath: 'clip-path',
    dominantBaseline: 'dominant-baseline',
    fillOpacity: 'fill-opacity',
    fontSize: 'font-size',
    strokeOpacity: 'stroke-opacity',
    strokeWidth: 'stroke-width',
    textAnchor: 'text-anchor',
  }
  for (const [from, to] of Object.entries(renames)) {
    svg = svg.replace(new RegExp(` ${from}=`, 'g'), ` ${to}=`)
  }
  if (/[{}]/.test(svg.replace(/<style[\s\S]*?<\/style>/g, ''))) {
    throw new Error('JSX left in the SVG - AnydeckIconArt.jsx has changed shape')
  }
  return svg
}

function page() {
  const css = readFileSync(join(frontend, 'src/components/AnydeckIcon/anydeck-icon.css'), 'utf8')
  return `<!doctype html>
<html><head><meta charset="utf-8">
<style>
@font-face { font-family: 'BootWord'; src: url('${pathToFileURL(wordFont)}'); font-weight: 100 900; }
html, body { margin: 0; background: transparent; }
${css}
#key { position: absolute; left: 0; top: 0; }
#word { position: absolute; white-space: nowrap; font-family: 'BootWord'; font-weight: 650;
  letter-spacing: 0.005em; line-height: 1.3; color: ${WORD_COLOUR}; translate: 0 -50%; }
/* The header, as app-shell.scss has it, to measure the word against. */
#brand { position: absolute; left: 0; top: 600px; display: flex; align-items: center; gap: 5px; }
#brand-icon { width: 56px; height: 56px; flex: none; }
#brand-name { margin-left: -12px; margin-top: -4px; font-size: 20px; font-weight: 650;
  letter-spacing: 0.005em; white-space: nowrap; font-family: 'BootWord'; line-height: 145%; }
</style></head>
<body>
<div id="key" class="adk" data-surface="dark" data-accent="orange" data-background="false"
  data-interactive="false" data-engaged="false">${artworkSvg()}</div>
<span id="word">nydeck</span>
<div id="brand"><div id="brand-icon"></div><span id="brand-name">nydeck</span></div>
<script>
const key = document.getElementById('key')
const word = document.getElementById('word')
const rest = key.querySelector('[data-rest]')
const cap = key.querySelector('[data-cap]')
const contact = key.querySelector('[data-contact]')
const frames = [...key.querySelectorAll('[data-frame]')]

// The key's box is size x size at (0, 0); the word sits where the intro
// puts it, and its box is returned.
window.layout = (size) => {
  key.style.setProperty('--adk-size', size + 'px')
  const to = document.getElementById('brand-icon').getBoundingClientRect()
  const name = document.getElementById('brand-name').getBoundingClientRect()
  const zoom = size / to.width
  const wordX = (name.left - to.right) * zoom
  const wordY = (name.top + name.height / 2 - to.top - to.height / 2) * zoom
  word.style.fontSize = 20 * zoom + 'px'
  word.style.left = size + wordX + 'px'
  word.style.top = size / 2 + wordY + 'px'
  const box = word.getBoundingClientRect()
  return { wordX, wordY, left: box.left, top: box.top, width: box.width, height: box.height }
}

// What the icon's paint() does for a seat of 0..1 or a drawing of the turn.
window.pose = (seat, frame) => {
  rest.setAttribute('opacity', frame < 0 ? '1' : '0')
  frames.forEach((f, i) => f.setAttribute('opacity', i === frame ? '1' : '0'))
  cap.setAttribute('transform', 'translate(' + ${SEAT_X} * seat + ' ' + ${SEAT_Y} * seat + ')')
  contact.setAttribute('transform', 'translate(' + ${SEAT_X} * seat + ' ' + ${CONTACT_Y} * seat + ')')
}
window.show = (what) => {
  key.style.visibility = what === 'key' ? 'visible' : 'hidden'
  word.style.visibility = what === 'word' ? 'visible' : 'hidden'
  document.getElementById('brand').style.visibility = 'hidden'
}
window.frameCount = frames.length
window.painted = () => new Promise((done) => requestAnimationFrame(() => requestAnimationFrame(done)))
</script>
</body></html>`
}

// --- Chrome over the DevTools protocol --------------------------------------------

async function openChrome() {
  const profile = mkdtempSync(join(tmpdir(), 'boot-art-chrome-'))
  const child = spawn(chrome, [
    '--headless=new',
    '--remote-debugging-port=0',
    `--user-data-dir=${profile}`,
    '--hide-scrollbars',
    '--force-device-scale-factor=1',
    '--allow-file-access-from-files',
    'about:blank',
  ])
  const browserUrl = await new Promise((done, fail) => {
    let text = ''
    child.stderr.on('data', (chunk) => {
      text += chunk
      const found = text.match(/DevTools listening on (ws:\/\/\S+)/)
      if (found) done(found[1])
    })
    child.on('exit', () => fail(new Error('Chrome ended before it listened:\n' + text)))
  })
  const port = new URL(browserUrl).port
  const targets = await (await fetch(`http://127.0.0.1:${port}/json/list`)).json()
  const pageTarget = targets.find((t) => t.type === 'page')
  const socket = new WebSocket(pageTarget.webSocketDebuggerUrl)
  await new Promise((done) => socket.addEventListener('open', done))

  let nextId = 1
  const waiting = new Map()
  const events = []
  socket.addEventListener('message', (message) => {
    const data = JSON.parse(message.data)
    if (data.id && waiting.has(data.id)) {
      const { done, fail } = waiting.get(data.id)
      waiting.delete(data.id)
      data.error ? fail(new Error(JSON.stringify(data.error))) : done(data.result)
    } else if (data.method) {
      events.push(data)
    }
  })
  const send = (method, params = {}) =>
    new Promise((done, fail) => {
      const id = nextId++
      waiting.set(id, { done, fail })
      socket.send(JSON.stringify({ id, method, params }))
    })
  const evaluate = async (expression) => {
    const { result, exceptionDetails } = await send('Runtime.evaluate', {
      expression,
      awaitPromise: true,
      returnByValue: true,
    })
    if (exceptionDetails) throw new Error(exceptionDetails.exception?.description ?? expression)
    return result.value
  }
  // Chrome writes its profile until it has really gone.
  const close = async () => {
    socket.close()
    const gone = new Promise((done) => child.once('exit', done))
    child.kill()
    await gone
    rmSync(profile, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 })
  }
  return { send, evaluate, close }
}

// --- PNG in and out ---------------------------------------------------------------

function decodePng(buffer) {
  let at = 8
  let width = 0
  let height = 0
  let channels = 0
  const data = []
  while (at < buffer.length) {
    const length = buffer.readUInt32BE(at)
    const type = buffer.toString('ascii', at + 4, at + 8)
    const body = buffer.subarray(at + 8, at + 8 + length)
    if (type === 'IHDR') {
      width = body.readUInt32BE(0)
      height = body.readUInt32BE(4)
      if (body[8] !== 8) throw new Error('PNG: only 8 bits per channel')
      channels = { 2: 3, 6: 4 }[body[9]]
      if (!channels) throw new Error('PNG: only RGB and RGBA')
    } else if (type === 'IDAT') {
      data.push(body)
    }
    at += 12 + length
  }
  const raw = inflateSync(Buffer.concat(data))
  const stride = width * channels
  const pixels = new Uint8Array(width * height * 4)
  const prev = new Uint8Array(stride)
  const row = new Uint8Array(stride)
  for (let y = 0; y < height; y++) {
    const filter = raw[y * (stride + 1)]
    const line = raw.subarray(y * (stride + 1) + 1, (y + 1) * (stride + 1))
    for (let i = 0; i < stride; i++) {
      const a = i >= channels ? row[i - channels] : 0
      const b = prev[i]
      const c = i >= channels ? prev[i - channels] : 0
      let v = line[i]
      if (filter === 1) v += a
      else if (filter === 2) v += b
      else if (filter === 3) v += (a + b) >> 1
      else if (filter === 4) {
        const p = a + b - c
        const pa = Math.abs(p - a)
        const pb = Math.abs(p - b)
        const pc = Math.abs(p - c)
        v += pa <= pb && pa <= pc ? a : pb <= pc ? b : c
      }
      row[i] = v & 0xff
    }
    for (let x = 0; x < width; x++) {
      pixels.set([row[x * channels], row[x * channels + 1], row[x * channels + 2], channels === 4 ? row[x * channels + 3] : 255], (y * width + x) * 4)
    }
    prev.set(row)
  }
  return { width, height, pixels }
}

const crcTable = Array.from({ length: 256 }, (_, n) => {
  let c = n
  for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1
  return c >>> 0
})
const crc32 = (bytes) => {
  let c = 0xffffffff
  for (const b of bytes) c = crcTable[(c ^ b) & 0xff] ^ (c >>> 8)
  return (c ^ 0xffffffff) >>> 0
}

function encodePng(width, height, rgb) {
  const raw = Buffer.alloc((width * 3 + 1) * height)
  for (let y = 0; y < height; y++) {
    raw[y * (width * 3 + 1)] = 0
    rgb.copy(raw, y * (width * 3 + 1) + 1, y * width * 3, (y + 1) * width * 3)
  }
  const chunk = (type, body) => {
    const head = Buffer.alloc(8)
    head.writeUInt32BE(body.length, 0)
    head.write(type, 4, 'ascii')
    const tail = Buffer.alloc(4)
    tail.writeUInt32BE(crc32(Buffer.concat([head.subarray(4), body])), 0)
    return Buffer.concat([head, body, tail])
  }
  const ihdr = Buffer.alloc(13)
  ihdr.writeUInt32BE(width, 0)
  ihdr.writeUInt32BE(height, 4)
  ihdr.set([8, 2, 0, 0, 0], 8)
  return Buffer.concat([
    Buffer.from([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]),
    chunk('IHDR', ihdr),
    chunk('IDAT', deflateSync(raw)),
    chunk('IEND', Buffer.alloc(0)),
  ])
}

// --- palette and run-length coding ------------------------------------------------

const to565 = (r, g, b) => ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)

// At most 256 colours with alpha, by median cut on the colours actually used.
// Index 0 is always fully transparent.
function palettise(image) {
  const { width, height, pixels } = image
  const counts = new Map()
  for (let i = 0; i < width * height; i++) {
    const a = pixels[i * 4 + 3]
    if (a === 0) continue
    const key = ((pixels[i * 4] << 24) | (pixels[i * 4 + 1] << 16) | (pixels[i * 4 + 2] << 8) | a) >>> 0
    counts.set(key, (counts.get(key) ?? 0) + 1)
  }
  const colours = [...counts.entries()].map(([key, n]) => ({
    c: [key >>> 24, (key >>> 16) & 0xff, (key >>> 8) & 0xff, key & 0xff],
    n,
  }))
  let boxes = [colours]
  while (boxes.length < 255) {
    let best = -1
    let bestScore = 0
    let bestAxis = 0
    boxes.forEach((box, i) => {
      if (box.length < 2) return
      for (let axis = 0; axis < 4; axis++) {
        let lo = 255
        let hi = 0
        let n = 0
        for (const { c, n: k } of box) {
          lo = Math.min(lo, c[axis])
          hi = Math.max(hi, c[axis])
          n += k
        }
        const score = (hi - lo) * Math.sqrt(n)
        if (score > bestScore) {
          bestScore = score
          best = i
          bestAxis = axis
        }
      }
    })
    if (best < 0) break
    const box = boxes[best].sort((p, q) => p.c[bestAxis] - q.c[bestAxis])
    const total = box.reduce((sum, { n }) => sum + n, 0)
    let half = 0
    let cut = 1
    for (; cut < box.length - 1; cut++) {
      half += box[cut - 1].n
      if (half >= total / 2) break
    }
    boxes.splice(best, 1, box.slice(0, cut), box.slice(cut))
  }
  const palette = [{ colour: 0, alpha: 0 }]
  const lookup = new Map()
  for (const box of boxes) {
    const sum = [0, 0, 0, 0]
    let n = 0
    for (const { c, n: k } of box) {
      for (let axis = 0; axis < 4; axis++) sum[axis] += c[axis] * k
      n += k
    }
    const [r, g, b, a] = sum.map((s) => Math.round(s / n))
    for (const { c } of box) lookup.set(((c[0] << 24) | (c[1] << 16) | (c[2] << 8) | c[3]) >>> 0, palette.length)
    palette.push({ colour: to565(r, g, b), alpha: a })
  }
  const indices = new Uint8Array(width * height)
  for (let i = 0; i < width * height; i++) {
    const a = pixels[i * 4 + 3]
    if (a === 0) continue
    indices[i] = lookup.get(((pixels[i * 4] << 24) | (pixels[i * 4 + 1] << 16) | (pixels[i * 4 + 2] << 8) | a) >>> 0)
  }
  return { palette, indices }
}

// PackBits as the display feed reads it: a header n of 0..127 is followed by
// n + 1 literal bytes, 128..255 by one byte that repeats n - 126 times.
function packBits(bytes) {
  const out = []
  let i = 0
  while (i < bytes.length) {
    let run = 1
    while (i + run < bytes.length && run < 129 && bytes[i + run] === bytes[i]) run++
    if (run >= 2) {
      out.push(run + 126, bytes[i])
      i += run
      continue
    }
    const start = i
    while (i < bytes.length && i - start < 128) {
      if (i + 2 < bytes.length && bytes[i] === bytes[i + 1] && bytes[i] === bytes[i + 2]) break
      i++
    }
    out.push(i - start - 1, ...bytes.subarray(start, i))
  }
  return Uint8Array.from(out)
}

// --- cropping ------------------------------------------------------------------------

function crop(image) {
  const { width, height, pixels } = image
  let left = width
  let top = height
  let right = -1
  let bottom = -1
  for (let y = 0; y < height; y++) {
    for (let x = 0; x < width; x++) {
      if (pixels[(y * width + x) * 4 + 3] === 0) continue
      left = Math.min(left, x)
      right = Math.max(right, x)
      top = Math.min(top, y)
      bottom = Math.max(bottom, y)
    }
  }
  const w = right - left + 1
  const h = bottom - top + 1
  const cut = new Uint8Array(w * h * 4)
  for (let y = 0; y < h; y++) {
    cut.set(pixels.subarray(((top + y) * width + left) * 4, ((top + y) * width + left + w) * 4), y * w * 4)
  }
  return { x: left, y: top, width: w, height: h, pixels: cut }
}

// --- rendering ---------------------------------------------------------------------

async function render() {
  const dir = mkdtempSync(join(tmpdir(), 'boot-art-page-'))
  const pagePath = join(dir, 'page.html')
  writeFileSync(pagePath, page())
  const cdp = await openChrome()
  try {
    await cdp.send('Page.enable')
    await cdp.send('Emulation.setDeviceMetricsOverride', { width: 900, height: 700, deviceScaleFactor: 1, mobile: false })
    await cdp.send('Emulation.setDefaultBackgroundColorOverride', { color: { r: 0, g: 0, b: 0, a: 0 } })
    await cdp.send('Page.navigate', { url: pathToFileURL(pagePath).href })
    await cdp.evaluate(`new Promise((done) => document.readyState === 'complete' ? done() : addEventListener('load', done))`)
    await cdp.evaluate('document.fonts.ready.then(() => true)')

    const shoot = async (x, y, width, height) => {
      await cdp.evaluate('painted()')
      const { data } = await cdp.send('Page.captureScreenshot', {
        format: 'png',
        clip: { x, y, width, height, scale: 1 },
      })
      return decodePng(Buffer.from(data, 'base64'))
    }

    const shootAll = async (size) => {
      const word = await cdp.evaluate(`layout(${size})`)
      await cdp.evaluate(`show('key')`)
      const seats = []
      for (let i = 0; i < seatSteps; i++) {
        await cdp.evaluate(`pose(${i / (seatSteps - 1)}, -1)`)
        seats.push(crop(await shoot(0, 0, size, size)))
      }
      const sweeps = []
      const count = await cdp.evaluate('frameCount')
      for (let i = 0; i < count; i++) {
        await cdp.evaluate(`pose(1, ${i})`)
        sweeps.push(crop(await shoot(0, 0, size, size)))
      }
      await cdp.evaluate(`show('word')`)
      const left = Math.floor(word.left)
      const top = Math.floor(word.top)
      const right = Math.ceil(word.left + word.width)
      const bottom = Math.ceil(word.top + word.height)
      const wordShot = await shoot(left, top, right - left, bottom - top)
      return { size, word, wordLeft: left, wordTop: top, wordShot, seats, sweeps }
    }

    // Once to measure, once at the size that makes the pair as wide as asked:
    // everything scales with the key's box.
    const trial = await shootAll(200)
    const front = trial.sweeps[trial.sweeps.length - 1]
    const trialPair = trial.wordLeft + trial.wordShot.width - front.x
    const size = Math.round((200 * pairWidth) / trialPair)
    return await shootAll(size)
  } finally {
    await cdp.close()
    rmSync(dir, { recursive: true, force: true })
  }
}

// --- the C++ source ---------------------------------------------------------------

function hex(values, perLine, width) {
  const lines = []
  for (let i = 0; i < values.length; i += perLine) {
    lines.push(
      '    ' +
        Array.from(values.slice(i, i + perLine), (v) => '0x' + v.toString(16).toUpperCase().padStart(width, '0')).join(', ') +
        ',',
    )
  }
  return lines.join('\n')
}

function encodeImage(name, image) {
  const { palette, indices } = palettise(image)
  const data = packBits(indices)
  return {
    name,
    image,
    palette,
    data,
    source: `const uint16_t ${name}Colours[] = {\n${hex(palette.map((p) => p.colour), 12, 4)}\n};
const uint8_t ${name}Alphas[] = {\n${hex(palette.map((p) => p.alpha), 16, 2)}\n};
const uint8_t ${name}Data[] = {\n${hex(data, 16, 2)}\n};\n`,
    entry: `{${image.x}, ${image.y}, ${image.width}, ${image.height}, ${palette.length}, ${name}Colours, ${name}Alphas, ${name}Data, ${data.length}}`,
  }
}

function writeSource(art) {
  const seats = art.seats.map((image, i) => encodeImage(`kSeat${i}`, image))
  const sweeps = art.sweeps.map((image, i) => encodeImage(`kSweep${i}`, image))
  const word = encodeImage('kWord', art.wordShot.width ? { x: art.wordLeft, y: art.wordTop, width: art.wordShot.width, height: art.wordShot.height, pixels: art.wordShot.pixels } : null)
  const all = [...seats, ...sweeps, word]
  const bytes = all.reduce((sum, e) => sum + e.data.length + e.palette.length * 3, 0)
  const ground = parseInt(GROUND.slice(1), 16)
  const source = `// Generated by tools/boot-art/make-boot-art.mjs from anydeck's web intro.
// Do not edit: run the tool again. ${all.length} pictures, ${bytes} bytes.

#include "BootArt.h"

namespace anydeck {
namespace detail {
namespace boot_art {

namespace {

${all.map((e) => e.source).join('\n')}
}  // namespace

const uint16_t kKeySize = ${art.size};
const uint16_t kGround = 0x${to565(ground >> 16, (ground >> 8) & 0xff, ground & 0xff).toString(16).toUpperCase()};
// The word's box, from the key's box: where its left edge sits and how wide
// it is. The reveal uncovers it from the left.
const int16_t kWordX = ${Math.round(art.size + art.word.wordX)};
const uint16_t kWordWidth = ${Math.round(art.word.width)};

const Image kSeat[] = {
${seats.map((e) => '    ' + e.entry + ',').join('\n')}
};
const uint8_t kSeatCount = ${seats.length};

const Image kSweep[] = {
${sweeps.map((e) => '    ' + e.entry + ',').join('\n')}
};
const uint8_t kSweepCount = ${sweeps.length};

const Image kWord = ${word.entry};

}  // namespace boot_art
}  // namespace detail
}  // namespace anydeck
`
  writeFileSync(out, source)
  console.log(`key box ${art.size} px, ${all.length} pictures, ${bytes} bytes -> ${out}`)
  for (const e of all) {
    console.log(`  ${e.name.padEnd(10)} ${e.image.width}x${e.image.height}  ${e.palette.length} colours  ${e.data.length} bytes`)
  }
  return { seats, sweeps, word }
}

// --- the preview: what BootScreen puts together ---------------------------------------

function decodeEntry(e) {
  const { width, height } = e.image
  const indices = new Uint8Array(width * height)
  let at = 0
  let i = 0
  while (at < e.data.length) {
    const header = e.data[at++]
    if (header < 128) {
      for (let k = 0; k <= header; k++) indices[i++] = e.data[at++]
    } else {
      const v = e.data[at++]
      for (let k = 0; k < header - 126; k++) indices[i++] = v
    }
  }
  return indices
}

function writePreview(encoded, art) {
  mkdirSync(preview, { recursive: true })
  const ground = parseInt(GROUND.slice(1), 16)
  const groundRgb = [ground >> 16, (ground >> 8) & 0xff, ground & 0xff]
  const rgbOf = (c) => [((c >> 11) & 31) * 255 / 31, ((c >> 5) & 63) * 255 / 63, (c & 31) * 255 / 31]
  // The timeline of BootScreen.cpp.
  const times = [0, 120, 340, 500, 600, 800, 1000, 1320, 2200, 2400, 2600, 2930, 3500]
  for (const t of times) {
    const frame = Buffer.alloc(screenW * screenH * 3)
    for (let i = 0; i < screenW * screenH; i++) frame.set(groundRgb, i * 3)
    const state = timeline(t, encoded)
    // The key steps aside so that, once the word is out, what can be seen of
    // the two is centred - as BootScreen works it out.
    const front = encoded.sweeps[encoded.sweeps.length - 1].image
    const visibleLeft = front.x
    const visibleRight = art.wordLeft + art.wordShot.width
    state.aside = (art.size / 2 - (visibleLeft + visibleRight) / 2) * state.reveal
    const keyBoxX = Math.round(screenW / 2 - art.size / 2 + state.aside)
    const keyBoxY = Math.round(screenH / 2 - art.size / 2 - 14)
    const blit = (e, x0, y0, columns) => {
      const indices = decodeEntry(e)
      for (let y = 0; y < e.image.height; y++) {
        for (let x = 0; x < Math.min(e.image.width, columns); x++) {
          const p = e.palette[indices[y * e.image.width + x]]
          const a = (p.alpha * state.opacity) / 255
          if (a <= 0) continue
          const sx = x0 + e.image.x + x
          const sy = y0 + e.image.y + y
          if (sx < 0 || sy < 0 || sx >= screenW || sy >= screenH) continue
          const rgb = rgbOf(p.colour)
          for (let k = 0; k < 3; k++) {
            frame[(sy * screenW + sx) * 3 + k] = Math.round(rgb[k] * a + frame[(sy * screenW + sx) * 3 + k] * (1 - a))
          }
        }
      }
    }
    if (state.reveal > 0) {
      const visible = Math.round(state.reveal * art.word.width) - (art.wordLeft - Math.round(art.size + art.word.wordX))
      blit(encoded.word, keyBoxX, keyBoxY, visible)
    }
    blit(state.key, keyBoxX, keyBoxY, Infinity)
    writeFileSync(join(preview, `boot-${String(t).padStart(4, '0')}.png`), encodePng(screenW, screenH, frame))
  }
  console.log(`preview frames in ${preview}`)
}

// --- the timeline, as Intro.jsx has it, without the travel ---------------------------

const LEAD = 340
const FACE = 1320
const WAIT = 2130
const NAME = 2930
const APPEAR = 240
const SETTLING = 0.24
const SEAT = 0.34
const easeOut = (t) => 1 - (1 - t) ** 3
const easeInOutQuad = (t) => (t < 0.5 ? 2 * t * t : 1 - (-2 * t + 2) ** 2 / 2)
const between = (now, from, to) => Math.max(0, Math.min(1, (now - from) / (to - from)))
const poseOf = (turn) => (turn < SETTLING ? SEAT * easeOut(turn / SETTLING) : SEAT + (1 - SEAT) * ((turn - SETTLING) / (1 - SETTLING)))

function timeline(t, encoded) {
  const p = poseOf(between(t, LEAD, FACE))
  const rot = Math.max(0, (p - SEAT) / (1 - SEAT))
  let key
  if (rot > 0) {
    key = encoded.sweeps[Math.round(rot * (encoded.sweeps.length - 1))]
  } else {
    const seat = easeInOutQuad(Math.min(1, p / SEAT))
    key = encoded.seats[Math.round(seat * (encoded.seats.length - 1))]
  }
  const reveal = easeOut(between(t, WAIT, NAME))
  return { key, reveal, opacity: easeOut(between(t, 0, APPEAR)), aside: 0 }
}

// --- main -------------------------------------------------------------------------------

const art = await render()
const encoded = writeSource(art)
if (preview) {
  writePreview(encoded, art)
}
