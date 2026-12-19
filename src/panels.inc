// Panel palette and screw geometry follow the Patchport style guide.
NVGcolor rgb(int c) {
    return nvgRGB(c >> 16, (c >> 8) & 255, c & 255);
}
NVGcolor panelGray(int l, int d) {
    int c = settings::preferDarkPanels ? d : l;
    return nvgRGB(c, c, c);
}
NVGcolor accentColor(bool dark) {
    constexpr int swatches[2][6] = {{0xac2524, 0x7c5c00, 0x117237, 0x264dbc, 0x007062, 0x902e9f},
                                    {0xff5b53, 0xffd714, 0x47d56b, 0x6491ff, 0x20e6c1, 0xe36cf4}};
    return rgb(swatches[dark][accent.load()]);
}
struct Hotspot : widget::OpaqueWidget {
    std::function<void()> action;
    std::function<std::string()> hint;
    ui::Tooltip* tip = nullptr;
    ~Hotspot() override { close(); }
    void close() {
        if (tip)
            tip->requestDelete();
        tip = nullptr;
    }
    void onEnter(const EnterEvent&) override {
        if (!tip && settings::tooltips) {
            tip = new ui::Tooltip;
            tip->text = hint();
            APP->scene->addChild(tip);
        }
    }
    void onLeave(const LeaveEvent&) override { close(); }
    void onButton(const ButtonEvent& e) override {
        if (e.button == GLFW_MOUSE_BUTTON_LEFT && e.action == GLFW_PRESS) {
            close();
            e.consume(this);
            action();
        }
    }
};
struct PanelScrew : widget::TransparentWidget {
    FaceModule* face = nullptr;
    int index = 0;

    void draw(const DrawArgs& args) override {
        auto* vg = args.vg;
        const auto center = box.size.div(2.f);
        nvgSave(vg);
        nvgTranslate(vg, center.x, center.y);

        nvgBeginPath(vg);
        nvgCircle(vg, 0.f, .45f, 6.2f);
        nvgFillColor(vg, panelGray(136, 18));
        nvgFill(vg);

        nvgBeginPath(vg);
        nvgCircle(vg, 0.f, 0.f, 5.85f);
        nvgFillPaint(vg,
                     nvgLinearGradient(vg, 0.f, -5.85f, 0.f, 5.85f, panelGray(249, 104), panelGray(151, 38)));
        nvgFill(vg);

        nvgBeginPath(vg);
        nvgCircle(vg, 0.f, 0.f, 5.15f);
        nvgFillPaint(vg,
                     nvgLinearGradient(vg, 0.f, -5.15f, 0.f, 5.15f, panelGray(227, 70), panelGray(191, 55)));
        nvgFill(vg);

        nvgRotate(vg, face ? face->slots[index] : 0.4f * index);
        nvgBeginPath(vg);
        nvgMoveTo(vg, -.62f, -3.55f);
        nvgLineTo(vg, .62f, -3.55f);
        nvgLineTo(vg, 1.03f, -1.03f);
        nvgLineTo(vg, 3.55f, -.62f);
        nvgLineTo(vg, 3.55f, .62f);
        nvgLineTo(vg, 1.03f, 1.03f);
        nvgLineTo(vg, .62f, 3.55f);
        nvgLineTo(vg, -.62f, 3.55f);
        nvgLineTo(vg, -1.03f, 1.03f);
        nvgLineTo(vg, -3.55f, .62f);
        nvgLineTo(vg, -3.55f, -.62f);
        nvgLineTo(vg, -1.03f, -1.03f);
        nvgClosePath(vg);
        nvgFillColor(vg, panelGray(122, 18));
        nvgFill(vg);
        nvgRestore(vg);
    }
};
struct Ink {
    NVGcontext* vg;
    bool dark = settings::preferDarkPanels;
    NVGcolor text = panelGray(33, 239), dim = panelGray(91, 171), out = dark ? rgb(0x252525) : rgb(0xefefed);
    NVGcolor color = accentColor(dark), glass = accentColor(true);
    int ui = APP->window->uiFont->handle;
    int font(const char* name) {
        auto f = APP->window->loadFont(asset::system(std::string("res/fonts/") + name + ".ttf"));
        return f ? f->handle : ui;
    }
    int title = font("Nunito-Bold"), mono = font("ShareTechMono-Regular"),
        digits = font("DSEG7ClassicMini-Regular");
    void rect(float x, float y, float w, float h, float r, NVGcolor c) {
        nvgBeginPath(vg);
        nvgRoundedRect(vg, x, y, w, h, r);
        nvgFillColor(vg, c);
        nvgFill(vg);
    }
    void label(float x, float y, std::string s, float size, NVGcolor c, int face,
               int align = NVG_ALIGN_CENTER, float width = 0) {
        nvgFontFaceId(vg, face);
        nvgFontSize(vg, size);
        nvgTextAlign(vg, align | NVG_ALIGN_MIDDLE);
        if (width && nvgTextBounds(vg, 0, 0, s.c_str(), nullptr, nullptr) > width) {
            do {
                size_t cut = s.size() - 1;
                while (cut && (s[cut] & 0xc0) == 0x80)
                    --cut;
                s.resize(cut);
            } while (!s.empty() && nvgTextBounds(vg, 0, 0, (s + "..").c_str(), nullptr, nullptr) > width);
            s += "..";
        }
        nvgFillColor(vg, c);
        nvgText(vg, x, y, s.c_str(), nullptr);
    }
    void name(float x, float y, float width, const std::string& value, NVGcolor c) {
        nvgFontFaceId(vg, ui);
        nvgFontSize(vg, 10.5f);
        NVGtextRow rows[2];
        int n = nvgTextBreakLines(vg, value.c_str(), nullptr, width, rows, 2);
        for (int i = 0; i < n; i++) {
            auto end = i == 1 ? value.c_str() + value.size() : rows[i].end;
            label(x, y + (n > 1 ? i * 11 - 5.5f : 0), std::string(rows[i].start, end), 10.5f, c, ui,
                  NVG_ALIGN_LEFT, width);
        }
    }
    void dot(float x, float y, bool on) {
        if (on) {
            auto glow = nvgRadialGradient(vg, x, y, 1, 7, nvgTransRGBAf(color, dark ? .55f : .28f),
                                          nvgTransRGBAf(color, 0));
            nvgBeginPath(vg);
            nvgCircle(vg, x, y, 7);
            nvgFillPaint(vg, glow);
            nvgFill(vg);
        }
        rect(x - 2.5, y - 2.5, 5, 5, 2.5, on ? color : panelGray(172, 68));
    }
};
template <class M> struct Panel : ModuleWidget {
    static constexpr bool session = std::is_same_v<M, Session>;
    static constexpr bool send = std::is_same_v<M, Send>;
    std::shared_ptr<window::Svg> logos[2];
    unsigned last[lanes]{};
    double flash[lanes]{};
    void hit(float x, float y, float w, float h, std::function<void()> action,
             std::function<std::string()> hint) {
        auto* button = createWidget<Hotspot>(Vec(x, y));
        button->box.size = Vec(w, h);
        button->action = action;
        button->hint = hint;
        addChild(button);
    }
    Panel(M* m) {
        setModule(m);
        std::string path = std::string("res/") + (session ? "Session" : send ? "Send" : "Receive");
        setPanel(
            createPanel(asset::plugin(instance, path + ".svg"), asset::plugin(instance, path + "-dark.svg")));
        for (int i = 0; i < 2; i++)
            logos[i] = window::Svg::load(asset::plugin(instance, i ? "res/brand/signal-cult-dark.svg"
                                                                   : "res/brand/signal-cult-light.svg"));
        for (int i = 0; i < 4; i++) {
            auto* screw = createWidget<PanelScrew>(Vec(i % 2 ? box.size.x - 15 : 0, i >= 2 ? 365 : 0));
            screw->box.size = Vec(15, 15);
            screw->face = m;
            screw->index = i;
            addChild(screw);
        }
        if constexpr (session) {
            for (int i = 0; i < 2; i++) {
                addParam(createParamCentered<LEDButton>(Vec(81, 142 + 38 * i), m, i));
                addInput(createInputCentered<PJ301MPort>(Vec(31, 142 + 38 * i), m, i));
                addParam(createParamCentered<LEDButton>(Vec(31 + 56 * i, 231), m, Session::DOWN + i));
            }
            addParam(createParamCentered<CKSSThree>(Vec(31, 284), m, Session::GRID));
            const int order[] = {Session::CLK,     Session::BAR,       Session::PHRASE,
                                 Session::RUN_OUT, Session::RESET_OUT, Session::PHASE};
            for (int i = 0; i < 6; i++)
                addOutput(createOutputCentered<PJ301MPort>(Vec(179, 142 + 38 * i), m, order[i]));
            if (!m)
                return;
            hit(
                131, 9, 62, 26,
                [] {
                    if (!bridge.active) {
                        bridge.start();
                    } else {
                        auto* menu = createMenu();
                        menu->addChild(createCheckMenuItem(
                            "Lock session", "Block new peers", [] { return bridge.sessionLocked.load(); },
                            [] { bridge.setSessionLocked(!bridge.sessionLocked.load()); }));
                        menu->addChild(createMenuItem("Disconnect", bridge.currentBindAddress(),
                                                      [] { bridge.stop(); }));
                    }
                },
                [] {
                    std::string addr = bridge.currentBindAddress();
                    if (!bridge.active)
                        return "Connect encrypted session (" + addr + ")";
                    return std::string("Encrypted session active (") + addr +
                           (bridge.sessionLocked.load() ? ", locked)" : ")");
                });
            hit(
                7, 47, 196, 69,
                [] {
                    editName(createMenu(), "Artist", bridge.artistName(),
                             [](std::string s) { bridge.identify("", s); });
                },
                [] { return bridge.artistName() + " — edit artist name"; });
        } else {
            for (int i = 0; i < lanes; i++) {
                int y = 66 + 38 * i;
                if constexpr (send)
                    addInput(createInputCentered<PJ301MPort>(Vec(31, y), m, i));
                else
                    addOutput(createOutputCentered<PJ301MPort>(Vec(152, y), m, i));
                if (!m)
                    continue;
                if constexpr (send) {
                    auto b = m->bank;
                    hit(
                        49, y - 18, 124, 36,
                        [b, i] {
                            auto* menu = createMenu();
                            editName(menu, "Channel", b->label(i),
                                     [b, i](std::string s) { b->configure(i, s, b->mode[i]); });
                            for (int k = 0; k <= Pitch; k++)
                                menu->addChild(createCheckMenuItem(
                                    types[k], "", [b, i, k] { return b->mode[i] == k; },
                                    [b, i, k] { b->configure(i, b->label(i), k); }));
                        },
                        [b, i] { return b->title() + " / " + b->label(i) + "  " + types[b->mode[i]]; });
                } else {
                    hit(
                        7, y - 18, 99, 36, [m, i] { selectSource(createMenu(), m, i); },
                        [m, i] {
                            auto* ch = m->route[i].load();
                            return ch ? describe(ch->bank) + " / " + ch->bank->label(ch->index)
                                      : std::string("Choose a source");
                        });
                    hit(
                        106, y, 25, 16, [m, i] { m->muted[i] = !m->muted[i]; },
                        [m, i] { return m->muted[i] ? "Unmute output" : "Mute output to 0 V"; });
                }
            }
            if (!m)
                return;
            if constexpr (send)
                hit(
                    88, 8, 78, 27,
                    [m] {
                        editName(createMenu(), "SEND name", m->bank->title(),
                                 [b = m->bank](std::string s) { b->rename(s); });
                    },
                    [m] { return m->bank->title() + " — rename SEND"; });
            else
                hit(
                    116, 8, 50, 27, [m] { selectSource(createMenu(), m, -1); },
                    [] { return "Route all eight outputs"; });
        }
    }
    void appendContextMenu(Menu* menu) override {
        auto* m = static_cast<M*>(module);
        if (!m)
            return;
        if constexpr (session) {
            menu->addChild(createMenuItem(bridge.active ? "Disconnect" : "Connect encrypted session",
                                          bridge.currentBindAddress(), [] {
                                              if (bridge.active)
                                                  bridge.stop();
                                              else
                                                  bridge.start();
                                          }));
            menu->addChild(createCheckMenuItem(
                "Lock session", bridge.sessionLocked.load() ? "ON" : "OFF",
                [] { return bridge.sessionLocked.load(); },
                [] { bridge.setSessionLocked(!bridge.sessionLocked.load()); }));
            menu->addChild(new ui::MenuSeparator);
            if (settingsError)
                menu->addChild(createMenuLabel("Settings error — check Rack log before reconnecting"));
            menu->addChild(createSubmenuItem("Session key", bridge.maskedSessionKey(), [](Menu* sub) {
                sub->addChild(createMenuLabel("Key: " + bridge.maskedSessionKey()));
                sub->addChild(createMenuItem("Copy session key", "", [] {
                    std::string key = bridge.sessionKeyCopy();
                    if (!key.empty() && APP && APP->window && APP->window->win)
                        glfwSetClipboardString(APP->window->win, key.c_str());
                    if (!key.empty())
                        crypto::secureZero(key.data(), key.size());
                }));
                sub->addChild(createMenuItem("Paste session key", "", [] {
                    if (!APP || !APP->window || !APP->window->win)
                        return;
                    const char* clip = glfwGetClipboardString(APP->window->win);
                    if (!clip)
                        return;
                    std::string raw(clip);
                    size_t a = raw.find_first_not_of("\t\r\n");
                    size_t b = raw.find_last_not_of("\t\r\n");
                    if (a == std::string::npos)
                        return;
                    std::string trimmed = raw.substr(a, b - a + 1);
                    if (bridge.setSessionKey(trimmed)) {
                        saveLocalSecurity();
                        if (bridge.active) {
                            bridge.stop();
                            bridge.start();
                        }
                    }
                    crypto::secureZero(raw.data(), raw.size());
                    crypto::secureZero(trimmed.data(), trimmed.size());
                }));
                editName(
                    sub, "Custom passphrase (8-128 bytes)", "",
                    [](std::string s) {
                        if (bridge.setSessionKey(s)) {
                            saveLocalSecurity();
                            if (bridge.active) {
                                bridge.stop();
                                bridge.start();
                            }
                        }
                        if (!s.empty())
                            crypto::secureZero(s.data(), s.size());
                    },
                    8, 128, "Enter passphrase", true);
                sub->addChild(createMenuItem("Generate new session key", "", [] {
                    std::string fresh = crypto::generateRoomKey();
                    if (bridge.setSessionKey(fresh)) {
                        saveLocalSecurity();
                        if (bridge.active) {
                            bridge.stop();
                            bridge.start();
                        }
                    }
                    if (!fresh.empty())
                        crypto::secureZero(fresh.data(), fresh.size());
                }));
                sub->addChild(createMenuLabel("Stored locally — never saved in patches"));
            }));
            menu->addChild(createSubmenuItem("Network interface", bridge.currentBindAddress(), [](Menu* sub) {
                auto current = bridge.currentBindAddress();
                for (const auto& iface : listAllowedInterfaces()) {
                    std::string addr = iface.address;
                    std::string label = iface.name + " (" + addr + ")";
                    sub->addChild(createCheckMenuItem(
                        label, iface.loopback ? "Safe default" : "Private LAN",
                        [current, addr] { return current == addr; },
                        [addr] {
                            if (bridge.setBindAddress(addr)) {
                                saveLocalSecurity();
                                if (bridge.active) {
                                    bridge.stop();
                                    bridge.start();
                                }
                            }
                        }));
                }
            }));
            menu->addChild(createCheckMenuItem(
                "Ableton Link LAN sync", "Unencrypted UDP",
                [] { return bridge.abletonLinkEnabled.load(); },
                [] {
                    bridge.abletonLinkEnabled = !bridge.abletonLinkEnabled.load();
                    saveLocalSecurity();
                }));
            menu->addChild(createSubmenuItem("Approved peers", "", [](Menu* sub) {
                auto list = bridge.approvedPeers();
                if (list.empty()) {
                    sub->addChild(createMenuLabel("No approved peers yet"));
                } else {
                    sub->addChild(createMenuLabel("Click a peer to revoke & disconnect"));
                    for (const auto& [id, name] : list) {
                        sub->addChild(createMenuItem(name + " [" + id.substr(0, 4) + "]", "Revoke",
                                                     [id] { bridge.revokeArtist(id); }));
                    }
                }
                sub->addChild(new ui::MenuSeparator);
                sub->addChild(createMenuItem("Reset approved & blocked list", "",
                                             [] { bridge.clearApprovedArtists(); }));
            }));
            menu->addChild(new ui::MenuSeparator);
            menu->addChild(createSubmenuItem("Link accent", "", [](Menu* choices) {
                const char* names[] = {"Red", "Yellow", "Green", "Blue", "Turquoise", "Purple"};
                for (int i = 0; i < 6; i++)
                    choices->addChild(
                        createCheckMenuItem(names[i], "", [i] { return accent == i; }, [i] { accent = i; }));
            }));
            editName(menu, "Artist", bridge.artistName(), [](std::string s) { bridge.identify("", s); });
            if (!bridge.active)
                menu->addChild(createMenuItem("New artist ID for copied patch", "",
                                              [] { bridge.identify(newId(), bridge.artistName()); }));
            menu->addChild(createMenuLabel("Online sources"));
            for (auto* b : bridge.available())
                menu->addChild(createMenuLabel(describe(b)));
        } else if constexpr (send) {
            auto bank = m->bank;
            editName(menu, "SEND name", bank->title(), [bank](std::string s) { bank->rename(s); });
            for (int i = 0; i < lanes; i++)
                menu->addChild(
                    createSubmenuItem(std::to_string(i + 1) + "  " + bank->label(i), types[bank->mode[i]],
                                      [bank, i](Menu* sub) {
                                          editName(sub, "Channel", bank->label(i), [bank, i](std::string s) {
                                              bank->configure(i, s, bank->mode[i]);
                                          });
                                          for (int k = 0; k <= Pitch; k++)
                                              sub->addChild(createCheckMenuItem(
                                                  types[k], "", [bank, i, k] { return bank->mode[i] == k; },
                                                  [bank, i, k] { bank->configure(i, bank->label(i), k); }));
                                      }));
        } else {
            menu->addChild(
                createSubmenuItem("All eight outputs", "", [m](Menu* sub) { selectSource(sub, m, -1); }));
            for (int i = 0; i < lanes; i++) {
                Channel* ch = m->route[i].load();
                auto source = ch ? describe(ch->bank) + " / " + ch->bank->label(ch->index) : "Unassigned";
                menu->addChild(createSubmenuItem("Output " + std::to_string(i + 1), source,
                                                 [m, i](Menu* sub) { selectSource(sub, m, i); }));
            }
        }
    }
    ~Panel() override {
        if (session && module)
            bridge.stop();
    }

    void draw(const DrawArgs& a) override {
        ModuleWidget::draw(a);
        auto* m = static_cast<M*>(module);
        auto* vg = a.vg;
        nvgSave(vg);
        Ink g{vg};
        auto logo = logos[g.dark];
        if (logo) {
            nvgSave(vg);
            nvgTranslate(vg, 14, 7);
            float scale = 28.f / logo->getSize().y;
            nvgScale(vg, scale, scale);
            logo->draw(vg);
            nvgRestore(vg);
        }
        nvgTextLetterSpacing(vg, .6f);
        g.label(45, 21,
                session ? "session"
                : send  ? "send"
                        : "receive",
                14, panelGray(33, 255), g.title, NVG_ALIGN_LEFT);
        nvgTextLetterSpacing(vg, 1);
        g.label(box.size.x / 2, 370, "SIGNAL CULT LINK", 8, g.text, g.title);
        nvgTextLetterSpacing(vg, 0);
        const int right = box.size.x - 15;
        int left = session ? 131 : send ? 90 : 116;
        g.rect(left, 11, right - left, 21, 4, rgb(0x10100e));
        std::string action;
        if constexpr (session) {
            bool local = bridge.isLoopback();
            if (!bridge.active)
                action = local ? "LOC OFF" : "LAN OFF";
            else if (bridge.sessionLocked.load())
                action = "LOCKED";
            else
                action = local ? "LOC ON" : "LAN ON";
        } else if constexpr (send)
            action = m ? m->bank->title() : "Send 1";
        else
            action = "ALL 8";
        g.label((right + left) / 2.f, 21, action, 11, g.glass, g.mono, NVG_ALIGN_CENTER, right - left - 6);
        if constexpr (session) {
            auto pos = bridge.position.load();
            auto beat = std::max<int64_t>(0, pos) / Transport::unit;
            bool live = pos >= 0;
            g.label(15, 59, m ? bridge.artistName() : "Artist", 11, g.glass, g.mono, NVG_ALIGN_LEFT, 116);
            g.label(195, 59,
                    pos == Transport::waiting ? "ARMED"
                    : live                    ? "PLAY"
                                              : "STOP",
                    11, g.glass, g.mono, NVG_ALIGN_RIGHT);
            g.label(15, 82, string::f("%.1f", double(bridge.bpm.load())), 19, g.glass, g.digits,
                    NVG_ALIGN_LEFT);
            g.label(194, 82,
                    string::f("%02d.%d.%d", int(beat / 16 + 1), int(beat / 4 % 4 + 1), int(beat % 4 + 1)), 16,
                    g.glass, g.mono, NVG_ALIGN_RIGHT, 84);
            for (int i = 0; i < 16; i++)
                g.rect(15 + 11 * i + 2 * (i / 4), 101, 9, 5, 1,
                       nvgTransRGBAf(g.glass, live && beat % 16 == i ? 1.f
                                              : i % 4 == 0           ? .45f
                                                                     : .2f));
            const char* names[] = {"CLK", "BAR", "PHRASE", "RUN", "RST", "PHASE"};
            for (int i = 0; i < 6; i++)
                g.label(158, 142 + 38 * i, names[i], 9, g.out, g.title, NVG_ALIGN_RIGHT);
            if (m && m->resetCount != last[0]) {
                last[0] = m->resetCount;
                flash[0] = system::getTime() + .15;
            }
            for (int i = 0; i < 2; i++) {
                g.label(54, 142 + 38 * i, i ? "RST" : "RUN", 8, g.text, g.title);
                g.dot(102, 142 + 38 * i, i ? flash[0] > system::getTime() : live);
            }
            g.label(60, 211, "TEMPO  /  BPM", 9, g.dim, g.title);
            g.label(47, 231, "-", 12, g.text, g.title);
            g.label(71, 231, "+", 12, g.text, g.title);
            g.label(77, 271, "LAUNCH", 8, g.dim, g.title);
            int grid = m ? int(m->params[Session::GRID].getValue()) : 1;
            g.label(77, 290, grid == 0 ? "BEAT" : grid == 1 ? "BAR" : "PHRASE", 12, g.color, g.mono);
            std::string status = bridge.abletonLinkEnabled.load()
                                     ? string::f("LINK %d  RX %d", int(bridge.peers), int(bridge.connected))
                                     : string::f("LINK OFF RX %d", int(bridge.connected));
            g.label(60, 332, status, 11, g.text, g.mono);
        } else {
            for (int i = 0; i < lanes; i++) {
                Channel* ch = nullptr;
                bool muted = false;
                if constexpr (send) {
                    if (m)
                        ch = &m->bank->channels[i];
                } else if (m) {
                    ch = m->route[i];
                    muted = m->muted[i];
                }
                float y = 66 + 38 * i;
                int type = ch ? ch->bank->mode[ch->index].load() : i % 4;
                bool available = ch && (send ? m->inputs[i].isConnected() : ch->bank->online.load());
                SignalFrame frame;
                if (ch) {
                    auto& jack = ch->bank->signal[ch->index];
                    if (!jack.read(frame) && !jack.read(frame))
                        frame.width = 0;
                }
                unsigned count = 0;
                bool high = false;
                for (int v = 0; v < frame.width; ++v) {
                    count += frame.events[v];
                    high |= type == Gate ? bool(frame.events[v] & 1) : std::abs(frame.volts[v]) > .01f;
                }
                double now = system::getTime();
                if (count != last[i])
                    flash[i] = now + 0.12;
                last[i] = count;
                if (type == Trigger)
                    high = flash[i] > now;
                bool poly = frame.width > 1;
                g.dot(send ? 164 : 118, y - 7, available && !muted && high);
                std::string title = ch     ? ch->bank->label(ch->index)
                                    : send ? "Channel " + std::to_string(i + 1)
                                           : "Select source";
                if constexpr (send) {
                    g.label(12, y, std::to_string(i + 1), 8, g.dim, g.mono);
                    g.name(54, y - 5, 102, title, g.text);
                    g.label(54, y + 10, types[type], 9, g.color, g.mono, NVG_ALIGN_LEFT);
                    std::string value = poly ? string::f("POLY %d", frame.width)
                                        : type == Trigger ? (high ? "TRIG" : "READY")
                                        : type == Gate  ? (high ? "HIGH" : "LOW")
                                                        : string::f("%+.2f V", double(frame.volts[0]));
                    g.label(166, y + 10, available ? value : "--", 9, g.dim, g.mono, NVG_ALIGN_RIGHT, 71);
                } else {
                    g.name(12, y - 5, 92, title, muted ? g.dim : g.text);
                    std::string source = ch ? (available ? std::string(types[type]) + (poly ? string::f(" x%d ", frame.width) : " ") : "OFFLINE ") +
                                                  ch->bank->author() + "/" + ch->bank->title()
                                            : "OUT " + std::to_string(i + 1);
                    g.label(12, y + 10, source, 9, ch && available ? g.color : g.dim, g.mono, NVG_ALIGN_LEFT,
                            93);
                    g.rect(106, y + 1, 24, 13, 3, muted ? g.color : panelGray(203, 53));
                    g.label(118, y + 7, muted ? "MUTE" : "M", 7.5f, muted ? g.out : g.text, g.title);
                }
            }
        }
        nvgRestore(vg);
    }
};
