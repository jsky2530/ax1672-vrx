#include "receiver.h"
#include <cassert>
#include <iostream>
int main(int argc,char**argv){
 assert(argc==2);vrx::Config c;c.replay=argv[1];c.rate=40000000;c.diversity=3;
 std::atomic<unsigned> frames{0};vrx::Receiver rx([&](const uint8_t*,int w,int h){assert(w>0&&h>0);frames++;});
 for(int pass=0;pass<3;pass++){
  c.diversity=pass+1;unsigned before=frames;assert(rx.start(c)==0);std::this_thread::sleep_for(std::chrono::milliseconds(700));rx.request_spectrum();std::this_thread::sleep_for(std::chrono::milliseconds(1300));
  auto s=rx.stats();auto spectrum=rx.spectrum();rx.stop();
  std::cout<<"pass="<<pass<<" frames="<<frames-before<<" fps="<<s.decoder_fps<<" loss="<<s.known_lost_samples<<'\n';
  assert(frames>before+40);assert(spectrum.find("bins")!=std::string::npos);assert(spectrum.find("nan")==std::string::npos);
  before=frames;std::this_thread::sleep_for(std::chrono::milliseconds(50));assert(frames==before);
 }
 std::cout<<"PASS: chunked RSSI/Best/MRC replay, spectrum and repeated lifecycle\n";
}
