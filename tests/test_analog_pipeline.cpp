#include "receiver.h"
#include <cassert>
#include <iostream>
int main(int argc,char** argv){
 assert(argc==2||argc==3);const int stall_ms=argc==3?std::stoi(argv[2]):40;vrx::Config config;config.replay=argv[1];config.rate=40000000;config.low_latency=true;config.audio=1;
 std::atomic<unsigned> frames{0},pcm{0};std::atomic<bool> stall{true};
 vrx::Receiver rx([&](const uint8_t*,int,int){
  unsigned n=++frames;
  // Stall the real video consumer while RF demodulation continues independently.
  if(n==25&&stall.exchange(false))std::this_thread::sleep_for(std::chrono::milliseconds(stall_ms));
 });
 rx.set_audio_sink([&](const int16_t*,size_t n){pcm+=n;});
 assert(rx.start(config)==0);std::this_thread::sleep_for(std::chrono::seconds(3));
 auto s=rx.stats();rx.stop();
 std::cout<<"frames="<<frames<<" fps="<<s.decoder_fps<<" iq_drops="<<s.drops<<" decode_drops="<<s.decode_drops<<" lost_samples="<<s.known_lost_samples<<" lost_lines="<<s.lines_lost<<" resets="<<s.analog_resets<<" pcm="<<pcm<<'\n';
 assert(!stall&&frames>80&&pcm>48000);assert(s.decode_drops>0);if(stall_ms<100){assert(s.known_lost_samples>0&&s.lines_lost>0);}else assert(s.analog_resets>0);
 // Explicit stop/start must join every callback owner and discard old epochs.
 for(int i=0;i<3;i++){
  auto before=frames.load();assert(rx.start(config)==0);
  std::this_thread::sleep_for(std::chrono::milliseconds(700));rx.stop();assert(frames>before+10);
  auto stopped=frames.load();std::this_thread::sleep_for(std::chrono::milliseconds(30));assert(frames==stopped);
 }
 std::cout<<"PASS: slow consumer recovery, continuing audio, known loss, repeated lifecycle joins\n";
}
