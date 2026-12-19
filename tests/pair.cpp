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
    atx.volts[0]=2.25f; atx.volts[7]=-1.75f; atx.volts[4]=6;
    btx.volts[3]=-4.5f;
    a.start(); b.start();
    auto ready=[&]{return a.connected && b.connected && a.subscribers && b.subscribers && a.peers && b.peers;};
    expect("Discovery",ready);
    expect("Directory and values",[&]{return brx.label(1)=="Kick" && brx.label(7)=="Bass"
        && brx.mode[7]==Pitch && brx.volts[0]==2.25f && brx.volts[7]==-1.75f
        && brx.volts[4]==6 && arx.volts[3]==-4.5f;});
    atx.events[1]+=8; btx.events[5]+=3;
    atx.events[2]+=2; btx.events[6]++;
    expect("Impulse bursts and gate edges",[&]{return brx.events[1]==8 && arx.events[5]==3
        && brx.events[2]==2 && arx.volts[6]==10;});
    btx.configure(3,"Lead",Pitch);
    btx.events[5]+=4;
    expect("Rename",[&]{return ready() && arx.events[5]==7 && arx.label(3)=="Lead" && arx.volts[3]==-4.5f;});
    b.stop();
    expect("Offline",[&]{return !a.connected && arx.volts[6]==0 && arx.volts[3]==0;});
    btx.events[5]+=10;
    b.start();
    expect("Reconnect",[&]{return ready() && arx.volts[6]==10 && arx.volts[3]==-4.5f;});
    ++btx.events[5];
    expect("No replay",[&]{return arx.events[5]==8;});
}
