// The window of WT Synth FX (included by PluginEditor.cpp in place of the one of the synth): the page "Effekte" alone, with undo, "Mono" and the key.
struct WTSynthEditor::Content final : Component, FileDragAndDropTarget
{
    explicit Content (WTSynthProcessor& p) : proc (p)
    {
        setComponentID ("content");
        fx = std::make_unique<FxTab> (p, assets); addAndMakeVisible (*fx); fx->setBounds (0, 0, kLogicalW, kLogicalH); fx->setComponentID ("fxTab");
        history = std::make_unique<HistoryButtons> (p, assets); addAndMakeVisible (*history); history->setBounds (36, 536, HistoryButtons::kW, 44);
        ab = std::make_unique<AbButtons> (p, assets); addAndMakeVisible (*ab); ab->setBounds (119, 536, AbButtons::kW, AbButtons::kH);
        mono = std::make_unique<MonoButton> (p.mono, assets); addAndMakeVisible (*mono); mono->setBounds (806, 14, 2 * MonoButton::kW + 6, MonoButton::kH / 2);
        meter = std::make_unique<OutputMeter> (p, assets); addAndMakeVisible (*meter); meter->setBounds (936, 6, OutputMeter::kW, OutputMeter::kH);
        statusBar = std::make_unique<StatusBar> (assets); addAndMakeVisible (*statusBar); statusBar->setBounds (24, 582, 912, 18); statusBar->setPageName ("Effekte");
        info = std::make_unique<InfoButton> (assets, [this] { about->setVisible (true); about->toFront (false); }); addAndMakeVisible (*info); info->setBounds (874, 548, 50, 22);
        about = std::make_unique<AboutPanel> (assets); addChildComponent (*about); about->setBounds (60, 60, 840, 456); about->setComponentID ("about");
        entry = std::make_unique<ValueEntry> (assets); addChildComponent (*entry); entry->setComponentID ("valueEntry");
        paramMenu = std::make_unique<ParamMenu> (p, assets, [this] (ParamWidget& t) { entry->open (t, getLocalArea (&t, t.getLocalBounds()), getLocalBounds()); });
        addChildComponent (*paramMenu);
        std::function<void (Component&)> gather = [&] (Component& c)
        {
            if (auto* pw = dynamic_cast<ParamWidget*> (&c))
            {
                pw->statusBar = statusBar.get();
                if (dynamic_cast<Knob*> (&c) != nullptr || dynamic_cast<PebbleSlider*> (&c) != nullptr)
                {
                    pw->typeIn = [this] (ParamWidget& t) { entry->open (t, getLocalArea (&t, t.getLocalBounds()), getLocalBounds()); };
                    pw->openMenu = [this] (ParamWidget& t) { paramMenu->open (t, getLocalArea (&t, t.getLocalBounds()), getLocalBounds(), nullptr); };
                }
            }
            if (auto* l = dynamic_cast<Live*> (&c)) lives.push_back ({ &c, l });
            for (auto* k : c.getChildren()) gather (*k);
        };
        gather (*this); setInterceptsMouseClicks (false, true);
    }
    void dismissMenuIfOutside (Component* hit)
    {
        if (paramMenu != nullptr && paramMenu->isVisible() && hit != paramMenu.get() && ! paramMenu->isParentOf (hit))
            paramMenu->close();
    }
    // an audio file dropped while "Eigener Raum" is in front or under the mouse becomes the room
    bool isInterestedInFileDrag (const StringArray& f) override { return ! f.isEmpty() && SoundTab::wanted (f[0]); }
    void filesDropped (const StringArray& f, int x, int y) override { if (fx->takesDrop ({ x, y })) for (auto& n : f) if (SoundTab::wanted (n)) { fx->drop (File (n), { x, y }); return; } }

    bool shown (const Component* c) const { for (; c != nullptr && c != this; c = c->getParentComponent()) if (! c->isVisible()) return false; return true; }
    void tick() {}
    void refresh()
    {
        for (auto& l : lives) if (shown (l.first)) l.second->look();
        if (auto* c = entry->target.getComponent(); c != nullptr && ! shown (c)) entry->close();
        if (auto* c = paramMenu->target.getComponent(); c != nullptr && ! shown (c)) paramMenu->close();
    }
    void paint (Graphics& g) override
    {
        pageText (g, assets, "WT Synth FX", { 36, 4, 300, 46 }, 40.0f, kPaper, Justification::centredLeft, false);
        pageText (g, assets, u8 ("Effekte f\xc3\xbcr diese Spur"), { 262, 14, 400, 30 }, 18.0f, kPaper, Justification::centredLeft, false);
    }
    WTSynthProcessor& proc; SharedResourcePointer<Assets> sharedAssets; const Assets& assets { *sharedAssets }; std::vector<std::pair<Component*, Live*>> lives;
    std::unique_ptr<FxTab> fx; std::unique_ptr<HistoryButtons> history; std::unique_ptr<AbButtons> ab; std::unique_ptr<MonoButton> mono; std::unique_ptr<OutputMeter> meter; std::unique_ptr<StatusBar> statusBar; std::unique_ptr<InfoButton> info; std::unique_ptr<AboutPanel> about; std::unique_ptr<ValueEntry> entry; std::unique_ptr<ParamMenu> paramMenu;
};
