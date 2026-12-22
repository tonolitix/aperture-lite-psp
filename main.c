#include <pspkernel.h>
#include <pspdisplay.h>
#include <pspctrl.h>
#include <pspgu.h>
#include <pspaudio.h>
#include <psppower.h>
#include <pspiofilemgr.h>
#include <stddef.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

PSP_MODULE_INFO("LumenDrift", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(PSP_THREAD_ATTR_USER | PSP_THREAD_ATTR_VFPU);

#define WW 1100.0f
#define WH 700.0f
#define TAU 6.2831853f
#define MAXE 128
#define NL 15
#define MAXSEG 24
#define RGBA(r,g,b,a) ((unsigned)(r)|((unsigned)(g)<<8)|((unsigned)(b)<<16)|((unsigned)(a)<<24))

static volatile int running = 1;
static unsigned __attribute__((aligned(16))) list[262144];

/* ---------- HOME ---------- */
static int exit_cb(int a, int b, void *c) { running = 0; return 0; }
static int cb_thread(SceSize n, void *p) {
    int id = sceKernelCreateCallback("exit", exit_cb, NULL);
    sceKernelRegisterExitCallback(id);
    sceKernelSleepThreadCB();
    return 0;
}

/* ---------- звук ---------- */
static short sine[1024];
static volatile int snd_vol = 70, snd_layer = 0, chime_req = 0, chime_note = 0;
#define STEP(f) ((unsigned)((f) * 97391.55f)) /* 2^32 / 44100 */

static int audio_thread(SceSize n, void *p) {
    static short __attribute__((aligned(64))) buf[2048];
    static const float pent[5] = {1.0f,1.125f,1.25f,1.5f,1.6667f};
    unsigned ph[3] = {0}, lfo = 0, cph[4] = {0}, cst[4] = {0};
    int env[4] = {0}, done = 0, next = 0, i, v;
    int ch = sceAudioChReserve(PSP_AUDIO_NEXT_CHANNEL, 1024, PSP_AUDIO_FORMAT_STEREO);
    if (ch < 0) return 0;
    while (running) {
        float f = 130.8f * powf(2.0f, -snd_layer / (float)(NL - 1));
        unsigned st[3] = { STEP(f), STEP(f * 1.498f), STEP(f * 2.006f) };
        if (done != chime_req) {
            done = chime_req;
            cst[next] = STEP(f * 4.0f * pent[chime_note % 5]);
            env[next] = 7000; next = (next + 1) & 3;
        }
        for (i = 0; i < 1024; i++) {
            int l, r, s = 0;
            lfo += STEP(0.09f);
            int m = 24000 + (sine[lfo >> 22] >> 2);
            for (v = 0; v < 3; v++) { ph[v] += st[v]; s += sine[ph[v] >> 22] >> 4; }
            s = (s * m) >> 15;
            l = r = s;
            for (v = 0; v < 4; v++) if (env[v]) {
                cph[v] += cst[v];
                int c = (sine[cph[v] >> 22] * env[v]) >> 15;
                if (v & 1) { l += c; r += c >> 1; } else { r += c; l += c >> 1; }
                if ((i & 7) == 0) env[v] -= 1 + (env[v] >> 9);
                if (env[v] < 0) env[v] = 0;
            }
            buf[i*2] = l; buf[i*2+1] = r;
        }
        int vol = snd_vol * PSP_AUDIO_VOLUME_MAX / 100;
        sceAudioOutputPannedBlocking(ch, vol, vol, buf);
    }
    sceAudioChRelease(ch);
    return 0;
}

/* ---------- батч-рендер ---------- */
typedef struct { unsigned c; float x, y, z; } Vtx;
static Vtx batch[3072];
static int nv = 0, additive = 0, glow_set = 80;

static void flush(void) {
    if (!nv) return;
    Vtx *m = sceGuGetMemory(nv * sizeof(Vtx));
    memcpy(m, batch, nv * sizeof(Vtx));
    sceGuDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, nv, 0, m);
    nv = 0;
}
static void blend(int add) {
    if (add == additive) return;
    flush(); additive = add;
    if (add) sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_FIX, 0, 0xFFFFFFFF);
    else sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
}
static void vtx(float x, float y, unsigned c) { Vtx *v = &batch[nv++]; v->c = c; v->x = x; v->y = y; v->z = 0; }
static void tri(float x1, float y1, unsigned c1, float x2, float y2, unsigned c2, float x3, float y3, unsigned c3) {
    if (nv > 3069) flush();
    vtx(x1,y1,c1); vtx(x2,y2,c2); vtx(x3,y3,c3);
}
static unsigned alpha(unsigned c, float a) {
    if (a < 0) a = 0;
    if (a > 1) a = 1;
    return (c & 0xFFFFFF) | ((unsigned)(a * 255) << 24);
}
static void rect(float x, float y, float w, float h, unsigned top, unsigned bot) {
    tri(x,y,top, x+w,y,top, x,y+h,bot);
    tri(x+w,y,top, x+w,y+h,bot, x,y+h,bot);
}
static void glow(float x, float y, float r, unsigned col, float a) {
    int i; float px = x + r, py = y;
    if (x < -r || y < -r || x > 480 + r || y > 272 + r) return;
    blend(1);
    unsigned in = alpha(col, a * (0.3f + glow_set * 0.009f)), out = col & 0xFFFFFF;
    for (i = 1; i <= 10; i++) {
        float nx = x + cosf(i * TAU / 10) * r, ny = y + sinf(i * TAU / 10) * r;
        tri(x,y,in, px,py,out, nx,ny,out);
        px = nx; py = ny;
    }
}
static void diamond(float x, float y, float ang, float len, float wid, unsigned col, float a) {
    float c = cosf(ang), s = sinf(ang);
    unsigned e = alpha(col, a * 0.35f), m = alpha(col, a);
    float fx = x + c*len, fy = y + s*len, bx = x - c*len, by = y - s*len;
    blend(1);
    tri(x,y,m, fx,fy,e, x - s*wid, y + c*wid, e);
    tri(x,y,m, x - s*wid, y + c*wid, e, bx,by,e);
    tri(x,y,m, bx,by,e, x + s*wid, y - c*wid, e);
    tri(x,y,m, x + s*wid, y - c*wid, e, fx,fy,e);
}
static void line(float x1, float y1, float x2, float y2, float w, unsigned c1, unsigned c2) {
    float dx = x2-x1, dy = y2-y1, d = sqrtf(dx*dx+dy*dy) + 0.001f;
    float px = -dy/d*w, py = dx/d*w;
    blend(1);
    tri(x1+px,y1+py,c1, x1-px,y1-py,c1, x2,y2,c2);
}
static void arc(float x, float y, float r, float from, float span, unsigned col, float w) {
    int i; blend(1);
    for (i = 0; i < 24; i++) {
        float a = from + span * i / 24, b = from + span * (i+1) / 24;
        float c1 = cosf(a), s1 = sinf(a), c2 = cosf(b), s2 = sinf(b);
        tri(x+c1*r,y+s1*r,col, x+c1*(r+w),y+s1*(r+w),col, x+c2*r,y+s2*r,col);
        tri(x+c2*r,y+s2*r,col, x+c1*(r+w),y+s1*(r+w),col, x+c2*(r+w),y+s2*(r+w),col);
    }
}

/* ---------- шрифт 5x7 ---------- */
static const unsigned char LAT[26][5] = {
{126,17,17,17,126},{127,73,73,73,54},{62,65,65,65,34},{127,65,65,34,28},{127,73,73,73,65},{127,9,9,9,1},{62,65,73,73,122},
{127,8,8,8,127},{0,65,127,65,0},{32,64,65,63,1},{127,8,20,34,65},{127,64,64,64,64},{127,2,12,2,127},{127,4,8,16,127},
{62,65,65,65,62},{127,9,9,9,6},{62,65,81,33,94},{127,9,25,41,70},{70,73,73,73,49},{1,1,127,1,1},{63,64,64,64,63},
{31,32,64,32,31},{63,64,56,64,63},{99,20,8,20,99},{7,8,112,8,7},{97,81,73,69,67}};
static const unsigned char CYR[32][5] = {
{126,17,17,17,126},{127,73,73,73,49},{127,73,73,73,54},{127,1,1,1,1},{96,62,33,63,96},{127,73,73,73,65},{119,8,127,8,119},{34,65,73,73,54},
{127,16,8,4,127},{124,33,18,9,124},{127,8,20,34,65},{64,62,1,1,127},{127,2,12,2,127},{127,8,8,8,127},{62,65,65,65,62},{127,1,1,1,127},
{127,9,9,9,6},{62,65,65,65,34},{1,1,127,1,1},{39,72,72,72,63},{14,17,127,17,14},{99,20,8,20,99},{63,32,32,63,96},{7,8,8,8,127},
{127,64,127,64,127},{63,32,63,32,127},{1,127,72,72,48},{127,72,48,0,127},{127,72,72,72,48},{34,65,73,73,62},{127,8,62,65,62},{70,41,25,9,127}};
static const unsigned char DIG[10][5] = {
{62,81,73,69,62},{0,66,127,64,0},{66,97,81,73,70},{33,65,69,75,49},{24,20,18,127,16},
{39,69,69,69,57},{60,74,73,73,48},{1,113,9,5,3},{54,73,73,73,54},{6,73,73,41,30}};

static int utf8(const char **s) {
    const unsigned char *p = (const unsigned char *)*s;
    if (p[0] < 128) { *s += 1; return p[0]; }
    *s += 2; return ((p[0] & 31) << 6) | (p[1] & 63);
}
static const unsigned char *glyph(int c) {
    static const unsigned char pc[5]={35,19,8,100,98}, co[5]={0,54,54,0,0}, mi[5]={8,8,8,8,8},
        yo[5]={124,85,84,85,68}, lt[5]={8,20,34,65,0}, gt[5]={0,65,34,20,8};
    if (c >= 'A' && c <= 'Z') return LAT[c-'A'];
    if (c >= '0' && c <= '9') return DIG[c-'0'];
    if (c >= 0x410 && c <= 0x42F) return CYR[c-0x410];
    if (c == 0x401) return yo;
    if (c == '%') return pc;
    if (c == ':') return co;
    if (c == '-') return mi;
    if (c == '<') return lt;
    if (c == '/') { static const unsigned char sl[5]={32,16,8,4,2}; return sl; }
    if (c == '>') return gt;
    return NULL;
}
static void text(float cx, float y, float sc, unsigned col, const char *str) {
    const char *s = str; int n = 0, i, j;
    while (*s) { utf8(&s); n++; }
    float x = cx - n * 3 * sc;
    for (s = str; *s; x += 6 * sc) {
        const unsigned char *g = glyph(utf8(&s));
        if (!g) continue;
        for (i = 0; i < 5; i++) for (j = 0; j < 7; j++)
            if (g[i] & (1 << j)) rect(x + i*sc, y + j*sc, sc, sc, col, col);
    }
}

/* ---------- мир ---------- */
enum { SPARK, BELL, POLLEN, SPINDLE, COMB, RAY, SIPHON, LANTERN, URCHIN, SNAKE, SUN, ORB, NT };
typedef struct { int type, alive, cores, angry; float x, y, vx, vy, a, t, cd, stun; } Ent;
typedef struct { float x, y, r, life; unsigned c; float g; } Ring;
typedef struct { unsigned top, bot, a, b; } Pal;
static const Pal pal[NL] = {
#define P(r,g,b) RGBA(r,g,b,255)
 {P(22,128,122),P(6,66,62), P(120,255,210),P(190,255,140)}, /* бирюза-изумруд */
 {P(14,112,128),P(4,54,70), P(110,250,230),P(160,255,180)},
 {P(10,90,135), P(4,40,78), P(100,220,255),P(150,255,225)},
 {P(14,64,142), P(5,26,80), P(90,170,255), P(120,240,255)}, /* сапфир */
 {P(18,48,125), P(7,18,68), P(110,150,255),P(100,225,255)},
 {P(32,34,112), P(12,12,55),P(140,130,255),P(120,200,255)}, /* индиго */
 {P(48,30,110), P(18,10,52),P(165,125,255),P(220,160,255)},
 {P(72,28,112), P(28,8,52), P(200,120,255),P(255,150,230)}, /* аметист */
 {P(82,18,90),  P(32,5,40), P(235,105,240),P(255,140,200)},
 {P(98,12,52),  P(38,3,22), P(255,90,150), P(255,160,170)}, /* рубин */
 {P(80,8,30),   P(28,2,12), P(255,80,110), P(255,145,110)}, /* бордо */
 {P(72,36,10),  P(28,13,2), P(255,170,60), P(255,120,70)},  /* янтарь */
 {P(54,28,14),  P(18,8,5),  P(255,190,80), P(255,150,90)},
 {P(16,22,105), P(4,5,45),  P(80,120,255), P(255,200,90)},  /* ультрамарин */
 {P(10,16,120), P(3,3,38),  P(70,110,255), P(255,215,80)}}; /* и золото */
#undef P

static Ent E[MAXE];
static Ring R[24];
static float sx[MAXSEG], sy[MAXSEG], sa[MAXSEG], pvx, pvy, energy = 1, aggr = 0, camx, camy, T = 0, fade = 0, hurt = 0;
static float portx[2], porty[2];
static int layer = 0, points = 0, entry_points = 0, nseg = 6, hold = 99;

/* ---------- сохранение ---------- */
#define SAVE_PATH "ms0:/PSP/GAME/LumenDrift/save.bin"
#define SAVE_MAGIC 0x4C445231u
#define SAVE_VERSION 3u /* v1, v2: без полей форм */

typedef struct {
    unsigned magic, version;
    int max_layer, last_layer;        /* 1..15 */
    int volume, glow, show_fps;
    int segments, points;             /* длина и очки роста */
    unsigned form_mask, form;         /* v3: открытые формы и выбранная */
    unsigned checksum;                /* всегда последнее поле */
} Save;

static int max_layer = 0, show_fps = 0;

static int form = 0;              /* 0..4 */
static unsigned form_mask = 1;
static float pierce = 0;          /* пробивной рывок левиафана */
static int halo = 0;              /* ореол наутилуса */
static float tx[32], ty[32];      /* звёздный шлейф */

static void unlock_forms(int l, int apply) {
    int t = l / 3;
    if (apply && !(form_mask & (1u << t))) form = t;
    form_mask |= (2u << t) - 1;
}

static unsigned checksum(const Save *d, unsigned len) { /* FNV-1a */
    const unsigned char *p = (const unsigned char *)d;
    unsigned h = 2166136261u, i;
    for (i = 0; i < len; i++) h = (h ^ p[i]) * 16777619u;
    return h;
}
static int segments_for(int pts) {
    int n = 6 + pts / 8;
    return n > MAXSEG ? MAXSEG : n;
}
static void save_game(void) {
    Save d;
    if (layer > max_layer) max_layer = layer;
    d.magic = SAVE_MAGIC; d.version = SAVE_VERSION;
    d.max_layer = max_layer + 1; d.last_layer = layer + 1;
    d.volume = snd_vol; d.glow = glow_set; d.show_fps = show_fps;
    d.segments = segments_for(points); d.points = points;
    d.form_mask = form_mask; d.form = form;
    d.checksum = checksum(&d, offsetof(Save, checksum));
    SceUID f = sceIoOpen(SAVE_PATH, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    if (f < 0) return; /* нет карты или папки: играем без сохранения */
    sceIoWrite(f, &d, sizeof(d));
    sceIoClose(f);
}
static void load_game(void) {
    Save d;
    SceUID f = sceIoOpen(SAVE_PATH, PSP_O_RDONLY, 0777);
    if (f < 0) return;
    int got = sceIoRead(f, &d, sizeof(d));
    sceIoClose(f);
    if (got < 40 || d.magic != SAVE_MAGIC) return;
    if (d.version == 1u || d.version == 2u) {
        /* старый файл: 40 байт, сумма лежит на месте form_mask */
        if (got != 40 || d.form_mask != checksum(&d, offsetof(Save, form_mask))) return;
    } else if (d.version != SAVE_VERSION || got != (int)sizeof(d)
        || d.checksum != checksum(&d, offsetof(Save, checksum))) return;
    int top = d.version == 1u ? 6 : NL;
    if (d.max_layer < 1) d.max_layer = 1;
    if (d.max_layer > top) d.max_layer = top;
    if (d.last_layer < 1) d.last_layer = 1;
    if (d.last_layer > top) d.last_layer = top;
    if (d.volume < 0 || d.volume > 100 || d.glow < 0 || d.glow > 100
        || d.segments < 6 || d.segments > MAXSEG || d.points < 0 || d.points > 1000000) return;
    max_layer = d.max_layer - 1; layer = d.last_layer - 1;
    snd_vol = d.volume; glow_set = d.glow; show_fps = d.show_fps != 0;
    points = d.points; nseg = d.segments;
    if (d.version == SAVE_VERSION) {
        form_mask = (d.form_mask & 31u) | 1u;
        form = d.form < 5 && (form_mask & (1u << d.form)) ? (int)d.form : 0;
    } else unlock_forms(max_layer, 1); /* миграция по достигнутой глубине */
}

static float zs(void) { return 1.0f + layer * 0.035f; } /* размер */
static float ss(void) { return 1.0f + layer * 0.04f; }  /* скорость */
static const int biome[5][2] = {{BELL,POLLEN},{SPINDLE,COMB},{RAY,SIPHON},{LANTERN,URCHIN},{SNAKE,SUN}};
static int want(int type) {
    static const int base[NT] = {0, 3, 2, 8, 2, 3, 2, 2, 2, 2, 1, 0};
    int b = layer / 3, d = layer % 3;
    if (type == SPARK) return 32 + layer - (int)(aggr * 10);
    if (type == biome[b][0] || type == biome[b][1]) {
        if (type == SPINDLE) return 8 + d*2 + (int)(aggr * 4);
        if (type == SUN) return 1 + (d == 2);
        return base[type] + d + (aggr > 0.6f);
    }
    /* одиночные гости на стыке зон */
    if (d == 2 && b < 4 && type == biome[b+1][0]) return 1;
    if (d == 0 && b > 0 && type == biome[b-1][1]) return 1;
    return 0;
}
/* k-е звено цепочки (сифонофора, змей) */
static void node(const Ent *e, int k, float *x, float *y) {
    float c = cosf(e->a), s = sinf(e->a), z = 1.0f + layer * 0.035f;
    float w = sinf(e->t*5 - k*0.8f) * (k ? 5 : 0);
    *x = e->x - (c*k*11 + s*w) * z;
    *y = e->y - (s*k*11 - c*w) * z;
}
static float rnd(float a, float b) { return a + (b - a) * (rand() % 10000) / 10000.0f; }
static float wrapa(float a) { while (a > 3.14159f) a -= TAU; while (a < -3.14159f) a += TAU; return a; }
static void ring(float x, float y, unsigned c) {
    int i; for (i = 0; i < 24; i++) if (R[i].life <= 0) { R[i] = (Ring){x, y, 4, 1, c, 1.3f}; return; }
}
static Ent *spawn(int type, float x, float y) {
    int i;
    for (i = 0; i < MAXE; i++) if (!E[i].alive) {
        Ent *e = &E[i];
        memset(e, 0, sizeof(*e));
        e->type = type; e->alive = 1; e->x = x; e->y = y;
        e->a = rnd(-3.14f, 3.14f); e->t = rnd(0, TAU);
        e->cores = type == BELL ? 1 + rand() % 2 : type == LANTERN ? 3 : type == SIPHON ? 7
                 : type == SNAKE ? 9 : type == SUN ? 3 + rand() % 2 : 1;
        if (type == SNAKE) e->cd = rnd(2, 4);
        return e;
    }
    return NULL;
}
static int spawn_far(int type) {
    float x, y; int k = 0;
    do { x = rnd(40, WW-40); y = rnd(40, WH-40); } while (hypotf(x-sx[0], y-sy[0]) < 280 && ++k < 30);
    if (type == SPINDLE && want(SPINDLE) > 1) {
        int i, m = 3 + rand() % 3;
        for (i = 0; i < m; i++) spawn(type, x + rnd(-30,30), y + rnd(-30,30));
        return m;
    }
    spawn(type, x, y);
    return 1;
}
static void start_layer(int l) {
    int i;
    layer = snd_layer = l; entry_points = points;
    unlock_forms(l, 1); pierce = 0; halo = 0;
    memset(E, 0, sizeof(E)); memset(R, 0, sizeof(R));
    for (i = 0; i < MAXSEG; i++) { sx[i] = WW/2 - i*7; sy[i] = WH/2; sa[i] = 0; }
    for (i = 0; i < 32; i++) { tx[i] = WW/2; ty[i] = WH/2; }
    pvx = pvy = 0; energy = 1; aggr = 0; fade = 1; hold = 99;
    portx[0] = WW - 160; porty[0] = WH - 150; portx[1] = 160; porty[1] = 150;
    for (i = SPARK; i < ORB; i++) {
        int m = 0;
        while (m < want(i)) m += spawn_far(i);
    }
    camx = sx[0] - 240; camy = sy[0] - 136;
}
static void eat(float x, float y, int gain, int demo) {
    ring(x, y, pal[layer].b);
    if (demo) return;
    points += gain; chime_note += 1 + (gain > 1); chime_req++;
}

static void damage(float dx, float dy, float d, int demo) {
    if (demo || pierce > 0 || halo || hurt > 0) return;
    int lost = 6 + layer/2;
    hurt = 1.5f; points = points > lost ? points - lost : 0;
    pvx = dx/d*6; pvy = dy/d*6;
}

static void update(float ix, float iy, int cross, int demo) {
    int i, n[NT] = {0};
    float dt = 1.0f/60, mag = hypotf(ix, iy);
    int boost = 0;
    T += dt;
    if (cross) { hold++; boost = hold > 10 && energy > 0; }
    else {
        if (hold > 0 && hold <= 10 && energy >= 0.25f) {
            static const float imp[5] = {8.5f, 12.0f, 9.0f, 8.5f, 13.0f};
            pvx += cosf(sa[0]) * imp[form]; pvy += sinf(sa[0]) * imp[form];
            energy -= 0.25f; aggr += 0.08f; ring(sx[0], sy[0], pal[layer].a);
            if (form == 1) { /* круговая волна: оглушает мелких */
                int j;
                for (j = 0; j < MAXE; j++) if (E[j].alive && (E[j].type >= BELL && E[j].type <= COMB)
                    && hypotf(E[j].x - sx[0], E[j].y - sy[0]) < 125) E[j].stun = 2.5f;
                for (j = 0; j < 24; j++) if (R[j].life <= 0) { R[j] = (Ring){sx[0], sy[0], 8, 1, 0xFFFFFFFF, 3.0f}; break; }
            }
            if (form == 4) pierce = 0.7f;
        }
        hold = 0;
    }
    if (boost) {
        energy -= dt * 0.35f; aggr += dt * 0.06f;
        if (((int)(T*60)) % 14 == 0) ring(sx[0], sy[0], pal[layer].a);
    } else energy += dt * (mag > 0.1f ? 0.2f : 0.55f);
    energy = energy < 0 ? 0 : energy > 1 ? 1 : energy;
    aggr -= dt * 0.025f; aggr = aggr < 0 ? 0 : aggr > 1 ? 1 : aggr;

    if (mag > 0.01f) sa[0] = wrapa(sa[0] + wrapa(atan2f(iy, ix) - sa[0]) * 0.15f);
    static const float cruise[5] = {0.39f, 0.37f, 0.48f, 0.40f, 0.42f};
    static const float extra[5] = {0.55f, 0.35f, 0.62f, 0.50f, 0.75f};
    static const float pull[5] = {120, 115, 130, 135, 190};
    if (pierce > 0) pierce -= dt;
    halo = form == 3 && boost;
    int pulling = boost || pierce > 0;
    float thrust = mag * cruise[form] + (boost ? extra[form] : 0) + (pierce > 0 ? 0.7f : 0);
    pvx = (pvx + cosf(sa[0]) * thrust) * 0.88f; pvy = (pvy + sinf(sa[0]) * thrust) * 0.88f;
    float v = hypotf(pvx, pvy);
    if (v > 13) { pvx *= 13 / v; pvy *= 13 / v; v = 13; }
    if (((int)(T*60)) % 3 == 0) {
        for (i = 31; i > 0; i--) { tx[i] = tx[i-1]; ty[i] = ty[i-1]; }
        tx[0] = sx[0]; ty[0] = sy[0];
    }
    sx[0] += pvx; sy[0] += pvy;
    if (sx[0] < 15) { sx[0] = 15; pvx = fabsf(pvx); }
    if (sx[0] > WW-15) { sx[0] = WW-15; pvx = -fabsf(pvx); }
    if (sy[0] < 15) { sy[0] = 15; pvy = fabsf(pvy); }
    if (sy[0] > WH-15) { sy[0] = WH-15; pvy = -fabsf(pvy); }

    nseg = segments_for(points);
    static float space = 7;
    space += ((boost ? 9.0f : 7.0f) - space) * 0.1f;
    for (i = 1; i < MAXSEG; i++) {
        float a = atan2f(sy[i-1]-sy[i], sx[i-1]-sx[i]), d = wrapa(a - sa[i-1]);
        if (d > 0.4f) a = sa[i-1] + 0.4f;
        if (d < -0.4f) a = sa[i-1] - 0.4f;
        sa[i] = wrapa(a);
        sx[i] += (sx[i-1] - cosf(a)*space - sx[i]) * 0.65f;
        sy[i] += (sy[i-1] - sinf(a)*space - sy[i]) * 0.65f;
        float ex = sx[i] - sx[i-1], ey = sy[i] - sy[i-1], ed = hypotf(ex, ey);
        if (ed > space * 1.25f) {
            sx[i] = sx[i-1] + ex * space * 1.25f / ed;
            sy[i] = sy[i-1] + ey * space * 1.25f / ed;
        }
    }

    int attacking = boost || pierce > 0 || v > 4.2f;
    float z = zs(), q = ss();
    for (i = 0; i < MAXE; i++) {
        Ent *e = &E[i];
        if (!e->alive) continue;
        n[e->type]++;
        float dx = sx[0] - e->x, dy = sy[0] - e->y, d = hypotf(dx, dy) + 0.01f;
        e->t += dt; if (e->cd > 0) e->cd -= dt;
        switch (e->type) {
        case SPARK: {
            e->a += sinf(e->t * 1.7f + i) * 0.05f;
            e->vx += cosf(e->a) * 0.02f * q; e->vy += sinf(e->a) * 0.02f * q;
            if (pulling && d < pull[form]) { e->vx += dx/d * 0.5f; e->vy += dy/d * 0.5f; }
            e->vx *= 0.96f; e->vy *= 0.96f;
            float along = dx*cosf(sa[0]) + dy*sinf(sa[0]), side = dy*cosf(sa[0]) - dx*sinf(sa[0]);
            if (d < 11 + v*0.8f || (form == 2 && fabsf(side) < 44 && fabsf(along) < 16)) { e->alive = 0; eat(e->x, e->y, 1, demo); }
        } break;
        case BELL:
            if (sinf(e->t * 2.2f) > 0.96f) { e->vx += cosf(e->a)*0.14f*q; e->vy += sinf(e->a)*0.14f*q; }
            e->a += sinf(e->t * 0.4f + i) * 0.008f;
            e->vx *= 0.97f; e->vy *= 0.97f;
            if (form == 4 && pulling && d < pull[form]) { e->vx += dx/d * 0.15f; e->vy += dy/d * 0.15f; }
            if (d < 20*z + v*0.5f && e->cd <= 0) {
                int got = pierce > 0 ? e->cores : 1;
                e->cd = 0.5f; e->cores -= got; eat(e->x, e->y, 3*got, demo);
                if (e->cores <= 0) e->alive = 0;
            }
            break;
        case POLLEN:
            e->a += 0.004f; e->vx *= 0.95f; e->vy *= 0.95f;
            if (!e->angry && d < 85) { /* раскрытие и облако Искр */
                int k; e->angry = 1; e->cd = 8; ring(e->x, e->y, pal[layer].b);
                for (k = 0; k < 7; k++) {
                    Ent *p = spawn(SPARK, e->x, e->y);
                    if (p) { p->a = k*TAU/7; p->vx = cosf(p->a)*1.8f; p->vy = sinf(p->a)*1.8f; }
                }
            }
            if (e->angry && e->cd <= 0 && d > 150) e->angry = 0;
            break;
        case SPINDLE: {
            float sp = 0.07f;
            if (pulling && d < 150 && e->cd <= 0) { /* резкий уход вбок */
                float side = (dy*cosf(sa[0]) - dx*sinf(sa[0])) > 0 ? -1.57f : 1.57f;
                e->a = sa[0] + side; e->cd = 0.9f;
                e->vx = cosf(e->a)*5*q; e->vy = sinf(e->a)*5*q;
            } else {
                int j;
                for (j = 0; j < MAXE; j++) if (j != i && E[j].alive && E[j].type == SPINDLE) {
                    float gx = E[j].x - e->x, gy = E[j].y - e->y, g = hypotf(gx, gy);
                    if (g > 30 && g < 200) { e->a += wrapa(atan2f(gy, gx) - e->a) * 0.02f; break; }
                }
            }
            e->vx = (e->vx + cosf(e->a)*sp*q) * 0.94f; e->vy = (e->vy + sinf(e->a)*sp*q) * 0.94f;
            if (d < 13*z + v*0.8f) { e->alive = 0; eat(e->x, e->y, 8, demo); }
        } break;
        case COMB:
            e->a += sinf(e->t*0.8f + i) * 0.015f;
            e->vx = e->vx*0.95f + cosf(e->a)*0.045f*q; e->vy = e->vy*0.95f + sinf(e->a)*0.045f*q;
            if (e->cd <= 0) {
                Ent *p = spawn(ORB, e->x - cosf(e->a)*30, e->y - sinf(e->a)*30);
                if (p) p->cd = 6;
                e->cd = 1.1f;
            }
            break;
        case ORB: /* берётся только на скорости */
            if (e->cd <= 0) e->alive = 0;
            else if (v > 3.2f && d < 15 + v) { e->alive = 0; eat(e->x, e->y, 3, demo); }
            break;
        case RAY: {
            float turn = sinf(e->t*0.6f + i);
            e->a += turn * 0.018f;
            e->vx = cosf(e->a)*1.3f*q; e->vy = sinf(e->a)*1.3f*q;
            if (fabsf(turn) > 0.6f && d < 17*z + v*0.5f) { e->alive = 0; eat(e->x, e->y, 12, demo); }
        } break;
        case SIPHON: {
            float nx, ny;
            node(e, e->cores - 1, &nx, &ny);
            e->a += sinf(e->t*0.7f + i) * 0.012f;
            if (e->cd <= 0 && hypotf(sx[0]-nx, sy[0]-ny) < 12*z + v*0.5f) {
                e->cores--; e->cd = 0.35f; eat(nx, ny, 3, demo);
                e->a = atan2f(-dy, -dx); e->vx = cosf(e->a)*3*q; e->vy = sinf(e->a)*3*q;
                if (e->cores <= 0) e->alive = 0;
            }
            e->vx = e->vx*0.95f + cosf(e->a)*0.035f*q; e->vy = e->vy*0.95f + sinf(e->a)*0.035f*q;
        } break;
        case LANTERN: {
            float c = cosf(e->a), s = sinf(e->a); int k;
            for (k = 0; k < e->cores; k++) {
                float nx = e->x + c*(14 - k*16)*z, ny = e->y + s*(14 - k*16)*z;
                if (attacking && e->cd <= 0 && hypotf(sx[0]-nx, sy[0]-ny) < 14*z + v*0.5f) {
                    e->cores--; e->cd = pierce > 0 ? 0.15f : 0.9f; e->angry = 1; eat(nx, ny, 10, demo);
                    break;
                }
            }
            if (!e->cores) { e->alive = 0; break; }
            if (e->angry && e->cd <= 0) {
                e->a = atan2f(dy, dx); e->angry = 0; e->cd = 2.0f - layer*0.07f;
                float lv = (3.0f + aggr * 3.0f) * q;
                e->vx = cosf(e->a)*lv; e->vy = sinf(e->a)*lv; ring(e->x, e->y, pal[layer].b);
            }
            if (e->angry) e->a += wrapa(atan2f(dy, dx) - e->a) * 0.05f;
            e->vx = e->vx*0.95f + cosf(e->a)*0.012f*q; e->vy = e->vy*0.95f + sinf(e->a)*0.012f*q;
            if (halo && d < 45 + 26*z) { e->vx = -dx/d * 4; e->vy = -dy/d * 4; e->angry = 0; }
            if (d < 26*z && hypotf(e->vx, e->vy) > 1.5f) damage(dx, dy, d, demo);
        } break;
        case URCHIN: {
            float ph = sinf(e->t*1.3f + i)*4; ph = ph > 1 ? 1 : ph < -1 ? -1 : ph;
            float r = (21 + 9*ph) * z;
            e->vx = e->vx*0.95f + cosf(e->a)*0.01f; e->vy = e->vy*0.95f + sinf(e->a)*0.01f;
            if ((r < 16*z || pierce > 0) && d < 18*z + v*0.5f) { e->alive = 0; eat(e->x, e->y, 14, demo); }
            else if (d < r) damage(dx, dy, d, demo);
        } break;
        case SNAKE: /* angry: 0 патруль, 1 прицел, 2 бросок */
            if (e->angry == 0) {
                e->a += sinf(e->t*0.9f + i) * 0.02f;
                e->vx = e->vx*0.93f + cosf(e->a)*0.11f*q; e->vy = e->vy*0.93f + sinf(e->a)*0.11f*q;
                if (e->cd <= 0 && !demo && d < 150 + aggr*130) { e->angry = 1; e->cd = 1.0f; e->a = atan2f(dy, dx); }
            } else if (e->angry == 1) {
                e->vx *= 0.85f; e->vy *= 0.85f;
                if (e->cd <= 0) { e->angry = 2; e->cd = 0.6f; e->vx = cosf(e->a)*5.5f*q; e->vy = sinf(e->a)*5.5f*q; }
            } else {
                if (halo && d < 55) { e->vx = -dx/d * 4; e->vy = -dy/d * 4; e->cd = 0; }
                else if (d < 15*z) damage(dx, dy, d, demo);
                if (e->cd <= 0) { e->angry = 0; e->cd = 3.5f - aggr*1.5f; }
            }
            if (attacking && e->stun <= 0 && hurt <= 0) {
                int k; float nx, ny;
                for (k = 3; k < e->cores; k++) {
                    node(e, k, &nx, &ny);
                    if (hypotf(sx[0]-nx, sy[0]-ny) < 11*z + v*0.5f) {
                        e->cores -= 2; e->stun = 0.4f; eat(nx, ny, 9, demo);
                        if (e->cores <= 3) e->alive = 0;
                        break;
                    }
                }
            }
            break;
        case SUN: {
            int k;
            e->vx = e->vx*0.97f + cosf(e->a)*0.008f; e->vy = e->vy*0.97f + sinf(e->a)*0.008f;
            e->a += 0.002f;
            for (k = 0; k < e->cores; k++) {
                float a = e->t*0.5f + k*1.5708f, nx = e->x + cosf(a)*18*z, ny = e->y + sinf(a)*18*z;
                if (e->cd <= 0 && hypotf(sx[0]-nx, sy[0]-ny) < 13*z + v*0.5f) {
                    e->cores--; e->cd = 0.5f; eat(nx, ny, 20, demo); energy = 1;
                    if (!e->cores) e->alive = 0;
                    break;
                }
            }
        } break;
        }
        if (e->stun > 0) { e->stun -= dt; e->vx *= 0.6f; e->vy *= 0.6f; }
        e->x += e->vx; e->y += e->vy;
        if (e->x < 20 || e->x > WW-20) { e->vx = -e->vx; e->a = 3.14159f - e->a; e->x = e->x < 20 ? 20 : WW-20; }
        if (e->y < 20 || e->y > WH-20) { e->vy = -e->vy; e->a = -e->a; e->y = e->y < 20 ? 20 : WH-20; }
    }
    /* мягкое пополнение под темп игрока */
    if (((int)(T*60)) % (90 - layer*3) == 0) {
        for (i = SPARK; i < ORB; i++)
            if (n[i] < want(i)) { spawn_far(i); break; }
    }
    for (i = 0; i < 24; i++) if (R[i].life > 0) { R[i].r += R[i].g; R[i].life -= 0.025f; }
    for (i = 0; i < 2; i++) {
        portx[i] += cosf(T*0.3f + i*3)*0.15f; porty[i] += sinf(T*0.4f + i*3)*0.15f;
        int to = layer + (i ? -1 : 1);
        if (!demo && to >= 0 && to < NL && hypotf(sx[0]-portx[i], sy[0]-porty[i]) < 20) { start_layer(to); save_game(); break; }
    }
    if (hurt > 0) hurt -= dt;
    camx += (sx[0] - 240 - camx) * 0.11f; camy += (sy[0] - 136 - camy) * 0.11f;
    camx = camx < 0 ? 0 : camx > WW-480 ? WW-480 : camx;
    camy = camy < 0 ? 0 : camy > WH-272 ? WH-272 : camy;
}

/* ---------- формы ---------- */
static const char *form_name[5] = {"ЛЮМИНОФОР","МЕДУЗА-КОЛОКОЛ","СКАТ-КРЫЛО","КРИСТАЛЬНЫЙ НАУТИЛУС","АСТРАЛЬНЫЙ ЛЕВИАФАН"};

static void ray(float x, float y, float a, float r0, float r1, float w, unsigned c) {
    line(x + cosf(a)*r0, y + sinf(a)*r0, x + cosf(a)*r1, y + sinf(a)*r1, w, alpha(c,0.8f), alpha(c,0));
}
static void draw_hero(void) {
    int i, k;
    float grow = (nseg - 6) / 18.0f, g = 1 + grow*0.35f;
    float flick = (hurt > 0 && ((int)(T*12) & 1)) ? 0.3f : 1.0f;
    float x = sx[0] - camx, y = sy[0] - camy, c = cosf(sa[0]), sn = sinf(sa[0]);
    static const unsigned tint[5] = {0, RGBA(255,160,230,255), RGBA(110,210,255,255), RGBA(170,255,210,255), RGBA(255,215,120,255)};
    unsigned col = form ? tint[form] : RGBA(110 + (int)(140*grow), 250 - (int)(90*grow), 235, 255);
#define PX(f,l) (x + c*(f) - sn*(l))
#define PY(f,l) (y + sn*(f) + c*(l))
    if (form == 0) {
    for (i = nseg-1; i >= 0; i--) {
        float x = sx[i] - camx, y = sy[i] - camy, f = 1.0f - (float)i / (nseg + 3);
        float w = sa[i] + 1.5708f, beat = sinf(T*6 - i*0.6f);
        glow(x, y, 8 + 10*f, col, 0.22f*f*flick);
        diamond(x, y, sa[i], 7 + 2*f, 3 + 5*f + beat, col, 0.85f*flick);
        if (i < 6) for (k = -1; k <= 1; k += 2) /* реснички */
            line(x, y, x + cosf(w)*k*(11 + beat*3) - cosf(sa[i])*5, y + sinf(w)*k*(11 + beat*3) - sinf(sa[i])*5, 1, alpha(col,0.6f), alpha(col,0));
        if ((i == 4 && nseg >= 10) || (i == 10 && nseg >= 16)) for (k = -1; k <= 1; k += 2) { /* плавники-лучи */
            int m; for (m = 0; m < 3; m++) {
                float a = sa[i] + k*(1.4f + m*0.4f) + beat*0.15f;
                line(x, y, x + cosf(a)*(28 - m*5), y + sinf(a)*(28 - m*5), 2.5f, alpha(col,0.6f), alpha(col,0));
            }
        }
    }
    } else if (form == 1) { /* медуза: щупальца по цепочке и купол */
        for (k = -3; k <= 3; k++) {
            float px = PX(-8, k*5*g), py = PY(-8, k*5*g);
            for (i = 2; i < nseg + 4; i += 2) {
                float o = k*5*g + sinf(T*5 - i*0.5f + k)*5, w = sa[i] + 1.5708f;
                float nx = sx[i] - camx + cosf(w)*o - c*10, ny = sy[i] - camy + sinf(w)*o - sn*10;
                line(px, py, nx, ny, 1.4f, alpha(col, 0.7f*flick), alpha(col, 0.35f));
                px = nx; py = ny;
            }
        }
        float q = sinf(T*5), r = 20*g*(1 - q*0.1f);
        glow(x, y, r*2, col, 0.3f*flick);
        blend(1);
        for (i = 0; i < 12; i++) {
            float u = -1.8f + i*0.3f, w = u + 0.3f, wd = 1 + q*0.15f;
            unsigned in = alpha(col, 0.1f), rim = alpha(col, 0.65f*flick);
            tri(PX(-6,0), PY(-6,0), in, PX(cosf(u)*r, sinf(u)*r*wd), PY(cosf(u)*r, sinf(u)*r*wd), rim,
                PX(cosf(w)*r, sinf(w)*r*wd), PY(cosf(w)*r, sinf(w)*r*wd), rim);
        }
    } else if (form == 2) { /* скат: два волнообразных крыла */
        for (k = -1; k <= 1; k += 2) for (i = 0; i < 7; i++) {
            float u = i / 7.0f, w = (i+1) / 7.0f;
            float a1 = sinf(T*6 - u*3)*7*u, a2 = sinf(T*6 - w*3)*7*w;
            float l1 = k*u*44*g, l2 = k*w*44*g;
            float f1 = 16 - u*24 + a1, f2 = 16 - w*24 + a2, b1 = -16 - u*6 + a1, b2 = -16 - w*6 + a2;
            unsigned c1 = alpha(col, (0.75f - u*0.5f)*flick), c2 = alpha(col, 0.2f);
            blend(1);
            tri(PX(f1,l1), PY(f1,l1), c1, PX(f2,l2), PY(f2,l2), c1, PX(b1,l1), PY(b1,l1), c2);
            tri(PX(f2,l2), PY(f2,l2), c1, PX(b2,l2), PY(b2,l2), c2, PX(b1,l1), PY(b1,l1), c2);
            line(PX(f1,l1), PY(f1,l1), PX(f2,l2), PY(f2,l2), 1, alpha(col,0.9f), alpha(col,0.9f));
        }
        diamond(x, y, sa[0], 18*g, 7*g, col, flick);
        for (i = 1; i < nseg; i++) line(sx[i-1]-camx, sy[i-1]-camy, sx[i]-camx, sy[i]-camy, 2, alpha(col,0.6f), alpha(col,0.2f));
    } else if (form == 3) { /* наутилус: спираль и веер лучей */
        float ox = PX(-12, 0), oy = PY(-12, 0);
        for (k = -4; k <= 4; k++) ray(ox, oy, sa[0] + 3.14159f + k*0.28f + sinf(T*3 + k)*0.05f, 16*g, 42*g, 2.5f, col);
        glow(ox, oy, 34*g, col, 0.3f*flick);
        for (i = 0; i < 24; i++) {
            float a = sa[0] + 2.2f + i*0.42f, r = 1.8f*expf(i*0.095f)*g;
            diamond(ox + cosf(a)*r, oy + sinf(a)*r, a + 1.57f, 3 + i*0.33f, 2 + i*0.18f, col, 0.8f*flick);
        }
        diamond(PX(8,0), PY(8,0), sa[0], 11*g, 6*g, col, flick);
        if (halo) {
            glow(x, y, 58, col, 0.25f);
            arc(x, y, 44 + sinf(T*10)*2, 0, TAU, alpha(col,0.8f), 2.5f);
        }
    } else { /* левиафан: шлейф, крупное тело, двойная корона */
        for (i = 4; i < 32; i++) {
            float o = sinf(i*2.3f + T*3)*(4 + i*0.4f);
            glow(tx[i] - camx + o, ty[i] - camy + cosf(i*1.7f + T*2)*7, 3 + (i & 3), i & 1 ? col : 0xFFFFFFFF, 0.7f*(1 - i/32.0f));
        }
        for (i = nseg - 1; i >= 0; i--) {
            float px = sx[i] - camx, py = sy[i] - camy, f = 1 - (float)i / (nseg + 4);
            float w = sa[i] + 1.5708f, len = (10 + 16*f + sinf(T*5 - i*0.7f)*3)*g;
            diamond(px, py, sa[i], 14*f*g + 4, 12*f*g + 3, col, 0.8f*flick);
            if (i & 1) for (k = -1; k <= 1; k += 2)
                line(px, py, px + cosf(w)*k*len - cosf(sa[i])*9, py + sinf(w)*k*len - sinf(sa[i])*9, 3, alpha(col,0.7f), alpha(col,0));
        }
        for (k = 0; k < 8; k++) ray(x, y, T + k*TAU/8, 17*g, 30*g, 3, 0xFFFFFFFF);
        for (k = 0; k < 12; k++) ray(x, y, -T*0.7f + k*TAU/12, 29*g, 46*g, 2.5f, col);
        if (pierce > 0) glow(PX(16,0), PY(16,0), 30, 0xFFFFFFFF, 0.8f);
    }
#undef PX
#undef PY
    glow(x, y, 10 + sinf(T*4)*2, 0xFFFFFFFF, 0.8f*flick);
}

static void draw_world(void) {
    const Pal *p = &pal[layer]; int i, k;
    blend(0); rect(0, 0, 480, 272, p->top, p->bot);
    for (i = 0; i < 120; i++) { /* планктон с параллаксом */
        float z = 0.2f + (i % 3) * 0.3f;
        float x = fmodf(i*137.0f - camx*z + T*4*z + 4800, 490) - 5;
        float y = fmodf(i*89.0f - camy*z + sinf(T + i)*6 + 2800, 280) - 4;
        blend(1); rect(x, y, 1 + z, 1 + z, alpha(p->a, z*0.5f), alpha(p->a, z*0.5f));
    }
    for (i = 0; i < 2; i++) {
        int to = layer + (i ? -1 : 1);
        if (to < 0 || to >= NL) continue;
        float x = portx[i] - camx, y = porty[i] - camy;
        unsigned c = i ? RGBA(200,230,90,255) : RGBA(100,80,255,255);
        glow(x, y, 46, c, 0.45f);
        if (i) { arc(x, y, 20 + sinf(T*3)*2, 0, TAU, alpha(c, 0.8f), 3); arc(x, y, 27, T, 4, alpha(c, 0.4f), 1.5f); }
        else for (k = 0; k < 4; k++) arc(x, y, 7 + k*6, -T*(3 - k*0.5f) + k, 3.6f, alpha(c, 0.8f - k*0.13f), 2);
    }
    for (i = 0; i < MAXE; i++) {
        Ent *e = &E[i];
        float x = e->x - camx, y = e->y - camy, c = cosf(e->a), s = sinf(e->a);
        if (!e->alive || x < -130 || y < -130 || x > 610 || y > 402) continue;
        if (e->stun > 0) arc(x, y, 13*zs(), T*6, 4, RGBA(255,255,255,130), 1);
        float z = zs();
        switch (e->type) {
        case SPARK:
            glow(x, y, 7 + sinf(e->t*4), p->b, 0.6f); glow(x, y, 2.5f, 0xFFFFFFFF, 0.8f);
            break;
        case BELL: {
            float q = sinf(e->t*2.2f), r = (17 - q*3) * z;
            glow(x, y, r*1.8f, p->a, 0.2f);
            blend(1);
            for (k = 0; k < 8; k++) {
                float a = e->a - 1.7f + k*0.425f, b = a + 0.425f;
                tri(x,y,alpha(p->a,0.05f), x+cosf(a)*r,y+sinf(a)*r,alpha(p->a,0.5f), x+cosf(b)*r,y+sinf(b)*r,alpha(p->a,0.5f));
            }
            for (k = 0; k < 4; k++) {
                float o = (k - 1.5f)*8, w = sinf(e->t*4 + k)*6;
                float mx = x - c*16 - s*(o+w), my = y - s*16 + c*(o+w);
                line(x - s*o, y + c*o, mx, my, 1.5f, alpha(p->a,0.6f), alpha(p->a,0.3f));
                line(mx, my, mx - c*16 + s*w, my - s*16 - c*w, 1, alpha(p->a,0.3f), alpha(p->a,0));
            }
            for (k = 0; k < e->cores; k++) glow(x + cosf(k*3.1f+e->t)*6, y + sinf(k*3.1f+e->t)*6, 6, p->b, 0.9f);
        } break;
        case POLLEN: {
            float r = (e->angry ? 15 : 6) * z;
            glow(x, y, r + 12, p->a, 0.3f);
            for (k = 0; k < 8; k++) {
                float a = e->a + k*TAU/8;
                diamond(x + cosf(a)*r, y + sinf(a)*r, a, 8*z, 4*z, k & 1 ? p->a : p->b, 0.7f);
            }
            glow(x, y, 6, 0xFFFFFFFF, e->angry ? 0.3f : 0.7f);
        } break;
        case SPINDLE:
            diamond(x, y, e->a, 14*z, 3*z, p->b, 0.9f); glow(x + c*7, y + s*7, 6, p->b, 0.6f);
            line(x - c*12, y - s*12, x - c*28, y - s*28, 2, alpha(p->b,0.4f), alpha(p->b,0));
            break;
        case COMB: {
            static const unsigned bow[4] = {RGBA(255,90,120,255), RGBA(255,220,90,255), RGBA(90,255,170,255), RGBA(110,150,255,255)};
            diamond(x, y, e->a, 30*z, 8*z, p->a, 0.55f);
            for (k = 0; k < 9; k++) {
                float f = (k - 4)*6*z, w = (9 - abs(k - 4) + sinf(e->t*9 - k)*3)*z;
                unsigned h = bow[(k + (int)(e->t*8)) & 3];
                int m; for (m = -1; m <= 1; m += 2)
                    line(x + c*f - s*m*4, y + s*f + c*m*4, x + c*(f-4) - s*m*w, y + s*(f-4) + c*m*w, 1.5f, h, alpha(h,0.3f));
            }
        } break;
        case ORB:
            glow(x, y, 8 + sinf(e->t*6)*2, p->a, e->cd > 2 ? 0.8f : e->cd*0.4f);
            break;
        case RAY: {
            float open = fabsf(sinf(e->t*0.6f + i)) > 0.6f;
            diamond(x, y, e->a, 15*z, 30*z, p->a, 0.5f);
            diamond(x + c*4, y + s*4, e->a, 14*z, 8*z, p->a, 0.7f);
            line(x - c*14*z, y - s*14*z, x - c*40*z + s*sinf(e->t*4)*6, y - s*40*z - c*sinf(e->t*4)*6, 2, alpha(p->a,0.6f), alpha(p->a,0));
            if (open) { glow(x, y, 12*z, p->b, 0.9f); glow(x, y, 4, 0xFFFFFFFF, 0.9f); }
            else glow(x, y, 5, p->b, 0.2f);
        } break;
        case SIPHON: {
            float px = x, py = y, nx, ny;
            for (k = 0; k < e->cores; k++) {
                node(e, k, &nx, &ny); nx -= camx; ny -= camy;
                line(px, py, nx, ny, 1.2f, alpha(p->a,0.6f), alpha(p->a,0.6f));
                glow(nx, ny, (k ? 8 + sinf(e->t*5 - k) * 2 : 13)*z, k ? p->a : p->b, 0.75f);
                glow(nx, ny, 3, 0xFFFFFFFF, 0.6f);
                px = nx; py = ny;
            }
        } break;
        case LANTERN:
            glow(x, y, 55*z, p->a, e->angry ? 0.35f : 0.15f);
            for (k = 3; k >= 0; k--) diamond(x + c*(14-k*16)*z, y + s*(14-k*16)*z, e->a, 13*z, (18 - k*3)*z, p->a, 0.55f);
            for (k = 0; k < e->cores; k++) {
                float nx = x + c*(14-k*16)*z, ny = y + s*(14-k*16)*z;
                glow(nx, ny, 9 + sinf(T*5+k)*2, p->b, 0.9f); glow(nx, ny, 3, 0xFFFFFFFF, 0.8f);
            }
            break;
        case URCHIN: {
            float ph = sinf(e->t*1.3f + i)*4; ph = ph > 1 ? 1 : ph < -1 ? -1 : ph;
            float r = (21 + 9*ph) * z;
            glow(x, y, r, p->a, 0.2f);
            for (k = 0; k < 14; k++) ray(x, y, k*TAU/14 + e->t*0.3f, 7*z, r*1.15f, 2, p->a);
            glow(x, y, 11*z, p->b, r < 16*z ? 1.0f : 0.4f);
            if (r < 16*z) glow(x, y, 5, 0xFFFFFFFF, 0.9f);
        } break;
        case SNAKE: {
            float nx, ny;
            if (e->angry == 1) line(x, y, x + c*320, y + s*320, 1.5f, alpha(p->b, 0.5f + 0.4f*sinf(T*20)), alpha(p->b, 0.2f));
            for (k = e->cores - 1; k >= 0; k--) {
                node(e, k, &nx, &ny); nx -= camx; ny -= camy;
                diamond(nx, ny, e->a, 9*z, (10 - k*0.7f)*z, k ? p->a : p->b, 0.85f);
            }
            for (k = 0; k < 8; k++) {
                node(e, e->cores + k, &nx, &ny);
                glow(nx - camx, ny - camy + sinf(T*7 + k*2)*5, 4, k & 1 ? p->b : 0xFFFFFFFF, 0.8f - k*0.09f);
            }
            glow(x + c*5, y + s*5, 8*z, 0xFFFFFFFF, 0.7f);
        } break;
        case SUN: {
            unsigned gold = RGBA(255,205,80,255);
            float beat = 1 + sinf(e->t*2)*0.06f;
            glow(x, y, 68*z, gold, 0.25f);
            for (k = 0; k < 24; k++) {
                int out = k >= 10;
                float a = out ? -e->t*0.3f + (k-10)*TAU/14 : e->t*0.4f + k*TAU/10;
                float r = (out ? 45 : 30)*z*beat;
                diamond(x + cosf(a)*r, y + sinf(a)*r, a, (out ? 11 : 9)*z, 5*z, gold, out ? 0.55f : 0.8f);
            }
            for (k = 0; k < e->cores; k++) {
                float a = e->t*0.5f + k*1.5708f, nx = x + cosf(a)*18*z, ny = y + sinf(a)*18*z;
                glow(nx, ny, 11*z, p->b, 0.9f); glow(nx, ny, 4, 0xFFFFFFFF, 0.9f);
            }
        } break;
        }
    }
    draw_hero();
    for (i = 0; i < 24; i++) if (R[i].life > 0)
        arc(R[i].x - camx, R[i].y - camy, R[i].r, 0, TAU, alpha(R[i].c, R[i].life*0.6f), 1.5f);
}

/* ---------- меню и цикл ---------- */
enum { TITLE, LAYERS, SETTINGS, PLAY, PAUSE, FORMS };
static int item(int i, int sel, float y, const char *s) {
    unsigned c = i == sel ? 0xFFFFFFFF : RGBA(160,200,210,170);
    if (i == sel) glow(240, y + 7, 90, pal[layer].a, 0.25f);
    text(240, y, 2, c, s);
    return 0;
}

int main(void) {
    int state = TITLE, sel = 0, back = TITLE, frames = 0, fps = 60, i;
    unsigned old = 0, last;
    SceCtrlData pad;
    scePowerSetClockFrequency(333, 333, 166);
    sceKernelStartThread(sceKernelCreateThread("cb", cb_thread, 0x11, 0x1000, 0, 0), 0, 0);
    for (i = 0; i < 1024; i++) sine[i] = (short)(sinf(i * TAU / 1024) * 32000);
    load_game();
    int au = sceKernelCreateThread("audio", audio_thread, 0x12, 0x4000, PSP_THREAD_ATTR_USER, 0);
    sceKernelStartThread(au, 0, 0);
    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);

    sceGuInit();
    sceGuStart(GU_DIRECT, list);
    sceGuDrawBuffer(GU_PSM_8888, (void *)0, 512);
    sceGuDispBuffer(480, 272, (void *)0x88000, 512);
    sceGuOffset(2048 - 240, 2048 - 136);
    sceGuViewport(2048, 2048, 480, 272);
    sceGuScissor(0, 0, 480, 272);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGuDisable(GU_DEPTH_TEST);
    sceGuEnable(GU_BLEND);
    sceGuShadeModel(GU_SMOOTH);
    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuDisplay(GU_TRUE);

    srand(sceKernelGetSystemTimeLow());
    start_layer(layer);
    last = sceKernelGetSystemTimeLow();

    while (running) {
        sceCtrlPeekBufferPositive(&pad, 1);
        unsigned press = pad.Buttons & ~old; old = pad.Buttons;
        float ix = (pad.Lx - 128) / 127.0f, iy = (pad.Ly - 128) / 127.0f, m = hypotf(ix, iy);
        if (m < 0.19f) ix = iy = 0;
        else { float k = ((m > 1 ? 1 : m) - 0.19f) / 0.81f / m; ix *= k; iy *= k; }

        int count = state == TITLE ? 5 : state == PAUSE ? 4 : state == LAYERS ? NL : 3;
        if (state != PLAY) {
            if (press & PSP_CTRL_UP) sel = (sel + count - 1) % count;
            if (press & PSP_CTRL_DOWN) sel = (sel + 1) % count;
        }
        if (state == LAYERS) { /* крестовина по сетке */
            if (press & PSP_CTRL_UP) sel = (sel + NL - 4) % NL; /* итого -5 */
            if (press & PSP_CTRL_DOWN) sel = (sel + 4) % NL;    /* итого +5 */
            if (press & PSP_CTRL_LEFT) sel = (sel + NL - 1) % NL;
            if (press & PSP_CTRL_RIGHT) sel = (sel + 1) % NL;
        }
        int ok = press & PSP_CTRL_CROSS, no = press & PSP_CTRL_CIRCLE, go = 0;
        if (state == TITLE) {
            if ((press & PSP_CTRL_START) || (ok && sel == 0)) go = 1;
            else if (ok && sel == 1) { state = LAYERS; sel = layer; }
            else if (ok && sel == 2) state = FORMS;
            else if (ok && sel == 3) { back = TITLE; state = SETTINGS; sel = 0; }
            else if (ok) running = 0;
        } else if (state == FORMS) {
            int d = press & PSP_CTRL_RIGHT ? 1 : press & PSP_CTRL_LEFT ? 4 : 0;
            if (d) do form = (form + d) % 5; while (!(form_mask & (1u << form)));
            if (ok || no) { save_game(); state = TITLE; sel = 2; }
        } else if (state == LAYERS) {
            if (ok) { start_layer(sel); save_game(); go = 1; }
            else if (no) { state = TITLE; sel = 1; }
        } else if (state == SETTINGS) {
            int d = (press & PSP_CTRL_RIGHT) || ok ? 1 : (press & PSP_CTRL_LEFT) ? -1 : 0;
            if (d && sel == 0) snd_vol = (snd_vol + d*10 + 110) % 110;
            if (d && sel == 1) glow_set = (glow_set + d*10 + 110) % 110;
            if (d && sel == 2) show_fps = !show_fps;
            if (no) { save_game(); state = back; sel = back == TITLE ? 3 : 2; }
        } else if (state == PLAY) {
            if (press & PSP_CTRL_START) { state = PAUSE; sel = 0; }
            else update(ix, iy, pad.Buttons & PSP_CTRL_CROSS, 0);
        } else {
            if ((press & PSP_CTRL_START) || no || (ok && sel == 0)) go = 1;
            else if (ok && sel == 1) { points = entry_points; start_layer(layer); save_game(); go = 1; }
            else if (ok && sel == 2) { back = PAUSE; state = SETTINGS; sel = 0; }
            else if (ok) { state = TITLE; sel = 0; }
        }
        if (go) { state = PLAY; hold = 99; }
        /* живой фон меню: Люминофор плывёт сам */
        if (state == TITLE || state == LAYERS || state == FORMS || (state == SETTINGS && back == TITLE))
            update(cosf(T*0.5f)*0.5f, sinf(T*0.8f)*0.5f, 0, 1);

        sceGuStart(GU_DIRECT, list);
        additive = -1; blend(0);
        draw_world();
        if (state == PLAY) {
            char num[16];
            sprintf(num, "%d/%d", layer + 1, NL);
            blend(0); text(450, 256, 1.5f, RGBA(220,240,255,90), num);
            if (hold > 0 || energy < 0.99f)
                arc(sx[0]-camx, sy[0]-camy, 18 + form*7, -1.5708f, TAU*energy, alpha(pal[layer].a, 0.6f), 1.5f);
        } else {
            static const char *tm[5] = {"ИГРАТЬ","СЛОИ","ФОРМЫ","НАСТРОЙКИ","ВЫХОД"};
            static const char *pm[4] = {"ПРОДОЛЖИТЬ","ПЕРЕЗАПУСТИТЬ СЛОЙ","НАСТРОЙКИ","В ГЛАВНОЕ МЕНЮ"};
            blend(0); if (state != FORMS) rect(0, 0, 480, 272, RGBA(0,5,15,110), RGBA(0,0,8,160));
            if (state == TITLE) {
                glow(240, 62, 150, pal[layer].a, 0.3f);
                blend(1);
                text(238, 48, 5, alpha(pal[layer].a, 0.35f), "LUMEN DRIFT");
                text(242, 52, 5, alpha(pal[layer].b, 0.35f), "LUMEN DRIFT");
                text(240, 50, 5, 0xFFFFFFFF, "LUMEN DRIFT");
                for (i = 0; i < 5; i++) item(i, sel, 108 + i*29, tm[i]);
            } else if (state == FORMS) {
                char b[16];
                text(240, 18, 3, 0xFFFFFFFF, "ФОРМЫ");
                text(240, 222, 2, 0xFFFFFFFF, form_name[form]);
                sprintf(b, "<  %d/5  >", form + 1); text(240, 244, 2, pal[layer].a, b);
                for (i = 0; i < 5; i++) glow(200 + i*20, 52, 8, form_mask & (1u << i) ? pal[layer].b : RGBA(70,70,80,255), i == form ? 1.0f : 0.5f);
            } else if (state == PAUSE) {
                text(240, 45, 3, 0xFFFFFFFF, "ПАУЗА");
                for (i = 0; i < 4; i++) item(i, sel, 110 + i*30, pm[i]);
            } else if (state == LAYERS) {
                text(240, 18, 3, 0xFFFFFFFF, "СЛОИ");
                for (i = 0; i < NL; i++) {
                    char b[8];
                    float x = 19 + (i % 5) * 90, y = 54 + (i / 5) * 68;
                    blend(0);
                    if (i == sel) rect(x-3, y-3, 88, 64, 0xFFFFFFFF, 0xFFFFFFFF);
                    rect(x, y, 82, 58, pal[i].top, pal[i].bot);
                    rect(x+22, y+40, 16, 10, pal[i].a, pal[i].a);
                    rect(x+44, y+40, 16, 10, pal[i].b, pal[i].b);
                    sprintf(b, "%d", i + 1);
                    text(x+41, y+12, 3, 0xFFFFFFFF, b);
                    if (i <= max_layer) glow(x+73, y+9, 8, pal[i].b, 0.9f);
                }
            } else {
                char b[40];
                text(240, 45, 3, 0xFFFFFFFF, "НАСТРОЙКИ");
                sprintf(b, "ГРОМКОСТЬ < %d%% >", snd_vol); item(0, sel, 115, b);
                sprintf(b, "СВЕЧЕНИЕ < %d%% >", glow_set); item(1, sel, 150, b);
                sprintf(b, "СЧЁТЧИК FPS: %s", show_fps ? "ДА" : "НЕТ"); item(2, sel, 185, b);
            }
        }
        if (fade > 0) { blend(0); rect(0, 0, 480, 272, alpha(pal[layer].bot, fade), alpha(pal[layer].bot, fade)); fade -= 0.025f; }
        frames++;
        if (sceKernelGetSystemTimeLow() - last >= 1000000) { fps = frames; frames = 0; last += 1000000; }
        if (show_fps) { char b[16]; sprintf(b, "FPS: %d", fps); blend(0); text(36, 6, 1, 0xFFFFFFFF, b); }
        flush();
        sceGuFinish();
        sceGuSync(0, 0);
        sceDisplayWaitVblankStart();
        sceGuSwapBuffers();
    }
    save_game();
    sceKernelWaitThreadEnd(au, NULL);
    sceGuTerm();
    sceKernelExitGame();
    return 0;
}
