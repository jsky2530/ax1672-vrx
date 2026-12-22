// SPDX-License-Identifier: GPL-2.0-only
// SDL's OpenGL ES renderer uploads RGBA directly; no JPEG, HTTP or frame FIFO.
#include "receiver.h"
#include <SDL.h>
#include <SDL_ttf.h>
#include <csignal>
#include <cstdio>
#include <iostream>
#include <memory>
#include <algorithm>

using Clock=std::chrono::steady_clock;
static constexpr const char* modes[]={"Single","RSSI","Best","MRC"};
static volatile std::sig_atomic_t interrupted=0;
static void interrupt(int){interrupted=1;}
struct Image {std::vector<uint8_t> pixels;int w=0,h=0;Clock::time_point time;};
int main(int argc,char**argv){
 vrx::Config cfg;cfg.frequency=5805000000ULL;cfg.rate=40000000;cfg.diversity=2;cfg.lpf=4;
 bool fullscreen=true,stretch=false,vsync=false,hud=true;double seconds=0;
 try {for(int i=1;i<argc;i++){
  std::string arg=argv[i];auto value=[&](){if(++i==argc)throw std::runtime_error("missing value");return std::string(argv[i]);};
  if(arg=="--frequency")cfg.frequency=std::stoull(value());
  else if(arg=="--gain")cfg.lpf=std::stoi(value());
  else if(arg=="--diversity")cfg.diversity=std::stoi(value());
  else if(arg=="--chain")cfg.chain=std::stoi(value());
  else if(arg=="--replay")cfg.replay=value();
  else if(arg=="--seconds")seconds=std::stod(value());
  else if(arg=="--windowed")fullscreen=false;
  else if(arg=="--stretch")stretch=true;
  else if(arg=="--vsync")vsync=true;
  else if(arg=="--no-comb")cfg.comb=false;
  else if(arg=="--help"){std::cout<<"AX1672 monitor: --frequency Hz --gain 0..15 --diversity 0..3 --chain 0|1 --windowed --stretch --vsync --no-comb --replay file --seconds N\nKeys: F fullscreen, A aspect/stretch, D diversity, C comb, V vsync, H HUD, arrows frequency +/-1 MHz, [ ] gain, Esc quit\n";return 0;}
  else throw std::runtime_error("unknown option: "+arg);
 }
 if(cfg.frequency<5362000000ULL||cfg.frequency>5945000000ULL||cfg.lpf<0||cfg.lpf>15||cfg.diversity<0||cfg.diversity>3||cfg.chain<0||cfg.chain>1||seconds<0)throw std::runtime_error("invalid option range");
 }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 2;}
 signal(SIGINT,interrupt);signal(SIGTERM,interrupt);
 SDL_SetHint(SDL_HINT_RENDER_DRIVER,"opengles2");
 if(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_EVENTS)||TTF_Init()){std::cerr<<SDL_GetError()<<' '<<TTF_GetError()<<'\n';return 1;}
 auto window=SDL_CreateWindow("AX1672 Native",SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,960,720,SDL_WINDOW_RESIZABLE|(fullscreen?SDL_WINDOW_FULLSCREEN_DESKTOP:0));
 auto renderer=window?SDL_CreateRenderer(window,-1,SDL_RENDERER_ACCELERATED|(vsync?SDL_RENDERER_PRESENTVSYNC:0)):nullptr;
 if(!renderer){std::cerr<<"GPU renderer unavailable: "<<SDL_GetError()<<'\n';SDL_DestroyWindow(window);TTF_Quit();SDL_Quit();return 1;}
 SDL_RendererInfo info{};SDL_GetRendererInfo(renderer,&info);std::cout<<"renderer="<<info.name<<" vsync="<<vsync<<std::endl;
 if(auto getString=reinterpret_cast<const unsigned char*(*)(unsigned int)>(SDL_GL_GetProcAddress("glGetString"))){auto name=getString(0x1F01);if(name)std::cout<<"GL_RENDERER="<<name<<std::endl;}
 auto font=TTF_OpenFont("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",18);
 SDL_Texture *texture=nullptr,*overlay=nullptr;int tw=0,th=0,ow=0,oh=0;
 std::mutex mutex;Image latest,display;bool pending=false;uint64_t replaced=0;
 vrx::Receiver rx([&](const uint8_t*p,int w,int h){
  std::lock_guard lock(mutex);if(pending)replaced++;
  latest.pixels.assign(p,p+size_t(w)*h*4);latest.w=w;latest.h=h;latest.time=Clock::now();pending=true;
 });
 auto start=[&](){int rc=rx.start(cfg);if(rc)std::cerr<<"Receiver start: "<<birriasdr_strerror(rc)<<std::endl;return rc==0;};
 bool running=start(),quit=!running,dirty=true;int result=running?0:1;
 // Periodic USB control transfers must not stall the display thread.
 std::jthread gain_worker([&](std::stop_token stop){while(!stop.stop_requested()){rx.protect_gain();std::this_thread::sleep_for(std::chrono::milliseconds(250));}});
 auto begin=Clock::now(),report=begin;double wait_ms=0,present_fps=0;unsigned presented=0;bool visible_frame=false;
 SDL_ShowCursor(fullscreen?SDL_DISABLE:SDL_ENABLE);
 while(!quit&&!interrupted){
  SDL_Event event;
  if(SDL_WaitEventTimeout(&event,2))do{
   if(event.type==SDL_QUIT)quit=true;
   if(event.type==SDL_WINDOWEVENT)dirty=true;
   if(event.type!=SDL_KEYDOWN||event.key.repeat)continue;
   auto key=event.key.keysym.sym;bool restart=false;
   if(key==SDLK_ESCAPE||key==SDLK_q)quit=true;
   if(key==SDLK_f){fullscreen=!fullscreen;SDL_SetWindowFullscreen(window,fullscreen?SDL_WINDOW_FULLSCREEN_DESKTOP:0);SDL_ShowCursor(fullscreen?SDL_DISABLE:SDL_ENABLE);}
   if(key==SDLK_a)stretch=!stretch;
   if(key==SDLK_h)hud=!hud;
   if(key==SDLK_v){bool next=!vsync;if(SDL_RenderSetVSync(renderer,next)==0)vsync=next;else std::cerr<<SDL_GetError()<<'\n';}
   if(key==SDLK_d){cfg.diversity=(cfg.diversity+1)%4;restart=true;}
   if(key==SDLK_c){cfg.comb=!cfg.comb;restart=true;}
   if(key==SDLK_RIGHT||key==SDLK_LEFT){auto hz=std::clamp<int64_t>(int64_t(cfg.frequency)+(key==SDLK_RIGHT?1000000:-1000000),5362000000LL,5945000000LL);if(rx.tune(hz)==0)cfg.frequency=hz;}
   if(key==SDLK_LEFTBRACKET||key==SDLK_RIGHTBRACKET){int gain=std::clamp(cfg.lpf+(key==SDLK_RIGHTBRACKET?1:-1),0,15);if(rx.gain(gain)==0)cfg.lpf=gain;}
   if(restart){rx.stop();{std::lock_guard lock(mutex);pending=false;}visible_frame=false;running=start();if(!running){result=1;quit=true;}}
   dirty=true;
  }while(SDL_PollEvent(&event));
  bool fresh=false;
  {std::lock_guard lock(mutex);if(pending){std::swap(display,latest);pending=false;fresh=true;}}
  if(fresh){
   if(tw!=display.w||th!=display.h){SDL_DestroyTexture(texture);tw=display.w;th=display.h;texture=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_STREAMING,tw,th);if(texture)SDL_SetTextureBlendMode(texture,SDL_BLENDMODE_NONE);}
   if(!texture||SDL_UpdateTexture(texture,nullptr,display.pixels.data(),tw*4)){std::cerr<<SDL_GetError()<<'\n';result=1;break;}
   visible_frame=true;dirty=true;
  }
  auto now=Clock::now();if(seconds>0&&std::chrono::duration<double>(now-begin).count()>=seconds)break;
  if(visible_frame&&now-display.time>std::chrono::seconds(2)){visible_frame=false;dirty=true;}
  if(now-report>=std::chrono::seconds(1)){
   present_fps=presented/std::chrono::duration<double>(now-report).count();presented=0;report=now;
   auto s=rx.stats();uint64_t dropped;{std::lock_guard lock(mutex);dropped=replaced;}
   char line[512];snprintf(line,sizeof(line),"%.0f MHz | %s | decode %.1f / submit %.1f fps | CPU wait %.1f ms | %s | gain %d | %s%s",cfg.frequency/1e6,modes[cfg.diversity],s.decoder_fps,present_fps,wait_ms,s.locked?"LOCK":"NO SYNC",s.gain_lpf,stretch?"stretch":"4:3",vsync?" vsync":" immediate");
   SDL_SetWindowTitle(window,line);std::cout<<line<<" | replaced="<<dropped<<" iq_ms="<<s.iq_queue_ms<<" video_ms="<<s.decode_queue_ms<<" recovery="<<s.recoveries<<std::endl;
   SDL_DestroyTexture(overlay);overlay=nullptr;
   if(font){std::string text=std::string(line)+"\nF full | A aspect | D diversity | C comb | V vsync | H hide | arrows tune | [ ] gain | Esc quit\nCPU wait = decoded frame to render submission, NOT glass-to-glass latency";auto surface=TTF_RenderUTF8_Blended_Wrapped(font,text.c_str(),SDL_Color{255,255,255,255},950);if(surface){ow=surface->w;oh=surface->h;overlay=SDL_CreateTextureFromSurface(renderer,surface);SDL_FreeSurface(surface);}}
   dirty=true;
  }
  if(dirty){
   int w,h;SDL_GetRendererOutputSize(renderer,&w,&h);SDL_SetRenderDrawColor(renderer,0,0,0,255);SDL_RenderClear(renderer);
   if(texture&&visible_frame){SDL_Rect dst{0,0,w,h};if(!stretch){if(w*3>h*4){dst.w=h*4/3;dst.x=(w-dst.w)/2;}else{dst.h=w*3/4;dst.y=(h-dst.h)/2;}}SDL_RenderCopy(renderer,texture,nullptr,&dst);}
   if(hud&&overlay){SDL_SetRenderDrawColor(renderer,0,0,0,255);SDL_Rect bg{0,0,w,oh+12};SDL_RenderFillRect(renderer,&bg);float scale=std::min(1.f,float(w-12)/std::max(1,ow));SDL_Rect dst{6,6,int(ow*scale),int(oh*scale)};SDL_RenderCopy(renderer,overlay,nullptr,&dst);}
   if(fresh)wait_ms=std::chrono::duration<double,std::milli>(Clock::now()-display.time).count();
   SDL_RenderPresent(renderer);if(fresh)presented++;dirty=false;
  }
 }
 gain_worker.request_stop();gain_worker.join();rx.stop();SDL_DestroyTexture(texture);SDL_DestroyTexture(overlay);if(font)TTF_CloseFont(font);SDL_DestroyRenderer(renderer);SDL_DestroyWindow(window);TTF_Quit();SDL_Quit();return result;
}
