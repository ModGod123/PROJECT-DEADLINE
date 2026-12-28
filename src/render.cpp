// Pixel pipeline: albedo -> occluders -> light accumulation -> composite -> trails -> bloom -> upscale/post -> UI.
#include "game.h"
int IW = 640, IH = 360, UW = 640, UH = 360; float PPM = 56, viewH = 6.4f;
vector<Light> dynLights;
static const int M = 4; // hidden border so sub-pixel camera scroll never shows an edge
static RenderTexture2D tAlb, tLight, tOcc, tLit, tHist[2], tB1, tB2, tUI; static int hist = 0; static bool ready = false;
static Shader shWorld, shLight, shComp, shHist, shBright, shBlur, shPost;
static float camPxX = 0, camPxY = 0, fracX = 0, fracY = 0;

static const char* FS_WORLD = R"(#version 330
in vec2 fragTexCoord; in vec4 fragColor; uniform sampler2D texture0; out vec4 o;
void main(){ vec4 t=texture(texture0,fragTexCoord); if(t.a<0.5) discard; o=vec4(t.rgb*fragColor.rgb,fragColor.a);} )";
static const char* FS_LIGHT = R"(#version 330
uniform sampler2D texture0; uniform vec2 res; uniform vec2 lp; uniform float rad; uniform vec3 col; uniform vec2 ldir; uniform float cone; uniform int steps; out vec4 o;
float bay(vec2 p){ ivec2 i=ivec2(mod(p,4.0)); int m[16]=int[16](0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5); return (float(m[i.x+i.y*4])+0.5)/16.0; }
void main(){
 vec2 p=gl_FragCoord.xy; vec2 d=lp-p; float dist=length(d); float a=clamp(1.0-dist/rad,0.0,1.0); if(a<=0.0) discard; a=a*a*(1.0+0.6*a);
 if(cone>-1.0){ float c=dot(-d/max(dist,0.001),ldir); a*=smoothstep(cone,cone+0.35,c); a+=0.25*pow(clamp(1.0-dist/(rad*0.18),0.0,1.0),2.0); }
 vec2 self=texture(texture0,p/res).rg; float sh=1.0;
 if(self.r>0.5) a*=0.55;
 else if(steps>0){ float hitW=0.0,hitC=0.0; float j=bay(p);
  for(int i=0;i<steps;i++){ float t=(float(i)+j)/float(steps); if(t>0.96) break; vec2 q=p+d*t; vec2 s=texture(texture0,q/res).rg; if(s.r>0.5&&t*dist>2.0) hitW+=1.0; if(s.g>0.5) hitC+=1.0; }
  sh=1.0-min(hitW*0.6,1.0); if(self.g<0.5) sh*=1.0-min(hitC*0.28,0.62); }
 o=vec4(col*a*sh,1.0);} )";
static const char* FS_COMP = R"(#version 330
in vec2 fragTexCoord; uniform sampler2D texture0; uniform sampler2D tl; uniform sampler2D tocc; uniform vec2 res; uniform vec2 cam; uniform vec3 amb; uniform vec4 fog; uniform float time; uniform float levels; uniform int quality; uniform float px; out vec4 o;
float bay(vec2 p){ ivec2 i=ivec2(mod(p,4.0)); int m[16]=int[16](0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5); return (float(m[i.x+i.y*4])+0.5)/16.0-0.5; }
float h(vec2 p){ return fract(sin(dot(p,vec2(127.1,311.7)))*43758.5); }
float n(vec2 p){ vec2 i=floor(p),f=fract(p); f=f*f*(3.0-2.0*f); return mix(mix(h(i),h(i+vec2(1,0)),f.x),mix(h(i+vec2(0,1)),h(i+vec2(1,1)),f.x),f.y); }
void main(){
 vec2 uv=gl_FragCoord.xy/res; vec4 a=texture(texture0,uv); vec3 l=texture(tl,uv).rgb; vec2 oc=texture(tocc,uv).rg; vec2 t=1.0/res;
 float ao=1.0;
 if(quality>0&&oc.g<0.5&&oc.r<0.5){ float s=0.0; for(int i=0;i<8;i++){ float an=float(i)*0.785; vec2 q=uv+vec2(cos(an),sin(an))*t*px*(i%2==0?5.0:11.0); vec2 k=texture(tocc,q).rg; s+=max(k.r,k.g*0.7);} ao=1.0-0.42*s/8.0; }
 vec3 L=amb*ao+l*mix(1.0,ao,0.5);
 if(oc.g>0.5){ float lx=dot(texture(tl,uv+vec2(6.0*t.x*px,0)).rgb-texture(tl,uv-vec2(6.0*t.x*px,0)).rgb,vec3(1)); float ly=dot(texture(tl,uv+vec2(0,6.0*t.y*px)).rgb-texture(tl,uv-vec2(0,6.0*t.y*px)).rgb,vec3(1));
  vec2 g=vec2(lx,ly); float gl=length(g); if(gl>0.004){ vec2 q=uv+normalize(g)*t*px*1.5; if(texture(tocc,q).g<0.5) L+=l*1.3+amb*0.4; } }
 float pk=max(L.r,max(L.g,L.b)); L*=1.0/(1.0+max(pk-0.75,0.0)*0.75); // soft shoulder keeps lamps from burning out
 float lum=max(max(L.r,L.g),max(L.b,0.0001));
 if(levels>0.0){ float q=floor(sqrt(lum)*levels+bay(gl_FragCoord.xy+cam)+0.5)/levels; L*=max(q*q,0.004)/lum; }
 vec3 c=mix(a.rgb*L,a.rgb*(1.0+0.35*a.a),a.a);
 if(fog.a>0.0){ vec2 w=(gl_FragCoord.xy+cam)/(px*42.0); float f=n(w+vec2(time*0.11,0.0))*0.6+n(w*2.3-vec2(time*0.17,time*0.05))*0.4; f=fog.a*(0.35+0.9*f)*(oc.g>0.5?0.4:1.0); if(levels>0.0) f=floor(f*22.0+bay(gl_FragCoord.xy+cam)+0.5)/22.0; c=mix(c,fog.rgb*(amb*1.4+l*0.9),clamp(f,0.0,0.9)); }
 o=vec4(c,a.a);} )";
static const char* FS_HIST = R"(#version 330
in vec2 fragTexCoord; uniform sampler2D texture0; uniform sampler2D prev; uniform vec2 res; uniform float k; out vec4 o;
void main(){ vec2 uv=gl_FragCoord.xy/res; vec4 c=texture(texture0,uv); vec4 p=texture(prev,uv); o=vec4(mix(c.rgb,max(c.rgb,p.rgb*0.97),k),max(c.a,p.a*k*0.9)); } )";
static const char* FS_BRIGHT = R"(#version 330
in vec2 fragTexCoord; uniform sampler2D texture0; out vec4 o;
void main(){ vec4 c=texture(texture0,fragTexCoord); float l=max(c.r,max(c.g,c.b)); o=vec4(c.rgb*clamp(c.a*0.85+smoothstep(0.75,1.0,l)*0.35,0.0,1.0),1.0);} )";
static const char* FS_BLUR = R"(#version 330
in vec2 fragTexCoord; uniform sampler2D texture0; uniform vec2 d; out vec4 o;
void main(){ vec3 c=texture(texture0,fragTexCoord).rgb*0.2; float w[5]=float[5](0.17,0.12,0.07,0.03,0.01); for(int i=0;i<5;i++){ c+=(texture(texture0,fragTexCoord+d*float(i+1)).rgb+texture(texture0,fragTexCoord-d*float(i+1)).rgb)*w[i]; } o=vec4(c,1.0);} )";
static const char* FS_POST = R"(#version 330
in vec2 fragTexCoord; uniform sampler2D texture0; uniform sampler2D bloom; uniform vec2 res; uniform vec2 vis; uniform vec2 off; uniform vec2 win; uniform float bt; uniform float dmg; uniform float crt; uniform float fade; uniform float time; uniform float zoom; uniform float bloomK; uniform float hard; uniform float flash; uniform vec3 tint; uniform float low; out vec4 o;
vec2 snap(vec2 p){ if(hard<=0.0) return p; vec2 i=floor(p)+0.5; vec2 f=p-i; float s=mix(1.0,max(win.y/vis.y,1.0),hard); return i+clamp(f*s,-0.5,0.5); }
vec3 smp(vec2 uv){ vec2 p=(uv-0.5)/zoom*vis+vis*0.5+off; return texture(texture0,snap(p)/res).rgb; }
void main(){
 vec2 uv=gl_FragCoord.xy/win; vec2 c=uv-0.5; float r2=dot(c,c);
 if(crt>0.0){ uv=0.5+c*(1.0+r2*0.16*crt); if(uv.x<0.0||uv.y<0.0||uv.x>1.0||uv.y>1.0){ o=vec4(0,0,0,1); return; } }
 float ca=(bt*0.0032+dmg*0.004+crt*0.0009)*(0.35+r2*3.0); vec2 d=c*ca*3.0;
 vec3 col; if(ca>0.0001) col=vec3(smp(uv+d).r,smp(uv).g,smp(uv-d).b); else col=smp(uv);
 vec2 bp=((uv-0.5)/zoom*vis+vis*0.5+off)/res; col+=texture(bloom,bp).rgb*bloomK;
 float g=dot(col,vec3(0.3,0.59,0.11)); col*=tint; float yel=clamp(min(col.r,col.g)-col.b*1.5,0.0,1.0);
 col=mix(col,vec3(g)*vec3(0.88,0.96,1.12),bt*(0.68-0.6*yel)); col=mix(col,(col-0.42)*1.22+0.42,bt*0.75);
 col=mix(col,vec3(g*0.9,g*0.35,g*0.3),clamp(dmg*0.55+low*(0.22+0.1*sin(time*5.0)),0.0,0.8)*clamp(r2*3.6,0.0,1.0));
 col*=1.0-smoothstep(0.16,0.62,r2)*(0.45+bt*0.35);
 col+=flash;
 if(crt>0.0){ col*=1.0-crt*0.22*(0.5+0.5*sin(uv.y*vis.y*6.2832)); col*=1.0+crt*0.03*sin(uv.x*win.x*2.094); col*=1.0+0.08*crt; }
 col+=(fract(sin(dot(gl_FragCoord.xy+time*37.0,vec2(12.9898,78.233)))*43758.5)-0.5)*0.012;
 o=vec4(max(col,0.0)*(1.0-fade),1.0);} )";

static RenderTexture2D mkRT(int w, int h, int fmt, int filter) {
    RenderTexture2D t = {0}; t.id = rlLoadFramebuffer(); rlEnableFramebuffer(t.id);
    t.texture.id = rlLoadTexture(nullptr, w, h, fmt, 1); t.texture.width = w; t.texture.height = h; t.texture.format = fmt; t.texture.mipmaps = 1;
    t.depth = {0}; rlFramebufferAttach(t.id, t.texture.id, RL_ATTACHMENT_COLOR_CHANNEL0, RL_ATTACHMENT_TEXTURE2D, 0); rlDisableFramebuffer();
    SetTextureFilter(t.texture, filter); SetTextureWrap(t.texture, TEXTURE_WRAP_CLAMP); return t;
}
static void u1(Shader s, const char* n, float v) { SetShaderValue(s, GetShaderLocation(s, n), &v, SHADER_UNIFORM_FLOAT); }
static void ui1(Shader s, const char* n, int v) { SetShaderValue(s, GetShaderLocation(s, n), &v, SHADER_UNIFORM_INT); }
static void u2(Shader s, const char* n, float a, float b) { float v[2] = {a, b}; SetShaderValue(s, GetShaderLocation(s, n), v, SHADER_UNIFORM_VEC2); }
static void u3(Shader s, const char* n, float a, float b, float c) { float v[3] = {a, b, c}; SetShaderValue(s, GetShaderLocation(s, n), v, SHADER_UNIFORM_VEC3); }
static void u4(Shader s, const char* n, float a, float b, float c, float d) { float v[4] = {a, b, c, d}; SetShaderValue(s, GetShaderLocation(s, n), v, SHADER_UNIFORM_VEC4); }

void renderInit() {
    shWorld = LoadShaderFromMemory(0, FS_WORLD); shLight = LoadShaderFromMemory(0, FS_LIGHT); shComp = LoadShaderFromMemory(0, FS_COMP); shHist = LoadShaderFromMemory(0, FS_HIST);
    shBright = LoadShaderFromMemory(0, FS_BRIGHT); shBlur = LoadShaderFromMemory(0, FS_BLUR); shPost = LoadShaderFromMemory(0, FS_POST); renderResize();
}
void renderResize() {
    int sw = std::max(320, GetScreenWidth()), sh = std::max(200, GetScreenHeight());
    int h = S.pixelOn ? internalH[S.internalIdx] : std::min(sh, 1080); if (S.pixelOn) h /= std::max(1, S.pixelSize);
    h = std::max(90, std::min(h, sh)); int w = ((int)ceilf(h * (float)sw / sh) + 1) / 2 * 2;
    int uh = 360, uw = (int)ceilf(uh * (float)sw / sh);
    static int lw = 0, lh = 0, luw = 0; if (ready && lw == w && lh == h && luw == uw) return; lw = w; lh = h; luw = uw;
    if (ready) for (auto t : {tAlb, tLight, tOcc, tLit, tHist[0], tHist[1], tB1, tB2, tUI}) UnloadRenderTexture(t);
    IW = w; IH = h; UW = uw; UH = uh; int W2 = w + M * 2, H2 = h + M * 2;
    const int F8 = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, F16 = PIXELFORMAT_UNCOMPRESSED_R16G16B16A16;
    tAlb = mkRT(W2, H2, F8, 0); tLight = mkRT(W2, H2, F16, 1); tOcc = mkRT(W2, H2, F8, 0); tLit = mkRT(W2, H2, F8, 1); tHist[0] = mkRT(W2, H2, F8, 1); tHist[1] = mkRT(W2, H2, F8, 1);
    int bh = 90, bw = bh * W2 / H2; tB1 = mkRT(bw, bh, F8, 1); tB2 = mkRT(bw, bh, F8, 1); tUI = mkRT(UW, UH, F8, 0); ready = true;
}
void applyVideo() {
    if (S.vsync) SetWindowState(FLAG_VSYNC_HINT); else ClearWindowState(FLAG_VSYNC_HINT);
    int m = GetCurrentMonitor(), mw = GetMonitorWidth(m), mh = GetMonitorHeight(m); bool fs = IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE);
    if (S.fullscreen && !fs) ToggleBorderlessWindowed();
    else if (!S.fullscreen) { if (fs) ToggleBorderlessWindowed(); int w = resW[S.resIdx], h = resH[S.resIdx]; if (mw > 0 && w > mw) { w = mw; h = mh; } if (w != GetScreenWidth() || h != GetScreenHeight()) { SetWindowSize(w, h); if (mw > 0) SetWindowPosition((mw - w) / 2, h < mh ? std::max(30, (mh - h) / 2) : 0); } }
    renderResize();
}

// ---------- drawing primitives (world metres -> internal pixels) ----------
Vector2 w2p(V2 p) { return {p.x * PPM - camPxX + (IW + 2 * M) * 0.5f, (IH + 2 * M) * 0.5f - (p.y * PPM - camPxY)}; }
V2 screenToWorld(Vector2 m) {
    float bz = 1 + G.btA * 0.07f; float nx = (m.x / GetScreenWidth() - 0.5f) / bz, ny = (m.y / GetScreenHeight() - 0.5f) / bz; float ppm = IH / viewH * G.cam.zoom;
    return v2(G.cam.p.x + nx * IW / ppm, G.cam.p.y - ny * IH / ppm);
}
void poly(const Vector2* p, int n, Color c) {
    rlCheckRenderBatchLimit((n - 2) * 3); rlSetTexture(0); rlBegin(RL_TRIANGLES); rlColor4ub(c.r, c.g, c.b, c.a);
    for (int i = 1; i < n - 1; i++) { rlVertex2f(p[0].x, p[0].y); rlVertex2f(p[i].x, p[i].y); rlVertex2f(p[i + 1].x, p[i + 1].y); } rlEnd();
}
void discPx(float x, float y, float r, Color c) {
    if (r < 0.9f) { DrawRectangle((int)floorf(x), (int)floorf(y), 1, 1, c); return; }
    int n = r < 4 ? 10 : r < 14 ? 16 : 28; Vector2 p[28]; for (int i = 0; i < n; i++) { float a = (i + 0.5f) * 2 * PI / n; p[i] = {x + cosf(a) * r, y + sinf(a) * r}; } poly(p, n, c);
}
void disc(V2 p, float r, Color c) { Vector2 q = w2p(p); discPx(q.x, q.y, r * PPM, c); }
void cap(V2 a, V2 b, float ra, float rb, Color c, float grow) {
    Vector2 A = w2p(a), B = w2p(b); float Ra = ra * PPM + grow, Rb = rb * PPM + grow; float dx = B.x - A.x, dy = B.y - A.y, l = sqrtf(dx * dx + dy * dy);
    if (l < 0.5f) { discPx(A.x, A.y, std::max(Ra, Rb), c); return; }
    float an = atan2f(dy, dx), k = acosf(clampf((Ra - Rb) / l, -1, 1)); Vector2 p[18]; int n = 0;
    for (int i = 0; i <= 8; i++) { float t = an + k + (2 * PI - 2 * k) * i / 8; p[n++] = {A.x + cosf(t) * Ra, A.y + sinf(t) * Ra}; }
    for (int i = 0; i <= 8; i++) { float t = an - k + 2 * k * i / 8; p[n++] = {B.x + cosf(t) * Rb, B.y + sinf(t) * Rb}; }
    poly(p, n, c);
}
void R(float x, float y, float w, float h, Color c) {
    float ox = floorf(camPxX) - (IW + 2 * M) / 2, oy = floorf(camPxY);
    int x0 = (int)(floorf(x * PPM + 0.5f) - ox), x1 = (int)(floorf((x + w) * PPM + 0.5f) - ox); int yb = (int)((IH + 2 * M) / 2 - (floorf(y * PPM + 0.5f) - oy)), yt = (int)((IH + 2 * M) / 2 - (floorf((y + h) * PPM + 0.5f) - oy));
    if (x1 < 0 || x0 > IW + 2 * M || yb < 0 || yt > IH + 2 * M) return; DrawRectangle(x0, yt, std::max(1, x1 - x0), std::max(1, yb - yt), c);
}
void quad(V2 a, V2 b, V2 c, V2 d, Color col) { Vector2 p[4] = {w2p(a), w2p(b), w2p(c), w2p(d)}; poly(p, 4, col); }
void L(V2 a, V2 b, float w, Color c) {
    Vector2 A = w2p(a), B = w2p(b); float dx = B.x - A.x, dy = B.y - A.y, l = sqrtf(dx * dx + dy * dy); if (l < 0.01f) return; float hw = std::max(0.55f, w * PPM * 0.5f); float nx = -dy / l * hw, ny = dx / l * hw;
    Vector2 p[4] = {{A.x + nx, A.y + ny}, {B.x + nx, B.y + ny}, {B.x - nx, B.y - ny}, {A.x - nx, A.y - ny}}; poly(p, 4, c);
}
Xf xf(const b2Transform& t, float f) { Xf x; x.p = t.p; x.c = t.q.c; x.s = t.q.s; x.f = f; return x; }
void Q(const Xf& t, float x, float y, float w, float h, Color c) {
    if (fabsf(t.s) < 0.004f) { float a = t.p.x + (t.f > 0 ? x : -x - w); R(a, t.p.y + y, w, h, c); return; }
    // keep hairline details at least one pixel thick when rotated
    float m = 1.0f / PPM; if (w < m) w = m; if (h < m) h = m; quad(t(x, y), t(x + w, y), t(x + w, y + h), t(x, y + h), c);
}
void WT(const char* s, float x, float y, float h, Color c, int align) {
    float px = h * PPM; int n = (int)strlen(s); if (!n) return;
    int fs = std::max(1, (int)roundf(px / 10)) * 10; bool fits = MeasureTextEx(GetFontDefault(), s, (float)fs, fs / 10.f).x <= px * 0.62f * n * 1.1f || n < 6;
    if (px < 7 || !fits) { float w = h * 0.55f * n; float x0 = align == 1 ? x - w / 2 : align == 2 ? x - w : x; float cx = x0; for (int i = 0; i < n;) { int j = i; while (j < n && s[j] != ' ') j++; if (j > i) R(cx, y + h * 0.25f, h * 0.5f * (j - i), h * 0.45f, c); cx += h * 0.55f * (j - i + 1); i = j + 1; } return; }
    int sz = std::max(1, (int)roundf(px / 10)) * 10; int sp = sz / 10; Vector2 m = MeasureTextEx(GetFontDefault(), s, (float)sz, (float)sp); Vector2 q = w2p(v2(x, y)); float X = align == 1 ? q.x - m.x / 2 : align == 2 ? q.x - m.x : q.x;
    DrawTextEx(GetFontDefault(), s, {floorf(X), floorf(q.y - sz)}, (float)sz, (float)sp, c);
}
void blend(int m) {
    if (m == BM_OPAQUE) rlSetBlendFactorsSeparate(RL_ONE, RL_ZERO, RL_ONE, RL_ZERO, RL_FUNC_ADD, RL_FUNC_ADD);
    else if (m == BM_GLASS) rlSetBlendFactorsSeparate(RL_SRC_ALPHA, RL_ONE_MINUS_SRC_ALPHA, RL_ZERO, RL_ONE, RL_FUNC_ADD, RL_FUNC_ADD);
    else rlSetBlendFactorsSeparate(RL_SRC_ALPHA, RL_ONE, RL_ONE, RL_ONE, RL_FUNC_ADD, RL_FUNC_ADD);
    rlDrawRenderBatchActive(); rlSetBlendMode(RL_BLEND_ALPHA); rlSetBlendMode(RL_BLEND_CUSTOM_SEPARATE);
}
b2Transform lerpTf(const b2Transform& a, const b2Transform& b, float t) { b2Transform r; r.p = lerpv(a.p, b.p, t); r.q = b2NLerp(a.q, b.q, t); return r; }

static void full(RenderTexture2D src, int w, int h) { DrawTexturePro(src.texture, {0, 0, (float)src.texture.width, -(float)src.texture.height}, {0, 0, (float)w, (float)h}, {0, 0}, 0, WHITE); }
static void opaqueBlit() { rlSetBlendFactorsSeparate(RL_ONE, RL_ZERO, RL_ONE, RL_ZERO, RL_FUNC_ADD, RL_FUNC_ADD); BeginBlendMode(BLEND_CUSTOM_SEPARATE); }

static void drawLight(const Light& l, int steps, float bright) {
    Vector2 p = w2p(l.p); float r = l.r * PPM; int W2 = IW + 2 * M, H2 = IH + 2 * M; if (p.x + r < 0 || p.x - r > W2 || p.y + r < 0 || p.y - r > H2) return;
    u2(shLight, "lp", p.x, H2 - p.y); u1(shLight, "rad", r); u3(shLight, "col", l.c.r / 255.f * bright, l.c.g / 255.f * bright, l.c.b / 255.f * bright);
    u2(shLight, "ldir", cosf(l.dirA), sinf(l.dirA)); u1(shLight, "cone", l.cone); ui1(shLight, "steps", l.shadow ? steps : 0);
    float x0 = std::max(0.f, p.x - r), y0 = std::max(0.f, p.y - r), x1 = std::min((float)W2, p.x + r), y1 = std::min((float)H2, p.y + r);
    DrawTexturePro(tOcc.texture, {0, 0, 1, 1}, {x0, y0, x1 - x0, y1 - y0}, {0, 0}, 0, WHITE); rlDrawRenderBatchActive();
}
float lightLevelPub(const Light& l) {
    if (!l.on || l.broken) return 0; float k = l.k; float t = G.t * 1.0f + l.seed * 17;
    if (l.life > 0 || l.maxLife > 0) return k * clampf(l.life / l.maxLife, 0, 1);
    if (l.emergency) return k * (0.35f + 0.65f * std::max(0.f, sinf(t * 3.2f)));
    if (W.lightsOut) return 0;
    if (l.flicker) { float n = sinf(t * 11.3f) * sinf(t * 7.1f + 2) * sinf(t * 2.3f + l.seed); float th = l.flicker == 1 ? 0.55f : 0.12f; if (n > th) k *= S.reduceFlash ? 0.75f : 0.18f; }
    return k * W.power;
}

void renderFrame() {
    if (IsWindowResized()) renderResize();
    int W2 = IW + 2 * M, H2 = IH + 2 * M; PPM = IH / viewH * G.cam.zoom; float opx = std::max(1.f, roundf(IH / 360.f));
    V2 cp = G.cam.p; if (S.shake && G.cam.shake > 0) { float t = G.t * 38; float k = G.cam.shake * G.cam.shake * 0.22f; cp.x += k * (sinf(t) + sinf(t * 1.7f + 1)) * 0.6f; cp.y += k * (cosf(t * 1.3f) + sinf(t * 2.1f)) * 0.6f; } cp.x += G.cam.kickDir.x * G.cam.kick; cp.y += G.cam.kickDir.y * G.cam.kick;
    float cx = cp.x * PPM, cy = cp.y * PPM; camPxX = floorf(cx); camPxY = floorf(cy); fracX = cx - camPxX; fracY = cy - camPxY;
    bool world = G.mode != M_LOADING && !W.chars.empty(); rlDisableBackfaceCulling();
    if (world) {
        BeginTextureMode(tAlb); ClearBackground(hex(0x07090f, 0)); BeginShaderMode(shWorld); blend(BM_OPAQUE); drawOutside(); drawWorldBack(); drawWorldMid(); drawWorldFront(); rlDrawRenderBatchActive(); rlSetBlendMode(RL_BLEND_ALPHA); EndShaderMode(); EndTextureMode();
        BeginTextureMode(tOcc); ClearBackground(BLACK); BeginBlendMode(BLEND_ADDITIVE);
        for (auto& s : W.solids) R(s.x, s.y, s.w, s.h, {255, 0, 0, 255});
        for (auto& d : W.doors) if (!d->open && !d->busted) R(d->x - 0.05f, d->y, 0.1f, d->h, {255, 0, 0, 255});
        for (auto& c : W.chars) drawCharOcc(*c); EndBlendMode(); EndTextureMode();
        BeginTextureMode(tLight); ClearBackground(BLACK); BeginShaderMode(shLight); u2(shLight, "res", (float)W2, (float)H2); BeginBlendMode(BLEND_ADDITIVE);
        int steps = S.quality == 0 ? 0 : S.quality == 1 ? 10 : 20;
        for (auto& l : W.lights) { float k = lightLevelPub(l); if (k > 0.01f) drawLight(l, steps, k); } for (auto& l : dynLights) { float k = lightLevelPub(l); if (k > 0.01f) drawLight(l, steps, k); }
        EndBlendMode(); EndShaderMode(); EndTextureMode();
        BeginTextureMode(tLit); BeginShaderMode(shComp); 
        u2(shComp, "res", (float)W2, (float)H2); u2(shComp, "cam", camPxX, camPxY); u3(shComp, "amb", W.ambient.r / 255.f, W.ambient.g / 255.f, W.ambient.b / 255.f); float fg = S.fx > 0 ? W.fog + W.smoke : W.smoke * 0.6f; u4(shComp, "fog", W.fogC.r / 255.f, W.fogC.g / 255.f, W.fogC.b / 255.f, fg);
        u1(shComp, "time", G.t); u1(shComp, "levels", S.pixelOn ? lerpf(40, 9, S.pixelIntensity / 100.f) : 0); ui1(shComp, "quality", S.quality); u1(shComp, "px", opx); opaqueBlit(); SetShaderValueTexture(shComp, GetShaderLocation(shComp, "tl"), tLight.texture); SetShaderValueTexture(shComp, GetShaderLocation(shComp, "tocc"), tOcc.texture); full(tAlb, W2, H2); EndBlendMode(); EndShaderMode(); EndTextureMode();
        float hk = S.fx > 0 ? G.btA * 0.55f : 0; int o = hist, nw = hist ^ 1; hist = nw;
        BeginTextureMode(tHist[nw]); BeginShaderMode(shHist);  u2(shHist, "res", (float)W2, (float)H2); u1(shHist, "k", hk); opaqueBlit(); SetShaderValueTexture(shHist, GetShaderLocation(shHist, "prev"), tHist[o].texture); full(tLit, W2, H2); EndBlendMode(); EndShaderMode(); EndTextureMode();
        if (S.fx > 0) {
            int bw = tB1.texture.width, bh = tB1.texture.height; BeginTextureMode(tB1); BeginShaderMode(shBright); full(tHist[nw], bw, bh); EndShaderMode(); EndTextureMode();
            for (int i = 0; i < 2; i++) { float s = 1.0f + i * 1.6f; BeginTextureMode(tB2); BeginShaderMode(shBlur); u2(shBlur, "d", s / bw, 0); full(tB1, bw, bh); EndShaderMode(); EndTextureMode(); BeginTextureMode(tB1); BeginShaderMode(shBlur); u2(shBlur, "d", 0, s / bh); full(tB2, bw, bh); EndShaderMode(); EndTextureMode(); }
        }
    }
    BeginTextureMode(tUI); ClearBackground(BLANK); rlSetBlendFactorsSeparate(RL_SRC_ALPHA, RL_ONE_MINUS_SRC_ALPHA, RL_ONE, RL_ONE_MINUS_SRC_ALPHA, RL_FUNC_ADD, RL_FUNC_ADD); BeginBlendMode(BLEND_CUSTOM_SEPARATE); uiDraw(); EndBlendMode(); EndTextureMode();
    BeginDrawing(); ClearBackground(BLACK); int sw = GetScreenWidth(), sh = GetScreenHeight(); int rw = GetRenderWidth(), rh = GetRenderHeight();
    if (world) {
        BeginShaderMode(shPost);  u2(shPost, "res", (float)W2, (float)H2); u2(shPost, "vis", (float)IW, (float)IH); u2(shPost, "off", M + fracX, M + fracY); u2(shPost, "win", (float)rw, (float)rh);
        u1(shPost, "bt", S.fx > 0 ? G.btA : G.btA * 0.6f); u1(shPost, "dmg", G.dmgFx); u1(shPost, "crt", S.crt / 100.f); u1(shPost, "fade", G.fade); u1(shPost, "time", fmodf(G.t, 100)); u1(shPost, "zoom", 1 + G.btA * 0.07f); u1(shPost, "bloomK", S.fx > 0 ? 0.75f : 0); u1(shPost, "hard", S.nearest ? 1 : 1 - S.pixelIntensity / 200.f - 0.5f);
        u1(shPost, "flash", S.reduceFlash ? 0 : G.flash); u1(shPost, "low", (G.mode == M_PLAY && P.hp < 30) ? 1 - P.hp / 30 : 0); static const float tn[6][3] = {{1.02f, 1, 0.97f}, {1.0f, 1.02f, 0.98f}, {0.93f, 1.0f, 1.08f}, {1.05f, 0.98f, 1.0f}, {1.1f, 0.96f, 0.9f}, {1, 1, 1}}; const float* q = tn[clampf((float)W.chapter, 0, 5) > 4 ? 5 : W.chapter]; u3(shPost, "tint", q[0], q[1], q[2]);
        opaqueBlit(); SetShaderValueTexture(shPost, GetShaderLocation(shPost, "bloom"), tB1.texture); full(tHist[hist], sw, sh); EndBlendMode(); EndShaderMode();
    }
    BeginBlendMode(BLEND_ALPHA_PREMULTIPLY); full(tUI, sw, sh); EndBlendMode(); EndDrawing();
}
