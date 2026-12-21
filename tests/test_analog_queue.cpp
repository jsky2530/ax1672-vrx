#include "analog_queue.h"
#include <cassert>
#include <future>
#include <thread>
#include <iostream>
using Queue=vrx::AnalogQueue;
static void concurrent_loss_accounting(){
 Queue queue;auto fe=std::make_shared<kp::FrontEnd>(20000000,0,kp::FrameSink{});
 uint64_t received=0;
 std::thread reader([&]{Queue::Block b;while(queue.pop(b)){
  received+=b.samples.size()+b.lost;bool end=b.samples.empty();queue.recycle(std::move(b));if(end)break;
 }});
 for(int i=0;i<10000;i++){Queue::Block b;b.decoder=fe;b.epoch=1;b.samples=queue.blank();b.samples.assign(32,1);queue.push(std::move(b));}
 Queue::Block end;end.decoder=fe;end.epoch=1;queue.push(std::move(end));
 reader.join();queue.stop();assert(received==320000);
 std::cout<<"PASS: concurrent producer/consumer/pool, every sample received or counted lost\n";
}
int main(int argc,char**){
 if(argc>1){concurrent_loss_accounting();return 0;}
 auto fe=std::make_shared<kp::FrontEnd>(20000000,0,kp::FrameSink{});
 Queue q;
 auto block=[&](uint64_t epoch,size_t n,uint64_t lost=0){Queue::Block b;b.decoder=fe;b.epoch=epoch;b.samples.assign(n,1.f);b.lost=lost;return b;};
 // No consumer: a producer must not block, nor queue more than 8 ms of samples.
 q.push(block(1,80000,123));q.push(block(1,80000));q.push(block(1,80000));
 Queue::Block b;assert(q.pop(b));assert(q.dropped()==1);assert(b.lost==80123);q.recycle(std::move(b));
 assert(q.pop(b));assert(b.lost==0);q.recycle(std::move(b));
 // Accumulated holes survive repeated drops, but never cross a retune epoch.
 q.push(block(1,160000,7));q.push(block(1,160000));q.push(block(1,160000));
 assert(q.pop(b));assert(b.lost==320007);q.recycle(std::move(b));
 q.push(block(1,80000,500));q.push(block(2,80000));assert(q.pop(b));assert(b.epoch==2&&b.lost==0);q.recycle(std::move(b));
 // A stalled reader skips expired data and receives the exact skipped length.
 q.push(block(2,1000,13));q.push(block(2,2000));
 std::this_thread::sleep_for(std::chrono::milliseconds(15));
 assert(q.pop(b));assert(b.samples.size()==2000&&b.lost==1013);q.recycle(std::move(b));
 auto buffer=q.blank();assert(buffer.capacity()>=1000);
 auto waiting=std::async(std::launch::async,[&]{Queue::Block out;return q.pop(out);});
 q.stop();assert(waiting.wait_for(std::chrono::seconds(1))==std::future_status::ready);assert(!waiting.get());
 std::cout<<"PASS: bounded samples, exact loss propagation, epoch isolation, age trimming, pool reuse, stop wake\n";
 concurrent_loss_accounting();
}
