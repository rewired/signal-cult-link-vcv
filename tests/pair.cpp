#include "../src/engine.hpp"
#include <iostream>
using namespace std::chrono_literals;
template<class F> void expect(const char* title,F check) {
    for(int i=0;i<500;i++) {
        if(check()) {std::cout<<title<<" OK"<<std::endl; return;}
        std::this_thread::sleep_for(10ms);
    }
    std::cerr<<title<<" failed"<<std::endl;
    std::exit(1);
}
int main() {
    Engine a,b;
    auto key = crypto::generateRoomKey();
    a.setSessionKey(key); b.setSessionKey(key);
    a.abletonLinkEnabled = true; b.abletonLinkEnabled = true;
    auto& atx=*a.addSend();
    auto& btx=*b.addSend();
    auto& arx=*a.source(b.artistId,btx.id);
    auto& brx=*b.source(a.artistId,atx.id);
    atx.configure(1,"Kick",Trigger);
    atx.configure(7,"Bass",Pitch);
    atx.signal[0].volts[0]=2.25f; atx.signal[7].volts[0]=-1.75f; atx.signal[4].volts[0]=6;
    btx.signal[3].volts[0]=-4.5f;
    a.start(); b.start();
    auto ready=[&]{return a.connected && b.connected && a.subscribers && b.subscribers && a.peers && b.peers;};
    expect("Discovery",ready);
    expect("Directory and values",[&]{return brx.label(1)=="Kick" && brx.label(7)=="Bass"
        && brx.mode[7]==Pitch && brx.signal[0].volts[0]==2.25f && brx.signal[7].volts[0]==-1.75f
        && brx.signal[4].volts[0]==6 && arx.signal[3].volts[0]==-4.5f;});
    atx.signal[1].events[0]+=8; btx.signal[5].events[0]+=3;
    atx.signal[2].events[0]+=2; btx.signal[6].events[0]++;
    expect("Impulse bursts and gate edges",[&]{return brx.signal[1].events[0]==8 && arx.signal[5].events[0]==3
        && brx.signal[2].events[0]==2 && arx.signal[6].volts[0]==10;});
    btx.configure(3,"Lead",Pitch);
    btx.signal[5].events[0]+=4;
    expect("Rename",[&]{return ready() && arx.signal[5].events[0]==7 && arx.label(3)=="Lead" && arx.signal[3].volts[0]==-4.5f;});
    b.stop();
    expect("Offline",[&]{return !a.connected && arx.signal[6].volts[0]==0 && arx.signal[3].volts[0]==0;});
    btx.signal[5].events[0]+=10;
    b.start();
    expect("Reconnect",[&]{return ready() && arx.signal[6].volts[0]==10 && arx.signal[3].volts[0]==-4.5f;});
    ++btx.signal[5].events[0];
    expect("No replay",[&]{return arx.signal[5].events[0]==8;});
}
