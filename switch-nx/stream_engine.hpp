#pragma once
#include "nj_gen.h"
#include "rubylight_pair.hpp"
#include <borealis.hpp>
#include <SDL2/SDL.h>
#include <opus/opus.h>
extern "C"{
#include <Limelight.h>
#include <libavcodec/avcodec.h>
#include <libavutil/hwcontext.h>
#include <libswscale/swscale.h>
}
#include <sys/stat.h>
#include <atomic>
#include <mutex>
#include <algorithm>

enum { C_SLOTS=4, C_HL=64, C_ML=32, C_OP=2880, C_HB=128 };

struct Cfg{
  u32 magic=0x4E4A4233; int slot=0,pr=0,res=0,fps=1,cod=1,br=20,thm=0;
  bool abr=true,flt=true,gyr=true,rmb=true,tch=true,swp=false,vdisp=true,hud=false;
  char hosts[C_SLOTS][C_HL]={"192.168.1.100","100.64.0.1","",""}, mac[C_ML]="";
  char* curH(){ return *(hosts + (slot & 3)); }
  void setP(int p,bool m){pr=p;res=(p==3)?1:0;fps=1;cod=1;br=(p==0)?(m?35:25):(p==1?20:(p==2?18:(p==3?(m?55:38):10)));flt=(p!=4);sv();}
  void ld(){if(FILE* f=fopen("sdmc:/switch/nightjar/brls_cfg.bin","rb")){Cfg t{};if(fread(&t,sizeof(t),1,f)==1&&t.magic==0x4E4A4233){*this=t;for(int i=0;i<C_SLOTS;i++)*(*(hosts+i)+C_HL-1)=0;*(mac+C_ML-1)=0;}fclose(f);}}
  void sv(){mkdir("sdmc:/switch",0777);mkdir("sdmc:/switch/nightjar",0777);if(FILE* f=fopen("sdmc:/switch/nightjar/brls_cfg.bin","wb")){fwrite(this,sizeof(*this),1,f);fclose(f);}}
};
extern Cfg g_c; extern bool g_mrk; extern HidVibrationDeviceHandle g_vib_h, g_vib_p;

static std::atomic<bool> g_st{false}; static std::atomic<float> g_ms{1.4f}; static std::atomic<u32> g_idr{0}; static std::mutex g_mx;
static std::vector<uint8_t> g_rgba, s_pbuf; static int g_vw=1280,g_vh=720,g_ach=2,g_live_br=20; static bool g_vd=false;
static AVCodecContext* s_vc=0; static AVBufferRef* s_hw=0; static AVFrame *s_f1=0,*s_f2=0; static SwsContext* s_sws=0; static AVPacket* s_pk=0;
static OpusDecoder* s_op=0; static SDL_AudioDeviceID s_ad=0;

static int vs(int vf,int w,int h,int,void*,int){std::lock_guard<std::mutex> lk(g_mx);g_vw=w;g_vh=h;bool hv=(vf&256)!=0;const AVCodec* d=avcodec_find_decoder_by_name(hv?"hevc_nvtegra":"h264_nvtegra");if(!d)d=avcodec_find_decoder_by_name(hv?"hevc_nvdec":"h264_nvdec");if(!d)d=avcodec_find_decoder(hv?AV_CODEC_ID_HEVC:AV_CODEC_ID_H264);if(!d)return -1;s_vc=avcodec_alloc_context3(d);s_vc->width=w;s_vc->height=h;s_vc->flags|=AV_CODEC_FLAG_LOW_DELAY;AVHWDeviceType ht=av_hwdevice_find_type_by_name("nvtegra");if(ht!=AV_HWDEVICE_TYPE_NONE&&!av_hwdevice_ctx_create(&s_hw,ht,0,0,0))s_vc->hw_device_ctx=av_buffer_ref(s_hw);if(avcodec_open2(s_vc,d,0)<0)return -2;s_f1=av_frame_alloc();s_f2=av_frame_alloc();s_pk=av_packet_alloc();g_rgba.assign((size_t)w*(size_t)h*4,0);return 0;}
static void vc(void){std::lock_guard<std::mutex> lk(g_mx);if(s_sws){sws_freeContext(s_sws);s_sws=0;}if(s_pk)av_packet_free(&s_pk);if(s_f1)av_frame_free(&s_f1);if(s_f2)av_frame_free(&s_f2);if(s_vc)avcodec_free_context(&s_vc);if(s_hw)av_buffer_unref(&s_hw);}
static int vu(PDECODE_UNIT du){std::lock_guard<std::mutex> lk(g_mx);if(!s_vc)return DR_OK;u64 t0=armGetSystemTick();size_t nd=(size_t)du->fullLength+AV_INPUT_BUFFER_PADDING_SIZE;if(s_pbuf.size()<nd)s_pbuf.resize(nd);size_t o=0;for(PLENTRY e=du->bufferList;e;e=e->next){memcpy(s_pbuf.data()+o,e->data,e->length);o+=e->length;}memset(s_pbuf.data()+o,0,AV_INPUT_BUFFER_PADDING_SIZE);s_pk->data=s_pbuf.data();s_pk->size=(int)o;int rc=avcodec_send_packet(s_vc,s_pk);if(rc<0&&g_c.abr){g_idr++;return DR_NEED_IDR;}while(avcodec_receive_frame(s_vc,s_f1)==0){AVFrame* sr=(s_f1->hw_frames_ctx&&!av_hwframe_transfer_data(s_f2,s_f1,0))?s_f2:s_f1;s_sws=sws_getCachedContext(s_sws,sr->width,sr->height,(AVPixelFormat)sr->format,g_vw,g_vh,AV_PIX_FMT_RGBA,SWS_FAST_BILINEAR,0,0,0);if(s_sws&&*sr->data){uint8_t* dst=g_rgba.data();int st=g_vw*4;sws_scale(s_sws,sr->data,sr->linesize,0,sr->height,&dst,&st);g_vd=true;}float ms=(float)armTicksToNs(armGetSystemTick()-t0)/1e6f;g_ms.store(ms);if(g_c.abr&&ms>15.5f){g_idr++;LiRequestIdrFrame();}}return DR_OK;}
static int ai(int,const POPUS_MULTISTREAM_CONFIGURATION op,void*,int){int e=0;g_ach=op->channelCount>0?op->channelCount:2;s_op=opus_decoder_create(op->sampleRate,g_ach,&e);if(!SDL_WasInit(SDL_INIT_AUDIO))SDL_InitSubSystem(SDL_INIT_AUDIO);SDL_AudioSpec w{},h{};w.freq=op->sampleRate;w.format=AUDIO_S16SYS;w.channels=(Uint8)g_ach;w.samples=480;s_ad=SDL_OpenAudioDevice(0,0,&w,&h,0);if(s_ad)SDL_PauseAudioDevice(s_ad,0);return 0;}
static void ac(void){if(s_ad){SDL_CloseAudioDevice(s_ad);s_ad=0;}if(s_op){opus_decoder_destroy(s_op);s_op=0;}}
static void ad(char* d,int n){if(!s_op||!s_ad)return;if(SDL_GetQueuedAudioSize(s_ad)>19200)SDL_ClearQueuedAudio(s_ad);opus_int16 p[C_OP];int s=opus_decode(s_op,(const unsigned char*)d,n,p,C_OP/g_ach,0);if(s>0)SDL_QueueAudio(s_ad,p,(Uint32)(s*g_ach*2));}
static void cb_rmb(unsigned short,unsigned short lf,unsigned short hf){if(!g_c.rmb)return;HidVibrationValue v{};v.amp_low=(float)lf/65535.f;v.freq_low=160.f;v.amp_high=(float)hf/65535.f;v.freq_high=320.f;hidSendVibrationValues(&g_vib_h,&v,1);hidSendVibrationValues(&g_vib_p,&v,1);}
static void ct(int){g_st.store(false);}

class NjStreamView : public brls::View {
  int img=0, iw=0, ih=0, lx=-1, ly=-1; bool popped=false;
  PadState mpads[C_SLOTS]; HidSixAxisSensorHandle gh{}, gp{};
public:
  NjStreamView(){
    this->setFocusable(true);
    this->registerAction("", brls::Key::B, [](){ return true; }, true);
    this->registerAction("", brls::Key::PLUS, [](){ return true; }, true);
    const HidNpadIdType pids[]={HidNpadIdType_No1,HidNpadIdType_No2,HidNpadIdType_No3,HidNpadIdType_No4};
    for(int i=0;i<C_SLOTS;i++){ if(i==0)padInitializeDefault(mpads); else padInitialize(mpads+i,*(pids+i)); }
    hidGetSixAxisSensorHandles(&gh,1,HidNpadIdType_Handheld,HidNpadStyleTag_NpadHandheld);
    hidGetSixAxisSensorHandles(&gp,1,HidNpadIdType_No1,HidNpadStyleTag_NpadFullKey);
    hidStartSixAxisSensor(gh); hidStartSixAxisSensor(gp);
  }
  ~NjStreamView() override {
    LiStopConnection(); hidStopSixAxisSensor(gh); hidStopSixAxisSensor(gp);
    if(img>0 && brls::Application::getNVGContext()) nvgDeleteImage(brls::Application::getNVGContext(), img);
  }
  void draw(NVGcontext* vg, int x, int y, unsigned width, unsigned height, brls::Style*, brls::FrameContext*) override {
    if(!g_st.load()){ if(!popped){popped=true; brls::Application::popView();} return; }
    short mask=1; for(int p=0;p<C_SLOTS;p++){ padUpdate(mpads+p); if(padIsConnected(mpads+p))mask|=(short)(1<<p); }
    for(int p=0;p<C_SLOTS;p++){
      if(p>0&&!padIsConnected(mpads+p))continue;
      u64 kh=padGetButtons(mpads+p), kd=padGetButtonsDown(mpads+p); HidAnalogStickState ls=padGetStickPos(mpads+p,0),rs=padGetStickPos(mpads+p,1);
      if(p==0){
        if((kh&HidNpadButton_Minus)&&(kh&HidNpadButton_Plus)){g_st.store(false);if(!popped){popped=true;brls::Application::popView();}return;}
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
    if(g_c.tch){HidTouchScreenState ts{};if(hidGetTouchScreenStates(&ts,1)&&ts.count>0){int tx=(*ts.touches).x,ty=(*ts.touches).y;if(lx>=0)LiSendMouseMoveEvent((short)(tx-lx),(short)(ty-ly));else LiSendMouseButtonEvent(BUTTON_ACTION_PRESS,1);lx=tx;ly=ty;}else if(lx>=0){LiSendMouseButtonEvent(BUTTON_ACTION_RELEASE,1);lx=-1;}}
    { std::lock_guard<std::mutex> lk(g_mx);
      if(g_vd && !g_rgba.empty()){
        if(!img || iw!=g_vw || ih!=g_vh){ if(img>0)nvgDeleteImage(vg,img); img=nvgCreateImageRGBA(vg,g_vw,g_vh,g_c.flt?0:NVG_IMAGE_NEAREST,g_rgba.data()); iw=g_vw; ih=g_vh; }
        else nvgUpdateImage(vg, img, g_rgba.data());
        g_vd=false;
      }
    }
    nvgBeginPath(vg); nvgRect(vg,(float)x,(float)y,(float)width,(float)height); nvgFillColor(vg,nvgRGB(0,0,0)); nvgFill(vg);
    if(img>0){ NVGpaint p=nvgImagePattern(vg,(float)x,(float)y,(float)width,(float)height,0.f,img,1.f); nvgBeginPath(vg); nvgRect(vg,(float)x,(float)y,(float)width,(float)height); nvgFillPaint(vg,p); nvgFill(vg); }
    if(g_c.hud){
      char hb[C_HB]; snprintf(hb,C_HB,"Stream Doctor  •  NVTEGRA %.1f ms  •  %d Mbps  •  IDR %u",g_ms.load(),g_live_br,g_idr.load());
      nvgBeginPath(vg); nvgRoundedRect(vg,28.f,22.f,470.f,36.f,18.f); nvgFillColor(vg,nvgRGBA(19,8,13,218)); nvgFill(vg);
      nvgStrokeWidth(vg,1.5f); nvgStrokeColor(vg,nvgRGBA(214,31,60,190)); nvgStroke(vg);
      nvgFontSize(vg,17.f); nvgFillColor(vg,nvgRGB(245,236,239)); nvgTextAlign(vg,NVG_ALIGN_LEFT|NVG_ALIGN_MIDDLE); nvgText(vg,46.f,40.f,hb,nullptr);
    }
  }
};
// === END OF STREAM_ENGINE.HPP ===
