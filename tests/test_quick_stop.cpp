#include "receiver.h"
#include <cassert>
#include <iostream>
int main(int argc,char**argv){
 if(argc!=2){std::cerr<<"Usage: test_quick_stop --hardware | replay.cs16\n";return 2;}
 vrx::Config config;config.frequency=5805000000ULL;config.rate=40000000;config.diversity=2;
 if(std::string(argv[1])!="--hardware")config.replay=argv[1];
 vrx::Receiver receiver([](const uint8_t*,int,int){});
 for(int i=0;i<20;i++){
  assert(receiver.start(config)==0);
  // Include both idle cancellation and cancellation during USB startup.
  if(i%4)std::this_thread::sleep_for(std::chrono::milliseconds(i%4));
  receiver.stop();assert(!receiver.stats().running);
  std::cout<<"stop "<<i+1<<" OK"<<std::endl;
 }
 std::cout<<"PASS: 20 immediate/early stop-start cycles\n";
}
