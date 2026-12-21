// SPDX-License-Identifier: GPL-2.0-only
#include "receiver.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <csignal>
#include <iostream>
#include <poll.h>
#include <unistd.h>
#include <jpeglib.h>
#include <sstream>
#include <chrono>
#include <iomanip>
#include <fstream>
using Clock=std::chrono::steady_clock;
volatile std::sig_atomic_t interrupted=0;
void signal_stop(int){interrupted=1;}
std::string quote(const std::string& s){std::string r="\"";for(unsigned char c:s){if(c=='"'||c=='\\')r+='\\';if(c>=32)r+=static_cast<char>(c);}return r+'"';}
struct Image {std::vector<uint8_t> pixels;int width=0,height=0;};
int main(int argc,char** argv){
 vrx::Config c;std::string audio_path;double seconds=0;int max_fps=60,quality=82;
 try {
 for(int i=1;i<argc;i++){
  std::string a=argv[i];auto value=[&](){if(++i>=argc)throw std::runtime_error("missing option value");return std::string(argv[i]);};
  if(a=="--frequency")c.frequency=std::stoull(value());
  else if(a=="--rate")c.rate=std::stoi(value());
  else if(a=="--gain")c.lpf=std::stoi(value());
  else if(a=="--chain")c.chain=std::stoi(value());
  else if(a=="--diversity")c.diversity=std::stoi(value());
  else if(a=="--fps")max_fps=std::stoi(value());
  else if(a=="--quality")quality=std::stoi(value());
  else if(a=="--no-agc")c.auto_gain=false;
  else if(a=="--low-latency")c.low_latency=true;
  else if(a=="--gain-follow")c.gain_follow=true;
  else if(a=="--audio")c.audio=std::stoi(value());
  else if(a=="--audio-pcm")audio_path=value();
  else if(a=="--no-comb")c.comb=false;
  else if(a=="--hdz")c.hdz=true;
  else if(a=="--narrow")c.narrow=true;
  else if(a=="--replay")c.replay=value();
  else if(a=="--seconds")seconds=std::stod(value());
  else throw std::runtime_error("unknown option: "+a);
 }
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 2;}
 if(c.hdz||c.diversity)c.rate=40000000;
 if((max_fps!=30&&max_fps!=60&&max_fps!=120)||quality<50||quality>95)return 2;
 signal(SIGINT,signal_stop);signal(SIGTERM,signal_stop);signal(SIGPIPE,SIG_IGN);
 std::mutex mutex;std::condition_variable ready;Image latest;bool pending=false;std::atomic<bool> done{false};
 auto next_frame=Clock::now();
 const auto period=std::chrono::nanoseconds(1000000000/max_fps);
 std::atomic<uint64_t> jpeg_frames{0},skipped_frames{0};
 double jpeg_fps=0;uint64_t previous_jpegs=0;auto fps_time=Clock::now();
 vrx::Receiver receiver([&](const uint8_t* pixels,int width,int height){
  auto now=Clock::now();if(now+period/4<next_frame)return;next_frame=std::max(next_frame+period,now);
  {std::lock_guard l(mutex);if(pending)skipped_frames++;latest={std::vector<uint8_t>(pixels,pixels+width*height*4),width,height};pending=true;}
  ready.notify_one();
 });
 if(c.audio<0||c.audio>2)return 2;
 std::ofstream audio_file;
 if(!audio_path.empty()){audio_file.open(audio_path,std::ios::binary);if(!audio_file)return 2;}
 if(c.audio)receiver.set_audio_sink([&](const int16_t* p,size_t n){if(audio_file.is_open())audio_file.write(reinterpret_cast<const char*>(p),n*sizeof(*p));});
 int rc=receiver.start(c);
 if(rc){std::cerr<<"{\"error\":"<<quote(birriasdr_strerror(rc))<<",\"running\":false}\n";return 1;}
 std::thread writer([&]{
  while(!done){Image image;
   {std::unique_lock l(mutex);ready.wait(l,[&]{return pending||done;});if(done)break;image=std::move(latest);pending=false;}
   jpeg_compress_struct enc{};jpeg_error_mgr err{};enc.err=jpeg_std_error(&err);jpeg_create_compress(&enc);
   unsigned char* memory=nullptr;unsigned long length=0;jpeg_mem_dest(&enc,&memory,&length);
   enc.image_width=image.width;enc.image_height=image.height;enc.input_components=4;enc.in_color_space=JCS_EXT_RGBX;
   jpeg_set_defaults(&enc);enc.dct_method=JDCT_IFAST;jpeg_set_quality(&enc,quality,TRUE);jpeg_start_compress(&enc,TRUE);
   while(enc.next_scanline<enc.image_height){JSAMPROW row=image.pixels.data()+enc.next_scanline*image.width*4;jpeg_write_scanlines(&enc,&row,1);}
   jpeg_finish_compress(&enc);
   uint8_t header[8]={'J','P','G','1',static_cast<uint8_t>(length),static_cast<uint8_t>(length>>8),static_cast<uint8_t>(length>>16),static_cast<uint8_t>(length>>24)};
   bool ok=fwrite(header,1,8,stdout)==8 && fwrite(memory,1,length,stdout)==length && fflush(stdout)==0;
   if(ok)jpeg_frames++;
   free(memory);jpeg_destroy_compress(&enc);if(!ok){done=true;interrupted=1;}
  }
 });
 auto start=Clock::now(),report=start;std::string input;
 bool stdin_open=true;
 while(!interrupted){
  auto now=Clock::now();receiver.protect_gain();auto s=receiver.stats();
  if(now>=report){
   double dt=std::chrono::duration<double>(now-fps_time).count();auto sent=jpeg_frames.load();
   if(dt>0.3){jpeg_fps=(sent-previous_jpegs)/dt;previous_jpegs=sent;fps_time=now;}
   std::cerr<<std::fixed<<std::setprecision(3)<<"{\"running\":"<<(s.running?"true":"false")<<",\"locked\":"<<(s.locked?"true":"false")
    <<",\"samples\":"<<s.samples<<",\"frames\":"<<s.frames<<",\"drops\":"<<s.drops<<",\"recoveries\":"<<s.recoveries
    <<",\"frequency\":"<<s.frequency<<",\"dbfs\":"<<s.dbfs<<",\"clip\":"<<s.clip<<",\"msps\":"<<s.msps
    <<",\"iq_queue_ms\":"<<s.iq_queue_ms<<",\"iq_queue_peak_ms\":"<<s.iq_queue_peak_ms<<",\"dsp_block_ms\":"<<s.dsp_block_ms<<",\"dsp_peak_ms\":"<<s.dsp_peak_ms<<",\"audio_input_drops\":"<<s.audio_input_drops<<",\"gain_lna\":"<<s.gain_lna<<",\"gain_lpf\":"<<s.gain_lpf<<",\"gain_reductions\":"<<s.gain_reductions

 <<",\"decode_queue_ms\":"<<s.decode_queue_ms<<",\"decode_queue_peak_ms\":"<<s.decode_queue_peak_ms<<",\"decode_block_ms\":"<<s.decode_block_ms<<",\"decode_peak_ms\":"<<s.decode_peak_ms<<",\"decode_drops\":"<<s.decode_drops<<",\"known_lost_samples\":"<<s.known_lost_samples<<",\"lines_lost\":"<<s.lines_lost<<",\"analog_resets\":"<<s.analog_resets<<",\"dsp_nice\":"<<s.dsp_nice<<",\"decode_nice\":"<<s.decode_nice<<",\"cpu_reapplied\":"<<s.cpu_reapplied
     <<",\"jpeg_fps\":"<<jpeg_fps<<",\"decoder_fps\":"<<s.decoder_fps<<",\"jpeg_skipped\":"<<skipped_frames.load()
    <<",\"diversity\":"<<s.diversity<<",\"rssi_a\":"<<s.rssi_a<<",\"rssi_b\":"<<s.rssi_b<<",\"clip_a\":"<<s.clip_a<<",\"clip_b\":"<<s.clip_b
    <<",\"snr_a\":"<<s.snr_a<<",\"snr_b\":"<<s.snr_b<<",\"b_share\":"<<s.b_share<<",\"coherence\":"<<s.coherence<<",\"lag\":"<<s.lag<<",\"active_chain\":"<<s.active_chain<<",\"switches\":"<<s.switches
    <<",\"colour\":"<<(s.colour?"true":"false")<<",\"burst_error\":"<<s.burst_error
    <<",\"lock\":"<<s.lock<<",\"standard\":"<<quote(s.standard)<<",\"width\":"<<s.width<<",\"height\":"<<s.height<<",\"error\":"<<quote(s.error)<<"}\n";
   report=now+std::chrono::milliseconds(400);
  }
  if(!s.running){rc=s.error.empty()?0:1;break;}
  if(seconds>0&&std::chrono::duration<double>(now-start).count()>=seconds)break;
  pollfd fd{stdin_open?STDIN_FILENO:-1,POLLIN,0};
  if(poll(&fd,1,100)>0){
   char buf[256];ssize_t n=read(STDIN_FILENO,buf,sizeof(buf));
   if(n<=0){stdin_open=false;continue;}
   input.append(buf,n);
   if(input.size()>4096){input.clear();continue;}
   size_t end;
   while((end=input.find('\n'))!=std::string::npos){
    std::istringstream command(input.substr(0,end));input.erase(0,end+1);std::string op;uint64_t value;command>>op;
    int result=0;
    if(op=="stop")interrupted=1;
    else if(command>>value){if(op=="tune")result=receiver.tune(value);else if(op=="gain")result=receiver.gain(static_cast<int>(value));}
    if(result)std::cerr<<"{\"command_error\":"<<quote(birriasdr_strerror(result))<<"}\n";
   }
  }
 }
 receiver.stop();done=true;ready.notify_all();writer.join();return rc;
}
