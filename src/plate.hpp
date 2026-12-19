#pragma once
#include <rack.hpp>
#include <mutex>
namespace {
namespace plates {
using namespace rack;
struct Plate : Module {
    std::mutex guard;
    int accent = -1;
    float angles[4];
    Plate() {
        config(0, 0, 0, 0);
        for (auto& a : angles) a = random::uniform() * 1.5707963f;
    }
    json_t* dataToJson() override {
        std::lock_guard<std::mutex> lock(guard);
        auto* data = json_pack("{s:i}", "accent", accent);
        auto* screws = json_array();
        for (float a : angles) json_array_append_new(screws, json_real(a));
        json_object_set_new(data, "screws", screws);
        return data;
    }
    void dataFromJson(json_t* data) override {
        std::lock_guard<std::mutex> lock(guard);
        auto* color = json_object_get(data, "accent");
        accent = json_is_integer(color) ? math::clamp(int(json_integer_value(color)), -1, 0xffffff) : -1;
        auto* screws = json_object_get(data, "screws");
        if (json_array_size(screws)==4)
            for (int i=0;i<4;i++) angles[i]=json_number_value(json_array_get(screws,i));
    }
};
inline NVGcolor rgb(int c) { return nvgRGB(c >> 16, c >> 8, c); }
struct Face : widget::TransparentWidget {
    Plate* plate;
    std::shared_ptr<window::Svg> logos[2];
    explicit Face(Plate* p) : plate(p) {
        box.size = Vec(30,380);
        for (int i=0;i<2;++i)
            logos[i]=window::Svg::load(asset::plugin(instance, i ? "res/brand/signal-cult-dark.svg" : "res/brand/signal-cult-light.svg"));
    }
    void draw(const DrawArgs& args) override {
        auto* vg=args.vg;
        bool dark=settings::preferDarkPanels;
        auto fill=[&](float x,float y,float w,float h,float r,int color) {
            nvgBeginPath(vg); nvgRoundedRect(vg,x,y,w,h,r);
            nvgFillColor(vg,rgb(color)); nvgFill(vg);
        };
        auto* mark=logos[dark].get();
        if(mark) {
            nvgSave(vg);
            float side=26.f;
            nvgTranslate(vg,(30-side)/2,14);
            float scale=side/mark->getSize().y;
            nvgScale(vg,scale,scale); mark->draw(vg); nvgRestore(vg);
        }
        for(int i=0;i<4;i++) {
            if((i==1 || i==2)) continue;
            nvgSave(vg); nvgTranslate(vg,i%2?30-7.5:7.5,i>1?372.5:7.5);
            for(int j=0;j<3;j++) {
                nvgBeginPath(vg); nvgCircle(vg,0,j==0?0:j==1?-.4:.4,j==0?6:j==1?5.3:4.7);
                nvgFillColor(vg,rgb(j==0?0x101010:j==1?0x969698:0x666669)); nvgFill(vg);
            }
            nvgRotate(vg,plate?plate->angles[i]:i*.3f);
            nvgBeginPath(vg); nvgMoveTo(vg,-3.6,0); nvgLineTo(vg,3.6,0);
            nvgMoveTo(vg,0,-3.6); nvgLineTo(vg,0,3.6);
            nvgStrokeWidth(vg,1.3); nvgStrokeColor(vg,rgb(0x1a1a1b)); nvgStroke(vg);
            nvgRestore(vg);
        }
        int accent=plate && plate->accent>=0 ? plate->accent : (dark?0x6491ff:0x264dbc);
        fill(13.5,46,3,305,1.5,accent);
    }
};
struct Field : ui::TextField {
    Plate* p;
    explicit Field(Plate* p):p(p) {
        box.size.x=205;
        placeholder="Custom #RRGGBB";
        setText(p->accent<0?"":string::f("#%06X",p->accent));
        selectAll();
    }
    void onChange(const ChangeEvent& e) override {
        TextField::onChange(e);
        std::lock_guard<std::mutex> lock(p->guard);
        auto hex=text.substr(text.size() && text[0]=='#'?1:0);
        if(hex.size()==6 && hex.find_first_not_of("0123456789abcdefABCDEF")==std::string::npos)
            p->accent=std::stoi(hex,nullptr,16);
    }
    void onAction(const ActionEvent& e) override {
        if(auto* overlay=getAncestorOfType<ui::MenuOverlay>()) overlay->requestDelete();
    }
};
struct Panel : ModuleWidget {
    Face* face;
    explicit Panel(Plate* m) {
        setModule(m);
        setPanel(createPanel(asset::plugin(instance,"res/Plate.svg"),asset::plugin(instance,"res/Plate-dark.svg")));
        face=new Face(m);
        addChild(face);
    }
    void appendContextMenu(ui::Menu* menu) override {
        auto* p=face->plate;
        if(!p) return;
        menu->addChild(new ui::MenuSeparator);
        menu->addChild(createSubmenuItem("Accent","",[p](ui::Menu* sub){
            const int colors[]={-1,0x20e6c1,0xe5334b,0x6491ff,0xffb18a,0xffd714,0x57d9ef,0xadadaf};
            const char* names[]={"Default","Turquoise","Red","Blue","Peach","Yellow","Cyan","Grey"};
            for(int i=0;i<8;i++){
                int color=colors[i];
                sub->addChild(createCheckMenuItem(names[i],"",[=]{return p->accent==color;},[=]{std::lock_guard<std::mutex> lock(p->guard); p->accent=color;}));
            }
            sub->addChild(new Field(p));
        }));
    }
};
}
}
