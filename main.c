#include <pspkernel.h>
#include <pspdisplay.h>
#include <pspdebug.h>
#include <pspctrl.h>
#include <pspgu.h>
#include <pspgum.h>
#include <malloc.h>
#include <math.h>
#include <string.h>
#include <stdio.h>
PSP_MODULE_INFO("APERTURE_LITE", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);
PSP_HEAP_SIZE_KB(20480);
#define DT (1.0f/60.0f)
#define PI 3.14159265f
enum {BLACK,WHITE,GRATE,FIELD,LIFT};
typedef struct {float u,v;uint32_t color;float x,y,z;} Vertex;
typedef struct {uint32_t color;float x,y,z;} V2;
typedef struct {char t;float v[6];int ch;} Obj;
typedef struct {float w,h,d,p0,p1,spawn[3],door[3],fix[3];int face,mask;const Obj*o;} LevelDef;
typedef struct {float a[3],b[3];int t;} Box;
typedef struct {float p[3],v[3],r,h;int g;float cool;} Body;
typedef struct {int on;float p[3],n[3],u[3],r[3];} Portal;
#define K(a,b,c,d,e,f) {'K',{a,b,c,d,e,f},0}
#define W(a,b,c,d,e,f) {'W',{a,b,c,d,e,f},0}
#define G(a,b,c,d,e,f) {'G',{a,b,c,d,e,f},0}
#define F(a,b,c,d,e,f) {'F',{a,b,c,d,e,f},0}
#define C(x,y,z) {'C',{x,y,z},0}
#define B(x,y,z,ch,hold) {'B',{x,y,z,hold},ch}
#define L(a,b,c,d,e,f,ch) {'L',{a,b,c,d,e,f},ch}
#define P(x,y,z,k) {'P',{x,y,z},k}
#define END {0,{0},0}
static const Obj o1[]={K(3,0,6,10,4,6.4f),C(5,0,5),B(8,0,3,0,0),END};
static const Obj o2[]={P(6,0,3,1),W(0,0,2,.1f,3,4),END};
static const Obj o3[]={G(0,0,6.9f,12,5,7.1f),W(0,0,2,.1f,3,4),B(4,0,11,0,0),C(3,0,3),END};
static const Obj o4[]={K(0,0,8,12,3.5f,12),L(2,0,7,2,3.5f,7,-1),W(0,3.5f,8.5f,.1f,6.5f,10.5f),C(9,0,3),B(6,3.5f,10,0,0),END};
static const Obj o5[]={K(9,0,9,14,2.5f,14),L(8,0,11,8,2.5f,11,0),B(3,0,11,0,6),B(11,2.5f,11,1,0),C(5,0,4),C(8,0,4),W(1,0,0,3,3,.1f),END};
static const Obj o6[]={K(0,0,10,12,2,14),L(10.5f,0,2,10.5f,7.5f,2,-1),W(5,-.1f,2,7,.01f,4),END};
static const Obj o7[]={P(7,0,2,2),G(4.6f,0,4,4.8f,7,14),G(9.2f,0,4,9.4f,7,14),G(4.8f,0,4,14,7,4.2f),W(0,0,9,.1f,3,11),W(6,0,13.9f,8,3,14),W(13.9f,0,9,14,3,11),C(7,0,11),B(12,0,8,0,0),END};
static const Obj o8[]={W(0,-.5f,0,2,0,10),K(4,-.5f,0,6,0,10),W(8,-.5f,0,10,0,10),K(13,0,0,16,3,4),K(13,0,6,16,3,10),L(7,0,5,7,3,5,0),W(6,2,0,8,5,.1f),W(6,2,9.9f,8,5,10),W(15.9f,3,4,16,6,6),B(2,0,8,0,0),C(14,3,2),END};
static const Obj o9[]={K(0,0,10,14,5.5f,14),L(7,0,9,7,5.5f,9,0),B(3,0,3,0,4.5f),B(11,5.5f,12,1,0),C(9,0,3),W(9,-.1f,4,11,.01f,6),W(0,0,6,.1f,3,8),W(13.9f,5.5f,11,14,8,13),END};
static const Obj o10[]={K(0,3.8f,8,12,4,12),K(0,7.8f,8,12,8,12),W(5,-.1f,3,7,.01f,5),W(5,11.9f,3,7,12,5),W(5,8,0,7,11,.1f),K(4,9.2f,10,8,9.5f,12),END};
static const Obj o11[]={K(0,0,0,5,7,5),K(11,0,0,16,7,5),K(0,0,11,5,7,16),K(11,0,11,16,7,16),F(4.9f,0,5,5.1f,7,11),F(10.9f,0,5,11.1f,7,11),C(2,0,8),C(14,0,8),B(6.5f,0,13,0,0),B(9.5f,0,13,1,0),W(0,0,7,.1f,3,9),W(15.9f,0,7,16,3,9),W(7,0,0,9,3,.1f),END};
static const Obj o12[]={K(5,-4,9,7,4,11),W(5,1,8.9f,7,4,9),W(5,1,11,7,4,11.1f),W(9,-.1f,1,11,.01f,3),W(5,4,0,7,8,.1f),W(5,5,17.9f,7,9,18),B(4,0,17,0,5),END};
static const Obj o13[]={L(7,0,4,7,0,10,-1),K(10,-4,6,12,0,8),B(11,0,7,0,0),C(3,0,1.5f),W(6,8.9f,6,8,9,8),W(2,-.1f,.5f,4,.01f,2.5f),END};
static const Obj o14[]={K(7.8f,0,0,8.2f,3,16),K(7.8f,4.5f,0,8.2f,8,16),K(7.8f,3,0,8.2f,4.5f,7),K(7.8f,3,9,8.2f,4.5f,16),W(0,0,7,.1f,3,9),W(15.9f,0,7,16,3,9),C(3,0,5),B(3,0,11,1,0),L(12,0,10,12,3.5f,10,1),B(12,0,4,0,0),K(10,0,12,14,3.5f,16),END};
static const Obj o15[]={K(0,0,5,14,3.5f,16),K(0,3.5f,9,14,7.5f,16),K(4,7.5f,13,10,9.2f,16),W(0,0,1,.1f,3,3),W(13.9f,3.5f,6,14,6.5f,8),W(0,7.5f,10,.1f,10.5f,12),B(3,7.5f,11,0,0),C(3,0,2),END};
static const Obj o16[]={L(5,0,6,5,0,12,0),L(9,0,8,9,0,13,1),B(3,0,2,0,6),B(11,0,2,1,6),B(5,0,16,0,0),B(9,0,16,1,0),C(3,0,4),W(11,2.8f,0,14,3,4),G(10.8f,3,0,11,9,4),G(11,3,4,14,9,4.2f),C(12.5f,3,2),W(13.9f,0,15,14,3,17),W(0,0,1,.1f,3,3),W(6,3,17.9f,8,7,18),END};
static const Obj o17[]={K(5,0,5,11,4,5.3f),K(5,0,10.7f,11,4,11),K(5,0,5.3f,5.3f,4,10.7f),K(10.7f,0,5.3f,11,4,10.7f),W(10.6f,0,7,10.7f,2.5f,9),L(2,0,2,2,5.5f,2,0),B(14,0,14,0,5),C(12,0,12),W(0,0,13,.1f,3,15),END};
static const Obj o18[]={W(6,-4.1f,5,8,-4,7),K(4,-4,9,10,4,11),W(6,4,9,8,4.1f,11),W(5,6,19.9f,9,11,20),K(0,-4,16,14,7.5f,20),W(0,0,1,.1f,3,3),W(13.9f,8,13,14,11,15),END};
static const Obj o19[]={B(4,0,4,0,0),B(12,0,4,1,0),B(14,0,8,2,2.5f),C(6,0,2),C(10,0,2),W(9,0,15.9f,11,3,16),W(15.9f,0,7,16,3,9),W(0,0,7,.1f,3,9),END};
static const Obj o20[]={K(0,0,0,3,5.5f,3),L(4,0,2,4,5.5f,2,-1),L(10,0,7,10,0,13,0),B(2,0,4,0,6),B(18,0,4,1,0),C(7,0,3),C(1.5f,5.5f,1.5f),F(0,0,9.9f,20,12,10.1f),W(15,-4.1f,9,17,-4,11),W(19.9f,9,16,20,12,19),W(0,0,4,.1f,3,6),K(8,0,17,18,8.5f,20),END};
static const LevelDef levels[20]={
{10,4,10,0,0,{2,0,2},{8,0,9},{0},0,1,o1},
{12,5,12,5,9,{2,0,2},{6,0,11},{6,1.5f,11.9f},3,0,o2},
{12,5,14,0,0,{6,0,2},{10,0,6},{11.9f,1.2f,10},1,1,o3},
{12,7,12,0,0,{6,0,2},{2,3.5f,11},{10,5,11.9f},3,1,o4},
{14,6,14,0,0,{7,0,2},{7,0,13},{13.9f,4,9},1,3,o5},
{12,9,14,5,10,{6,0,1},{6,2,13},{6,6.5f,.1f},2,0,o6},
{14,7,14,0,0,{7,0,.8f},{12,0,13},{0},0,1,o7},
{16,6,10,0,10,{1,0,2},{14,3,8},{0},0,1,o8},
{14,8,14,0,0,{6,0,2},{4,5.5f,13},{0},0,2,o9},
{12,12,12,0,0,{2,0,2},{6,9.5f,11},{0},0,0,o10},
{16,7,16,0,0,{8,0,2},{8,0,15},{0},0,3,o11},
{12,10,18,4,16,{6,0,1},{8,0,17},{0},0,1,o12},
{14,9,14,3,11,{7,0,1},{7,0,13},{0},0,1,o13},
{16,8,16,0,0,{4,0,2},{4,0,15},{0},0,1,o14},
{14,12,16,0,0,{7,0,2},{7,9.2f,14.5f},{0},0,1,o15},
{14,9,18,5,14,{7,0,2},{7,0,17},{0},0,3,o16},
{16,8,16,0,0,{8,0,2},{7,0,8},{0},0,0,o17},
{14,12,20,4,16,{2,0,2},{7,7.5f,18},{0},0,0,o18},
{16,10,16,0,0,{8,0,2},{8,0,15},{0},0,7,o19},
{20,12,20,6,14,{6,0,2},{10,8.5f,18.5f},{0},0,3,o20}};
static unsigned int __attribute__((aligned(16))) list[131072];
static uint32_t __attribute__((aligned(16))) tex[5][32*32];
static Box box[64];static int nbox,lvl,gun,held=-1,ncube,unlocked;
static const LevelDef*ld;
static Body pl,cube[4];static float home[4][3];
static Portal portal[2];
static int lbox[64];static float lt[64],tmr[3],yaw,pitch,now,spark,sparkp[3];static int act[3],pressed[64],picked;
static float dot(const float*a,const float*b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
static void cross(const float*a,const float*b,float*o){o[0]=a[1]*b[2]-a[2]*b[1];o[1]=a[2]*b[0]-a[0]*b[2];o[2]=a[0]*b[1]-a[1]*b[0];}
static float clampf(float v,float a,float b){return v<a?a:v>b?b:v;}
static int exit_cb(int a,int b,void*c){sceKernelExitGame();return 0;}
static int cb_thread(SceSize s,void*a){sceKernelRegisterExitCallback(sceKernelCreateCallback("exit",exit_cb,NULL));sceKernelSleepThreadCB();return 0;}
static void make_textures(void){
for(int y=0;y<32;y++)for(int x=0;x<32;x++){
int edge=x<1||y<1||x>30||y>30,rim=x<4||y<4||x>27||y>27;
tex[0][y*32+x]=edge?0xFF909090:0xFFE8E8E8;
tex[1][y*32+x]=edge?0xFF202020:((x+y)&15)<3?0xFF505048:0xFF383430;
tex[2][y*32+x]=rim?(x<16?0xFF1080FF:0xFFFF9020):((x-16)*(x-16)+(y-16)*(y-16)<30?0xFF606060:0xFFB0B0B0);
tex[3][y*32+x]=rim?0xFFB0B0B0:0xFFFFFFFF;
tex[4][y*32+x]=rim?(((x+y)>>2)&1?0xFF10D0F0:0xFF101010):0xFF808080;}
sceKernelDcacheWritebackAll();}
static void add_box(float a,float b,float c,float d,float e,float f,int t){if(nbox<64)box[nbox++]=(Box){{a,b,c},{d,e,f},t};}
static void set_portal(int i,const float*p,const float*n,const float*u){Portal*q=&portal[i];q->on=1;memcpy(q->p,p,12);memcpy(q->n,n,12);memcpy(q->u,u,12);cross(u,n,q->r);}
static void load(int n){
lvl=n;ld=&levels[n];nbox=ncube=picked=0;held=-1;now=spark=0;
memset(portal,0,sizeof portal);memset(tmr,0,sizeof tmr);memset(lt,0,sizeof lt);memset(pressed,0,sizeof pressed);
gun=n>=7?3:n>=2?1:0;
if(n>unlocked)unlocked=n;
float w=ld->w,h=ld->h,d=ld->d;
if(ld->p1>ld->p0){
if(ld->p0>0)add_box(0,-4,0,w,0,ld->p0,BLACK);
if(ld->p1<d)add_box(0,-4,ld->p1,w,0,d,BLACK);
}else add_box(0,-4,0,w,0,d,BLACK);
add_box(0,h,0,w,h+.5f,d,BLACK);
add_box(-.5f,-6,0,0,h,d,BLACK);add_box(w,-6,0,w+.5f,h,d,BLACK);
add_box(0,-6,-.5f,w,h,0,BLACK);add_box(0,-6,d,w,h,d+.5f,BLACK);
for(int i=0;ld->o[i].t;i++){const Obj*o=&ld->o[i];const float*v=o->v;
if(strchr("KWGF",o->t))add_box(v[0],v[1],v[2],v[3],v[4],v[5],o->t=='K'?BLACK:o->t=='W'?WHITE:o->t=='G'?GRATE:FIELD);
if(o->t=='L'){lbox[i]=nbox;add_box(v[0]-1,v[1]-.1f,v[2]-1,v[0]+1,v[1]+.1f,v[2]+1,LIFT);}
if(o->t=='C'){memcpy(home[ncube],v,12);cube[ncube]=(Body){{v[0],v[1],v[2]},{0},.35f,.7f,0,0};ncube++;}}
pl=(Body){{ld->spawn[0],ld->spawn[1],ld->spawn[2]},{0},.3f,1.7f,0,0};
yaw=pitch=0;
if(n>=1&&n<=5){static const float nn[4][3]={{1,0,0},{-1,0,0},{0,0,1},{0,0,-1}},up[3]={0,1,0};set_portal(1,ld->fix,nn[ld->face],up);}}
static int overlap(const Body*b,const float*lo,const float*hi){return b->p[0]+b->r>lo[0]&&b->p[0]-b->r<hi[0]&&b->p[1]+b->h>lo[1]&&b->p[1]<hi[1]&&b->p[2]+b->r>lo[2]&&b->p[2]-b->r<hi[2];}
static void resolve(Body*b,int ax,float d,const float*lo,const float*hi){
if(!overlap(b,lo,hi))return;
if(ax!=1&&b->g&&hi[1]-b->p[1]<.25f){b->p[1]=hi[1];return;}
float emin=ax==1?0:b->r,emax=ax==1?b->h:b->r;
b->p[ax]=d>0?lo[ax]-emax-.001f:hi[ax]+emin+.001f;
if(ax==1&&d<0)b->g=1;
b->v[ax]=0;}
static void move_axis(Body*b,int ax,float d){
if(d==0)return;
b->p[ax]+=d;
for(int i=0;i<nbox;i++)if(box[i].t!=FIELD)resolve(b,ax,d,box[i].a,box[i].b);
for(int i=0;i<ncube;i++)if(&cube[i]!=b&&i!=held){Body*c=&cube[i];float lo[3]={c->p[0]-c->r,c->p[1],c->p[2]-c->r},hi[3]={c->p[0]+c->r,c->p[1]+c->h,c->p[2]+c->r};resolve(b,ax,d,lo,hi);}}
static void xform(const Portal*in,const Portal*out,float*v){
float a=dot(v,in->r),b=dot(v,in->u),c=dot(v,in->n);
for(int k=0;k<3;k++)v[k]=-a*out->r[k]+b*out->u[k]-c*out->n[k];}
static int teleport(Body*b){
if(b->cool>0||!portal[0].on||!portal[1].on)return 0;
for(int i=0;i<2;i++){Portal*in=&portal[i],*out=&portal[!i];
float c[3]={b->p[0]-in->p[0],b->p[1]+b->h/2-in->p[1],b->p[2]-in->p[2]};
float ext=fabsf(in->n[1])>.5f?b->h/2:b->r,d=dot(c,in->n),vn=dot(b->v,in->n);
if(vn<-.1f&&d>-.5f&&d+vn*DT<ext+.05f&&fabsf(dot(c,in->r))<.6f&&fabsf(dot(c,in->u))<1.0f){
float sp=sqrtf(dot(b->v,b->v));
xform(in,out,b->v);
if(in->n[1]>.5f){float m=sp>6?sp:6;for(int k=0;k<3;k++)b->v[k]=out->n[k]*m;}
float e=fabsf(out->n[1])>.5f?b->h/2:b->r;
for(int k=0;k<3;k++)b->p[k]=out->p[k]+out->n[k]*(e+.1f);
b->p[1]-=b->h/2;b->cool=.15f;b->g=0;
if(b==&pl){float f[3]={sinf(yaw)*cosf(pitch),sinf(pitch),cosf(yaw)*cosf(pitch)};xform(in,out,f);
if(f[0]*f[0]+f[2]*f[2]>.05f)yaw=atan2f(f[0],f[2]);else if(fabsf(out->n[1])<.5f)yaw=atan2f(out->n[0],out->n[2]);
pitch=clampf(asinf(clampf(f[1],-1,1)),-1.396f,1.396f);}
return 1;}}
return 0;}
static void physics(Body*b){
b->cool-=DT;
b->v[1]=clampf(b->v[1]-14*DT,-20,20);
teleport(b);
b->g=0;
for(int s=0;s<2;s++){move_axis(b,1,b->v[1]*DT/2);move_axis(b,0,b->v[0]*DT/2);move_axis(b,2,b->v[2]*DT/2);}}
static int raycast(const float*o,const float*d,float*best,int*axis){
int hit=-1;*best=100;
for(int i=0;i<nbox;i++){if(box[i].t==GRATE||box[i].t==FIELD)continue;
float t0=-1e9f,t1=1e9f;int ax=0,ok=1;
for(int a=0;a<3;a++){
if(fabsf(d[a])<1e-6f){if(o[a]<box[i].a[a]||o[a]>box[i].b[a])ok=0;continue;}
float n=(box[i].a[a]-o[a])/d[a],f=(box[i].b[a]-o[a])/d[a];
if(n>f){float t=n;n=f;f=t;}
if(n>t0){t0=n;ax=a;}
if(f<t1)t1=f;}
if(ok&&t0<=t1&&t0>0&&t0<*best){*best=t0;hit=i;*axis=ax;}}
return hit;}
static void shoot(int c,const float*eye,const float*f){
float t,h[3],n[3]={0},u[3]={0,1,0},r[3],p[3];int ax;
int i=raycast(eye,f,&t,&ax);
if(i<0)return;
for(int k=0;k<3;k++)h[k]=eye[k]+f[k]*t;
n[ax]=f[ax]>0?-1:1;
if(ax==1){u[1]=0;if(fabsf(f[0])>fabsf(f[2]))u[0]=f[0]>0?1:-1;else u[2]=f[2]>0?1:-1;}
cross(u,n,r);
if(box[i].t!=WHITE)goto fail;
for(int k=0;k<3;k++){
if(k==ax){p[k]=h[k]+n[k]*.02f;continue;}
float half=fabsf(u[k])>.5f?1.0f:.6f;
if(box[i].b[k]-box[i].a[k]<2*half-.01f)goto fail;
p[k]=clampf(h[k],box[i].a[k]+half,box[i].b[k]-half);}
if(portal[!c].on){float q[3]={p[0]-portal[!c].p[0],p[1]-portal[!c].p[1],p[2]-portal[!c].p[2]};if(dot(q,q)<1.4f&&dot(n,portal[!c].n)>.5f)goto fail;}
set_portal(c,p,n,u);return;
fail:spark=.25f;for(int k=0;k<3;k++)sparkp[k]=h[k]+n[k]*.05f;}
static int game_step(const SceCtrlData*pad,unsigned press){
now+=DT;spark-=DT;
if(pad->Buttons&PSP_CTRL_LEFT)yaw+=2.4f*DT;
if(pad->Buttons&PSP_CTRL_RIGHT)yaw-=2.4f*DT;
if(pad->Buttons&PSP_CTRL_UP)pitch+=1.8f*DT;
if(pad->Buttons&PSP_CTRL_DOWN)pitch-=1.8f*DT;
pitch=clampf(pitch,-1.396f,1.396f);
int btn[64]={0};act[0]=act[1]=act[2]=0;
for(int i=0;ld->o[i].t;i++){const Obj*o=&ld->o[i];if(o->t!='B')continue;
for(int j=-1;j<ncube;j++){Body*b=j<0?&pl:&cube[j];if(j>=0&&j==held)continue;
if(fabsf(b->p[0]-o->v[0])<.65f&&fabsf(b->p[2]-o->v[2])<.65f&&fabsf(b->p[1]-o->v[1])<.3f)btn[i]=1;}
pressed[i]=btn[i];}
float hold[3]={0};
for(int i=0;ld->o[i].t;i++){const Obj*o=&ld->o[i];if(o->t!='B')continue;if(btn[i]){act[o->ch]=1;hold[o->ch]=o->v[3];if(o->v[3]>0)tmr[o->ch]=o->v[3];}}
for(int c=0;c<3;c++){if(!act[c])tmr[c]-=DT;if(tmr[c]>0)act[c]=1;}
for(int i=0;ld->o[i].t;i++){const Obj*o=&ld->o[i];if(o->t!='L')continue;
if(o->ch<0){float s=fmodf(now*.3f,2);lt[i]=s>1?2-s:s;}else lt[i]=clampf(lt[i]+(act[o->ch]?DT:-DT)*.4f,0,1);
Box*b=&box[lbox[i]];float c[3],dl[3];
for(int k=0;k<3;k++){c[k]=o->v[k]+(o->v[k+3]-o->v[k])*lt[i];dl[k]=c[k]-(b->a[k]+b->b[k])/2;}
for(int j=-1;j<ncube;j++){Body*q=j<0?&pl:&cube[j];
if(q->p[0]+q->r>b->a[0]&&q->p[0]-q->r<b->b[0]&&q->p[2]+q->r>b->a[2]&&q->p[2]-q->r<b->b[2]&&fabsf(q->p[1]-b->b[1])<.12f)for(int k=0;k<3;k++)q->p[k]+=dl[k];}
for(int k=0;k<3;k++){b->a[k]+=dl[k];b->b[k]+=dl[k];}}
float mx=pad->Lx-128,my=pad->Ly-128;
mx=fabsf(mx)>24?mx/128:0;my=fabsf(my)>24?my/128:0;
float wx=-sinf(yaw)*my-cosf(yaw)*mx,wz=-cosf(yaw)*my+sinf(yaw)*mx;
if(pl.g){pl.v[0]=wx*4.5f;pl.v[2]=wz*4.5f;if(press&PSP_CTRL_CROSS)pl.v[1]=5.7f;}
else if(mx||my){pl.v[0]+=(wx*4.5f-pl.v[0])*DT;pl.v[2]+=(wz*4.5f-pl.v[2])*DT;}
physics(&pl);
float eye[3]={pl.p[0],pl.p[1]+1.6f,pl.p[2]},f[3]={sinf(yaw)*cosf(pitch),sinf(pitch),cosf(yaw)*cosf(pitch)};
if(press&PSP_CTRL_SQUARE){
if(held>=0)held=-1;else for(int i=0;i<ncube;i++){float q[3]={cube[i].p[0]-eye[0],cube[i].p[1]+.35f-eye[1],cube[i].p[2]-eye[2]},l=sqrtf(dot(q,q));if(l<2.6f&&dot(q,f)>l*.6f){held=i;break;}}}
for(int i=0;i<ncube;i++){Body*c=&cube[i];
if(i==held){float g[3]={eye[0]+f[0]*1.3f,eye[1]+f[1]*1.3f-.35f,eye[2]+f[2]*1.3f};
float dx=g[0]-c->p[0],dy=g[1]-c->p[1],dz=g[2]-c->p[2];
if(dx*dx+dy*dy+dz*dz>9){memcpy(c->p,pl.p,12);c->p[1]+=.8f;}
c->g=0;move_axis(c,0,clampf(dx,-.3f,.3f));move_axis(c,1,clampf(dy,-.3f,.3f));move_axis(c,2,clampf(dz,-.3f,.3f));
memset(c->v,0,12);}
else{if(c->g){c->v[0]*=.8f;c->v[2]*=.8f;}physics(c);}
if(c->p[1]<-5.5f){memcpy(c->p,home[i],12);memset(c->v,0,12);held=held==i?-1:held;}}
if(pl.p[1]<-5.5f){memcpy(pl.p,ld->spawn,12);memset(pl.v,0,12);held=-1;}
for(int i=0;i<nbox;i++)if(box[i].t==FIELD&&overlap(&pl,box[i].a,box[i].b)){portal[0].on=0;if(lvl>=6)portal[1].on=0;}
for(int i=0;ld->o[i].t;i++){const Obj*o=&ld->o[i];if(o->t=='P'&&!picked&&fabsf(pl.p[0]-o->v[0])<.8f&&fabsf(pl.p[2]-o->v[2])<.8f){picked=1;gun|=o->ch;}}
if((press&PSP_CTRL_LTRIGGER)&&(gun&1))shoot(0,eye,f);
if((press&PSP_CTRL_RTRIGGER)&&(gun&2))shoot(1,eye,f);
int open=1;for(int c=0;c<3;c++)if((ld->mask>>c&1)&&!act[c])open=0;
return open&&fabsf(pl.p[0]-ld->door[0])<.8f&&fabsf(pl.p[2]-ld->door[2])<.8f&&fabsf(pl.p[1]-ld->door[1])<1;}
static void quad(const float*o,const float*e1,const float*e2,float l1,float l2,uint32_t col,int stretch){
Vertex*v=sceGuGetMemory(6*sizeof(Vertex));
static const int ix[6][2]={{0,0},{1,0},{1,1},{0,0},{1,1},{0,1}};
for(int i=0;i<6;i++){float a=ix[i][0],b=ix[i][1];
v[i]=(Vertex){a*(stretch?1:l1),b*(stretch?1:l2),col,o[0]+e1[0]*a*l1+e2[0]*b*l2,o[1]+e1[1]*a*l1+e2[1]*b*l2,o[2]+e1[2]*a*l1+e2[2]*b*l2};}
sceGumDrawArray(GU_TRIANGLES,GU_TEXTURE_32BITF|GU_COLOR_8888|GU_VERTEX_32BITF|GU_TRANSFORM_3D,6,0,v);}
static void tile(const float*o,const float*e1,const float*e2,float l1,float l2,uint32_t col,const float*eye){
float c[3];for(int k=0;k<3;k++)c[k]=o[k]+e1[k]*l1/2+e2[k]*l2/2-eye[k];
if(dot(c,c)<25&&(l1>1.01f||l2>1.01f)){
for(int i=0;i<2;i++)for(int j=0;j<2;j++){float q[3];for(int k=0;k<3;k++)q[k]=o[k]+e1[k]*i*l1/2+e2[k]*j*l2/2;quad(q,e1,e2,l1/2,l2/2,col,0);}
}else quad(o,e1,e2,l1,l2,col,0);}
static void draw_box(const float*lo,const float*hi,int t,uint32_t tint,int stretch,const float*eye){
static const uint32_t shade[3]={0xFFC8C8C8,0xFFFFFFFF,0xFFE4E4E4};
sceGuTexImage(0,32,32,32,tex[t]);
for(int ax=0;ax<3;ax++)for(int s=0;s<2;s++){
int i=(ax+1)%3,j=(ax+2)%3;float o[3],e1[3]={0},e2[3]={0};
o[ax]=s?hi[ax]:lo[ax];o[i]=lo[i];o[j]=lo[j];e1[i]=1;e2[j]=1;
float lim=ax==0?ld->w:ax==1?ld->h:ld->d;
if(o[ax]>lim+.01f||(ax!=1&&o[ax]<-.01f))continue;
uint32_t col=tint?tint:shade[ax];
if(stretch){quad(o,e1,e2,hi[i]-lo[i],hi[j]-lo[j],col,1);continue;}
for(float a=lo[i];a<hi[i]-.001f;a+=2)for(float b=lo[j];b<hi[j]-.001f;b+=2){o[i]=a;o[j]=b;tile(o,e1,e2,fminf(2,hi[i]-a),fminf(2,hi[j]-b),col,eye);}}}
static void cuboid(float x,float y,float z,float rx,float h,float rz,int t,uint32_t tint,const float*eye){
float lo[3]={x-rx,y,z-rz},hi[3]={x+rx,y+h,z+rz};draw_box(lo,hi,t,tint,1,eye);}
static void draw_portal(const Portal*p,uint32_t col){
Vertex*v=sceGuGetMemory(34*sizeof(Vertex)),*in=sceGuGetMemory(18*sizeof(Vertex));
for(int i=0;i<=16;i++){float a=i*PI/8,c=cosf(a),s=sinf(a),o[3],q[3];
for(int k=0;k<3;k++){float base=p->p[k]+p->n[k]*.02f;o[k]=base+p->r[k]*c*.6f+p->u[k]*s;q[k]=base+p->r[k]*c*.48f+p->u[k]*s*.85f;}
v[i*2]=(Vertex){0,0,col,o[0],o[1],o[2]};v[i*2+1]=(Vertex){0,0,col,q[0],q[1],q[2]};
in[i+1]=(Vertex){0,0,0xFF000000|((col>>2)&0x3F3F3F),q[0],q[1],q[2]};}
in[0]=(Vertex){0,0,0xFF000000|((col>>1)&0x7F7F7F),p->p[0]+p->n[0]*.02f,p->p[1]+p->n[1]*.02f,p->p[2]+p->n[2]*.02f};
sceGuDisable(GU_TEXTURE_2D);
sceGumDrawArray(GU_TRIANGLE_STRIP,GU_TEXTURE_32BITF|GU_COLOR_8888|GU_VERTEX_32BITF|GU_TRANSFORM_3D,34,0,v);
sceGumDrawArray(GU_TRIANGLE_FAN,GU_TEXTURE_32BITF|GU_COLOR_8888|GU_VERTEX_32BITF|GU_TRANSFORM_3D,18,0,in);
sceGuEnable(GU_TEXTURE_2D);}
static void render(const float*eye,const float*at,int hud){
sceGuStart(GU_DIRECT,list);
sceGuClearColor(0xFF100808);sceGuClearDepth(0);sceGuClear(GU_COLOR_BUFFER_BIT|GU_DEPTH_BUFFER_BIT);
sceGumMatrixMode(GU_PROJECTION);sceGumLoadIdentity();sceGumPerspective(65,16.0f/9.0f,.1f,100);
sceGumMatrixMode(GU_VIEW);sceGumLoadIdentity();
ScePspFVector3 e={eye[0],eye[1],eye[2]},a={at[0],at[1],at[2]},up={0,1,0};
sceGumLookAt(&e,&a,&up);
sceGumMatrixMode(GU_MODEL);sceGumLoadIdentity();
for(int i=0;i<nbox;i++){Box*b=&box[i];
if(b->t<=WHITE)draw_box(b->a,b->b,b->t==WHITE?0:1,0,0,eye);
else if(b->t==LIFT)draw_box(b->a,b->b,4,0,1,eye);
else{int ax=b->b[0]-b->a[0]<b->b[2]-b->a[2]?2:0;
for(float s=b->a[ax];s<b->b[ax];s+=.5f){float x=ax==0?s:(b->a[0]+b->b[0])/2,z=ax==2?s:(b->a[2]+b->b[2])/2;
cuboid(x,b->a[1],z,.02f,b->b[1]-b->a[1],.02f,3,b->t==GRATE?0xFF909090:0xFFFFD060,eye);}}}
for(int i=0;i<ncube;i++)cuboid(cube[i].p[0],cube[i].p[1],cube[i].p[2],.35f,.7f,.35f,2,0,eye);
for(int i=0;ld->o[i].t;i++){const Obj*o=&ld->o[i];
if(o->t=='B')cuboid(o->v[0],o->v[1],o->v[2],.5f,pressed[i]?.04f:.1f,.5f,3,pressed[i]?0xFF20D020:0xFF2020D0,eye);
if(o->t=='P'&&!picked){cuboid(o->v[0],o->v[1],o->v[2],.25f,.8f,.25f,3,0xFFC0C0C0,eye);cuboid(o->v[0],o->v[1]+1,o->v[2],.15f,.25f,.3f,3,o->ch==1?0xFFFF9020:0xFF1080FF,eye);}}
int open=1;for(int c=0;c<3;c++)if((ld->mask>>c&1)&&!act[c])open=0;
cuboid(ld->door[0],ld->door[1],ld->door[2],.6f,2.2f,.08f,3,open?0xFF40C040:0xFF3030A0,eye);
if(portal[0].on)draw_portal(&portal[0],0xFFFF9020);
if(portal[1].on)draw_portal(&portal[1],0xFF1080FF);
if(spark>0)cuboid(sparkp[0],sparkp[1],sparkp[2],.08f,.16f,.08f,3,0xFF40FFFF,eye);
if(gun&&hud)cuboid(eye[0]+sinf(yaw-.45f)*.5f,eye[1]-.3f,eye[2]+cosf(yaw-.45f)*.5f,.05f,.08f,.05f,3,0xFFE0E0E0,eye);
if(hud){sceGuDisable(GU_DEPTH_TEST);sceGuDisable(GU_TEXTURE_2D);
for(int s=0;s<2;s++){V2*v=sceGuGetMemory(9*sizeof(V2));
uint32_t col=!(gun&(1<<s))?0xFF808080:portal[s].on?(s?0xFF1080FF:0xFFFF9020):(s?0xFF084080:0xFF804810);
for(int i=0;i<9;i++){float an=(s?-PI/2:PI/2)+i*PI/8;v[i]=(V2){col,240+cosf(an)*9,136+sinf(an)*9,0};}
sceGumDrawArray(GU_LINE_STRIP,GU_COLOR_8888|GU_VERTEX_32BITF|GU_TRANSFORM_2D,9,0,v);}
sceGuEnable(GU_DEPTH_TEST);sceGuEnable(GU_TEXTURE_2D);}
sceGuFinish();sceGuSync(0,0);}
static void init_gu(void){
sceGuInit();sceGuStart(GU_DIRECT,list);
sceGuDrawBuffer(GU_PSM_8888,(void*)0,512);sceGuDispBuffer(480,272,(void*)0x88000,512);sceGuDepthBuffer((void*)0x110000,512);
sceGuOffset(2048-240,2048-136);sceGuViewport(2048,2048,480,272);sceGuDepthRange(65535,0);
sceGuScissor(0,0,480,272);sceGuEnable(GU_SCISSOR_TEST);
sceGuDepthFunc(GU_GEQUAL);sceGuEnable(GU_DEPTH_TEST);sceGuEnable(GU_CLIP_PLANES);sceGuShadeModel(GU_SMOOTH);
sceGuEnable(GU_TEXTURE_2D);sceGuTexMode(GU_PSM_8888,0,0,0);sceGuTexFunc(GU_TFX_MODULATE,GU_TCC_RGB);
sceGuTexFilter(GU_LINEAR,GU_LINEAR);sceGuTexWrap(GU_REPEAT,GU_REPEAT);
sceGuFinish();sceGuSync(0,0);sceDisplayWaitVblankStart();sceGuDisplay(GU_TRUE);}
static void text(int x,int y,uint32_t c,const char*s){pspDebugScreenSetXY(x,y);pspDebugScreenSetTextColor(c);pspDebugScreenPrintf("%s",s);}
int main(void){
int th=sceKernelCreateThread("cb",cb_thread,0x11,0x1000,THREAD_ATTR_USER,0);
if(th>=0)sceKernelStartThread(th,0,0);
pspDebugScreenInitEx((void*)0,PSP_DISPLAY_PIXEL_FORMAT_8888,0);
init_gu();make_textures();load(0);
sceCtrlSetSamplingCycle(0);sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
int state=0,sel=0,fb=0;unsigned old=0;float spin=0;char buf[64];
for(;;){
SceCtrlData pad;sceCtrlReadBufferPositive(&pad,1);
unsigned press=pad.Buttons&~old;old=pad.Buttons;
if(state==0){spin+=.005f;if(press&PSP_CTRL_START){load(0);state=1;}}
else if(state==1){
if(press&PSP_CTRL_START){state=2;sel=lvl;}
else if(game_step(&pad,press)){if(lvl==19)state=3;else load(lvl+1);}}
else if(state==2){
if((press&PSP_CTRL_LEFT)&&sel>0)sel--;
if((press&PSP_CTRL_RIGHT)&&sel<unlocked)sel++;
if(press&PSP_CTRL_CROSS){load(sel);state=1;}
if(press&PSP_CTRL_TRIANGLE){load(lvl);state=1;}
if(press&PSP_CTRL_START)state=1;}
else if(press&PSP_CTRL_START){load(0);state=1;}
float eye[3]={pl.p[0],pl.p[1]+1.6f,pl.p[2]},at[3]={eye[0]+sinf(yaw)*cosf(pitch),eye[1]+sinf(pitch),eye[2]+cosf(yaw)*cosf(pitch)};
if(state==0){eye[0]=ld->w/2+sinf(spin)*3;eye[1]=2.8f;eye[2]=ld->d/2+cosf(spin)*3;at[0]=ld->w/2;at[1]=1;at[2]=ld->d/2;}
render(eye,at,state==1);
pspDebugScreenSetOffset(fb);
pspDebugScreenSetBackColor(0xFF000000);
if(state==0){text(26,8,0xFFFFFFFF,"APERTURE LITE");text(26,11,0xFF00FFFF,"PRESS START");}
else{snprintf(buf,sizeof buf,"LEVEL %02d / 20",lvl+1);text(1,1,0xFFFFFFFF,buf);}
if(state==2){snprintf(buf,sizeof buf,"< ROOM %02d >",sel+1);text(28,10,0xFF00FFFF,"PAUSE");text(25,13,0xFFFFFFFF,buf);text(20,16,0xFFFFFFFF,"X load   TRIANGLE restart");text(24,18,0xFFFFFFFF,"START resume");}
if(state==3){text(19,12,0xFF00FF00,"TEST COMPLETE - 20/20");text(20,15,0xFFFFFFFF,"START to play again");}
sceDisplayWaitVblankStart();
fb=(int)sceGuSwapBuffers();}
return 0;}
