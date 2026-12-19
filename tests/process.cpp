#include "../src/engine.hpp"
#include <iostream>
using namespace std::chrono_literals;
int main(int argc,char** argv) {
    if(argc!=2) return 2;
    bool first=argv[1][0]=='A';
    Engine node;
    node.setSessionKey("PROCESS-TEST-SHARED-KEY-2026");
    node.abletonLinkEnabled = true;
    auto& tx=*node.addSend();
    tx.signal[0].volts[0]=first?2.25f:-4.5f;
    node.start();
    for(int i=0;i<100 && !(node.connected && node.peers);++i)
        std::this_thread::sleep_for(100ms);
    if(!node.connected || !node.peers) return 3;
    auto banks=node.available();
    if(banks.size()!=1) return 9;
    auto& rx=*banks.front();
    ++tx.signal[2].events[0];
    for(int i=0;i<500 && rx.signal[2].volts[0]!=10;++i) std::this_thread::sleep_for(10ms);
    if(rx.signal[2].volts[0]!=10) return 4;
    tx.signal[1].events[0]+=first?8:3;
    // The gate handshake above ensures both workers are listening before RUN.
    auto waitFor=[&](auto condition) {
        auto limit=std::chrono::steady_clock::now()+6s;
        while(!condition()) {
            if(std::chrono::steady_clock::now()>limit) return false;
            std::this_thread::sleep_for(2ms);
        }
        return true;
    };
    if(first) node.toggle=true;
    if(!waitFor([&]{return node.position>=1250000;})) return 5;
    if(!first) node.resetRequest=true;
    if(!waitFor([&]{return node.position>=0 && node.position<300000;})) return 6;
    if(!waitFor([&]{return node.position>=4000000;})) return 7;
    std::cout<<argv[1]<<" reached second bar at "<<node.position<<std::endl;
    if(first) {
        std::this_thread::sleep_for(250ms);
        node.toggle=true;
    }
    if(!waitFor([&]{return node.position==Transport::stopped;})) return 8;
    std::cout<<argv[1]<<" peers "<<node.peers<<" volts "<<rx.signal[0].volts[0]
             <<" triggers "<<rx.signal[1].events[0]<<std::endl;
    bool ok=node.peers && rx.signal[0].volts[0]==(first?-4.5f:2.25f) && rx.signal[1].events[0]==(first?3u:8u);
    std::this_thread::sleep_for(1200ms);
    return !ok;
}





