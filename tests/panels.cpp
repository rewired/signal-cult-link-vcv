#include <common.hpp>
#include <cassert>
#include <plugin/Model.hpp>
#include <app/RackWidget.hpp>
#include <app/ModuleWidget.hpp>
#include <ui/Menu.hpp>
#include <engine/Module.hpp>
#include <asset.hpp>
#include <system.hpp>
#include <random.hpp>
#include <audio.hpp>
#include <rtaudio.hpp>
#include <midi.hpp>
#include <rtmidi.hpp>
#include <midiloopback.hpp>
#include <keyboard.hpp>
#include <gamepad.hpp>
#include <plugin.hpp>
#include <library.hpp>
#include <network.hpp>
#include <settings.hpp>
#include <context.hpp>
#include <engine/Engine.hpp>
#include <history.hpp>
#include <app/Browser.hpp>
#include <app/Scene.hpp>
#include <patch.hpp>
#include <ui/common.hpp>
#include <window/Window.hpp>
using namespace rack;
#include <app/CableWidget.hpp>
#include <GLFW/glfw3.h>
#include "../src/engine.hpp"
static ::Engine partner;
static bool manual=false;
struct Probe:widget::Widget {
    int frame=0;
    app::ModuleWidget* panels[3]{};
    void step() override {
        ++frame;
        if(frame==2) {
            APP->scene->rackScroll->zoomToModules();
            settings::preferDarkPanels=true;
        }
        if(frame==5) {
            auto* p=panels[2];
            ButtonEvent e{}; widget::EventContext ctx;
            e.context=&ctx; e.button=GLFW_MOUSE_BUTTON_LEFT; e.action=GLFW_PRESS;
            e.pos=math::Vec(118,111); p->onButton(e);
            auto* j=p->module->dataToJson();
            if(json_integer_value(json_object_get(j,"muteMask"))!=2) std::abort();
            json_decref(j);
        }
        if(frame==8) {
            ButtonEvent e{}; widget::EventContext ctx;
            e.context=&ctx; e.button=GLFW_MOUSE_BUTTON_LEFT; e.action=GLFW_PRESS;
            e.pos=math::Vec(154,21); panels[0]->onButton(e);
        }
        auto* transport=panels[0]->module;
        if(frame==12) {
            partner.identify("0123456789abcdef0123456789abcdef","Keys");
            auto bank=partner.addSend("abcdef0123456789abcdef0123456789");
            bank->rename("Chords");
            bank->configure(0,"Filter envelope",CV);
            bank->configure(1,"Arpeggio",Trigger);
            bank->configure(2,"Velocity",CV);
            bank->volts[0]=4.2f; bank->volts[2]=6.3f;
            partner.start();
        }
        if(frame==15 && !partner.connected) {
            if(glfwGetTime()>15.) std::abort();
            --frame; return;
        }
        if(frame==16) transport->params[0].setValue(1);
        if(frame==18) transport->params[0].setValue(0);
        if(frame==20 && transport->outputs[2].getVoltage()<1) {
            if(glfwGetTime()>20.) std::abort();
            --frame; return;
        }
        if(frame==30 && panels[2]->module->outputs[2].getVoltage()<6) std::abort();
        if(frame==31 || frame==37) {
            ButtonEvent e{}; widget::EventContext ctx;
            e.context=&ctx; e.button=GLFW_MOUSE_BUTTON_LEFT; e.action=GLFW_PRESS;
            e.pos=math::Vec(118,149); panels[2]->onButton(e);
        }
        if(frame==35 && (panels[2]->module->outputs[2].getVoltage()!=0 ||
            panels[2]->module->outputs[0].getVoltage()<4)) std::abort();
        if(frame==43 && panels[2]->module->outputs[2].getVoltage()<6) std::abort();
        if(frame==46) APP->window->screenshot(asset::user(manual?"panels-dark.png":"dark.png"));
        if(frame==52) settings::preferDarkPanels=false;
        if(frame==74) APP->window->screenshot(asset::user(manual?"panels-light.png":"light.png"));
        if(frame==80) APP->scene->rackScroll->setZoom(1.f);
        if(!manual && frame==90) APP->window->screenshot(asset::user("normal.png"));
        if(frame==98) {
            APP->scene->rackScroll->zoomToModules();
            partner.stop();
        }
        if(frame==124) APP->window->screenshot(asset::user(manual?"panels-offline.png":"offline.png"));
        if(frame==130) settings::preferDarkPanels=true;
        if(frame==150) APP->window->screenshot(asset::user(manual?"panels-offline-dark.png":"offline-dark.png"));
        if(frame==160) APP->window->close();
    }
};
int main(int argc,char** argv){
 if(argc<3)return 1;
 manual=argc>3 && std::string(argv[3])=="--manual";
 settings::devMode=true;asset::systemDir=argv[1];asset::userDir=argv[2];
 system::init();system::resetFpuFlags();asset::init();logger::init();random::init();string::init();
 settings::init();settings::load();settings::showTipsOnLaunch=false;network::init();audio::init();rtaudioInit();midi::init();rtmidiInit();
 keyboard::init();gamepad::init();midiloopback::init();plugin::init();app::browserInit();library::init();ui::init();window::init();
 auto ctx=new Context;contextSet(ctx);
 ctx->midiLoopbackContext=new midiloopback::Context;
 ctx->engine=new engine::Engine;ctx->event=new widget::EventState;ctx->history=new history::State;
 ctx->scene=new app::Scene;ctx->event->rootWidget=ctx->scene;ctx->patch=new patch::Manager;
 try {ctx->window=new window::Window;} catch(const std::exception& e){fprintf(stderr,"Window init failed: %s\n",e.what());return 2;} ctx->window->setSize({1280,920});
 auto* probe=new Probe;
 auto* rack=ctx->scene->rack;
 const char* names[]={"Session","Send","Receive"};
 int x=0;
 for(int i=0;i<3;i++) {
    auto* model=plugin::getModel("SignalCultLink",names[i]);
    if(!model)return 3;
    auto* m=model->createModule();
    auto* data=m->dataToJson();
    if(i==0) json_object_set_new(data,"artist",json_string("Drum Artist"));
    if(i==1) {
        json_object_set_new(data,"name",json_string("Rhythm"));
        const char* labels[]={"Phase","Kick accent","Fill gate","Bass pitch","Long modulation envelope","Snare","Open hi-hat","Lead pitch"};
        for(int k=0;k<8;k++) json_object_set_new(json_array_get(json_object_get(data,"channels"),k),"name",json_string(labels[k]));
    }
    if(i==2) for(int k=0;k<3;k++) {
        json_array_set_new(json_object_get(data,"routes"),k,json_pack("{s:s,s:s,s:i,s:s,s:s,s:s,s:i}",
          "artistId","0123456789abcdef0123456789abcdef","sendId","abcdef0123456789abcdef0123456789",
          "channel",k,"artist","Keys","send","Chords","name",k==0?"Filter envelope":k==1?"Arpeggio":"Velocity","type",k==1?1:0));
    }
    m->dataFromJson(data); json_decref(data);
    ctx->engine->addModule(m);
    auto* panel=probe->panels[i]=model->createModuleWidget(m);
    panel->box.pos=app::RACK_OFFSET.plus(math::Vec(x,0));
    rack->addModule(panel);
    x+=panel->box.size.x;
 }
 auto connect=[&](int from,int output,int input,NVGcolor color){
    auto* wire=new app::CableWidget;
    wire->outputPort=probe->panels[from]->getOutput(output);
    wire->inputPort=probe->panels[1]->getInput(input);
    wire->color=color; wire->updateCable(); rack->addCable(wire);
 };
 connect(0,3,0,nvgRGB(0,181,110));
 connect(0,0,1,nvgRGB(54,149,239));
 connect(2,2,4,nvgRGB(0,181,110));
 if(manual) {
    rack->getCableContainer()->hide();
    rack->getPlugContainer()->hide();
 }
 settings::cableOpacity=.45;
 ctx->engine->startFallbackThread();
 ctx->scene->addChild(probe); ctx->window->run();
 delete ctx;contextSet(nullptr);window::destroy();ui::destroy();library::destroy();midi::destroy();audio::destroy();
 plugin::destroy();network::destroy();settings::destroy();logger::destroy();
}



