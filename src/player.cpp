// Player controller, handgun, bullet time and gameplay camera.
#include "game.h"
static float camLook = 0, zoomA = 1; static float stuckAmmoT = 0;
static void setBT(bool on) { if (G.bt == on) return; G.bt = on; snd(on ? S_BTIN : S_BTOUT, 0.8f); }
static void fire(Char& c) {
    P.mag--; SV.time += 0; P.shotCd = 0.135f; V2 d; V2 m = muzzle(c, &d); V2 want = In.aim - m; float e = len(want) > 0.5f ? wrapA(atan2f(want.y, want.x) - atan2f(d.y, d.x)) : 0; float a = atan2f(d.y, d.x) + (fabsf(e) < 0.2f ? e : 0);
    if (S.aimAssist) { float best = 0.13f, ba = a; for (auto& q : W.chars) if (q->kind != K_PLAYER && q->kind != K_NPC && !q->dead) for (int p : {HEAD, CHEST}) { V2 k = q->pos(p) - m; if (len(k) > 12 || !los(m, q->pos(p))) continue; float x = wrapA(atan2f(k.y, k.x) - a); if (fabsf(x) < fabsf(best)) { best = x; ba = a + x; } } a = ba; }
    a += rnd(-1, 1) * P.spread; d = v2(cosf(a), sinf(a)); V2 from = c.pos(CHEST) + v2(0, 0.16f); b2RayResult r = rayWorld(from, m, C_WORLD | C_DOOR); if (r.hit) m = r.point - d * 0.1f;
    shootBullet(m, d, false, 34, 95); c.recoil = std::min(1.6f, c.recoil + 1); V2 k = d * -1.f; b2Body_ApplyLinearImpulseToCenter(c.body[HAND1], (k + v2(0, 0.5f)) * 2.6f, true); b2Body_ApplyLinearImpulseToCenter(c.body[CHEST], k * 13, true); b2Body_ApplyAngularImpulse(c.body[HAND1], c.dir * 0.09f, true);
    P.spread = std::min(0.13f, P.spread + 0.032f); G.cam.kick = 0.10f; G.cam.kickDir = k; shake(0.16f); snd(S_SHOT, 0.9f, rnd(0.96f, 1.04f)); makeNoise(m, 22); flashLight(m + d * 0.2f, hex(0xffc874), 6.5f, 2.4f, 0.075f); part(PT_FLASH, m + d * 0.10f, d, hex(0xfff2c0), 0.13f, 0.05f); part(PT_FLASH, m + d * 0.26f, d, hex(0xffb84a), 0.08f, 0.045f); burst(PT_SPARK, m, d, 6, 0.6f, 7, hex(0xffcf70), 0.02f, 0.12f); part(PT_SMOKE, m, d * 0.8f + v2(0, 0.3f), hex(0xb8bcc4, 70), 0.05f, 0.9f);
    V2 ej = c.pos(HAND1) + d * 0.08f; part(PT_CASING, ej, v2(-c.dir * rnd(1, 2), rnd(2, 3.4f)), hex(0xd8a93c), 0.045f, 5);
}
void playerUpdate(float dt, float rdt) {
    Char& c = *W.pl(); if (c.dead) return; P.shotCd -= dt; P.hurtT += dt; P.shoveCd -= dt; P.spread = damp(P.spread, In.held[A_FOCUS] ? 0.002f : 0.012f + 0.006f * fabsf(c.vel().x), 7, dt);
    c.strengthMul = 1; V2 sho = c.pos(CHEST) + v2(0, 0.16f); V2 ad = In.aim - sho; float mx = (In.held[A_RIGHT] ? 1.f : 0) - (In.held[A_LEFT] ? 1.f : 0); if (P.lock) mx = 0; bool spr = In.held[A_SPRINT] && mx != 0 && !In.held[A_FOCUS] && !In.held[A_SHOOT] && c.grounded && !P.reloading; P.focus = damp(P.focus, In.held[A_FOCUS] && P.gun ? 1.f : 0.f, 9, rdt);
    c.crouch = In.held[A_CROUCH] && !P.lock; if (c.grounded) c.speedMul = damp(c.speedMul, spr ? 1.f : 0.f, 8, dt); float sp = lerpf(3.5f, 5.9f, c.speedMul); if (In.held[A_FOCUS] && P.gun) sp = 2.0f; if (c.crouchA > 0.5f) sp = 1.7f; if (mx * c.dir < 0 && P.gun && !spr) sp *= 0.78f; c.moveX = mx * sp;
    bool canAim = P.gun && !spr && !P.reloading; c.armed = P.gun; c.aiming = canAim && !P.lock; if (!P.lock) { if (spr) c.dir = (int)sgn(mx); else if (P.gun) { if (fabsf(ad.x) > 0.12f) c.dir = (int)sgn(ad.x); } else if (mx != 0) c.dir = (int)sgn(mx); }
    float t = atan2f(ad.y, ad.x); c.aimAng = t; float la = c.dir > 0 ? t : wrapA(PI - t) * -1.f; c.lookAng = P.gun || fabsf(ad.x) > 0.1f ? clampf(la, -0.5f, 0.5f) : 0;
    if (!P.lock && In.pressed[A_JUMP]) { if (In.held[A_CROUCH] && c.onPlat) { c.dropT = 0.35f; c.grounded = false; } else jump(c, 6.15f); } if (In.held[A_CROUCH] && c.onPlat && In.pressed[A_CROUCH] && fabsf(mx) < 0.1f) {}
    if (!In.held[A_JUMP] && !c.grounded && c.vel().y > 2.6f && c.jumpT < 0.1f) for (int i : {CHEST, PELVIS, HEAD}) b2Body_ApplyForceToCenter(c.body[i], v2(0, -14 * b2Body_GetMass(c.body[i])), true);
    // reload: free hand travels to the magazine and back
    if (P.reloading) { float was = P.reloadT; P.reloadT += dt; float q = P.reloadT / 1.25f; V2 h = c.pos(HAND1); c.handOn[1] = true; c.handT[1] = sho + v2(c.dir * 0.34f, -0.06f); c.handOn[0] = true; V2 belt = c.pos(PELVIS) + v2(c.dir * 0.08f, 0.02f); c.handT[0] = q < 0.25f ? lerpv(h, belt, smooth(q / 0.25f)) : q < 0.55f ? belt : lerpv(belt, h + v2(0, -0.08f), smooth((q - 0.55f) / 0.25f)); if (was < 0.18f && P.reloadT >= 0.18f) { snd(S_RELOAD1, 0.7f); part(PT_MAG, h - v2(0, 0.08f), v2(0, -1), hex(0x2a2d34), 0.09f, 5); } if (was < 0.98f && P.reloadT >= 0.98f) snd(S_RELOAD2, 0.8f);
        if (P.reloadT >= 1.25f) { int n = std::min(P.magSize - P.mag, P.reserve); P.mag += n; P.reserve -= n; P.reloading = false; c.handOn[0] = c.handOn[1] = false; } if (c.down) { P.reloading = false; c.handOn[0] = c.handOn[1] = false; } }
    else if (P.shoveCd <= 0.32f) c.handOn[0] = c.handOn[1] = false;
    if (c.down || P.lock) { if (P.lock) setBT(false); } else {
        if (P.gun && In.pressed[A_RELOAD] && !P.reloading && P.mag < P.magSize && P.reserve > 0) { P.reloading = true; P.reloadT = 0; }
        if (P.gun && !P.reloading && In.pressed[A_SHOOT] && P.shotCd <= 0) { if (P.mag > 0) fire(c); else { snd(S_DRY, 0.8f); P.shotCd = 0.2f; if (P.reserve > 0) { P.reloading = true; P.reloadT = 0; } else { P.emptyT = 2; } } }
        if (In.pressed[A_SHOVE] && P.shoveCd <= 0 && c.grounded) { P.shoveCd = 0.7f; snd(S_SWING, 0.6f); c.handOn[0] = c.handOn[1] = true; c.handT[0] = c.handT[1] = sho + v2(c.dir * 0.62f, -0.05f); b2Body_ApplyLinearImpulseToCenter(c.body[CHEST], v2(c.dir * 40, 0), true);
            for (auto& e : W.chars) if (e->kind != K_PLAYER && e->kind != K_NPC && !e->dead && !e->down) { V2 d = e->pos(CHEST) - c.pos(CHEST); if (d.x * c.dir > -0.1f && d.x * c.dir < 1.15f && fabsf(d.y) < 0.9f) { hitChar(*e, CHEST, 9, v2(c.dir * 125, 40), e->pos(CHEST), &c); if (e->shield) e->balance -= 0.4f; sndAt(S_PUNCH, e->pos(), 0.9f); shake(0.2f); } } for (auto& g : W.glass) if (!g->broken && !g->open && (g->x - c.pos().x) * c.dir > 0 && fabsf(g->x - c.pos().x) < 0.9f && g->y0 < c.pos().y) breakGlass(*g, c.pos(CHEST), v2((float)c.dir, 0)); for (auto& q : W.props) if (!q->gone) { V2 d = b2Body_GetPosition(q->body) - c.pos(PELVIS); if (d.x * c.dir > 0 && d.x * c.dir < 1.1f && fabsf(d.y) < 1) hitProp(*q, 6, v2(c.dir * std::min(60.f, b2Body_GetMass(q->body) * 4.5f), 10), b2Body_GetPosition(q->body) + v2(0, 0.2f)); } }
    }
    P.emptyT -= rdt; if (P.gun && P.mag + P.reserve == 0) { stuckAmmoT += dt; if (stuckAmmoT > 9 && W.tension > 0) { stuckAmmoT = 0; P.reserve += 6; toast("Found 6 loose rounds in your coat pocket"); snd(S_PICK, 0.7f); } } else stuckAmmoT = 0;
    // bullet time
    if (!P.lock && In.pressed[A_BULLET]) { if (G.bt) setBT(false); else if (P.energy >= 20) setBT(true); else { snd(S_DRY, 0.5f, 0.6f); toast("Not enough focus"); } } if (G.bt) { P.energy -= rdt * 21; if (P.energy <= 0) { P.energy = 0; setBT(false); } } else P.energy = std::min(100.f, P.energy + dt * 5.5f);
    // health: a slow second wind up to half
    if (P.hurtT > 5 && c.hp < 50) c.hp = std::min(50.f, c.hp + dt * 5); P.hp = c.hp;
    // interactions
    if (In.pressed[A_INTERACT] && !P.lock && !c.down) { V2 p = c.pos(); int best = -1; float bd = 1e9f; for (size_t i = 0; i < W.inter.size(); i++) { auto& q = W.inter[i]; if (q.done) continue; V2 d = q.p - p; if (fabsf(d.x) < q.r && fabsf(d.y) < 1.3f && fabsf(d.x) < bd) { bd = fabsf(d.x); best = (int)i; } } if (best >= 0) { if (W.inter[best].once) W.inter[best].done = true; Fn f = W.inter[best].fn; f(); } }
}
void shake(float k) { G.cam.shake = std::min(1.f, std::max(G.cam.shake, k)); }
void cameraUpdate(float dt) {
    G.cam.shake = std::max(0.f, G.cam.shake - dt * 1.7f); G.cam.kick = damp(G.cam.kick, 0, 14, dt); G.fade += clampf(G.fadeT - G.fade, -dt * G.fadeSpd, dt * G.fadeSpd); if (G.camLock || W.chars.empty()) return; Char& c = *W.pl(); V2 p = lerpv(c.p0[PELVIS].p, c.p1[PELVIS].p, G.alpha); V2 vel = c.vel();
    float vw = viewH * IW / IH; V2 aim = P.gun && !P.lock ? In.aim - p : v2(0, 0); float f = lerpf(0.13f, 0.34f, P.focus); V2 look = v2(clampf(aim.x * f, -vw * 0.3f, vw * 0.3f), clampf(aim.y * f, -2.2f, 2.2f)); camLook = damp(camLook, clampf(vel.x * 0.32f, -1.9f, 1.9f), 2.2f, dt);
    V2 tgt = p + v2(camLook, 0.95f) + look; int n = 0; float ex = 0; for (auto& e : W.chars) if (e->kind != K_PLAYER && e->kind != K_NPC && e->active() && e->st >= ST_CHASE && fabsf(e->pos().x - p.x) < 9) { ex += e->pos().x - p.x; n++; } if (n) tgt.x += clampf(ex / n * 0.22f, -1.8f, 1.8f); if (vel.x * vel.x < 0.1f) { tgt.y += sinf(G.t * 0.7f) * 0.03f; tgt.x += cosf(G.t * 0.45f) * 0.04f; }
    float zt = lerpf(1, 1.07f, P.focus); if (G.bossBar) zt = 0.93f; zoomA = damp(zoomA, zt, 2.5f, dt); G.cam.zoom = damp(G.cam.zoom, zoomA, 5, dt); float hw = vw / G.cam.zoom * 0.5f, hh = viewH / G.cam.zoom * 0.5f; tgt.x = clampf(tgt.x, W.bound0.x + hw, std::max(W.bound0.x + hw, W.bound1.x - hw)); tgt.y = clampf(tgt.y, W.bound0.y + hh, std::max(W.bound0.y + hh, W.bound1.y - hh));
    G.cam.p.x = damp(G.cam.p.x, tgt.x, 5.5f, dt); G.cam.p.y = damp(G.cam.p.y, tgt.y, 5, dt);
}
