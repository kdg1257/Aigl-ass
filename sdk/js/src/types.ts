/** AiGlass Hub 프로토콜 v1 타입 — sdk/PROTOCOL.md 와 1:1 */

export type Permission = 'display' | 'input' | 'mic' | 'camera' | 'imu' | 'notify' | 'dashboard' | 'sound' | 'ai';
export type Gesture = 'tap' | 'double' | 'long_start' | 'long_end' | 'swipe_fwd' | 'swipe_back';
export type IconName =
  | 'mic' | 'camera' | 'battery' | 'wifi' | 'check' | 'cross' | 'up' | 'down' | 'left' | 'right'
  | 'play' | 'pause' | 'stop' | 'star' | 'heart' | 'bell' | 'clock' | 'music' | 'msg' | 'home'
  | 'gear' | 'warn' | 'info' | 'dot' | 'pin' | 'sun' | 'cloud' | 'rain';

export interface BoxProps {
  x?: number; y?: number; w?: number; h?: number;
  border?: 0 | 1; round?: number; pad?: number;
  opaque?: boolean; invert?: boolean; hidden?: boolean;
}

export interface TextProps extends BoxProps {
  text?: string;
  /** normal = 한글 12 px(줄 간격 12) · large = 숫자 전용 35 px (0-9 : % - . / 공백) */
  font?: 'normal' | 'large';
  align?: 'left' | 'center' | 'right';
  valign?: 'top' | 'middle' | 'bottom';
  scroll?: number;
}
export interface ListProps extends BoxProps { items?: string[]; selected?: number }
export interface ImageProps extends BoxProps { data?: string; iw?: number; ih?: number }
export interface ProgressProps extends BoxProps { value?: number }
export interface IconProps extends BoxProps { name?: IconName | string }

export type Element =
  | ({ id: string; type: 'text' } & TextProps)
  | ({ id: string; type: 'list' } & ListProps)
  | ({ id: string; type: 'image' } & ImageProps & { data: string })
  | ({ id: string; type: 'progress' } & ProgressProps)
  | ({ id: string; type: 'icon' } & IconProps);

/** display.update 의 한 항목: id + 바꿀 필드 */
export type ElementUpdate = { id: string } & TextProps & ListProps & ImageProps & ProgressProps & IconProps;

export interface MenuItem { id: string; label: string }

export interface Page {
  elements: Element[];
  focus?: string | null;
  menu?: MenuItem[];
  raw?: boolean;
}

export interface DeviceInfo {
  model: string; fw: string; name: string;
  display: { w: number; h: number; eyes: number };
  caps: string[]; lang: string; tz: string;
}

export interface DeviceStatus {
  model: string; fw: string; name: string; batt: number; charging: boolean; worn: boolean;
  temp_c: number; rssi: number; time: number; lang: string; tz: string;
}

export type LifecycleReason = 'launch' | 'home' | 'exit' | 'app' | 'system' | 'replaced';

export interface EventMap {
  input: { t: 'input'; g: Gesture; pad?: 0 | 1 | 2 };
  head: { t: 'head'; state: 'up' | 'down' };
  'list.move': { t: 'list.move'; id: string; index: number };
  'list.select': { t: 'list.select'; id: string; index: number; item: string };
  'text.scroll': { t: 'text.scroll'; id: string; top: number; lines: number; visible: number; edge: 'top' | 'bottom' | null };
  'menu.select': { t: 'menu.select'; id: string };
  lifecycle: { t: 'lifecycle'; state: 'foreground' | 'background'; reason: LifecycleReason };
  'device.status': { t: 'device.status'; batt: number; charging: boolean; worn: boolean };
  imu: { t: 'imu'; ax: number; ay: number; az: number };
  'mic.stopped': { t: 'mic.stopped'; reason: string };
  close: { t: 'close'; code?: number; reason?: string };
}
export type EventName = keyof EventMap;

export type ErrorCode =
  | 'bad_request' | 'unknown_type' | 'version' | 'unauthorized' | 'not_permitted' | 'not_foreground'
  | 'busy' | 'rate_limited' | 'too_large' | 'not_found' | 'bad_pin' | 'locked' | 'unsupported' | 'internal';
