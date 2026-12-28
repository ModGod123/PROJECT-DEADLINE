// Physics world, props, glass, doors, bullets, particles and shared level services.
#include "game.h"
World W; Game G; PlayerState P; Settings S; SaveData SV; Input In;
static unsigned rs = 0x9E3779B9u; float rnd(float a, float b) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return a + (b - a) * ((rs & 0xFFFFFF) / 16777216.f); }
static bool preSolve(b2ShapeId a, b2ShapeId b, b2Manifold*, void*) { // one-way platforms: only land from above
    BodyRef* ra = (BodyRef*)b2Shape_GetUserData(a), *rb = (BodyRef*)b2Shape_GetUserData(b); if (!ra || !rb) return true; b2ShapeId o; BodyRef* p;
    if (ra->kind == RK_PLAT) { o = b; p = ra; } else if (rb->kind == RK_PLAT) { o = a; p = rb; } else return true;
    V2 c = b2Body_GetPosition(b2Shape_GetBody(o)); BodyRef* q = p == ra ? rb : ra; if (q->kind == RK_CHAR) c = b2Body_GetPosition(((Char*)q->ptr)->body[PELVIS]); /* a body lands as a whole, never half through */ float top = p->ramp ? p->a.y + (p->b.y - p->a.y) * clampf((c.x - p->a.x) / (p->b.x - p->a.x), 0, 1) : p->top; return c.y > top - 0.03f;
}
void worldReset() {
    if (b2World_IsValid(W.id)) b2DestroyWorld(W.id); W = World(); dynLights.clear(); clearParticles(); aiReset(); G.boss = nullptr; G.bossBar = 0; G.bt = false; G.btA = 0; G.timeScale = 1; G.slowOverride = -1; G.tut.clear(); G.overlay = nullptr; G.letter = 0; clearSay();
    b2WorldDef d = b2DefaultWorldDef(); d.gravity = v2(0, -14); d.hitEventThreshold = 1.8f; d.jointHertz = 90; d.jointDampingRatio = 5; W.id = b2CreateWorld(&d); b2World_SetPreSolveCallback(W.id, preSolve, nullptr);
}
b2RayResult rayWorld(V2 a, V2 b, uint64_t mask) { b2QueryFilter f = b2DefaultQueryFilter(); f.maskBits = mask; return b2World_CastRayClosest(W.id, a, b - a, f); }
bool los(V2 a, V2 b) { return !rayWorld(a, b, C_WORLD | C_DOOR).hit; }
float groundAt(float x, float y, uint64_t mask) { b2RayResult r = rayWorld(v2(x, y), v2(x, y - 30), mask); return r.hit ? r.point.y : y - 30; }
void after(float t, Fn fn) { W.timers.push_back({t, fn}); }
void makeNoise(V2 p, float r) { if (W.time - W.soundT > 0.15f || r >= W.soundR) { W.sound = p; W.soundR = r; W.soundT = W.time; } }

// ---------- props ----------
struct PropDef { float w, h, m; float hp; float fr; };
static const PropDef PRD[PR_COUNT] = {{0.52f, 0.95f, 9, 60, 0.12f}, {0.5f, 0.42f, 4, 20, 0.6f}, {0.42f, 0.05f, 0.8f, 15, 0.6f}, {0.1f, 0.12f, 0.3f, 1, 0.5f}, {0.5f, 1.3f, 40, 200, 0.7f}, {0.42f, 0.95f, 8, 25, 0.6f}, {0.38f, 1.25f, 24, 40, 0.6f}, {0.3f, 0.36f, 2, 40, 0.5f}, {0.17f, 0.5f, 6, 12, 0.5f}, {0.95f, 1.85f, 160, 90, 0.9f}, {0.85f, 1.05f, 70, 110, 0.8f}, {0.3f, 0.14f, 1, 5, 0.6f}, {0.24f, 0.1f, 0.8f, 10, 0.5f}, {0.5f, 0.42f, 6, 30, 0.6f}, {0.16f, 0.36f, 2, 10, 0.5f}, {0.07f, 0.12f, 0.3f, 99, 0.3f}, {0.2f, 0.14f, 2, 999, 0.7f}, {0.62f, 1.12f, 16, 110, 0.1f}, {0.06f, 1.0f, 2, 999, 0.5f}};
Prop* addProp(int type, float x, float y, int var) {
    const PropDef& d = PRD[type]; W.props.push_back(std::make_unique<Prop>()); Prop& p = *W.props.back(); p.type = type; p.var = var; p.hp = d.hp; p.hw = d.w / 2; p.hh = d.h / 2; if (type == PR_DEBRIS && var == 7) { p.hw = 0.035f; p.hh = 0.5f; } else if (type == PR_DEBRIS && var == 8) { p.hw = 0.5f; p.hh = 0.09f; } else if (type == PR_DEBRIS && var == 9) { p.hw = 0.06f; p.hh = 1.05f; }
    b2BodyDef bd = b2DefaultBodyDef(); bd.type = b2_dynamicBody; bd.position = v2(x, y + p.hh + 0.004f); bd.isAwake = false; bd.linearDamping = 0.15f; bd.angularDamping = 0.5f; bd.userData = &p.ref; p.body = b2CreateBody(W.id, &bd); p.ref = {RK_PROP, &p, 0, 0};
    b2ShapeDef sd = b2DefaultShapeDef(); sd.userData = &p.ref; sd.filter.categoryBits = C_PROP; sd.filter.maskBits = C_WORLD | C_PLAT | C_PROP | C_CHAR | C_LIMP | C_GLASS | C_DOOR; sd.material.friction = d.fr; sd.material.restitution = 0.12f; sd.enableHitEvents = true; sd.enablePreSolveEvents = true; float w = p.hw * 2, h = p.hh * 2; sd.density = d.m / (w * h);
    if (type == PR_VENDING || type == PR_COPIER || type == PR_CABINET || type == PR_COOLER || type == PR_PLANT) sd.filter.maskBits &= ~(uint64_t)C_CHAR; // heavy furniture stands behind the walkway until it is knocked over
    if (type == PR_CHAIR || type == PR_LEATHER) sd.filter.maskBits &= ~(uint64_t)C_PROP; // rolling chairs must not sweep desks clear
    if (type == PR_CHAIR || type == PR_LEATHER) { b2Polygon s = b2MakeOffsetBox(p.hw * 0.85f, 0.05f, v2(0, -p.hh + 0.47f), b2MakeRot(0)); b2CreatePolygonShape(p.body, &sd, &s); b2Polygon k = b2MakeOffsetBox(0.05f, (h - 0.47f) / 2, v2(-p.hw + 0.09f, p.hh - (h - 0.47f) / 2), b2MakeRot(0)); b2CreatePolygonShape(p.body, &sd, &k); sd.density *= 1.6f; for (float s2 : {-1.f, 1.f}) { b2Circle c = {v2(s2 * (p.hw - 0.05f), -p.hh + 0.05f), 0.05f}; b2ShapeDef w2 = sd; w2.material.friction = 0.02f; w2.material.rollingResistance = 0.01f; b2CreateCircleShape(p.body, &w2, &c); } }
    else { b2Polygon b = b2MakeBox(p.hw, p.hh); b2CreatePolygonShape(p.body, &sd, &b); }
    p.p0 = p.p1 = b2Body_GetTransform(p.body); return &p;
}
void setThrown(Prop& p, float t) { bool on = t > 0, was = p.thrown > 0; p.thrown = t; if (on == was || !b2Body_IsValid(p.body)) return; b2ShapeId id[4]; int n = b2Body_GetShapes(p.body, id, 4); for (int i = 0; i < n; i++) { b2Filter f = b2Shape_GetFilter(id[i]); f.categoryBits = on ? C_PROP | C_THROWN : C_PROP; b2Shape_SetFilter(id[i], f); } }
static void breakProp(Prop& p, V2 pt, V2 imp) {
    if (p.broken) return; p.broken = true; V2 c = b2Body_GetPosition(p.body); V2 d = norm(imp);
    switch (p.type) {
    case PR_MONITOR: burst(PT_SPARK, pt, d, 14, 1.6f, 4, hex(0xffe08a), 0.03f, 0.5f); burst(PT_GLASS, pt, d, 9, 1.2f, 3, hex(0x9fc4d8), 0.04f, 1.4f); sndAt(S_GLASS, c, 0.4f, 1.5f); sndAt(S_SPARK, c, 0.5f); flashLight(c, hex(0xffd070), 2.5f, 1.2f, 0.18f); break;
    case PR_CUP: burst(PT_CHUNK, c, d, 5, 1.5f, 2.5f, hex(0xe8e6df), 0.03f, 1.2f); burst(PT_WATER, c, d, 8, 1.2f, 2, hex(0x5a3a22), 0.03f, 0.8f); addDecal(v2(c.x, groundAt(c.x, c.y)), 0.16f, 2); sndAt(S_GLASS, c, 0.25f, 2.0f); p.gone = true; break;
    case PR_COOLER: burst(PT_WATER, v2(c.x, c.y + 0.35f), v2(0, 1), 60, 2.2f, 4, hex(0x86c5e8), 0.045f, 1.3f); addDecal(v2(c.x, groundAt(c.x, c.y)), 0.9f, 3); sndAt(S_WATER, c, 0.9f); break;
    case PR_VENDING: burst(PT_SPARK, pt, d, 24, 2, 5, hex(0xffe08a), 0.03f, 0.6f); burst(PT_GLASS, pt, d, 22, 1.4f, 4, hex(0x9fc4d8), 0.05f, 1.6f); for (int i = 0; i < 7; i++) { Prop* k = addProp(PR_CAN, c.x + rnd(-0.3f, 0.3f), c.y + rnd(-0.5f, 0.4f), i % 3); b2Body_SetAwake(k->body, true); b2Body_SetLinearVelocity(k->body, v2(d.x * rnd(-2, 1) + rnd(-2, 2), rnd(1, 3))); } sndAt(S_GLASS, c, 0.9f); flashLight(c, hex(0xffd070), 4, 1.5f, 0.3f); break;
    case PR_PLANT: burst(PT_CHUNK, v2(c.x, c.y - 0.3f), d, 12, 2, 3, hex(0x9a5b3c), 0.05f, 1.4f); burst(PT_CHUNK, c, d, 16, 2.4f, 2.5f, hex(0x3f7a45), 0.04f, 1.6f); sndAt(S_CRASH, c, 0.35f, 1.5f); break;
    case PR_PAPERS: burst(PT_PAPER, c, v2(d.x * 0.5f, 1), 16, 2, 3, hex(0xe9e6da), 0.07f, 5); sndAt(S_PAPER, c, 0.6f); p.gone = true; break;
    case PR_COPIER: burst(PT_PAPER, v2(c.x, c.y + 0.5f), v2(d.x * 0.3f, 1), 40, 1.5f, 4.5f, hex(0xe9e6da), 0.07f, 6); burst(PT_SPARK, pt, d, 14, 1.6f, 4, hex(0xffe08a), 0.03f, 0.5f); sndAt(S_CRASH, c, 0.6f); break;
    case PR_BOX: burst(PT_PAPER, c, v2(0, 1), 12, 2, 3, hex(0xe9e6da), 0.07f, 5); burst(PT_CHUNK, c, d, 8, 2, 3, hex(0xa8814f), 0.06f, 1.2f); p.gone = true; sndAt(S_THUD, c, 0.5f, 1.4f); break;
    case PR_CHAIR: case PR_LEATHER: burst(PT_CHUNK, c, d, 12, 2, 4, p.type == PR_LEATHER ? hex(0x4a2c24) : hex(0x30343f), 0.07f, 1.4f); p.gone = true; sndAt(S_CRASH, c, 0.45f, 1.4f); break;
    case PR_KEYBOARD: burst(PT_CHUNK, c, v2(d.x, 1), 14, 2, 3.4f, hex(0xc9cbd0), 0.025f, 1.5f); p.gone = true; sndAt(S_KEY, c, 0.8f, 0.8f); break;
    case PR_TROPHY: burst(PT_GLASS, c, d, 14, 1.6f, 3, hex(0xbfe0e8), 0.04f, 1.6f); p.gone = true; sndAt(S_GLASS, c, 0.4f, 1.7f); break;
    case PR_CABINET: burst(PT_PAPER, c, v2(d.x, 0.6f), 26, 1.8f, 3.5f, hex(0xe9e6da), 0.07f, 6); sndAt(S_CRASH, c, 0.5f, 0.8f); break;
    case PR_EXT: p.t = 2.2f; sndAt(S_FOAM, c, 0.9f); break; default: break;
    }
}
void hitProp(Prop& p, float dmg, V2 imp, V2 pt) {
    b2Body_ApplyLinearImpulse(p.body, imp, pt, true); p.hp -= dmg;
    if (p.type == PR_CABINET || p.type == PR_COPIER) burst(PT_SPARK, pt, norm(imp) * -1.f, 4, 1.2f, 3, hex(0xffe08a), 0.02f, 0.25f); if (p.type == PR_COPIER && !p.broken) burst(PT_PAPER, pt, v2(0, 1), 3, 1.5f, 2, hex(0xe9e6da), 0.07f, 4); if (p.type == PR_COOLER && !p.broken) burst(PT_WATER, pt, norm(imp) * -1.f, 10, 0.5f, 3, hex(0x86c5e8), 0.03f, 0.9f);
    if (p.hp <= 0) breakProp(p, pt, imp);
}
void breakGlass(Glass& g, V2 at, V2 d) {
    if (g.broken || g.open) return; g.broken = true; b2DestroyBody(g.body); int n = (int)((g.y1 - g.y0) * 20); for (int i = 0; i < n; i++) { float y = rnd(g.y0, g.y1); float k = 1 / (1 + fabsf(y - at.y) * 1.6f); part(PT_GLASS, v2(g.x, y), v2(d.x * rnd(0.5f, 5) * k + rnd(-1, 1), rnd(-0.5f, 2)), hex(rnd() < 0.3f ? 0xe8f6ff : 0x8fbfd2), rnd(0.03f, 0.09f), rnd(1.4f, 3.5f)); }
    sndAt(S_GLASS, v2(g.x, at.y), 1, rnd(0.85f, 1.1f)); makeNoise(at, 16);
}
void openDoor(Door& d) { if (d.open || d.busted) return; d.open = true; if (b2Body_IsValid(d.body)) b2DestroyBody(d.body); d.body = b2_nullBodyId; sndAt(d.shutter ? S_SHUTTER : S_DOOR, v2(d.x, d.y + 1), 0.7f); if (d.onOpen) d.onOpen(); }
void closeDoor(Door& d) { d.open = false; d.busted = false; d.locked = true; if (!b2Body_IsValid(d.body)) { b2BodyDef bd = b2DefaultBodyDef(); d.body = b2CreateBody(W.id, &bd); b2ShapeDef sd = b2DefaultShapeDef(); sd.userData = &d.ref; sd.filter.categoryBits = C_DOOR; b2Polygon p = b2MakeOffsetBox(0.06f, d.h / 2, v2(d.x, d.y + d.h / 2), b2MakeRot(0)); b2CreatePolygonShape(d.body, &sd, &p); } sndAt(d.shutter ? S_SHUTTER : S_BUST, v2(d.x, d.y + 1), 0.8f); }
void bustDoor(Door& d, float dir) {
    if (d.open || d.busted) return; d.busted = true; if (b2Body_IsValid(d.body)) b2DestroyBody(d.body); d.body = b2_nullBodyId; Prop* p = addProp(PR_DEBRIS, d.x + dir * 0.12f, d.y + 0.02f, 9); setThrown(*p, 0.5f); b2Body_SetAwake(p->body, true); b2Body_SetLinearVelocity(p->body, v2(dir * 6, 1.5f)); b2Body_SetAngularVelocity(p->body, -dir * 3);
    burst(PT_CHUNK, v2(d.x, d.y + 1.1f), v2(dir, 0.3f), 18, 1.4f, 5, hex(0x8a6a48), 0.05f, 1.3f); burst(PT_DUST, v2(d.x, d.y + 1), v2(dir, 0), 14, 2, 2, hex(0x9a958c, 110), 0.14f, 1); sndAt(S_BUST, v2(d.x, d.y + 1), 1); shake(0.45f); makeNoise(v2(d.x, d.y), 14); if (d.onOpen) d.onOpen();
}
void explosionPush(V2 p, float r, float imp) {
    for (auto& q : W.props) if (!q->gone) { V2 d = b2Body_GetPosition(q->body) - p; float l = len(d); if (l < r) { float m = b2Body_GetMass(q->body); b2Body_ApplyLinearImpulseToCenter(q->body, (norm(d) + v2(0, 0.6f)) * (std::min(m, 20.f) * imp * (1 - l / r)), true); } }
}

// ---------- bullets ----------
void shootBullet(V2 p, V2 d, bool enemy, float dmg, float speed, int kind) { Bullet b = {}; b.p = b.start = p; b.v = d * speed; b.enemy = enemy; b.life = 1.2f; b.dmg = dmg; b.kind = kind; W.bullets.push_back(b); }
struct RayCtx { b2ShapeId id; V2 p, n; float f; bool hit; bool enemy, noCorpse; };
static float rayCb(b2ShapeId s, V2 p, V2 n, float f, void* ud) {
    RayCtx* c = (RayCtx*)ud; BodyRef* r = (BodyRef*)b2Shape_GetUserData(s); if (r) { if (r->kind == RK_PLAT) return -1; if (r->kind == RK_CHAR) { Char* k = (Char*)r->ptr; if (c->enemy != (k->kind == K_PLAYER) && !k->dead) return -1; if (k->kind == K_NPC) return -1; if ((c->enemy || c->noCorpse) && k->dead) return -1; } if (r->kind == RK_SHIELD && c->enemy) return -1; if (r->kind == RK_PROP) { int t = ((Prop*)r->ptr)->type; if (c->enemy || t == PR_CAN || (t == PR_DEBRIS)) return -1; } }
    c->hit = true; c->f = f; c->p = p; c->n = n; c->id = s; return f;
}
static void bulletStep(Bullet& b, float dt) {
    b.life -= dt; if (b.life <= 0) { b.dead = true; return; } for (int i = 9; i > 0; i--) b.trail[i] = b.trail[i - 1]; b.trail[0] = b.p; b.n = std::min(10, b.n + 1);
    RayCtx c = {}; c.enemy = b.enemy; c.noCorpse = b.pastCorpse; c.f = 1; b2QueryFilter f = b2DefaultQueryFilter(); b2World_CastRay(W.id, b.p, b.v * dt, f, rayCb, &c); if (!c.hit) { b.p = b.p + b.v * dt; return; }
    b.p = c.p; V2 d = norm(b.v); BodyRef* r = (BodyRef*)b2Shape_GetUserData(c.id); int k = r ? r->kind : RK_WORLD;
    if (k == RK_CHAR) {
        Char& t = *(Char*)r->ptr; int pt = r->part; bool head = pt == HEAD, leg = pt >= THIGH0, arm = pt >= UARM0 && pt <= HAND1; float m = head ? 3.2f : leg ? 0.62f : arm ? 0.55f : 1; if (head && t.look.cap && t.kind != K_PLAYER) m = 2.0f; if (t.kind == K_BOSS) m = head ? 1.7f : m; if (t.kind == K_PLAYER) m = 1;
        float push = (b.enemy ? 22 : head ? 24 : 52) * (t.kind == K_BOSS ? 0.8f : 1); if (b.kind == 1) { sndAt(S_TASER, c.p, 0.7f); burst(PT_SPARK, c.p, d * -1.f, 12, 2, 3, hex(0x9fd8ff), 0.03f, 0.4f); t.balance -= 0.3f; for (int i = UARM0; i <= HAND1; i++) t.stun[i] = 0.8f; }
        bool wasDead = t.dead; hitChar(t, pt, b.dmg * m, d * push, c.p, b.enemy ? nullptr : W.pl());
        burst(PT_BLOOD, c.p, d, head ? 22 : 11, 0.7f, head ? 5.f : 3.6f, hex(0), 0.04f, 1); burst(PT_BLOOD, c.p, d * -1.f, 4, 1, 1.6f, hex(0), 0.03f, 0.6f); if (S.blood) { b2RayResult w = rayWorld(c.p, c.p + d * 2.4f, C_WORLD); addDecal(w.hit ? w.point : c.p + d * rnd(0.3f, 1.1f) + v2(0, rnd(-0.2f, 0.2f)), head ? 0.3f : 0.18f, 1); }
        sndAt(head ? S_HEAD : S_FLESH, c.p, head ? 0.9f : 0.75f, rnd(0.92f, 1.08f)); if (!b.enemy && !wasDead) { if (G.hitMark < 0.6f) G.hitKind = t.dead ? 2 : head ? 1 : 0; G.hitMark = 1; if (head && t.dead) { G.slowOverride = std::max(G.slowOverride, 0.10f); } } if (wasDead) b.pastCorpse = true; /* bodies on the floor are not cover */ else b.dead = true;
    } else if (k == RK_PROP) { Prop& p = *(Prop*)r->ptr; hitProp(p, b.dmg, d * 14, c.p); burst(PT_SPARK, c.p, c.n, 5, 1, 3, hex(0xffd98a), 0.02f, 0.25f); sndAt(S_IMPACT, c.p, 0.5f, rnd(0.8f, 1.3f)); b.dead = p.type != PR_CUP && p.type != PR_PAPERS && p.type != PR_TROPHY && p.type != PR_KEYBOARD; if (!b.dead) b.p = b.p + d * 0.12f; }
    else if (k == RK_GLASS) { breakGlass(*(Glass*)r->ptr, c.p, d); b.p = b.p + d * 0.05f; b.dmg *= 0.95f; }
    else if (k == RK_DOOR) { Door& o = *(Door*)r->ptr; o.hp -= b.dmg; o.shakeT = 0.2f; o.holes++; burst(PT_CHUNK, c.p, c.n, 6, 1, 3, o.shutter ? hex(0x9aa0a8) : hex(0x8a6a48), 0.03f, 0.8f); sndAt(S_IMPACT, c.p, 0.6f, 0.7f); if (o.hp <= 0 && !o.locked && !o.shutter) bustDoor(o, d.x); b.dead = true; }
    else if (k == RK_SHIELD) { Char& t = *(Char*)r->ptr; t.shieldHp -= b.dmg; t.balance -= 0.13f; burst(PT_SPARK, c.p, c.n, 10, 1.1f, 4, hex(0xfff0b0), 0.025f, 0.35f); sndAt(S_IMPACT, c.p, 0.9f, 1.6f); for (int i : {CHEST, PELVIS}) b2Body_ApplyLinearImpulseToCenter(t.body[i], d * 9, true); if (t.shieldHp <= 0) { t.shield = false; b2DestroyBody(t.shieldBody); t.shieldBody = b2_nullBodyId; burst(PT_GLASS, c.p, d, 26, 1.6f, 4, hex(0xb8d8e8), 0.06f, 1.8f); sndAt(S_GLASS, c.p, 0.8f, 1.3f); knock(t, 0.8f); } b.dead = true; }
    else { burst(PT_DUST, c.p, c.n, 4, 1, 1, hex(0xa09c94, 120), 0.07f, 0.6f); burst(PT_SPARK, c.p, c.n, 6, 1.1f, 4, hex(0xffd98a), 0.02f, 0.25f); burst(PT_CHUNK, c.p, c.n, 3, 1, 2.4f, hex(0x8a8880), 0.03f, 0.9f); addDecal(c.p, 0.04f, 0); sndAt(S_IMPACT, c.p, 0.55f, rnd(0.85f, 1.2f)); if (!b.enemy) makeNoise(c.p, 6); b.dead = true; }
}
static void lightHits(Bullet& b, V2 from) {
    if (!b.enemy) for (size_t i = 0; i < W.targets.size(); i++) if (!W.targets[i].dead) { V2 d = b.p - from, q = W.targets[i].p; float t = clampf(b2Dot(q - from, d) / std::max(0.0001f, b2Dot(d, d)), 0, 1); if (len(from + d * t - q) < W.targets[i].r) { W.targets[i].dead = true; Fn f = W.targets[i].hit; f(); } }
    if (!b.enemy) for (auto& k : W.cams) if (!k.dead) { V2 d = b.p - from; float t = clampf(b2Dot(k.p - from, d) / std::max(0.0001f, b2Dot(d, d)), 0, 1); if (len(from + d * t - k.p) < 0.3f) { k.dead = true; burst(PT_SPARK, k.p, v2(0, -1), 20, 2, 4, hex(0xffe9a8), 0.03f, 0.7f); sndAt(S_SPARK, k.p, 0.9f); flashLight(k.p, hex(0xffd070), 3, 1.4f, 0.2f); } }
    for (auto& l : W.lights) if (l.fixture && !l.broken && !b.enemy) { V2 a = from, d = b.p - from; float t = clampf(b2Dot(l.p - a, d) / std::max(0.0001f, b2Dot(d, d)), 0, 1); if (len(a + d * t - l.p) < 0.3f) { l.broken = true; burst(PT_SPARK, l.p, v2(0, -1), 26, 1.6f, 4, hex(0xffe9a8), 0.03f, 0.8f); burst(PT_GLASS, l.p, v2(0, -1), 14, 1.4f, 2, hex(0xe8f6ff), 0.04f, 1.6f); flashLight(l.p, l.c, 5, 1.6f, 0.2f); sndAt(S_GLASS, l.p, 0.6f, 1.4f); } } }

// ---------- main physics step ----------
void worldStep(float dt) {
    W.time += dt; for (auto& c : W.chars) { for (int i = 0; i < NPART; i++) c->p0[i] = c->p1[i]; } for (auto& p : W.props) p->p0 = p->p1;
    for (size_t i = 0; i < W.chars.size(); i++) { Char& c = *W.chars[i]; if (i && !c.dead && c.kind != K_NPC && !cutActive()) { if (c.kind == K_BOSS) bossUpdate(c, dt); else aiUpdate(c, dt); } charControl(c, dt); }
    // soft separation so standing characters do not stack
    for (size_t i = 0; i < W.chars.size(); i++) for (size_t j = i + 1; j < W.chars.size(); j++) { Char &a = *W.chars[i], &b = *W.chars[j]; if (!a.active() || !b.active() || a.kind == K_NPC || b.kind == K_NPC || cutActive()) continue; V2 d = b.pos() - a.pos(); float mn = 0.44f; if (fabsf(d.x) < mn && fabsf(d.y) < 0.8f) { float f = (mn - fabsf(d.x)) * 2600 * sgn(d.x); b2Body_ApplyForceToCenter(a.body[PELVIS], v2(-f, 0), true); b2Body_ApplyForceToCenter(b.body[PELVIS], v2(f, 0), true); } }
    b2World_Step(W.id, std::max(dt, 1e-5f), 4);
    for (auto& c : W.chars) for (int i = 0; i < NPART; i++) c->p1[i] = b2Body_GetTransform(c->body[i]); for (auto& p : W.props) if (!p->gone && b2Body_IsAwake(p->body)) p->p1 = b2Body_GetTransform(p->body);
    b2ContactEvents ev = b2World_GetContactEvents(W.id); static float lastThud = 0;
    struct Brk { int k; void* p; V2 at, d; float s; Prop* by; }; vector<Brk> todo;
    for (int i = 0; i < ev.hitCount; i++) {
        b2ContactHitEvent& h = ev.hitEvents[i]; BodyRef* a = (BodyRef*)b2Shape_GetUserData(h.shapeIdA), *b = (BodyRef*)b2Shape_GetUserData(h.shapeIdB); if (!a || !b) continue; float s = h.approachSpeed;
        for (int k = 0; k < 2; k++) { std::swap(a, b);
            if (a->kind == RK_CHAR) { Char& c = *(Char*)a->ptr; if (s > 3 && W.time - lastThud > 0.07f && (c.down || c.dead)) { lastThud = W.time; sndAt(S_THUD, h.point, clampf(s * 0.05f, 0.1f, 0.6f), rnd(0.8f, 1.2f)); if (s > 5) burst(PT_DUST, h.point, v2(0, 1), 3, 2, 0.8f, hex(0x9a958c, 80), 0.08f, 0.6f); }
                if (b->kind == RK_PROP) { Prop* q = (Prop*)b->ptr; if (q->thrown > 0 && s > 3.5f && c.kind != K_BOSS) { setThrown(*q, 0); todo.push_back({0, &c, h.point, b2Body_GetLinearVelocity(q->body), s, q}); } else if (!c.down && !c.dead && s > 5 && c.kind != K_BOSS && b2Body_GetMass(q->body) > 5) c.balance -= 0.4f; } }
            if (a->kind == RK_PROP && s > 4.5f) { Prop* q = (Prop*)a->ptr; if (q->type != PR_VENDING && q->type != PR_CAN && q->type != PR_DEBRIS) todo.push_back({1, q, h.point, h.normal, s, nullptr}); }
            if (a->kind == RK_PROP && s > 2.2f && W.time - lastThud > 0.05f) { lastThud = W.time; sndAt(S_CLUNK, h.point, clampf(s * 0.06f, 0.05f, 0.5f), rnd(0.8f, 1.3f)); }
            if (a->kind == RK_GLASS && s > 3.8f) { V2 vv = v2(0, 0); if (b->kind == RK_CHAR) vv = ((Char*)b->ptr)->vel(); todo.push_back({2, a->ptr, h.point, vv, s, nullptr}); } }
    }
    for (auto& t : todo) { if (t.k == 0) { Char& c = *(Char*)t.p; if (!c.dead) { hitChar(c, CHEST, c.kind == K_PLAYER ? 14.f : 20.f, norm(t.d) * 90, t.at, nullptr); if (c.balance < 0.35f) knock(c, 0.8f); } } else if (t.k == 1) { Prop& q = *(Prop*)t.p; if (!q.broken) hitProp(q, (t.s - 4) * 7, v2(0, 0), t.at); } else { Glass& g = *(Glass*)t.p; if (!g.broken) breakGlass(g, t.at, len(t.d) > 1 ? norm(t.d) : v2(1, 0)); } }
    for (size_t i = 0; i < W.bullets.size(); i++) { V2 f = W.bullets[i].p; Bullet b = W.bullets[i]; bulletStep(b, dt); lightHits(b, f); W.bullets[i] = b; } W.bullets.erase(std::remove_if(W.bullets.begin(), W.bullets.end(), [](const Bullet& b) { return b.dead; }), W.bullets.end());
    for (size_t i = 0; i < W.props.size(); i++) { Prop& p = *W.props[i]; if (p.gone) continue; if (p.thrown > 0) setThrown(p, std::max(0.f, p.thrown - dt));
        if (p.type == PR_EXT && p.t > 0) { p.t -= dt; b2Transform t = b2Body_GetTransform(p.body); V2 up = b2RotateVector(t.q, v2(0, 1)); b2Body_ApplyForceToCenter(p.body, up * -170.f, true); if (rnd() < dt * 90) part(PT_FOAM, t.p + up * 0.28f, up * rnd(3, 6) + v2(rnd(-1, 1), rnd(-1, 1)), hex(0xe6ecef, 120), rnd(0.12f, 0.3f), rnd(1, 2.2f)); for (auto& c : W.chars) if (c->kind != K_PLAYER && c->active() && len(c->pos(CHEST) - t.p) < 2.2f) { c->st = ST_STUNNED; c->stT = 0; c->balance -= dt * 0.7f; if (c->balance < 0) knock(*c, 1.5f); } }
        if (p.type == PR_CUP && !p.broken && b2Rot_GetAngle(p.p1.q) * b2Rot_GetAngle(p.p1.q) > 0.8f) { p.broken = true; burst(PT_WATER, p.p1.p, v2(0, 1), 6, 1.5f, 1, hex(0x5a3a22), 0.03f, 0.7f); addDecal(v2(p.p1.p.x, groundAt(p.p1.p.x, p.p1.p.y + 0.05f)), 0.14f, 2); }
        if (p.p1.p.y < W.bound0.y - 8) p.gone = true; }
    for (auto& p : W.props) if (p->gone && b2Body_IsValid(p->body)) { b2DestroyBody(p->body); p->body = b2_nullBodyId; }
    if (!W.chars.empty() && W.pl()->pos().y < W.bound0.y - 4) setPlaced(*W.pl(), W.cpPos.empty() ? v2(2, 0) : W.cpPos[std::min(W.cp, (int)W.cpPos.size() - 1)]); // safety net: never lose the player out of the level
    for (auto& c : W.chars) if (c->kind != K_PLAYER && !c->dead && c->pos().y < W.bound0.y - 1) setPlaced(*c, v2(W.arenaB > W.arenaA ? clampf(c->pos().x, W.arenaA + 1, W.arenaB - 1) : W.pl()->pos().x, 0.05f)); // nobody an objective depends on may be lost
    // timers, triggers, group watches
    for (size_t i = 0; i < W.timers.size(); i++) W.timers[i].t -= dt; for (size_t i = 0; i < W.timers.size();) if (W.timers[i].t <= 0) { Fn f = W.timers[i].fn; W.timers.erase(W.timers.begin() + i); f(); } else i++;
    if (!W.chars.empty() && !cutActive() && !W.pl()->dead) { V2 p = W.pl()->pos(); for (size_t i = 0; i < W.trig.size(); i++) { Trigger& t = W.trig[i]; if (!t.done && p.x > t.x0 && p.x < t.x1 && p.y > t.y0 && p.y < t.y1) { t.done = true; Fn f = t.fn; f(); } } }
    for (size_t i = 0; i < W.watch.size(); i++) if (!W.watch[i].done) { bool any = false; for (auto& c : W.chars) if (c->group == W.watch[i].g && !c->dead) any = true; if (!any) { W.watch[i].done = true; Fn f = W.watch[i].fn; f(); } }
    // corpse cleanup: keep the most recent bodies, drop far or old ones
    int dead = 0; for (auto& c : W.chars) dead += c->dead && c->kind != K_PLAYER; if (dead > 12) for (size_t i = 1; i < W.chars.size(); i++) if (W.chars[i]->dead && W.chars[i]->deadT > 6 && fabsf(W.chars[i]->pos().x - G.cam.p.x) > 11) { charRemove(*W.chars[i]); W.chars.erase(W.chars.begin() + i); break; }
    if (dead > 20) for (size_t i = 1; i < W.chars.size(); i++) if (W.chars[i]->dead && W.chars[i].get() != G.boss) { charRemove(*W.chars[i]); W.chars.erase(W.chars.begin() + i); break; }
}

// ---------- particles ----------
struct Particle { V2 p, v; Color c; float size, life, max, a, w; int t; bool rest; };
static vector<Particle> PS; static const int maxP[3] = {500, 1200, 2400};
int particleCount() { return (int)PS.size(); } void clearParticles() { PS.clear(); PS.reserve(2500); }
void part(int t, V2 p, V2 v, Color c, float size, float life) { if ((int)PS.size() >= maxP[S.fx]) return; if (t == PT_BLOOD) c = S.blood ? hex(rnd() < 0.4f ? 0x8f1820 : 0xb3202a, 255) : hex(rnd() < 0.5f ? 0xe9e6da : 0xe8ff3a, 255); PS.push_back({p, v, c, size, life, life, rnd(0, 6), rnd(-9, 9), t, false}); }
void burst(int t, V2 p, V2 d, int n, float spread, float speed, Color c, float size, float life) { d = norm(d); float a = atan2f(d.y, d.x); if (S.fx == 0) n = (n + 1) / 2; for (int i = 0; i < n; i++) { float k = a + rnd(-spread, spread) * 0.6f; part(t, p, v2(cosf(k), sinf(k)) * (speed * rnd(0.3f, 1.15f)), c, size * rnd(0.6f, 1.3f), life * rnd(0.6f, 1.2f)); } }
void addDecal(V2 p, float r, int type) { if (W.decals.size() > 260) W.decals.erase(W.decals.begin()); W.decals.push_back({p, r, type, rnd(0, 6)}); }
void flashLight(V2 p, Color c, float r, float k, float life) { Light l = {p, c, r, k}; l.life = l.maxLife = life; l.shadow = r > 3; dynLights.push_back(l); }
void updateParticles(float dt) {
    for (size_t i = 0; i < PS.size();) { Particle& p = PS[i]; p.life -= dt; if (p.life <= 0) { PS[i] = PS.back(); PS.pop_back(); continue; } i++; if (p.rest) continue; bool solid = p.t == PT_GLASS || p.t == PT_CASING || p.t == PT_CHUNK || p.t == PT_BLOOD || p.t == PT_PAPER || p.t == PT_WATER || p.t == PT_SPARK || p.t == PT_MAG;
        switch (p.t) { case PT_SMOKE: case PT_DUST: case PT_FOAM: p.v = p.v * expf(-2.6f * dt); p.v.y += dt * (p.t == PT_SMOKE ? 0.7f : 0.1f); p.size += dt * (p.t == PT_FOAM ? 0.45f : 0.25f); break; case PT_EMBER: p.v.x += sinf(p.a + G.t * 3) * dt; p.v.y += dt * 0.3f; break; case PT_PAPER: p.v = p.v * expf(-1.7f * dt); p.v.y -= 2.4f * dt; p.v.x += sinf(p.a + p.life * 5) * 3 * dt; p.a += p.w * dt * 0.3f; break; case PT_RING: p.size += dt * p.v.x; break; case PT_FLASH: break; default: p.v.y -= 13 * dt; p.a += p.w * dt; }
        if (p.t == PT_RING) continue; V2 n = p.p + p.v * dt;
        if (solid) { b2QueryFilter f = b2DefaultQueryFilter(); f.maskBits = C_WORLD; b2RayResult r = b2World_CastRayClosest(W.id, p.p, p.v * dt, f); if (r.hit) { if (p.t == PT_BLOOD) { addDecal(r.point, 0.05f, 1); p.life = 0; continue; } if (p.t == PT_WATER) { p.life = 0; continue; } n = r.point + r.normal * 0.01f; float d = b2Dot(p.v, r.normal); p.v = (p.v - r.normal * (1.35f * d)) * 0.55f; p.w *= 0.6f; if (p.t == PT_CASING && fabsf(d) > 1.5f) sndAt(S_TICK, n, 0.12f, rnd(1.6f, 2.2f)); if (len(p.v) < 0.4f && r.normal.y > 0.5f) p.rest = true; } }
        p.p = n; }
    for (size_t i = 0; i < dynLights.size();) { dynLights[i].life -= dt; if (dynLights[i].life <= 0) dynLights.erase(dynLights.begin() + i); else i++; }
}
void drawParticles(int layer) {
    if (layer == 0) { for (auto& p : PS) { float k = p.life / p.max; if (p.t == PT_BLOOD || p.t == PT_WATER) { Color c = p.c; c.a = 0; cap(p.p, p.p - p.v * 0.018f, p.size * 0.5f, p.size * 0.2f, c); } else if (p.t == PT_GLASS || p.t == PT_CHUNK || p.t == PT_CASING || p.t == PT_PAPER || p.t == PT_MAG) { Color c = p.c; c.a = 0; if (p.t == PT_GLASS && sinf(p.a * 2) > 0.7f) c = hex(0xffffff, 120); Xf t; t.p = p.p; t.c = cosf(p.a); t.s = sinf(p.a); float w = p.size, h = p.t == PT_PAPER ? p.size * (0.4f + 0.6f * fabsf(cosf(p.a * 1.7f))) : p.t == PT_CASING ? p.size * 0.5f : p.size * 0.6f; if (k < 0.15f) { w *= k / 0.15f; h *= k / 0.15f; } Q(t, -w / 2, -h / 2, w, h, c); } } }
    else if (layer == 1) { for (auto& p : PS) if (p.t == PT_SMOKE || p.t == PT_DUST || p.t == PT_FOAM) { Color c = p.c; float k = p.life / p.max; c.a = (unsigned char)(c.a * std::min(1.f, k * 1.6f)); disc(p.p, p.size, c); } }
    else for (auto& p : PS) { float k = p.life / p.max; if (p.t == PT_SPARK) { Color c = p.c; c.a = (unsigned char)(255 * std::min(1.f, k * 2)); L(p.p, p.p - p.v * 0.02f, p.size, c); } else if (p.t == PT_EMBER) { Color c = p.c; c.a = (unsigned char)(255 * std::min(1.f, k * 2)); disc(p.p, p.size, c); } else if (p.t == PT_FLASH) { Color c = p.c; c.a = (unsigned char)(255 * k); disc(p.p, p.size, c); } else if (p.t == PT_RING) { Color c = p.c; c.a = (unsigned char)(160 * k); for (int i = 0; i < 40; i++) { float a = i * PI / 20, b = (i + 1) * PI / 20; L(p.p + v2(cosf(a), sinf(a)) * p.size, p.p + v2(cosf(b), sinf(b)) * p.size, 0.05f, c); } } }
}
