// DEADLINE - shared types and system interfaces.
#pragma once
#include "raylib.h"
#include "rlgl.h"
#include "box2d/box2d.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <vector>

using V2 = b2Vec2;
using std::string;
using std::vector;
using Fn = std::function<void()>;

// ---------- math ----------
inline V2 v2(float x, float y) { return {x, y}; }
inline float len(V2 a) { return sqrtf(a.x * a.x + a.y * a.y); }
inline V2 norm(V2 a) { float l = len(a); return l > 1e-6f ? v2(a.x / l, a.y / l) : v2(1, 0); }
inline float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline V2 lerpv(V2 a, V2 b, float t) { return v2(lerpf(a.x, b.x, t), lerpf(a.y, b.y, t)); }
inline float smooth(float t) { t = clampf(t, 0, 1); return t * t * (3 - 2 * t); }
inline float damp(float a, float b, float k, float dt) { return lerpf(a, b, 1 - expf(-k * dt)); }
inline float wrapA(float a) { while (a > PI) a -= 2 * PI; while (a < -PI) a += 2 * PI; return a; }
inline float sgn(float x) { return x < 0 ? -1.f : 1.f; }
inline float hangAngle(V2 d) { return atan2f(d.x, -d.y); } // angle of a limb whose rest direction is straight down
inline V2 hangDir(float a) { return v2(sinf(a), -cosf(a)); }
float rnd(float a = 0, float b = 1);
inline int rndi(int a, int b) { return (int)floorf(rnd((float)a, b + 0.999f)); }
inline Color hex(unsigned c, int a = 0) { return {(unsigned char)(c >> 16), (unsigned char)(c >> 8), (unsigned char)c, (unsigned char)a}; }
inline Color mul(Color c, float k) { auto f = [&](int v) { return (unsigned char)clampf(v * k, 0, 255); }; return {f(c.r), f(c.g), f(c.b), c.a}; }
inline Color mixc(Color a, Color b, float t) { auto f = [&](int x, int y) { return (unsigned char)lerpf((float)x, (float)y, t); }; return {f(a.r, b.r), f(a.g, b.g), f(a.b, b.b), f(a.a, b.a)}; }

// ---------- settings / save ----------
enum Action { A_LEFT, A_RIGHT, A_JUMP, A_CROUCH, A_SPRINT, A_SHOOT, A_FOCUS, A_RELOAD, A_INTERACT, A_BULLET, A_SHOVE, A_PAUSE, A_COUNT };
extern const char* actionNames[A_COUNT];
struct Settings {
    int resIdx = 2, fullscreen = 1, vsync = 1, quality = 2, internalIdx = 2, pixelSize = 1, pixelIntensity = 80, pixelOn = 1, nearest = 1, crt = 0, fx = 2;
    int volMaster = 80, volMusic = 70, volSfx = 85, volVoice = 80, volAmb = 70, sens = 100, shake = 1, blood = 1;
    int subtitles = 1, bigText = 0, contrastOutline = 0, aimAssist = 0, reduceFlash = 0, assist = 0; // accessibility
    int keys[A_COUNT];
};
extern Settings S;
extern const int resW[], resH[], resN, internalH[], internalN;
struct SaveData { int has = 0, chapter = 0, cp = 0, mag = 12, reserve = 0, hp = 100, gun = 0, kills = 0, heads = 0, docs = 0, deaths = 0; float time = 0; };
extern SaveData SV;
void loadSettings(); void saveSettings(); void loadSave(); void writeSave(); string dataPath(const char* f);

// ---------- input ----------
struct Input { bool held[A_COUNT] = {}, pressed[A_COUNT] = {}; V2 aim = {0, 0}; };
extern Input In;
bool keyHeld(int code); bool keyPressed(int code); string keyName(int code); string moveHint();

// ---------- physics categories ----------
enum : uint64_t { C_WORLD = 1, C_PLAT = 2, C_PROP = 4, C_CHAR = 8, C_LIMP = 16, C_GLASS = 32, C_SHIELD = 64, C_DOOR = 128, C_THROWN = 256, C_CORPSE = 512 };
enum RefKind { RK_WORLD, RK_CHAR, RK_PROP, RK_GLASS, RK_DOOR, RK_SHIELD, RK_PLAT };
struct BodyRef { int kind = RK_WORLD; void* ptr = nullptr; int part = 0; float top = 0; bool ramp = false; V2 a = {0, 0}, b = {0, 0}; };

// ---------- characters ----------
enum Part { HEAD, CHEST, PELVIS, UARM0, FARM0, HAND0, UARM1, FARM1, HAND1, THIGH0, SHIN0, FOOT0, THIGH1, SHIN1, FOOT1, NPART };
enum Kind { K_PLAYER, K_EMPLOYEE, K_AGGRO, K_GUARD, K_GUNNER, K_BOSS, K_NPC };
enum AIState { ST_IDLE, ST_PATROL, ST_SUSPICIOUS, ST_INVESTIGATE, ST_CHASE, ST_ATTACK, ST_STUNNED, ST_DOWN, ST_RECOVER, ST_DEAD };
enum Pose { P_LOCO, P_SIT, P_CRAWL };
struct Look { Color skin = hex(0xd9a27e), hair = hex(0x2e2320), top = hex(0xd8dce0), bottom = hex(0x2b3040), shoe = hex(0x15151c), tie = hex(0xb5382c); int hairStyle = 0; bool hasTie = true, skirt = false, vest = false, cap = false, glasses = false, jacket = false, lanyard = false; };
struct Char {
    int kind = K_EMPLOYEE; Look look; float sc = 1;
    b2BodyId body[NPART]; b2ShapeId shape[NPART]; b2JointId joint[NPART]; BodyRef ref[NPART];
    b2Transform p0[NPART], p1[NPART];
    b2BodyId shieldBody = b2_nullBodyId; BodyRef shieldRef; bool shield = false;
    // intent
    float moveX = 0; bool crouch = false; int dir = 1; int pose = P_LOCO, lastPose = P_LOCO; float aimAng = 0; bool aiming = false, armed = false;
    bool handOn[2] = {false, false}; V2 handT[2]; float handKp = 22; float lookAng = 0; float speedMul = 1; float leanX = 0; float sitH = 0.58f; float recline = 0;
    // physical state
    float hp = 100, maxHp = 100, balance = 1, stun[NPART] = {}, gait = 0, crouchA = 0, faceA = 1, recoil = 0, landDip = 0, jumpT = 0, downT = 0, rec = 1, recH = 0.3f, walkSeed = 0, airT = 0, hurtFlash = 0, flinch = 0, poise = 1;
    bool grounded = true, onPlat = false, dead = false, down = false, legsSolid = false; float groundY = 0, dropT = 0, slopeN = 0; float deadT = 0;
    float snagT = 0, ghostT = 0; float strengthMul = 1; bool invuln = false;
    // AI
    int st = ST_IDLE; float stT = 0, think = 0, atkT = 0, atkCd = 0, seenT = 0, alertT = 0; V2 goal = {0, 0}; float patrolA = 0, patrolB = 0; int group = 0; bool token = false, hypno = true, passive = false, dormant = false, struck = false, legless = false, scripted = false; int phase = 0, atk = 0, voice = 0; float laser = 0, shieldHp = 0, seenBody = 0;
    V2 pos(int p = PELVIS) const { return b2Body_GetPosition(body[p]); }
    V2 vel(int p = PELVIS) const { return b2Body_GetLinearVelocity(body[p]); }
    float ang(int p) const { return b2Rot_GetAngle(b2Body_GetRotation(body[p])); }
    bool active() const { return !dead && !down; }
};
Look randomLook(int kind);
Char* spawnChar(int kind, V2 feet, int dir, const Look& look, float sc = 1);
void charControl(Char& c, float dt);
void charRemove(Char& c);
void knock(Char& c, float time);
void killChar(Char& c);
void jump(Char& c, float v);
void hitChar(Char& c, int part, float dmg, V2 impulse, V2 point, Char* from);
V2 muzzle(const Char& c, V2* dir = nullptr);
void setRagdollFilter(Char& c, bool limp);
void setPlaced(Char& c, V2 feet);

// ---------- props ----------
enum PropT { PR_CHAIR, PR_MONITOR, PR_KEYBOARD, PR_CUP, PR_CABINET, PR_PLANT, PR_COOLER, PR_BIN, PR_EXT, PR_VENDING, PR_COPIER, PR_PAPERS, PR_PHONE, PR_BOX, PR_TROPHY, PR_CAN, PR_DEBRIS, PR_LEATHER, PR_CLUB, PR_COUNT };
struct Prop { int type; b2BodyId body; BodyRef ref; b2Transform p0, p1; float hp = 1, t = 0, hw, hh; bool broken = false, gone = false; int var = 0; string text; float thrown = 0; };
struct Glass { float x, y0, y1; b2BodyId body; BodyRef ref; bool broken = false; float hp = 1; bool frosted = false, outer = false, open = false; };
struct Door { float x, y; float h = 2.2f; b2BodyId body; BodyRef ref; bool open = false, locked = false, shutter = false, busted = false; float a = 0, hp = 200, shakeT = 0; string msg; int sec = 0, holes = 0; Fn onOpen; };
Prop* addProp(int type, float x, float y, int var = 0);
void setThrown(Prop& p, float t);
void hitProp(Prop& p, float dmg, V2 impulse, V2 point);
void breakGlass(Glass& g, V2 at, V2 dir);
void bustDoor(Door& d, float dir);
void openDoor(Door& d); void closeDoor(Door& d);

// ---------- world ----------
struct Light { V2 p; Color c; float r, k; float dirA = 0, cone = -1; int flicker = 0; bool shadow = true, on = true, fixture = false, broken = false; float seed = 0, life = 0, maxLife = 0; bool emergency = false; };
struct Solid { float x, y, w, h; int mat; };
struct Ramp { V2 a, b; };
struct Desk { float x, y, w, h; int style; };
struct Room { float x0, x1, y0, y1; int theme; };
struct Decor { int type; float x, y; string text; int var; };
enum DecorT { D_POSTER, D_WINDOW, D_CLOCK, D_BOARD, D_PIPE, D_SIGN, D_CUBE, D_SHELF, D_SCREEN, D_ART, D_ELEV, D_CAMERA, D_STAINS, D_CABLES, D_EXIT, D_LOCKER, D_SERVER, D_TIMECLOCK, D_TURNSTILE, D_REVDOOR, D_CHART, D_NOTICE, D_COLUMN, D_SOFA, D_TREE, D_CAR, D_LAMP, D_STEAM, D_VENT, D_COUNTER, D_BLINDS, D_FACADE };
struct Interact { V2 p; string prompt; Fn fn; bool once = true, done = false; float r = 1.1f; bool glow = true; int icon = 0; };
struct Trigger { float x0, x1, y0, y1; Fn fn; bool done = false; };
struct Timer { float t; Fn fn; };
struct GroupWatch { int g; Fn fn; bool done = false; };
struct Cam { V2 p = {0, 0}, target = {0, 0}; float zoom = 1, shake = 0, kick = 0; V2 kickDir = {0, 0}; };
struct SecCam { V2 p; float a = 0, alert = 0; bool dead = false; float range = 8; };
struct Bullet { V2 p, v, start; bool enemy; float life; float dmg; V2 trail[10]; int n = 0; int kind = 0; bool dead = false, pastCorpse = false; };
struct Target { V2 p; float r; Fn hit; bool dead = false; int id = 0; };
struct Decal { V2 p; float r; int type; float a; };
struct World {
    b2WorldId id = b2_nullWorldId; int chapter = 0, sec = 0, cp = 0; float time = 0;
    vector<std::unique_ptr<Char>> chars; vector<std::unique_ptr<Prop>> props; vector<std::unique_ptr<Glass>> glass; vector<std::unique_ptr<Door>> doors;
    vector<Light> lights; vector<Solid> solids; vector<Ramp> ramps; vector<Desk> desks; vector<Room> rooms; vector<Decor> decor;
    vector<Interact> inter; vector<Trigger> trig; vector<Timer> timers; vector<GroupWatch> watch; vector<SecCam> cams; vector<Bullet> bullets; vector<Decal> decals; vector<Target> targets; float arenaA = 0, arenaB = 0; Fn camAlarm; float collapseX = -999, collapseV = 0; float facadeOff = 0;
    vector<std::unique_ptr<BodyRef>> refs; vector<V2> cpPos;
    V2 bound0, bound1; Color ambient = hex(0x303848); Color fogC = hex(0x8fa0b0); float fog = 0.1f; float power = 1; float alarm = 0; string objective; float objT = 0;
    float outsideY = -20; float quake = 0; V2 sound = {0, 0}; float soundT = -10, soundR = 0; float tension = 0; int skyline = 0; float smoke = 0; bool lightsOut = false;
    Char* pl() { return chars[0].get(); }
};
extern World W;
void buildChapter(int ch, int cp);
void worldReset();
void worldStep(float dt);
void after(float t, Fn fn);
void makeNoise(V2 p, float r);
b2RayResult rayWorld(V2 a, V2 b, uint64_t mask);
bool los(V2 a, V2 b);
float groundAt(float x, float y, uint64_t mask = C_WORLD | C_PLAT);
void shootBullet(V2 p, V2 dir, bool enemy, float dmg, float speed, int kind = 0);
void explosionPush(V2 p, float r, float imp);
void chapterUpdate(float dt); bool turnstileOpen();

// ---------- particles ----------
enum PT { PT_SPARK, PT_SMOKE, PT_BLOOD, PT_PAPER, PT_GLASS, PT_CASING, PT_DUST, PT_WATER, PT_CHUNK, PT_FLASH, PT_EMBER, PT_FOAM, PT_RING, PT_MAG };
void part(int t, V2 p, V2 v, Color c, float size, float life);
void burst(int t, V2 p, V2 dir, int n, float spread, float speed, Color c, float size, float life);
void updateParticles(float dt); void drawParticles(int layer); void clearParticles(); int particleCount();
void addDecal(V2 p, float r, int type);
void flashLight(V2 p, Color c, float r, float k, float life);

// ---------- AI ----------
void aiUpdate(Char& c, float dt);
void bossUpdate(Char& c, float dt); void aiReset();
extern float hypnoPulse; extern V2 hypnoP; extern int bossScreens;

// ---------- game ----------
enum Mode { M_LOADING, M_MENU, M_PLAY, M_CUT, M_PAUSE, M_SETTINGS, M_CREDITS, M_DEAD, M_READ };
struct PlayerState { int mag = 0, reserve = 0, magSize = 12; float shotCd = 0, reloadT = 0, energy = 100, hp = 100, spread = 0, hurtT = 0, shoveCd = 0, regenT = 0, emptyT = 0, stepT = 0; bool gun = false, reloading = false; int bagde = 0; float focus = 0; bool lock = false; };
extern PlayerState P;
struct Game {
    int mode = M_LOADING, back = M_MENU; float t = 0, dt = 0; float timeScale = 1, btA = 0; bool bt = false; Cam cam; float fade = 1, fadeT = 0, fadeSpd = 1; float letter = 0; float dmgFx = 0, flash = 0;
    float btMin = 0; string toast; float toastT = 0; string tut; float tutT = 0; string title, subtitle; float titleT = 0; string docTitle, docBody; int docStyle = 0; float deadT = 0; bool quit = false; float menuT = 0; bool camLock = false; float hitMark = 0; int hitKind = 0; float alpha = 1; float creditsT = 0; int bossBar = 0; Char* boss = nullptr; float overlayT = 0; Fn overlay; float slowOverride = -1; float combat = 0;
};
extern Game G;
void startChapter(int ch, int cp, bool card = true);
void checkpoint(int idx);
void setObjective(const string& s); void toast(const string& s); void tutorial(const string& s, float t = 6); void readDoc(const string& title, const string& body, int style = 0);
void fadeTo(float a, float dur);
void playerUpdate(float dt, float realDt); void cameraUpdate(float dt);
void shake(float k);

// ---------- cutscene / dialogue ----------
struct Line { string who, text; float dur; };
void say(const string& who, const string& text, float dur = 0); void clearSay(); void updateSay(float dt); void drawSay();
void playCut(std::function<bool(float, float)> fn, Fn onEnd = nullptr, bool skippable = true);
void updateCut(float dt); bool cutActive(); void skipCut();
bool at(float t0); // true once when the running cutscene passes t0
void camKey(float t0, float t1, V2 a, V2 b, float za, float zb);
void csIntro(); void csOutro(); void csGreg(Char* g); void csBossIntro(Char* b); void csBossPhase(Char* b, int ph); void csBossEnd(Char* b); void csRecording(Fn end); void csCollapse();
void drawMailOverlay(float t, int phase);

// ---------- render ----------
extern int IW, IH; extern float PPM; extern float viewH; // internal size, pixels per metre
void renderInit(); void renderResize(); void renderFrame(); void applyVideo();
Vector2 w2p(V2 p); V2 screenToWorld(Vector2 m);
void poly(const Vector2* p, int n, Color c); void disc(V2 p, float r, Color c); void discPx(float x, float y, float r, Color c); void cap(V2 a, V2 b, float ra, float rb, Color c, float grow = 0);
void R(float x, float y, float w, float h, Color c); void L(V2 a, V2 b, float w, Color c); void quad(V2 a, V2 b, V2 c, V2 d, Color col);
void WT(const char* s, float x, float y, float h, Color c, int align = 0); // world text
struct Xf { V2 p; float c = 1, s = 0, f = 1; V2 operator()(float x, float y) const { x *= f; return v2(p.x + c * x - s * y, p.y + s * x + c * y); } };
Xf xf(const b2Transform& t, float f = 1); void Q(const Xf& t, float x, float y, float w, float h, Color c);
enum BM { BM_OPAQUE, BM_GLASS, BM_ADD }; void blend(int m);
b2Transform lerpTf(const b2Transform& a, const b2Transform& b, float t);
void drawChar(Char& c); void drawCharOcc(Char& c); void drawProp(Prop& p); void drawWorldBack(); void drawWorldMid(); void drawWorldFront(); void drawOutside();
extern vector<Light> dynLights; float lightLevelPub(const Light& l);

// ---------- UI ----------
extern int UW, UH; void uiUpdate(); void uiDraw(); void menuOpen(int mode); void text(const char* s, float x, float y, int sz, Color c, int align = 0); int textW(const char* s, int sz);
Vector2 uiMouse(); extern Vector2 vmouse; extern bool mouseCaptured;

// ---------- audio ----------
enum Snd { S_SHOT, S_DRY, S_RELOAD1, S_RELOAD2, S_IMPACT, S_FLESH, S_HEAD, S_GLASS, S_THUD, S_STEP1, S_STEP2, S_DOOR, S_LOCKED, S_BUST, S_ELEV, S_DING, S_MAIL, S_KEY, S_BUZZ, S_ROOM, S_ALARM, S_GROAN1, S_GROAN2, S_GROAN3, S_SCREAM, S_CRASH, S_BTIN, S_BTOUT, S_TICK, S_PICK, S_UI, S_UI2, S_PUNCH, S_SWING, S_WATER, S_SPARK, S_VIBE, S_TASER, S_BOOM, S_PULSE, S_ROAR, S_FOAM, S_HEART, S_WIND, S_PAPER, S_CLUNK, S_STAMP, S_SHUTTER, S_BABBLE, S_COUNT };
enum Bus { B_SFX, B_VOICE, B_AMB };
enum Track { TR_NONE = -1, TR_CALM, TR_TENSION, TR_COMBAT, TR_BOSS, TR_ESCAPE, TR_END, TR_COUNT };
void audioInit(); bool audioReady(); float audioProgress(); void audioShutdown(); void audioUpdate(float dt);
void snd(int s, float vol = 1, float pitch = 1, float pan = 0, int bus = B_SFX); void sndAt(int s, V2 p, float vol = 1, float pitch = 1, int bus = B_SFX);
void amb(int s, float vol); // set looping ambience level
void music(int track, float fade = 1.5f); void exportAudio(const char* dir);
extern int soundCount[S_COUNT];

// ---------- test bot ----------
extern bool botOn; void botUpdate(float dt);
