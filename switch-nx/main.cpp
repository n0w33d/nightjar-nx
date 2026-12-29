#define SDL_MAIN_HANDLED
#include "nj_gen.h"
#include "rubylight_pair.hpp"
#include <pu/Plutonium>
#include <signal.h>
#include <opus/opus.h>
extern "C"{
#include <Limelight.h>
#include <libavcodec/avcodec.h>
#include <libavutil/hwcontext.h>
#include <libavutil/pixfmt.h>
int sigaction(int s,const struct sigaction* a,struct sigaction* o){(void)s;(void)a;(void)o;return 0;}
}
#include <sys/stat.h>
#include <dirent.h>
#include <time.h>
#include <atomic>
#include <mutex>
#include <algorithm>
using namespace pu::ui; using namespace pu::ui::elm;

enum { C_SLOTS=4, C_HL=64, C_ML=32, C_PL=128, C_OP=2880, C_HB=112 };

static Color njClr(const std::string& s){const char* v=s.c_str();while(*v=='#'||*v==' ')v++;unsigned long h=strtoul(v,0,16);return s.size()>=9?Color((u8)(h>>24),(u8)(h>>16),(u8)(h>>8),(u8)h):Color((u8)(h>>16),(u8)(h>>8),(u8)h,255);}

struct uT{
  std::string nm="Nightjar Official",bg="#0b0c10ff",cd="#131620f5",fc="#22293eff",ac=NJ_HEX,tx="#f4f5f8ff";
  static std::string jv(const std::string& j,const char* k,const std::string& d){auto p=j.find(std::string("\"")+k+"\"");if(p==std::string::npos)return d;auto q1=j.find('"',p+strlen(k)+2);if(q1==std::string::npos)return d;auto q2=j.find('"',q1+1);return q2!=std::string::npos?j.substr(q1+1,q2-q1-1):d;}
  void ld(const char* p){FILE* f=fopen(p,"r");if(!f)return;enum{JB=1024};char b[JB]={0};fread(b,1,JB-1,f);fclose(f);std::string s(b);nm=jv(s,"name",nm);bg=jv(s,"bg",bg);cd=jv(s,"card",cd);fc=jv(s,"focus",fc);ac=jv(s,"accent",ac);tx=jv(s,"text",tx);}
} static g_t;

struct Cfg{
  u32 magic=0x4E4A3035; int slot=0,pr=0,res=0,fps=1,cod=1,br=20;
  bool abr=true,flt=true,gyr=true,rmb=true,tch=true,swp=false,vdisp=true,hud=false;
  char hosts[C_SLOTS][C_HL]={"192.168.1.100","100.64.0.1","",""}, mac[C_ML]="", tp[C_PL]="romfs:/themes/nightjar_official.json";
  char* curH(){ return *(hosts + (slot & 3)); }
  void setP(int p,bool m){pr=p;res=(p==3)?1:0;fps=1;cod=1;br=(p==0)?(m?35:25):(p==1?20:(p==2?18:(p==3?(m?55:38):10)));flt=(p!=4);sv();}
  void ld(){if(FILE* f=fopen("sdmc:/switch/nightjar/pu_cfg.bin","rb")){Cfg t{};if(fread(&t,sizeof(t),1,f)==1&&t.magic==0x4E4A3035){*this=t;for(int i=0;i<C_SLOTS;i++)*(*(hosts+i)+C_HL-1)=0;*(mac+C_ML-1)=0;*(tp+C_PL-1)=0;}fclose(f);}}
  void sv(){mkdir("sdmc:/switch",0777);mkdir("sdmc:/switch/nightjar",0777);if(FILE* f=fopen("sdmc:/switch/nightjar/pu_cfg.bin","wb")){fwrite(this,sizeof(*this),1,f);fclose(f);}}
} static g_c;

static bool g_mrk=false; static HidVibrationDeviceHandle g_vib_h, g_vib_p; static PadState g_upad;
static std::atomic<bool> g_st{false}; static std::atomic<float> g_ms{1.5f}; static std::atomic<u32> g_idr{0}; static std::mutex g_mx;
static std::vector<uint8_t> g_yp,g_up,g_vp,s_pbuf; static int g_vw=1280,g_vh=720,g_ys=1280,g_us=640,g_vs=640,g_ach=2,g_live_br=20; static bool g_vd=false,g_nv12=true;
static std::string g_msg="Ready — D-Pad/Stick + [A] Select, [L/R] Switch Views";
static std::vector<std::pair<std::string,std::string>> g_ap={{"Desktop / Full Screen","0"}}; static std::vector<std::string> g_ths;
static AVCodecContext* s_vc=0; static AVBufferRef* s_hw=0; static AVFrame *s_f1=0,*s_f2=0; static AVPacket* s_pk=0; static OpusDecoder* s_op=0; static SDL_AudioDeviceID s_ad=0;

static int vs(int vf,int w,int h,int,void*,int){std::lock_guard<std::mutex> lk(g_mx);g_vw=w;g_vh=h;bool hv=(vf&256)!=0;const AVCodec* d=avcodec_find_decoder_by_name(hv?"hevc_nvtegra":"h264_nvtegra");if(!d)d=avcodec_find_decoder_by_name(hv?"hevc_nvdec":"h264_nvdec");if(!d)d=avcodec_find_decoder(hv?AV_CODEC_ID_HEVC:AV_CODEC_ID_H264);if(!d)return -1;s_vc=avcodec_alloc_context3(d);s_vc->width=w;s_vc->height=h;s_vc->flags|=AV_CODEC_FLAG_LOW_DELAY;AVHWDeviceType ht=av_hwdevice_find_type_by_name("nvtegra");if(ht!=AV_HWDEVICE_TYPE_NONE&&!av_hwdevice_ctx_create(&s_hw,ht,0,0,0))s_vc->hw_device_ctx=av_buffer_ref(s_hw);if(avcodec_open2(s_vc,d,0)<0)return -2;s_f1=av_frame_alloc();s_f2=av_frame_alloc();s_pk=av_packet_alloc();return 0;}
static void vc(void){std::lock_guard<std::mutex> lk(g_mx);if(s_pk)av_packet_free(&s_pk);if(s_f1)av_frame_free(&s_f1);if(s_f2)av_frame_free(&s_f2);if(s_vc)avcodec_free_context(&s_vc);if(s_hw)av_buffer_unref(&s_hw);}
static int vu(PDECODE_UNIT du){std::lock_guard<std::mutex> lk(g_mx);if(!s_vc)return DR_OK;u64 t0=armGetSystemTick();size_t nd=(size_t)du->fullLength+AV_INPUT_BUFFER_PADDING_SIZE;if(s_pbuf.size()<nd)s_pbuf.resize(nd);size_t o=0;for(PLENTRY e=du->bufferList;e;e=e->next){memcpy(s_pbuf.data()+o,e->data,e->length);o+=e->length;}memset(s_pbuf.data()+o,0,AV_INPUT_BUFFER_PADDING_SIZE);s_pk->data=s_pbuf.data();s_pk->size=(int)o;int rc=avcodec_send_packet(s_vc,s_pk);if(rc<0&&g_c.abr){g_idr++;return DR_NEED_IDR;}while(avcodec_receive_frame(s_vc,s_f1)==0){AVFrame* sr=(s_f1->hw_frames_ctx&&!av_hwframe_transfer_data(s_f2,s_f1,0))?s_f2:s_f1;if(sr->format==AV_PIX_FMT_NV12&&*sr->data&&*(sr->data+1)){g_nv12=true;g_ys=*sr->linesize;g_us=*(sr->linesize+1);g_yp.assign(*sr->data,*sr->data+(size_t)g_ys*sr->height);g_up.assign(*(sr->data+1),*(sr->data+1)+(size_t)g_us*(sr->height/2));g_vd=true;}else if(*sr->data&&*(sr->data+1)&&*(sr->data+2)){g_nv12=false;g_ys=*sr->linesize;g_us=*(sr->linesize+1);g_vs=*(sr->linesize+2);g_yp.assign(*sr->data,*sr->data+(size_t)g_ys*sr->height);g_up.assign(*(sr->data+1),*(sr->data+1)+(size_t)g_us*(sr->height/2));g_vp.assign(*(sr->data+2),*(sr->data+2)+(size_t)g_vs*(sr->height/2));g_vd=true;}float ms=(float)armTicksToNs(armGetSystemTick()-t0)/1e6f;g_ms.store(ms);if(g_c.abr&&ms>15.5f){g_idr++;LiRequestIdrFrame();}}return DR_OK;}
static int ai(int,const POPUS_MULTISTREAM_CONFIGURATION op,void*,int){int e=0;g_ach=op->channelCount>0?op->channelCount:2;s_op=opus_decoder_create(op->sampleRate,g_ach,&e);SDL_AudioSpec w{},h{};w.freq=op->sampleRate;w.format=AUDIO_S16SYS;w.channels=(Uint8)g_ach;w.samples=480;s_ad=SDL_OpenAudioDevice(0,0,&w,&h,0);if(s_ad)SDL_PauseAudioDevice(s_ad,0);return 0;}
static void ac(void){if(s_ad){SDL_CloseAudioDevice(s_ad);s_ad=0;}if(s_op){opus_decoder_destroy(s_op);s_op=0;}}
static void ad(char* d,int n){if(!s_op||!s_ad)return;if(SDL_GetQueuedAudioSize(s_ad)>19200)SDL_ClearQueuedAudio(s_ad);opus_int16 p[C_OP];int s=opus_decode(s_op,(const unsigned char*)d,n,p,C_OP/g_ach,0);if(s>0)SDL_QueueAudio(s_ad,p,(Uint32)(s*g_ach*2));}
static void cb_rmb(unsigned short,unsigned short lf,unsigned short hf){if(!g_c.rmb)return;HidVibrationValue v{};v.amp_low=(float)lf/65535.f;v.freq_low=160.f;v.amp_high=(float)hf/65535.f;v.freq_high=320.f;hidSendVibrationValues(&g_vib_h,&v,1);hidSendVibrationValues(&g_vib_p,&v,1);}
static void ct(int){g_st.store(false);g_msg="Stream detached (game still resumable on Rubylight host).";}
static size_t wf(void* p,size_t s,size_t n,void* u){return fwrite(p,s,n,(FILE*)u);}
static void cpf(const char* a,const char* b){FILE *i=fopen(a,"rb"),*o=fopen(b,"wb");if(i&&o){enum{CB=1024};char bf[CB];size_t r;while((r=fread(bf,1,CB,i))>0)fwrite(bf,1,r,o);}if(i)fclose(i);if(o)fclose(o);}

static void wol(){unsigned int m0,m1,m2,m3,m4,m5;if(sscanf(g_c.mac,"%02x:%02x:%02x:%02x:%02x:%02x",&m0,&m1,&m2,&m3,&m4,&m5)!=6){g_msg="Set AA:BB:CC:DD:EE:FF MAC first.";return;}uint8_t pk[NJ_B102];memset(pk,255,6);uint8_t mc[]={(uint8_t)m0,(uint8_t)m1,(uint8_t)m2,(uint8_t)m3,(uint8_t)m4,(uint8_t)m5};for(int i=0;i<16;i++)memcpy(pk+6+i*6,mc,6);int s=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);if(s>=0){int br=1;setsockopt(s,SOL_SOCKET,SO_BROADCAST,&br,sizeof(br));sockaddr_in sa{};sa.sin_family=AF_INET;sa.sin_port=htons(9);sa.sin_addr.s_addr=INADDR_BROADCAST;sendto(s,pk,NJ_B102,0,(sockaddr*)&sa,sizeof(sa));close(s);g_msg=std::string("Sent Wake-on-LAN to ")+g_c.mac;}}
static std::string hg(const std::string& p){return nj_http(std::string("https://")+g_c.curH()+":47984"+p, 6, true);}
static void apps(){std::string x=hg("/applist?uniqueid=0123456789ABCDEF");if(x.find("<App>")==std::string::npos){g_msg=std::string("Host ")+g_c.curH()+" unpaired/offline — pair in PCs & Pairing!";return;}g_ap.clear();size_t p=0;while((p=x.find("<App>",p))!=std::string::npos){size_t e=x.find("</App>",p);if(e==std::string::npos)break;std::string b=x.substr(p,e-p),t=nj_xml_tag(b,"AppTitle"),id=nj_xml_tag(b,"ID");if(!t.empty()&&!id.empty())g_ap.push_back({t,id});p=e+6;}g_msg="Loaded "+std::to_string(g_ap.size())+" Rubylight/PC apps from "+g_c.curH();}

static void stream(const std::string& id){
  int w=g_c.res?1920:1280,h=g_c.res?1080:720,f=g_c.fps?60:30; g_live_br=g_c.br;
  bool rem=nj_is_remote_ip(g_c.curH());
  uint8_t rk[NJ_B16]={0}; csrngGetRandomBytes(rk,NJ_B16); std::string rkh=nj_hex_enc(rk,NJ_B16);
  std::string vd=g_c.vdisp?"&virtualDisplay=1&clientRefreshRateX100=6000":"";
  std::string q="&additionalStates=1&sops=1"+vd+"&rikey="+rkh+"&rikeyid=1";
  std::string x=hg("/launch?uniqueid=0123456789ABCDEF&appid="+id+"&mode="+std::to_string(w)+"x"+std::to_string(h)+"x"+std::to_string(f)+q);
  if(x.find("sessionUrl0")==std::string::npos&&x.find("gamesession")==std::string::npos) x=hg("/resume?uniqueid=0123456789ABCDEF"+q);
  std::string rt=nj_xml_tag(x,"sessionUrl0");
  SERVER_INFORMATION si;LiInitializeServerInformation(&si);si.address=g_c.curH();if(!rt.empty())si.rtspSessionUrl=rt.c_str();
  STREAM_CONFIGURATION sc;LiInitializeStreamConfiguration(&sc);sc.width=w;sc.height=h;sc.fps=f;sc.bitrate=g_live_br*1000;
  sc.packetSize=rem?1024:1392; sc.streamingRemotely=rem?STREAM_CFG_REMOTE:STREAM_CFG_LOCAL; sc.audioConfiguration=AUDIO_CONFIGURATION_STEREO;
#if NJ_SVF
  sc.supportedVideoFormats=g_c.cod?256:1;
#else
  sc.supportsHevc=g_c.cod?1:0;
#endif
  memcpy(sc.remoteInputAesKey,rk,NJ_B16); *(sc.remoteInputAesIv+3)=1;
  DECODER_RENDERER_CALLBACKS v;LiInitializeVideoCallbacks(&v);v.setup=vs;v.cleanup=vc;v.submitDecodeUnit=vu;v.capabilities=CAPABILITY_DIRECT_SUBMIT;
  AUDIO_RENDERER_CALLBACKS a;LiInitializeAudioCallbacks(&a);a.init=ai;a.cleanup=ac;a.decodeAndPlaySample=ad;a.capabilities=CAPABILITY_DIRECT_SUBMIT;
  CONNECTION_LISTENER_CALLBACKS l;LiInitializeConnectionCallbacks(&l);l.connectionTerminated=ct;l.rumble=cb_rmb;
  if(LiStartConnection(&si,&sc,&l,&v,&a,0,0,0,0)!=0){g_msg="Stream handshake failed — ensure Rubylight PC is paired & awake";return;}
  g_st.store(true);SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY,g_c.flt?"linear":"nearest");SDL_Renderer* sr=render::GetMainRenderer();SDL_Texture* vt=0;int tw=0,th=0,lx=-1,ly=-1;bool tnv=true;
  PadState mpads[C_SLOTS]; const HidNpadIdType pids[]={HidNpadIdType_No1,HidNpadIdType_No2,HidNpadIdType_No3,HidNpadIdType_No4};
  for(int i=0;i<C_SLOTS;i++){ if(i==0)padInitializeBoth(mpads,HidNpadIdType_No1,HidNpadIdType_Handheld); else padInitialize(mpads+i,*(pids+i)); }
  HidSixAxisSensorHandle gh,gp;hidGetSixAxisSensorHandles(&gh,1,HidNpadIdType_Handheld,HidNpadStyleTag_NpadHandheld);hidGetSixAxisSensorHandles(&gp,1,HidNpadIdType_No1,HidNpadStyleTag_NpadFullKey);
  hidStartSixAxisSensor(gh);hidStartSixAxisSensor(gp);
  while(appletMainLoop()&&g_st.load()){
    short mask=1; for(int p=0;p<C_SLOTS;p++){ padUpdate(mpads+p); if(padIsConnected(mpads+p))mask|=(short)(1<<p); }
    for(int p=0;p<C_SLOTS;p++){
      if(p>0&&!padIsConnected(mpads+p))continue;
      u64 kh=padGetButtons(mpads+p), kd=padGetButtonsDown(mpads+p); HidAnalogStickState ls=padGetStickPos(mpads+p,0),rs=padGetStickPos(mpads+p,1);
      if(p==0){
        if((kh&HidNpadButton_Minus)&&(kh&HidNpadButton_Plus)){g_st.store(false);break;}
        if((kh&HidNpadButton_Minus)&&(kd&HidNpadButton_Y)) g_c.hud=!g_c.hud;
        if((kh&HidNpadButton_Minus)&&(kd&HidNpadButton_X)){ LiRequestIdrFrame(); g_live_br=std::max(5,(g_live_br*80)/100); nj_rubylight_set_bitrate(g_c.curH(),g_live_br*1000); }
      }
      short b=0; if((kh&HidNpadButton_Minus)&&(kh&HidNpadButton_A)) b|=SPECIAL_FLAG;
      else{ if(kh&(g_c.swp?HidNpadButton_B:HidNpadButton_A))b|=A_FLAG; if(kh&HidNpadButton_Minus)b|=BACK_FLAG; }
      if(kh&(g_c.swp?HidNpadButton_A:HidNpadButton_B))b|=B_FLAG;if(kh&(g_c.swp?HidNpadButton_Y:HidNpadButton_X))b|=X_FLAG;if(kh&(g_c.swp?HidNpadButton_X:HidNpadButton_Y))b|=Y_FLAG;
      if(kh&HidNpadButton_Up)b|=UP_FLAG;if(kh&HidNpadButton_Down)b|=DOWN_FLAG;if(kh&HidNpadButton_Left)b|=LEFT_FLAG;if(kh&HidNpadButton_Right)b|=RIGHT_FLAG;
      if(kh&HidNpadButton_L)b|=LB_FLAG;if(kh&HidNpadButton_R)b|=RB_FLAG;if(kh&HidNpadButton_Plus)b|=PLAY_FLAG;if(kh&HidNpadButton_StickL)b|=LS_CLK_FLAG;if(kh&HidNpadButton_StickR)b|=RS_CLK_FLAG;
      int rx=rs.x,ry=rs.y; HidSixAxisSensorState gs{};
      if(p==0&&g_c.gyr&&(hidGetSixAxisSensorStates(gh,&gs,1)>0||hidGetSixAxisSensorStates(gp,&gs,1)>0)){
#if NJ_MOTION
        LiSendControllerMotionEvent(0,2,gs.angular_velocity.x*360.f,gs.angular_velocity.y*360.f,gs.angular_velocity.z*360.f);
        LiSendControllerMotionEvent(0,1,gs.acceleration.x*9.81f,gs.acceleration.y*9.81f,gs.acceleration.z*9.81f);
#endif
        rx=std::clamp(rx-(int)(gs.angular_velocity.y*16000.f),-32767,32767); ry=std::clamp(ry+(int)(gs.angular_velocity.x*16000.f),-32767,32767);
      }
      LiSendMultiControllerEvent((short)p,mask,b,(kh&HidNpadButton_ZL)?255:0,(kh&HidNpadButton_ZR)?255:0,ls.x,ls.y,rx,ry);
    }
    if(!g_st.load())break;
    if(g_c.tch){HidTouchScreenState ts{};if(hidGetTouchScreenStates(&ts,1)&&ts.count>0){int tx=(*ts.touches).x,ty=(*ts.touches).y;if(lx>=0)LiSendMouseMoveEvent((short)(tx-lx),(short)(ty-ly));else LiSendMouseButtonEvent(BUTTON_ACTION_PRESS,1);lx=tx;ly=ty;}else if(lx>=0){LiSendMouseButtonEvent(BUTTON_ACTION_RELEASE,1);lx=-1;}}
    { std::lock_guard<std::mutex> lk(g_mx);
      if(g_vd&&!g_yp.empty()&&!g_up.empty()){
        if(!vt||tw!=g_vw||th!=g_vh||tnv!=g_nv12){if(vt)SDL_DestroyTexture(vt);vt=SDL_CreateTexture(sr,g_nv12?SDL_PIXELFORMAT_NV12:SDL_PIXELFORMAT_IYUV,SDL_TEXTUREACCESS_STREAMING,g_vw,g_vh);tw=g_vw;th=g_vh;tnv=g_nv12;}
        if(g_nv12)SDL_UpdateNVTexture(vt,0,g_yp.data(),g_ys,g_up.data(),g_us);else SDL_UpdateYUVTexture(vt,0,g_yp.data(),g_ys,g_up.data(),g_us,g_vp.data(),g_vs);
        g_vd=false;
      }
    }
    SDL_SetRenderDrawColor(sr,0,0,0,255);SDL_RenderClear(sr);if(vt)SDL_RenderCopy(sr,vt,0,0);
    if(g_c.hud){SDL_SetRenderDrawBlendMode(sr,SDL_BLENDMODE_BLEND);SDL_Rect hr{24,18,320,14};SDL_SetRenderDrawColor(sr,12,15,24,210);SDL_RenderFillRect(sr,&hr);SDL_Rect hb{26,21,std::min(316,(int)(g_ms.load()*20.f)),8};SDL_SetRenderDrawColor(sr,g_ms.load()<11.f?60:242,g_ms.load()<11.f?220:169,59,255);SDL_RenderFillRect(sr,&hb);}
    SDL_RenderPresent(sr);
  }
  LiStopConnection();hidStopSixAxisSensor(gh);hidStopSixAxisSensor(gp);if(vt)SDL_DestroyTexture(vt);
}

static void ota(){const char* tmp="sdmc:/switch/nightjar/nightjar.nro.tmp";CURL* c=curl_easy_init();if(!c)return;if(FILE* fp=fopen(tmp,"wb")){curl_easy_setopt(c,CURLOPT_URL,"https://github.com/" NJ_GH "/releases/latest/download/nightjar.nro");curl_easy_setopt(c,CURLOPT_USERAGENT,"nj-nx");curl_easy_setopt(c,CURLOPT_FOLLOWLOCATION,1L);curl_easy_setopt(c,CURLOPT_FAILONERROR,1L);curl_easy_setopt(c,CURLOPT_SSL_VERIFYPEER,0L);curl_easy_setopt(c,CURLOPT_TIMEOUT,60L);curl_easy_setopt(c,CURLOPT_WRITEFUNCTION,wf);curl_easy_setopt(c,CURLOPT_WRITEDATA,fp);CURLcode r=curl_easy_perform(c);fclose(fp);char mg[NJ_B4]={0};struct stat st{};if(FILE* cf=fopen(tmp,"rb")){fseek(cf,16,SEEK_SET);fread(mg,1,4,cf);fclose(cf);}if(r==CURLE_OK&&stat(tmp,&st)==0&&st.st_size>65536&&memcmp(mg,"NRO0",4)==0){remove("sdmc:/switch/nightjar/nightjar.nro");rename(tmp,"sdmc:/switch/nightjar/nightjar.nro");g_msg="Verified NRO0 & updated! Press [+] to restart.";}else{remove(tmp);g_msg="OTA failed or invalid NRO.";}}curl_easy_cleanup(c);}

class NjLayout:public Layout{
public:
  Rectangle::Ref topB,indB,botB;Image::Ref lg;std::vector<Rectangle::Ref> pills;std::vector<TextBlock::Ref> lbls;TextBlock::Ref ttl,sub,hud,sts,hnt;Menu::Ref menu;
  NjLayout():Layout(){
    this->SetBackgroundColor(njClr(g_t.bg));
    topB=Rectangle::New(40,20,1840,96,njClr(g_t.cd),18);botB=Rectangle::New(40,986,1840,72,njClr(g_t.cd),16);this->Add(topB);this->Add(botB);
    if(auto lt=render::LoadImageFromFile("romfs:/logo.png")){lg=Image::New(64,24,pu::sdl2::TextureHandle::New(lt));this->Add(lg);}
    ttl=TextBlock::New(148,26,"Nightjar");ttl->SetColor(njClr(g_t.ac));sub=TextBlock::New(150,70,"v" NJ_VER);sub->SetColor(njClr(g_t.tx));hud=TextBlock::New(1340,48,"Switch Ready");hud->SetColor(njClr(g_t.ac));
    const char* tn[]={"Home","PCs & Pairing","Presets & Settings","Stream Doctor","About"};
    for(int i=0;i<5;i++){int px=40+i*372;auto pl=Rectangle::New(px,130,356,56,njClr(i==0?g_t.fc:g_t.cd),12);auto lb=TextBlock::New(px+24,143,*(tn+i));lb->SetColor(njClr(i==0?g_t.ac:g_t.tx));pills.push_back(pl);lbls.push_back(lb);this->Add(pl);this->Add(lb);}
    indB=Rectangle::New(52,182,332,4,njClr(g_t.ac));menu=Menu::New(40,202,1840,njClr(g_t.cd),njClr(g_t.fc),92,8);
    sts=TextBlock::New(68,1006,g_msg);sts->SetColor(njClr(g_t.tx));hnt=TextBlock::New(1060,1006,"[L/R] Views [A] Select [B] Back [-+A] Couch Menu [-+Y] HUD [+] Quit");hnt->SetColor(njClr(g_t.ac));
    this->Add(indB);this->Add(ttl);this->Add(sub);this->Add(hud);this->Add(menu);this->Add(sts);this->Add(hnt);
  }
  PU_SMART_CTOR(NjLayout)
};

class NjApp:public Application{
public:
  NjLayout::Ref ly;int tab=0,subm=0,sdir=0;bool was_t=false;std::vector<std::function<void()>> acts;
  using Application::Application;PU_SMART_CTOR(NjApp)
  void applyT(){ly->SetBackgroundColor(njClr(g_t.bg));ly->topB->SetColor(njClr(g_t.cd));ly->botB->SetColor(njClr(g_t.cd));ly->indB->SetColor(njClr(g_t.ac));ly->ttl->SetColor(njClr(g_t.ac));ly->sub->SetColor(njClr(g_t.tx));ly->hud->SetColor(njClr(g_t.ac));ly->sts->SetColor(njClr(g_t.tx));ly->hnt->SetColor(njClr(g_t.ac));NJ_MC ly->menu->SetItemsFocusColor(njClr(g_t.fc));}
  void item(const std::string& l,std::function<void()> f){auto i=MenuItem::New(l);i->SetColor(njClr(g_t.tx));ly->menu->AddItem(i);acts.push_back(f);}
  void build(){
    ly->menu->ClearItems();acts.clear();
    for(int i=0;i<5;i++){ly->pills.at((size_t)i)->SetColor(njClr(i==tab?g_t.fc:g_t.cd));ly->lbls.at((size_t)i)->SetColor(njClr(i==tab?g_t.ac:g_t.tx));}
    ly->indB->SetX(52+tab*372); bool rem=nj_is_remote_ip(g_c.curH());
    ly->sub->SetText(std::string("v" NJ_VER " • ")+(g_mrk?"Mariko":"Erista")+" • "+(rem?"Remote/VPN MTU 1024":"LAN MTU 1392")+" • "+g_t.nm);
    const char* pl[]={"Enthusiast (Low Latency)","Smoothest (60Hz)","Balanced","Sharp Detail (1080p)","Battery Saver"};
    if(subm==1){for(int p=0;p<5;p++)item(std::string(g_c.pr==p?"* ":"  ")+*(pl+p),[this,p](){g_c.setP(p,g_mrk);subm=0;build();});item("<- Back",[this](){subm=0;build();});}
    else if(subm==2){const int bm[]={10,20,25,35,50,65};for(int k=0;k<6;k++){int v=*(bm+k);item((g_c.br==v?"* ":"  ")+std::to_string(v)+" Mbps",[this,v](){g_c.br=v;g_c.sv();subm=0;build();});}item("<- Back",[this](){subm=0;build();});}
    else if(subm==3){for(auto& p:g_ths)item("Theme: "+p,[this,p](){snprintf(g_c.tp,C_PL,"%s",p.c_str());g_t.ld(g_c.tp);g_c.sv();subm=0;applyT();build();});item("<- Back",[this](){subm=0;build();});}
    else if(tab==0){item(std::string("Refresh Rubylight/PC Apps (")+g_c.curH()+")",[this](){apps();build();});for(auto& a:g_ap){auto id=a.second;item("> "+a.first,[this,id](){stream(id);build();});}}
    else if(tab==1){
      item("Switch Saved Host Slot (Slot "+std::to_string(g_c.slot+1)+": "+g_c.curH()+")",[this](){g_c.slot=(g_c.slot+1)%C_SLOTS;g_c.sv();build();});
      item(std::string("Edit Host LAN / Remote / Tailscale IP: ")+g_c.curH(),[this](){SwkbdConfig k;if(R_SUCCEEDED(swkbdCreate(&k,0))){swkbdConfigMakePresetDefault(&k);swkbdConfigSetInitialText(&k,g_c.curH());swkbdShow(&k,g_c.curH(),C_HL);swkbdClose(&k);g_c.sv();apps();build();}});
      item("Pair New Rubylight / Sunshine PC (4-Digit PIN)",[this](){uint16_t r=0;csrngGetRandomBytes(&r,2);char pin[8];snprintf(pin,8,"%04u",(unsigned)(r%10000));g_msg=std::string("Enter PIN [ ")+pin+" ] in Rubylight (:47990) within 45s...";ly->sts->SetText(g_msg);this->CallForRender();g_msg=nj_pair_rubylight(g_c.curH(),pin);apps();build();});
      item(std::string("Wake-on-LAN MAC (")+(*g_c.mac?g_c.mac:"Set MAC")+")",[this](){SwkbdConfig k;if(R_SUCCEEDED(swkbdCreate(&k,0))){swkbdConfigMakePresetDefault(&k);swkbdConfigSetInitialText(&k,g_c.mac);swkbdShow(&k,g_c.mac,C_ML);swkbdClose(&k);g_c.sv();wol();build();}});
      item("Quit Active Host Game (/cancel)",[this](){hg("/cancel?uniqueid=0123456789ABCDEF");g_msg="Stopped host session.";build();});
    }else if(tab==2){
      item(std::string("Nightjar Preset: ")+*(pl+g_c.pr),[this](){subm=1;build();});
      item(std::string("Rubylight Virtual Display: ")+(g_c.vdisp?"Auto-Match Switch":"Off"),[this](){g_c.vdisp=!g_c.vdisp;g_c.sv();build();});
      item(std::string("Resolution: ")+(g_c.res?"1920x1080":"1280x720"),[this](){g_c.res=1-g_c.res;g_c.sv();build();});
      item(std::string("Frame Rate: ")+(g_c.fps?"60 FPS":"30 FPS"),[this](){g_c.fps=1-g_c.fps;g_c.sv();build();});
      item(std::string("Codec (NVDEC): ")+(g_c.cod?"HEVC":"H.264"),[this](){g_c.cod=1-g_c.cod;g_c.sv();build();});
      item("Bitrate: "+std::to_string(g_c.br)+" Mbps",[this](){subm=2;build();});
      item(std::string("Experimental — Live Rubylight Bitrate & IDR: ")+(g_c.abr?"On":"Off"),[this](){g_c.abr=!g_c.abr;g_c.sv();build();});
      item(std::string("Experimental — 6-Axis Motion + 250Hz Gyro: ")+(g_c.gyr?"On":"Off"),[this](){g_c.gyr=!g_c.gyr;g_c.sv();build();});
      item(std::string("Experimental — 4P Rumble & Touch Trackpad: ")+(g_c.rmb?"On":"Off"),[this](){g_c.rmb=!g_c.rmb;g_c.tch=g_c.rmb;g_c.sv();build();});
      item("Theme: "+g_t.nm,[this](){subm=3;build();});
    }else if(tab==3){char dm[C_HB];snprintf(dm,C_HB,"NVTEGRA Decode: %.2f ms | IDR Recoveries: %u",g_ms.load(),g_idr.load());item(std::string("SoC: ")+(g_mrk?"Mariko (T210B01)":"Erista (T210)")+" — 60Hz Zero-Queue Drain Active",[](){});item(dm,[](){});}
    else{
      item("Nightjar v" NJ_VER " & Rubylight — Ramazan Kara (github.com/RamazanKara)",[](){});
      item("UI Engine: XorTroll Plutonium • Core: cgutman (moonlight-common-c) & averne",[](){});
      item("Update Nightjar Switch Build (" NJ_GH ")",[this](){ota();build();});
    }
    ly->menu->SetSelectedIndex(0);ly->sts->SetText(g_msg);
  }
  void OnLoad() override {
    g_c.ld();mkdir("sdmc:/switch",0777);mkdir("sdmc:/switch/nightjar",0777);
    if(access("sdmc:/switch/nightjar/client.pem",F_OK)){
      for(const char* od:{"sdmc:/switch/Moonlight-Switch","sdmc:/switch/Artemis-Switch"})if(DIR* d=opendir(od)){while(dirent* e=readdir(d)){std::string fn(e->d_name),fp=std::string(od)+"/"+fn;if(fn.find("client")!=std::string::npos&&fn.find(".pem")!=std::string::npos)cpf(fp.c_str(),"sdmc:/switch/nightjar/client.pem");else if(fn.find("key")!=std::string::npos&&fn.find(".pem")!=std::string::npos)cpf(fp.c_str(),"sdmc:/switch/nightjar/key.pem");}closedir(d);}
      if(access("sdmc:/switch/nightjar/client.pem",F_OK)){cpf("romfs:/client.pem","sdmc:/switch/nightjar/client.pem");cpf("romfs:/key.pem","sdmc:/switch/nightjar/key.pem");}
    }
    g_ths.clear();for(const char* td:{"romfs:/themes","sdmc:/switch/nightjar/themes"})if(DIR* d=opendir(td)){while(dirent* e=readdir(d)){std::string f(e->d_name);if(f.size()>5&&f.substr(f.size()-5)==".json")g_ths.push_back(std::string(td)+"/"+f);}closedir(d);}
    std::sort(g_ths.begin(),g_ths.end());g_t.ld(g_c.tp);ly=NjLayout::New();build();this->LoadLayout(ly);
    this->AddRenderCallback([this](){
      static u32 tk=0;if((tk++&63)==0){u32 bt=100,ip=0;psmGetBatteryChargePercentage(&bt);nifmGetCurrentIpAddress(&ip);time_t nw=time(0);tm* lt=localtime(&nw);char hb[C_HB];snprintf(hb,C_HB,"%u.%u.%u.%u  |  %02d:%02d  |  %u%%",ip&255,(ip>>8)&255,(ip>>16)&255,(ip>>24)&255,lt?lt->tm_hour:0,lt?lt->tm_min:0,bt);ly->hud->SetText(hb);ly->sts->SetText(g_msg);}
      HidTouchScreenState ts{};if(hidGetTouchScreenStates(&ts,1)&&ts.count>0){if(!was_t){int tx=((*ts.touches).x*1920)/1280,ty=((*ts.touches).y*1080)/720;if(ty>=120&&ty<=195){for(int i=0;i<5;i++)if(tx>=40+i*372&&tx<=40+i*372+356){subm=0;tab=i;build();break;}}}was_t=true;}else was_t=false;
      if(!acts.empty()){
        padUpdate(&g_upad);u64 kd=padGetButtonsDown(&g_upad);HidAnalogStickState ls=padGetStickPos(&g_upad,0);
        int nd=ls.y>20000?1:(ls.y<-20000?-1:0);if(nd!=sdir){if(nd==1)kd|=HidNpadButton_Up;else if(nd==-1)kd|=HidNpadButton_Down;sdir=nd;}
        if(!kd)return; int n=(int)acts.size(),cur=ly->menu->GetSelectedIndex();
        if(kd&HidNpadButton_Plus)this->CloseWithFadeOut();
        else if((kd&HidNpadButton_B)&&subm>0){subm=0;build();}
        else if(kd&HidNpadButton_AnyDown)ly->menu->SetSelectedIndex((cur+1)%n);
        else if(kd&HidNpadButton_AnyUp)ly->menu->SetSelectedIndex((cur+n-1)%n);
        else if((kd&HidNpadButton_A)&&cur>=0&&cur<n)acts.at((size_t)cur)();
        else if(kd&(HidNpadButton_L|HidNpadButton_ZL)){subm=0;tab=(tab+4)%5;build();}
        else if(kd&(HidNpadButton_R|HidNpadButton_ZR)){subm=0;tab=(tab+1)%5;build();}
        else if(kd&HidNpadButton_X){apps();build();}
        else if(kd&HidNpadButton_Y){ota();build();}
      }
    });
  }
};

int main(int,char**){
  padConfigureInput(8,HidNpadStyleSet_NpadStandard);
  plInitialize(PlServiceType_User);csrngInitialize();socketInitializeDefault();nifmInitialize(NifmServiceType_User);psmInitialize();hidInitializeTouchScreen();
  hidInitializeVibrationDevices(&g_vib_h,1,HidNpadIdType_Handheld,HidNpadStyleTag_NpadHandheld);
  hidInitializeVibrationDevices(&g_vib_p,1,HidNpadIdType_No1,HidNpadStyleTag_NpadFullKey);
  if(R_SUCCEEDED(splInitialize())){u64 hw=0;if(R_SUCCEEDED(splGetConfig(SplConfigItem_HardwareType,&hw)))g_mrk=(hw>=2);splExit();}
  curl_global_init(CURL_GLOBAL_DEFAULT);
  auto ropts=render::RendererInitOptions(SDL_INIT_VIDEO|SDL_INIT_AUDIO,render::RendererHardwareFlags);
  ropts.UseImage(IMG_INIT_PNG|IMG_INIT_JPG);ropts.AddDefaultAllSharedFonts();ropts.UseRomfs();
  auto app=NjApp::New(render::Renderer::New(ropts));app->Load();
  padInitializeAny(&g_upad);
  app->ShowWithFadeIn();
  curl_global_cleanup();psmExit();nifmExit();socketExit();csrngExit();plExit();return 0;
}
// === END OF MAIN.CPP ===
