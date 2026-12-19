#include "../src/engine.hpp"
#include <iostream>
using namespace std::chrono_literals;
int main() {
    Engine a,b,c;
    auto key = crypto::generateRoomKey();
    a.setSessionKey(key); b.setSessionKey(key); c.setSessionKey(key);
    a.abletonLinkEnabled = true; b.abletonLinkEnabled = true; c.abletonLinkEnabled = true;
    auto expect=[&](const char* title,auto test) {
        auto until=std::chrono::steady_clock::now()+8s;
        while(!test()) {
            if(std::chrono::steady_clock::now()>until) {
                std::cerr<<title<<" failed. peers "<<a.connected<<" "<<b.connected<<" "<<c.connected<<std::endl;
                std::exit(1);
            }
            std::this_thread::sleep_for(5ms);
        }
        std::cout<<title<<" OK"<<std::endl;
    };
    a.identify("","Drums"); b.identify("","Keys"); c.identify("","Visual");
    auto kit=a.addSend(),mix=a.addSend(),synth=b.addSend(kit->id),visual=c.addSend();
    kit->rename("Main"); synth->rename("Main");
    kit->signal[0].volts[0]=1; mix->signal[0].volts[0]=2; synth->signal[0].volts[0]=3; visual->signal[0].volts[0]=4;
    auto& x=*c.source(a.artistId,kit->id);
    auto& y=*c.source(a.artistId,mix->id);
    auto& z=*c.source(b.artistId,synth->id);
    auto& v=*a.source(c.artistId,visual->id);
    a.start(); b.start(); c.start();
    auto mesh=[&]{return a.connected==2 && b.connected==2 && c.connected==2;};
    expect("Three artists",[&]{return mesh() && x.online && y.online && z.online && v.online &&
        x.signal[0].volts[0]==1 && y.signal[0].volts[0]==2 && z.signal[0].volts[0]==3 && v.signal[0].volts[0]==4;});
    kit->signal[1].events[0]+=5; mix->signal[1].events[0]+=9; synth->signal[1].events[0]+=2;
    expect("Isolated triggers",[&]{return x.signal[1].events[0]==5 && y.signal[1].events[0]==9 && z.signal[1].events[0]==2;});
    a.identify("","Percussion"); kit->rename("Kick"); mix->signal[0].volts[0]=-3;
    expect("Rename",[&]{return x.author()=="Percussion" && x.title()=="Kick" && y.signal[0].volts[0]==-3;});
    auto added=a.addSend(kit->id);
    added->signal[0].volts[0]=7;
    auto& extra=*c.source(a.artistId,added->id);
    expect("Live duplicate",[&]{return added->id!=kit->id && extra.online && extra.signal[0].volts[0]==7;});
    a.removeSend(added->id);
    expect("Live removal",[&]{return !extra.online && extra.signal[0].volts[0]==0 && x.online && y.online;});
    a.removeSend(mix->id);
    auto replacement=a.addSend(mix->id);
    replacement->signal[0].volts[0]=6;
    expect("Rapid replacement",[&]{return y.online && y.signal[0].volts[0]==6;});
    expect("Link discovery",[&]{return a.peers==2 && b.peers==2 && c.peers==2;});
    a.toggle=true;
    expect("Three playing",[&]{return a.position>=0 && b.position>=0 && c.position>=0;});
    expect("Three on bar two",[&]{return a.position>=4000000 && b.position>=4000000 && c.position>=4000000;});
    b.stop();
    kit->signal[0].volts[0]=8;
    expect("Independent disconnect",[&]{return !z.online && z.signal[0].volts[0]==0 && x.signal[0].volts[0]==8 && y.online;});
    b.start();
    expect("Restore by identity",[&]{return mesh() && z.online && z.signal[0].volts[0]==3 && z.signal[1].events[0]==2;});
    expect("Rejoin transport",[&]{return b.position>=0 && std::abs(a.position-b.position)<120000 &&
        std::abs(c.position-b.position)<120000;});
    c.toggle=true;
    expect("Three stopped",[&]{return a.position==-1 && b.position==-1 && c.position==-1;});
}
