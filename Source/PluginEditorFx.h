// Page "Effekte" (included by PluginEditor.cpp inside its namespace, after the widgets it uses).
// Ten places as tiles on top (drag a tile onto another = swap, click = choose), below them which way the chosen place belongs to and what it works on, then the chosen module: at most four large
// knobs, everything else under "Mehr". "Wege" opens the sheet with everything that belongs to no single place: what each source sends to the ways A and B, their levels, the old send.
struct FxPanel { int module; const char* engine; int engineMin, engineMax; const char* head[4]; const char* big[4]; const char* more[12]; const char* note; };
static const FxPanel kFxPanels[] = {
    { wts::fxDrive, "drive_ext", 0, 0, { "drive_ext", "drive_mode", "dist_aa" }, { "drive", "tone", "dist_bias", "dist_fb" }, { "dist_comp", "xover_dry", "xover_hz" }, "Bringt immer 38 Samples Laufzeit mit, auch wenn sie nicht in der Kette steckt: so verschiebt sich beim Umstecken nichts." },
    { wts::fxDrive, "drive_ext", 1, 3, { "drive_ext" }, { "drive", "tone", "dist_bias", "dist_comp" }, { "xover_dry", "xover_hz" }, "R\xc3\xb6hre: warm und unsymmetrisch. Band: weich und tr\xc3\xa4ge. Diode: kratzig." },
    { wts::fxDrive, "drive_ext", 4, 6, { "drive_ext" }, { "drive", "tone", "dist_bias", "dist_comp" }, { "xover_dry", "xover_hz" }, "Sinusfalter: faltet den Klang immer weiter ein. Gleichrichter: rutscht eine Oktave hoch. Nulldurchgang: Leises br\xc3\xb6" "ckelt, mehr Verzerrung f\xc3\xbcllt es auf." },
    { wts::fxDrive, "drive_ext", 7, 99, { "drive_ext" }, { "drive", "tone", "dist_bias", "dist_comp" }, { "xover_dry", "xover_hz" }, "Die Kennlinie ist Kurve 2 aus Bewegung: links die tiefsten Ausschl\xc3\xa4ge der Welle, rechts die h\xc3\xb6" "chsten. Eine Gerade von unten links nach oben rechts \xc3\xa4ndert nichts." },
    { wts::fxEcho, "echo_engine", 0, 0, { "echo_engine", "echo_sync", "echo_mode" }, { "echo_mix", "echo_time", "echo_fb", "echo_lp" }, { "echo_hp", "echo_duck", "echo_offset" }, "Zeit wirkt nur, wenn der Takt auf Frei steht. Ducking: das Echo tritt zur\xc3\xbc" "ck, solange eine Taste gehalten wird." },
    { wts::fxEcho, "echo_engine", 7, 7, { "echo_engine", "echo_sync", "echo_mode" }, { "echo_mix", "echo_fb", "echo2_pitch", "echo_time" }, { "echo_lp", "echo_hp", "echo_duck", "echo_offset" }, "Jede Wiederholung klettert um die Tonh\xc3\xb6he weiter: +12 = immer eine Oktave h\xc3\xb6her. Klar bei T\xc3\xb6nen und Akkorden, am sch\xc3\xb6nsten ab etwa 1/4 Sekunde Zeit." },
    { wts::fxEcho, "echo_engine", 1, 99, { "echo_engine", "echo_sync", "echo_mode", "echo2_heads" }, { "echo_mix", "echo_fb", "echo2_age", "echo2_diff" }, { "echo_time", "echo_lp", "echo_hp", "echo2_sat", "echo_duck", "echo_offset" }, "Alter: Gleichlauf, H\xc3\xb6hen und Rauschen eines gebrauchten Ger\xc3\xa4ts." },
    { wts::fxSpace, "chorus_ext", 0, 0, { "chorus_ext", "chorus_mode" }, { "chorus_mix", "disp_amt", nullptr, nullptr }, { "xover_hz" }, "Chorus und Disperser arbeiten nur \xc3\xbc" "ber der Weiche, der Bass bleibt mittig." },
    { wts::fxSpace, "chorus_ext", 1, 99, { "chorus_ext" }, { "chorus_mix", "chorus2_rate", "chorus2_depth", "chorus2_tone" }, { "disp_amt" }, "" },
    { wts::fxHall, "rev_engine", 0, 0, { "rev_engine" }, { "reverb_mix", "reverb_time", "reverb_damp", "reverb_pre" }, { "reverb_low" }, "Der bisherige Hall. Hall 2 klingt dichter und hat Raum, Platte, Halle, Wolke, Feder, Shimmer und Freeze." },
    { wts::fxHall, "rev_engine", 1, 99, { "rev_engine", "rev2_char", "rev2_freeze" }, { "reverb_mix", "reverb_time", "rev2_size", "rev2_shim" }, { "reverb_pre", "reverb_low", "rev2_er", "rev2_mod", "rev2_lo_rt", "rev2_hi_hz" }, "Freeze friert den Raum ein: er klingt weiter, bis man ihn wieder ausschaltet." },
    { wts::fxMultiDrive, nullptr, 0, 99, { "mbd_on" }, { "mbd_mix", "mbd_lo_drv", "mbd_mid_drv", "mbd_hi_drv" }, { "mbd_f2" }, "Drei B\xc3\xa4nder, jedes mit eigener Zerre: der Bass kann sauber bleiben." },
    { wts::fxCrush, nullptr, 0, 99, { "crush_bass_clean" }, { "crush_mix", "crush_bits", "crush_rate", "crush_dither" }, {}, "Weniger Bits und weniger Abtastrate. Bass sauber l\xc3\xa4sst die Tiefen heil." },
    { wts::fxPhaser, nullptr, 0, 99, { "phaser_stages", "phaser_sync" }, { "phaser_mix", "phaser_rate", "phaser_depth", "phaser_fb" }, { "phaser_freq" }, "" },
    { wts::fxFlanger, nullptr, 0, 99, { "flang_tzf" }, { "flang_mix", "flang_rate", "flang_depth", "flang_fb" }, { "flang_manual" }, "Durch Null: die Bewegung l\xc3\xa4uft durch den Punkt, an dem beide Kopien gleich sp\xc3\xa4t sind." },
    { wts::fxRotor, nullptr, 0, 99, { "rotor_speed" }, { "rotor_mix", "rotor_drive", "rotor_bal", "rotor_spread" }, {}, "Horn und Trommel drehen sich verschieden schnell und brauchen Zeit zum Anlaufen." },
    { wts::fxShifter, nullptr, 0, 99, { "fshift_stereo" }, { "fshift_mix", "fshift_hz", "fshift_fine", "fshift_fb" }, { "fshift_time", "fshift_blur" }, "Verschiebt jeden Teilton um gleich viele Hertz: klein = Schweben, gro\xc3\x9f = Metall. Mit Zeit und R\xc3\xbc" "ckkopplung wird daraus eine Spirale." },
    { wts::fxTremolo, nullptr, 0, 99, { "trem_mode", "trem_sync" }, { "trem_depth", "trem_rate", "trem_shape", nullptr }, {}, "" },
    { wts::fxComp, nullptr, 0, 99, {}, { "comp_mix", "comp_thresh", "comp_ratio", "comp_makeup" }, { "comp_att", "comp_rel", "comp_sc_hp" }, "" },
    { wts::fxPress, nullptr, 0, 99, {}, { "mbc_depth", "mbc_time", "mbc_up", "mbc_dn" }, { "mbc_lo_gain", "mbc_mid_gain", "mbc_hi_gain" }, "Hebt Leises und dr\xc3\xbc" "ckt Lautes, in drei B\xc3\xa4ndern. Stille bleibt still." },
    { wts::fxTransient, nullptr, 0, 99, { "trans_on" }, { "trans_att", "trans_sus", "trans_speed", nullptr }, {}, "Mehr oder weniger Anschlag, mehr oder weniger Ausklang." },
    { wts::fxEq, nullptr, 0, 99, { "eq_on" }, { "eq_b1_db", "eq_b2_db", "eq_b3_db", "eq_b4_db" }, { "eq_b1_hz", "eq_b2_hz", "eq_b3_hz", "eq_b4_hz", "eq_b2_q", "eq_b3_q" }, "" },
    { wts::fxBody, nullptr, 0, 99, {}, { "body_mix", "body_decay", "body_morph", "body_auto_morph" }, { "body_tune", "body_diffuse" }, "Der Ton regt den geladenen Klang A an wie einen Raum und wandert im Ausklang zu Klang B. Ohne geladenen Klang klingt ein Holzk\xc3\xb6rper." },
    { wts::fxChord, nullptr, 0, 99, { "chord_hold" }, { "chord_mix", "chord_decay", "chord_symp", "chord_stiff" }, {}, "Der Hall singt die Akkorde nach, die du spielst." },
    { wts::fxSpectral, "specfx_mode", 0, 0, { "specfx_mode", "specfx_freeze", "specfx_when" }, { "specfx_mix", "specfx_amt", "specfx_time", nullptr }, {}, "Friert ein, was gerade klingt, und h\xc3\xa4lt es als Fl\xc3\xa4" "che. Hand: solange Einfrieren an ist. Jeder Anschlag / Jeder Takt: von selbst ein neues Bild." },
    { wts::fxSpectral, "specfx_mode", 1, 1, { "specfx_mode" }, { "specfx_mix", "specfx_time", "specfx_tilt", "specfx_amt" }, {}, "Der Klang zerflie\xc3\x9ft. Rauschen / T\xc3\xb6ne: links bleibt der Hauch stehen, rechts bleiben die T\xc3\xb6ne stehen." },
    { wts::fxSpectral, "specfx_mode", 2, 2, { "specfx_mode", "specfx_sync", "specfx_pattern" }, { "specfx_mix", "specfx_fb", "specfx_steps", nullptr }, {}, "Tiefe und hohe Anteile kommen zu verschiedenen Zeiten wieder, immer auf dem Raster. Schritte: wie weit sie auseinanderliegen." },
    { wts::fxSpectral, "specfx_mode", 3, 99, { "specfx_mode", "specfx_freeze", "specfx_when" }, { "specfx_mix", "specfx_amt", "specfx_time", nullptr }, {}, "Friert ein, was gerade klingt, und h\xc3\xa4lt es als Fl\xc3\xa4" "che. Hand: solange Einfrieren an ist. Jeder Anschlag / Jeder Takt: von selbst ein neues Bild." },
    { wts::fxRoom, nullptr, 0, 99, { "conv_rev", "conv_sync", "conv_front" }, { "conv_mix", "conv_len", "conv_pre", "conv_tone" }, { "conv_tune" }, "Im Raum einmal klatschen, aufnehmen, hier laden." },
    { wts::fxFilter, nullptr, 0, 99, { "ffx_kind" }, { "ffx_hz", "ffx_res", "ffx_var", "ffx_mix" }, { "ffx_drv" }, "Ein Filter f\xc3\xbcr alles, dieselben Arten wie in der Stimme. Var bedeutet bei jeder Art etwas anderes, beim Kamm die Tonh\xc3\xb6he (C2 bis C6)." },
    { wts::fxTool, nullptr, 0, 99, { "util_flipl", "util_flipr" }, { "util_hp", "util_lp", "util_width", "util_gain" }, { "util_mono", "util_pan" }, "20 Hz und 20000 Hz schalten die beiden Filter aus. Mono unter: 0 = aus." },
    { wts::fxDrive2, nullptr, 0, 99, { "zr2_type" }, { "zr2_amt", "zr2_mix", "zr2_hp", "zr2_gain" }, { "zr2_bias" }, "Eine zweite Zerre neben der ersten. Der Bass unter der Grenze wird nicht verzerrt und kommt nur \xc3\xbc" "ber den trockenen Anteil durch." },
    { wts::fxEq2, nullptr, 0, 99, { "eqb_on" }, { "eqb_b1_db", "eqb_b2_db", "eqb_b3_db", "eqb_b4_db" }, { "eqb_b1_hz", "eqb_b2_hz", "eqb_b3_hz", "eqb_b4_hz", "eqb_b2_q", "eqb_b3_q" }, "" },
    { wts::fxGranular, nullptr, 0, 99, { "gran_sync" }, { "gran_mix", "gran_size", "gran_dens", "gran_pitch" }, { "gran_spray", "gran_rev", "gran_oct", "gran_fb" }, "Streut kurze St\xc3\xbc" "cke des Klangs. Dichte wirkt nur, wenn der Takt auf Frei steht. Mit Takt beginnt jedes Korn auf dem Raster." },
    { wts::fxMelody, nullptr, 0, 99, { "mecho_mode", "mecho_sync", "mecho_oct" }, { "mecho_mix", "mecho_fb", "mecho_spread", nullptr }, {}, "Echte zus\xc3\xa4tzliche T\xc3\xb6ne in der Tonart der Melodie-Seite. Jede gespielte Note bekommt vier Antworten." } };
struct FxLabel { const char* id; const char* text; };
static const FxLabel kFxLabels[] = {
    { "drive_ext", "Bauart" }, { "drive_mode", "Kennlinie" }, { "dist_aa", "Gl\xc3\xa4ttung" }, { "drive", "Verzerrung" }, { "tone", "Ton davor (Hz)" }, { "dist_bias", "Asymmetrie" }, { "dist_fb", "R\xc3\xbc" "ckkopplung" }, { "dist_comp", "Pegel halten" },
    { "xover_dry", "Bass trocken" }, { "xover_hz", "Weiche (Hz)" }, { "echo_engine", "Bauart" }, { "echo_sync", "Takt" }, { "echo_mode", "Echo-Art" }, { "echo2_heads", "K\xc3\xb6pfe" }, { "echo_mix", "Anteil" }, { "echo_time", "Zeit (ms)" }, { "echo_fb", "R\xc3\xbc" "ckkopplung" },
    { "echo_lp", "H\xc3\xb6hen bis (Hz)" }, { "echo_hp", "Tiefen ab (Hz)" }, { "echo_duck", "Ducking (dB)" }, { "echo_offset", "Versatz L/R" }, { "echo2_age", "Alter" }, { "echo2_diff", "Verwischen" }, { "echo2_sat", "S\xc3\xa4ttigung" },
    { "chorus_ext", "Bauart" }, { "chorus_mode", "Chorus" }, { "chorus_mix", "Chorus-Anteil" }, { "disp_amt", "Disperser" }, { "chorus2_rate", "Tempo (Hz)" }, { "chorus2_depth", "Tiefe" }, { "chorus2_tone", "Ton (Hz)" },
    { "rev_engine", "Bauart" }, { "rev2_char", "Charakter" }, { "rev2_freeze", "Freeze" }, { "reverb_mix", "Anteil" }, { "reverb_time", "Nachhall (s)" }, { "reverb_damp", "D\xc3\xa4mpfung" }, { "reverb_pre", "Vorlauf (ms)" }, { "reverb_low", "Tiefschnitt (Hz)" },
    { "rev2_size", "Gr\xc3\xb6\xc3\x9f" "e" }, { "rev2_shim", "Shimmer" }, { "rev2_er", "Fr\xc3\xbch" "e W\xc3\xa4nde" }, { "rev2_mod", "Bewegung" }, { "rev2_lo_rt", "Bass-Nachhall" }, { "rev2_hi_hz", "H\xc3\xb6hen bis (Hz)" },
    { "mbd_on", "An" }, { "mbd_mix", "Anteil" }, { "mbd_lo_drv", "Tief" }, { "mbd_mid_drv", "Mitte" }, { "mbd_hi_drv", "Hoch" }, { "mbd_f2", "Trennung (Hz)" }, { "crush_bass_clean", "Bass sauber" }, { "crush_mix", "Anteil" }, { "crush_bits", "Bits" }, { "crush_rate", "Rate (Hz)" }, { "crush_dither", "Rauschen" },
    { "phaser_stages", "Stufen" }, { "phaser_sync", "Takt" }, { "phaser_mix", "Anteil" }, { "phaser_rate", "Tempo (Hz)" }, { "phaser_depth", "Tiefe" }, { "phaser_fb", "R\xc3\xbc" "ckkopplung" }, { "phaser_freq", "Mitte (Hz)" },
    { "flang_tzf", "Durch Null" }, { "flang_mix", "Anteil" }, { "flang_rate", "Tempo (Hz)" }, { "flang_depth", "Tiefe" }, { "flang_fb", "R\xc3\xbc" "ckkopplung" }, { "flang_manual", "Abstand (ms)" },
    { "rotor_speed", "Tempo" }, { "rotor_mix", "Anteil" }, { "rotor_drive", "Zerre" }, { "rotor_bal", "Trommel / Horn" }, { "rotor_spread", "Breite" }, { "fshift_stereo", "Gegenl\xc3\xa4ufig" }, { "fshift_mix", "Anteil" }, { "fshift_hz", "Versatz (Hz)" }, { "fshift_fine", "Fein (Hz)" }, { "fshift_fb", "R\xc3\xbc" "ckkopplung" },
    { "trem_mode", "Art" }, { "trem_sync", "Takt" }, { "trem_depth", "Tiefe" }, { "trem_rate", "Tempo (Hz)" }, { "trem_shape", "Weich / hart" }, { "comp_mix", "Anteil" }, { "comp_thresh", "Schwelle (dB)" }, { "comp_ratio", "Verh\xc3\xa4ltnis" }, { "comp_makeup", "Aufholen (dB)" }, { "comp_att", "Anstieg (ms)" }, { "comp_rel", "Abfall (ms)" }, { "comp_sc_hp", "Bass \xc3\xbc" "bergehen (Hz)" },
    { "mbc_depth", "St\xc3\xa4rke" }, { "mbc_time", "Zeit" }, { "mbc_up", "Leises hoch" }, { "mbc_dn", "Lautes runter" }, { "mbc_lo_gain", "Tief (dB)" }, { "mbc_mid_gain", "Mitte (dB)" }, { "mbc_hi_gain", "Hoch (dB)" }, { "trans_on", "An" }, { "trans_att", "Anschlag (%)" }, { "trans_sus", "Ausklang (%)" }, { "trans_speed", "Tempo" },
    { "eq_on", "An" }, { "eq_b1_db", "Tief (dB)" }, { "eq_b2_db", "Mitte 1 (dB)" }, { "eq_b3_db", "Mitte 2 (dB)" }, { "eq_b4_db", "Hoch (dB)" }, { "eq_b1_hz", "Tief (Hz)" }, { "eq_b2_hz", "Mitte 1 (Hz)" }, { "eq_b3_hz", "Mitte 2 (Hz)" }, { "eq_b4_hz", "Hoch (Hz)" }, { "eq_b2_q", "Mitte 1 G\xc3\xbcte" }, { "eq_b3_q", "Mitte 2 G\xc3\xbcte" },
    { "body_mix", "Anteil" }, { "body_decay", "Ausklang (s)" }, { "body_morph", "A wird B" }, { "body_auto_morph", "Wandern" }, { "body_tune", "Stimmung (HT)" }, { "body_diffuse", "Verwischen" }, { "chord_hold", "Halten" }, { "chord_mix", "Anteil" }, { "chord_decay", "Ausklang (s)" }, { "chord_symp", "Saiten" }, { "chord_stiff", "Steife" },
    { "mecho_mode", "Art" }, { "mecho_sync", "Takt" }, { "mecho_oct", "Oktaven" }, { "mecho_mix", "Anteil" }, { "mecho_fb", "Wiederholen" }, { "mecho_spread", "Breite" },
    { "echo2_pitch", "Tonh\xc3\xb6he (HT)" }, { "specfx_mode", "Art" }, { "specfx_freeze", "Einfrieren" }, { "specfx_when", "Neues Bild" }, { "specfx_mix", "Anteil" }, { "specfx_amt", "Leben" }, { "specfx_time", "Ausklang (s)" }, { "specfx_tilt", "Rauschen / T\xc3\xb6ne" },
    { "specfx_sync", "Raster" }, { "specfx_pattern", "Muster" }, { "specfx_fb", "R\xc3\xbc" "ckkopplung" }, { "specfx_steps", "Schritte" }, { "gran_sync", "Takt" }, { "gran_mix", "Anteil" }, { "gran_size", "Korngr\xc3\xb6\xc3\x9f" "e (ms)" }, { "gran_dens", "K\xc3\xb6rner je s" }, { "gran_pitch", "Tonh\xc3\xb6he (HT)" },
    { "gran_spray", "Streuung" }, { "gran_rev", "R\xc3\xbc" "ckw\xc3\xa4rts" }, { "gran_oct", "Oktave dazu" }, { "gran_fb", "R\xc3\xbc" "ckkopplung" },
    { "conv_mix", "Anteil" }, { "conv_len", "L\xc3\xa4nge (s)" }, { "conv_pre", "Vorlauf (ms)" }, { "conv_tone", "Klangfarbe" }, { "conv_tune", "Stimmung (HT)" }, { "conv_rev", "R\xc3\xbc" "ckw\xc3\xa4rts" }, { "conv_front", "Vorn" }, { "fshift_time", "Zeit (ms)" }, { "fshift_blur", "Unsch\xc3\xa4rfe" }, { "conv_sync", "L\xc3\xa4nge im Takt" },
    { "ffx_kind", "Art" }, { "ffx_hz", "Ecke / Ton (Hz)" }, { "ffx_res", "Resonanz" }, { "ffx_var", "Var" }, { "ffx_mix", "Anteil" }, { "ffx_drv", "Antrieb" }, { "util_flipl", "Links drehen" }, { "util_flipr", "Rechts drehen" }, { "util_hp", "Tiefen ab (Hz)" }, { "util_lp", "H\xc3\xb6hen bis (Hz)" },
    { "util_width", "Breite (%)" }, { "util_gain", "Pegel (dB)" }, { "util_mono", "Mono unter (Hz)" }, { "util_pan", "Lage" }, { "zr2_type", "Art" }, { "zr2_amt", "Verzerrung" }, { "zr2_mix", "Anteil" }, { "zr2_hp", "Zerrt ab (Hz)" }, { "zr2_gain", "Pegel (dB)" }, { "zr2_bias", "Schieflage" },
    { "eqb_on", "An" }, { "eqb_b1_db", "Tief (dB)" }, { "eqb_b2_db", "Mitte 1 (dB)" }, { "eqb_b3_db", "Mitte 2 (dB)" }, { "eqb_b4_db", "Hoch (dB)" }, { "eqb_b1_hz", "Tief (Hz)" }, { "eqb_b2_hz", "Mitte 1 (Hz)" }, { "eqb_b3_hz", "Mitte 2 (Hz)" }, { "eqb_b4_hz", "Hoch (Hz)" }, { "eqb_b2_q", "Mitte 1 G\xc3\xbcte" }, { "eqb_b3_q", "Mitte 2 G\xc3\xbcte" } };
// WT Synth FX: the hints that speak of keys and pages which only the synth has
static const char* fxNote (const FxPanel& d)
{
    if constexpr (wts::kFxEdition)
    {
        if (d.module == wts::fxEcho && d.engineMin == 0) return "Zeit wirkt nur, wenn der Takt auf Frei steht. Ducking: das Echo tritt zur\xc3\xbc" "ck, solange am Eingang etwas klingt.";
        if (d.module == wts::fxDrive && d.engineMin == 7) return "Eine gezeichnete Kennlinie gibt es nur im Synth. Hier ist es eine Gerade: laute Stellen werden hart begrenzt.";
        if (d.module == wts::fxBody) return "Der Ton regt Klang A an wie einen Raum und wandert im Ausklang zu Klang B. Ohne Klang klingt ein Holzk\xc3\xb6rper.";
        if (d.module == wts::fxChord) return "Der Hall singt die Akkorde nach, die als MIDI-Noten ankommen. Kommen keine, singt er den Dreiklang der Tonart unten.";
        if (d.module == wts::fxSpectral && (d.engineMin == 0 || d.engineMin == 3)) return "Friert ein, was gerade klingt, und h\xc3\xa4lt es als Fl\xc3\xa4" "che. Jeder Anschlag: bei jedem Einsatz am Eingang ein neues Bild. In Pausen klingt es aus.";
    }
    return d.note;
}
static bool fxOffered (int module) { return wts::fxModuleExists (module) && ! (wts::kFxEdition && module == wts::fxMelody); }      // the melody echo needs the notes of the synth
static String fxLabel (const String& id) { for (auto& l : kFxLabels) if (id == l.id) return u8 (l.text); return id; }

struct FxTile final : Component, MultiParam, Live
{
    FxTile (WTSynthProcessor& p, const Assets& a, int k, std::function<void (int)> choose, std::function<void (int, Point<int>, bool)> move) : proc (p), assets (a), place (k), onChoose (std::move (choose)), onMove (std::move (move)) {}
    StringArray paramIds() const override { return { "fx_slot" + String (place) }; }
    int module() const { return (int) proc.apvts.getRawParameterValue ("fx_slot" + String (place))->load(); }
    int pick (const char* id) const { return (int) proc.apvts.getRawParameterValue (id + String (place))->load(); }
    bool counts() const                                              // false: the same module stands further left or in the send way, this place is silent
    {
        int want[wts::kFxSlots]; for (int k = 0; k < wts::kFxSlots; ++k) want[k] = (int) proc.apvts.getRawParameterValue ("fx_slot" + String (k))->load();
        return wts::FxRouting::from (want, (int) proc.apvts.getRawParameterValue ("fx_send_src")->load(), (int) proc.apvts.getRawParameterValue ("fx_send_slot")->load()).slot[place] != wts::fxOff;
    }
    struct State { int module = 0, way = 0, band = 0; bool counts = false, on = false, missing = false, own = false; bool operator== (const State&) const = default; };
    State state() const { State s; s.module = module(); s.way = pick ("fx_way"); s.band = pick ("fx_band"); s.counts = counts(); s.on = proc.apvts.getRawParameterValue ("fx_on" + String (place))->load() > 0.5f; if (s.module == wts::fxRoom) { const auto r = proc.room(); s.missing = r.missing(); s.own = r.key == "own"; } return s; }      // all that paint() reads; chosen and target come with a repaint
    void look() override { if (shown.due (state())) repaint(); }
    void paint (Graphics& g) override
    {
        shown.painted (state()); const int m = module(); const bool real = wts::fxModuleExists (m), on = real && counts() && proc.apvts.getRawParameterValue ("fx_on" + String (place))->load() > 0.5f;
        const auto r = getLocalBounds().toFloat().reduced (3.0f); g.setColour (kInk.withAlpha (chosen ? 0.72f : 0.5f)); g.fillRoundedRectangle (r, 9.0f);
        pencilLine (g, { r.getTopLeft(), r.getTopRight(), r.getBottomRight(), r.getBottomLeft(), r.getTopLeft() }, chosen || target ? kAmber : kPaper.withAlpha (on ? 0.8f : 0.35f), target ? 2.6f : chosen ? 2.0f : 1.2f, 3.0f + (float) place);
        g.setColour (kPaper.withAlpha (on ? 0.75f : 0.5f)); g.setFont (handFont (assets, 15.0f));
        const int way = pick ("fx_way"), band = pick ("fx_band"); g.drawText (String (place + 1) + (real && way == 1 ? "  A" : real && way == 2 ? "  B" : ""), getLocalBounds().reduced (9, 4), Justification::topLeft, false);
        g.setColour (real ? kPaper.withAlpha (on ? 1.0f : 0.5f) : kPaper.withAlpha (0.55f)); g.setFont (handFont (assets, 17.0f));
        const bool odd = real && (! counts() || (m == wts::fxRoom && proc.room().missing()) || band != 0); g.drawFittedText (real ? u8 (wts::kFxModuleNames[m]) : String ("+"), getLocalBounds().reduced (5, 0).withTrimmedTop (18).withTrimmedBottom (odd ? 16 : 6), Justification::centred, 2, 0.75f);
        static const char* const bands[] { "", "H\xc3\xb6hen", "Tiefen", "Mitte", "Seiten" }; if (real && counts() && band > 0 && band < 5 && ! (m == wts::fxRoom && proc.room().missing())) { g.setFont (handFont (assets, 13.0f)); g.setColour (kPaper.withAlpha (on ? 0.8f : 0.5f)); g.drawText (u8 (bands[band]), getLocalBounds().reduced (5, 4), Justification::centredBottom, false); }
        if (m == wts::fxRoom && counts() && proc.room().missing()) { g.setFont (handFont (assets, 13.0f)); g.setColour (kAmber); g.drawText (proc.room().key == "own" ? "Aufnahme fehlt" : "Klang fehlt", getLocalBounds().reduced (3, 4), Justification::centredBottom, false); }
        if (real && ! counts()) { g.setFont (handFont (assets, 13.0f)); g.setColour (kAmber); g.drawText ("schon da", getLocalBounds().reduced (3, 4), Justification::centredBottom, false); }
    }
    void mouseDown (const MouseEvent&) override { dragging = false; }
    void mouseDrag (const MouseEvent& e) override { if (dragging || e.getDistanceFromDragStart() > 6) { dragging = true; onMove (place, e.getPosition() + getPosition(), false); } }
    void mouseUp (const MouseEvent& e) override { if (dragging) onMove (place, e.getPosition() + getPosition(), true); else onChoose (place); dragging = false; }
    WTSynthProcessor& proc; const Assets& assets; int place; bool chosen = false, target = false, dragging = false; Drawn<State> shown; std::function<void (int)> onChoose; std::function<void (int, Point<int>, bool)> onMove;
};

// Menu "Vorlagen": our own templates in five columns, the user's in the sixth. A click loads the effects, the sound stays. Right mouse button on an own one: delete, asks first.
struct FxTemplateMenu final : Component
{
    FxTemplateMenu (WTSynthProcessor& p, const Assets& a, std::function<void()> changed) : proc (p), assets (a), onLoad (std::move (changed))
    {
        addAndMakeVisible (name); name.setBounds (376, 244, 200, 30); name.setFont (handFont (a, 19.0f)); name.setInputRestrictions (40); name.setSelectAllWhenFocused (true); name.setComponentID ("fxName");
        name.setTextToShowWhenEmpty (u8 ("Name f\xc3\xbcr eigene Vorlage"), kPaper.withAlpha (0.6f)); name.setColour (TextEditor::backgroundColourId, kInk.withAlpha (0.5f)); name.setColour (TextEditor::textColourId, kPaper);
        name.setColour (TextEditor::outlineColourId, kPaper.withAlpha (0.6f)); name.setColour (TextEditor::focusedOutlineColourId, kAmber); name.setColour (CaretComponent::caretColourId, kAmber);
        name.onReturnKey = [this] { store(); name.leave(); }; name.onEscapeKey = name.onFocusLost = [this] { name.leave(); };
        save = std::make_unique<PencilButton> (a, [] { return String ("Speichern"); }, [this] { store(); }); save->row = true; addAndMakeVisible (*save); save->setBounds (582, 242, 110, 34); save->setComponentID ("fxSave");
        undo = std::make_unique<PencilButton> (a, [] { return u8 ("Zur\xc3\xbc" "ck"); }, [this] { if (proc.diceUndo()) { said = u8 ("Der letzte Schritt ist zur\xc3\xbc" "ckgenommen."); last = {}; } onLoad(); repaint(); }); undo->row = true; addAndMakeVisible (*undo); undo->setBounds (6, 242, 110, 34); undo->setComponentID ("fxUndo");
        sheet = std::make_unique<PencilButton> (a, [this] { return ways ? u8 ("Eine Kette") : String ("Mit Wegen"); }, [this] { ways = ! ways; repaint(); }); sheet->row = true; addAndMakeVisible (*sheet); sheet->setBounds (756, 242, 128, 34); sheet->setComponentID ("fxSheet");
    }
    void refresh() { own = wts::FxStore::list(); page = jlimit (0, pages() - 1, page); ask = -1; said = {}; repaint(); }
    static constexpr int kRows = 8;
    static Rectangle<int> cell (int col, int row) { return { 2 + col * 148, 28 + row * 26, 143, 24 }; }
    int ownRows() const { return (int) own.size() > kRows ? kRows - 1 : kRows; }
    int pages() const { return jmax (1, ((int) own.size() + ownRows() - 1) / ownRows()); }
    int templateAt (int group, int row) const { for (int k = ways ? wts::kFirstWayTemplate : 0; k < (ways ? wts::kNumFxTemplates : wts::kFirstWayTemplate); ++k) if (wts::kFxTemplates[k].group == group && ! leftOut (k) && row-- == 0) return k; return -1; }
    static bool leftOut (int k) { bool melody = false; if constexpr (wts::kFxEdition) for (int m : wts::kFxTemplates[k].slot) melody |= m == wts::fxMelody; return melody; }
    void store()
    {
        if (wts::FxStore::cleanName (name.getText()).isEmpty()) { said = u8 ("Erst einen Namen eintragen."); repaint(); return; }
        const bool ok = wts::FxStore::save (name.getText(), proc.currentEffects()); const auto n = wts::FxStore::cleanName (name.getText()); refresh(); said = ok ? "Gespeichert: " + n : u8 ("Speichern ging nicht: ") + wts::FxStore::folder().getFullPathName();
        if (ok) { last = n; name.clear(); } giveAwayKeyboardFocus(); repaint();
    }
    void load (const wts::FxSet& s, const String& n) { proc.loadEffects (s); last = n; said = {}; onLoad(); repaint(); }
    void paint (Graphics& g) override
    {
        g.setColour (kInk.withAlpha (0.55f)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 10.0f);
        auto row = [&] (Rectangle<int> r, const String& t, bool on, bool warn) { g.setColour (warn ? kAmber.withAlpha (0.35f) : on ? kPaper.withAlpha (0.24f) : kPaper.withAlpha (0.07f)); g.fillRoundedRectangle (r.toFloat(), 5.0f); g.setColour (kPaper); g.setFont (handFont (assets, 18.0f)); g.drawFittedText (t, r.reduced (7, 0), Justification::centredLeft, 1, 0.75f); };
        for (int c = 0; c <= wts::kNumFxGroups; ++c)
        {
            g.setColour (kAmber); g.setFont (handFont (assets, 19.0f)); g.drawText (c < wts::kNumFxGroups ? u8 (wts::kFxGroupNames[c]) : String ("Eigene"), cell (c, 0).translated (6, -26), Justification::centredLeft, false);
            for (int r = 0; r < kRows && c < wts::kNumFxGroups; ++r) if (const int k = templateAt (c, r); k >= 0) row (cell (c, r), u8 (wts::kFxTemplates[k].name), last == u8 (wts::kFxTemplates[k].name), false);
        }
        for (int r = 0; r < ownRows(); ++r) if (const int k = page * ownRows() + r; k < (int) own.size()) row (cell (5, r), k == ask ? u8 ("L\xc3\xb6schen? Klick = ja") : own[(size_t) k].name, last == own[(size_t) k].name, k == ask);
        g.setFont (handFont (assets, 16.0f)); g.setColour (kPaper);
        if (own.empty()) g.drawFittedText (u8 ("Noch keine. Unten einen Namen eintragen und speichern."), cell (5, 0).withHeight (76).reduced (6, 2), Justification::topLeft, 4);
        if (pages() > 1) g.drawText (String (page + 1) + " / " + String (pages()) + u8 ("  weiter"), cell (5, kRows - 1).reduced (6, 0), Justification::centredLeft, false);
        g.drawFittedText (said.isNotEmpty() ? said : own.empty() ? u8 (wts::kFxEdition ? "Eigene Vorlagen gelten auch im Synth." : "L\xc3\xa4" "dt nur die Effekte, der Klang bleibt.") : u8 (wts::kFxEdition ? "Eigene Vorlagen gelten auch im Synth. L\xc3\xb6schen: rechte Maustaste" : "L\xc3\xa4" "dt nur die Effekte, der Klang bleibt. Eigene l\xc3\xb6schen: rechte Maustaste"), { 124, 242, 246, 34 }, Justification::centredLeft, 2, 0.75f);
        if (ways) g.drawFittedText (u8 ("Mit Wegen: Der Klang bleibt trocken stehen, die Effekte laufen daneben oder nur auf einem Teil davon."), cell (0, 5).withWidth (736).translated (7, 0), Justification::centredLeft, 1, 0.8f);
    }
    void mouseDown (const MouseEvent& e) override
    {
        const int asked = ask; ask = -1; repaint(); if (name.hasKeyboardFocus (true)) name.leave();
        for (int c = 0; c < wts::kNumFxGroups; ++c) for (int r = 0; r < kRows; ++r) if (const int k = templateAt (c, r); k >= 0 && cell (c, r).contains (e.getPosition()) && ! e.mods.isRightButtonDown()) { load (wts::fxSetOf (wts::kFxTemplates[k]), u8 (wts::kFxTemplates[k].name)); return; }
        for (int r = 0; r < ownRows(); ++r)
        {
            const int k = page * ownRows() + r; if (k >= (int) own.size() || ! cell (5, r).contains (e.getPosition())) continue;
            if (e.mods.isRightButtonDown()) { ask = k; return; }
            if (k == asked) { const auto n = own[(size_t) k].name; const bool gone = own[(size_t) k].file.moveToTrash() || own[(size_t) k].file.deleteFile(); refresh(); said = gone ? u8 ("Gel\xc3\xb6scht: ") + n : u8 ("L\xc3\xb6schen ging nicht."); return; }
            wts::FxSet s; if (wts::FxStore::load (own[(size_t) k].file, s)) load (s, own[(size_t) k].name); else said = u8 ("Diese Vorlage l\xc3\xa4sst sich nicht lesen."); return;
        }
        if (pages() > 1 && cell (5, kRows - 1).contains (e.getPosition())) page = (page + 1) % pages();
    }
    struct HostField final : TextEditor
    {
        void mouseDown (const MouseEvent& m) override { if (! hasKeyboardFocus (true)) before = wts::keyboardFocusNow(); TextEditor::mouseDown (m); }
        void leave() { giveAwayKeyboardFocus(); wts::giveKeyboardFocusBack (before); before = nullptr; }
        void* before = nullptr;
    };
    WTSynthProcessor& proc; const Assets& assets; std::function<void()> onLoad; HostField name; std::unique_ptr<PencilButton> save, undo, sheet; std::vector<wts::FxStore::Entry> own; String said, last; int page = 0, ask = -1; bool ways = false;
};

struct FxTab final : Component, Live
{
    struct SendRow { const char* id; const char* name; };
#if WTSYNTH_FX
    static constexpr SendRow kSends[] { { "sum", "Eingang" } }; static constexpr int kNumSends = 1;
#else
    static constexpr SendRow kSends[] { { "o1", "Oszillator 1" }, { "o2", "Oszillator 2" }, { "o3", "Oszillator 3" }, { "spc", "Aufnahme" }, { "korn", "K\xc3\xb6rner" }, { "noise", "Rauschen" }, { "sum", "Fertige Stimme" } }; static constexpr int kNumSends = 7;
#endif
    struct Ctl { String id, label; Component* c; bool more, head; int kind; };          // kind 0 knob / slider, 1 choice, 2 on/off
    struct Panel { const FxPanel* def; std::vector<Ctl> ctl; bool anyMore = false; };
    FxTab (WTSynthProcessor& p, const Assets& as) : proc (p), assets (as), browser (p, as)
    {
        auto prm = [&] (const String& id) -> RangedAudioParameter& { return *p.apvts.getParameter (id); };
        for (int k = 0; k < wts::kFxSlots; ++k)
        {
            tiles[k] = std::make_unique<FxTile> (p, as, k, [this] (int i) { clickTile (i); }, [this] (int i, Point<int> at, bool done) { dragTile (i, at, done); });
            addAndMakeVisible (*tiles[k]); tiles[k]->setBounds (36 + k * 89, 56, 87, 64); tiles[k]->setComponentID ("fxTile" + String (k));
            auto* on = new BudToggle (prm ("fx_on" + String (k)), as); owned.add (on); addAndMakeVisible (on); on->setBounds (36 + k * 89 + 59, 57, 26, 26);
            wayBtn[k] = new ProfileButton (prm ("fx_way" + String (k)), as); bandBtn[k] = new ProfileButton (prm ("fx_band" + String (k)), as); for (auto* c : { wayBtn[k], bandBtn[k] }) { owned.add (c); addChildComponent (c); c->setBounds (c == wayBtn[k] ? Rectangle<int> (76, 128, 118, 28) : Rectangle<int> (262, 128, 118, 28)); }
            thruBtn[k] = new BudToggle (prm ("fx_thru" + String (k)), as); owned.add (thruBtn[k]); addChildComponent (thruBtn[k]); thruBtn[k]->setBounds (40, 155, 24, 24);
        }
        auto put = [&] (Component* c, Rectangle<int> r) { owned.add (c); addAndMakeVisible (c); c->setBounds (r); };
        put (new PebbleSlider (prm ("fx_split"), as, false), { 452, 130, 100, 24 }); put (new PebbleSlider (prm ("fx_bass_hz"), as, false), { 664, 130, 96, 24 });
        // the sheet "Wege"
        auto sheet = [&] (Component* c, Rectangle<int> r) { owned.add (c); addChildComponent (c); c->setBounds (r); waysCtl.push_back (c); };
        for (int k = 0; k < kNumSends; ++k) for (int w = 0; w < 2; ++w) sheet (new PebbleSlider (prm ((w == 0 ? "sa_" : "sb_") + String (kSends[k].id)), as, false), { 184 + w * 166, 243 + k * 29, 112, 24 });
        for (int w = 0; w < 2; ++w) { sheet (new PebbleSlider (prm (w == 0 ? "way_a" : "way_b"), as, false), { 604 + w * 160, 243, 108, 24 }); sheet (new PebbleSlider (prm (w == 0 ? "way_a_hp" : "way_b_hp"), as, false), { 604 + w * 160, 272, 108, 24 }); }
        for (const char* id : { "fx_send_src", "fx_send_slot" }) { auto* pb = new ProfileButton (prm (id), as); pb->onDark = true; sheet (pb, { String (id) == "fx_send_src" ? 604 : 764, 348, 130, 28 }); }
        sheet (new PebbleSlider (prm ("fx_send_lvl"), as, false), { 604, 384, 108, 24 }); sheet (new PebbleSlider (prm ("fx_send_hp"), as, false), { 764, 384, 108, 24 });
        waysBtn = std::make_unique<PencilButton> (as, [this] { return u8 (waysOpen ? "\xc3\x97" : "Wege"); }, [this] { waysOpen = ! waysOpen; listOpen = menuOpen = browsing = false; show(); }, kPaper); addAndMakeVisible (*waysBtn); waysBtn->setBounds (806, 124, 118, 36); waysBtn->setComponentID ("fxWays");
        for (auto& d : kFxPanels)
        {
            Panel q; q.def = &d; int x = 330;
            auto add = [&] (const char* id, bool more, bool head, Rectangle<int> r)
            {
                if (p.apvts.getParameter (id) == nullptr) return;                  // WT Synth FX does not have all of them
                auto& a = prm (id); Component* c = nullptr; int kind = 0;
                if (dynamic_cast<AudioParameterChoice*> (&a) != nullptr) { auto* pb = new ProfileButton (a, as); pb->onDark = more; c = pb; kind = 1; if (! head) r = r.withTrimmedTop (18).withHeight (30); }
                else if (dynamic_cast<AudioParameterBool*> (&a) != nullptr) { c = new BudToggle (a, as); kind = 2; r = head ? r.withWidth (30) : r.withTrimmedTop (18).withSize (34, 34); }
                else if (more) { c = new PebbleSlider (a, as, false); r = r.withTrimmedTop (20).withHeight (26); }
                else c = new Knob (a, as);
                owned.add (c); addChildComponent (c); c->setBounds (r); q.ctl.push_back ({ id, fxLabel (id), c, more, head, kind }); q.anyMore |= more;
            };
            for (auto* id : d.head) if (id != nullptr) { add (id, false, true, { x, 184, 138, 30 }); x += 150; }
            int i = 0; for (auto* id : d.big) { if (id != nullptr) add (id, false, false, { 90 + i * 215, 246, 108, 108 }); ++i; }
            i = 0; for (auto* id : d.more) if (id != nullptr) { add (id, true, false, { 60 + (i % 4) * 220, 246 + (i / 4) * 62, 150, 50 }); ++i; }
            panels.push_back (std::move (q));
        }
        moreBtn = std::make_unique<PencilButton> (as, [this] { return String (more ? "Weniger" : "Mehr"); }, [this] { more = ! more; show(); }, kPaper); addChildComponent (*moreBtn); moreBtn->setBounds (802, 408, 122, 36); moreBtn->setComponentID ("fxMore");
        swapBtn = std::make_unique<PencilButton> (as, [] { return String ("Effekt tauschen"); }, [this] { openList(); }, kPaper); addAndMakeVisible (*swapBtn); swapBtn->setBounds (36, 408, 170, 36); swapBtn->setComponentID ("fxSwap");
        menuBtn = std::make_unique<PencilButton> (as, [this] { return u8 (menuOpen ? "\xc3\x97" : "Vorlagen"); }, [this] { menuOpen = ! menuOpen; listOpen = waysOpen = false; if (menuOpen) menu->refresh(); show(); }, kPaper); addAndMakeVisible (*menuBtn); menuBtn->setComponentID ("fxTemplates");
        menu = std::make_unique<FxTemplateMenu> (p, as, [this] { show(); }); addChildComponent (*menu); menu->setBounds (36, 212, 888, 282); menu->setComponentID ("fxMenu");
        listClose = std::make_unique<PencilButton> (as, [] { return u8 ("\xc3\x97"); }, [this] { listOpen = false; show(); }, kPaper); addChildComponent (*listClose); listClose->setBounds (kCloseAt); listClose->setComponentID ("fxListClose");
        if constexpr (wts::kFxEdition) { put (new ProfileButton (prm ("gen_root"), as), { 96, 506, 64, 30 }); put (new ProfileButton (prm ("gen_scale"), as), { 166, 506, 170, 30 }); }
        else put (new BudToggle (prm ("fx_hall2_presets"), as), { 36, 506, 32, 32 });
        for (int m = 0; m < wts::kNumFxModules; ++m)
            if (m == wts::fxOff || fxOffered (m))
            {
                auto* b = list.add (new PencilButton (as, [m] { return m == wts::fxOff ? String ("Leer") : u8 (wts::kFxModuleNames[m]); }, [this, m] { proc.pickEffect (chosen, m); listOpen = false; show(); }, kPaper));
                b->row = true; const int i = list.size() - 1; addChildComponent (b); b->setBounds (60 + (i % 5) * 170, 220 + (i / 5) * 31, 164, 30); b->setComponentID ("fxPick" + String (m));
            }
        // "Eigener Raum": where the room comes from
        roomPick = std::make_unique<PencilButton> (as, [] { return u8 ("Klang w\xc3\xa4hlen"); }, [this] { browse (-1); }, kPaper); addChildComponent (*roomPick); roomPick->setBounds (380, 408, 140, 36); roomPick->setComponentID ("roomPick");
        for (int side = 0; side < 2; ++side)
        {
            roomLoad[side] = std::make_unique<PencilButton> (as, [side] { return String (side == 0 ? "Klatscher laden" : "Rechts dazu"); }, [this, side] { askRoom (side); }, kPaper);
            addChildComponent (*roomLoad[side]); roomLoad[side]->setBounds (side == 0 ? 526 : 672, 408, side == 0 ? 140 : 122, 36); roomLoad[side]->setComponentID ("roomLoad" + String (side));
        }
        roomClose = std::make_unique<PencilButton> (as, [] { return u8 ("Schlie\xc3\x9f" "en"); }, [this] { browsing = false; show(); }, kPaper); addChildComponent (*roomClose); roomClose->setBounds (786, 506, 138, 34);
        for (int side = 0; side < (wts::kFxEdition ? 2 : 0); ++side)      // the synth has the page "Aufnahme" for the two sounds of the body
        {
            bodyPick[side] = std::make_unique<PencilButton> (as, [side] { return String (side == 0 ? "Klang A" : "Klang B"); }, [this, side] { browse (side); }, kPaper);
            addChildComponent (*bodyPick[side]); bodyPick[side]->setBounds (380 + side * 146, 408, 140, 36); bodyPick[side]->setComponentID ("bodyPick" + String (side));
        }
        browser.withOwn = false; browser.chosenKey = [this] { return pickFor < 0 ? proc.room().key : proc.soundSlot (pickFor).key; };
        browser.onPick = [this] (const String& key) { if (pickFor < 0) proc.chooseRoomSound (key); else proc.chooseSound (pickFor, key == proc.soundSlot (pickFor).key ? String() : key); browsing = false; show(); };
        addChildComponent (browser); browser.setBounds (36, 92, 888, 414); browser.setComponentID ("roomBrowser");
        setInterceptsMouseClicks (false, true); show();
    }
    static inline const Rectangle<int> kCloseAt { 888, 172, 36, 36 };
    void browse (int side) { pickFor = side; browsing = true; browser.refresh(); show(); }      // -1: the room, 0 and 1: the sounds of the body
    bool bodyShown() const { return wts::kFxEdition && shownPanel != nullptr && shownPanel->def->module == wts::fxBody; }
    String bodyLine() const
    {
        String t; for (int k = 0; k < 2; ++k) { const auto s = proc.soundSlot (k); t << (k == 0 ? "Klang A: " : u8 ("  \xc2\xb7  Klang B: ")) << (s.empty() ? String (k == 0 ? "Holz" : "wie A") : s.missing() ? s.name + " (fehlt)" : s.name); }
        return t + u8 ("  \xc2\xb7  denselben Klang noch einmal w\xc3\xa4hlen nimmt ihn heraus");
    }
    bool roomShown() const { return shownPanel != nullptr && shownPanel->def->module == wts::fxRoom; }
    int tileAt (Point<int> at) const { for (int k = 0; k < wts::kFxSlots; ++k) if (tiles[k]->getBounds().contains (at)) return k; return -1; }
    bool takesDrop (Point<int> at) const { const int k = tileAt (at); return k >= 0 ? tiles[k]->module() == wts::fxRoom : roomShown(); }
    void drop (const File& f, Point<int> at)
    {
        const int k = tileAt (at); if (k >= 0) { chosen = k; listOpen = menuOpen = waysOpen = false; } browsing = false; show();
        proc.loadRoomFile (f, roomLoad[1]->getBounds().contains (at) ? 1 : 0); repaint();
    }
    void askRoom (int side)
    {
        chooser = std::make_unique<FileChooser> (u8 (side == 0 ? "Aufnahme eines Klatschers laden" : "Aufnahme f\xc3\xbcr die rechte Seite laden"), File::getSpecialLocation (File::userMusicDirectory), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3;*.m4a;*.aac");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [safe = SafePointer<FxTab> (this), side] (const FileChooser& c) { if (safe != nullptr && ! c.getResults().isEmpty()) { safe->proc.loadRoomFile (c.getResult(), side); safe->repaint(); } });
    }
    String roomLine() const
    {
        if (proc.roomTrouble) return proc.roomMessage;
        if (proc.loadingRoom()) return u8 ("Wird gelesen \xe2\x80\xa6");
        const auto r = proc.room();
        if (r.missing() && r.key == "own") return u8 ("Die Aufnahme fehlt in diesem Projekt oder ist besch\xc3\xa4" "digt. Der Raum bleibt stumm, bis ein Klatscher geladen oder ein Klang gew\xc3\xa4hlt ist.");
        if (r.missing()) return u8 ("Die Klangbibliothek fehlt: Dieser Klang ist nicht da, der Raum bleibt stumm. Alles andere l\xc3\xa4uft.");
        if (r.key.isEmpty()) return u8 ("Noch kein Raum: einen Klang w\xc3\xa4hlen oder einen Klatscher laden.");
        if (proc.roomBusy()) return u8 ("Der Raum wird berechnet \xe2\x80\xa6");
        String from; wts::LibraryEntry e;
        if (r.key == "own") from = r.take[0] != nullptr && r.take[1] != nullptr ? u8 ("links ") + r.takeName[0] + ", rechts " + r.takeName[1] : u8 ("der Aufnahme ") + r.takeName[r.take[0] != nullptr ? 0 : 1];
        else from = u8 ("dem Klang ") + (proc.library().find (r.key, e) ? e.name : r.key);
        return "Raum aus " + from + u8 ("  \xc2\xb7  klingt ") + String (proc.roomSeconds(), 1) + " s";
    }
    void clickTile (int i) { const bool same = i == chosen && ! menuOpen && ! waysOpen; chosen = i; menuOpen = waysOpen = false; browsing = false; listOpen = ! wts::fxModuleExists (tiles[i]->module()) || (same && ! listOpen); show(); }
    void openList() { listOpen = ! listOpen; menuOpen = waysOpen = false; browsing = false; show(); }
    void dragTile (int from, Point<int> at, bool done)
    {
        int to = -1; for (int k = 0; k < wts::kFxSlots; ++k) { const bool in = k != from && tiles[k]->getBounds().contains (at); if (in) to = k; if (tiles[k]->target != (in && ! done)) { tiles[k]->target = in && ! done; tiles[k]->repaint(); } }
        if (! done) { flying = from; flyAt = at; repaint(); return; }
        flying = -1; if (to >= 0) { proc.swapEffects (from, to); chosen = to; } listOpen = menuOpen = waysOpen = false; show();
    }
    const Panel* panel() const
    {
        const int m = tiles[chosen]->module();
        for (auto& p : panels) if (p.def->module == m) { const int e = p.def->engine == nullptr ? 0 : (int) proc.apvts.getRawParameterValue (p.def->engine)->load(); if (e >= p.def->engineMin && e <= p.def->engineMax) return &p; }
        return nullptr;
    }
    void show()
    {
        const Panel* now = listOpen || menuOpen || waysOpen ? nullptr : panel(); shownPanel = now; if (now != nullptr && ! now->anyMore) more = false;
        for (auto& p : panels) for (auto& c : p.ctl) c.c->setVisible (&p == now && (c.head || c.more == more));
        moreBtn->setVisible (now != nullptr && now->anyMore); for (auto* b : list) b->setVisible (listOpen);
        menu->setVisible (menuOpen); swapBtn->setVisible (! menuOpen && ! waysOpen); menuBtn->setVisible (! waysOpen); for (auto* c : waysCtl) c->setVisible (waysOpen); menuBtn->setBounds (menuOpen ? kCloseAt : Rectangle<int> (214, 408, 150, 36));
        waysBtn->setBounds (waysOpen ? kCloseAt : Rectangle<int> (806, 124, 118, 36)); listClose->setVisible (listOpen);      // every sheet closes at the same place
        for (int k = 0; k < wts::kFxSlots; ++k) { tiles[k]->chosen = k == chosen; tiles[k]->repaint(); wayBtn[k]->setVisible (k == chosen); bandBtn[k]->setVisible (k == chosen); thruBtn[k]->setVisible (k == chosen && thruShown()); }
        if (! (pickFor < 0 ? roomShown() : bodyShown())) browsing = false;
        for (auto& b : bodyPick) if (b != nullptr) b->setVisible (bodyShown());
        roomPick->setVisible (roomShown()); for (auto& b : roomLoad) b->setVisible (roomShown()); roomClose->setVisible (browsing); browser.setVisible (browsing); if (browsing) { browser.toFront (false); roomClose->toFront (false); }
        repaint();
    }
    // "Original mitgeben": only where it does something, that is for a module which gives its effect alone on a way
    bool thruShown() const { const int m = tiles[chosen]->module(); return ! listOpen && ! menuOpen && ! waysOpen && wts::fxWetAlone (m) && tiles[chosen]->pick ("fx_way") > 0; }
    void look() override
    {
        if ((! listOpen && ! menuOpen && ! waysOpen && panel() != shownPanel) || thruBtn[chosen]->isVisible() != thruShown()) show();      // a preset, undo or the host may have changed the chain
        Pen pen { nullptr, assets, {} }; write (pen); written.look (*this, std::move (pen.list));
    }
    void paint (Graphics& g) override
    {
        Pen pen { &g, assets, {} }; write (pen); written.painted (pen.list);
    }
    void paintOverChildren (Graphics& g) override
    {
        if (flying >= 0) { const auto r = Rectangle<int> (87, 64).withCentre (flyAt).toFloat(); g.setColour (kAmber.withAlpha (0.35f)); g.fillRoundedRectangle (r, 9.0f); }
    }
    void write (Pen& pen) const
    {
        auto text = [&] (const String& t, Rectangle<int> r, float h, Justification j = Justification::centredLeft) { pen.text (t, r, h, kPaper, j, true); };
        auto value = [&] (const char* id) { return shortValue (*proc.apvts.getParameter (id)); };
        text ("Weg", { 40, 128, 36, 28 }, 18.0f); text ("wirkt auf", { 202, 128, 60, 28 }, 16.0f); text ("Trennung", { 390, 128, 62, 28 }, 16.0f); text (value ("fx_split"), { 554, 128, 40, 28 }, 14.0f);
        text (u8 ("Bass mono"), { 598, 128, 66, 28 }, 16.0f); text (value ("fx_bass_hz"), { 762, 128, 40, 28 }, 14.0f);
        if (waysOpen)
        {
            pen.box ({ 36, 212, 888, 288 }, kInk.withAlpha (0.55f), 10.0f); auto line = [&] (const String& t, Rectangle<int> r, float h) { pen.plain (t, r, h, kPaper, Justification::centredLeft); };
            line ("Quelle", { 50, 216, 120, 24 }, 18.0f); line ("in Weg A", { 198, 216, 110, 24 }, 18.0f); line ("in Weg B", { 364, 216, 110, 24 }, 18.0f); line ("Weg A", { 618, 216, 110, 24 }, 18.0f); line ("Weg B", { 778, 216, 110, 24 }, 18.0f);
            for (int k = 0; k < kNumSends; ++k) { const int y = 242 + k * 29; line (u8 (kSends[k].name), { 50, y, 134, 26 }, 18.0f); for (int w = 0; w < 2; ++w) line (value (((w == 0 ? "sa_" : "sb_") + String (kSends[k].id)).toRawUTF8()), { 298 + w * 166, y, 46, 26 }, 15.0f); }
            line (u8 ("Pegel zur\xc3\xbc" "ck"), { 516, 242, 88, 26 }, 17.0f); line ("ab Hz", { 516, 271, 88, 26 }, 17.0f); for (int w = 0; w < 2; ++w) { line (value (w == 0 ? "way_a" : "way_b"), { 714 + w * 160, 242, 44, 26 }, 15.0f); line (value (w == 0 ? "way_a_hp" : "way_b_hp"), { 714 + w * 160, 271, 44, 26 }, 15.0f); }
            line ("Send", { 516, 349, 88, 26 }, 18.0f); line ("Abgriff", { 618, 324, 110, 22 }, 16.0f); line ("Effekt", { 778, 324, 110, 22 }, 16.0f); line ("Pegel, ab Hz", { 516, 383, 88, 26 }, 16.0f); line (value ("fx_send_lvl"), { 714, 383, 44, 26 }, 15.0f); line (value ("fx_send_hp"), { 874, 383, 44, 26 }, 15.0f);
            if constexpr (wts::kFxEdition) line (u8 ("Der Eingang bleibt im Hauptweg stehen, die Wege kommen dazu."), { 50, 300, 440, 24 }, 16.0f);
            else { line (u8 ("Soll eine Quelle nur auf dem Weg klingen: Filter, Seite"), { 516, 416, 400, 20 }, 16.0f); line (u8 ("Zerre + Wege, dort bei der Quelle Nur Modulator w\xc3\xa4hlen."), { 516, 436, 400, 20 }, 16.0f); }
            line (u8 ("Echo, Hall, K\xc3\xb6rner, Spektral, Eigener Raum, Klangk\xc3\xb6rper und Akkordhall geben auf Weg A und B nur ihren Effekt aus, au\xc3\x9f" "er mit Original mitgeben."), { 50, 466, 868, 24 }, 16.0f);
        }
        const int m = tiles[chosen]->module();
        if (waysOpen || menuOpen || listOpen) pen.box ({ 36, 210, 888, 1 }, kPaper.withAlpha (0.7f), 0.0f);      // one calm line under the title of a sheet
        if (thruBtn[chosen]->isVisible()) text ("Original mitgeben", { 68, 156, 150, 22 }, 16.0f);
        text (waysOpen ? String ("Wege und Send") : menuOpen ? String ("Effekt-Vorlagen") : listOpen ? "Platz " + String (chosen + 1) + String (": was soll hier hin?") : String (chosen + 1) + "  " + (wts::fxModuleExists (m) ? u8 (wts::kFxModuleNames[m]) : String ("leer")), { 36, 176, 290, 40 }, 30.0f);
        if (shownPanel != nullptr && ! listOpen)
        {
            if (more) { int low = 0; for (auto& c : shownPanel->ctl) if (c.c->isVisible() && ! c.head) low = jmax (low, c.c->getBottom()); pen.box ({ 36, 230, 888, low + 14 - 230 }, kInk.withAlpha (0.5f), 10.0f); }      // the horizon runs right through the small values: light on dark everywhere
            for (auto& c : shownPanel->ctl)
            {
                if (! c.c->isVisible()) continue; const auto b = c.c->getBounds();
                if (c.head) { text (c.label, { b.getX() + (c.kind == 2 ? 34 : 4), c.kind == 2 ? b.getY() : b.getY() - 19, 134, c.kind == 2 ? 30 : 20 }, c.kind == 2 ? 18.0f : 15.0f); continue; }
                const bool knob = ! c.more && c.kind == 0;
                if (knob) { text (c.label, { b.getX() - 40, b.getBottom(), b.getWidth() + 80, 24 }, 20.0f, Justification::centred); text (shortValue (static_cast<ParamWidget*> (c.c)->param), { b.getX() - 20, b.getBottom() + 22, b.getWidth() + 40, 20 }, 16.0f, Justification::centred); }
                else { pen.plain (c.label, { b.getX(), c.kind == 0 ? b.getY() - 20 : b.getY() - 18, 200, 20 }, 16.0f, kPaper, Justification::centredLeft); if (c.kind == 0) pen.plain (shortValue (static_cast<ParamWidget*> (c.c)->param), { b.getRight() + 4, b.getY(), 50, 26 }, 15.0f, kPaper, Justification::centredLeft); }
            }
            const String note = u8 (fxNote (*shownPanel->def));
            if (roomShown()) { pen.note (roomLine(), { 36, 450, 888, 24 }, 17.0f, 1); pen.note (note, { 36, 476, 888, 24 }, 17.0f, 1); }
            else if (bodyShown()) { pen.note (bodyLine(), { 36, 450, 888, 24 }, 17.0f, 1); pen.note (note, { 36, 476, 888, 24 }, 17.0f, 1); }
            else if (note.isNotEmpty()) pen.note (note, { 36, 452, 888, 44 }, 17.0f, 2);
        }
        if constexpr (wts::kFxEdition) { text ("Tonart", { 36, 508, 60, 28 }, 18.0f); if (! browsing) text (u8 ("f\xc3\xbcr Akkordhall ohne MIDI-Noten und f\xc3\xbcr Eigener Raum"), { 346, 508, 560, 28 }, 16.0f); return; }
        text ("Werk-Presets mit Hall 2", { 72, 508, 220, 28 }, 18.0f); if (! browsing) text (u8 ("wirkt beim Laden eines Werk-Presets, gespeicherte Projekte bleiben, wie sie sind"), { 262, 508, 660, 28 }, 16.0f);
    }
    WTSynthProcessor& proc; const Assets& assets; std::unique_ptr<FxTile> tiles[wts::kFxSlots]; OwnedArray<Component> owned; OwnedArray<PencilButton> list; std::vector<Panel> panels;
    ProfileButton *wayBtn[wts::kFxSlots] {}, *bandBtn[wts::kFxSlots] {}; BudToggle* thruBtn[wts::kFxSlots] {}; std::vector<Component*> waysCtl; bool waysOpen = false;
    std::unique_ptr<PencilButton> listClose, waysBtn, moreBtn, swapBtn, menuBtn, roomPick, roomLoad[2], bodyPick[2], roomClose; int pickFor = -1; SoundBrowser browser; std::unique_ptr<FileChooser> chooser; bool browsing = false; std::unique_ptr<FxTemplateMenu> menu; const Panel* shownPanel = nullptr; int chosen = 0, flying = -1; Point<int> flyAt; bool more = false, listOpen = false, menuOpen = false; PageList written;
};
