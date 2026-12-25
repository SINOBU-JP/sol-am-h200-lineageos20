// FM radio daemon for the SOL: drives the WCNSS tuner over rpmsg and streams
// the ADSP capture of the internal FM port. Text protocol on @solfm.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <cstdarg>
#include <atomic>
#include <dirent.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <string>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
#include <vector>
#include <sound/asound.h>
#include <android/log.h>
#define LOG(...) __android_log_print(ANDROID_LOG_INFO,"solfmd",__VA_ARGS__)
struct ept_info { char name[32]; uint32_t src, dst; };
#define CREATE_EPT _IOW(0xb5, 0x1, ept_info)
#define DESTROY_EPT _IO(0xb5, 0x2)
struct Sig { uint32_t khz; int rssi, stereo, sinr; bool ok; };
static int tfd=-1, ctl=-1; static uint32_t lo=87500, hi=108000, cur=87500; static Sig last;
static double now(){ timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec+t.tv_nsec/1e9; }
static void say(const char*f,...){ if(ctl<0)return; char b[256]; va_list a; va_start(a,f); int n=vsnprintf(b,sizeof b-1,f,a); va_end(a); b[n++]='\n'; send(ctl,b,n,MSG_NOSIGNAL); }

// ---- tuner
static int rd(int ms,uint8_t*b,int n){ pollfd p{tfd,POLLIN,0}; if(poll(&p,1,ms)<=0)return 0; return read(tfd,b,n); }
static void parse(const uint8_t*b,int n){ if(n>=14&&b[0]==1){ uint32_t f; memcpy(&f,b+3,4); last={f,(int8_t)b[8],b[9],(int8_t)b[12],true}; } }
static int cmd(int ogf,int ocf,std::vector<uint8_t> d,int ms=2000){ uint16_t op=(ogf<<10)|ocf; std::vector<uint8_t> p{(uint8_t)op,(uint8_t)(op>>8),(uint8_t)d.size()}; p.insert(p.end(),d.begin(),d.end());
  if(write(tfd,p.data(),p.size())<0)return -2;
  double e=now()+ms/1e3; uint8_t b[512]; while(now()<e){ int n=rd((e-now())*1000+1,b,sizeof b); if(n<0)return -3; if(!n)continue; parse(b,n);
    if(b[0]==0x0f&&n>=6&&b[3]==p[0]&&b[4]==p[1])return b[5]; if(b[0]==0x10&&n>=6&&b[4]==p[0]&&b[5]==p[1])return b[2]; } return -1; }
static bool tune(uint32_t k,int ms=700){ last.ok=false; if(tfd<0||cmd(0x15,1,{(uint8_t)k,(uint8_t)(k>>8),(uint8_t)(k>>16),0},ms)!=0)return false;
  double e=now()+ms/1e3; uint8_t b[512]; while(!last.ok&&now()<e){ int n=rd(5,b,sizeof b); if(n<0)return false; if(n>0)parse(b,n); } if(last.ok&&last.khz==k){cur=k;return true;} return false; }
static std::string find(const char*dir,const char*pre,bool ctrl){ std::string r; DIR*D=opendir(dir); if(!D)return r; while(dirent*e=readdir(D)){ if(strncmp(e->d_name,pre,strlen(pre)))continue; std::string p=std::string(dir)+"/"+e->d_name;
    if(ctrl){ char q[PATH_MAX]; if(realpath(p.c_str(),q)&&strstr(q,"a204000.remoteproc"))r=e->d_name; }
    else if(e->d_name[5]!='_'){ char s[64]={}; if(FILE*f=fopen((p+"/name").c_str(),"r")){ if(!fgets(s,63,f))s[0]=0; fclose(f);} if(!strncmp(s,"APPS_FM",7))r=e->d_name; } } closedir(D); return r.empty()?r:"/dev/"+r; }
static void off(){ if(tfd<0)return; cmd(0x13,2,{}); ioctl(tfd,DESTROY_EPT); close(tfd); tfd=-1; LOG("tuner off"); }
static bool on(uint32_t l,uint32_t h){ if(tfd>=0)return true; lo=l; hi=h; std::string c=find("/sys/class/rpmsg","rpmsg_ctrl",true); if(c.empty()){LOG("no wcnss control device");return false;}
  int f=open(c.c_str(),O_RDWR|O_CLOEXEC); if(f<0){LOG("open %s: %m",c.c_str());return false;} ept_info i{}; strcpy(i.name,"APPS_FM"); i.src=i.dst=0xffffffff; int r=ioctl(f,CREATE_EPT,&i); close(f); if(r){LOG("create endpoint: %m");return false;}
  for(int k=0;k<20&&tfd<0;k++){ usleep(50000); std::string d=find("/sys/class/rpmsg","rpmsg",false); if(!d.empty())tfd=open(d.c_str(),O_RDWR|O_CLOEXEC); } if(tfd<0){LOG("no APPS_FM device");return false;}
  int s=cmd(0x13,1,{},4000); if(s){LOG("enable failed %d",s); off(); return false;}
  std::vector<uint8_t> v{0,1,1,2}; for(uint32_t x:{lo,hi})for(int k=0;k<4;k++)v.push_back(x>>(8*k)); s=cmd(0x13,4,v); cmd(0x13,5,{0,0}); LOG("tuner on, conf %d",s); if(s){off();return false;} return true; }

// ---- capture, runs only while a client reads it
static void ctlset(const char*name,int val){ int f=open("/dev/snd/controlC0",O_RDWR|O_CLOEXEC); if(f<0)return; snd_ctl_elem_value v{}; v.id.iface=SNDRV_CTL_ELEM_IFACE_MIXER; strncpy((char*)v.id.name,name,43); v.value.integer.value[0]=val; if(ioctl(f,SNDRV_CTL_IOCTL_ELEM_WRITE,&v)<0)LOG("mixer %s: %m",name); close(f); }
static int pcmdev(){ FILE*f=fopen("/proc/asound/pcm","r"); if(!f)return -1; char l[256]; int c,d,r=-1; while(fgets(l,sizeof l,f))if(strstr(l,"MultiMedia5")&&sscanf(l,"%d-%d",&c,&d)==2)r=d; fclose(f); return r; }
static void ival(snd_pcm_hw_params&p,int k,unsigned v){ auto&i=p.intervals[k-SNDRV_PCM_HW_PARAM_FIRST_INTERVAL]; i.min=i.max=v; i.integer=1; }
static void mask(snd_pcm_hw_params&p,int k,unsigned v){ auto&m=p.masks[k-SNDRV_PCM_HW_PARAM_FIRST_MASK]; memset(m.bits,0,sizeof m.bits); m.bits[v>>5]=1u<<(v&31); }
static int pcmopen(){ int d=pcmdev(); if(d<0){LOG("no FM capture device");return -1;} char n[64]; snprintf(n,sizeof n,"/dev/snd/pcmC0D%dc",d); int f=open(n,O_RDWR|O_CLOEXEC); if(f<0){LOG("open %s: %m",n);return -1;}
  snd_pcm_hw_params p{}; for(auto&m:p.masks)memset(m.bits,0xff,sizeof m.bits); for(auto&i:p.intervals)i.max=UINT_MAX; p.rmask=~0u; p.info=~0u;
  mask(p,SNDRV_PCM_HW_PARAM_ACCESS,SNDRV_PCM_ACCESS_RW_INTERLEAVED); mask(p,SNDRV_PCM_HW_PARAM_FORMAT,SNDRV_PCM_FORMAT_S16_LE); mask(p,SNDRV_PCM_HW_PARAM_SUBFORMAT,0);
  ival(p,SNDRV_PCM_HW_PARAM_SAMPLE_BITS,16); ival(p,SNDRV_PCM_HW_PARAM_FRAME_BITS,32); ival(p,SNDRV_PCM_HW_PARAM_CHANNELS,2); ival(p,SNDRV_PCM_HW_PARAM_RATE,48000); ival(p,SNDRV_PCM_HW_PARAM_PERIOD_SIZE,1024); ival(p,SNDRV_PCM_HW_PARAM_PERIODS,4);
  if(ioctl(f,SNDRV_PCM_IOCTL_HW_PARAMS,&p)<0){LOG("hw params: %m");close(f);return -1;}
  snd_pcm_sw_params s{}; s.period_step=1; s.avail_min=1024; s.start_threshold=1; s.stop_threshold=4096; s.boundary=4096; while(s.boundary*2<=(unsigned long)INT_MAX-4096)s.boundary*=2;
  if(ioctl(f,SNDRV_PCM_IOCTL_SW_PARAMS,&s)<0||ioctl(f,SNDRV_PCM_IOCTL_PREPARE)<0||ioctl(f,SNDRV_PCM_IOCTL_START)<0){LOG("prepare: %m");close(f);return -1;} return f; }
static std::atomic<bool> streaming{false};
static void*stream(void*a){ int c=(int)(intptr_t)a; ctlset("MultiMedia5 Mixer INT_FM_TX",1); int f=pcmopen(); LOG("audio %s",f<0?"failed":"started"); static int16_t b[1024*2]; long tot=0; int xr=0;
  while(f>=0){ snd_xferi x{}; x.buf=b; x.frames=1024; if(ioctl(f,SNDRV_PCM_IOCTL_READI_FRAMES,&x)<0){ if(errno==EINTR)continue; if(errno==EPIPE&&++xr<100000){ if(ioctl(f,SNDRV_PCM_IOCTL_PREPARE)<0||ioctl(f,SNDRV_PCM_IOCTL_START)<0)break; continue; } LOG("read: %m"); break; }
    size_t n=x.result*4,o=0; bool gone=false; while(o<n){ ssize_t w=send(c,(char*)b+o,n-o,MSG_NOSIGNAL); if(w<=0){gone=true;break;} o+=w; } if(gone)break; tot+=x.result; }
  if(f>=0)close(f); ctlset("MultiMedia5 Mixer INT_FM_TX",0); close(c); LOG("audio stopped, %.1f s, %d overruns",tot/48000.0,xr); streaming=false; return nullptr; }

// ---- search
static bool cancelled(std::string&in){ pollfd p{ctl,POLLIN,0}; if(poll(&p,1,0)>0){ char b[256]; ssize_t n=recv(ctl,b,sizeof b,MSG_DONTWAIT); if(n<=0)return true; in.append(b,n); } size_t k=in.find("CANCEL\n"); if(k!=std::string::npos){ in.erase(k,7); return true; } return false; }
// 96.0 MHz is a harmonic of the 19.2 MHz crystal, it is there without an antenna too
static bool good(const Sig&s){ return s.ok&&s.sinr>=11&&s.rssi>=-100&&(s.khz<95900||s.khz>96100); }
// Korean stations sit on odd 100 kHz steps, prefer those when two neighbours look alike
static int score(const Sig&s){ return s.sinr+((s.khz/100)&1?4:0); }
static bool better(const Sig&a,const Sig&b){ return score(a)!=score(b)?score(a)>score(b):a.rssi>b.rssi; }
static Sig probe1(uint32_t k){ if(k<lo||k>hi||!tune(k))return {k,-128,0,-128,false}; return last; }
// the reading right after a tune jumps around, look again when it is not clear
static Sig probe(uint32_t k){ Sig a=probe1(k); for(int i=0;i<2&&(!a.ok||(a.rssi>=-102&&a.sinr<16));i++){ usleep(30000); Sig b=probe1(k); if(b.ok&&(!a.ok||b.sinr>a.sinr))a=b; } return a; }
static void seek(bool up,std::string&in){ uint32_t start=cur; Sig c{},n; uint32_t span=hi-lo+100, k=start; bool have=false;
  for(uint32_t i=1;i<=span/100;i++){ if(cancelled(in)){ tune(start); say("E cancel"); return; } k=up?(k+100>hi?lo:k+100):(k<lo+100?hi:k-100); if(k==start)break; n=probe(k);
    if(have&&!better(n,c)){ tune(c.khz); say("E seek %u",c.khz); return; }
    // skip the skirt of the station we came from
    have=good(n)&&i>1; c=n; }
  tune(start); say("E seek %u",start); }
static void scan(std::string&in){ uint32_t start=cur; std::vector<Sig> v; for(uint32_t k=lo;k<=hi;k+=100){ if(cancelled(in)){ tune(start); say("E cancel"); return; } v.push_back(probe(k)); if(getenv("SOLFMD_DUMP"))LOG("ch %u ok%d rssi %d sinr %d st %d",k,v.back().ok,v.back().rssi,v.back().sinr,v.back().stereo); }
  std::vector<uint32_t> r; for(size_t i=0;i<v.size();i++){ if(!good(v[i]))continue; if(i&&better(v[i-1],v[i]))continue; if(i+1<v.size()&&!better(v[i],v[i+1]))continue; if(r.size()<90)r.push_back(v[i].khz); }
  LOG("scan found %zu stations",r.size()); if(r.empty()){ tune(start); say("E seek %u",start); return; }
  for(size_t i=0;i+1<r.size();i++)say("E tune %u",r[i]); tune(r.back()); say("E seek %u",r.back()); }

static void handle(const std::string&l,std::string&in){ unsigned a=0,b=0; if(sscanf(l.c_str(),"ON %u %u",&a,&b)==2)say(on(a,b)?"R ok":"R err"); else if(l=="OFF"){off();say("R ok");}
  else if(sscanf(l.c_str(),"TUNE %u",&a)==1){ bool ok=a>=lo&&a<=hi&&tune(a,2000); say(ok?"R ok":"R err"); if(ok)say("E tune %u",a); }
  else if(sscanf(l.c_str(),"SEEK %u",&a)==1){ say(tfd<0?"R err":"R ok"); if(tfd>=0)seek(a,in); } else if(l=="SCAN"){ say(tfd<0?"R err":"R ok"); if(tfd>=0)scan(in); }
  else if(l=="SIG")say("R %u %d %d %d",last.khz,last.rssi,last.sinr,last.stereo); else if(l!="CANCEL")say("R err"); }
int main(){ signal(SIGPIPE,SIG_IGN); int s=socket(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0); sockaddr_un a{}; a.sun_family=AF_UNIX; strcpy(a.sun_path+1,"solfm"); if(bind(s,(sockaddr*)&a,offsetof(sockaddr_un,sun_path)+6)||listen(s,4)){LOG("socket: %m");return 1;} LOG("ready");
  std::string in; for(;;){ pollfd p[3]={{s,POLLIN,0},{ctl,POLLIN,0},{tfd,POLLIN,0}}; if(poll(p,3,-1)<0)continue;
    if(p[2].revents){ uint8_t b[512]; int n=read(tfd,b,sizeof b); if(n>0)parse(b,n); else { LOG("tuner device went away"); close(tfd); tfd=-1; } }
    if(p[1].revents){ char b[256]; ssize_t n=recv(ctl,b,sizeof b,0); if(n<=0){ close(ctl); ctl=-1; in.clear(); off(); } else in.append(b,n); }
    size_t k; while(ctl>=0&&(k=in.find('\n'))!=std::string::npos){ std::string l=in.substr(0,k); in.erase(0,k+1); handle(l,in); }
    if(p[0].revents){ int c=accept4(s,0,0,SOCK_CLOEXEC); if(c<0)continue; timeval t{2,0}; setsockopt(c,SOL_SOCKET,SO_RCVTIMEO,&t,sizeof t); setsockopt(c,SOL_SOCKET,SO_SNDTIMEO,&t,sizeof t); char h[4]; if(recv(c,h,4,MSG_WAITALL)!=4){close(c);continue;}
      if(!memcmp(h,"PCM\n",4)){ bool e=false; for(int i=0;i<30&&streaming;i++)usleep(50000); if(!streaming.compare_exchange_strong(e,true)){close(c);continue;} int z=32768; setsockopt(c,SOL_SOCKET,SO_SNDBUF,&z,sizeof z); pthread_t t; pthread_create(&t,0,stream,(void*)(intptr_t)c); pthread_detach(t); }
      else if(!memcmp(h,"CTL\n",4)){ if(ctl>=0){close(ctl);off();} ctl=c; in.clear(); say("R ok"); } else close(c); } } }
