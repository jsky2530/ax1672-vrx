#include "iq_capture.h"
#include <cassert>
#include <filesystem>
#include <iostream>
int main(){
 const std::string file="/tmp/ax1672-iq-capture-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
 vrx::IqCapture capture;std::vector<int16_t> input(8192);for(size_t i=0;i<input.size();i++)input[i]=i;
 assert(capture.start(file,6000));capture.push(input.data(),4096);capture.push(input.data(),4096);capture.stop();assert(capture.bytes()==24000);assert(capture.error().empty());
 std::ifstream in(file,std::ios::binary);std::vector<int16_t> actual(12000);in.read(reinterpret_cast<char*>(actual.data()),24000);for(size_t i=0;i<actual.size();i++)assert(actual[i]==input[i%8192]);in.close();std::filesystem::remove(file);
 assert(capture.start(file,100000));capture.push(input.data(),4096);capture.abort("USB gap");capture.stop();assert(capture.error()=="USB gap");assert(capture.bytes()==16384);std::filesystem::remove(file);
 std::cout<<"PASS: exact sample budget, interleaving preserved, drain/stop, discontinuity marked\n";
}
