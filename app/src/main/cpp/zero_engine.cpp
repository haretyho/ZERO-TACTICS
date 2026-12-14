#include <jni.h>
#include <GLES2/gl2.h>
#include <android/log.h>
#include <algorithm>
#include <cmath>
#include <mutex>
#include <vector>
#include <cstring>

#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "ZeroTactics", __VA_ARGS__)
namespace {
std::mutex gameMutex;
GLuint program=0, vbo=0, sphereVbo=0; GLint mvpLoc=-1,colorLoc=-1; int sw=1,sh=1; GLsizei sphereCount=0;
constexpr float PI=3.1415926535f;
float px=0,py=0,pz=5.0f,vy=0,yaw=0,pitch=0,moveX=0,moveY=0,lookX=0,lookY=0;
float velX=0.f,velZ=0.f;
bool firing=false,jumpPressed=false,crouching=false; int mapId=0,weaponId=0;
int health=100,ammo=30,reserveAmmo=120,kills=0; float fireTimer=0,reloadTimer=0,damageTimer=0,elapsed=0,recoil=0,bob=0,flashTimer=0;
struct Weapon { const char* name; int mag, reserve, damage, pellets; float rate,reload,spread,range; };
Weapon weapons[3]={{"ASSAULT",30,120,34,1,.105f,1.45f,.012f,35.f},{"PISTOL",12,60,48,1,.24f,1.1f,.008f,28.f},{"SHOTGUN",6,36,22,6,.72f,1.65f,.075f,14.f}};
struct Bot {float x,z,hp;bool alive;float phase,attack;}; Bot bots[6]; const int BOT_COUNT=6;
struct Box {float x,z,sx,sz,h;};
std::vector<Box> obstacles;
const float cube[]={
-.5f,-.5f,-.5f,.5f,-.5f,-.5f,.5f,.5f,-.5f,-.5f,-.5f,-.5f,.5f,.5f,-.5f,-.5f,.5f,-.5f,
-.5f,-.5f,.5f,.5f,.5f,.5f,.5f,-.5f,.5f,-.5f,-.5f,.5f,-.5f,.5f,.5f,.5f,.5f,.5f,
-.5f,-.5f,-.5f,-.5f,.5f,-.5f,-.5f,.5f,.5f,-.5f,-.5f,-.5f,-.5f,.5f,.5f,-.5f,-.5f,.5f,
.5f,-.5f,-.5f,.5f,-.5f,.5f,.5f,.5f,.5f,.5f,-.5f,-.5f,.5f,.5f,.5f,.5f,.5f,-.5f,
-.5f,.5f,-.5f,.5f,.5f,-.5f,.5f,.5f,.5f,-.5f,.5f,-.5f,.5f,.5f,.5f,-.5f,.5f,.5f,
-.5f,-.5f,-.5f,.5f,-.5f,.5f,.5f,-.5f,-.5f,-.5f,-.5f,-.5f,-.5f,-.5f,.5f,.5f,-.5f,.5f};
GLuint compileShader(GLenum type,const char* src){GLuint s=glCreateShader(type);if(!s)return 0;glShaderSource(s,1,&src,nullptr);glCompileShader(s);GLint ok=0;glGetShaderiv(s,GL_COMPILE_STATUS,&ok);if(!ok){char log[512]={};glGetShaderInfoLog(s,512,nullptr,log);LOGE("shader compile: %s",log);glDeleteShader(s);return 0;}return s;}
GLuint createProgram(){const char* vs="attribute vec3 aPos; uniform mat4 uMvp; void main(){gl_Position=uMvp*vec4(aPos,1.0);}";const char* fs="precision mediump float; uniform vec4 uColor; void main(){gl_FragColor=uColor;}";GLuint a=compileShader(GL_VERTEX_SHADER,vs),b=compileShader(GL_FRAGMENT_SHADER,fs);if(!a||!b){if(a)glDeleteShader(a);if(b)glDeleteShader(b);return 0;}GLuint p=glCreateProgram();glAttachShader(p,a);glAttachShader(p,b);glBindAttribLocation(p,0,"aPos");glLinkProgram(p);glDeleteShader(a);glDeleteShader(b);GLint ok=0;glGetProgramiv(p,GL_LINK_STATUS,&ok);if(!ok){char log[512]={};glGetProgramInfoLog(p,512,nullptr,log);LOGE("program link: %s",log);glDeleteProgram(p);return 0;}return p;}
void ident(float*m){std::fill(m,m+16,0.f);m[0]=m[5]=m[10]=m[15]=1;}
void mul(float*out,const float*a,const float*b){float r[16];for(int c=0;c<4;c++)for(int row=0;row<4;row++){r[c*4+row]=0;for(int k=0;k<4;k++)r[c*4+row]+=a[k*4+row]*b[c*4+k];}std::memcpy(out,r,sizeof(r));}
void perspective(float*m,float fovy,float aspect,float n,float f){std::fill(m,m+16,0.f);float q=1.f/tanf(fovy*.5f);m[0]=q/aspect;m[5]=q;m[10]=(f+n)/(n-f);m[11]=-1;m[14]=(2*f*n)/(n-f);}
void lookAt(float*m,float ex,float ey,float ez,float cx,float cy,float cz){float fx=cx-ex,fy=cy-ey,fz=cz-ez;float fl=sqrtf(fx*fx+fy*fy+fz*fz);if(fl<.0001f)fl=1;fx/=fl;fy/=fl;fz/=fl;float sx=-fz,sy=0,sz=fx;float sl=sqrtf(sx*sx+sz*sz);if(sl<.0001f){sx=1;sz=0;sl=1;}sx/=sl;sz/=sl;float ux=sy*fz-sz*fy,uy=sz*fx-sx*fz,uz=sx*fy-sy*fx;ident(m);m[0]=sx;m[4]=sy;m[8]=sz;m[1]=ux;m[5]=uy;m[9]=uz;m[2]=-fx;m[6]=-fy;m[10]=-fz;m[12]=-(sx*ex+sz*ez);m[13]=-(ux*ex+uy*ey+uz*ez);m[14]=fx*ex+fy*ey+fz*ez;}
void model(float*m,float x,float y,float z,float sx,float sy,float sz){ident(m);m[0]=sx;m[5]=sy;m[10]=sz;m[12]=x;m[13]=y;m[14]=z;}
void modelRotX(float*m,float x,float y,float z,float sx,float sy,float sz,float a){float c=cosf(a),q=sinf(a);ident(m);m[0]=sx;m[5]=c*sy;m[6]=q*sy;m[9]=-q*sz;m[10]=c*sz;m[12]=x;m[13]=y;m[14]=z;}
void modelRotY(float*m,float x,float y,float z,float sx,float sy,float sz,float a){float c=cosf(a),q=sinf(a);ident(m);m[0]=c*sx;m[2]=-q*sx;m[5]=sy;m[8]=q*sz;m[10]=c*sz;m[12]=x;m[13]=y;m[14]=z;}
void draw(const float*vp,float x,float y,float z,float sx,float sy,float sz,float r,float g,float b){if(!program||!vbo)return;float md[16],mvp[16];model(md,x,y,z,sx,sy,sz);mul(mvp,vp,md);glUniformMatrix4fv(mvpLoc,1,GL_FALSE,mvp);glUniform4f(colorLoc,r,g,b,1);glBindBuffer(GL_ARRAY_BUFFER,vbo);glEnableVertexAttribArray(0);glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,0,nullptr);glDrawArrays(GL_TRIANGLES,0,36);}
void drawRotX(const float*vp,float x,float y,float z,float sx,float sy,float sz,float a,float r,float g,float b){if(!program||!vbo)return;float md[16],mvp[16];modelRotX(md,x,y,z,sx,sy,sz,a);mul(mvp,vp,md);glUniformMatrix4fv(mvpLoc,1,GL_FALSE,mvp);glUniform4f(colorLoc,r,g,b,1);glBindBuffer(GL_ARRAY_BUFFER,vbo);glEnableVertexAttribArray(0);glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,0,nullptr);glDrawArrays(GL_TRIANGLES,0,36);}
void drawRotY(const float*vp,float x,float y,float z,float sx,float sy,float sz,float a,float r,float g,float b){if(!program||!vbo)return;float md[16],mvp[16];modelRotY(md,x,y,z,sx,sy,sz,a);mul(mvp,vp,md);glUniformMatrix4fv(mvpLoc,1,GL_FALSE,mvp);glUniform4f(colorLoc,r,g,b,1);glBindBuffer(GL_ARRAY_BUFFER,vbo);glEnableVertexAttribArray(0);glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,0,nullptr);glDrawArrays(GL_TRIANGLES,0,36);}
void drawSphere(const float*vp,float x,float y,float z,float sx,float sy,float sz,float r,float g,float b){if(!program||!sphereVbo)return;float md[16],mvp[16];model(md,x,y,z,sx,sy,sz);mul(mvp,vp,md);glUniformMatrix4fv(mvpLoc,1,GL_FALSE,mvp);glUniform4f(colorLoc,r,g,b,1);glBindBuffer(GL_ARRAY_BUFFER,sphereVbo);glEnableVertexAttribArray(0);glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,0,nullptr);glDrawArrays(GL_TRIANGLES,0,sphereCount);glBindBuffer(GL_ARRAY_BUFFER,vbo);}
bool blocked(float x,float z){if(x<-9.35f||x>9.35f||z<-17.35f||z>7.35f)return true;for(const Box&b:obstacles)if(fabsf(x-b.x)<b.sx*.5f+.34f&&fabsf(z-b.z)<b.sz*.5f+.34f)return true;return false;}
void setMap(int id){mapId=((id%4)+4)%4;obstacles.clear();if(mapId==0){obstacles={{-3,-2,2,1.4f,1.4f},{3,-5,1.5f,1.5f,1.8f},{-5,-9,2,1.2f,1.2f},{5,-12,2,1.2f,1.2f},{0,-8,1.2f,2.2f,2.2f}};}else if(mapId==1){obstacles={{-4,-3,2.4f,1.2f,1.4f},{4,-4,2.4f,1.2f,1.4f},{-2,-9,1.2f,2.4f,2.2f},{3,-11,2.2f,1.2f,1.4f},{0,-14,3,1.2f,1.2f}};}else if(mapId==2){obstacles={{-5,-4,1.3f,3,2.f},{5,-4,1.3f,3,2.f},{-3,-10,2.6f,1.1f,1.5f},{3,-10,2.6f,1.1f,1.5f},{0,-6,1.1f,1.1f,2.6f}};}else{obstacles={{-6,-3,2.0f,1.2f,2.0f},{-2,-6,1.2f,2.0f,2.4f},{3,-3,2.4f,1.2f,1.8f},{6,-9,1.2f,2.4f,2.4f},{0,-12,3.0f,1.2f,1.6f},{-4,-15,2.0f,1.2f,1.6f}};}}
void resetGame(){px=0;py=0;pz=5;vy=0;velX=velZ=0;yaw=0;pitch=0;health=100;weaponId=0;ammo=weapons[0].mag;reserveAmmo=weapons[0].reserve;kills=0;fireTimer=reloadTimer=damageTimer=elapsed=recoil=bob=flashTimer=0;jumpPressed=false;crouching=false;for(int i=0;i<BOT_COUNT;i++){bots[i]={((i%3)-1)*3.2f,-4.5f-(i/3)*6.0f,100,true,(float)i*.8f,0};}}
void reload(){Weapon&w=weapons[weaponId];if(reloadTimer<=0&&ammo<w.mag&&reserveAmmo>0)reloadTimer=w.reload;}
void switchWeapon(int id){if(id<0||id>2||id==weaponId)return;weaponId=id;ammo=std::min(weapons[id].mag,ammo);reserveAmmo=weapons[id].reserve;reloadTimer=0;}
bool lineClear(float tx,float tz){float dx=tx-px,dz=tz-pz;float d=sqrtf(dx*dx+dz*dz);int steps=std::max(1,(int)(d/.22f));for(int s=1;s<steps;s++){float t=(float)s/(float)steps;if(blocked(px+dx*t,pz+dz*t))return false;}return true;}
void fireWeapon(float fx,float fz){Weapon&w=weapons[weaponId];if(reloadTimer>0||ammo<=0){if(ammo<=0)reload();return;}ammo--;fireTimer=w.rate;flashTimer=.055f;recoil=std::min(.12f,recoil+.045f);for(int p=0;p<w.pellets;p++){int best=-1;float bestDist=w.range+1;for(int i=0;i<BOT_COUNT;i++)if(bots[i].alive){float dx=bots[i].x-px,dz=bots[i].z-pz;float dist=sqrtf(dx*dx+dz*dz);float dot=(dx*fx+dz*fz)/(dist>.001f?dist:1);float cone=w.spread+(weaponId==2?.055f:0);if(dot>1.f-cone&&dist<bestDist&&lineClear(bots[i].x,bots[i].z)){best=i;bestDist=dist;}}if(best>=0){bots[best].hp-=w.damage;if(bots[best].hp<=0){bots[best].alive=false;kills++;}}}if(ammo==0)reload();}
void update(float dt){elapsed+=dt;dt=std::min(dt,.033f);float lookYaw=lookX*.0028f;float lookPitch=lookY*.0022f;yaw+=lookYaw;pitch=std::max(-1.05f,std::min(1.05f,pitch+lookPitch));lookX=lookY=0;float fx=sinf(yaw),fz=-cosf(yaw),rx=cosf(yaw),rz=sinf(yaw);
 // Acceleration, friction and separate-axis collision give smoother movement and wall sliding.
 float speed=crouching?1.55f:3.6f;float wishX=(rx*moveX+fx*moveY)*speed,wishZ=(rz*moveX+fz*moveY)*speed;
 float accel=(py>0.02f?7.0f:18.0f);velX+=(wishX-velX)*std::min(1.f,accel*dt);velZ+=(wishZ-velZ)*std::min(1.f,accel*dt);
 if(fabsf(moveX)+fabsf(moveY)<.02f){float drag=std::max(0.f,1.f-10.f*dt);velX*=drag;velZ*=drag;}
 float nx=px+velX*dt;if(!blocked(nx,pz))px=nx;else velX=0;float nz=pz+velZ*dt;if(!blocked(px,nz))pz=nz;else velZ=0;
 if(jumpPressed&&py<=.001f){vy=5.0f;}jumpPressed=false;vy-=12.5f*dt;py=std::max(0.f,py+vy*dt);if(py<=0)vy=0;bob+=(fabsf(velX)+fabsf(velZ))*.5f*dt*3.0f;
 if(reloadTimer>0){reloadTimer-=dt;if(reloadTimer<=0){Weapon&w=weapons[weaponId];int need=w.mag-ammo;int take=std::min(need,reserveAmmo);ammo+=take;reserveAmmo-=take;reloadTimer=0;}}
 if(fireTimer>0)fireTimer-=dt;if(flashTimer>0)flashTimer-=dt;if(firing&&fireTimer<=0&&health>0){fireWeapon(fx,fz);}
 bool near=false;for(int i=0;i<BOT_COUNT;i++)if(bots[i].alive){Bot&b=bots[i];b.phase+=dt*5.f;float bx=px-b.x,bzv=pz-b.z,d=sqrtf(bx*bx+bzv*bzv);if(d>1.15f){float vx=bx/(d>.001f?d:1)*1.0f*dt,vz=bzv/(d>.001f?d:1)*1.0f*dt;if(!blocked(b.x+vx,b.z))b.x+=vx;if(!blocked(b.x,b.z+vz))b.z+=vz;}else if(d<2.8f){near=true;b.attack-=dt;if(b.attack<=0){health=std::max(0,health-7);b.attack=1.1f;}}}if(near)damageTimer+=dt;else damageTimer=0;recoil=std::max(0.f,recoil-dt*.24f);
}
}

void createSphereMesh(){std::vector<float> v;const int rings=12,sectors=16;for(int y=0;y<rings;y++){float a0=PI*(float)y/rings-PI*.5f,a1=PI*(float)(y+1)/rings-PI*.5f;for(int x=0;x<sectors;x++){float b0=2*PI*(float)x/sectors,b1=2*PI*(float)(x+1)/sectors;float p[4][3]={{cosf(a0)*cosf(b0),sinf(a0),cosf(a0)*sinf(b0)},{cosf(a1)*cosf(b0),sinf(a1),cosf(a1)*sinf(b0)},{cosf(a1)*cosf(b1),sinf(a1),cosf(a1)*sinf(b1)},{cosf(a0)*cosf(b1),sinf(a0),cosf(a0)*sinf(b1)}};int ix[6]={0,1,2,0,2,3};for(int k:ix){v.push_back(p[k][0]);v.push_back(p[k][1]);v.push_back(p[k][2]);}}}sphereCount=(GLsizei)(v.size()/3);if(sphereVbo)glDeleteBuffers(1,&sphereVbo);glGenBuffers(1,&sphereVbo);glBindBuffer(GL_ARRAY_BUFFER,sphereVbo);glBufferData(GL_ARRAY_BUFFER,v.size()*sizeof(float),v.data(),GL_STATIC_DRAW);glBindBuffer(GL_ARRAY_BUFFER,vbo);}

void nativeInitImpl(JNIEnv*,jobject){std::lock_guard<std::mutex>l(gameMutex);if(program)glDeleteProgram(program);program=createProgram();if(!program){LOGE("OpenGL shader program creation failed");return;}mvpLoc=glGetUniformLocation(program,"uMvp");colorLoc=glGetUniformLocation(program,"uColor");if(vbo)glDeleteBuffers(1,&vbo);glGenBuffers(1,&vbo);glBindBuffer(GL_ARRAY_BUFFER,vbo);glBufferData(GL_ARRAY_BUFFER,sizeof(cube),cube,GL_STATIC_DRAW);createSphereMesh();glEnable(GL_DEPTH_TEST);glEnable(GL_CULL_FACE);glCullFace(GL_BACK);glClearColor(.018f,.028f,.045f,1);setMap(mapId);resetGame();}
void nativeResizeImpl(JNIEnv*,jobject,jint w,jint h){std::lock_guard<std::mutex>l(gameMutex);sw=std::max(1,(int)w);sh=std::max(1,(int)h);glViewport(0,0,sw,sh);}
void nativeInputImpl(JNIEnv*,jobject,jfloat mx,jfloat my,jfloat lx,jfloat ly,jboolean fire,jboolean jump,jboolean crouch){std::lock_guard<std::mutex>l(gameMutex);moveX=std::max(-1.f,std::min(1.f,(float)mx));moveY=std::max(-1.f,std::min(1.f,(float)my));lookX+=lx;lookY+=ly;firing=fire;jumpPressed=jumpPressed||jump;crouching=crouch;}
void nativeResetImpl(JNIEnv*,jobject){std::lock_guard<std::mutex>l(gameMutex);resetGame();}
void nativeSetMapImpl(JNIEnv*,jobject,jint id){std::lock_guard<std::mutex>l(gameMutex);setMap(id);resetGame();}
void nativeReloadImpl(JNIEnv*,jobject){std::lock_guard<std::mutex>l(gameMutex);reload();}
void nativeWeaponImpl(JNIEnv*,jobject,jint id){std::lock_guard<std::mutex>l(gameMutex);switchWeapon(id);}
jint nativeGetKillsImpl(JNIEnv*,jobject){std::lock_guard<std::mutex>l(gameMutex);return kills;}
jint nativeGetHealthImpl(JNIEnv*,jobject){std::lock_guard<std::mutex>l(gameMutex);return health;}
jint nativeGetAmmoImpl(JNIEnv*,jobject){std::lock_guard<std::mutex>l(gameMutex);return ammo;}
jint nativeGetReserveImpl(JNIEnv*,jobject){std::lock_guard<std::mutex>l(gameMutex);return reserveAmmo;}
jint nativeGetWeaponImpl(JNIEnv*,jobject){std::lock_guard<std::mutex>l(gameMutex);return weaponId;}
void nativeRenderImpl(JNIEnv*,jobject){std::lock_guard<std::mutex>l(gameMutex);glViewport(0,0,sw,sh);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);if(!program||!vbo)return;glUseProgram(program);update(1.f/60.f);float proj[16],view[16],vp[16];float fx=sinf(yaw),fz=-cosf(yaw),cp=cosf(pitch),sp=sinf(pitch);float eyeY=1.58f+py-(crouching?.35f:0);lookAt(view,px,eyeY,pz,px+fx*cp,eyeY+sp,pz+fz*cp);perspective(proj,1.08f,(float)sw/(float)sh,.08f,90.f);mul(vp,proj,view);
 // A compact, readable urban training block: asphalt, sidewalks, lane paint and layered architecture.
 float floorR=mapId==1?.24f:mapId==2?.065f:mapId==3?.13f:.085f,floorG=mapId==1?.20f:mapId==2?.075f:mapId==3?.14f:.105f,floorB=mapId==1?.14f:mapId==2?.12f:mapId==3?.16f:.15f;
 draw(vp,0,-.18f,-5,20,.30f,26,floorR,floorG,floorB);
 // sidewalks and road markings
 draw(vp,-9.45f,-.015f,-5,1.0f,.10f,25,.30f,.30f,.28f);draw(vp,9.45f,-.015f,-5,1.0f,.10f,25,.30f,.30f,.28f);
 for(int z=-16;z<=5;z+=4)draw(vp,0,-.012f,(float)z,.10f,.014f,1.7f,.72f,.66f,.43f);
 for(int x=-9;x<=9;x+=3)for(int z=-16;z<=6;z+=3)draw(vp,(float)x,-.015f,(float)z,.018f,.012f,.018f,.23f,.25f,.25f);
 // perimeter walls with darker lower concrete courses
 for(int x=-10;x<=10;x+=2){draw(vp,(float)x,1,-18,1.9f,2,.34f,.27f,.29f,.30f);draw(vp,(float)x,.28f,-18,1.9f,.55f,.38f,.16f,.18f,.19f);draw(vp,(float)x,1,8,1.9f,2,.34f,.25f,.27f,.28f);draw(vp,(float)x,.28f,8,1.9f,.55f,.38f,.15f,.17f,.18f);}
 for(int z=-18;z<=8;z+=2){draw(vp,-10,1,(float)z,.34f,2,1.9f,.25f,.27f,.28f);draw(vp,10,1,(float)z,.34f,2,1.9f,.25f,.27f,.28f);}
 // building facades, recessed windows, balconies and rooflines
 for(int side=-1;side<=1;side+=2){float x=side*8.15f;for(int z=-15;z<=5;z+=5){draw(vp,x,2.2f,(float)z,2.5f,4.4f,4.3f,mapId==2?.16f:.34f,mapId==2?.19f:.34f,mapId==2?.22f:.31f);draw(vp,x-side*1.27f,2.65f,(float)z, .06f,1.0f,1.25f,.07f,.11f,.14f);draw(vp,x-side*1.30f,3.2f,(float)z, .08f,.08f,1.45f,.48f,.50f,.48f);draw(vp,x-side*1.30f,2.05f,(float)z, .08f,.08f,1.45f,.48f,.50f,.48f);draw(vp,x,4.45f,(float)z,2.65f,.16f,4.45f,.20f,.22f,.23f);}}
 // cover, containers, concrete barriers and stacked crates
 for(const Box&b:obstacles){float r=mapId==1?.47f:mapId==2?.22f:.30f,g=mapId==1?.34f:mapId==2?.27f:.32f,bl=mapId==1?.20f:mapId==2?.32f:.34f;draw(vp,b.x,b.h*.5f,b.z,b.sx,b.h,b.sz,r,g,bl);draw(vp,b.x,b.h+.035f,b.z,b.sx+.05f,.07f,b.sz+.05f,.18f,.20f,.21f);if(b.h>1.3f){draw(vp,b.x,b.h*.68f,b.z-b.sz*.5f-.012f,b.sx*.82f,.045f,.025f,.62f,.48f,.25f);}}
 // utility poles, lamps and warm light housings
 for(int z=-14;z<=4;z+=9){for(int side=-1;side<=1;side+=2){float x=side*7.0f;draw(vp,x,2.1f,(float)z,.10f,4.2f,.10f,.12f,.13f,.13f);draw(vp,x-side*.55f,4.0f,(float)z,.95f,.10f,.12f,.12f,.13f,.13f);draw(vp,x-side*.98f,3.9f,(float)z,.34f,.12f,.34f,.92f,.72f,.42f);}}
 // animated low-poly human rigs: torso, head, shoulder pads, arms and articulated legs
 for(int i=0;i<BOT_COUNT;i++)if(bots[i].alive){Bot&b=bots[i];float swing=sinf(b.phase)*.42f;float dx=px-b.x,dzv=pz-b.z;float facing=atan2f(dx,-dzv);float skinR=.66f,skinG=.48f,skinB=.36f;drawRotY(vp,b.x,.98f,b.z,.48f,.82f,.30f,facing,.30f,.34f,.36f);drawRotY(vp,b.x,1.12f,b.z,.56f,.32f,.34f,facing,.20f,.23f,.24f);drawSphere(vp,b.x,1.67f,b.z,.22f,.25f,.22f,skinR,skinG,skinB);drawRotY(vp,b.x,1.82f,b.z,.25f,.12f,.25f,facing,.12f,.14f,.15f);
 drawRotX(vp,b.x-.16f,.40f,b.z,.14f,.64f,.16f,swing,.12f,.14f,.15f);drawRotX(vp,b.x+.16f,.40f,b.z,.14f,.64f,.16f,-swing,.12f,.14f,.15f);
 drawRotY(vp,b.x-.34f,1.0f,b.z,.13f,.52f,.14f,facing,.25f,.28f,.29f);drawRotY(vp,b.x+.34f,1.0f,b.z,.13f,.52f,.14f,facing,.25f,.28f,.29f);drawSphere(vp,b.x-.34f,.73f,b.z,.10f,.12f,.10f,.17f,.18f,.18f);drawSphere(vp,b.x+.34f,.73f,b.z,.10f,.12f,.10f,.17f,.18f,.18f);
 }
 // Camera-space weapon: stable screen placement, separate from world geometry.
 float weaponBob=sinf(bob*2.0f)*.018f;float weaponDrop=reloadTimer>0?.19f:0.f;float wx=.39f,wy=-.34f+weaponBob-weaponDrop,wz=-.78f;
 draw(proj,wx,wy,wz,.17f,.15f,.60f,.055f,.065f,.068f); // receiver
 draw(proj,wx,wy+.12f,wz-.20f,.075f,.10f,.32f,.10f,.12f,.13f); // upper receiver
 draw(proj,wx,wy+.20f,wz-.12f,.045f,.035f,.19f,.17f,.18f,.18f); // rail
 draw(proj,wx,wy+.015f,wz-.53f,.055f,.055f,.46f,.075f,.085f,.09f); // barrel
 draw(proj,wx,wy-.17f,wz+.10f,.095f,.23f,.13f,.12f,.13f,.14f); // magazine
 draw(proj,wx-.01f,wy-.10f,wz-.02f,.08f,.18f,.13f,.20f,.16f,.11f); // grip
 draw(proj,wx-.20f,wy-.22f,wz+.06f,.19f,.10f,.23f,.27f,.20f,.14f); // support hand silhouette
 draw(proj,wx+.04f,wy-.28f,wz+.18f,.16f,.10f,.20f,.23f,.18f,.13f);
 if(flashTimer>0){draw(proj,wx,wy+.02f,wz-.79f,.13f,.13f,.18f,1.f,.62f,.16f);}

}

static JNINativeMethod methods[]={
 {const_cast<char*>("nativeInit"),const_cast<char*>("()V"),(void*)nativeInitImpl},
 {const_cast<char*>("nativeResize"),const_cast<char*>("(II)V"),(void*)nativeResizeImpl},
 {const_cast<char*>("nativeRender"),const_cast<char*>("()V"),(void*)nativeRenderImpl},
 {const_cast<char*>("nativeInput"),const_cast<char*>("(FFFFZZZ)V"),(void*)nativeInputImpl},
 {const_cast<char*>("nativeReset"),const_cast<char*>("()V"),(void*)nativeResetImpl},
 {const_cast<char*>("nativeSetMap"),const_cast<char*>("(I)V"),(void*)nativeSetMapImpl},
 {const_cast<char*>("nativeReload"),const_cast<char*>("()V"),(void*)nativeReloadImpl},
 {const_cast<char*>("nativeWeapon"),const_cast<char*>("(I)V"),(void*)nativeWeaponImpl},
 {const_cast<char*>("nativeGetKills"),const_cast<char*>("()I"),(void*)nativeGetKillsImpl},
 {const_cast<char*>("nativeGetHealth"),const_cast<char*>("()I"),(void*)nativeGetHealthImpl},
 {const_cast<char*>("nativeGetAmmo"),const_cast<char*>("()I"),(void*)nativeGetAmmoImpl},
 {const_cast<char*>("nativeGetReserve"),const_cast<char*>("()I"),(void*)nativeGetReserveImpl},
 {const_cast<char*>("nativeGetWeapon"),const_cast<char*>("()I"),(void*)nativeGetWeaponImpl}
};
extern "C" JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm,void*){
 JNIEnv* env=nullptr;if(vm->GetEnv(reinterpret_cast<void**>(&env),JNI_VERSION_1_6)!=JNI_OK)return JNI_ERR;
 jclass cls=env->FindClass("com/zerotactics/ZeroRenderer");if(!cls){LOGE("JNI class ZeroRenderer not found");return JNI_ERR;}
 if(env->RegisterNatives(cls,methods,sizeof(methods)/sizeof(methods[0]))<0){LOGE("RegisterNatives failed for ZeroRenderer");return JNI_ERR;}
 return JNI_VERSION_1_6;
}
