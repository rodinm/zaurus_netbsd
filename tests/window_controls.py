"""Additional checks for python3 -m tests.home_key --windows."""
import re
import time

def exercise(key,inject,command,snapshot):
    def tabs():
        out=command("tmux -L pda list-windows -F 'TAB#{window_index}:#{window_active}'")
        return re.findall(r"^TAB(\d+:\d)",out,re.M)
    key("3",5)
    term=inject("focus")
    snapshot("term-main")
    assert tabs()==["1:1"]
    inject("495,14")
    time.sleep(1)
    snapshot("term-tabs")
    assert tabs()==["1:0","2:1"]
    inject("148,14")
    snapshot("term-first")
    assert tabs()==["1:1","2:0"]
    inject("606,14")
    snapshot("term-confirm")
    key("n")
    assert tabs()==["1:1","2:0"]
    inject("550,14")
    desktop=inject("focus")
    assert desktop!=term
    key("3",1)
    assert inject("focus")==term
    inject("606,14")
    key("y",1)
    assert tabs()==["1:1"]
    inject("606,14")
    inject("598,14")
    time.sleep(1)
    assert inject("focus")==desktop
    for launch in ["m","d","p1","1","5","4","l","u","b"]:
        for k in launch: key(k,3 if k=="m" else 1.6)
        app=inject("focus")
        snapshot("app-"+launch)
        assert app!=desktop,launch
        inject("568,23" if launch=="d" else "544,23")
        assert inject("focus")==desktop,launch
        for k in launch: key(k,1)
        assert inject("focus")==app,launch
        inject("617,23")
        assert inject("focus")==desktop,launch
        key("q")
    print("PASS window controls",flush=True)

def save_on_close(key,inject,command,snapshot):
    desktop=None
    def request():
        nonlocal desktop
        inject("home")
        inject("home")
        if desktop is None: desktop=inject("focus")
        key("x")
        key("y",1)
    def launch(keys):
        key("q")
        for k in keys: key(k,1.5)
        app=inject("focus")
        assert app!=desktop
        return app
    notes=launch("p1")
    key("n")
    key("tab")
    key("z")
    request()
    snapshot("draft")
    assert inject("focus")==notes
    key("s")
    snapshot("invalid")
    assert inject("focus")==notes
    for _ in range(2): key("tab")
    for k in "mytest": key(k)
    request()
    key("n")
    assert inject("focus")==notes
    request()
    inject("166,265")
    assert inject("focus")==desktop
    assert "record-ok" in command("grep -aq mytest /var/db/pda-personal.sqlite && echo record-'ok'")
    pen=launch("d")
    inject("300,216")
    request()
    assert inject("focus")==pen
    key("d")
    assert inject("focus")==desktop
    pocket=launch("u")
    for k in ["1","n","z","z","ret","a","b"]: key(k)
    request()
    snapshot("pocket-save")
    assert inject("focus")==pocket
    key("s",1)
    assert inject("focus")==desktop
    assert "file-ok" in command("grep -q ab /root/Pocket/zz && echo file-'ok'")
    key("q")
    print("PASS manager save, invalid draft, cancel and discard",flush=True)
