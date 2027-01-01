#define SDL_MAIN_HANDLED
#include "stream_engine.hpp"
#include <signal.h>
#include <dirent.h>

extern "C" int sigaction(int s,const struct sigaction* a,struct sigaction* o){(void)s;(void)a;(void)o;return 0;}
extern void njSetRubyVariant(int idx);

Cfg g_c; bool g_mrk=false; HidVibrationDeviceHandle g_vib_h, g_vib_p;
static std::vector<std::pair<std::string,std::string>> g_ap;
static size_t wf(void* p,size_t s,size_t n,void* u){return fwrite(p,s,n,(FILE*)u);}
static void cpf(const char* a,const char* b){FILE *i=fopen(a,"rb"),*o=fopen(b,"wb");if(i&&o){enum{CB=1024};char bf[CB];size_t r;while((r=fread(bf,1,CB,i))>0)fwrite(bf,1,r,o);}if(i)fclose(i);if(o)fclose(o);}
static std::string hg(const std::string& p){return nj_http(std::string("https://")+g_c.curH()+":47984"+p, 6, true);}

static void wol(){
  unsigned int m0,m1,m2,m3,m4,m5;
  if(sscanf(g_c.mac,"%02x:%02x:%02x:%02x:%02x:%02x",&m0,&m1,&m2,&m3,&m4,&m5)!=6){brls::Application::notify("Set AA:BB:CC:DD:EE:FF MAC first");return;}
  uint8_t pk[NJ_B102]; memset(pk,255,6); uint8_t mc[]={(uint8_t)m0,(uint8_t)m1,(uint8_t)m2,(uint8_t)m3,(uint8_t)m4,(uint8_t)m5};
  for(int i=0;i<16;i++)memcpy(pk+6+i*6,mc,6);
  int s=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
  if(s>=0){int br=1;setsockopt(s,SOL_SOCKET,SO_BROADCAST,&br,sizeof(br));sockaddr_in sa{};sa.sin_family=AF_INET;sa.sin_port=htons(9);sa.sin_addr.s_addr=INADDR_BROADCAST;sendto(s,pk,NJ_B102,0,(sockaddr*)&sa,sizeof(sa));close(s);brls::Application::notify(std::string("Wake-on-LAN sent to ")+g_c.mac);}
}

static void start_stream(const std::string& id){
  int w=g_c.res?1920:1280,h=g_c.res?1080:720,f=g_c.fps?60:30; g_live_br=g_c.br;
  bool rem=nj_is_remote_ip(g_c.curH());
  uint8_t rk[NJ_B16]={0}; csrngGetRandomBytes(rk,NJ_B16); std::string rkh=nj_hex_enc(rk,NJ_B16);
  std::string q=std::string("&additionalStates=1&sops=1")+(g_c.vdisp?"&virtualDisplay=1&clientRefreshRateX100=6000":"")+"&rikey="+rkh+"&rikeyid=1";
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
  if(LiStartConnection(&si,&sc,&l,&v,&a,0,0,0,0)!=0){brls::Application::notify("Handshake failed — verify Rubylight PC is paired & awake");return;}
  g_st.store(true); brls::Application::pushView(new NjStreamView());
}

static void ota(){
  const char* tmp="sdmc:/switch/nightjar/nightjar.nro.tmp"; CURL* c=curl_easy_init(); if(!c)return;
  if(FILE* fp=fopen(tmp,"wb")){
    curl_easy_setopt(c,CURLOPT_URL,"https://github.com/" NJ_GH "/releases/latest/download/nightjar.nro");
    curl_easy_setopt(c,CURLOPT_USERAGENT,"nj-nx"); curl_easy_setopt(c,CURLOPT_FOLLOWLOCATION,1L); curl_easy_setopt(c,CURLOPT_FAILONERROR,1L);
    curl_easy_setopt(c,CURLOPT_SSL_VERIFYPEER,0L); curl_easy_setopt(c,CURLOPT_TIMEOUT,60L); curl_easy_setopt(c,CURLOPT_WRITEFUNCTION,wf); curl_easy_setopt(c,CURLOPT_WRITEDATA,fp);
    CURLcode r=curl_easy_perform(c); fclose(fp); char mg[NJ_B4]={0}; struct stat st{};
    if(FILE* cf=fopen(tmp,"rb")){fseek(cf,16,SEEK_SET);fread(mg,1,4,cf);fclose(cf);}
    if(r==CURLE_OK&&stat(tmp,&st)==0&&st.st_size>65536&&memcmp(mg,"NRO0",4)==0){remove("sdmc:/switch/nightjar/nightjar.nro");rename(tmp,"sdmc:/switch/nightjar/nightjar.nro");brls::Application::notify("Updated nightjar.nro! Restart app.");}
    else{remove(tmp);brls::Application::notify("OTA failed or invalid NRO.");}
  }
  curl_easy_cleanup(c);
}

int main(int, char**){
  csrngInitialize(); nifmInitialize(NifmServiceType_User); hidInitializeTouchScreen();
  hidInitializeVibrationDevices(&g_vib_h,1,HidNpadIdType_Handheld,HidNpadStyleTag_NpadHandheld);
  hidInitializeVibrationDevices(&g_vib_p,1,HidNpadIdType_No1,HidNpadStyleTag_NpadFullKey);
  if(R_SUCCEEDED(splInitialize())){u64 hw=0;if(R_SUCCEEDED(splGetConfig(SplConfigItem_HardwareType,&hw)))g_mrk=(hw>=2);splExit();}
  curl_global_init(CURL_GLOBAL_DEFAULT); g_c.ld(); mkdir("sdmc:/switch",0777); mkdir("sdmc:/switch/nightjar",0777);
  njSetRubyVariant(g_c.thm);
  if(!brls::Application::init("Nightjar")) return 1;
  if(access("sdmc:/switch/nightjar/client.pem",F_OK)){cpf("romfs:/client.pem","sdmc:/switch/nightjar/client.pem");cpf("romfs:/key.pem","sdmc:/switch/nightjar/key.pem");}

  auto* root=new brls::TabFrame(); root->setTitle("Nightjar"); root->setIcon("romfs:/logo.png");
  root->registerAction("Wake PC", brls::Key::Y, [](){ wol(); return true; });

  auto* homeL=new brls::List();
  auto* ref=new brls::ListItem("Refresh Rubylight / PC Library","Queries HTTPS :47984/applist on active host"); ref->setValue(g_c.curH());
  ref->getClickEvent()->subscribe([homeL,ref](brls::View*){
    ref->setValue(g_c.curH());
    std::string x=hg("/applist?uniqueid=0123456789ABCDEF");
    if(x.find("<App>")==std::string::npos){brls::Application::notify(std::string("Unpaired/offline: ")+g_c.curH());return;}
    static std::vector<std::string> seen; size_t p=0, added=0;
    while((p=x.find("<App>",p))!=std::string::npos){
      size_t e=x.find("</App>",p); if(e==std::string::npos)break;
      std::string b=x.substr(p,e-p),t=nj_xml_tag(b,"AppTitle"),id=nj_xml_tag(b,"ID");
      if(!t.empty()&&!id.empty()&&std::find(seen.begin(),seen.end(),id)==seen.end()){
        seen.push_back(id); added++;
        auto* it=new brls::ListItem(t); it->setValue("Stream"); it->getClickEvent()->subscribe([id](brls::View*){start_stream(id);}); homeL->addView(it);
      }
      p=e+6;
    }
    brls::Application::notify("Discovered "+std::to_string(seen.size())+" host apps (+"+std::to_string(added)+" new)");
  });
  homeL->addView(ref); homeL->addView(new brls::Header("Streamable Applications"));
  auto* dsk=new brls::ListItem("Desktop / Full Screen"); dsk->setValue("Stream"); dsk->getClickEvent()->subscribe([](brls::View*){start_stream("0");}); homeL->addView(dsk);

  auto* pcL=new brls::List();
  auto* ipIt=new brls::ListItem("Edit Host LAN / Tailscale / WAN IP","Rubylight, Sunshine, or Apollo IPv4/hostname"); ipIt->setValue(g_c.curH());
  auto* slS=new brls::SelectListItem("Saved Host Slot",{"Slot 1 (LAN)","Slot 2 (Tailscale/VPN)","Slot 3 (WAN)","Slot 4 (Backup)"},(unsigned)g_c.slot,"Auto-MTU 1024 on VPN/WAN");
  slS->getValueSelectedEvent()->subscribe([ipIt](auto i){g_c.slot=(int)i;g_c.sv();ipIt->setValue(g_c.curH());});
  ipIt->getClickEvent()->subscribe([ipIt](brls::View*){SwkbdConfig k;if(R_SUCCEEDED(swkbdCreate(&k,0))){swkbdConfigMakePresetDefault(&k);swkbdConfigSetInitialText(&k,g_c.curH());swkbdShow(&k,g_c.curH(),C_HL);swkbdClose(&k);g_c.sv();ipIt->setValue(g_c.curH());}});
  auto* prIt=new brls::ListItem("Pair New Rubylight / Sunshine PC","5-stage X.509 + AES 4-digit PIN pairing"); prIt->setValue("Pair PIN");
  prIt->getClickEvent()->subscribe([](brls::View*){uint16_t r=0;csrngGetRandomBytes(&r,2);char pin[8];snprintf(pin,8,"%04u",(unsigned)(r%10000));auto* d=new brls::Dialog(std::string("Enter PIN [ ")+pin+" ] in Rubylight (:47990) within 45s after clicking Start:");d->addButton("Start Pairing",[d,ps=std::string(pin)](brls::View*){d->close();brls::Application::notify(nj_pair_rubylight(g_c.curH(),ps.c_str()));});d->addButton("Cancel",[d](brls::View*){d->close();});d->open();});
  auto* wlIt=new brls::ListItem("Wake-on-LAN MAC Address"); wlIt->setValue(*g_c.mac?g_c.mac:"Set MAC");
  wlIt->getClickEvent()->subscribe([wlIt](brls::View*){SwkbdConfig k;if(R_SUCCEEDED(swkbdCreate(&k,0))){swkbdConfigMakePresetDefault(&k);swkbdConfigSetInitialText(&k,g_c.mac);swkbdShow(&k,g_c.mac,C_ML);swkbdClose(&k);g_c.sv();wlIt->setValue(*g_c.mac?g_c.mac:"Set MAC");wol();}});
  auto* qtIt=new brls::ListItem("Quit Active Host Game (/cancel)"); qtIt->getClickEvent()->subscribe([](brls::View*){hg("/cancel?uniqueid=0123456789ABCDEF");brls::Application::notify("Stopped host game");});
  pcL->addView(slS); pcL->addView(ipIt); pcL->addView(prIt); pcL->addView(wlIt); pcL->addView(qtIt);

  auto* stL=new brls::List();
  auto* pS=new brls::SelectListItem("Nightjar Stream Preset",{"Enthusiast (Low Latency)","Smoothest (60Hz)","Balanced","Sharp Detail (1080p)","Battery Saver"},(unsigned)g_c.pr); pS->getValueSelectedEvent()->subscribe([](auto i){g_c.setP((int)i,g_mrk);});
  auto* rS=new brls::SelectListItem("Resolution",{"1280x720","1920x1080"},(unsigned)g_c.res); rS->getValueSelectedEvent()->subscribe([](auto i){g_c.res=(int)i;g_c.sv();});
  auto* fS=new brls::SelectListItem("Frame Rate",{"30 FPS","60 FPS"},(unsigned)g_c.fps); fS->getValueSelectedEvent()->subscribe([](auto i){g_c.fps=(int)i;g_c.sv();});
  auto* cS=new brls::SelectListItem("Codec (NVTEGRA)",{"H.264","HEVC (Recommended)"},(unsigned)g_c.cod); cS->getValueSelectedEvent()->subscribe([](auto i){g_c.cod=(int)i;g_c.sv();});
  auto* bS=new brls::SelectListItem("Bitrate",{"10 Mbps","20 Mbps","25 Mbps","35 Mbps","50 Mbps","65 Mbps"},2); bS->getValueSelectedEvent()->subscribe([](auto i){const int bv[]={10,20,25,35,50,65};if((int)i<6){g_c.br=*(bv+i);g_c.sv();}});
  auto* tS=new brls::SelectListItem("Moody Ruby Theme",{"Obsidian Ruby (Official)","Blood Moon OLED","Crimson Velvet"},(unsigned)g_c.thm); tS->getValueSelectedEvent()->subscribe([](auto i){g_c.thm=(int)i;g_c.sv();njSetRubyVariant((int)i);});
  auto mkT=[&](const char* t,bool* fl){auto* s=new brls::SelectListItem(t,{"Off","Enabled"},*fl?1u:0u);s->getValueSelectedEvent()->subscribe([fl](auto i){*fl=((int)i==1);g_c.sv();});stL->addView(s);};
  stL->addView(pS); stL->addView(rS); stL->addView(fS); stL->addView(cS); stL->addView(bS); stL->addView(tS);
  mkT("Rubylight Headless Virtual Display",&g_c.vdisp); mkT("Live Bitrate & IDR Rescue [- X]",&g_c.abr); mkT("6-Axis Motion + 250Hz Gyro",&g_c.gyr); mkT("4P HD Rumble & Touch Trackpad",&g_c.rmb); mkT("Swap A/B and X/Y",&g_c.swp);

  auto* abL=new brls::List();
  auto* scI=new brls::ListItem("Switch SoC & Chords","[- +] Exit • [- A] Couch Menu • [- Y] HUD • [- X] Rescue"); scI->setValue(g_mrk?"Mariko":"Erista"); abL->addView(scI);
  auto* crI=new brls::ListItem("Nightjar v" NJ_VER " & Rubylight","Ramazan Kara • natinusala/borealis • moonlight-common-c"); crI->setValue("GPL-3.0"); abL->addView(crI);
  auto* upI=new brls::ListItem("Update Nightjar Switch NRO",NJ_GH); upI->getClickEvent()->subscribe([](brls::View*){ota();}); abL->addView(upI);

  root->addTab("Home",homeL); root->addTab("PCs & Pairing",pcL); root->addSeparator(); root->addTab("Presets & Rubylight",stL); root->addTab("About",abL);
  brls::Application::pushView(root);
  while(brls::Application::mainLoop());
  curl_global_cleanup(); nifmExit(); csrngExit(); return 0;
}
// === END OF MAIN.CPP ===
