#include <rack.hpp>
#include <sc/ui.hpp>
#include "engine.hpp"
#include <cstdio>
#include <mutex>
#include "settings.hpp"
using namespace rack;
namespace {
::Engine bridge;
Plugin* instance = nullptr;
std::atomic<size_t> accent{sc::defaultAccentIndex(sc::ProductId::Link)};

std::string securityConfigPath() {
    return asset::user("SignalCultLink-security.json");
}

bool settingsError = false;
void saveLocalSecurity() {
    settingsError = !saveSecuritySettings(bridge, securityConfigPath());
    if (settingsError)
        WARN("Signal Cult Link could not save local security settings");
}

using FaceModule = sc::ModuleBase;
struct Session : FaceModule {
    enum { RUN, RST, GRID, DOWN, UP, PARAMS };
    enum { CLK, BAR, RUN_OUT, PHASE, PHRASE, RESET_OUT, OUTPUTS };
    json_t* dataToJson() override {
        std::lock_guard lock(bridge.guard);
        const size_t idx = accent.load(std::memory_order_relaxed) % sc::kAccentColors.size();
        return json_pack("{s:s,s:s,s:s}", "artistId", bridge.artistId.c_str(), "artist",
                         bridge.artist.c_str(), "accent", sc::kAccentColors[idx].id);
    }
    void dataFromJson(json_t* data) override {
        if (const int idx = sc::findAccentIndexById(json_string_value(json_object_get(data, "accent")));
            idx >= 0)
            accent.store(static_cast<size_t>(idx), std::memory_order_relaxed);
        const char *id = nullptr, *name = nullptr;
        if (!json_unpack(data, "{s:s,s:s}", "artistId", &id, "artist", &name))
            bridge.identify(id, name);
    }
    dsp::SchmittTrigger run, reset, down, up;
    dsp::PulseGenerator beat, bar, phrase, rst;
    Edges edges;
    std::atomic<unsigned> resetCount{0};
    Session() {
        static std::once_flag loadOnce;
        std::call_once(loadOnce, [] {
            settingsError = !loadSecuritySettings(bridge, securityConfigPath());
            if (settingsError)
                WARN("Signal Cult Link could not load local security settings. Session disabled.");
        });
        auto id = newId();
        bridge.identify(id, "Artist " + id.substr(0, 4));
        config(PARAMS, 2, OUTPUTS, 0);
        configButton(RUN, "Toggle shared transport");
        configButton(RST, "Reset shared position");
        configSwitch(GRID, 0, 2, 1, "Launch grid", {"Beat", "Bar", "Phrase"});
        configButton(DOWN, "Decrease shared tempo by 1 BPM");
        configButton(UP, "Increase shared tempo by 1 BPM");
        configInput(0, "Run / stop trigger");
        configInput(1, "Reset trigger");
        configOutput(CLK, "Beat (1 PPQN)");
        configOutput(BAR, "Bar (4 beats)");
        configOutput(RUN_OUT, "Run");
        configOutput(PHASE, "Beat phase");
        configOutput(PHRASE, "Phrase (4 bars)");
        configOutput(RESET_OUT, "Reset");
        edges.resets = bridge.stoppedResets;
    }
    void process(const ProcessArgs& a) override {
        int grid = int(params[GRID].getValue());
        bridge.quantum = grid == 0 ? 1 : grid == 1 ? Transport::bar : Transport::phrase;
        bool start = run.process(std::max(inputs[0].getVoltage(), params[RUN].getValue()), 0.1f, 1.f);
        bool rewind = reset.process(std::max(inputs[1].getVoltage(), params[RST].getValue()), 0.1f, 1.f);
        int delta = int(up.process(params[UP].getValue())) - int(down.process(params[DOWN].getValue()));
        if (bridge.active) {
            if (start)
                bridge.toggle = true;
            if (rewind)
                bridge.resetRequest = true;
            if (delta)
                bridge.tempoRequest = std::clamp(int(std::round(bridge.bpm.load())) + delta, 20, 300);
        }
        edges.update(bridge.position, bridge.stoppedResets);
        if (edges.clock)
            beat.trigger();
        if (edges.bar)
            bar.trigger();
        if (edges.phrase)
            phrase.trigger();
        if (edges.reset) {
            rst.trigger();
            ++resetCount;
        }
        outputs[CLK].setVoltage(beat.process(a.sampleTime) ? 10 : 0);
        outputs[BAR].setVoltage(bar.process(a.sampleTime) ? 10 : 0);
        outputs[PHRASE].setVoltage(phrase.process(a.sampleTime) ? 10 : 0);
        outputs[RESET_OUT].setVoltage(rst.process(a.sampleTime) ? 10 : 0);
        outputs[RUN_OUT].setVoltage(edges.run ? 10 : 0);
        outputs[PHASE].setVoltage(edges.phase);
    }
};
struct Send : FaceModule {
    const std::shared_ptr<Bank> bank = bridge.addSend();
    static_assert(maxVoices == rack::engine::PORT_MAX_CHANNELS);
    dsp::SchmittTrigger edge[lanes][maxVoices];
    Send() {
        config(0, lanes, 0, 0);
        for (int i = 0; i < lanes; i++)
            configInput(i, "Channel " + std::to_string(i + 1));
    }
    ~Send() override { bridge.removeSend(bridge.sendId(*bank)); }
    json_t* dataToJson() override {
        auto* list = json_array();
        for (int i = 0; i < lanes; i++)
            json_array_append_new(
                list, json_pack("{s:s,s:i}", "name", bank->label(i).c_str(), "type", int(bank->mode[i])));
        return json_pack("{s:s,s:s,s:o}", "id", bridge.sendId(*bank).c_str(), "name",
                         bank->title().c_str(), "channels", list);
    }
    void dataFromJson(json_t* data) override {
        const char *id = nullptr, *title = nullptr;
        if (!json_unpack(data, "{s:s,s:s}", "id", &id, "name", &title)) {
            bridge.restoreSendId(bank, id);
            bank->rename(title);
        }
        for (int i = 0; i < lanes; i++) {
            const char* name = nullptr;
            int type = 0;
            auto* entry = json_array_get(json_object_get(data, "channels"), i);
            if (!json_unpack(entry, "{s:s,s:i}", "name", &name, "type", &type))
                bank->configure(i, name, type);
        }
    }
    void process(const ProcessArgs&) override {
        for (int i = 0; i < lanes; i++) {
            auto& jack = bank->signal[i];
            int width = std::clamp(inputs[i].getChannels(), 0, maxVoices);
            int old = jack.width.load(std::memory_order_relaxed);
            if (!width && !old)
                continue;
            int type = bank->mode[i];
            jack.beginWrite();
            for (int v = width; v < old; ++v)
                edge[i][v].reset();
            jack.clearFrom(width, type);
            for (int v = 0; v < width; ++v) {
                float value = clampVoltage(inputs[i].getVoltage(v));
                bool rise = edge[i][v].process(value, 0.1f, 1.f);
                if (type == Trigger) {
                    if (rise)
                        ++jack.events[v];
                } else if (type == Gate) {
                    if (bool(jack.events[v].load(std::memory_order_relaxed) & 1) != edge[i][v].isHigh())
                        ++jack.events[v];
                } else {
                    jack.volts[v].store(value, std::memory_order_relaxed);
                }
            }
            jack.endWrite(width);
        }
    }
};
struct Receive : FaceModule {
    std::atomic<bool> muted[lanes]{};
    std::atomic<Channel*> route[lanes]{};
    Channel* previous[lanes]{};
    int mode[lanes]{}, width[lanes]{};
    struct Voice {
        unsigned cursor = 0;
        int gap = 0;
        dsp::PulseGenerator pulse;
        float process(int type, unsigned count, const ProcessArgs& args) {
            unsigned pending = count - cursor;
            if (type == Trigger && pending > 4)
                cursor = count - 4;
            else if (type == Gate && pending > 2)
                cursor = count - ((pending % 2) ? 1u : 2u);
            if (gap > 0)
                --gap;
            else if (cursor != count) {
                ++cursor;
                if (type == Trigger)
                    pulse.trigger();
                gap = int((type == Trigger ? 0.002f : 0.001f) * args.sampleRate);
            }
            bool high = type == Gate ? (cursor & 1) != 0 : pulse.process(args.sampleTime);
            return high ? 10.f : 0.f;
        }
    };
    Voice voices[lanes][maxVoices];
    Receive() {
        config(0, 0, lanes, 0);
        for (int i = 0; i < lanes; i++)
            configOutput(i, "Channel " + std::to_string(i + 1));
    }
    void assign(Bank* bank) {
        for (int i = 0; i < lanes; i++)
            route[i] = bank ? &bank->channels[i] : nullptr;
    }
    json_t* dataToJson() override {
        auto* list = json_array();
        for (auto& selection : route) {
            Channel* ch = selection.load();
            if (!ch) {
                json_array_append_new(list, json_null());
                continue;
            }
            auto& b = *ch->bank;
            json_array_append_new(list,
                                  json_pack("{s:s,s:s,s:i,s:s,s:s,s:s,s:i}", "artistId", b.artistId.c_str(),
                                            "sendId", b.id.c_str(), "channel", ch->index, "artist",
                                            b.author().c_str(), "send", b.title().c_str(), "name",
                                            b.label(ch->index).c_str(), "type", int(b.mode[ch->index])));
        }
        int mask = 0;
        for (int i = 0; i < lanes; i++)
            if (muted[i])
                mask |= 1 << i;
        return json_pack("{s:o,s:i}", "routes", list, "muteMask", mask);
    }
    void dataFromJson(json_t* data) override {
        for (int i = 0; i < lanes; i++) {
            muted[i] = json_integer_value(json_object_get(data, "muteMask")) & (1 << i);
            route[i] = nullptr;
            auto* item = json_array_get(json_object_get(data, "routes"), i);
            const char *artistId, *sendId, *artist, *title, *name;
            int k, type;
            if (json_unpack(item, "{s:s,s:s,s:i,s:s,s:s,s:s,s:i}", "artistId", &artistId, "sendId", &sendId,
                            "channel", &k, "artist", &artist, "send", &title, "name", &name, "type", &type) ||
                !validId(artistId) || !validId(sendId) || k < 0 || k >= lanes)
                continue;
            auto* restored = bridge.source(artistId, sendId, true);
            if (!restored) {
                WARN("Signal Cult Link source limit reached. Cannot restore output %d", i + 1);
                continue;
            }
            auto& b = *restored;
            if (!b.online) {
                b.rename(title, artist);
                b.configure(k, name, type);
            }
            route[i] = &b.channels[k];
        }
    }
    void process(const ProcessArgs& a) override {
        for (int i = 0; i < lanes; i++) {
            Channel* ch = route[i].load();
            auto& out = outputs[i];
            bool online = ch && ch->bank->online;
            if (!online || muted[i]) {
                previous[i] = nullptr;
                int n = online ? ch->bank->signal[ch->index].width.load() : 0;
                out.setChannels(std::max(1, n));
                out.clearVoltages();
                out.setVoltage(0.f);
                continue;
            }
            auto& bank = *ch->bank;
            int k = ch->index;
            int type = bank.mode[k];
            SignalFrame frame;
            if (!bank.signal[k].read(frame))
                continue; // Keep the last complete set until the next sample.
            bool reset = previous[i] != ch || mode[i] != type;
            out.setChannels(std::max(1, frame.width));
            if (!frame.width)
                out.setVoltage(0.f);
            for (int v = 0; v < frame.width; ++v) {
                float value = clampVoltage(frame.volts[v]);
                if (type == Trigger || type == Gate) {
                    auto& voice = voices[i][v];
                    if (reset || v >= width[i]) {
                        voice = Voice{};
                        voice.cursor = !reset && type == Trigger
                                           ? bank.signal[k].triggerStart[v].load()
                                           : frame.events[v];
                    }
                    value = voice.process(type, frame.events[v], a);
                }
                out.setVoltage(value, v);
            }
            previous[i] = ch;
            mode[i] = type;
            width[i] = frame.width;
        }
    }
};
struct Rename : ui::TextField {
    std::function<void(std::string)> apply;
    size_t minLen = 1, maxLen = 48;
    ~Rename() override {
        if (password)
            crypto::secureZero(text.data(), text.size());
    }
    void onSelectKey(const SelectKeyEvent& e) override {
        if (e.action == GLFW_PRESS && (e.key == GLFW_KEY_ENTER || e.key == GLFW_KEY_KP_ENTER)) {
            if (text.size() >= minLen && text.size() <= maxLen) {
                apply(text);
                if (auto* overlay = getAncestorOfType<ui::MenuOverlay>())
                    overlay->requestDelete();
            }
            e.consume(this);
            return;
        }
        TextField::onSelectKey(e);
    }
};
void editName(Menu* menu, std::string title, std::string value, std::function<void(std::string)> apply,
              size_t minLen = 1, size_t maxLen = 48, std::string placeholder = "", bool password = false) {
    menu->addChild(createMenuLabel(title + " + Enter"));
    auto* field = new Rename;
    field->box.size.x = 230;
    field->minLen = minLen;
    field->maxLen = maxLen;
    field->placeholder = placeholder;
    field->password = password;
    field->apply = apply;
    field->setText(value);
    menu->addChild(field);
}

std::string describe(Bank* b) {
    return b->author() + " / " + b->title() + " [" + b->artistId.substr(0, 4) + "." + b->id.substr(0, 4) +
           "]";
}
void selectSource(Menu* menu, Receive* receiver, int output) {
    menu->addChild(createMenuItem("Disconnect", "", [receiver, output] {
        if (output < 0)
            receiver->assign(nullptr);
        else
            receiver->route[output] = nullptr;
    }));
    std::map<std::string, std::vector<Bank*>> artists;
    for (auto* b : bridge.available())
        artists[b->artistId].push_back(b);
    if (artists.empty())
        menu->addChild(createMenuLabel("No SEND online"));
    for (auto& entry : artists) {
        auto banks = entry.second;
        menu->addChild(createSubmenuItem(
            banks.front()->author() + " [" + entry.first.substr(0, 4) + "]", "",
            [banks, receiver, output](Menu* artist) {
                for (auto* b : banks) {
                    auto name = b->title() + " [" + b->id.substr(0, 4) + "]";
                    if (output < 0)
                        artist->addChild(createMenuItem(name, "1-8", [receiver, b] { receiver->assign(b); }));
                    else
                        artist->addChild(createSubmenuItem(name, "", [receiver, b, output](Menu* channels) {
                            for (int k = 0; k < lanes; k++) {
                                auto* ch = &b->channels[k];
                                channels->addChild(createCheckMenuItem(
                                    std::to_string(k + 1) + "  " + b->label(k), types[b->mode[k]],
                                    [receiver, output, ch] { return receiver->route[output] == ch; },
                                    [receiver, output, ch] { receiver->route[output] = ch; }));
                            }
                        }));
                }
            }));
    }
}
#include "panels.inc"
} // namespace
#include "plate.hpp"
void registerLink(Plugin* p) {
#ifdef SC_COMBINED
    constexpr const char* plateSlug = "Plate2P";
#else
    constexpr const char* plateSlug = "Plate";
#endif
    instance = p;
    p->addModel(createModel<Session, Panel<Session>>("Session"));
    p->addModel(createModel<Send, Panel<Send>>("Send"));
    p->addModel(createModel<Receive, Panel<Receive>>("Receive"));
    p->addModel(createModel<linkPlates::Plate, linkPlates::Panel>(plateSlug));
}

#ifndef SC_COMBINED
#ifdef _WIN32
__declspec(dllexport)
#endif
void init(rack::Plugin* plugin) {
    registerLink(plugin);
}
#endif

#ifdef __linux__
// Rack callback shared by the standalone and combined builds.
void destroy() {
    shutdownLinkKeyring();
}
#endif
