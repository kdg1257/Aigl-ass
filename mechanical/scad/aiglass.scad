// =====================================================================
//  AiGlass v1 — 제품형 접이식 프레임 + 광학 포드 (WS2)
//  명세: docs/ARCHITECTURE.md v1.3 §6, 치수: hardware/dimensions.md v1
//  좌표(월드): x = 오른쪽(+), y = 앞(+), z = 위(+). 원점 = 두 동공 중간, 각막 정점 평면.
//  출력: openscad -D 'part="front"' -o front.stl aiglass.scad   (build.sh 참고)
//  모든 치수 mm. 부품 도착 후 실측해 아래 파라미터만 고치면 전체가 따라 바뀝니다.
// =====================================================================

part = "assembly";      // assembly | front | brow_R | brow_L | tray_R | tray_L |
                        // temple_R | temple_L | ear_R | ear_L | earcap_R | earcap_L |
                        // rx_insert | lens_dxf | folded
explode = 0;            // 0 = 조립, 1 = 분해도
show_parts = true;      // 조립도에 광학·전자부품 더미 표시
$fn = 40;

// ---------------- 착용자 ----------------
ipd        = 63;        // 동공간 거리 58~70
px         = ipd/2;
head_splay = 8;         // 다리가 PCB 뒤에서 바깥으로 벌어지는 각(°)

// ---------------- 광학 (OPTICS.md 계산과 동일) ----------------
lens_f   = 35;          // 볼록렌즈 초점거리 (Ø25 f35 K9 양볼록 권장, 30~40 허용)
lens_d   = 25;          // 렌즈 지름
lens_ct  = 6.0;         // 렌즈 중심 두께
img_dist = 1500;        // 허상 거리 목표
p_disp   = lens_f*img_dist/(lens_f+img_dist);   // 디스플레이→렌즈 광경로 (≈34.2)
aa       = [21.74, 10.86];                       // OLED 활성영역 (가로=y, 세로=x 방향으로 놓임)
fov_hh   = atan(aa[0]/2/p_disp);                 // 수평 반화각
e        = 21;          // 하프미러 중심의 눈 앞 거리 (도수 인서트 공간 확보)
mz       = 1.5;         // 광축 높이 (동공보다 약간 위)
bs_a     = e*tan(fov_hh) + 1.5;                  // 하프미러 평면 투영 반폭 (≈8.2)
fold_h   = 7.5;         // 접이 거울에서 빔 세로 반폭
lens_x   = px + bs_a + 1.0 + lens_ct/2;          // 렌즈 중심 x
fold_x   = lens_x + lens_ct/2 + 1.0 + fold_h;    // 접이 거울 중심 x
shim_nom = 1.0;         // 초점 심 기본 두께 (0~2 mm로 ±1 mm 초점 조정)
z_aa     = mz + p_disp - (fold_x - lens_x);      // OLED 발광면 높이
tray_lip = 0.8;
z_ct     = z_aa - tray_lip - shim_nom;           // 굴뚝(디스플레이 통로) 윗면

panel    = [26.7, 19.3, 1.4];  // 베어 OLED 유리 (y, x, 두께)
aa_off   = 2.0;                // 활성영역 중심이 유리 중심보다 FPC 반대쪽(바깥)으로
adapter  = [23, 11.5, 3.0];   // OLED 어댑터 PCB (WS1 갱신 23×11.5)

// ---------------- 프레임 ----------------
w          = 1.0;              // 기본 벽 두께 (v1.7 무게 최적화 기본. 튼튼하게: 1.3)
cup_cx     = px + 3;           // 렌즈 구멍 중심 x
cup_W      = 48;  cup_H = 34;  // 앞 렌즈 구멍 (웰링턴형)
band_w     = 4.0;                // 앞판 테 폭
y_ff       = e + 14.7;         // 앞면 y
band_t     = 5; fr = 1.6; fr_n = 5;  // 앞면 라운드                // 앞판 두께 (명세 ≤ 6)
y_fb       = y_ff - band_t;
y_cb       = e - bs_a - 1.3;   // 광학컵 뒤끝
lens_groove_y = y_ff - 2.5;    // 앞 렌즈 홈 (PC 2.0 mm, 안경원 가공)
front_lens_t  = 1.5;
draft      = 0;                // (사출 안 함 — v1.6: MJF/SLA 규칙만)
x_ho       = fold_x + fold_h + 0.8 + w + 0.6;  // 하우징 바깥 x
bs_h       = cup_H + 1.6;      // 하프미러 높이 (홈 0.8씩)
bs_w       = 2*bs_a*sqrt(2) + 1;

// ---------------- 힌지 ----------------
x_h    = x_ho + 1.0;           // 힌지 축 x (= 다리 안쪽면)
y_h    = e - 14.7 - 2.6;       // 힌지 축 y
t_z0   = 5;  t_H = 14;         // 다리 z 범위
t_T    = 7.0;                  // 다리 두께 (명세 ≤ 8)
t_H_end = 11;                  // 귀 쪽 끝 높이 (가늘어짐)
k_r    = 2.8;                  // 너클 반지름
pin_od = 3.0; pin_id = 2.4;    // 황동 파이프 핀 (속으로 배선)
k_gap  = 0.4;          // MJF 조립 틈 권장 ≥0.4

// ---------------- 다리 / PCB ----------------
pcb      = [88, 11, 1.0];   // WS1 2026-12-10: 62→88 mm
pcb_front_y = y_ff - 8.7;      // PCB 앞끝 y (카메라 뒤)
t_wall_o = 1.0;                // 바깥벽(터치 패드) ≤ 1.2
t_wall   = 1.2;
pcb_cav_h = pcb[1] - 0.5;      // PCB 구간 내부 높이 (부품이 가장자리 0.3까지 있음, WS1)
splay_X0 = (y_h - (pcb_front_y - pcb[0])) + 4;   // PCB 뒤에서 꺾임
arm_len  = 100;                // 힌지 → 귀 꺾임
cam_head = [8.5, 8.5, 5.0];
cam_barrel = 7.0;
touch_x  = [27.5, 47, 60.5];  // PCB 기준 터치패드 중심 (WS1 배선 후 갱신, 명세 v1.10)
usb_x    = 37; btn_x = 74; mic_x = 23.4; mic_y = 2.0; spk = [10, 7, 3];
batt     = [4.0, 20, 33];      // 402030 + PCM (두께, 높이, 길이)
batt_swell = 0.5; air_gap = 1.5;

echo(str("p_disp=",p_disp," FOVh=",2*fov_hh," FOVv=",2*atan(aa[1]/2/p_disp),
         " lens_x=",lens_x," fold_x=",fold_x," z_aa=",z_aa," x_ho=",x_ho," x_h=",x_h,
         " y_h=",y_h," bs_w=",bs_w," bs_h=",bs_h));

// =====================================================================
// 2D helpers
// =====================================================================
module rrect(wd, ht, r) { offset(r) square([max(0.01,wd-2*r), max(0.01,ht-2*r)], center=true); }

// 웰링턴형 렌즈 모양 (위가 넓고 아래 모서리 둥금)
module eye2d(grow=0) {
  offset(delta=grow) hull() {
    for (sx=[-1,1]) {
      translate([sx*(cup_W/2-6), cup_H/2-6]) circle(6);
      translate([sx*(cup_W/2-11.5), -cup_H/2+11]) circle(11);
    }
  }
}
// 2D (x,z) 모양을 y 방향으로 압출 (y0→y1), 구배 포함
module y_extrude(y0, y1, sc=1) {
  translate([0, y1, 0]) rotate([90,0,0]) linear_extrude(height=y1-y0, scale=sc) children();
}
module rbox(p0, p1, r=1) {
  hull() for (x=[p0[0]+r,p1[0]-r], y=[p0[1]+r,p1[1]-r], z=[p0[2]+r,p1[2]-r])
    translate([x,y,z]) sphere(r, $fn=16);
}
module box(p0, p1) { translate(p0) cube([p1[0]-p0[0], p1[1]-p0[1], p1[2]-p0[2]]); }

// =====================================================================
// FRONT FRAME (오른쪽 절반 → mirror)
// =====================================================================
module eye_at(grow=0) { translate([cup_cx, 0]) translate([0, mz]) eye2d(grow); }

module front_half_solid() {
  // 앞판 테
  // 앞판 테: 앞면 바깥·안쪽 모서리를 R1.6으로 굴림 (층 근사)
  y_extrude(y_fb, y_ff - fr) eye_at(band_w);
  for (k=[0:fr_n-1]) let(t0=k/fr_n, t1=(k+1)/fr_n, d=fr - fr*sqrt(1 - t1*t1))
    y_extrude(y_ff - fr + fr*t0 - 0.001, y_ff - fr + fr*t1) difference() { eye_at(band_w - d); eye_at(d); }
  // 광학 컵 (구배 1°: 뒤로 갈수록 살짝 커짐 → 앞쪽으로 빠짐)
  // 광학 컵: 하프미러를 잡는 위·아래 벽만 (코 쪽 옆벽은 비워서 무게 절감)
  intersection() {
    y_extrude(y_cb, y_fb + 0.01) eye_at(w);
    box([px - bs_a - 6, y_cb - 1, -50], [x_ho, y_fb + 1, 50]);
  }
  // 하우징: 렌즈 블록 + 접이 거울 + 굴뚝
  difference() {   // 속이 빈 하우징 셸 (두께 w)
    hull() {
      box([lens_x - lens_ct/2 - 1.5, e - lens_d/2 - 1.6, mz - lens_d/2 - 1.6],
          [lens_x + lens_ct/2 + 1.5, e + lens_d/2 + 1.6, mz + cup_H/2 + w]);
      box([fold_x - fold_h - 2, e - 15.0, mz - fold_h - 2.5], [x_ho, e + 15.0, mz + fold_h + 2]);
    }
    hull() {
      box([lens_x - lens_ct/2 - 1.5 + w, e - lens_d/2 - 1.6 + w, mz - lens_d/2 - 1.6 + w],
          [lens_x + lens_ct/2 + 1.5 - w, e + lens_d/2 + 1.6 - w, mz + cup_H/2]);
      box([fold_x - fold_h - 2 + w, e - 15.0 + w, mz - fold_h - 2.5 + w], [x_ho - w, e + 15.0 - w, mz + fold_h + 2 - w]);
    }
  }
  // 렌즈 받침 링
  translate([lens_x, e, mz]) rotate([0,90,0]) difference() {
    cylinder(d=lens_d + 3.0, h=lens_ct + 2.6, center=true, $fn=80);
    cylinder(d=lens_d - 2.5, h=lens_ct + 3, center=true, $fn=80);
  }
  difference() { box([fold_x - aa[1]/2 - 2.0 - w, e - aa[0]/2 - 2.0 - w, mz], [x_ho, e + aa[0]/2 + 2.0 + w, z_ct]);
                box([fold_x - aa[1]/2 - 2.0, e - aa[0]/2 - 2.0, mz - 1], [x_ho - w, e + aa[0]/2 + 2.0, z_ct + 1]); }  // 굴뚝
  // 트레이 고정 보스 (코 쪽)
  for (s=[-1,1]) translate([lens_x - lens_ct/2 - 3.2, e + s*8.5, mz + cup_H/2])
    cylinder(d=4.6, h=z_ct - (mz + cup_H/2));
  // 힌지 너클 연결부 (위·아래 프레임 너클)
  for (zz=[[t_z0, t_z0 + 4.4], [t_z0 + t_H - 4.4, t_z0 + t_H]]) hull() {
    translate([x_h, y_h, zz[0]]) cylinder(r=k_r, h=zz[1]-zz[0]);
    box([x_ho - 4, e - 14.7, zz[0]], [x_ho, e - 12, zz[1]]);
  }
  // 코 받침 (일체형 새들 패드)
  hull() {
    for (yy=[y_cb + 0.5, y_cb + 8]) {
      translate([cup_cx - cup_W/2 + 1.8, yy, mz + 1]) sphere(1.2, $fn=16);
      translate([cup_cx - cup_W/2 - 0.2, yy, mz - 13]) sphere(1.2, $fn=16);
    }
    box([cup_cx - cup_W/2 + 1, y_cb, mz - 14], [cup_cx - cup_W/2 + 2.6, y_cb + 9, mz + 2]);
  }
}

module front_half_cuts() {
  // 렌즈 구멍 (앞판 + 컵 관통)
  y_extrude(y_cb - 1, y_ff + 1) eye_at(0);
  // 앞 렌즈 홈 (V홈 대신 2.2 폭 평홈, 깊이 1.0 — PA12는 휘어서 끼움)
  y_extrude(lens_groove_y - (front_lens_t+0.2)/2, lens_groove_y + (front_lens_t+0.2)/2) eye_at(1.0);
  // 하프미러 홈 (위·아래, 대각선) — 뒤쪽 코 방향 끝이 열려 있어 밀어 넣음
  for (sz=[-1,1]) translate([px, e, mz + sz*(cup_H/2)]) rotate([0,0,45])
    translate([-(bs_w/2 + 6), -0.6, -0.9]) cube([bs_w + 6.5, 1.2, 1.8]);
  // 빔 통로: 하프미러 → 렌즈 → 접이 거울
  box([px + bs_a - 1, e - 11.5, mz - fold_h - 0.5], [fold_x + fold_h + 0.8, e + 11.5, mz + fold_h + 0.5]);
  // 렌즈 홈 + 위에서 떨어뜨려 넣는 슬롯
  translate([lens_x, e, mz]) rotate([0,90,0]) cylinder(d=lens_d + 0.4, h=lens_ct + 0.3, center=true, $fn=80);
  box([lens_x - (lens_ct+0.3)/2, e - (lens_d+0.4)/2, mz], [lens_x + (lens_ct+0.3)/2, e + (lens_d+0.4)/2, mz + cup_H/2 + w + 1]);
  // 접이 거울 홈 (앞·뒤 벽, xz 대각선) + 바깥벽 삽입 슬롯
  translate([fold_x, e, mz]) rotate([0,-45,0]) {
    translate([-(fold_h*sqrt(2) + 0.8), -14.1, -0.6]) cube([2*fold_h*sqrt(2) + 1.6, 28.2, 1.2]);
    translate([0, -14.1, -0.6]) cube([30, 28.2, 1.2]);              // 바깥쪽으로 빠지는 삽입 통로
  }
  // 굴뚝 (접이 거울 → OLED)
  box([fold_x - aa[1]/2 - 2.0, e - aa[0]/2 - 2.0, mz], [fold_x + aa[1]/2 + 2.0, e + aa[0]/2 + 2.0, z_ct + 1]);
  // 트레이 보스 나사 구멍 (M2 셀프탭, PA12 Ø1.7)
  for (s=[-1,1]) translate([lens_x - lens_ct/2 - 3.2, e + s*8.5, mz + cup_H/2 - 1.2]) cylinder(d=1.7, h=10, $fn=16);
  // 힌지 핀 구멍 + 배선 포켓 (위 너클 꼭대기 → 하우징 윗면)
  translate([x_h, y_h, t_z0 + 0.6]) cylinder(d=pin_od + 0.05, h=t_H - 1.2, $fn=32);
  translate([x_h, y_h, t_z0 + t_H - 1.6]) cylinder(d=2.6, h=1.0, $fn=24);
  hull() { translate([x_h, y_h, t_z0 + t_H - 1.6]) cylinder(d=2.6, h=1.0, $fn=24);
           translate([x_ho - 3, e - 12.5, t_z0 + t_H - 1.6]) cylinder(d=2.6, h=1.0, $fn=24); }
  hull() { translate([x_ho - 3, e - 12.5, t_z0 + t_H - 1.6]) cylinder(d=2.6, h=0.1, $fn=24);
           translate([x_ho - 3, e - 12.5, z_ct + 1]) cylinder(d=2.6, h=0.1, $fn=24); }
  // 다리 가운데 너클이 들어갈 틈 (프레임 너클 사이)
  translate([x_h, y_h, t_z0 + 4.4]) cylinder(r=k_r + k_gap + 0.1, h=t_H - 8.8);
  // 다리 코(nose)가 지나갈 공간: 하우징 바깥면 정리
  box([x_ho, e - 16, t_z0 - 1], [x_ho + 20, y_ff + 2, t_z0 + t_H + 1]);
  // 브로우 커버 고정 핀 구멍
  translate([cup_cx - 12, e + 2, mz + cup_H/2 + w - 2.5]) cylinder(d=2.1, h=4, $fn=16);
  translate([fold_x, e - aa[0]/2 - 2.0 - w/2, z_ct - 2.5]) cylinder(d=1.3, h=4, $fn=12);
}

module bridge_solid() {
  // 앞판 브리지 (키홀형)
  difference() {
    y_extrude(y_fb, y_ff) translate([0, mz + cup_H/2 - 2]) rrect(2*(cup_cx - cup_W/2) + 2*band_w + 2, 13, 3);
    y_extrude(y_fb - 1, y_ff + 1) translate([0, mz + cup_H/2 - 9]) circle(r=6.5);
  }
  // 컵 윗면 사이 배선 받침 (구조 보강 겸)
  box([-(cup_cx - cup_W/2 + 0.5), y_cb + 1, mz + cup_H/2], [cup_cx - cup_W/2 + 0.5, y_fb + 0.5, mz + cup_H/2 + w]);
}

module front_frame() {
  difference() {
    union() {
      front_half_solid(); mirror([1,0,0]) front_half_solid();
      bridge_solid();
    }
    front_half_cuts(); mirror([1,0,0]) front_half_cuts();
  }
}

// =====================================================================
// 브로우 커버 (배선 채널 + OLED·어댑터 덮개). 오른쪽 기준, 왼쪽은 mirror
// =====================================================================
cov_top_n = mz + cup_H/2 + w + adapter[2] + 0.6;    // 코 쪽(컵 위) 커버 안쪽 천장
cov_top_t = z_aa + panel[2] + 0.4;                   // 바깥쪽(OLED 위) 커버 안쪽 천장
module brow_cover() {
  zb = mz + cup_H/2 + w;
  difference() {
    union() {
      hull() {   // 코 쪽: 낮은 브로우
        box([0, y_cb + 1, zb], [lens_x - lens_ct/2 - 6, y_fb + 0.2, cov_top_n + w - 1.2]);
        translate([0, y_cb + 2.2, cov_top_n + w - 1.2]) rotate([0,90,0]) cylinder(r=1.2, h=lens_x - lens_ct/2 - 6, $fn=24);
        box([0, y_cb + 2.2, cov_top_n + w - 0.01], [lens_x - lens_ct/2 - 6, y_fb - 2, cov_top_n + w]);
        translate([0, y_ff - 0.4, cov_top_n + w - 1.6]) rotate([0,90,0]) cylinder(r=1.6, h=lens_x - lens_ct/2 - 6, $fn=24);
        box([0, y_fb - 2, zb], [lens_x - lens_ct/2 - 6, y_ff + 1.2, zb + 0.6]);
      }
      hull() {   // 바깥쪽: OLED 위 높은 브로우 (부드럽게 솟음)
        rbox([lens_x - lens_ct/2 - 7, y_cb + 1, zb], [lens_x - 2, y_ff + 1.2, cov_top_n + w], 1.2);
        rbox([fold_x - panel[1]/2 - 1.0, e - 14.7, z_ct - 1.5], [x_ho, y_ff + 1.2, cov_top_t + w], 2.6);
      }
    }
    // 안쪽 공간
    box([-1, y_cb + 1 + w, zb - 1], [lens_x - lens_ct/2 - 6 + 0.01, y_fb - 0.2, cov_top_n]);
    hull() {
      box([lens_x - lens_ct/2 - 7 + w, y_cb + 1 + w, zb - 1], [lens_x, y_fb - 0.2, cov_top_n]);
      box([fold_x - panel[1]/2 - 3.6 + w, e - 14.7 + w, z_ct - 2], [x_ho - w, y_ff - w, cov_top_t]);
    }
    // 프레임 위로 내려앉는 부분 정리
    box([-1, y_fb - 0.2, zb - 5], [x_ho + 1, y_ff + 1, mz + cup_H/2 + band_w - 0.01]);
  }
  // 고정 핀
  translate([cup_cx - 12, e + 2, zb - 2.2]) cylinder(d=2.0, h=2.3, $fn=16);
}

// =====================================================================
// 디스플레이 트레이 (OLED 유리를 아래로 향하게 끼움, ±1.5 정렬 슬롯)
// =====================================================================
module tray() {
  x0 = lens_x - lens_ct/2 - 6.0;  x1 = x_ho - 0.8;
  difference() {
    union() {
      box([fold_x - aa[1]/2 - 2.0 - 1.6 - 1.5, e - panel[0]/2 - 1.2, 0], [x1, e + panel[0]/2 + 1.2, tray_lip + panel[2]*0.6]);
      hull() for (s=[-1,1]) translate([x0 + 0.5, e + s*8.5, 0]) cylinder(d=7.5, h=tray_lip + 0.4);
      box([x0 + 0.5, e - 5, 0], [fold_x - aa[1]/2 - 4, e + 5, tray_lip + 0.4]);
    }
    // OLED 유리 포켓 (활성영역 창은 관통)
    translate([fold_x + aa_off - panel[1]/2 - aa_off*2, 0, 0]);
    box([fold_x - aa_off - panel[1]/2 + aa_off - 0.15, e - panel[0]/2 - 0.15, tray_lip],
        [fold_x - aa_off + panel[1]/2 + aa_off + 0.15, e + panel[0]/2 + 0.15, 5]);
    box([fold_x - aa[1]/2 - 0.3, e - aa[0]/2 - 0.3, -1], [fold_x + aa[1]/2 + 0.3, e + aa[0]/2 + 0.3, 5]);
    // FPC 출구 (코 쪽)
    box([fold_x - panel[1]/2 - 3, e - 8.5, tray_lip], [fold_x - panel[1]/2 + 0.1, e + 8.5, 5]);
    // 정렬 구멍 Ø5 (M2 나사 + M2 DIN9021 와셔 → ±1.5 mm)
    for (s=[-1,1]) translate([x0 + 0.5, e + s*8.5, -1]) cylinder(d=5.0, h=5, $fn=24);
  }
}

// =====================================================================
// TEMPLE (다리). 로컬 좌표: X = 힌지 축에서 뒤쪽 거리, Y = 바깥 방향(안쪽면=0), z = 월드 z
// =====================================================================
function bendY(X) = X <= splay_X0 ? 0 : (X - splay_X0)*tan(head_splay);
module tsec(X, ht=t_H, th=t_T, z0=t_z0, r=2.0, grow=0) {
  translate([X, bendY(X) + th/2, z0 + ht/2]) rotate([90,0,90])
    linear_extrude(0.01) offset(delta=grow) rrect(th, ht, r);
}
nose_X = -(y_ff - y_h);       // 코 앞면 (음수 = 힌지보다 앞)
cam_X  = nose_X;
pcb_X0 = -(pcb_front_y - y_h);
module temple_shell_outer(right=true) {
  // 코 (카메라 블록, 국부 두께 10)
  // 좌우 모두 같은 코 블록 (대칭 디자인; 왼쪽은 장식 링만)
  hull() { tsec(nose_X, th=10.0, r=3.0); tsec(nose_X + 11, th=10.0, r=2.6); }
  hull() { tsec(nose_X + 11, th=10.0, r=2.6); tsec(4, r=2.0); }
  hull() { tsec(4); tsec(splay_X0); }
  // 귀 쪽으로 가늘어짐 (윗선은 수평 유지)
  hull() { tsec(splay_X0); tsec(arm_len, ht=t_H_end, z0=t_z0 + t_H - t_H_end, r=1.8); }
}
module temple_cavity(right=true) {
  // 메인 공간: 안쪽벽 1.2, 바깥벽 1.0, 위아래 1.2
  ti = t_T - t_wall - t_wall_o;
  cz0 = t_z0 + (t_H - pcb_cav_h)/2;
  hull() {
    translate([0, t_wall, 0]) tsec(nose_X + 9.6, ht=pcb_cav_h, th=ti, z0=cz0, r=0.4);
    translate([0, t_wall, 0]) tsec(splay_X0, ht=pcb_cav_h, th=ti, z0=cz0, r=0.4);
  }
  hull() {
    translate([0, t_wall, 0]) tsec(splay_X0, ht=pcb_cav_h, th=ti, z0=cz0, r=0.4);
    translate([0, t_wall, 0]) tsec(arm_len + 1, ht=t_H_end - 2*t_wall, th=ti, z0=t_z0 + t_H - t_H_end + t_wall, r=0.4);
  }
  // PCB 홈 (바깥벽 모서리, 폭 1.05 × 깊이 0.35) — 다리 뒤끝에서 밀어 넣음
  hull() for (X=[pcb_X0 - 1, arm_len + 1])
    translate([X, t_T - t_wall_o - pcb[2] - 0.05, t_z0 + (t_H - pcb[1])/2 - 0.1]) cube([0.01, pcb[2] + 0.1, pcb[1] + 0.2]);
  // 코 안 카메라 FPC 통로 (높이 12.4, 벽 0.8)
  hull() {
    translate([0, 0.8, 0]) tsec(nose_X + 6, ht=12.4, th=ti + 0.4, z0=t_z0 + 0.8, r=0.4);
    translate([0, 0.8, 0]) tsec(pcb_X0 + 10, ht=12.4, th=ti + 0.4, z0=t_z0 + 0.8, r=0.4);
  }
}
module temple(right=true) {
  ci = t_H - 2*t_wall;
  difference() {
    union() {
      temple_shell_outer(right);
      // 가운데 너클 (다리 쪽)
      translate([0, 0, t_z0 + 4.4 + k_gap]) cylinder(r=k_r, h=t_H - 8.8 - 2*k_gap);
    }
    temple_cavity(right);
    // 프레임 너클 회전 공간
    for (zz=[[t_z0 - 1, t_z0 + 4.4 + k_gap], [t_z0 + t_H - 4.4 - k_gap, t_z0 + t_H + 1]])
      translate([0, 0, zz[0]]) cylinder(r=k_r + k_gap + 0.1, h=zz[1]-zz[0]);
    // 핀 구멍 + 배선 원호 포켓(핀 옆창과 마주봄, 110°)
    translate([0, 0, t_z0]) cylinder(d=pin_od + 0.25, h=t_H, $fn=32);
    translate([0, 0, t_z0 + t_H/2 - 1.1]) rotate([0,0,-20]) rotate_extrude(angle=120, $fn=40)
      translate([pin_od/2, 0]) square([1.6, 2.2]);
    translate([0, 0, t_z0 + t_H/2 - 1.1]) rotate([0,0,-10]) cube([6, 1.6, 2.2]);
    if (!right) {   // 왼쪽 코: 카메라 자리와 같은 위치의 장식 링 홈 (대칭)
      translate([cam_X - 1, 5.15, t_z0 + t_H/2 + 0.15]) rotate([0,90,0]) difference() { cylinder(d=cam_barrel + 0.4, h=1.6, $fn=48); cylinder(d=cam_barrel - 2.2, h=2, $fn=48); }
    }
    if (right) {
      // 카메라 헤드 포켓 + 렌즈 창 + 촬영 LED
      translate([cam_X + 1.0, 5.0 - cam_head[0]/2, t_z0 + t_H/2 - cam_head[1]/2])
        cube([cam_head[2] + 0.3, cam_head[0] + 0.3, cam_head[1] + 0.3]);
      translate([cam_X - 1, 5.15, t_z0 + t_H/2 + 0.15]) rotate([0,90,0]) cylinder(d=cam_barrel + 0.4, h=3, $fn=48);
      translate([cam_X - 1, 5.15, t_z0 + t_H - 1.6]) rotate([0,90,0]) cylinder(d=1.2, h=3, $fn=16);
      // 터치 표시: 바깥면 오목한 점 3개 (Ø4, 깊이 0.5: MJF 최소 디테일)
      for (tx = touch_x) translate([pcb_X0 + tx, t_T + 0.0, t_z0 + t_H/2]) rotate([-90,0,0]) cylinder(d=4, h=1, center=true);
      // 마이크 구멍 (바깥면 아래)
      translate([pcb_X0 + mic_x, t_T - 1.5, t_z0 + (t_H - pcb[1])/2 + mic_y])   /* MK1 PCB 기준 (23.4, 아래 변에서 2.0), 명세 dimensions.md */ rotate([-90,0,0]) cylinder(d=1.0, h=3, $fn=12);
      // USB-C (아래면)
      translate([pcb_X0 + usb_x - 4.6, t_T - t_wall_o - 1.0 - 3.4, t_z0 - 1]) cube([9.2, 3.4, 3]);
      translate([pcb_X0 + usb_x - 6, t_T - t_wall_o - 1.0 - 5.2, t_z0 - 1]) cube([12, 5.2, 1.6]);
      // 전원 버튼 (위면, 플렉서 탭: U자 슬릿)
      translate([pcb_X0 + btn_x, 0, t_z0 + t_H - t_wall - 0.5]) difference() {
        translate([-3, 1.2, 0]) cube([6, 4.6, 2]);
        translate([-2.2, 1.7, -1]) cube([4.4, 3.6, 4]);
      }
      // 스피커 (귀 쪽, 안쪽면 그릴)
      translate([arm_len - 14, bendY(arm_len - 14), t_z0 + t_H/2]) {
        translate([-spk[0]/2, t_wall - 0.01, -spk[1]/2]) cube([spk[0], spk[2] + 0.2, spk[1]]);
        for (i=[-3:3], j=[-1:1]) translate([i*1.3, -0.5, j*1.8]) rotate([-90,0,0]) cylinder(d=1.0, h=2, $fn=8);
      }
    }
    // 귀걸이 결합부 나사
    translate([arm_len - 4, bendY(arm_len - 4) + t_T/2, t_z0 - 1]) cylinder(d=1.4, h=4, $fn=12);
  }
  // (PCB 고정: 바깥벽 모서리 홈 + 뒤끝 폼 조각. 안쪽 리브 없음 — WS1 요청)
}

// 귀걸이부 (배터리) — 다리 끝에 꽂아 나사 1개
module ear_piece(right=true) {
  bt = batt[0] + batt_swell + 2*w + air_gap;     // 두께
  bh = batt[1] + batt_swell + 2*w;               // 높이
  X0 = arm_len - 6;
  Y0 = bendY(arm_len);
  difference() {
    union() {
      // 다리 끝에 끼워지는 혀
      translate([X0, Y0 + t_wall + 0.15, t_z0 + t_H - t_H_end + t_wall + 0.15]) cube([7, t_T - t_wall - t_wall_o - 0.3, t_H_end - 2*t_wall - 0.3]);
      // 귀 뒤로 내려가는 배터리 포드
      hull() {
        translate([arm_len, Y0 + t_T/2, t_z0 + t_H - t_H_end/2]) rotate([90,0,90]) linear_extrude(0.01) rrect(t_T, t_H_end, 1.8);
        translate([arm_len + 12, Y0 + t_T/2 + 0.8, t_z0 + t_H/2 - 6]) rotate([0,40,0]) rotate([90,0,90]) linear_extrude(0.01) rrect(bt, bh, 3);
      }
      hull() {   // 앞 hull과 1 mm 겹치게 시작 (면 공유 → 비다양체 방지)
        translate([arm_len + 12 - cos(40), Y0 + t_T/2 + 0.8, t_z0 + t_H/2 - 6 + sin(40)]) rotate([0,40,0]) rotate([90,0,90]) linear_extrude(0.01) rrect(bt, bh, 3);
        translate([arm_len + 12 + 30*cos(40), Y0 + t_T/2 + 0.8, t_z0 + t_H/2 - 6 - 30*sin(40)]) rotate([0,40,0]) rotate([90,0,90]) linear_extrude(0.01) rrect(bt - 0.6, bh - 2, 3);
      }
    }
    // 배터리 포켓 (안쪽으로 열림 → earcap으로 닫음)
    translate([arm_len + 12, Y0 + t_T/2 + 0.8, t_z0 + t_H/2 - 6]) rotate([0,40,0])
      translate([-1.13, -bt/2 - 1, -(batt[1] + batt_swell)/2]) cube([batt[2] + 2.27, batt[0] + batt_swell + air_gap + 1 + 0.01 + 0.6, batt[1] + batt_swell]);
    // 배선 통로
    translate([X0 - 1, Y0 + t_T/2, t_z0 + t_H/2]) rotate([0,90,0]) cylinder(d=2.4, h=22, $fn=16);
    translate([arm_len - 4, Y0 + t_T/2, t_z0 - 1]) cylinder(d=1.7, h=20, $fn=12);
  }
}
module ear_cap() {   // 배터리 포켓 덮개 + 머리 쪽 공기층 리브
  bh = batt[1] + batt_swell; Y0 = bendY(arm_len);
  translate([arm_len + 12, Y0 + t_T/2 + 0.8, t_z0 + t_H/2 - 6]) rotate([0,40,0]) {
    translate([-0.8, -(batt[0] + batt_swell + 2*w + air_gap)/2, -bh/2 - 0.0]) cube([batt[2] + 1.6, w, bh]);
    for (i=[2:8:30]) translate([i, -(batt[0] + batt_swell + 2*w + air_gap)/2 + w, -bh/2 + 1]) cube([1.0, air_gap, bh - 2]);
  }
}

// 다리 배치: 힌지 축 기준, fold = 0(펼침) ~ 90(접힘)
module place_temple(right=true, fold=0) {
  if (right) translate([x_h, y_h, 0]) rotate([0,0,-90 - fold]) children();
  else mirror([1,0,0]) translate([x_h, y_h, 0]) rotate([0,0,-90 - fold]) children();
}

// =====================================================================
// 도수 인서트 (선택) — 컵 뒤끝에 클립, 안경원에서 렌즈 가공(DXF)
// =====================================================================
rx_y = y_cb - 2.2;
module rx_insert() {
  for (sx=[-1,1]) difference() {
    y_extrude(rx_y - 1.5, rx_y + 1.5) translate([sx*cup_cx, mz]) eye2d(-3);
    y_extrude(rx_y - 2, rx_y + 2) translate([sx*cup_cx, mz]) eye2d(-5);
    y_extrude(rx_y - 0.8, rx_y + 0.8) translate([sx*cup_cx, mz]) eye2d(-4.2);   // 렌즈 홈 1.6
  }
  // 코 브리지 + 클립 (컵 위 뒤끝에 걸림)
  y_extrude(rx_y - 1.5, rx_y + 1.5) translate([0, mz + cup_H/2 - 6]) rrect(2*(cup_cx - cup_W/2) + 8, 4, 1.5);
  for (sx=[-1,1]) translate([sx*cup_cx - 4, rx_y - 1.5, mz + cup_H/2 - 3.5]) {
    cube([8, 1.5, 5.2]);
    translate([0, 0, 3.9]) cube([8, 4.5, 1.3]);
  }
}

// =====================================================================
// 광학·전자 더미 (조립도용)
// =====================================================================
module dummies(right=true) {
  // 앞 렌즈 (PC)
  color([0.2,0.25,0.3,0.25]) y_extrude(lens_groove_y - 1, lens_groove_y + 1) eye_at(0.8);
  // 하프미러
  color([0.75,0.85,0.95,0.45]) translate([px, e, mz]) rotate([0,0,45]) cube([bs_w, 1.0, bs_h], center=true);
  // 렌즈
  color([0.8,0.95,1,0.5]) translate([lens_x, e, mz]) rotate([0,90,0]) cylinder(d=lens_d, h=lens_ct, center=true);
  // 접이 거울
  color([0.85,0.85,0.9]) translate([fold_x, e, mz]) rotate([0,-45,0]) cube([2*fold_h*sqrt(2), 27, 1.0], center=true);
  // OLED 유리 + 활성영역(초록)
  translate([fold_x - aa_off, e, z_aa + panel[2]/2]) color([0.1,0.1,0.12]) cube([panel[1], panel[0], panel[2]], center=true);
  translate([fold_x, e, z_aa - 0.01]) color([0.2,1,0.4]) cube([aa[1], aa[0], 0.05], center=true);
  // 어댑터 PCB
  color([0.1,0.4,0.15]) translate([cup_cx - 17, e - adapter[1]/2, mz + cup_H/2 + w]) cube([adapter[0], adapter[1], 1.0]);
}
module temple_dummies() {
  color([0.1,0.45,0.2]) translate([pcb_X0, t_T - t_wall_o - pcb[2], t_z0 + (t_H - pcb[1])/2]) cube([pcb[0], pcb[2], pcb[1]]);
  color([0.15,0.15,0.15]) translate([cam_X + 1.0, 5.0 - cam_head[0]/2, t_z0 + t_H/2 - cam_head[1]/2]) cube([cam_head[2], cam_head[0], cam_head[1]]);
}

// =====================================================================
// 2D 렌즈 DXF (안경원 가공용, 앞 렌즈 = 홈 깊이 0.8 포함)
// =====================================================================
module lens_dxf() {
  translate([-cup_cx, 0]) eye2d(0.8);   // 오른쪽
  translate([ cup_cx, 0]) eye2d(0.8);   // 왼쪽 (같은 모양)
  translate([-cup_cx, -50]) eye2d(-4.2 + 0.7);  // 도수 인서트 렌즈
  translate([ cup_cx, -50]) eye2d(-4.2 + 0.7);
}

// =====================================================================
// 파트 선택
// =====================================================================
C_FRAME = [0.10,0.10,0.11];
C_COVER = [0.55,0.38,0.22];   // 브로우 커버 (투톤 — 토터스/브라운)
module assembly(fold=0) {
  color(C_FRAME) front_frame();
  color(C_COVER) translate([0,0,explode*14]) { brow_cover(); mirror([1,0,0]) brow_cover(); }
  color([0.25,0.25,0.25]) translate([0,0,z_ct + explode*8]) { tray(); mirror([1,0,0]) tray(); }
  for (r=[true,false]) place_temple(r, r ? fold : fold*0.85) translate([explode*20, 0, 0]) {
    color(C_FRAME) temple(r);
    color(C_FRAME) ear_piece(r);
    color(C_COVER) ear_cap();
    if (show_parts && r) temple_dummies();
  }
  if (show_parts) { dummies(); mirror([1,0,0]) dummies(); }
  color([0.4,0.4,0.42]) translate([0, -explode*20, 0]) rx_insert();
}

if (part == "assembly") assembly(0);
else if (part == "folded") assembly(88);
else if (part == "front") front_frame();
else if (part == "brow") { brow_cover(); mirror([1,0,0]) brow_cover(); }
else if (part == "brow_R") brow_cover();
else if (part == "brow_L") mirror([1,0,0]) brow_cover();
else if (part == "tray_R") tray();
else if (part == "tray_L") mirror([1,0,0]) tray();
else if (part == "temple_R") temple(true);
else if (part == "temple_L") mirror([0,1,0]) temple(false);
else if (part == "ear_R") ear_piece(true);
else if (part == "ear_L") mirror([0,1,0]) ear_piece(false);
else if (part == "earcap_R") ear_cap();
else if (part == "earcap_L") mirror([0,1,0]) ear_cap();
else if (part == "rx_insert") rx_insert();
else if (part == "lens_dxf") lens_dxf();

// ---- 렌더용 그룹 (월드 좌표, Blender 렌더 스크립트가 사용) ----
module grp_black(fold=0) {
  front_frame();
  translate([0,0,z_ct]) { tray(); mirror([1,0,0]) tray(); }
  for (r=[true,false]) place_temple(r, r ? fold : fold*0.85) { temple(r); ear_piece(r); }
}
module grp_accent(fold=0) {
  brow_cover(); mirror([1,0,0]) brow_cover();
  for (r=[true,false]) place_temple(r, r ? fold : fold*0.85) ear_cap();
}
module grp_glass() { for (m=[0,1]) mirror([m,0,0]) y_extrude(lens_groove_y - front_lens_t/2, lens_groove_y + front_lens_t/2) eye_at(0.8); }
module grp_mirror() { for (m=[0,1]) mirror([m,0,0]) translate([px, e, mz]) rotate([0,0,45]) cube([bs_w, 1.0, bs_h], center=true); }
module grp_cam() { place_temple(true, 0) translate([cam_X - 0.6, 5.15, t_z0 + t_H/2 + 0.15]) rotate([0,90,0]) cylinder(d=cam_barrel, h=1.2, $fn=48); }
module grp_metal() {   // 렌더용: 카메라 링·왼쪽 장식 링 (실물은 은색 도색 또는 알루미늄 스티커 링)
  for (r=[true,false]) place_temple(r, 0) translate([cam_X - 0.25, 5.15, t_z0 + t_H/2 + 0.15]) rotate([0,90,0])
    difference() { cylinder(d=cam_barrel + 0.3, h=1.4, $fn=48); translate([0,0,-1]) cylinder(d=cam_barrel - 2.0, h=4, $fn=48); }
}
rfold = 0;
if (part == "g_black")  grp_black(rfold);
if (part == "g_accent") grp_accent(rfold);
if (part == "g_glass")  grp_glass();
if (part == "g_mirror") grp_mirror();
if (part == "g_cam")    grp_cam();
if (part == "g_metal")  grp_metal();
