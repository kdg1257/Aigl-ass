/** 화면 요소 도우미 (PROTOCOL.md §5). 결과는 평범한 객체라 직접 써도 됩니다. */
import type { Element, IconName, IconProps, ImageProps, ListProps, MenuItem, Page, ProgressProps, TextProps } from './types.js';

export const W = 128;
export const H = 64;
/** normal 글꼴 줄 간격 — 전체 화면 5줄 */
export const LINE = 12;
export const TITLE_H = 13;

export const text = (id: string, text = '', p: TextProps = {}): Element => ({ id, type: 'text', text, ...p });
export const list = (id: string, items: string[], p: ListProps = {}): Element => ({ id, type: 'list', items, ...p });
export const progress = (id: string, value: number, p: ProgressProps = {}): Element =>
  ({ id, type: 'progress', value: Math.max(0, Math.min(100, Math.round(value))), ...p });
export const icon = (id: string, name: IconName, p: IconProps = {}): Element => ({ id, type: 'icon', name, ...p });
export const image = (id: string, img: Bitmap, p: ImageProps = {}): Element =>
  ({ id, type: 'image', data: img.data, iw: img.w, ih: img.h, w: img.w, h: img.h, ...p });
export const menuItem = (id: string, label: string): MenuItem => ({ id, label });

// ── 1비트 이미지 ─────────────────────────────────────────
export interface Bitmap { data: string; w: number; h: number }

function b64(bytes: Uint8Array): string {
  let s = '';
  for (let i = 0; i < bytes.length; i++) s += String.fromCharCode(bytes[i]);
  return btoa(s);
}

/** (x,y)→켜짐 함수로 비트맵 만들기 */
export function bitmap(w: number, h: number, on: (x: number, y: number) => boolean): Bitmap {
  const rb = (w + 7) >> 3, out = new Uint8Array(rb * h);
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) if (on(x, y)) out[y * rb + (x >> 3)] |= 0x80 >> (x & 7);
  return { data: b64(out), w, h };
}

/**
 * RGBA 픽셀(캔버스 getImageData().data 등) → 1비트. 밝은 곳 = 켜짐(초록). w ≤ 128, h ≤ 64.
 * dither: Floyd–Steinberg (사진), false 면 임계값(아이콘·글자)
 */
export function fromRGBA(rgba: ArrayLike<number>, w: number, h: number, opts: { dither?: boolean; threshold?: number; invert?: boolean } = {}): Bitmap {
  const dither = opts.dither ?? true, th = opts.threshold ?? 128;
  const lum = new Float32Array(w * h);
  for (let i = 0; i < w * h; i++) {
    const a = rgba[i * 4 + 3] / 255;
    let v = (0.299 * rgba[i * 4] + 0.587 * rgba[i * 4 + 1] + 0.114 * rgba[i * 4 + 2]) * a;
    if (opts.invert) v = 255 - v;
    lum[i] = v;
  }
  const on = new Uint8Array(w * h);
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
    const i = y * w + x, old = lum[i], nv = old >= th ? 255 : 0;
    on[i] = nv ? 1 : 0;
    if (!dither) continue;
    const e = old - nv;
    if (x + 1 < w) lum[i + 1] += (e * 7) / 16;
    if (y + 1 < h) {
      if (x > 0) lum[i + w - 1] += (e * 3) / 16;
      lum[i + w] += (e * 5) / 16;
      if (x + 1 < w) lum[i + w + 1] += e / 16;
    }
  }
  return bitmap(w, h, (x, y) => on[y * w + x] === 1);
}

/** 브라우저: 이미지/캔버스/비디오 프레임을 맞춰 줄여서 1비트로 (OffscreenCanvas 또는 DOM 캔버스 필요) */
export async function fromImageSource(src: CanvasImageSource, maxW = W, maxH = H, opts: { dither?: boolean; threshold?: number; invert?: boolean } = {}): Promise<Bitmap> {
  const sw = (src as { width: number }).width, sh = (src as { height: number }).height;
  const k = Math.min(maxW / sw, maxH / sh, 1);
  const w = Math.max(1, Math.round(sw * k)), h = Math.max(1, Math.round(sh * k));
  const c: OffscreenCanvas | HTMLCanvasElement = typeof OffscreenCanvas !== 'undefined'
    ? new OffscreenCanvas(w, h) : Object.assign(document.createElement('canvas'), { width: w, height: h });
  const ctx = c.getContext('2d') as CanvasRenderingContext2D | OffscreenCanvasRenderingContext2D;
  ctx.drawImage(src, 0, 0, w, h);
  return fromRGBA(ctx.getImageData(0, 0, w, h).data, w, h, opts);
}

// ── 레이아웃 (자주 쓰는 화면) ─────────────────────────────
/** 맨 위 제목 줄 + 점선. right = 오른쪽 작은 글(예: '3/5') */
export function titleBar(title: string, right?: string, id = 'title'): Element[] {
  const els: Element[] = [text(id, title, { h: TITLE_H - 1, w: right === undefined ? W : W - 40 })];
  if (right !== undefined) els.push(text(id + '_r', right, { x: W - 40, w: 40, h: TITLE_H - 1, align: 'right' }));
  els.push(image(id + '_line', bitmap(W, 1, (x) => x % 2 === 0), { y: TITLE_H - 1 }));
  return els;
}

/** 제목 + 스크롤되는 본문(포커스) */
export const card = (title: string, body: string, id = 'body'): Page =>
  ({ elements: [...titleBar(title), text(id, body, { y: TITLE_H + 1, h: H - TITLE_H - 1 })], focus: id });

/** 제목 + 선택 목록(포커스). 탭 → 'list.select' */
export const menu = (title: string, items: string[], selected = 0, id = 'menu'): Page =>
  ({ elements: [...titleBar(title), list(id, items, { selected, y: TITLE_H + 1, h: H - TITLE_H - 1 })], focus: id });

/** 큰 숫자 + 설명 (large 글꼴은 숫자 : % - . / 만) */
export function bigNumber(value: string, caption = '', id = 'num'): Page {
  const els: Element[] = [text(id, value, { font: 'large', align: 'center', valign: 'middle', h: H - (caption ? LINE + 2 : 0) })];
  if (caption) els.push(text(id + '_cap', caption, { y: H - LINE - 1, h: LINE + 1, align: 'center' }));
  return { elements: els };
}

/** 가운데 한 마디 */
export const center = (message: string, id = 'msg'): Page =>
  ({ elements: [text(id, message, { align: 'center', valign: 'middle' })] });
