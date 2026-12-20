#include "../src/engine.hpp"
#include <iostream>
#include <cstdlib>
using namespace std::chrono_literals;
int main() {
    Edges edges;
    int clk=0,bars=0,phrases=0,resets=0;
    for(int64_t i=0;i<32000;i++) {
        edges.update(i*1000,0);
        clk+=edges.clock; bars+=edges.bar; phrases+=edges.phrase; resets+=edges.reset;
        if(!edges.run || edges.phase<0 || edges.phase>=10) return 2;
    }
    if(clk!=32 || bars!=8 || phrases!=2 || resets!=1) return 3;
    edges.update(Transport::waiting,0);
    if(edges.run || edges.clock || edges.reset || edges.phase!=0) return 4;
    edges.update(0,0);
    edges.update(980000,0);
    edges.update(5000,0);
    if(!edges.reset || !edges.clock || !edges.bar || !edges.phrase) return 5;
    edges.update(Transport::stopped,1);
    if(!edges.reset || edges.run || edges.clock) return 6;
    edges.update(Transport::stopped,1);
    if(edges.reset) return 7;
    std::cout<<"32 clocks, 8 bars, 2 phrases, reset edges OK"<<std::endl;
    Engine a,b;
    auto key = crypto::generateRoomKey();
    a.setSessionKey(key); b.setSessionKey(key);
    a.abletonLinkEnabled = true; b.abletonLinkEnabled = true;
    auto expect=[&](const char* title,auto check,std::chrono::seconds timeout=7s) {
        auto end=std::chrono::steady_clock::now()+timeout;
        while(std::chrono::steady_clock::now()<end) {
            if(check()) {
                std::cout<<title<<" OK "<<a.position<<" "<<b.position<<std::endl;
                return;
            }
            std::this_thread::sleep_for(3ms);
        }
        std::cerr<<title<<" failed "<<a.position<<" "<<b.position<<" peers "<<a.peers<<","<<b.peers<<" sub "<<a.subscribers<<","<<b.subscribers<<" tempo "<<a.bpm<<","<<b.bpm<<" resets "
                 <<a.stoppedResets<<","<<b.stoppedResets<<std::endl;
        std::exit(1);
    };
    auto aligned=[&]{return std::abs(a.position.load()-b.position.load())<120000;};
    a.start();
    a.toggle=true;
    expect("Solo armed",[&]{return a.position==-2;});
    expect("Solo launch",[&]{return a.position>=0;});
    a.toggle=true;
    expect("Solo stop",[&]{return a.position==-1;});
    b.start();
    expect("Discovery",[&]{return a.peers && b.peers && a.connected && b.connected;});
    a.tempoRequest=240;
    expect("Shared BPM",[&]{return std::abs(b.bpm-240)<0.1;});
    a.toggle=true;
    expect("Start",[&]{return a.position>=0 && b.position>=0 && aligned();});
    expect("Beat 2",[&]{return a.position>1300000 && aligned();});
    b.resetRequest=true;
    expect("Reset",[&]{return a.position>=0 && a.position<250000 && b.position>=0 && aligned();});
    expect("Bar",[&]{return a.position>=4000000 && aligned();});
    b.stop();
    std::this_thread::sleep_for(200ms);
    b.start();
    expect("Late join",[&]{return b.peers && b.position>=0 && a.position>=0 && aligned();});
    if(b.position%4000000>300000) return 8;
    b.toggle=true;
    expect("Stop",[&]{return a.position==-1 && b.position==-1;});
    auto ra=a.stoppedResets.load(),rb=b.stoppedResets.load();
    a.resetRequest=true;
    expect("Reset while stopped",[&]{return a.stoppedResets>ra && b.stoppedResets>rb;});
    a.quantum=16; a.toggle=true;
    expect("Armed",[&]{return a.position==-2 && b.position==-2;});
    // After a rejoin the shared tempo can be 120 BPM. A 16-beat phrase then takes 8 s.
    expect("Phrase start",[&]{return a.position>=0 && b.position>=0 && aligned();},10s);
    expect("Phrase boundary",[&]{return a.position>=16000000 && b.position>=16000000 && aligned();},10s);
    if(a.position>16300000 || b.position>16300000) return 9;
    std::cout<<"Transport passed"<<std::endl;
}




