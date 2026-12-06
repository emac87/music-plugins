// Built-in visuals. Each body fills `col` from uv (0..1, y down) and p (centred, aspect-corrected, y down).
export const PRELUDE = `precision highp float;
varying vec2 v_uv;
uniform float t,bass,mid,treb,level,beat,react,scale,aspect;
uniform vec3 c1,c2,eye;
uniform sampler2D spec;
float hash(vec2 p){return fract(sin(dot(p,vec2(127.1,311.7)))*43758.5453);}
float noise(vec2 p){vec2 i=floor(p),f=fract(p);f=f*f*(3.-2.*f);
 return mix(mix(hash(i),hash(i+vec2(1.,0.)),f.x),mix(hash(i+vec2(0.,1.)),hash(i+vec2(1.,1.)),f.x),f.y);}
float fbm(vec2 p){float a=.5,s=0.;for(int i=0;i<5;i++){s+=a*noise(p);p*=2.03;a*=.5;}return s;}
// 3D helpers: turning, and where a ray meets a cube of half-size s (returns distance, or -1.; n = the side it hit)
mat3 turn(float a,float b){float ca=cos(a),sa=sin(a),cb=cos(b),sb=sin(b);return mat3(ca,0.,-sa,0.,1.,0.,sa,0.,ca)*mat3(1.,0.,0.,0.,cb,sb,0.,-sb,cb);}
float boxHit(vec3 o,vec3 d,float s,out vec3 n){d+=1e-5;vec3 a=(-s-o)/d,b=(s-o)/d,tn=min(a,b),tf=max(a,b);float t0=max(tn.x,max(tn.y,tn.z)),t1=min(tf.x,min(tf.y,tf.z));
 n=vec3(0.);if(t0>t1||t0<0.)return -1.;n=tn.x>tn.y&&tn.x>tn.z?vec3(-sign(d.x),0.,0.):(tn.y>tn.z?vec3(0.,-sign(d.y),0.):vec3(0.,0.,-sign(d.z)));return t0;}
vec3 cubeCol(vec3 hp,vec3 n,float s,mat3 R,vec3 a,vec3 b){vec3 q=abs(hp)/s;float e=max(min(q.x,q.y),max(min(q.y,q.z),min(q.x,q.z)));vec3 wn=n*R;
 float l=.25+.75*max(dot(wn,normalize(vec3(.4,.8,.6))),0.);return mix(mix(b,a,l),vec3(1.),smoothstep(.9,.97,e)*.8);}
vec3 hsv(float h,float s,float v){vec3 k=clamp(abs(fract(h+vec3(0.,2./3.,1./3.))*6.-3.)-1.,0.,1.);return v*mix(vec3(1.),k,s);}
`;
export const POSTLUDE = `
void main(){vec2 uv=v_uv;vec2 p=(uv-.5)*vec2(aspect,1.)*2.;vec3 col=vec3(0.);
BODY
gl_FragColor=vec4(clamp(col,0.,1.),1.);}`;

export const VIS = [
  { id: 'solid', name: 'Solid colour', group: 'Basics', c1: '#ffffff', c2: '#000000',
    body: `col=c1;` },
  { id: 'gradient', name: 'Gradient', group: 'Basics', c1: '#ff3d81', c2: '#1b2cff',
    body: `col=mix(c1,c2,clamp(uv.y+.15*sin(t+uv.x*3.*scale),0.,1.));` },
  { id: 'rainbow', name: 'Rainbow', group: 'Basics', c1: '#ffffff', c2: '#000000',
    body: `col=hsv(fract(uv.x*scale*.5+uv.y*.2+t*.1+react*bass*.25),1.,1.);` },
  { id: 'stripes', name: 'Stripes', group: 'Basics', c1: '#ffffff', c2: '#101018',
    body: `col=mix(c2,c1,smoothstep(.48,.52,abs(fract((uv.x*aspect+uv.y*.5)*4.*scale-t*.3)-.5)*2.));` },
  { id: 'plasma', name: 'Plasma', group: 'Basics', c1: '#ff3d81', c2: '#1b2cff',
    body: `float v=sin(p.x*4.*scale+t)+sin(p.y*5.*scale-t*1.3)+sin((p.x+p.y)*3.*scale+t*.7)+sin(length(p)*8.*scale-t*2.);
col=mix(c1,c2,.5+.5*sin(v*1.5+react*bass*3.));col+=.15*sin(v*3.+vec3(0.,2.,4.));` },
  { id: 'tunnel', name: 'Tunnel', group: 'Basics', c1: '#35e0ff', c2: '#12002b',
    body: `float r=length(p)+.001;float a=atan(p.y,p.x);
float k=step(.5,fract(.6*scale/r+t*.5))+step(.5,fract(a*4./3.14159+t*.1));
col=mix(c2,c1,mod(k,2.))*smoothstep(0.,.5,r)*(1.+react*bass);` },
  { id: 'stars', name: 'Starfield', group: 'Basics', c1: '#ffffff', c2: '#9ec9ff',
    body: `for(int i=0;i<3;i++){float fi=float(i);vec2 g=vec2(uv.x*aspect,uv.y)*scale*(9.+fi*7.)+vec2(t*.05*(fi+1.),fi*3.);
vec2 id=floor(g),f=fract(g)-.5;float h=hash(id+fi);
float s=smoothstep(.02+.07*h,0.,length(f-(vec2(hash(id+1.3),hash(id+2.7))-.5)*.6))*(.5+.5*sin(t*3.*h+h*40.));
col+=s*mix(c1,c2,h);}col*=1.+react*level;` },
  { id: 'bars', name: 'Spectrum bars', group: 'Music', c1: '#19ff8c', c2: '#ff2d55',
    body: `float n=floor(24.*scale);float bi=floor(uv.x*n);float v=texture2D(spec,vec2((bi+.5)/n*.8,.25)).r*(.3+react);
float hgt=1.-uv.y;float gap=step(.12,fract(uv.x*n))*step(.08,fract(hgt*24.));
col=mix(c1,c2,hgt)*step(hgt,v)*gap;` },
  { id: 'rings', name: 'Pulse rings', group: 'Music', c1: '#35e0ff', c2: '#05010f',
    body: `float r=length(p);float w=sin(r*14.*scale-t*4.-bass*react*6.);
col=mix(c2,c1,smoothstep(.6,1.,w))*(.5+.5*(1.-react)+level*react*1.5);
col+=c1*beat*react*smoothstep(.5,0.,r);` },
  { id: 'strobe', name: 'Beat flash', group: 'Music', c1: '#ffffff', c2: '#000000',
    body: `float k=mix(step(.5,fract(t*2.)),beat*beat,step(.01,react));col=mix(c2,c1,k);` },
  { id: 'scope', name: 'Waveform', group: 'Music', c1: '#19ff8c', c2: '#00140a',
    body: `float w=texture2D(spec,vec2(uv.x,.75)).r;float y=.5+(w-.5)*(.4+react*1.6);float d=abs(uv.y-y);
col=c2+c1*smoothstep(.015,0.,d)+c1*.004/(d+.002);` },
  { id: 'neoncity', name: 'Neon city', group: 'Music', c1: '#ff1ab3', c2: '#1ae6ff',
    body: `vec2 P=vec2(p.x,-p.y)*.5;float a=aspect,hz=-.08;
if(P.y>hz){float y=P.y-hz;col=mix(vec3(.55,.05,.45),vec3(.02,0.,.08),pow(clamp(y*1.3,0.,1.),.6));
 vec2 g=P*40.;vec2 id=floor(g);
 col+=step(.985,hash(id))*smoothstep(.3,0.,length(fract(g)-.5))*(.5+.5*sin(t*3.+hash(id)*30.))*smoothstep(.2,.6,y)*(.6+treb*react);
 float sr=min(.3,a*.34)+bass*react*.05;vec2 sp=P-vec2(0.,hz+.36);float d=length(sp);
 float cut=step(0.,sin(sp.y*90.+t*1.5)+sp.y*9.+.9);
 col=mix(col,mix(vec3(1.,.15,.55),vec3(1.,.9,.2),clamp(sp.y/sr*.5+.5,0.,1.)),smoothstep(sr,sr-.006,d)*cut);
 col+=c1*.3*smoothstep(sr+.35,sr,d)*(.5+beat*react*1.4);
 float n=floor(clamp(a*20.*scale,8.,60.));float bx=(P.x/a+.5)*n;float bi=floor(bx),fx=fract(bx);
 float sv=texture2D(spec,vec2(abs(bi-n*.5+.5)/(n*.5)*.85+.02,.25)).r*(.2+react*1.3);
 float h=.03+.1*hash(vec2(bi,1.7))+sv*.42;
 if(y<h&&fx>.06&&fx<.94){vec3 b=vec3(.03,.01,.07);vec2 w=vec2(fx*5.,y*60.);vec2 wid=floor(w);
  float lit=step(.55,hash(wid+bi*13.))*step(.25,fract(w.x))*step(.3,fract(w.y));
  b+=mix(c2,c1,hash(vec2(bi,2.)))*lit*(.25+.7*sv)*(.5+.5*sin(t*2.+hash(wid+bi)*40.));
  b+=mix(c2,c1,hash(vec2(bi,5.)))*smoothstep(.012,0.,h-y)*(.6+beat*react);col=b;}
}else{float y=hz-P.y;float z=.35/y;vec2 g=vec2(P.x*z*1.6,z*1.2+t*.9);vec2 f=abs(fract(g)-.5);
 float line=smoothstep(.03+.004*z,0.,min(f.x,f.y));
 col=vec3(.03,0.,.07)+mix(c1,c2,.5+.5*sin(g.y*.3))*line*(.7+bass*react*2.)*exp(-z*.12);
 col+=c1*.4*exp(-y*14.)*(.6+beat*react);}` },
  { id: 'snow', name: 'Falling snow', group: 'Christmas', c1: '#ffffff', c2: '#061633',
    body: `col=c2*(.5+.6*uv.y);
for(int i=0;i<5;i++){float fi=float(i);float sc=(5.+fi*4.)*scale;vec2 g=vec2(uv.x*aspect,uv.y)*sc;
g.y-=t*(.5+fi*.2);g.x+=sin(t*.5+g.y*.6+fi)*.3+fi*7.3;vec2 id=floor(g),f=fract(g)-.5;float h=hash(id+fi*13.);
float rad=.05+.11*h;col+=c1*smoothstep(rad,rad*.3,length(f-(vec2(hash(id+3.1),hash(id+7.7))-.5)*.5))*(.5+.5*h);}` },
  { id: 'lights', name: 'Twinkle lights', group: 'Christmas', c1: '#ffd27a', c2: '#02060a',
    body: `col=c2;vec2 g=vec2(uv.x*aspect*7.*scale,uv.y*4.*scale);g.y+=sin(g.x*3.14159)*.18;vec2 id=floor(g),f=fract(g)-.5;
float m=mod(id.x+id.y*2.,4.);vec3 pc=m<1.?vec3(1.,.1,.1):m<2.?vec3(.1,1.,.25):m<3.?c1:vec3(.2,.45,1.);
float tw=.55+.45*sin(t*2.+hash(id)*6.283)+react*beat*.6;float d=length(f*vec2(1.,1.3));
col+=pc*tw*(smoothstep(.2,.06,d)+.06/(d*d*14.+.4));
col+=vec3(.05,.2,.08)*smoothstep(.03,0.,abs(f.y+.32));` },
  { id: 'candy', name: 'Candy cane', group: 'Christmas', c1: '#e8112d', c2: '#ffffff',
    body: `float s=fract((uv.x*aspect+uv.y)*3.*scale-t*.2);col=mix(c2,c1,smoothstep(.0,.04,s)-smoothstep(.5,.54,s));
col*=.85+.15*sin(uv.y*3.14159);` },
  { id: 'flames', name: 'Flames', group: 'Halloween', c1: '#ffffff', c2: '#000000',
    body: `vec2 q=vec2(uv.x*aspect*3.*scale,(1.-uv.y)*2.5);float n=fbm(q*vec2(1.,1.4)-vec2(0.,t*1.6));
float f=clamp(n*1.7-(1.-uv.y)*(1.25-react*bass*.6)+.25,0.,1.);
col=c2+vec3(f*1.7,f*f*1.3,f*f*f*f*.9)*c1;` },
  { id: 'ghosts', name: 'Ghosts', group: 'Halloween', c1: '#eaf6ff', c2: '#140a26',
    body: `col=c2*(.5+.6*uv.y);
for(int i=0;i<5;i++){float fi=float(i);float dir=mod(fi,2.)<1.?1.:-1.;
float x=fract(hash(vec2(fi,3.))+t*.03*dir*(1.+fi*.2))*(2.*aspect+1.2)-aspect-.6;
float y=.4*sin(t*.5+fi*2.1)+(hash(vec2(fi,9.))-.5)*.5;
float sz=(.2+.1*hash(vec2(fi,5.)))*scale*(1.+react*bass*.3);vec2 q=(p-vec2(x,y))/sz;
float d=length(vec2(q.x,min(q.y,0.)))-1.;float bot=1.3+.18*sin(q.x*7.+t*4.+fi);
float body=smoothstep(.05,-.05,d)*smoothstep(bot+.05,bot-.05,q.y);
float eyes=smoothstep(.2,.14,length(vec2(abs(q.x)-.38,q.y+.15)*vec2(1.,.75)));
float mouth=smoothstep(.16,.1,length(vec2(q.x,q.y-.35)*vec2(1.,.6)));
col=mix(col,c1,body*.92);col=mix(col,vec3(0.),body*max(eyes,mouth));
col+=c1*.1/(1.+max(d,0.)*max(d,0.)*8.)*(1.-body)*step(q.y,bot);}` },
  { id: 'eyes', name: 'Spooky eyes', group: 'Halloween', c1: '#ffcf1a', c2: '#000000',
    body: `col=c2;vec2 g=vec2(uv.x*aspect,uv.y)*3.*scale;vec2 id=floor(g),f=fract(g)-.5;float h=hash(id);
f-=(vec2(hash(id+1.7),hash(id+4.1))-.5)*.4;float on=step(.4,h);
float blink=smoothstep(0.,.05,abs(fract(t*.2+h*5.)-.5)-.015);
float d=length(vec2((abs(f.x)-.13)/.09,f.y/(.06*blink+.003)));float e=smoothstep(1.,.75,d);
float pup=smoothstep(1.,.6,length(vec2((abs(f.x)-.13)/.02,f.y/.06)));
col+=on*e*c1*(1.-pup*.95)*(1.+react*beat);` },
  { id: 'lightning', name: 'Lightning', group: 'Halloween', c1: '#cfe0ff', c2: '#0a0a2a',
    body: `float seed=floor(t*3.);float I=max(step(.65,hash(vec2(seed,1.)))*(1.-fract(t*3.)),react*beat);
float x=(fbm(vec2(uv.y*4.*scale,seed*7.))-.5)*1.2+(hash(vec2(seed,4.))-.5)*aspect;
float d=abs(p.x-x);col=c2*(.3+I*.9)+c1*I*.012/(d+.004);` },
  { id: 'grid', name: 'Line grid', group: 'Basics', c1: '#ffffff', c2: '#000000',
    body: `vec2 g=abs(fract(vec2(uv.x*aspect,uv.y)*6.*scale+.5)-.5);col=mix(c2,c1,smoothstep(.03,.0,min(g.x,g.y)));` },
  // ---- 3D shapes (drawn in real 3D inside the surface) ----
  { id: 'cube3d', name: 'Spinning cube', group: '3D', c1: '#35e0ff', c2: '#2a1466',
    body: `vec3 ro=vec3(0.,0.,3.2),rd=normalize(vec3(p.x,-p.y,-2.4));mat3 R=turn(t*.6,t*.42);float s=.62*scale*(1.+.18*react*beat);vec3 n;
float d=boxHit(R*ro,R*rd,s,n);col=c2*.12*(1.-length(p)*.35);if(d>0.)col=cubeCol(R*ro+R*rd*d,n,s,R,c1,c2);` },
  { id: 'orbs3d', name: 'Floating orbs', group: '3D', c1: '#ff4fa0', c2: '#1b2cff',
    body: `vec3 ro=vec3(0.,0.,3.2),rd=normalize(vec3(p.x,-p.y,-2.4));float best=1e9;col=c2*.08;
for(int i=0;i<6;i++){float f=float(i);vec3 c=vec3(cos(t*.5+f*1.3)*1.1,sin(t*.7+f*2.1)*.7,sin(t*.4+f)*.8)*scale;float r=.26*scale*(1.+.3*react*bass);
 vec3 oc=ro-c;float b=dot(oc,rd),h=b*b-dot(oc,oc)+r*r;if(h>0.){float d=-b-sqrt(h);if(d>0.&&d<best){best=d;vec3 n=normalize(oc+rd*d);
 col=mix(c2,c1,f/5.)*(.2+.8*max(dot(n,normalize(vec3(.4,.8,.6))),0.))+.35*pow(max(dot(n,-rd),0.),14.);}}}` },
  // ---- depth illusions: drawn for one viewing spot, so a flat surface looks deep from there ----
  { id: 'room3d', name: 'Deep room (illusion)', group: '3D', depth: true, c1: '#35e0ff', c2: '#0b1030',
    body: `vec3 ro=vec3(eye.x*aspect,eye.y,eye.z),P=vec3(p.x,-p.y,0.),rd=normalize(P-ro)+1e-5;float D=2.*scale;
float tx=((rd.x>0.?aspect:-aspect)-P.x)/rd.x,ty=((rd.y>0.?1.:-1.)-P.y)/rd.y,tz=-D/rd.z,tm=min(tx,min(ty,tz));vec3 h=P+rd*tm;
vec2 g=tm==tz?h.xy:(tm==tx?h.yz:h.xz);vec2 q=abs(fract(g*2.+.5)-.5);float line=smoothstep(.05,0.,min(q.x,q.y));
col=(mix(c2,c1,line*(.7+react*beat))+c2*.2)*(1.-.72*clamp(-h.z/D,0.,1.));
vec3 bc=vec3(.35*aspect*sin(t*.7),.3*sin(t),-D*.5);float br=.28+.1*react*bass;vec3 oc=P-bc;float b=dot(oc,rd),hh=b*b-dot(oc,oc)+br*br;
if(hh>0.){float ts=-b-sqrt(hh);if(ts>0.&&ts<tm){vec3 n=normalize(oc+rd*ts);col=c1*(.2+.8*max(dot(n,normalize(vec3(.3,.8,.6))),0.))+.3*pow(max(dot(n,-rd),0.),12.);}}` },
  { id: 'tunnel3d', name: 'Deep tunnel (illusion)', group: '3D', depth: true, c1: '#ffd23f', c2: '#14002b',
    body: `vec3 ro=vec3(eye.x*aspect,eye.y,eye.z),P=vec3(p.x,-p.y,0.),rd=normalize(P-ro)+1e-5;
float tx=((rd.x>0.?aspect:-aspect)-P.x)/rd.x,ty=((rd.y>0.?1.:-1.)-P.y)/rd.y,tm=min(tx,ty);vec3 h=P+rd*tm;
float ring=smoothstep(.42,.5,abs(fract(h.z*.6*scale+t*.6)-.5)*2.);float along=tm==tx?h.y:h.x;float rib=smoothstep(.06,0.,abs(fract(along*2.+.5)-.5));
col=(mix(c2,c1,max(ring*(.6+react*beat),rib*.5))+c2*.15)*exp(h.z*.16);` },
  { id: 'pop3d', name: 'Floating cube (illusion)', group: '3D', depth: true, c1: '#19ff8c', c2: '#10263a',
    body: `vec3 ro=vec3(eye.x*aspect,eye.y,eye.z),P=vec3(p.x,-p.y,0.),rd=normalize(P-ro);vec3 C=vec3(0.,.08*sin(t),.5);mat3 R=turn(t*.5,t*.35);float s=.3*scale*(1.+.15*react*beat);vec3 n;
float d=boxHit(R*(ro-C),R*rd,s,n);vec3 L=normalize(vec3(.35,.9,.5));vec3 n2;float sh=boxHit(R*(P-C),R*L,s,n2);
vec2 q=abs(fract(P.xy*2.+.5)-.5);col=(c2*.6+c2*smoothstep(.04,0.,min(q.x,q.y)))*(sh>0.?.25:1.);
if(d>0.)col=cubeCol(R*(ro-C)+R*rd*d,n,s,R,c1,c2);` },
  // ---- Spells: looks rebuilt from the spell effects in Unitas Arcana (black hole, portal, beam, pulse, aura, explosion) ----
  { id: 'blackhole', name: 'Black hole', group: 'Spells', c1: '#ff9a3d', c2: '#7a2bff',
    body: `float r=length(p)+1e-4,a=atan(p.y,p.x),R=.3*scale*(1.+.12*react*bass);
vec2 lp=p*(1.+R*R*1.6/(r*r));float st=step(.992,hash(floor(lp*34.)))*smoothstep(R*1.2,R*2.4,r);
float sa=a+t*.7+2.4*R/r;float sw=fbm(vec2(cos(sa),sin(sa))*1.7+vec2(r*3.5-t*1.2,3.));float disk=exp(-pow((r-R*1.75)/(R*.75),2.));
float tilt=exp(-pow(p.y/(R*.22),2.))*smoothstep(R*3.4,R*1.1,abs(p.x))*smoothstep(R*.9,R*1.3,r);
col=vec3(st)*.8+mix(c2,c1,sw)*disk*(.5+1.3*sw)+c1*tilt*(.7+.6*sw)+vec3(1.,.95,.85)*smoothstep(.03*scale,0.,abs(r-R*1.07))*(1.+react*beat);
col*=smoothstep(R*.96,R*1.04,r);` },
  { id: 'portal', name: 'Portal (illusion)', group: 'Spells', depth: true, c1: '#35e0ff', c2: '#2a0a66',
    body: `float Rd=.82*scale;vec2 q=vec2(p.x,-p.y)/Rd;float r=length(q);vec3 cam=vec3(eye.x*aspect,eye.y,eye.z)/Rd;
if(r<=1.){vec3 P=vec3(q,0.),d=normalize(P-cam),dd=vec3(d.xy,d.z/1.8);float A=dot(dd,dd),B=dot(P,dd),C=dot(P,P)-1.;float tt=(-B+sqrt(max(B*B-A*C,0.)))/A;vec3 h=P+tt*dd;
 float dep=clamp(abs(h.z),0.,1.),ang=atan(h.y,h.x),df=pow(1.-dep,1.6);
 float rings=smoothstep(.82,1.,.5+.5*sin(dep*7.*6.2832-t*2.2));float streaks=pow(.5+.5*sin(ang*28.+dep*2.5*6.2832+t*.4),8.);
 col=c2*.35*df+c1*(pow(r,14.)*2.+pow(1.-dep,5.)*.9+(rings*.6+streaks*.45)*df*(.7+react*beat));}
else col=c1*exp(-(r-1.)*9.)*(1.+.5*react*bass);` },
  { id: 'beam', name: 'Energy beam', group: 'Spells', c1: '#7df9ff', c2: '#2b6bff',
    body: `float w=.07*scale*(1.+.8*react*bass);float wob=.05*(fbm(vec2(p.x*3.-t*5.,t))-.5);float d=abs(p.y+wob);
float n=fbm(vec2(p.x*4.-t*9.,p.y*22.));float n2=fbm(vec2(p.x*9.-t*14.,p.y*40.+3.));
col=c2*smoothstep(w*5.,0.,d)*(.4+1.2*n)+c1*smoothstep(w*2.2,0.,d)*(.6+n2)+vec3(1.)*smoothstep(w*.7,0.,d);
col+=c1*.5*pow(n2,3.)*smoothstep(w*9.,w*2.,d);` },
  { id: 'pulse', name: 'Pulse wave', group: 'Spells', c1: '#ff4fa0', c2: '#35e0ff',
    body: `float r=length(p),a=atan(p.y,p.x);col=vec3(0.);
for(int i=0;i<3;i++){float ph=fract(t*.45+float(i)/3.);float rr=ph*1.9*scale;float wv=.03+.05*ph;float n=fbm(vec2(a*3.+float(i)*7.,t))*.08*ph;
 float ring=smoothstep(wv,0.,abs(r-rr+n));col+=mix(c1,c2,ph)*ring*(1.-ph)*(1.4+react*beat*1.5)+mix(c1,c2,ph)*.25*smoothstep(rr,rr-.5,r)*smoothstep(rr-.6,rr,r)*(1.-ph);}
col+=c1*.6*exp(-r*r*30.)*(1.+react*bass*2.);` },
  { id: 'aura', name: 'Aura', group: 'Spells', c1: '#ffd23f', c2: '#ff3d1b',
    body: `vec2 q=vec2(p.x,p.y);float n=fbm(vec2(q.x*3.,q.y*2.2+t*2.2)),n2=fbm(vec2(q.x*7.+4.,q.y*5.+t*3.6));
float body=length(q*vec2(1.9/scale,.85/scale)+vec2(0.,-.05));float m=smoothstep(1.,.25,body+(n-.5)*.7);
float st=pow(.5+.5*sin(q.x*46.+n2*6.),10.)*smoothstep(.2,1.,m);
col=mix(c2,c1,clamp(n*1.4-.1,0.,1.))*m*(.8+react*level*1.4)+c1*st*.6+vec3(1.)*pow(m,6.)*.5;` },
  { id: 'explosion', name: 'Explosion', group: 'Spells', c1: '#ffb53d', c2: '#ff2a1b',
    body: `float r=length(p),a=atan(p.y,p.x);float ph=fract(t*.4);float seed=floor(t*.4);float rr=(.15+1.5*sqrt(ph))*scale;
float n=fbm(p*4.+vec2(seed*9.,t*.6));float fire=smoothstep(rr,rr-.55,r+(n-.5)*.5)*pow(1.-ph,1.3);
float sp=pow(.5+.5*sin(a*37.+hash(vec2(seed,2.))*6.),24.)*smoothstep(rr*1.25,rr*.7,r)*smoothstep(rr*.3,rr*.9,r)*(1.-ph);
float shock=smoothstep(.03,0.,abs(r-rr*1.15))*(1.-ph);
col=mix(c2,c1,clamp(fire*1.5+n*.4-.3,0.,1.))*fire*2.2+c1*sp*1.5+vec3(1.)*(shock*.7+exp(-r*r*8.)*smoothstep(.18,0.,ph)*2.5)+c2*.25*exp(-r*2.)*(1.-ph)*(1.+react*beat);` },
];
export const visById = Object.fromEntries(VIS.map(v => [v.id, v]));
