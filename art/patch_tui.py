#!/usr/bin/env python3
"""Adds the vertical VU meters to WaveChip64's MASTER page and the
kit-dependent key > drum list (keymap.png, switched by Kit Type) to DRUMS,
and gives the Chip, Voices and Filter switches their own buttons with the
captions drawn in (the MPC does not show the generator's caption labels).
Since 1.3.5 it also removes every control's "Name" label: the names are
graffiti painted into the page backgrounds by make_pixel_art.py.

The SDK's generator (tools/gen_ui.py) only knows knobs, faders and switches.
This script runs the generator into a temporary folder, adds four Image film
strips (level + peak-hold box, left and right) to the MASTER tab, and writes
the result to ../assets/TUI.json. build.py copies assets/ into Plugin Skins/
after the generator, so this TUI.json replaces the generated one.

TUI.json deliberately contains duplicate "version" keys (overlay widgets);
the file is read and written with gen_ui's ordered-pairs Obj so they survive.

Run it after a build (it needs build/params.json), then build again:
    python plugins/WaveChip64/art/make_pixel_art.py
    python tools/build.py plugins/WaveChip64
    python plugins/WaveChip64/art/patch_tui.py
    python tools/build.py plugins/WaveChip64
Re-run it whenever ui.json or the parameter list changes.
"""
import copy
import json
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
PROJECT = os.path.normpath(os.path.join(HERE, ".."))
ROOT = os.path.normpath(os.path.join(PROJECT, "..", ".."))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(ROOT, "tools"))
import make_pixel_art as art  # noqa: E402  (grid and meter sizes)
from gen_ui import Obj, dump_json  # noqa: E402

MASTER_TAB = "MASTER"
DRUMS_TAB = "DRUMS"
OSC_TAB = "OSC"
ARP_TAB = "ARP+VIB"
ENV_TAB = "ENV+FLT"
TRACKER_TAB = "TRACKER"
TRACKER_KNOBS = {"Note", "Cell Wave", "Effect", "Fx Value"}
MIXER_KNOBS = ["Vol Voice 1", "Vol Voice 2", "Vol Voice 3", "Vol Digi"]     # 2.8, top to bottom
INSTR_TAB = "INSTR"
SID_TAB = "SID"                                       # 2.10
# (level parameter name, peak parameter name): left, right
METERS = [("Meter L", "Peak L"), ("Meter R", "Peak R")]


def get(o, key):
    for k, v in o:
        if k == key:
            return v
    raise KeyError(key)


def compact_json(v):
    """2.4.6: like gen_ui.dump_json (ordered, repeated keys) but without spaces and line ends, one tab
    entry per line: the MPC reads a quarter of the bytes (1.6 MB -> 0.5 MB)."""
    if isinstance(v, dict):
        v = Obj(v.items())
    if isinstance(v, Obj):
        return "{" + ",".join(json.dumps(str(k)) + ":" + compact_json(x) for k, x in v) + "}"
    if isinstance(v, (list, tuple)):
        sep = ",\n" if v and isinstance(v[0], (dict, Obj)) else ","
        return "[" + sep.join(compact_json(x) for x in v) + "]"
    return dump_json(v)


def put(o, key, value):
    for i, (k, _v) in enumerate(o):
        if k == key:
            o[i] = (k, value)
            return
    raise KeyError(key)


def find_definitions(node):
    """The list of {"key": <definition name>, "value": ...} entries that holds "knobUni"."""
    if isinstance(node, list) and not isinstance(node, Obj):
        if any(isinstance(d, Obj) and ("key", "knobUni") in d for d in node):
            return node
        items = node
    elif isinstance(node, Obj):
        items = [v for _k, v in node]
    else:
        return None
    for item in items:
        found = find_definitions(item)
        if found is not None:
            return found
    return None


def image_entry(name, image, frames, param, x, y, w, h):
    return {
        "version": 2,
        "componentData": {"version": 1, "name": name, "type": "Image",
                          "data": {"version": 2, "imageType": "FilmStrip", "colour": "0", "image": image,
                                   "numFrames": frames, "handleName": "Data"}},
        "handle remapping": {"version": 1, "map": [{"key": "Data", "value": "Parameter %d" % param}]},
        "bounds": {"version": 1, "acceptsHWFocus": "No", "showWhenDataModelInvalid": "Hide",
                   "whenVisible": "Always", "boundsType": "Absolute",
                   "bounds": "%d %d %d %d" % (x, y, w, h)},
    }


def main():
    params_path = os.path.join(PROJECT, "build", "params.json")
    if not os.path.isfile(params_path):
        sys.exit("build/params.json is missing: run tools/build.py first")
    with open(params_path, encoding="utf-8") as f:
        params = json.load(f)
    index = {p["name"]: p["index"] for p in params["params"]}

    tmp = tempfile.mkdtemp(prefix="tui_")
    try:
        subprocess.run([sys.executable, os.path.join(ROOT, "tools", "gen_ui.py"), "--params", params_path,
                        "--out", tmp, "--kit-cache", os.path.join(PROJECT, "build"),
                        "--ui", os.path.join(PROJECT, "ui.json")], check=True, stdout=subprocess.DEVNULL)
        with open(os.path.join(tmp, "TUI.json"), encoding="utf-8") as f:
            tui = json.loads(f.read(), object_pairs_hook=Obj)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    def tab_entries(name):
        tabs = [t for t in get(get(tui, "pageData"), "tabs") if get(t, "tabName") == name]
        if len(tabs) != 1:
            sys.exit("no tab named %s in the generated TUI.json" % name)
        return get(get(tabs[0], "componentDefinition"), "componentsData")

    # DRUMS: key > drum list that follows the Kit Type parameter
    # 2.4.2: switched by "Keymap View" (the plugin follows Kit Type, and the played octave with "All")
    tab_entries(DRUMS_TAB).append(image_entry("Keymap", "keymap.png", len(art.KIT_SIZES),
                                              index["Keymap View"],
                                              art.KEYMAP_X, art.KEYMAP_Y, art.KEYMAP_W, art.KEYMAP_H))
    # DRUMS (1.9, C64 sprite since 1.9.1): animated drummer, four layers (body, left arm, right arm, front drums)
    for name, image, make in art.DRUMMER_STRIPS:
        frames = art.DRUMMER_FRAMES[name]
        tab_entries(DRUMS_TAB).append(image_entry(name, image, frames, index[name],
                                                  art.DRUMMER_X, art.DRUMMER_Y, art.DRUMMER_W, art.DRUMMER_H))
    # DRUMS (1.9.2): NUXMAN logo above the drummer, shimmer frames switched by "Logo Shine"
    tab_entries(DRUMS_TAB).append(image_entry("Logo Shine", "logo_nuxman.png", art.LOGO_FRAMES, index["Logo Shine"],
                                              art.LOGO_X, art.LOGO_Y, art.LOGO_W, art.LOGO_H))
    # OSC (1.9.4): live dot oscilloscope, 32 columns "Scope 1".."Scope 32" sharing one strip (art/wave_scope.py)
    import wave_scope
    for i in range(wave_scope.SCOPE_COLS):
        name = "Scope %d" % (i + 1)
        tab_entries(OSC_TAB).append(image_entry(name, "scope_dot.png", wave_scope.SCOPE_LEVELS, index[name],
                                                wave_scope.column_x(i), wave_scope.SCOPE_Y,
                                                wave_scope.COL_W, wave_scope.SCOPE_H))

    # TRACKER (2.0): the generator's knobs stay only for the four editing knobs in the right column;
    # the other Q-Links of the page (Tracker, Edit Row, ...) work without a picture. Then the table,
    # tap areas and toolbar of tracker_page.py.
    import tracker_page
    trk_entries = tab_entries(TRACKER_TAB)
    mix_knobs = [e for e in trk_entries if isinstance(e, Obj) and get(get(e, "componentData"), "name") in MIXER_KNOBS]   # 2.8
    if len(mix_knobs) != 4:
        sys.exit("TRACKER: expected the 4 mixer knobs, found %d" % len(mix_knobs))
    trk_entries[:] = [e for e in trk_entries if not isinstance(e, Obj)
                      or get(get(e, "componentData"), "name") in TRACKER_KNOBS]
    if len(trk_entries) != len(TRACKER_KNOBS):
        sys.exit("TRACKER: expected the %d editing knobs, found %d" % (len(TRACKER_KNOBS), len(trk_entries)))
    for e in trk_entries:                                # 2.1.2: the knobs sit higher (tracker_page.KNOB_Y)
        bnd = get(e, "bounds")
        x, y, w, h = (int(v) for v in get(bnd, "bounds").split())
        row = art.SLOT_Y.index(y)
        put(bnd, "bounds", "%d %d %d %d" % (tracker_page.KNOB_X, tracker_page.KNOB_Y[row], w, h))
    trk_entries.extend(tracker_page.entries(index))
    # Q-Link highlight areas (one per column): column 1 (Tracker, Track Rec, Rows/Beat, Trk Page)
    # = the left part of the toolbar, column 2 (Edit Row, Edit Voice, Edit Step, Volume) = the
    # table, column 3 (Pat File, 2.1) = the file part of the toolbar, column 4 (the editing
    # knobs) as generated
    trk_tab = next(t for t in get(get(tui, "pageData"), "tabs") if get(t, "tabName") == TRACKER_TAB)
    bounds = get(trk_tab, "qlinkBoundsData")
    if len(bounds) != 4:
        sys.exit("TRACKER: expected 4 Q-Link areas, found %d" % len(bounds))
    # 2.9: the editing knobs are column 1 (the MPC starts the page there), then toolbar, mixer, file
    put(trk_tab, "qlinkBoundsData", [tracker_page.COL4_RECT, tracker_page.TOOLBAR_RECT,
                                     tracker_page.TABLE_RECT, tracker_page.FILE_RECT])

    # ARP+VIB (1.5): rhythm pattern (follows Rhythm) with the running step on top
    arp = tab_entries(ARP_TAB)
    arp.append(image_entry("Rhythm Pattern", "rhythm_pattern.png", len(art.RHYTHMS), index["Rhythm"],
                           art.RHYTHM_X, art.RHYTHM_Y, art.RHYTHM_W, art.RHYTHM_H))
    arp.append(image_entry("Rhythm Step", "rhythm_step.png", 17, index["Rhythm Step"],
                           art.RHYTHM_X, art.RHYTHM_Y, art.RHYTHM_W, art.RHYTHM_H))

    # ENV+FLT (1.6): live ADSR picture in the scope, four layers (see make_pixel_art.py)
    env = tab_entries(ENV_TAB)
    ex, ey, ew, eh = art.env_bounds()
    for name, image, frames, param in (("Env Attack", "env_attack.png", 16, "Attack"),
                                       ("Env Decay", "env_decay.png", 64, "Env View D"),
                                       ("Env Sustain", "env_sustain.png", 16, "Sustain"),
                                       ("Env Release", "env_release.png", 64, "Env View R")):
        env.append(image_entry(name, image, frames, index[param], ex, ey, ew, eh))

    # MASTER (1.6): the meters are bracket-shaped arcs around the logo
    entries = tab_entries(MASTER_TAB)
    layout = art.master_layout()
    for side, tag, (level_name, peak_name) in zip((-1, 1), ("l", "r"), METERS):
        x, y, w, h = layout[side]
        entries.append(image_entry(level_name, "meter_level_%s.png" % tag, art.METER_FRAMES, index[level_name], x, y, w, h))
        entries.append(image_entry(peak_name, "meter_peak_%s.png" % tag, art.METER_FRAMES, index[peak_name], x, y, w, h))
    # MASTER (1.9.6): the four engine cores in the frame pulse with the meter of their side
    import master_frame
    for n, (side, x, y) in enumerate(master_frame.engine_positions()):
        name = "Engine L" if side < 0 else "Engine R"
        entries.append(image_entry("%s %d" % (name, n % 2 + 1), "engine_core.png", master_frame.ENGINE_FRAMES,
                                   index[name], x, y, master_frame.CORE_W, master_frame.CORE_H))

    # Choice switches: the MPC does not draw the generator's caption labels, so each
    # switch gets a copy of the n-way switch definition whose buttons carry their
    # caption in their own images (drawn by make_pixel_art.py).
    defs = find_definitions(tui)
    by_key = {get(d, "key"): get(d, "value") for d in defs}

    # 1.9.7: detent switches (make_pixel_art.RAST). ui.json gives them a knob (16 choices do not fit a
    # switch); each becomes its own definition: a 16-frame film strip of the button row (frame = step)
    # under n transparent buttons that set the steps of art.rast_step (2.5.2; far apart).
    switches = 0
    knob_def = by_key["knobUni"]
    focus = next(ch for ch in get(knob_def, "componentsData") if get(get(ch, "componentData"), "type") == "Focus")

    def child(name, typ, data, bounds):
        return Obj([("version", 2),
                    ("componentData", Obj([("version", 1), ("name", name), ("type", typ), ("data", data)])),
                    ("handle remapping", Obj([("version", 1), ("map", [])])),
                    ("bounds", Obj([("version", 1), ("acceptsHWFocus", "No"), ("showWhenDataModelInvalid", "Show"),
                                    ("whenVisible", "Always"), ("boundsType", "Absolute"), ("bounds", bounds)]))])

    for param, (_make, n, _lit) in art.RAST.items():
        x, y, w, h = art.rast_box(n)
        comps = [copy.deepcopy(focus),
                 child("steps", "Image", Obj([("version", 2), ("imageType", "FilmStrip"), ("colour", "0"),
                                              ("image", "rast_%s.png" % art.rast_slug(param)),
                                              ("numFrames", art.RAST_STEPS), ("handleName", "Data")]),
                       "%d %d %d %d" % (x, y, w, h))]
        for i in range(n):
            comps.append(child("seg %d" % i, "Button",
                               Obj([("version", 2), ("onImage", "tap%d.png" % n), ("offImage", "tap%d.png" % n),
                                    ("buttonId", art.rast_step(next(c for c in range(n) if _lit(c) == i), n)), ("numButtonsInGroup", art.RAST_STEPS),
                                    ("handleName", "Data"), ("gestureBehaviour", "Instant")]),
                               "%d %d %d %d" % (art.SEG_X[n][i], art.SEG_Y, art.SEG_W[n], art.SEG_H)))
        r_def = copy.deepcopy(knob_def)
        put(r_def, "actions", [a for a in get(r_def, "actions") if get(a, "handler") == "Q-Link"])
        put(r_def, "componentsData", comps)
        new_key = "rast_" + art.rast_slug(param)
        defs.append(Obj([("key", new_key), ("value", r_def)]))
        for tab in get(get(tui, "pageData"), "tabs"):
            for e in get(get(tab, "componentDefinition"), "componentsData"):
                if isinstance(e, Obj):
                    cdata = get(e, "componentData")
                    if get(cdata, "name") == param and get(cdata, "type").startswith("knob"):
                        put(cdata, "type", new_key)
                        switches += 1
    if switches != 8:                                    # Chip sits on two pages
        sys.exit("expected 8 detent switches, found %d" % switches)

    # TRACKER (2.1.1): the MPC moves the Q-Links to a column only when a control with a "Q-Link"
    # action is touched; the toolbar, table and file name have none. Invisible touch areas
    # under them (drawn first, so the buttons on top still work) carry that action.
    import tracker_page
    zones = []
    for name, rect, param in tracker_page.QLINK_ZONES:
        _x, _y, w, h = (int(v) for v in rect.split())
        z_def = copy.deepcopy(knob_def)
        put(z_def, "actions", [a for a in get(z_def, "actions") if get(a, "handler") == "Q-Link"])
        put(z_def, "componentsData", [child("area", "Image", Obj([("version", 2), ("imageType", "FilmStrip"),
                                                                 ("colour", "0"), ("image", "trk_tapcell.png"),
                                                                 ("numFrames", 1), ("handleName", "Data")]),
                                            "0 0 %d %d" % (w, h))])
        key = "trk_" + name.lower().replace(" ", "_")
        defs.append(Obj([("key", key), ("value", z_def)]))
        zones.append(Obj([
            ("version", 2),
            ("componentData", Obj([("version", 1), ("name", name), ("type", key),
                                   ("data", Obj([("version", 1), ("handleName", "Data")]))])),
            ("handle remapping", Obj([("version", 1), ("map", [Obj([("key", "Data"),
                                                                    ("value", "Parameter %d" % index[param])])])])),
            ("bounds", Obj([("version", 1), ("acceptsHWFocus", "Yes"), ("showWhenDataModelInvalid", "Show"),
                            ("whenVisible", "Always"), ("boundsType", "Absolute"), ("bounds", rect)]))]))
    trk_entries[len(TRACKER_KNOBS):len(TRACKER_KNOBS)] = zones   # after the knobs, before the table

    # TRACKER (2.1.3): ===, CLR, arrows, LOAD, SAVE flip their own parameter on every touch
    # ("Toggle Switch" action), drawn last so they lie on top
    q_action = next(a for a in get(knob_def, "actions") if get(a, "handler") == "Q-Link")
    for name, image, param, x, y, w, h in tracker_page.TOGGLE_BUTTONS:
        t_def = copy.deepcopy(knob_def)
        act = copy.deepcopy(q_action)
        put(act, "handler", "Toggle Switch")
        put(t_def, "actions", [act])
        put(t_def, "componentsData", [child("face", "Image", Obj([("version", 2), ("imageType", "FilmStrip"),
                                                                 ("colour", "0"), ("image", image),
                                                                 ("numFrames", 1), ("handleName", "Data")]),
                                            "0 0 %d %d" % (w, h))])
        key = "trk_tap_" + name.lower().replace(" ", "_")
        defs.append(Obj([("key", key), ("value", t_def)]))
        trk_entries.append(Obj([
            ("version", 2),
            ("componentData", Obj([("version", 1), ("name", name), ("type", key),
                                   ("data", Obj([("version", 1), ("handleName", "Data")]))])),
            ("handle remapping", Obj([("version", 1), ("map", [Obj([("key", "Data"),
                                                                    ("value", "Parameter %d" % index[param])])])])),
            ("bounds", Obj([("version", 1), ("acceptsHWFocus", "No"), ("showWhenDataModelInvalid", "Show"),
                            ("whenVisible", "Always"), ("boundsType", "Absolute"),
                            ("bounds", "%d %d %d %d" % (x, y, w, h))]))]))

    # TRACKER (2.2.1): cells and pink digits. The area itself handles the touch (a Toggle Switch
    # on the cell's own parameter, named directly in the action) and has no touch-consuming child,
    # so it takes the hardware focus; its Data handle is "Cell Instr", which the data wheel turns.
    for name, image, param, x, y, w, h, wheel, bank in [f + (tracker_page.FOCUS_PARAM, "Note") for f in tracker_page.FOCUS_TAPS] \
            + tracker_page.HEAD_TAPS:                    # 2.8: the column heads
        f_def = copy.deepcopy(knob_def)
        act = copy.deepcopy(q_action)
        put(act, "handler", "Toggle Switch")
        put(act, "handleName", "Parameter %d" % index[param])
        # 2.3: the same touch also banks the Q-Links to the right column (Note, Cell Wave, Effect,
        # Fx Value), so the tapped cell can be edited with the knobs at once. Several actions on one
        # event run in order (tools/gen_ui.py does the same for its menus).
        qcol = copy.deepcopy(q_action)
        put(qcol, "handleName", "Parameter %d" % index[bank])
        put(f_def, "actions", [act, qcol])
        put(f_def, "componentsData", [child("area", "Image", Obj([("version", 2), ("imageType", "FilmStrip"),
                                                                 ("colour", "0"), ("image", image),
                                                                 ("numFrames", 1), ("handleName", "Data")]),
                                            "0 0 %d %d" % (w, h))])
        key = "trk_focus_" + name.lower().replace(" ", "_")
        defs.append(Obj([("key", key), ("value", f_def)]))
        trk_entries.append(Obj([
            ("version", 2),
            ("componentData", Obj([("version", 1), ("name", name), ("type", key),
                                   ("data", Obj([("version", 1), ("handleName", "Data")]))])),
            ("handle remapping", Obj([("version", 1), ("map", [Obj([("key", "Data"),
                                                                    ("value", "Parameter %d" % index[wheel])])])])),
            ("bounds", Obj([("version", 1), ("acceptsHWFocus", "Yes"), ("showWhenDataModelInvalid", "Show"),
                            ("whenVisible", "Always"), ("boundsType", "Absolute"),
                            ("bounds", "%d %d %d %d" % (x, y, w, h))]))]))

    # TRACKER (2.8): the mixer over the editing knobs: tray and title, then its four knobs
    import help_page
    shown = help_page.shown_while(index, "Mixer", 1, 2)
    pics = json.loads(json.dumps(tracker_page.mixer_pictures(index)), object_pairs_hook=Obj)
    for e in mix_knobs:
        _x, _y, w, h = (int(v) for v in get(get(e, "bounds"), "bounds").split())
        row = MIXER_KNOBS.index(get(get(e, "componentData"), "name"))
        put(get(e, "bounds"), "bounds", "%d %d %d %d" % (tracker_page.KNOB_X, tracker_page.KNOB_Y[row], w, h))
    for e in pics + mix_knobs:
        b = get(e, "bounds")
        put(b, "version", 2)
        b.append(("additionalInvalidatingHandles", [shown]))
        trk_entries.append(e)

    # TRACKER (2.4.3): HELP mode (help_page.py): tap areas, the panel and the "?" picture on top of
    # everything, shown only while "Help" is on; then the "?" touch itself (a Toggle Switch)
    import help_page, instr_help, sid_help
    help_at = len(trk_entries)   # 2.9: DEL goes in here, under the help areas
    trk_entries.extend(json.loads(json.dumps(help_page.entries(index)), object_pairs_hook=Obj))
    trk_entries.extend(json.loads(json.dumps(help_page.load_ask_entries(index)), object_pairs_hook=Obj))
    trk_entries.extend(json.loads(json.dumps(help_page.file_del_entries(index)), object_pairs_hook=Obj))
    trk_entries.extend(json.loads(json.dumps(help_page.clear_ask_entries(index)), object_pairs_hook=Obj))   # 2.9
    # radio groups (Button entries with a buttonId) need named steps on their parameter
    # ("replacementStrings", docs/ui-reference.md 3.3): the help areas on "Help Topic", and the page
    # buttons of the table on "Trk Page"
    # 2.10: long number ranges get a name for every value as well: the MPC then turns them one step per click
    # of the data wheel or Q-Link instead of about a hundredth of the range (three files at a time).
    # The ranges are those of the parameters (params.json does not hold them).
    chars = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"
    steps = [(pname, [text(v) for v in range(lo, hi + 1)]) for pname, lo, hi, text in (
        ("Sid File", 0, 255, lambda v: str(v + 1)), ("Pat File", 0, 255, lambda v: str(v + 1)), ("Sid Tune", 0, 63, lambda v: str(v + 1)),
        ("Sid Length", 1, 60, lambda v: "%d s" % (10 * v)), ("Sid From", 1, 256, str), ("Sid To", 0, 256, lambda v: str(v) if v else "End"),
        ("Sid Speed", -40, 40, lambda v: "%+.2f" % (v / 4)), ("Sid Loop At", 0, 63, lambda v: "%02X" % v),
        ("Cur Instr", 0, 35, lambda v: chars[v] if v else "--"), ("Cur Digi", 0, 35, lambda v: chars[v] if v else "--"))]
    page_data = get(tui, "pageData")
    try:
        repl = get(page_data, "replacementStrings")
    except KeyError:
        repl = []
        page_data.append(("replacementStrings", repl))
    for pname, strings in tuple(steps) + (("Help", ["Off", "On"]), ("Mixer", ["Off", "On"]),
                           ("Help Topic", ["Intro"] + ["Topic %d" % k for k in range(1, help_page.NUM_TOPICS)]),
                           ("Ins Help Topic", ["Intro"] + ["Topic %d" % k for k in range(1, instr_help.NUM_TOPICS)]),
                           ("Lib Bank", ["Preset", "User"]),
                           ("Del Ask", ["Off", "Ask", "Yes"]),
                           ("File Del Ask", ["Off", "Ask", "Yes"]), ("Dir Del Ask", ["Off", "Ask", "Yes"]), ("File Own", ["No", "Yes"]),   # 2.9
                           ("Undo Avail", ["No", "Yes"]), ("Clear Ask", ["Off", "Ask", "Pattern", "Song"]),
                           ("Trk Page", ["00", "10", "20", "30"]),
                           ("List Open", ["Off", "Sid", "Files"]), ("Sid Multi", ["No", "Yes"]),               # 2.10
                           ("Sid Changed", ["No", "Yes"]), ("Sid Playing", ["No", "Yes"]), ("Ins Digi", ["No", "Yes"]), ("Sid All", ["Off", "On"]),
                           ("Sid Ask", ["Off", "Defaults", "All", "Replace", "Yes"]),
                           ("Sid Help Topic", ["Intro"] + ["Topic %d" % k for k in range(1, sid_help.NUM_TOPICS)]),
                           ("Midi Page", ["No", "Yes"]), ("Midi Saved", ["No", "Yes"]), ("Midi Help", ["No", "Yes"]),      # 2.13
                           ("Midi Help Topic", ["Intro"] + ["Topic %d" % k for k in range(1, sid_help.NUM_TOPICS)]),
                           ("Load Ask", ["Off", "Ask", "Yes", "Ask Pattern", "Insert"])):
        key = "Parameter %d" % index[pname]
        repl[:] = [r for r in repl if get(r, "key") != key]
        repl.append(Obj([("key", key), ("value", strings)]))
    def add_toggle(name, image, param, x, y, w, h, shown_while=None, into=None):
        """A Toggle Switch button (every touch flips the parameter); shown_while: a parameter name,
        then the button only shows while that parameter (2 choices) is on."""
        t_def = copy.deepcopy(knob_def)
        act = copy.deepcopy(q_action)
        put(act, "handler", "Toggle Switch")
        put(t_def, "actions", [act])
        put(t_def, "componentsData", [child("face", "Image", Obj([("version", 2), ("imageType", "FilmStrip"),
                                                                 ("colour", "0"), ("image", image),
                                                                 ("numFrames", 1), ("handleName", "Data")]),
                                            "0 0 %d %d" % (w, h))])
        key = "trk_tap_" + name.lower().replace(" ", "_")
        defs.append(Obj([("key", key), ("value", t_def)]))
        bounds = [("version", 2 if shown_while else 1), ("acceptsHWFocus", "No"), ("showWhenDataModelInvalid", "Show"),
                  ("whenVisible", "Always"), ("boundsType", "Absolute"), ("bounds", "%d %d %d %d" % (x, y, w, h))]
        if shown_while:
            bounds.append(("additionalInvalidatingHandles", ["IndexedEnabling/1/2/Parameter %d" % index[shown_while]]))
        (trk_entries if into is None else into).append(Obj([
            ("version", 2),
            ("componentData", Obj([("version", 1), ("name", name), ("type", key),
                                   ("data", Obj([("version", 1), ("handleName", "Data")]))])),
            ("handle remapping", Obj([("version", 1), ("map", [Obj([("key", "Data"),
                                                                    ("value", "Parameter %d" % index[param])])])])),
            ("bounds", Obj(bounds))]))

    # 2.10: the same with any visibility condition (parameter, value, steps) and, with bank, the Q-Link column
    # of that parameter; the data wheel then turns it (as FOCUS_TAPS)
    import sid_page, sid_help, midi_page

    def add_tap(into, name, image, param, x, y, w, h, shown=None, bank=None, wheel=None):
        t_def = copy.deepcopy(knob_def)
        act = copy.deepcopy(q_action)
        put(act, "handler", "Toggle Switch")
        put(act, "handleName", "Parameter %d" % index[param])
        acts = [act]
        if bank:
            qcol = copy.deepcopy(q_action)
            put(qcol, "handleName", "Parameter %d" % index[bank])
            acts.append(qcol)
        put(t_def, "actions", acts)
        put(t_def, "componentsData", [child("face", "Image", Obj([("version", 2), ("imageType", "FilmStrip"),
                                                                 ("colour", "0"), ("image", image),
                                                                 ("numFrames", 1), ("handleName", "Data")]),
                                            "0 0 %d %d" % (w, h))])
        key = "sid_tap_" + name.lower().replace(" ", "_")
        defs.append(Obj([("key", key), ("value", t_def)]))
        bounds = [("version", 2 if shown else 1), ("acceptsHWFocus", "Yes" if bank else "No"), ("showWhenDataModelInvalid", "Show"),
                  ("whenVisible", "Always"), ("boundsType", "Absolute"), ("bounds", "%d %d %d %d" % (x, y, w, h))]
        if shown:
            bounds.append(("additionalInvalidatingHandles", [help_page.shown_while(index, *shown)]))
        into.append(Obj([
            ("version", 2),
            ("componentData", Obj([("version", 1), ("name", name), ("type", key),
                                   ("data", Obj([("version", 1), ("handleName", "Data")]))])),
            ("handle remapping", Obj([("version", 1), ("map", [Obj([("key", "Data"),
                                                                    ("value", "Parameter %d" % index[wheel or bank or param])])])])),
            ("bounds", Obj(bounds))]))

    def add_list(into, which):
        """The scrolling file list over a page: pictures, the scroll bar (a knob dragged up and down), taps."""
        spec = sid_page.LISTS[which]
        shown = ("List Open", spec["open"], 3)
        into.extend(json.loads(json.dumps(sid_page.list_pictures(index, which)), object_pairs_hook=Obj))
        by, bh = spec["bar"]
        w, h = sid_page.THUMB_W, bh - 108
        s_def = copy.deepcopy(knob_def)
        put(s_def, "actions", [])
        put(s_def, "componentsData", [child("bar", "Knob", Obj([("version", 3), ("knobType", "FilmStrip"),
                                                                ("filmStrip", "list_thumb_%s.png" % which),
                                                                ("numFrames", sid_page.SCROLL_STEPS), ("invert", False),
                                                                ("dragOrientation", "Vertical"), ("handleName", "Data")]),
                                            "0 0 %d %d" % (w, h))])
        key = "list_scroll_" + which
        defs.append(Obj([("key", key), ("value", s_def)]))
        into.append(Obj([
            ("version", 2),
            ("componentData", Obj([("version", 1), ("name", "List Scroll"), ("type", key),
                                   ("data", Obj([("version", 1), ("handleName", "Data")]))])),
            ("handle remapping", Obj([("version", 1), ("map", [Obj([("key", "Data"),
                                                                    ("value", "Parameter %d" % index["List Scroll"])])])])),
            ("bounds", Obj([("version", 2), ("acceptsHWFocus", "No"), ("showWhenDataModelInvalid", "Hide"),
                            ("whenVisible", "Always"), ("boundsType", "Absolute"),
                            ("bounds", "%d %d %d %d" % (sid_page.THUMB_X, by + 54, w, h)),
                            ("additionalInvalidatingHandles", [help_page.shown_while(index, *shown)])]))]))
        # 2.11: the names: an XY pad with an empty puck; its values go back to 0 when the finger lifts
        into.append(Obj([
            ("version", 2),
            ("componentData", Obj([("version", 1), ("name", "List Swipe"), ("type", "XYPad"),
                                   ("data", Obj([("version", 1),
                                                 ("xPositionHandle", "ResetOnGestureEnd/Parameter %d" % index["Swipe X"]),
                                                 ("yPositionHandle", "ResetOnGestureEnd/Parameter %d" % index["Swipe Y"]),
                                                 ("image", "list_puck.png")]))])),
            ("handle remapping", Obj([("version", 1), ("map", [])])),
            ("bounds", Obj([("version", 2), ("acceptsHWFocus", "No"), ("showWhenDataModelInvalid", "Hide"),
                            ("whenVisible", "Always"), ("boundsType", "Absolute"),
                            ("bounds", "%d %d %d %d" % sid_page.swipe_rect(which)),
                            ("additionalInvalidatingHandles", [help_page.shown_while(index, *shown)])]))]))
        for tap in sid_page.list_taps(which):
            add_tap(into, *tap, shown=shown)

    add_toggle("Help Toggle", *help_page.HELP_TOGGLE[1:])
    # 2.9: DEL beside SAVE: grey always, the red button on top only for the player's own files ("File Own")
    del_entries = []
    dx, dw = tracker_page.FILE_ACT_X[3], tracker_page.FILE_ACT_W
    del_entries.append(json.loads(json.dumps(tracker_page._strip("File Del Grey", "trk_filedel_grey.png", 1, index["File Own"],
                                                                 dx, tracker_page.TOOL_Y, dw, tracker_page.TOOL_H)), object_pairs_hook=Obj))
    add_toggle("File Del", "trk_filedel.png", "Tap File Del", dx, tracker_page.TOOL_Y, dw, tracker_page.TOOL_H,
               shown_while="File Own", into=del_entries)
    # 2.9: UNDO beside CLR the same way: grey always, the white button on top while there is something to undo
    ux = tracker_page.ACT_X[3]
    del_entries.append(json.loads(json.dumps(tracker_page._strip("Undo Grey", "trk_undo_grey.png", 1, index["Undo Avail"],
                                                                 ux, tracker_page.TOOL_Y, tracker_page.SEG_W, tracker_page.TOOL_H)), object_pairs_hook=Obj))
    add_toggle("Undo", "trk_undo.png", "Tap Undo", ux, tracker_page.TOOL_Y, tracker_page.SEG_W, tracker_page.TOOL_H,
               shown_while="Undo Avail", into=del_entries)
    for tap in sid_page.FIELD_TAPS:                      # 2.10: PATTERN FILE and INSTRUMENT open their lists
        add_tap(del_entries, *tap)
    add_list(del_entries, "files")
    trk_entries[help_at:help_at] = del_entries

    # INSTR (2.2): same build as TRACKER: only the four table knobs keep their generated picture
    # (moved to the tracker's knob rows); the value boxes, pictures and table of instr_page.py; touch
    # zones that pick the Q-Link column (one per block of four, one for the table); toggle buttons.
    import instr_page
    ins_entries = tab_entries(INSTR_TAB)
    ins_entries[:] = [e for e in ins_entries if not isinstance(e, Obj)
                      or get(get(e, "componentData"), "name") in instr_page.KNOBS]
    if len(ins_entries) != len(instr_page.KNOBS):
        sys.exit("INSTR: expected the %d table knobs, found %d" % (len(instr_page.KNOBS), len(ins_entries)))
    for e in ins_entries:
        bnd = get(e, "bounds")
        x, y, w, h = (int(v) for v in get(bnd, "bounds").split())
        put(bnd, "bounds", "%d %d %d %d" % (instr_page.KNOB_X, instr_page.KNOB_Y[art.SLOT_Y.index(y)], w, h))
    # 2.6: the zones of the three value blocks lie ON TOP of the value boxes and curves: pictures take
    # the taps of what lies under them, so before only the gaps between them worked. The table's zone
    # stays at the bottom (its rows are buttons).
    block_zones = []
    for name, rect, param in instr_page.QLINK_ZONES:
        _x, _y, w, h = (int(v) for v in rect.split())
        z_def = copy.deepcopy(knob_def)
        put(z_def, "actions", [a for a in get(z_def, "actions") if get(a, "handler") == "Q-Link"])
        put(z_def, "componentsData", [child("area", "Image", Obj([("version", 2), ("imageType", "FilmStrip"),
                                                                 ("colour", "0"), ("image", "trk_tapcell.png"),
                                                                 ("numFrames", 1), ("handleName", "Data")]),
                                            "0 0 %d %d" % (w, h))])
        key = "ins_" + name.lower().replace(" ", "_")
        defs.append(Obj([("key", key), ("value", z_def)]))
        (ins_entries if name == "Zone Steps" else block_zones).append(Obj([
            ("version", 2),
            ("componentData", Obj([("version", 1), ("name", name), ("type", key),
                                   ("data", Obj([("version", 1), ("handleName", "Data")]))])),
            ("handle remapping", Obj([("version", 1), ("map", [Obj([("key", "Data"),
                                                                    ("value", "Parameter %d" % index[param])])])])),
            ("bounds", Obj([("version", 1), ("acceptsHWFocus", "Yes"), ("showWhenDataModelInvalid", "Show"),
                            ("whenVisible", "Always"), ("boundsType", "Absolute"), ("bounds", rect)]))]))
    ins_entries.extend(json.loads(json.dumps(instr_page.entries(index)), object_pairs_hook=Obj))
    ins_entries.extend(block_zones)
    for name, image, param, x, y, w, h in instr_page.TOGGLE_BUTTONS:
        t_def = copy.deepcopy(knob_def)
        act = copy.deepcopy(q_action)
        put(act, "handler", "Toggle Switch")
        put(t_def, "actions", [act])
        put(t_def, "componentsData", [child("face", "Image", Obj([("version", 2), ("imageType", "FilmStrip"),
                                                                 ("colour", "0"), ("image", image),
                                                                 ("numFrames", 1), ("handleName", "Data")]),
                                            "0 0 %d %d" % (w, h))])
        key = "ins_tap_" + name.lower().replace(" ", "_")
        defs.append(Obj([("key", key), ("value", t_def)]))
        ins_entries.append(Obj([
            ("version", 2),
            ("componentData", Obj([("version", 1), ("name", name), ("type", key),
                                   ("data", Obj([("version", 1), ("handleName", "Data")]))])),
            ("handle remapping", Obj([("version", 1), ("map", [Obj([("key", "Data"),
                                                                    ("value", "Parameter %d" % index[param])])])])),
            ("bounds", Obj([("version", 1), ("acceptsHWFocus", "No"), ("showWhenDataModelInvalid", "Show"),
                            ("whenVisible", "Always"), ("boundsType", "Absolute"),
                            ("bounds", "%d %d %d %d" % (x, y, w, h))]))]))
    add_toggle("Lib Del", "ins_libdel.png", "Tap Lib Del", instr_page.LIB_DEL[0], instr_page.LIB_Y, instr_page.LIB_DEL[1],
               instr_page.LIB_H, shown_while="Lib Bank", into=ins_entries)
    ins_entries.extend(json.loads(json.dumps(help_page.ask_entries(index, "Del Ask", "iask_panel.png", "Lib Char", "Del ")),
                                  object_pairs_hook=Obj))
    ins_entries.extend(json.loads(json.dumps(instr_help.entries(index)), object_pairs_hook=Obj))   # 2.6: HELP, on top
    add_toggle("Ins Help Toggle", *instr_help.HELP_TOGGLE, into=ins_entries)
    ins_tab = next(t for t in get(get(tui, "pageData"), "tabs") if get(t, "tabName") == INSTR_TAB)
    if len(get(ins_tab, "qlinkBoundsData")) != 4:
        sys.exit("INSTR: expected 4 Q-Link areas")
    put(ins_tab, "qlinkBoundsData", instr_page.BLOCK_RECTS + [instr_page.COL4_RECT])

    # SID (2.10): three knobs without the MPC's value text (it is drawn from letters, sid_page.py), the
    # pictures, one Q-Link zone per card, the taps; then the file list, the questions and the help on top
    sid_entries = tab_entries(SID_TAB)
    sid_entries[:] = [e for e in sid_entries if not isinstance(e, Obj)
                      or get(get(e, "componentData"), "name") in sid_page.KNOBS]
    if len(sid_entries) != 3:
        sys.exit("SID: expected 3 knobs, found %d" % len(sid_entries))
    s_def = copy.deepcopy(knob_def)
    put(s_def, "actions", [a for a in get(s_def, "actions") if get(a, "handler") != "Show Overlay"])
    kept = [ch for ch in get(s_def, "componentsData") if get(get(ch, "componentData"), "type") != "Label"
            or get(get(get(ch, "componentData"), "data"), "type") != "Value"]
    if len(kept) != len(get(s_def, "componentsData")) - 1:
        sys.exit("SID: the knob definition has no value text to remove")
    put(s_def, "componentsData", kept)
    defs.append(Obj([("key", "knobUni_sid"), ("value", s_def)]))
    for e in sid_entries:
        bnd = get(e, "bounds")
        x, y, w, h = (int(v) for v in get(bnd, "bounds").split())
        put(bnd, "bounds", "%d %d %d %d" % (sid_page.KNOB_X, sid_page.KNOB_Y[art.SLOT_Y.index(y)], w, h))
        put(get(e, "componentData"), "type", "knobUni_sid")
    sid_entries[:0] = json.loads(json.dumps(midi_page.under(index)), object_pairs_hook=Obj)      # 2.13: a MIDI file's captions, below the knobs
    sid_entries.extend(json.loads(json.dumps(sid_page.entries(index)), object_pairs_hook=Obj))
    for name, rect, param in sid_page.QLINK_ZONES:
        _x, _y, w, h = (int(v) for v in rect.split())
        z_def = copy.deepcopy(knob_def)
        put(z_def, "actions", [a for a in get(z_def, "actions") if get(a, "handler") == "Q-Link"])
        put(z_def, "componentsData", [child("area", "Image", Obj([("version", 2), ("imageType", "FilmStrip"),
                                                                 ("colour", "0"), ("image", "sid_tapcard.png"),
                                                                 ("numFrames", 1), ("handleName", "Data")]),
                                            "0 0 %d %d" % (w, h))])
        key = "sid_" + name.lower().replace(" ", "_")
        defs.append(Obj([("key", key), ("value", z_def)]))
        sid_entries.append(Obj([
            ("version", 2),
            ("componentData", Obj([("version", 1), ("name", name), ("type", key),
                                   ("data", Obj([("version", 1), ("handleName", "Data")]))])),
            ("handle remapping", Obj([("version", 1), ("map", [Obj([("key", "Data"),
                                                                    ("value", "Parameter %d" % index[param])])])])),
            ("bounds", Obj([("version", 1), ("acceptsHWFocus", "Yes"), ("showWhenDataModelInvalid", "Show"),
                            ("whenVisible", "Always"), ("boundsType", "Absolute"), ("bounds", rect)]))]))
    for tap in sid_page.TAPS:
        add_tap(sid_entries, *tap)
    add_list(sid_entries, "sid")
    sid_entries.extend(json.loads(json.dumps(sid_page.ask_entries(index)), object_pairs_hook=Obj))
    sid_entries.extend(json.loads(json.dumps(midi_page.saved(index)), object_pairs_hook=Obj))
    sid_entries.extend(json.loads(json.dumps(sid_help.entries(index)), object_pairs_hook=Obj))
    sid_entries.extend(json.loads(json.dumps(midi_page.help_entries(index)), object_pairs_hook=Obj))
    add_toggle("Sid Help Toggle", *sid_help.HELP_TOGGLE, into=sid_entries)
    sid_tab = next(t for t in get(get(tui, "pageData"), "tabs") if get(t, "tabName") == SID_TAB)
    if len(get(sid_tab, "qlinkBoundsData")) != 4:
        sys.exit("SID: expected 4 Q-Link areas")
    put(sid_tab, "qlinkBoundsData", [tracker_page.COL4_RECT] + sid_page.CARD_RECTS)

    # 1.3.6: every fader gets its own copy of the fader definition with its own
    # coloured runner strip (fader_<param>.png) and the taller fader component.
    def set_fader_strip(defn, image):
        for child in get(defn, "componentsData"):
            cdata = get(child, "componentData")
            if get(cdata, "type") == "Knob":
                put(get(cdata, "data"), "filmStrip", image)
                put(get(child, "bounds"), "bounds", "%d %d %d %d" % (art.FADER_X, art.FADER_Y, art.FADER_W, art.FADER_H))
    set_fader_strip(by_key["faderUni"], "fader_h_uni.png")
    faders = 0
    for param in art.FADER_COLOURS:
        new_key = "faderUni_" + param.lower()
        f_def = copy.deepcopy(by_key["faderUni"])
        set_fader_strip(f_def, "fader_%s.png" % param.lower())
        defs.append(Obj([("key", new_key), ("value", f_def)]))
        for tab in get(get(tui, "pageData"), "tabs"):
            for e in get(get(tab, "componentDefinition"), "componentsData"):
                if isinstance(e, Obj):
                    cdata = get(e, "componentData")
                    if get(cdata, "name") == param and get(cdata, "type") == "faderUni":
                        put(cdata, "type", new_key)
                        faders += 1
    if faders != len(art.FADER_COLOURS):
        sys.exit("expected %d faders, found %d" % (len(art.FADER_COLOURS), faders))

    # 2.2.1: on TRACKER and INSTR a push on the data wheel (or a double tap) opened the MPC's big
    # edit window for the focused knob, which only the Menu button closed again. Their knobs get
    # copies of the definitions without those two actions; the wheel still turns the value.
    defs_by = {get(d, "key"): d for d in defs}
    no_wheel = 0
    for e in trk_entries + ins_entries:
        if not isinstance(e, Obj):
            continue
        cdata = get(e, "componentData")
        typ = get(cdata, "type")
        if typ not in defs_by:
            continue
        acts = get(get(defs_by[typ], "value"), "actions")
        if not any(get(a, "handler") == "Show Overlay" for a in acts):
            continue
        new_key = typ + "_nowheel"
        if new_key not in defs_by:
            n_def = copy.deepcopy(get(defs_by[typ], "value"))
            put(n_def, "actions", [a for a in get(n_def, "actions") if get(a, "handler") != "Show Overlay"])
            d = Obj([("key", new_key), ("value", n_def)])
            defs.append(d)
            defs_by[new_key] = d
        put(cdata, "type", new_key)
        no_wheel += 1
    if no_wheel != 12:                                   # 2.8: with the 4 of the mixer
        sys.exit("expected 12 knobs without the edit window on TRACKER and INSTR, found %d" % no_wheel)

    # 1.3.5: the control names are graffiti painted into the backgrounds
    # (make_pixel_art.draw_captions), so the definitions lose their "Name" label.
    # The painted captions sit where these labels were: check that still holds.
    kind_of = {"knobUni": "knob", "knobBi": "knob", "knobUniMenu": "knob", "faderUni": "fader",
               "toggle": "toggle", "radio2": "radio", "radio4": "radio"}
    names_removed = 0
    for d in defs:
        key = get(d, "key")
        base = key.split("_")[0]
        try:
            comps = get(get(d, "value"), "componentsData")
        except KeyError:
            continue
        keep = []
        for child in comps:
            cdata = get(child, "componentData")
            if get(cdata, "type") == "Label" and get(get(cdata, "data"), "type") == "Name":
                bounds = tuple(int(v) for v in get(get(child, "bounds"), "bounds").split())
                if base not in kind_of or art.CAPTION_BOX[kind_of[base]] != bounds:
                    sys.exit("name label of %s at %s does not match make_pixel_art.CAPTION_BOX" % (key, bounds))
                names_removed += 1
                continue
            keep.append(child)
        comps[:] = keep

    # 2.3: MPE page (generated by the SDK, graphics from mpe_page.py): the three headings in MPC font
    # make way for painted ones - "MIDI SETTINGS" and "PERFORMANCE" are in mpe_panel.png, the title
    # "MPE" is its own picture, placed right after the panel.
    import mpe_page
    # 2.3: on the MPC the menus of the MPE page came up empty (Channels, Bend Range, Press / Slide
    # Dest). Their boxes keep only the Q-Link action: a tap banks the knobs to them and the value is
    # turned with the Q-Link.
    for key in ("mpeMenuBox", "mpeDest"):
        menu_box = by_key.get(key)
        if menu_box is None:
            sys.exit("MPE: no %s definition in the generated TUI.json" % key)
        put(menu_box, "actions", [a for a in get(menu_box, "actions") if get(a, "handler") == "Q-Link"])
        if len(get(menu_box, "actions")) != 1:
            sys.exit("MPE: expected one Q-Link action on %s" % key)
        for ch in get(menu_box, "componentsData"):       # no chevron: nothing opens any more
            if get(get(ch, "componentData"), "name") == "chevron":
                get(menu_box, "componentsData").remove(ch)
                break

    mpe_entries = tab_entries("MPE")
    headings = {"text MPE", "text MIDI Settings", "text MPE Performance"}
    before = len(mpe_entries)
    mpe_entries[:] = [e for e in mpe_entries if not isinstance(e, Obj)
                      or get(get(e, "componentData"), "name") not in headings]
    if before - len(mpe_entries) != len(headings):
        sys.exit("MPE: expected the %d generated headings, removed %d" % (len(headings), before - len(mpe_entries)))
    title = {"version": 2,
             "componentData": {"version": 1, "name": "title", "type": "Image",
                               "data": {"version": 2, "imageType": "Regular", "colour": "0", "image": "mpe_title.png"}},
             "handle remapping": {"version": 1, "map": []},
             "bounds": {"version": 1, "acceptsHWFocus": "No", "showWhenDataModelInvalid": "Show",
                        "whenVisible": "Always", "boundsType": "Absolute",
                        "bounds": "%d %d %d %d" % mpe_page.TITLE_BOUNDS}}
    panel_at = next(i for i, e in enumerate(mpe_entries)
                    if isinstance(e, Obj) and get(get(e, "componentData"), "name") == "panel")
    mpe_entries.insert(panel_at + 1, json.loads(json.dumps(title), object_pairs_hook=Obj))
    # 2.3: MPE monitor (what arrives from the MPC). Placed before the "MPE off" button, which must
    # take every tap in the dimmed area; the dither over it leaves it readable while MPE is off.
    off_at = next(i for i, e in enumerate(mpe_entries)
                  if isinstance(e, Obj) and get(get(e, "componentData"), "name") == "MPE off")
    mon = [("mon box", "mpemon_box.png", 1, None, mpe_page.MON_BOX),
           ("mon ch", "mpemon_ch.png", 17, "MPE Mon Ch", mpe_page.MON_CH),
           ("mon press", "mpemon_press.png", 17, "MPE Mon Press", mpe_page.MON_PRESS),
           ("mon slide", "mpemon_slide.png", 17, "MPE Mon Slide", mpe_page.MON_SLIDE)]
    for name, image, frames, param, rect in mon:
        if param is None:
            e = image_entry(name, image, 1, 0, *rect)
            e["componentData"]["data"] = {"version": 2, "imageType": "Regular", "colour": "0", "image": image}
            e["handle remapping"]["map"] = []
        else:
            e = image_entry(name, image, frames, index[param], *rect)
        mpe_entries.insert(off_at, json.loads(json.dumps(e), object_pairs_hook=Obj))
        off_at += 1

    out = os.path.join(PROJECT, "assets", "TUI.json")
    with open(out, "w", encoding="utf-8", newline="\n") as f:
        f.write(compact_json(tui) + "\n")
    print("wrote", os.path.relpath(out, ROOT), "with", 2 * len(METERS), "meter images on", MASTER_TAB,
          "the kit keymap on", DRUMS_TAB, "and", switches, "detent switches;",
          names_removed, "name labels replaced by painted captions;", faders, "faders with their own runner colour;",
          len(trk_entries), "entries on", TRACKER_TAB, ",", len(ins_entries), "on", INSTR_TAB, "and", len(sid_entries), "on", SID_TAB)


if __name__ == "__main__":
    main()
