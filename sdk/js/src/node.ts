/** Node 전용 도우미: 파일 토큰 저장, 터미널 PIN 입력.  import { fileTokenStore, terminalPin } from '@aiglass/sdk/node' */
import { mkdirSync, readFileSync, renameSync, writeFileSync } from 'node:fs';
import { homedir } from 'node:os';
import { dirname, join } from 'node:path';
import { createInterface } from 'node:readline/promises';
import type { PinPrompt, TokenStore } from './client.js';

/** 기본 ~/.config/aiglass/tokens.json (Python SDK 와 같은 파일) */
export function fileTokenStore(path = process.env.AIGLASS_TOKENS ?? join(homedir(), '.config', 'aiglass', 'tokens.json')): TokenStore {
  const load = (): Record<string, string> => { try { return JSON.parse(readFileSync(path, 'utf8')); } catch { return {}; } };
  return {
    get: (k) => load()[k] ?? null,
    set: (k, t) => {
      const d = load();
      if (t) d[k] = t; else delete d[k];
      mkdirSync(dirname(path), { recursive: true });
      writeFileSync(path + '.tmp', JSON.stringify(d, null, 1), { mode: 0o600 });
      renameSync(path + '.tmp', path);
    },
  };
}

export const terminalPin: PinPrompt = async (req) => {
  const rl = createInterface({ input: process.stdin, output: process.stdout });
  try {
    const extra = req.attemptsLeft !== undefined ? ` (남은 횟수 ${req.attemptsLeft})` : '';
    return (await rl.question(`안경 화면에 보이는 ${req.digits}자리 PIN${extra}: `)).trim();
  } finally { rl.close(); }
};
