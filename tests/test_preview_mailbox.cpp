#include "preview_mailbox.h"
#include <cassert>
#include <iostream>
int main(){
 vrx::PreviewMailbox box;vrx::PreviewMailbox::Image out;
 std::vector<uint8_t> pixels(4*6*4,1);
 auto send=[&](int lo,int hi,uint8_t value){std::fill(pixels.begin()+lo*16,pixels.begin()+hi*16,value);kp::Frame frame{pixels.data(),4,6,lo,hi,{}};return box.push(frame);};
 assert(!box.take(out));assert(send(0,2,2));assert(!send(2,4,3));
 assert(box.take(out));assert(out.y0==0&&out.y1==6);assert(out.pixels[0]==2&&out.pixels[32]==3&&out.pixels[64]==0);
 assert(send(4,6,4));assert(box.take(out));assert(out.y0==4&&out.y1==6&&out.pixels[0]==2&&out.pixels[80]==4);
 // Cross a field boundary while the renderer is stalled; no row update is lost.
 send(0,2,5);send(2,6,6);send(0,2,7);assert(box.take(out));assert(out.pixels[0]==7&&out.pixels[80]==6);
 assert(!box.take(out));box.clear();send(0,2,8);assert(box.take(out));assert(out.y0==0&&out.y1==6&&out.pixels[80]==0);
 std::cout<<"PASS: partial rows, coalescing, field boundary and reset\n";
}
