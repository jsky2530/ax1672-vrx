#include "receiver.h"
#include <cassert>
#include <chrono>
#include <iostream>
#include <thread>
int main(int argc,char** argv){
 assert(argc>=2);vrx::Config config;config.replay=argv[1];config.rate=40000000;config.hold_torn=true;
 if(argc>2){config.diversity=std::stoi(argv[2]);config.hdz=true;}
 std::atomic<unsigned> frames{0},layers{0};vrx::Receiver rx([&](const uint8_t*,int,int){frames++;});
 rx.set_frame_sink([&](const kp::Frame& f){assert(f.width>0&&f.height>0&&f.data);if(f.layer)layers++;});
 assert(rx.start(config)==0);std::this_thread::sleep_for(std::chrono::milliseconds(700));rx.request_spectrum();std::this_thread::sleep_for(std::chrono::milliseconds(2200));
 auto stats=rx.stats();auto spectrum=rx.spectrum();
 if(!config.hdz){assert(rx.watch_system(1)==0);std::this_thread::sleep_for(std::chrono::milliseconds(150));assert(rx.watch_system(0)==0);auto before=frames.load();std::this_thread::sleep_for(std::chrono::milliseconds(700));assert(frames>before+10);}
 rx.stop();std::cout<<"frames="<<frames<<" decoder="<<stats.decoder_fps<<" drops="<<stats.drops<<" hdz_drops="<<stats.hdz_drops<<" hdz_load="<<stats.hdz_load<<" mode="<<stats.standard<<"\n"<<spectrum<<"\n";assert(frames>15);assert(spectrum.find("bins")!=std::string::npos);assert(spectrum.find("nan")==std::string::npos);assert(spectrum.find("inf")==std::string::npos);
}
