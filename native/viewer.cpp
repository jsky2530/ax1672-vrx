// SPDX-License-Identifier: GPL-2.0-only
// SDL's OpenGL ES renderer uploads RGBA directly; no JPEG, HTTP or frame FIFO.
#include "receiver.h"
#include "preview_mailbox.h"
#include "render_metrics.h"
#ifdef VRX_DRM_FRONT_BUFFER
#include "front_buffer.h"
#endif
#include <SDL.h>
#include <SDL_ttf.h>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <algorithm>

using Clock=std::chrono::steady_clock;
static constexpr const char* modes[]={"Single","RSSI","Best","MRC"};
static volatile std::sig_atomic_t interrupted=0;
static void interrupt(int){interrupted=1;}

int main(int argc,char**argv){
 vrx::Config cfg;cfg.frequency=5805000000ULL;cfg.rate=40000000;cfg.diversity=2;cfg.lpf=4;cfg.low_latency=true;
 int max_updates=0,refresh_limit=240;bool gpu_probe=false,front_requested=false;
 bool fullscreen=true,stretch=false,vsync=false,hud=true,ui_test=false;double seconds=0;
 try {for(int i=1;i<argc;i++){
  std::string arg=argv[i];auto value=[&](){if(++i==argc)throw std::runtime_error("missing value");return std::string(argv[i]);};
  if(arg=="--frequency")cfg.frequency=std::stoull(value());
  else if(arg=="--gain")cfg.lpf=std::stoi(value());
  else if(arg=="--diversity")cfg.diversity=std::stoi(value());
  else if(arg=="--chain")cfg.chain=std::stoi(value());
  else if(arg=="--replay")cfg.replay=value();
  else if(arg=="--seconds")seconds=std::stod(value());
  else if(arg=="--front-buffer")front_requested=true;
  else if(arg=="--gpu-probe")gpu_probe=true;
  else if(arg=="--usb-latency")setenv("VRX_USB_LATENCY","1",1);
  else if(arg=="--refresh")refresh_limit=std::stoi(value());
  else if(arg=="--ui-test")ui_test=true;
  else if(arg=="--full-frames")cfg.low_latency=false;
  else if(arg=="--max-updates")max_updates=std::stoi(value());
  else if(arg=="--windowed")fullscreen=false;
  else if(arg=="--stretch")stretch=true;
  else if(arg=="--vsync")vsync=true;
  else if(arg=="--no-comb")cfg.comb=false;
  else if(arg=="--help"){std::cout<<"AX1672 monitor: --frequency Hz --gain 0..15 --diversity 0..3 --chain 0|1 --front-buffer --gpu-probe --usb-latency --refresh 60..300 --windowed --stretch --vsync --no-comb --full-frames --max-updates 60..300 --replay file --seconds N\nKeys: F fullscreen, A aspect/stretch, D diversity, C comb, V vsync, L partial/full frames, H HUD, arrows frequency +/-1 MHz, [ ] gain, Esc quit\n";return 0;}
  else throw std::runtime_error("unknown option: "+arg);
 }
 if(cfg.frequency<5362000000ULL||cfg.frequency>5945000000ULL||cfg.lpf<0||cfg.lpf>15||cfg.diversity<0||cfg.diversity>3||cfg.chain<0||cfg.chain>1||seconds<0||refresh_limit<50||refresh_limit>300||(max_updates!=0&&(max_updates<60||max_updates>300)))throw std::runtime_error("invalid option range");
 }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 2;}
 #ifndef VRX_DRM_FRONT_BUFFER
 if(front_requested){std::cerr<<"This build has no DRM front buffer support\n";return 2;}
#endif
 if(front_requested&&(!fullscreen||vsync||gpu_probe)){std::cerr<<"Front buffer requires fullscreen, no vsync/gpu-probe\n";return 2;}
 if(ui_test&&cfg.replay.empty()){std::cerr<<"--ui-test requires --replay\n";return 2;}
 signal(SIGINT,interrupt);signal(SIGTERM,interrupt);
 SDL_SetHint(SDL_HINT_RENDER_DRIVER,"opengles2");
 SDL_SetHint(SDL_HINT_VIDEO_DOUBLE_BUFFER,"1");
 if(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_EVENTS)||TTF_Init()){std::cerr<<SDL_GetError()<<' '<<TTF_GetError()<<'\n';return 1;}
 auto window=SDL_CreateWindow("AX1672 Native",SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,960,720,SDL_WINDOW_RESIZABLE|(fullscreen?SDL_WINDOW_FULLSCREEN_DESKTOP:0));
 const char* backend=SDL_GetCurrentVideoDriver();if(!backend)backend="unknown";
 bool direct=std::string(backend)=="KMSDRM"||std::string(backend)=="kmsdrm";
 if(window&&direct){
  int index=SDL_GetWindowDisplayIndex(window);SDL_DisplayMode selected{};SDL_GetCurrentDisplayMode(index,&selected);bool have_mode=false;
  for(int i=0;i<SDL_GetNumDisplayModes(index);i++){SDL_DisplayMode candidate{};if(SDL_GetDisplayMode(index,i,&candidate)==0&&candidate.w==selected.w&&candidate.h==selected.h&&candidate.refresh_rate<=refresh_limit&&(!have_mode||candidate.refresh_rate>selected.refresh_rate)){selected=candidate;have_mode=true;}}
  if(!have_mode)SDL_SetError("No supported display mode within refresh limit");
  if(!have_mode||SDL_SetWindowDisplayMode(window,&selected)||SDL_SetWindowFullscreen(window,SDL_WINDOW_FULLSCREEN)){std::cerr<<"KMS mode selection failed: "<<SDL_GetError()<<std::endl;SDL_DestroyWindow(window);TTF_Quit();SDL_Quit();return 1;}
  std::cout<<"KMS mode="<<selected.w<<'x'<<selected.h<<'@'<<selected.refresh_rate<<std::endl;
 }
 auto renderer=window?SDL_CreateRenderer(window,-1,SDL_RENDERER_ACCELERATED|(vsync?SDL_RENDERER_PRESENTVSYNC:0)):nullptr;
 if(!renderer){std::cerr<<"GPU renderer unavailable: "<<SDL_GetError()<<'\n';SDL_DestroyWindow(window);TTF_Quit();SDL_Quit();return 1;}
 SDL_RendererInfo info{};SDL_GetRendererInfo(renderer,&info);std::cout<<"backend="<<backend<<" renderer="<<info.name<<" vsync="<<vsync<<std::endl;
 if(auto getString=reinterpret_cast<const unsigned char*(*)(unsigned int)>(SDL_GL_GetProcAddress("glGetString"))){auto name=getString(0x1F01);if(name)std::cout<<"GL_RENDERER="<<name<<std::endl;}
 if(auto egl=SDL_LoadObject("libEGL.so.1")){
  auto current=reinterpret_cast<void*(*)()>(SDL_LoadFunction(egl,"eglGetCurrentDisplay"));
  auto query=reinterpret_cast<const char*(*)(void*,int)>(SDL_LoadFunction(egl,"eglQueryString"));
  const char* extensions=current&&query?query(current(),0x3055):nullptr;
  if(extensions)std::cout<<"EGL mutable_render_buffer="<<(std::string(extensions).find("EGL_KHR_mutable_render_buffer")!=std::string::npos)<<" android_front_auto_refresh="<<(std::string(extensions).find("EGL_ANDROID_front_buffer_auto_refresh")!=std::string::npos)<<std::endl;
  SDL_UnloadObject(egl);
 }
 auto gpu_finish=reinterpret_cast<void(*)()>(SDL_GL_GetProcAddress("glFinish"));
 #ifdef VRX_DRM_FRONT_BUFFER
 SDL_Renderer* bootstrap=nullptr;
 std::unique_ptr<vrx::FrontBufferDisplay> front;
 if(front_requested){
  try {
   if(!direct)throw std::runtime_error("--front-buffer requires the Direct HDMI launcher");
   SDL_SetRenderDrawColor(renderer,0,0,0,255);SDL_RenderClear(renderer);SDL_RenderPresent(renderer);
   front=std::make_unique<vrx::FrontBufferDisplay>(window);front->layout(stretch);
   bootstrap=renderer;renderer=front->renderer();
  }catch(const std::exception& e){std::cerr<<"Front buffer setup: "<<e.what()<<std::endl;front.reset();SDL_DestroyRenderer(renderer);SDL_DestroyWindow(window);TTF_Quit();SDL_Quit();return 1;}
 }
#endif
 vrx::RenderMetrics metrics;
 auto elapsed=[](Clock::time_point begin){return std::chrono::duration<double,std::milli>(Clock::now()-begin).count();};
 struct Button {const char* label;SDL_Keycode key;SDL_Texture* text=nullptr;int w=0,h=0;};
 Button buttons[]={{"Freq -",SDLK_LEFT},{"Freq +",SDLK_RIGHT},{"Gain -",SDLK_LEFTBRACKET},{"Gain +",SDLK_RIGHTBRACKET},{"Diversity",SDLK_d},{"Comb",SDLK_c},{"VSync",SDLK_v},{"Strips / Full",SDLK_l},{"Aspect",SDLK_a},{"Fullscreen",SDLK_f},{"Status",SDLK_h},{"Quit",SDLK_ESCAPE}};
 if(front_requested){buttons[6].label="No VSync";buttons[6].key=SDLK_UNKNOWN;buttons[9].label="Full screen";buttons[9].key=SDLK_UNKNOWN;}
 auto buttonRect=[&](int index,int w,int h){int cols=std::max(1,w/130),rows=(int(std::size(buttons))+cols-1)/cols,bw=w/cols;return SDL_Rect{index%cols*bw+3,h-rows*44+index/cols*44+3,bw-6,38};};
 auto font=TTF_OpenFont("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",18);
 for(auto& button:buttons)if(font){auto surface=TTF_RenderUTF8_Blended(font,button.label,SDL_Color{255,255,255,255});if(surface){button.w=surface->w;button.h=surface->h;button.text=SDL_CreateTextureFromSurface(renderer,surface);SDL_FreeSurface(surface);}}
 bool controls=true;auto controls_until=Clock::now()+std::chrono::seconds(4);
 SDL_Texture *texture=nullptr,*overlay=nullptr;int tw=0,th=0,ow=0,oh=0;
 SDL_DisplayMode mode{};SDL_GetCurrentDisplayMode(SDL_GetWindowDisplayIndex(window),&mode);
 if(!max_updates)max_updates=std::clamp(mode.refresh_rate,60,240);
 const auto update_period=std::chrono::microseconds(1000000/max_updates);
 auto next_update=Clock::now();
 vrx::PreviewMailbox mailbox;vrx::PreviewMailbox::Image display;
 vrx::Receiver rx([](const uint8_t*,int,int){});
 rx.set_frame_sink([&](const kp::Frame& frame){
  if(mailbox.push(frame)){SDL_Event wake{};wake.type=SDL_USEREVENT;SDL_PushEvent(&wake);}
 });
 auto start=[&](){int rc=rx.start(cfg);if(rc)std::cerr<<"Receiver start: "<<birriasdr_strerror(rc)<<std::endl;return rc==0;};
 bool running=start(),quit=!running,dirty=true;int result=running?0:1;
 // Periodic USB control transfers must not stall the display thread.
 std::jthread gain_worker([&](std::stop_token stop){while(!stop.stop_requested()){rx.protect_gain();std::this_thread::sleep_for(std::chrono::milliseconds(250));}});
 auto begin=Clock::now(),report=begin;double wait_ms=0,present_fps=0;unsigned presented=0;bool visible_frame=false;
 int ui_step=0;const bool initial_stretch=stretch,initial_partial=cfg.low_latency,initial_full=fullscreen;const int initial_diversity=cfg.diversity;
 SDL_ShowCursor(SDL_ENABLE);
 while(!quit&&!interrupted){
  SDL_Event event;
  auto event_begin=Clock::now();bool have_event=SDL_WaitEventTimeout(&event,1);metrics.event_wait.add(elapsed(event_begin));
  if(have_event)do{
   if(event.type==SDL_QUIT)quit=true;
   if(event.type==SDL_WINDOWEVENT)dirty=true;
   if(event.type==SDL_MOUSEMOTION||event.type==SDL_MOUSEBUTTONDOWN){
    bool was_visible=controls;controls=true;controls_until=Clock::now()+std::chrono::seconds(4);SDL_ShowCursor(SDL_ENABLE);
    if(!front_requested||!was_visible||event.type==SDL_MOUSEBUTTONDOWN)dirty=true;
    if(event.type==SDL_MOUSEBUTTONDOWN&&event.button.button==SDL_BUTTON_LEFT&&was_visible){
     int w,h,ww,wh;SDL_GetRendererOutputSize(renderer,&w,&h);SDL_GetWindowSize(window,&ww,&wh);
     SDL_Point point{event.button.x*w/std::max(1,ww),event.button.y*h/std::max(1,wh)};
     for(size_t i=0;i<std::size(buttons);i++){auto rect=buttonRect(int(i),w,h);if(SDL_PointInRect(&point,&rect)){event.type=SDL_KEYDOWN;event.key.repeat=0;event.key.keysym.sym=buttons[i].key;break;}}
    }
   }
   if(event.type!=SDL_KEYDOWN||event.key.repeat)continue;
   auto key=event.key.keysym.sym;bool restart=false;
   if(key==SDLK_ESCAPE||key==SDLK_q)quit=true;
   if(key==SDLK_f&&!front_requested){fullscreen=!fullscreen;SDL_SetWindowFullscreen(window,fullscreen?SDL_WINDOW_FULLSCREEN_DESKTOP:0);SDL_ShowCursor(controls||!fullscreen?SDL_ENABLE:SDL_DISABLE);}
   if(key==SDLK_a)stretch=!stretch;
   if(key==SDLK_h)hud=!hud;
   if(key==SDLK_l){cfg.low_latency=!cfg.low_latency;restart=true;}
   if(key==SDLK_v&&!front_requested){bool next=!vsync;if(SDL_RenderSetVSync(renderer,next)==0)vsync=next;else std::cerr<<SDL_GetError()<<'\n';}
   if(key==SDLK_d){cfg.diversity=(cfg.diversity+1)%4;restart=true;}
   if(key==SDLK_c){cfg.comb=!cfg.comb;restart=true;}
   if(key==SDLK_RIGHT||key==SDLK_LEFT){auto hz=std::clamp<int64_t>(int64_t(cfg.frequency)+(key==SDLK_RIGHT?1000000:-1000000),5362000000LL,5945000000LL);if(rx.tune(hz)==0)cfg.frequency=hz;}
   if(key==SDLK_LEFTBRACKET||key==SDLK_RIGHTBRACKET){int gain=std::clamp(cfg.lpf+(key==SDLK_RIGHTBRACKET?1:-1),0,15);if(rx.gain(gain)==0)cfg.lpf=gain;}
   if(restart){rx.stop();mailbox.clear();visible_frame=false;
#ifdef VRX_DRM_FRONT_BUFFER
    if(front)front->blank();
#endif
running=start();if(!running){result=1;quit=true;}}
   dirty=true;
  }while(SDL_PollEvent(&event));
  bool fresh=false;
  if(front_requested||Clock::now()>=next_update){auto copy_begin=Clock::now();if(mailbox.take(display)){metrics.mailbox.add(elapsed(copy_begin));fresh=true;next_update=Clock::now()+update_period;}}
  if(fresh){
   auto upload_begin=Clock::now();
   #ifdef VRX_DRM_FRONT_BUFFER
   if(front){try{front->upload(display);}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;result=1;break;}}
   else
#endif
   {
   if(tw!=display.w||th!=display.h){SDL_DestroyTexture(texture);tw=display.w;th=display.h;texture=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_STREAMING,tw,th);if(texture)SDL_SetTextureBlendMode(texture,SDL_BLENDMODE_NONE);}
   SDL_Rect changed{0,display.y0,tw,display.y1-display.y0};
   if(!texture||SDL_UpdateTexture(texture,&changed,display.pixels.data()+size_t(display.y0)*tw*4,tw*4)){std::cerr<<SDL_GetError()<<'\n';result=1;break;}
   }
   metrics.upload.add(elapsed(upload_begin));
   visible_frame=true;if(!front_requested)dirty=true;
   if(front_requested){wait_ms=std::chrono::duration<double,std::milli>(Clock::now()-display.time).count();metrics.latest_age.add(wait_ms);metrics.oldest_age.add(elapsed(display.oldest));presented++;}
  }
  auto now=Clock::now();if(controls&&now>controls_until){controls=false;dirty=true;if(fullscreen)SDL_ShowCursor(SDL_DISABLE);}
  if(ui_test&&ui_step<6&&std::chrono::duration<double>(now-begin).count()>ui_step+1){
   const int sequence[]={8,7,4,front_requested?8:9,10,11};int w,h,ww,wh;SDL_GetRendererOutputSize(renderer,&w,&h);SDL_GetWindowSize(window,&ww,&wh);
   auto rect=buttonRect(sequence[ui_step++],w,h);SDL_Event click{};click.type=SDL_MOUSEBUTTONDOWN;click.button.button=SDL_BUTTON_LEFT;click.button.x=(rect.x+rect.w/2)*ww/w;click.button.y=(rect.y+rect.h/2)*wh/h;SDL_PushEvent(&click);
  }
  if(seconds>0&&std::chrono::duration<double>(now-begin).count()>=seconds)break;
  if(visible_frame&&now-display.time>std::chrono::seconds(2)){visible_frame=false;dirty=true;
#ifdef VRX_DRM_FRONT_BUFFER
   if(front)front->blank();
#endif
  }
  if(now-report>=std::chrono::seconds(1)){
   present_fps=presented/std::chrono::duration<double>(now-report).count();presented=0;report=now;
   auto s=rx.stats();
   char line[512];snprintf(line,sizeof(line),"%s | %.0f MHz | %s | decode %.1f fps / update %.1f Hz | CPU wait %.1f ms | %s | gain %d | %s%s | %s",front_requested?"FRONT BUFFER":(direct?"DIRECT HDMI":"DESKTOP"),cfg.frequency/1e6,modes[cfg.diversity],s.decoder_fps,present_fps,wait_ms,s.locked?"LOCK":"NO SYNC",s.gain_lpf,stretch?"stretch":"4:3",vsync?" vsync":" immediate",cfg.low_latency?"STRIPS":"FULL");
   SDL_SetWindowTitle(window,line);std::cout<<line<<" | partial="<<cfg.low_latency<<" max_updates="<<(front_requested?0:max_updates)<<" iq_ms="<<s.iq_queue_ms<<" video_ms="<<s.decode_queue_ms<<" recovery="<<s.recoveries<<std::endl;
   metrics.report(std::cout,front_requested?"DRM_FRONT_BUFFER":backend,gpu_probe);
   SDL_DestroyTexture(overlay);overlay=nullptr;
   if(font){std::string text=std::string(line)+"\nF full | A aspect | D diversity | C comb | V vsync | L partial/full | H hide | arrows tune | [ ] gain | Esc quit\nCPU wait = latest decoded rows to render submission, NOT glass-to-glass latency";auto surface=TTF_RenderUTF8_Blended_Wrapped(font,text.c_str(),SDL_Color{255,255,255,255},950);if(surface){ow=surface->w;oh=surface->h;overlay=SDL_CreateTextureFromSurface(renderer,surface);SDL_FreeSurface(surface);}}
   dirty=true;
  }
  if(dirty){
   auto draw_begin=Clock::now();
   int w,h;SDL_GetRendererOutputSize(renderer,&w,&h);SDL_SetRenderDrawColor(renderer,0,0,0,front_requested?0:255);SDL_RenderClear(renderer);
#ifdef VRX_DRM_FRONT_BUFFER
   if(front){try{front->layout(stretch);}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;result=1;break;}}
#endif
   if(texture&&visible_frame){SDL_Rect dst{0,0,w,h};if(!stretch){if(w*3>h*4){dst.w=h*4/3;dst.x=(w-dst.w)/2;}else{dst.h=w*3/4;dst.y=(h-dst.h)/2;}}SDL_RenderCopy(renderer,texture,nullptr,&dst);}
   if(hud&&overlay){SDL_SetRenderDrawColor(renderer,0,0,0,255);SDL_Rect bg{0,0,w,oh+12};SDL_RenderFillRect(renderer,&bg);float scale=std::min(1.f,float(w-12)/std::max(1,ow));SDL_Rect dst{6,6,int(ow*scale),int(oh*scale)};SDL_RenderCopy(renderer,overlay,nullptr,&dst);}
   if(controls)for(size_t i=0;i<std::size(buttons);i++){
    auto rect=buttonRect(int(i),w,h);SDL_SetRenderDrawColor(renderer,28,40,54,255);SDL_RenderFillRect(renderer,&rect);SDL_SetRenderDrawColor(renderer,100,130,160,255);SDL_RenderDrawRect(renderer,&rect);
    auto& button=buttons[i];if(button.text){SDL_Rect label{rect.x+(rect.w-button.w)/2,rect.y+(rect.h-button.h)/2,button.w,button.h};SDL_RenderCopy(renderer,button.text,nullptr,&label);}
   }
   SDL_RenderFlush(renderer);
#ifdef VRX_DRM_FRONT_BUFFER
   if(front)front->flush();
#endif
   metrics.draw.add(elapsed(draw_begin));
   if(gpu_probe&&gpu_finish){auto gpu_begin=Clock::now();gpu_finish();metrics.gpu_wait.add(elapsed(gpu_begin));}
   if(fresh&&!front_requested)wait_ms=std::chrono::duration<double,std::milli>(Clock::now()-display.time).count();
   if(fresh&&!front_requested){metrics.latest_age.add(wait_ms);metrics.oldest_age.add(elapsed(display.oldest));}
   if(!front_requested){auto swap_begin=Clock::now();SDL_RenderPresent(renderer);metrics.present.add(elapsed(swap_begin));if(fresh)presented++;}
   dirty=false;
  }
 }
 if(ui_test){bool ok=ui_step==6&&(front_requested?stretch==initial_stretch:stretch!=initial_stretch)&&cfg.low_latency!=initial_partial&&cfg.diversity==(initial_diversity+1)%4&&(front_requested?fullscreen==initial_full:fullscreen!=initial_full)&&!hud;std::cout<<"Mouse UI test: "<<(ok?"PASS":"FAIL")<<std::endl;if(!ok)result=1;}
 gain_worker.request_stop();gain_worker.join();rx.stop();SDL_DestroyTexture(texture);SDL_DestroyTexture(overlay);for(auto& button:buttons)SDL_DestroyTexture(button.text);if(font)TTF_CloseFont(font);
#ifdef VRX_DRM_FRONT_BUFFER
 if(front){front.reset();renderer=bootstrap;}
#endif
 SDL_DestroyRenderer(renderer);SDL_DestroyWindow(window);TTF_Quit();SDL_Quit();return result;
}
