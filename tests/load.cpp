#include <engine/Engine.hpp>
#include <engine/Cable.hpp>
#include <engine/Module.hpp>
#include <context.hpp>
#include <plugin.hpp>
#include <asset.hpp>
#include <random.hpp>
#include <system.hpp>
#include <settings.hpp>
#include <iostream>
using namespace rack;
int main(int argc,char** argv) {
    if(argc!=3) return 1;
    asset::systemDir=argv[1]; asset::userDir=argv[2]; settings::devMode=true;
    system::init(); asset::init(); random::init(); string::init(); settings::init();
    plugin::init();
    auto ctx=new Context;
    contextSet(ctx);
    ctx->engine=new engine::Engine;
    ctx->engine->setSampleRate(48000);
    for(auto slug:{"Session","Send","Receive"}) {
        auto model=plugin::getModel("SignalCultLink",slug);
        if(!model) return 2;
        auto m=model->createModule();
        if(std::string(slug)=="Session") {
            auto identity=m->dataToJson();
            for(auto field: {"sessionKey","protectedKey","abletonLink","bindAddress"})
                if(json_object_get(identity,field)) return 12;
            delete m; m=model->createModule();
            m->dataFromJson(identity);
            auto copy=m->dataToJson();
            if(!json_equal(identity,copy)) return 9;
            json_decref(identity); json_decref(copy);
            if(m->params.size()!=5 || m->inputs.size()!=2 || m->outputs.size()!=6) return 6;
            if(m->params[2].getValue()!=1.f) return 7;
            m->process({48000,1.f/48000,0});
            for(auto& output:m->outputs) if(output.getVoltage()!=0) return 8;
        } else {
            bool sender=std::string(slug)=="Send";
            if((sender?m->inputs.size():m->outputs.size())!=8) return 3;
            auto data=m->dataToJson();
            auto channels=json_object_get(data,sender?"channels":"routes");
            if(json_array_size(channels)!=8) return 4;
            if(sender) json_array_set_new(channels,7,json_pack("{s:s,s:i}","name","Bass","type",3));
            else json_array_set_new(channels,0,json_pack("{s:s,s:s,s:i,s:s,s:s,s:s,s:i}",
                "artistId","0123456789abcdef0123456789abcdef","sendId","abcdef0123456789abcdef0123456789",
                "channel",7,"artist","Keys","send","Melody","name","Bass","type",3));
            delete m;
            m=model->createModule();
            m->dataFromJson(data);
            auto copy=m->dataToJson();
            if(!json_equal(data,copy)) return 5;
            if(sender) {
                auto other=model->createModule();
                other->dataFromJson(data);
                auto clone=other->dataToJson();
                if(json_equal(json_object_get(copy,"id"),json_object_get(clone,"id"))) return 10;
                if(!json_equal(json_object_get(copy,"channels"),json_object_get(clone,"channels"))) return 11;
                json_decref(clone);
                delete other;
            }
            json_decref(copy); json_decref(data);
        }
        m->process({48000,1.f/48000,0});
        std::cerr<<slug<<" OK\n";
        delete m;
    }
    delete ctx; contextSet(nullptr); plugin::destroy();
}



