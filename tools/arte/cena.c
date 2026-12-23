// Original voxel scene for the banner: cc -O3 -march=native -ffast-math -fopenmp cena.c -lm
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#define NX 1536
#define NY 1300
#define NZ 320
#define CX (NX/2)
typedef struct{float x,y,z;}V;
static V v(float x,float y,float z){V r={x,y,z};return r;}
static V add(V a,V b){return v(a.x+b.x,a.y+b.y,a.z+b.z);} static V mul(V a,float s){return v(a.x*s,a.y*s,a.z*s);} static V had(V a,V b){return v(a.x*b.x,a.y*b.y,a.z*b.z);}
static float dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;} static V norm(V a){return mul(a,1/sqrtf(dot(a,a)));}
static V mixv(V a,V b,float t){return add(mul(a,1-t),mul(b,t));}
static float cl(float a,float lo,float hi){return a<lo?lo:a>hi?hi:a;} static float ss(float a,float b,float x){float t=cl((x-a)/(b-a),0,1);return t*t*(3-2*t);}
static uint8_t *G,*C8; // voxels, coarse occupancy
#define AT(x,y,z) G[((size_t)(y)*NX+(x))*NZ+(z)]
enum{AIR,GRASS,GRASS2,DIRT,ROCK,ROCK2,SNOW,WATER,SAND,TRUNK,LEAF,LEAF2,LEAF3,PINK,PINK2,WALL,WALL2,ROOF,ROOF2,WIN,WOOD,FIRE,FIRE2,EMBER,LAMP,SKIN,HAIR,CAPE,CAPE2,TUNIC,BOOT,BAG,STEEL,GOLD,FOX,FOXW,DARK,STONE,MOSS,EYE,CLOUD,FALL,FLOWR,FLOWY,PINE,PINE2,FLAG,PATH,NM};
static float col[NM][3]={{0},{.30,.50,.13},{.38,.57,.15},{.36,.23,.13},{.40,.38,.40},{.32,.31,.36},{.90,.92,.98},{.05,.22,.34},{.78,.66,.42},{.30,.19,.12},{.20,.42,.13},{.28,.50,.14},{.42,.58,.16},{.90,.42,.50},{.97,.60,.62},{.72,.68,.64},{.58,.54,.55},{.13,.33,.55},{.10,.26,.46},{0},{.42,.26,.14},{0},{0},{0},{0},{.86,.62,.46},{.30,.15,.08},{.72,.10,.12},{.52,.06,.10},{.16,.36,.42},{.24,.14,.09},{.52,.34,.17},{.78,.82,.88},{.95,.70,.22},{.88,.40,.10},{.96,.90,.82},{.10,.08,.09},{.46,.46,.50},{.30,.46,.18},{0},{.98,.95,.96},{.75,.90,.98},{.90,.20,.22},{.98,.80,.20},{.11,.28,.17},{.15,.35,.19},{.80,.14,.16},{.62,.50,.34}};
static V emi(int m){switch(m){case WIN:return v(5,2.6,.8);case FIRE:return v(16,6.0,1.0);case FIRE2:return v(20,12,3.4);case EMBER:return v(5,1,.1);case LAMP:return v(11,6.4,2.0);case EYE:return v(1.2,5.5,5.5);}return v(0,0,0);}
static uint32_t h32(int x,int y,int z){uint32_t h=x*374761393u+y*668265263u+z*2147483647u;h=(h^(h>>13))*1274126177u;return h^(h>>16);}
static float rnd(int x,int y,int z){return (h32(x,y,z)&0xffffff)/16777216.f;}
static float vn(float x,float y,int s){int X=floorf(x),Y=floorf(y);float a=x-X,b=y-Y;a=a*a*(3-2*a);b=b*b*(3-2*b);
 return (rnd(X,Y,s)*(1-a)+rnd(X+1,Y,s)*a)*(1-b)+(rnd(X,Y+1,s)*(1-a)+rnd(X+1,Y+1,s)*a)*b;}
static float fbm(float x,float y,int s,int o){float r=0,a=.5,t=0;for(int i=0;i<o;i++){r+=a*vn(x,y,s+i);t+=a;x*=2.03;y*=2.03;a*=.5;}return r/t;}
static void put(int x,int y,int z,int m){if(x>=0&&x<NX&&y>=0&&y<NY&&z>=0&&z<NZ)AT(x,y,z)=m;}
static void box(int x,int y,int z,int a,int b,int c,int m){for(int j=y;j<y+b;j++)for(int i=x;i<x+a;i++)for(int k=z;k<z+c;k++)put(i,j,k,m);}
static void ell(float x,float y,float z,float a,float b,float c,int m1,int m2,int q,float rough){ // blocks of q
 for(int j=(int)(y-b)/q*q-q;j<=y+b+q;j+=q)for(int i=(int)(x-a)/q*q-q;i<=x+a+q;i+=q)for(int k=(int)(z-c)/q*q-q;k<=z+c+q;k+=q){
  float d=powf((i+q*.5-x)/a,2)+powf((j+q*.5-y)/b,2)+powf((k+q*.5-z)/c,2);
  if(d+rough*(rnd(i,j,k)-.5)<1)box(i,j,k,q,q,q,(k+q*.5-z)/c+rnd(i,k,j)*.8>.65?m2:m1);}}
static float river(float y){return CX-60-70*sinf(y*.0085+.5)-90*sinf(y*.0031+1.2)*ss(300,900,y);}
static float cliff(float x,float y){ // near plateau on the right, where the heroes are
 float e=CX+6+22*sinf(y*.05)+fbm(x*.02,y*.03,77,3)*26; return ss(e-16,e+10,x)*(1-ss(196,214,y+12*sinf(x*.06)));}
static float hgt(float x,float y){
 float r=fabsf(x-river(y)),val=40+fbm(x*.008,y*.008,3,4)*34*ss(18,110,r);
 float side=ss(110,520,fabsf(x-CX-30))*fbm(x*.006,y*.006,9,4)*95*ss(210,560,y);
 float mt=ss(820,1180,y)*(60+230*powf(fbm(x*.0046+3,y*.0046,21,5),1.5));
 float h=val+side+mt; h=h*ss(8,22,r)+34*(1-ss(8,22,r));
 float ch=ss(135,55,hypotf(x-(CX-300),(y-560)*1.0)); h=h*(1-ch)+(108+4*fbm(x*.05,y*.05,5,2))*ch; // castle hill
 float c=cliff(x,y); return h*(1-c)+(112+fbm(x*.03,y*.03,13,3)*7)*c;}
static short *H;
static void pine(int x,int y,int z,int s,int q){int hh=s*3;box(x-q/2,y-q/2,z,q,q,hh/3,TRUNK);
 for(int k=0;k<hh;k+=q){float r=(s*.85f)*(1-(float)k/hh)*(1-.38f*((k/q)%3)/2.f)+.6f;
  for(int j=-s;j<=s;j+=q)for(int i=-s;i<=s;i+=q)if(hypotf(i,j)<=r+rnd(x+i,y+j,k)*q*.7)box(x+i-q/2,y+j-q/2,z+hh/4+k,q,q,q,rnd(i,j,k+x)<.5?PINE:PINE2);}}
static void oak(int x,int y,int z,int s,int q,int a,int b){box(x-s/8-1,y-s/8-1,z-2,s/4+2,s/4+2,s*1.3,TRUNK);ell(x,y,z+s*1.7,s,s,s*.75,a,b,q,.35);ell(x+s*.5,y-s*.2,z+s*1.35,s*.65,s*.65,s*.5,a,b,q,.35);ell(x-s*.55,y+s*.1,z+s*1.4,s*.6,s*.6,s*.45,a,b,q,.35);}
static void tower(int x,int y,int z,int r,int h,int roof){
 for(int j=-r-2;j<=r+2;j++)for(int i=-r-2;i<=r+2;i++){float d=hypotf(i,j);
  if(d<=r)for(int k=-30;k<h;k++)put(x+i,y+j,z+k,rnd((x+i)/3,(y+j)/3,(z+k)/2)<.3?WALL2:WALL);
  if(d<=r+2)for(int k=h;k<h+4;k++)if(k<h+2||((i+j+64)&3)<2)put(x+i,y+j,z+k,WALL2);
  for(int k=0;k<roof;k++)if(d<=(r+1.5)*(1-(float)k/roof))put(x+i,y+j,z+h+3+k,(k&3)?ROOF:ROOF2);}
 for(int k=8;k<h-5;k+=11)for(int a=0;a<3;a++){int i=(a-1)*(r*2/3);int j=-(int)sqrtf(r*r-i*i);if(rnd(x+a,k,y)<.72)for(int e=-1;e<=1;e++)box(x+i,y+j+e,z+k,2,1,4,WIN);}
 box(x,y,z+h+3+roof,1,1,9,DARK);box(x+1,y,z+h+3+roof+4,8,1,4,FLAG);}
static void island(int x,int y,int z,int r,int fall){for(int j=-r;j<=r;j+=2)for(int i=-r;i<=r;i+=2){float d=hypotf(i,j)/r+.25*(fbm((x+i)*.05,(y+j)*.05,31,3)-.5);if(d>1)continue;
  int dep=(1-d)*r*(.9+.8*rnd((x+i)/4,(y+j)/4,8)),top=(1-d)*5;for(int k=-dep;k<=top;k++)box(x+i,y+j,z+k,2,2,1,k>top-2?GRASS2:k>top-6?DIRT:rnd((x+i)/4,(y+j)/4,k/3)<.5?ROCK:ROCK2);}
 oak(x+r/4,y,z+4,r/3,2,PINK,PINK2);pine(x-r/3,y+3,z+3,r/5+2,2);pine(x-r/2,y-4,z+2,r/7+2,2);
 if(fall)for(int k=-r*1.7;k<2;k++)for(int i=0;i<5;i++)if(rnd(i,k/5,x)<.45+.55*(1+k/(r*1.7)))put(x-r/8+i,y-r+2+(k<-3?-1:0),z+k,FALL);}
static void cloud(int x,int y,int z,int s,int sd){for(int n=0;n<7;n++)ell(x+(rnd(sd,n,1)-.5)*s*3.2,y+(rnd(sd,n,2)-.5)*s,z+rnd(sd,n,3)*s*.25,s*(.4+.5*rnd(sd,n,4)),s*.4,s*(.14+.18*rnd(sd,n,5)),CLOUD,CLOUD,4,.2);}
static void hero(int x,int y,int z){ // seen from behind, looking at the valley
 box(x-5,y-2,z,4,5,3,BOOT);box(x+1,y-2,z,4,5,3,BOOT);box(x-4,y-1,z+3,3,3,4,DARK);box(x+1,y-1,z+3,3,3,4,DARK);
 box(x-5,y-2,z+7,10,5,9,TUNIC);box(x-5,y-2,z+8,10,5,1,BAG);
 box(x-8,y-1,z+8,3,4,8,TUNIC);box(x-8,y-1,z+6,3,4,2,SKIN);box(x+5,y-1,z+8,3,4,8,TUNIC);box(x+5,y-1,z+6,3,4,2,SKIN);
 for(int k=0;k<13;k++){int w=5+(12-k)/4;for(int i=-w;i<w;i++){int fl=(12-k)/3+(((i+20)/3)&1);put(x+i,y-3-fl/2,z+4+k,((i+20)%5==0)?CAPE2:CAPE);if(k>9)put(x+i,y-2,z+4+k,CAPE);}}
 box(x-6,y-3,z+16,12,7,2,CAPE);box(x-8,y-6,z+13,3,3,4,CAPE);box(x-11,y-7,z+11,4,2,4,CAPE2); // scarf
 box(x-6,y-4,z+18,12,10,10,HAIR);box(x-5,y-5,z+19,10,1,8,HAIR);box(x-5,y-3,z+28,10,8,1,HAIR);box(x-3,y-2,z+29,5,5,1,HAIR);box(x+2,y-1,z+29,2,3,2,HAIR);
 for(int i=-6;i<6;i++)if((i+6)%3!=1)put(x+i,y-4,z+17,HAIR);box(x-7,y+1,z+21,1,3,3,SKIN);box(x+6,y+1,z+21,1,3,3,SKIN);
 for(int k=0;k<20;k++){int a=x-9+k,b=z+3+k*.8;box(a,y-8,b,3,2,2,k<14?STEEL:k<16?GOLD:BOOT);if(k==14){box(a-2,y-8,b+3,3,2,2,GOLD);box(a+3,y-8,b-2,3,2,2,GOLD);}if(k==19)box(a,y-8,b,3,2,3,GOLD);} } // sword across the back
static void fox(int x,int y,int z){box(x-4,y-2,z,8,8,7,FOX);box(x-3,y+3,z+5,6,5,6,FOX);box(x-5,y+2,z+9,10,8,7,FOX);box(x-5,y+3,z+16,3,3,2,FOX);box(x+2,y+3,z+16,3,3,2,FOX);box(x-4,y+3,z+18,2,2,1,DARK);box(x+2,y+3,z+18,2,2,1,DARK);
 box(x-5,y+9,z+9,10,2,4,FOXW);for(int k=0;k<12;k++){int r=k<3?2:k<9?3:2;box(x+4+k/3,y-5+k/6,z+1+k,r+1,r+1,1,k>8?FOXW:FOX);}box(x-4,y-1,z,2,3,2,DARK);box(x+2,y-1,z,2,3,2,DARK);}
static void golem(int x,int y,int z){box(x-9,y-4,z,7,9,6,STONE);box(x+2,y-4,z,7,9,6,STONE);box(x-9,y-5,z+5,18,12,14,STONE);box(x-14,y-4,z+4,5,8,14,STONE);box(x+9,y-4,z+4,5,8,14,STONE);box(x-6,y-3,z+19,12,10,9,STONE);
 for(int j=-6;j<9;j++)for(int i=-15;i<15;i++)for(int k=29;k>10;k--)if(AT(x+i,y+j,z+k)==STONE){if(fbm((x+i)*.2,(y+j)*.2,4,2)>.42)put(x+i,y+j,z+k,MOSS);break;}
 box(x-4,y-4,z+22,2,1,3,EYE);box(x+2,y-4,z+22,2,1,3,EYE);box(x-2,y-4,z+20,4,1,1,DARK);box(x-3,y,z+28,1,1,5,MOSS);box(x-5,y,z+32,5,2,1,LEAF3);box(x-9,y-5,z+12,18,1,1,ROCK2);box(x-2,y-5,z+5,1,1,7,ROCK2);}
static void lantern(int x,int y,int z,int len){box(x,y,z,1,1,len,DARK);box(x-2,y-2,z-1,5,5,1,DARK);box(x-1,y-1,z-5,3,3,4,LAMP);box(x-2,y-2,z-6,5,5,1,DARK);for(int a=0;a<4;a++)box(x-2+(a&1)*4,y-2+(a>>1)*4,z-5,1,1,4,DARK);}
static V fireP,lampP[4];static int nl;
static void build(void){H=malloc(NX*NY*2);
 #pragma omp parallel for schedule(dynamic,8)
 for(int y=0;y<NY;y+=2)for(int x=0;x<NX;x+=2){int near=cliff(x,y)>.5,q=near?2:y<500?2:4;int bx=x/q*q,by=y/q*q;int h=(int)(hgt(bx+q*.5,by+q*.5)/q)*q;h=h>290?290:h;H[y*NX+x]=H[y*NX+x+1]=h;if(y+1<NY)H[(y+1)*NX+x]=H[(y+1)*NX+x+1]=h;
  float sl=fabsf(hgt(bx+q*1.5,by)-hgt(bx-q*.5,by))+fabsf(hgt(bx,by+q*1.5)-hgt(bx,by-q*.5));sl/=q;
  for(int k=0;k<h;k++){int d=h-k,m=ROCK;if(d<=q)m=h<37?SAND:sl>3.6?ROCK:fbm(x*.03,y*.03,40,3)+.25*rnd(bx,by,1)>.6?GRASS2:GRASS;else if(d<=q*3&&sl<4)m=DIRT;else m=rnd(bx/4,by/4,k/3)<.45?ROCK2:ROCK;
   if(y>800){float sn=170+30*fbm(x*.02,y*.02,60,3);if(h>sn-14&&d<=q*2&&sl<4.6)m=SNOW;else if(h>130&&d<=q&&sl>1.6)m=ROCK;}
   box(x,y,k,2,2,1,m);}
  for(int k=h;k<36;k++)box(x,y,k,2,2,1,WATER);}
 #define HH(x,y) H[(y)*NX+(x)]
 for(int n=0;n<9000;n++){int x=20+rnd(n,1,1)*(NX-40),y=225+rnd(n,2,1)*930;if(fabsf(x-river(y))<26||hypotf(x-(CX-300),y-560)<92)continue;int h=HH(x,y);if(h<42||h>185||AT(x,y,h-1)==SNOW||AT(x,y,h-1)==ROCK)continue;
  float d=fbm(x*.011,y*.011,50,3);if(d<.46&&rnd(n,3,1)<.86)continue;int s=8+rnd(n,4,1)*7;float t=rnd(n,5,1);
  if(h>105||t<.55)pine(x,y,h,s,2);else if(t<.93)oak(x,y,h,s,2,rnd(n,6,1)<.5?LEAF:LEAF2,LEAF3);else oak(x,y,h,s,2,PINK,PINK2);}
 int x0=CX-300,y0=560,z0=108; // castle
 box(x0-44,y0-26,z0-20,88,60,44,WALL);for(int i=-44;i<44;i+=6)box(x0+i,y0-26,z0+24,3,3,4,WALL2);for(int i=-34;i<36;i+=12)box(x0+i,y0-27,z0+9,3,2,6,WIN);box(x0-6,y0-28,z0-6,12,3,18,WOOD);
 tower(x0-46,y0-22,z0,11,46,26);tower(x0+46,y0-22,z0,11,52,28);tower(x0-24,y0+14,z0,12,72,34);tower(x0+20,y0+10,z0,15,92,42);tower(x0+2,y0+30,z0,9,112,34);
 island(CX-560,640,218,46,1);island(CX+330,760,226,40,1);island(CX-120,1010,262,22,0);island(CX+560,900,200,34,0);
 cloud(CX-420,1130,285,34,1);cloud(CX+250,1180,290,40,2);cloud(CX+520,1100,276,32,3);cloud(CX-90,1220,250,30,4);
 // heroes on the plateau
 int hx=CX+62,hy=150;box(hx-9,hy-10,HH(hx,hy),1,1,1,AIR);
 int fx=CX+88,fy=146;
 for(int j=-34;j<34;j++)for(int i=-60;i<62;i++){int X=fx+i,Y=fy+j;if(cliff(X,Y)<.8)continue;float w=ss(1.05,.8,hypotf(i/60.f,j/34.f));int h=HH(X,Y);int t=114;if(w>.5){for(int k=t;k<h;k++)put(X,Y,k,AIR);for(int k=h;k<t;k++)put(X,Y,k,DIRT);put(X,Y,t-1,hypotf(i,j*1.5)<13+4*rnd(X/2,Y/2,3)?PATH:rnd(X/2,Y/2,9)<.4?GRASS2:GRASS);put(X,Y,t-2,DIRT);HH(X,Y)=t;}}
 int z=114;hero(CX+52,150,z);fox(CX+76,150,z);golem(CX+124,152,z);
 int f=CX+99,g=147;for(int a=0;a<12;a++){int i=roundf(7*cosf(a*.5236)),j=roundf(6*sinf(a*.5236));box(f+i-1,g+j-1,z,2,2,2,a&1?ROCK:ROCK2);}
 box(f-5,g,z,11,2,2,TRUNK);box(f,g-5,z,2,11,2,TRUNK);box(f-3,g-3,z+1,7,7,1,EMBER);
 for(int k=0;k<13;k++){float r=4.2f*powf(1-k/13.f,.8f);for(int j=-4;j<=4;j++)for(int i=-4;i<=4;i++){float d=hypotf(i-1.1*sinf(k*.7),j);if(d<r+rnd(i,j,k)*.9-.4)put(f+i,g+j,z+2+k,d<r*.55&&k<9?FIRE2:FIRE);}}
 fireP=v(f+.5,g-.5,z+9);
 // big tree framing the right
 int tx=CX+186,ty=172,tz=HH(tx,ty);for(int k=-6;k<96;k+=2){float r=9-k*.035+7*expf(-k/9.f);float lx=6*sinf(k*.03);for(int j=-20;j<=20;j+=2)for(int i=-20;i<=20;i+=2)if(hypotf(i,j)+2.2*rnd(i+50,j+50,k/8)<r+1)box(tx+lx+i,ty+j,tz+k,2,2,2,rnd(i,j,k/6)<.25?WOOD:TRUNK);}
 for(int k=0;k<44;k+=2)box(tx-6-k*1.1,ty-3-k*.35,tz+58+k*.55,4,4,4,TRUNK);
 ell(tx+4,ty,tz+112,58,44,30,LEAF,LEAF2,3,.3);ell(tx-42,ty-14,tz+94,30,26,17,LEAF,LEAF2,3,.3);ell(tx+44,ty-10,tz+88,36,34,22,LEAF,LEAF2,3,.3);ell(tx+10,ty-26,tz+128,42,34,20,LEAF2,LEAF3,3,.3);
 lantern(tx-46,ty-22,tz+58,22);lampP[nl++]=v(tx-45.5,ty-24.5,tz+54);lantern(tx-24,ty-30,tz+66,18);lampP[nl++]=v(tx-23.5,ty-32.5,tz+62);
 // grass and flowers on the plateau
 for(int n=0;n<1500;n++){int x=CX-10+rnd(n,1,7)*330,y=84+rnd(n,2,7)*120;if(cliff(x,y)<.85||hypotf(x-f,(y-g)*1.4)<24)continue;int h=HH(x,y);if(AT(x,y,h))continue;int m=AT(x,y,h-1);if(m!=GRASS&&m!=GRASS2)continue;float t=rnd(n,3,7);int l=1+rnd(n,4,7)*4;box(x,y,h,1,1,l,LEAF3);if(t<.3)put(x+1,y,h+l-2,LEAF2);if(t>.86)box(x-1,y-1,h+l,2,2,2,t>.93?FLOWR:FLOWY);}
 for(int n=0;n<14;n++){int x=CX+10+rnd(n,1,8)*300,y=70+rnd(n,2,8)*120;if(cliff(x,y)<.9||hypotf(x-f,y-g)<62)continue;int s=3+rnd(n,3,8)*5;ell(x,y,HH(x,y)+1,s*1.3,s,s,ROCK,ROCK2,2,.3);}
 C8=calloc((NX/8+1)*(NY/8+1)*(NZ/8+1),1);
 for(int y=0;y<NY;y++)for(int x=0;x<NX;x++)for(int k=0;k<NZ;k++)if(AT(x,y,k))C8[((y/8)*(NX/8)+x/8)*(NZ/8)+k/8]=1;}
#define CO(x,y,z) C8[((y)*(NX/8)+(x))*(NZ/8)+(z)]
static int trace(V o,V d,float mx,float*T,V*n,int*cell){ // two-level DDA
 float ix=1/(fabsf(d.x)<1e-7?1e-7:d.x),iy=1/(fabsf(d.y)<1e-7?1e-7:d.y),iz=1/(fabsf(d.z)<1e-7?1e-7:d.z);
 float a0=(0-o.x)*ix,a1=(NX-o.x)*ix,b0=(0-o.y)*iy,b1=(NY/8*8-o.y)*iy,c0=(0-o.z)*iz,c1=(NZ-o.z)*iz;
 float t0=fmaxf(fmaxf(fminf(a0,a1),fminf(b0,b1)),fmaxf(fminf(c0,c1),0)),t1=fminf(fminf(fmaxf(a0,a1),fmaxf(b0,b1)),fminf(fmaxf(c0,c1),mx));int ax=-1;float t=t0+1e-3;int fc=0;
 for(int it=0;it<6000&&t<t1;it++){V p=add(o,mul(d,t));int x=p.x,y=p.y,z=p.z;if(it){if(ax==0)x=fc;else if(ax==1)y=fc;else z=fc;}if(x<0||y<0||z<0||x>=NX||y>=NY/8*8||z>=NZ)return 0;int s;
  if(!CO(x>>3,y>>3,z>>3))s=8;else{int m=AT(x,y,z);if(m){*T=t;if(n)*n=ax==0?v(d.x>0?-1:1,0,0):ax==1?v(0,d.y>0?-1:1,0):v(0,0,d.z>0?-1:1);if(cell){cell[0]=x;cell[1]=y;cell[2]=z;}return m;}s=1;}
  int gx=x/s*s,gy=y/s*s,gz=z/s*s;float nx=((d.x>0?gx+s:gx)-o.x)*ix,ny=((d.y>0?gy+s:gy)-o.y)*iy,nz=((d.z>0?gz+s:gz)-o.z)*iz;
  if(nx<ny&&nx<nz){t=nx;ax=0;fc=d.x>0?gx+s:gx-1;}else if(ny<nz){t=ny;ax=1;fc=d.y>0?gy+s:gy-1;}else{t=nz;ax=2;fc=d.z>0?gz+s:gz-1;}}
 return 0;}
static V sun;
static V sky(V d,int disc){float e=d.z,s=cl(dot(d,sun),0,1);V top=v(.035,.10,.36),mid=v(.26,.27,.58),hor=v(1.02,.44,.30);
 V c=e>0?mixv(hor,mid,ss(0,.20,e)):hor;c=mixv(c,top,ss(.12,.52,e));c=add(c,mul(v(1.5,.60,.16),powf(s,9)*.42));c=add(c,mul(v(2.4,1.3,.5),powf(s,70)*.6));
 if(disc){float r=acosf(cl(dot(d,sun),-1,1));c=add(c,mul(v(14,9.5,5),1-ss(.034,.038,r)));
  float st=ss(.30,.60,e);if(st>0){int i=d.x/d.y*330,k=d.z/d.y*330;if(rnd(i,k,99)>.9965)c=add(c,mul(v(1,1,1.15),st*(.3+.8*rnd(i,k,5))));}}return c;}
static float rf(uint32_t*s){*s^=*s<<13;*s^=*s>>17;*s^=*s<<5;return(*s&0xffffff)/16777216.f;}
static V shade(V o,V d,uint32_t*sd,int depth){float t;V n;int c[3];int m=trace(o,d,1e9,&t,&n,c);if(!m)return sky(d,1);
 V p=add(o,mul(d,t-2e-3*(1+t*.002)));V a=v(col[m][0],col[m][1],col[m][2]);V out=emi(m);
 if(out.x==0){int q=(m>=SKIN&&m<=EYE)?1:2;float r=.86+.28*rnd(c[0]/q,c[1]/q,c[2]/q);a=mul(a,r);if(m==GRASS||m==GRASS2)a=mul(a,.8+.4*fbm(c[0]*.04,c[1]*.04,70,3));
  p=add(p,mul(n,.004+t*2e-5));float T;V L=v(0,0,0);
  float cs=dot(n,sun);if(cs>0){V sd2=norm(add(sun,v((rf(sd)-.5)*.05,(rf(sd)-.5)*.05,(rf(sd)-.5)*.05)));if(!trace(p,sd2,1e9,&T,0,0))L=add(L,mul(v(5.4,2.9,1.35),cs));}
  if((m>=LEAF&&m<=PINK2)||m==PINE||m==PINE2||m==CLOUD){if(!trace(add(p,mul(sun,2.5)),sun,1e9,&T,0,0))L=add(L,mul(v(2.2,1.3,.5),m==CLOUD?.9:.45));}
  int S=depth?1:3;for(int i=0;i<S;i++){float u=rf(sd),w=rf(sd)*6.2832,r2=sqrtf(u);V tt=fabsf(n.x)>.5?v(0,1,0):v(1,0,0),b=v(n.y*tt.z-n.z*tt.y,n.z*tt.x-n.x*tt.z,n.x*tt.y-n.y*tt.x);
   V e=norm(add(add(mul(tt,r2*cosf(w)),mul(b,r2*sinf(w))),mul(n,sqrtf(1-u))));int c2[3];V n2;int m2=trace(p,e,150,&T,&n2,c2);V g;
   if(!m2)g=e.z>-.05?mul(sky(e,0),1.15):v(.25,.22,.24);else{g=emi(m2);if(g.x>0)g=v(0,0,0);else{V a2=v(col[m2][0],col[m2][1],col[m2][2]);g=mul(a2,.42);g=had(g,v(.9,.8,.95));}}L=add(L,mul(g,1.f/S));}
  for(int i=-1;i<nl;i++){V lp=i<0?fireP:lampP[i];lp=add(lp,v((rf(sd)-.5)*5,(rf(sd)-.5)*3,(rf(sd)-.5)*5));V q2=add(lp,mul(p,-1));float dd=dot(q2,q2);if(dd>240*240)continue;float ds=sqrtf(dd);q2=mul(q2,1/ds);float cc=dot(n,q2);if(cc<=0)continue;
   int hit=trace(p,q2,ds-4,&T,0,0);if(hit&&emi(hit).x==0&&hit!=DARK&&hit!=ROCK2)continue;L=add(L,mul(v(1,.46,.14),cc*(i<0?3600:900)/(dd+90)));}
  if(m==WATER&&!depth){V r=add(d,mul(n,-2*dot(d,n)));r.x+=(rnd(c[0]/2,c[1]/3,1)-.5)*.05;r=norm(r);float fr=.12+.88*powf(1-fabsf(dot(d,n)),4);V rc=shade(p,r,sd,1);out=add(mul(had(a,L),1-fr),mul(rc,fr));}
  else if(m==WATER)out=mul(a,.8);else out=had(a,L);
  if(m==STEEL)out=add(out,mul(sky(norm(v(d.x,-d.y,.3)),0),.18));if(m==FALL)out=add(out,v(.12,.16,.2));}
 // air: the farther, the more it takes the colour of the horizon, warmer near the sun
 float hz=p.z,den=.00080f*expf(-(hz-60)*.0042f);float f=1-expf(-powf(fmaxf(t-110,0)*den,1.18f));V h=norm(v(d.x,d.y,.05));float s=cl(dot(h,sun),0,1);V fog=add(v(.36,.31,.52),mul(v(1.0,.40,.06),powf(s,6)));return mixv(out,fog,cl(f,0,.90));}
int main(int ac,char**av){int W=atoi(av[1]),Ht=atoi(av[2]),spp=atoi(av[3]);float fov=atof(av[4]),pitch=atof(av[5]),yaw=atof(av[6]),cx=atof(av[7]),cy=atof(av[8]),cz=atof(av[9]);
 G=calloc((size_t)NX*NY*NZ,1);build();sun=norm(v(-.30,1,.105));float yw=yaw*M_PI/180,pt=pitch*M_PI/180;V F=v(sinf(yw)*cosf(pt),cosf(yw)*cosf(pt),sinf(pt)),R=v(cosf(yw),-sinf(yw),0),U=v(-sinf(yw)*sinf(pt),-cosf(yw)*sinf(pt),cosf(pt));
 float k=tanf(fov*M_PI/360);V o=v(CX+cx,cy,cz);float*I=malloc(W*Ht*12);
 #pragma omp parallel for schedule(dynamic,4)
 for(int y=0;y<Ht;y++)for(int x=0;x<W;x++){uint32_t sd=h32(x,y,7)|1;V a=v(0,0,0);for(int s=0;s<spp;s++){float px=(x+(s+rf(&sd))/spp)/W*2-1,py=(y+rf(&sd))/Ht*2-1;V d=norm(add(F,add(mul(R,px*k),mul(U,-py*k*Ht/W))));V c=shade(o,d,&sd,0);c.x=fminf(c.x,24);c.y=fminf(c.y,24);c.z=fminf(c.z,24);a=add(a,c);}
  I[(y*W+x)*3]=a.x/spp;I[(y*W+x)*3+1]=a.y/spp;I[(y*W+x)*3+2]=a.z/spp;}
 FILE*f=fopen(av[10],"wb");fwrite(I,12,W*Ht,f);fclose(f);}
