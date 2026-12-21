#include "video.h"
#include "dvr_queue.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <vector>
#include <cmath>
static std::vector<uint64_t> run(const char* path,bool strips){
 std::ifstream input(path,std::ios::binary);assert(input);std::vector<uint64_t> hashes;std::vector<uint8_t> assembled;int callbacks=0,partials=0;bool early=false;std::unique_ptr<kp::DvrQueue> dvr;kp::PictureBuffer storage;
 kp::PictureOpts picture;picture.strips=strips;picture.comb=true;picture.smooth_lines=true;
 kp::FrontEnd frontend(40000000,0,[&](const kp::Frame& f){
  callbacks++;assert(f.times.t_first>0&&f.times.t_last>=f.times.t_first);assert(f.y0>=0&&f.y1<=f.height&&f.y1>f.y0);
  if(assembled.size()!=size_t(f.width)*f.height*4)assembled.assign(size_t(f.width)*f.height*4,0);
  f.copy_rows(assembled.data(),f.y0,f.y1);
  if(!f.finished()){partials++;early=true;return;}
  if(strips)assert(early);early=false;
  std::vector<uint8_t> full(assembled.size());f.copy_rows(full.data(),0,f.height);assert(full==assembled);
  if(!dvr){dvr=std::make_unique<kp::DvrQueue>(f.width,f.height);storage=std::make_shared<std::vector<uint8_t>>();}
  *storage=full;dvr->keep(f,storage,0);assert(dvr->waiting()==1);assert(*dvr->front()->rgbx==full);assert(dvr->front()->captured_ns>0);dvr->release();
  uint64_t hash=1469598103934665603ULL;for(auto x:full)hash=(hash^x)*1099511628211ULL;hashes.push_back(hash);
 },{},picture);
 std::vector<int16_t> raw(65536);std::vector<kp::cf> iq;std::vector<float> fm;uint64_t samples=0;
 for(int pass=0;pass<2;pass++){input.clear();input.seekg(0);while(input){input.read(reinterpret_cast<char*>(raw.data()),raw.size()*2);size_t n=input.gcount()/4;if(!n)break;iq.resize(n);for(size_t i=0;i<n;i++)iq[i]={raw[2*i]/32768.f,raw[2*i+1]/32768.f};samples+=n;frontend.demod(iq.data(),n,fm);frontend.decode(fm,1000+double(samples)/40000000);}}
 assert(hashes.size()>20);if(strips)assert(partials>int(hashes.size())*3);else assert(partials==0);
 std::cout<<"strips="<<strips<<" callbacks="<<callbacks<<" complete="<<hashes.size()<<" partial="<<partials<<'\n';return hashes;
}
int main(int argc,char** argv){assert(argc==2);auto full=run(argv[1],false),strips=run(argv[1],true);assert(full==strips);std::cout<<"PASS: strip reconstruction matches complete frames, DVR complete-frame queue, host-origin timestamps, callbacks before frame end\n";}
