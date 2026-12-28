// Active ragdoll: 15 rigid bodies, 14 motorised joints, balance control, procedural gait, IK arms, knockdown and recovery.
#include "game.h"
struct PartDef { float y, len, r, m, I; }; // rest height of the body origin, capsule length, radius, mass, minimum inertia
static const PartDef PD[NPART] = {
    {1.68f, 0.05f, 0.115f, 5, 0.07f}, {1.30f, 0.26f, 0.135f, 22, 0.9f}, {1.00f, 0.09f, 0.125f, 13, 0.6f},
    {1.32f, 0.20f, 0.050f, 2.6f, 0.035f}, {1.05f, 0.18f, 0.043f, 1.7f, 0.022f}, {0.875f, 0.02f, 0.045f, 0.9f, 0.010f}, {1.32f, 0.20f, 0.050f, 2.6f, 0.035f}, {1.05f, 0.18f, 0.043f, 1.7f, 0.022f}, {0.875f, 0.02f, 0.045f, 0.9f, 0.010f},
    {0.72f, 0.30f, 0.072f, 8, 0.2f}, {0.29f, 0.30f, 0.055f, 4, 0.12f}, {0.045f, 0.16f, 0.035f, 1.6f, 0.02f}, {0.72f, 0.30f, 0.072f, 8, 0.2f}, {0.29f, 0.30f, 0.055f, 4, 0.12f}, {0.045f, 0.16f, 0.035f, 1.6f, 0.02f}};
struct JointDef { int a, b; float y; float lo, hi; float torque, kp; };
static const JointDef JD[NPART] = {
    {CHEST, HEAD, 1.54f, -0.7f, 0.6f, 45, 18}, {PELVIS, CHEST, 1.11f, -1.0f, 0.5f, 340, 22}, {-1, -1, 0, 0, 0, 0, 0},
    {CHEST, UARM0, 1.46f, -9, 9, 120, 22}, {UARM0, FARM0, 1.18f, 0, 2.6f, 80, 24}, {FARM0, HAND0, 0.92f, -0.9f, 0.9f, 22, 26}, {CHEST, UARM1, 1.46f, -9, 9, 120, 22}, {UARM1, FARM1, 1.18f, 0, 2.6f, 80, 24}, {FARM1, HAND1, 0.92f, -0.9f, 0.9f, 22, 26},
    {PELVIS, THIGH0, 0.94f, -1.2f, 2.3f, 300, 26}, {THIGH0, SHIN0, 0.50f, -2.6f, 0.02f, 240, 28}, {SHIN0, FOOT0, 0.08f, -0.9f, 0.9f, 60, 24}, {PELVIS, THIGH1, 0.94f, -1.2f, 2.3f, 300, 26}, {THIGH1, SHIN1, 0.50f, -2.6f, 0.02f, 240, 28}, {SHIN1, FOOT1, 0.08f, -0.9f, 0.9f, 60, 24}};
static const float LA = 0.44f, LB = 0.42f, UA = 0.28f, FA = 0.26f; static int nextGroup = 1;

static void applyDir(Char& c) { // mirror joint limits and foot shape when facing changes
    for (int i = 0; i < NPART; i++) if (JD[i].a >= 0) { bool sh = JD[i].lo < -5; b2RevoluteJoint_EnableLimit(c.joint[i], !sh); if (!sh) { if (c.dir > 0) b2RevoluteJoint_SetLimits(c.joint[i], JD[i].lo, JD[i].hi); else b2RevoluteJoint_SetLimits(c.joint[i], -JD[i].hi, -JD[i].lo); } }
    for (int f : {FOOT0, FOOT1}) { b2Capsule k = {v2(-0.05f * c.dir * c.sc, 0), v2(0.13f * c.dir * c.sc, -0.01f * c.sc), 0.035f * c.sc}; b2Shape_SetCapsule(c.shape[f], &k); b2MassData md = b2Body_GetMassData(c.body[f]); md.mass = PD[f].m * c.sc * c.sc; md.center = v2(0.03f * c.dir * c.sc, 0); md.rotationalInertia = PD[f].I * c.sc * c.sc; b2Body_SetMassData(c.body[f], md); }
}
void setRagdollFilter(Char& c, bool limp) {
    c.legsSolid = limp;
    for (int i = 0; i < NPART; i++) {
        b2Filter f = b2Shape_GetFilter(c.shape[i]); bool leg = i >= THIGH0; f.categoryBits = limp ? C_LIMP : C_CHAR;
        if (limp) f.maskBits = C_WORLD | C_PLAT | C_PROP | C_GLASS | C_DOOR | C_CHAR | C_LIMP; else if (leg) f.maskBits = c.ghostT > 0 || i == THIGH0 || i == THIGH1 ? 0 : C_PROP; else f.maskBits = C_WORLD | C_THROWN | C_GLASS | C_DOOR | ((i == CHEST || i == PELVIS) ? C_LIMP : 0);
        if ((c.pose == P_SIT || c.kind == K_NPC) && !limp) f.maskBits = C_WORLD;
        if (c.kind == K_BOSS && !limp) f.maskBits |= C_GLASS;
        b2Shape_SetFilter(c.shape[i], f); b2Shape_SetFriction(c.shape[i], limp ? 0.75f : 0.05f);
    }
}
Char* spawnChar(int kind, V2 feet, int dir, const Look& look, float sc) {
    W.chars.push_back(std::make_unique<Char>()); Char& c = *W.chars.back(); c.kind = kind; c.look = look; c.sc = sc; c.dir = dir; c.faceA = (float)dir; c.walkSeed = rnd(0, 10); c.gait = rnd();
    int grp = -(nextGroup++);
    for (int i = 0; i < NPART; i++) {
        const PartDef& d = PD[i]; b2BodyDef bd = b2DefaultBodyDef(); bd.type = b2_dynamicBody; float side = 0; bd.position = v2(feet.x + side, feet.y + d.y * sc); bd.enableSleep = false; bd.angularDamping = 0.6f; bd.linearDamping = 0.02f; bd.userData = &c.ref[i]; c.body[i] = b2CreateBody(W.id, &bd);
        c.ref[i] = {RK_CHAR, &c, i, 0}; b2ShapeDef sd = b2DefaultShapeDef(); sd.userData = &c.ref[i]; sd.filter.groupIndex = grp; sd.filter.categoryBits = C_CHAR; sd.density = 1; sd.material.friction = 0.1f; sd.material.restitution = 0.05f; sd.enableContactEvents = false; sd.enableHitEvents = true; sd.enablePreSolveEvents = true;
        b2Capsule k = {v2(0, -d.len * 0.5f * sc), v2(0, d.len * 0.5f * sc), d.r * sc}; if (i == PELVIS) k = {v2(-0.03f * sc, 0), v2(0.03f * sc, 0), d.r * sc}; c.shape[i] = b2CreateCapsuleShape(c.body[i], &sd, &k);
        b2MassData md = b2Body_GetMassData(c.body[i]); md.mass = d.m * sc * sc; md.rotationalInertia = d.I * sc * sc; b2Body_SetMassData(c.body[i], md);
    }
    for (int i = 0; i < NPART; i++) if (JD[i].a >= 0) {
        const JointDef& j = JD[i]; b2RevoluteJointDef jd = b2DefaultRevoluteJointDef(); jd.bodyIdA = c.body[j.a]; jd.bodyIdB = c.body[j.b]; float ax = (j.b == FOOT0 || j.b == FOOT1) ? 0 : 0; jd.localAnchorA = v2(ax, (j.y - PD[j.a].y) * sc); jd.localAnchorB = v2(0, (j.y - PD[j.b].y) * sc); jd.enableMotor = true; jd.maxMotorTorque = j.torque; jd.enableLimit = false; jd.lowerAngle = 0; jd.upperAngle = 0; c.joint[i] = b2CreateRevoluteJoint(W.id, &jd);
    }
    applyDir(c); setRagdollFilter(c, false); for (int i = 0; i < NPART; i++) c.p0[i] = c.p1[i] = b2Body_GetTransform(c.body[i]);
    if (kind == K_GUARD) {
        c.shield = true; c.shieldHp = 170; b2BodyDef bd = b2DefaultBodyDef(); bd.type = b2_kinematicBody; bd.position = v2(feet.x + dir * 0.5f, feet.y + 1.1f); bd.enableSleep = false; c.shieldRef = {RK_SHIELD, &c, 0, 0}; bd.userData = &c.shieldRef; c.shieldBody = b2CreateBody(W.id, &bd);
        b2ShapeDef sd = b2DefaultShapeDef(); sd.userData = &c.shieldRef; sd.filter.categoryBits = C_SHIELD; sd.filter.maskBits = 0; b2Polygon bx = b2MakeBox(0.035f, 0.43f); b2CreatePolygonShape(c.shieldBody, &sd, &bx);
    }
    return &c;
}
void charRemove(Char& c) { for (int i = 0; i < NPART; i++) if (b2Body_IsValid(c.body[i])) b2DestroyBody(c.body[i]); if (b2Body_IsValid(c.shieldBody)) b2DestroyBody(c.shieldBody); }
void setPlaced(Char& c, V2 feet) {
    for (int i = 0; i < NPART; i++) { b2Body_SetTransform(c.body[i], v2(feet.x, feet.y + PD[i].y * c.sc), b2MakeRot(0)); b2Body_SetLinearVelocity(c.body[i], v2(0, 0)); b2Body_SetAngularVelocity(c.body[i], 0); c.p0[i] = c.p1[i] = b2Body_GetTransform(c.body[i]); }
}
static void dropShield(Char& c) {
    if (!c.shield) return; c.shield = false; if (b2Body_IsValid(c.shieldBody)) { V2 p = b2Body_GetPosition(c.shieldBody); b2DestroyBody(c.shieldBody); c.shieldBody = b2_nullBodyId; Prop* pr = addProp(PR_DEBRIS, p.x, p.y - 0.5f, 7); if (pr) b2Body_SetLinearVelocity(pr->body, v2(c.dir * 1.5f, 1)); }
}
void knock(Char& c, float time) {
    if (c.dead) return; if (c.down) { c.downT = std::max(c.downT, time * 0.6f); return; }
    c.down = true; c.downT = time; c.rec = 0; c.balance = 0; c.grounded = false; setRagdollFilter(c, true); if (c.kind == K_GUARD && c.shieldHp < 80) dropShield(c);
}
void killChar(Char& c) {
    if (c.dead) return; c.dead = true; c.down = true; c.st = ST_DEAD; c.deadT = 0; c.token = false; c.laser = 0; setRagdollFilter(c, true); dropShield(c);
    for (int i = 0; i < NPART; i++) { b2Body_EnableSleep(c.body[i], true); b2Body_SetAngularDamping(c.body[i], 1.2f); }
}
void jump(Char& c, float v) {
    if (!c.grounded || c.down || c.dead) return; c.grounded = false; c.jumpT = 0.22f; for (int i = 0; i < NPART; i++) { V2 u = b2Body_GetLinearVelocity(c.body[i]); u.y = v; b2Body_SetLinearVelocity(c.body[i], u); } sndAt(S_STEP2, c.pos(), 0.5f, 0.9f);
}
void hitChar(Char& c, int part, float dmg, V2 imp, V2 pt, Char* from) {
    b2Body_ApplyLinearImpulse(c.body[part], imp, pt, true); // the push is real, whatever else happens
    if (c.dead) { b2Body_ApplyLinearImpulse(c.body[CHEST], imp * 0.4f, c.pos(CHEST), true); return; }
    if (c.invuln) return; float mag = len(imp);
    c.stun[part] = 1; bool leg = part >= THIGH0, arm = part >= UARM0 && part <= HAND1; float tough = c.kind == K_BOSS ? 3.4f : c.kind == K_GUARD ? 1.7f : c.kind == K_PLAYER ? 1.5f : 1;
    if (arm) for (int i = UARM0; i <= HAND1; i++) if ((i - UARM0) / 3 == (part - UARM0) / 3) c.stun[i] = 1; if (leg) for (int i = THIGH0; i < NPART; i++) if ((i - THIGH0) / 3 == (part - THIGH0) / 3) c.stun[i] = 1;
    if (part == HEAD) { c.stun[CHEST] = std::max(c.stun[CHEST], 0.7f); c.flinch = 0.35f; }
    float moving = 1 + 0.12f * fabsf(c.vel().x); c.balance -= mag / 78.f * (leg ? 1.5f : part == HEAD ? 1.25f : arm ? 0.45f : 1) * moving / tough; c.hurtFlash = 1; c.hp -= dmg;
    if (c.kind == K_PLAYER) { P.hurtT = 0; G.dmgFx = std::min(1.f, G.dmgFx + dmg / 28.f); shake(0.35f + dmg * 0.012f); sndAt(S_PUNCH, pt, 0.8f); }
    if (c.hp <= 0) { if (c.kind == K_BOSS) { c.hp = 1; c.invuln = true; } else { killChar(c); if (from == W.pl() || c.kind != K_PLAYER) { SV.kills++; G.hitKind = 2; G.hitMark = 1; if (part == HEAD) SV.heads++; P.energy = std::min(100.f, P.energy + (part == HEAD ? 22 : 13)); } return; } }
    if (c.balance <= 0 && c.rec > 0.6f) knock(c, (c.kind == K_PLAYER ? 0.55f : c.kind == K_BOSS ? 1.4f : 1.3f) + rnd(0, 0.5f));
    if (leg && c.kind == K_EMPLOYEE && c.hp < 55 && !c.legless && rnd() < 0.5f) { c.legless = true; c.pose = P_CRAWL; knock(c, 0.9f); }
}
V2 muzzle(const Char& c, V2* dir) { float a = c.ang(HAND1); V2 d = hangDir(a); if (dir) *dir = d; V2 h = c.pos(HAND1); V2 up = v2(-d.y, d.x) * (float)c.dir; return h + d * 0.26f + up * 0.075f; }

static void ik(V2 root, V2 tgt, float la, float lb, float bend, float& a1, float& a2) {
    V2 d = tgt - root; float l = clampf(len(d), fabsf(la - lb) + 0.02f, la + lb - 0.004f); float t = hangAngle(d); float A = acosf(clampf((la * la + l * l - lb * lb) / (2 * la * l), -1, 1)), B = acosf(clampf((lb * lb + l * l - la * la) / (2 * lb * l), -1, 1)); a1 = t + bend * A; a2 = t - bend * B;
}
static float castDown(float x, float y, float d, Char& c, bool& plat, bool wantPlat) {
    b2QueryFilter f = b2DefaultQueryFilter(); f.maskBits = C_WORLD | (wantPlat ? C_PLAT : 0); f.categoryBits = C_CHAR; b2RayResult r = b2World_CastRayClosest(W.id, v2(x, y), v2(0, -d), f); if (!r.hit) return -1e9f; BodyRef* br = (BodyRef*)b2Shape_GetUserData(r.shapeId); plat = br && br->kind == RK_PLAT; return r.point.y;
}
void charControl(Char& c, float dt) {
    if (c.dead) { if (c.deadT < 0.7f && c.deadT + dt >= 0.7f) for (int i = 0; i < NPART; i++) { b2Filter f = b2Shape_GetFilter(c.shape[i]); f.categoryBits = C_CORPSE; b2Shape_SetFilter(c.shape[i], f); } /* settled bodies stop blocking the living */ c.deadT += dt; float k = std::max(0.f, 1 - c.deadT * 1.6f); for (int i = 0; i < NPART; i++) if (JD[i].a >= 0) { b2RevoluteJoint_SetMotorSpeed(c.joint[i], 0); b2RevoluteJoint_SetMaxMotorTorque(c.joint[i], (JD[i].torque * 0.02f + 0.4f) * (0.5f + 3 * k)); } return; }
    float sc = c.sc, M = 77 * sc * sc; for (float& s : c.stun) s = std::max(0.f, s - dt * 1.7f); c.recoil = damp(c.recoil, 0, 11, dt); c.landDip = damp(c.landDip, 0, 7, dt); c.jumpT -= dt; c.dropT -= dt; c.flinch -= dt;
    int want = c.dir; static float tmp; (void)tmp; if ((want > 0) != (c.faceA > 0) || fabsf(c.faceA) < 0.99f) { bool was = c.faceA > 0; c.faceA = clampf(c.faceA + want * dt * 9, -1, 1); if ((c.faceA > 0) != was) applyDir(c); }
    V2 pv = c.vel(PELVIS), cv = c.vel(CHEST); V2 vel = lerpv(pv, cv, 0.55f); V2 pp = c.pos(PELVIS);
    if (c.lastPose != c.pose) { c.lastPose = c.pose; setRagdollFilter(c, c.down); }
    if (c.down) { // limp: only weak, protective muscle tone
        c.downT -= dt; for (int i = 0; i < NPART; i++) if (JD[i].a >= 0) { float tgt = i == HEAD ? 0.2f * c.dir : (i == FARM0 || i == FARM1) ? 0.9f * c.dir : (i == SHIN0 || i == SHIN1) ? -0.6f * c.dir : (i == THIGH0 || i == THIGH1) ? 0.4f * c.dir : 0; float e = wrapA(tgt - b2RevoluteJoint_GetAngle(c.joint[i])); b2RevoluteJoint_SetMotorSpeed(c.joint[i], clampf(e * 4, -5, 5)); b2RevoluteJoint_SetMaxMotorTorque(c.joint[i], JD[i].torque * 0.05f); }
        bool still = len(vel) < 1.6f; if (c.downT <= 0 && (still || c.downT < -1.5f)) { bool pl; float g = castDown(pp.x, pp.y + 0.1f, 1.2f, c, pl, true); if (g > -1e8f || c.downT < -4) { c.down = false; c.rec = 0; c.recH = clampf(pp.y - g, 0.15f, 0.9f); c.balance = 0.55f; setRagdollFilter(c, false); c.grounded = true; } }
        return;
    }
    c.rec = std::min(1.f, c.rec + dt / (c.kind == K_PLAYER ? 0.55f : c.kind == K_BOSS ? 0.8f : 1.25f)); float r = smooth(c.rec); c.balance = std::min(1.f, c.balance + dt * (c.kind == K_PLAYER ? 0.9f : c.kind == K_BOSS ? 0.35f : 0.42f));
    float str = r * (0.3f + 0.7f * clampf(c.balance * 1.3f, 0, 1)) * c.strengthMul; c.crouchA = damp(c.crouchA, c.crouch ? 1.f : 0.f, 14, dt);
    bool sit = c.pose == P_SIT, crawl = c.pose == P_CRAWL; float standH = (crawl ? 0.27f : sit ? c.sitH : lerpf(1.0f, 0.62f, c.crouchA)) * sc;
    // ---- ground ----
    bool plat = false; float g = -1e9f; if (c.jumpT <= 0) { float reach = standH + (c.grounded ? 0.38f : 0.06f); bool wantP = c.dropT <= 0; float gp = castDown(pp.x, pp.y, reach + 0.1f, c, plat, false); plat = false; if (wantP) { float y0 = std::max(pp.y - standH * 0.6f, pp.y - 0.62f * sc); bool pl; float q = castDown(pp.x, y0, reach + 0.1f - (pp.y - y0), c, pl, true); if (pl && q > gp) { gp = q; plat = true; } } g = gp; }
    bool was = c.grounded; c.grounded = g > -1e8f && (pp.y - g) < standH + (was ? 0.38f : 0.05f); c.onPlat = plat && c.grounded;
    if (c.grounded && !was) { float im = std::max(0.f, -vel.y); c.landDip = clampf(im * 0.045f, 0, 0.32f); if (im > 2) sndAt(S_THUD, pp, clampf(im * 0.05f, 0.1f, 0.5f), 1.3f); if (im > 11) c.balance -= 0.7f; }
    if (c.grounded) { c.groundY = damp(c.groundY < g - 1 || c.groundY > g + 1 ? g : c.groundY, g, 26, dt); c.airT = 0; } else c.airT += dt;
    // stepping free: if furniture has wedged the legs, let them pass it for a moment
    if (c.ghostT > 0) { c.ghostT -= dt; if (c.ghostT <= 0) setRagdollFilter(c, false); } c.snagT = fabsf(c.moveX) > 0.8f && fabsf(vel.x) < 0.35f ? c.snagT + dt : 0; if (c.snagT > 0.3f && c.ghostT <= 0) { c.snagT = 0; c.ghostT = 0.8f; setRagdollFilter(c, false); }
    // ---- horizontal drive and hover support, spread over the upper body like a muscle chain ----
    float vx = vel.x; float tv = c.moveX; float acc = clampf((tv - vx) * (fabsf(tv) > 0.1f ? 11 : 9), -34, 34) * (c.grounded ? 1 : 0.32f) * r * clampf(c.balance * 1.5f - 0.15f, 0.08f, 1); float ay = 0;
    if (c.grounded) { float bob = fabsf(vx) > 0.4f && !crawl ? sinf(c.gait * 4 * PI) * 0.018f * std::min(1.f, fabsf(vx) / 3) : 0; float h = lerpf(std::min(c.recH, standH), standH, r) - c.landDip * sc + bob; float legw = 1 - 0.35f * std::max(c.stun[THIGH0], c.stun[THIGH1]); h *= lerpf(1, legw, 0.6f); ay = clampf(14 + 330 * (c.groundY + h - pp.y) - 30 * vel.y, -6, 62) * (0.55f + 0.45f * clampf(c.balance * 1.6f, 0, 1)) ; }
    float up = (PD[HEAD].m + PD[CHEST].m + PD[PELVIS].m) * sc * sc; float share = c.grounded ? M / up : 1; float axs = M / up;
    for (int i : {HEAD, CHEST, PELVIS}) { float m = PD[i].m * sc * sc; b2Body_ApplyForceToCenter(c.body[i], v2(acc * axs * m, ay * share * m), true); }
    // ---- upright torque ----
    float lean = clampf(vx * 0.045f + acc * 0.006f, -0.36f, 0.36f) + c.leanX * c.dir; float hunch = c.kind == K_PLAYER ? 0.05f : 0.12f; float pitch = c.aiming ? sinf(c.aimAng) * 0.22f : 0;
    float ca = -lean - c.dir * (hunch + c.crouchA * 0.42f - pitch) , pa = -lean * 0.5f - c.dir * c.crouchA * 0.12f; if (sit) { ca = -c.dir * (0.12f - c.recline); pa = c.dir * (0.1f + c.recline * 0.6f); } if (crawl) { ca = -c.dir * 1.25f; pa = -c.dir * 1.35f; } if (!c.grounded) { ca -= c.dir * 0.12f; }
    if (c.hypno && c.kind != K_PLAYER && !sit) ca += sinf(W.time * 2.1f + c.walkSeed) * 0.07f;
    auto upright = [&](int p, float tgt) { float e = wrapA(tgt - c.ang(p)), w = b2Body_GetAngularVelocity(c.body[p]); float I = PD[p].I * sc * sc; float k = str * (c.grounded ? 1 : 0.8f) * (1 - 0.5f * c.stun[p]); b2Body_ApplyTorque(c.body[p], clampf((e * 420 - w * 34) * I * 2.0f, -900, 900) * k, true); };
    upright(CHEST, ca); upright(PELVIS, pa);
    // ---- pose targets, as motor speeds on every joint ----
    auto drive = [&](int i, float rel, float kpMul = 1, float tMul = 1) { float e = wrapA(rel - b2RevoluteJoint_GetAngle(c.joint[i])); float s = str * (1 - 0.88f * c.stun[i]); b2RevoluteJoint_SetMotorSpeed(c.joint[i], clampf(e * JD[i].kp * kpMul, -26, 26)); b2RevoluteJoint_SetMaxMotorTorque(c.joint[i], JD[i].torque * sc * sc * sc * std::max(0.03f, s) * tMul); };
    float headA = c.lookAng; if (c.flinch > 0) headA += c.dir * 0.4f; drive(HEAD, wrapA(headA + ca * 0.35f - c.ang(CHEST))); drive(CHEST, ca - pa);
    // legs
    V2 hip = b2Body_GetWorldPoint(c.body[PELVIS], v2(0, -0.06f * sc)); float sp = fabsf(vx); float duty = clampf(0.62f - sp * 0.045f, 0.36f, 0.62f); float stride = clampf((0.15f + sp * 0.115f) * sc, 0.15f, 0.62f); float shamble = 1; if (c.hypno && c.kind == K_EMPLOYEE) { shamble = 0.55f + 0.9f * std::max(0.f, sinf(W.time * 5 + c.walkSeed * 3)); }
    float old = c.gait; c.gait += (sp > 0.25f ? sp * duty / (2 * stride) * shamble : 0) * dt; if (c.grounded && !crawl && floorf(old * 2) != floorf(c.gait * 2) && sp > 0.6f) { sndAt(rnd() < 0.5f ? S_STEP1 : S_STEP2, pp, (c.kind == K_PLAYER ? 0.16f : 0.12f) * (0.5f + sp * 0.12f) * (c.crouch ? 0.3f : 1), rnd(0.9f, 1.1f)); if (c.kind == K_PLAYER && !c.crouch) makeNoise(pp, sp > 4 ? 7.f : 3.f); if (sp > 4) part(PT_DUST, v2(pp.x, c.groundY + 0.04f), v2(-vx * 0.1f, 0.3f), hex(0x8a8a90, 90), 0.05f, 0.4f); }
    for (int l = 0; l < 2; l++) {
        int T = l ? THIGH1 : THIGH0, Sh = l ? SHIN1 : SHIN0, F = l ? FOOT1 : FOOT0; float th, shn, ft = 0;
        if (sit) { th = c.dir * (1.45f + (l ? 0.06f : 0)); shn = c.dir * (l ? 0.02f : -0.16f); ft = 0; }
        else if (crawl) { float q = sinf(c.gait * 2 * PI + l * PI + W.time * (sp > 0.2f ? 3 : 0)); th = -c.dir * (1.45f + 0.15f * q); shn = -c.dir * (1.6f + 0.2f * q); ft = -c.dir * 0.9f; }
        else if (!c.grounded) { float q = clampf(vel.y * 0.12f, -0.6f, 0.7f); th = c.dir * (l ? 0.75f + q * 0.4f : 0.05f - q * 0.35f); shn = c.dir * (l ? -0.45f : -0.75f - q * 0.3f); ft = shn * 0.5f; }
        else {
            float p = c.gait + l * 0.5f; p -= floorf(p); float mv = clampf((sp - 0.2f) / 0.5f, 0, 1), sg = sgn(vx), x, y = 0; if (p < duty) x = lerpf(stride, -stride, p / duty); else { float q = (p - duty) / (1 - duty); x = lerpf(-stride, stride, smooth(q)); y = sinf(PI * q) * (0.07f + 0.045f * sp) * (c.hypno && c.kind == K_EMPLOYEE && l ? 0.25f : 1); ft = sg * lerpf(-0.7f, 0.35f, q) * mv; }
            float ix = (l ? 0.11f : -0.12f) * c.dir * (1 + c.crouchA * 0.9f) * sc; float fx = lerpf(ix, x * sg, mv) + clampf(-lean * 0.15f, -0.1f, 0.1f); y *= mv; bool pl; float gy = castDown(pp.x + fx, pp.y - standH * 0.35f, standH * 0.65f + 0.45f, c, pl, c.onPlat); if (gy < -1e8f) gy = c.groundY - 0.05f; if (gy > c.groundY + 0.35f) gy = c.groundY;
            ik(hip, v2(pp.x + fx, gy + 0.08f * sc + y), LA * sc, LB * sc, (float)c.dir, th, shn);
        }
        drive(T, wrapA(th - c.ang(PELVIS))); drive(Sh, wrapA(shn - th)); drive(F, wrapA(ft - c.ang(Sh)));
    }
    // arms
    V2 sho = b2Body_GetWorldPoint(c.body[CHEST], v2(0, 0.16f * sc)); float kpm = c.kind == K_PLAYER ? 1.9f * (G.btA > 0.2f ? 1.7f : 1) : 1; V2 gun = {0, 0}; bool gunUp = c.armed && c.aiming;
    for (int l = 1; l >= 0; l--) {
        int U = l ? UARM1 : UARM0, A = l ? FARM1 : FARM0, H = l ? HAND1 : HAND0; float ua, fa, ha; bool hands = false;
        if (gunUp && l == 1) { V2 d = v2(cosf(c.aimAng), sinf(c.aimAng)); float rc = 0.47f - 0.10f * c.recoil - 0.06f * c.crouchA; gun = sho + d * (rc * sc) + v2(0, 0.04f + 0.03f * c.recoil); ik(sho, gun, UA * sc, FA * sc, (float)-c.dir, ua, fa); ha = hangAngle(d) + c.dir * 0.55f * c.recoil; hands = true; }
        else if (c.handOn[l]) { ik(sho, c.handT[l], UA * sc, FA * sc, (float)-c.dir, ua, fa); ha = fa + c.dir * 0.1f; hands = true; }
        else if (gunUp && l == 0) { V2 d = v2(cosf(c.aimAng), sinf(c.aimAng)); ik(sho, gun - d * 0.02f - v2(0, 0.03f), UA * sc, FA * sc, (float)-c.dir, ua, fa); ha = fa + c.dir * 0.4f; hands = true; }
        else if (crawl) { float q = sinf(c.gait * 2 * PI + W.time * 3 + l * PI); ua = c.dir * (1.7f + 0.55f * q); fa = ua + c.dir * (0.5f - 0.3f * q); ha = fa; }
        else if (sit) { ua = c.dir * 0.45f; fa = c.dir * 1.35f; ha = fa; }
        else if (!c.grounded) { ua = c.dir * (l ? 0.9f : -0.6f); fa = ua + c.dir * 0.9f; ha = fa; }
        else { float sw = sinf((c.gait + (l ? 0.5f : 0)) * 2 * PI) * clampf(sp * 0.17f, 0, 0.85f); ua = -c.dir * 0.06f + sw - lean * 0.3f; float bend = 0.18f + clampf(sp * 0.2f, 0, 1.25f); if (c.hypno && c.kind == K_EMPLOYEE && !c.scripted) { ua = c.dir * (l ? 0.35f : 0.1f) + sw * 0.25f; bend = l ? 0.9f : 0.15f; } fa = ua + c.dir * bend; ha = fa + c.dir * 0.12f; if (c.armed && l == 1) { ua = c.dir * 0.15f + sw * 0.4f; fa = ua + c.dir * 0.75f; ha = fa; } }
        float k = hands ? kpm * c.handKp / 22 : 1; drive(U, wrapA(ua - c.ang(CHEST)), k, hands ? 1.5f : 0.7f); drive(A, wrapA(fa - ua), k, hands ? 1.5f : 0.7f); drive(H, wrapA(ha - c.ang(A)), k, hands ? 1.6f : 1);
    }
    if (c.shield) { V2 t = v2(c.pos(CHEST).x + c.dir * 0.42f, pp.y + 0.27f); float sa = c.dir * -0.05f; if (c.stun[UARM1] > 0.3f || c.balance < 0.45f) { t.y -= 0.35f; sa = -c.dir * 0.7f; } b2Transform tf = {t, b2MakeRot(sa)}; b2Body_SetTargetTransform(c.shieldBody, tf, std::max(dt, 0.004f)); }
}
