# Windows: real REAPER, old release -> project -> new release -> "Update now" while playing.
#   run.py <reaper.exe> <old setup.exe> <new setup.exe> <core dll> <core asset name> <work dir>
import ctypes, os, pathlib, subprocess, sys, time
from ctypes import wintypes
reaper, old, new, core, asset, work = sys.argv[1:7]
here = pathlib.Path(__file__).parent
work = pathlib.Path(work); work.mkdir(parents=True, exist_ok=True)
u = ctypes.windll.user32
u.SetProcessDPIAware()

def shot(name):
    subprocess.run(["powershell", "-NoProfile", "-Command",
        "Add-Type -A System.Windows.Forms,System.Drawing; $b=[Windows.Forms.Screen]::PrimaryScreen.Bounds; $i=New-Object Drawing.Bitmap $b.Width,$b.Height;"
        f"[Drawing.Graphics]::FromImage($i).CopyFromScreen(0,0,0,0,$i.Size); $i.Save('{work / name}')"])

def describe():             # what is on the screen, for the log
    for h, title, cls in windows():
        if title and cls not in ("Progman", "Shell_TrayWnd"):
            print("  window:", repr(title), cls, [c[1] for c in windows(h) if c[1]][:14], flush=True)

def answer():               # REAPER's own questions on a fresh install
    wanted = ["&Yes"], ["Still Evaluating", "OK", "&OK", "Close", "Cancel", "&No"]
    for h, title, cls in windows():
        if cls != "#32770": continue
        buttons = [c for c in windows(h) if c[2] == "Button"]
        for name in wanted[0 if "Portable" in title else 1]:
            hit = [b for b in buttons if b[1] == name]
            if hit:
                print("  answering", repr(title), "with", name, flush=True)
                u.PostMessageW(hit[0][0], 0x00F5, 0, 0)
                break

def install(setup): subprocess.run([setup, "/VERYSILENT", "/SUPPRESSMSGBOXES", "/NORESTART"], check=True)

def windows(parent=None):
    found = []
    cb = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)(lambda h, _: found.append(h) or True)
    u.EnumWindows(cb, 0) if parent is None else u.EnumChildWindows(parent, cb, 0)
    def text(f, h): b = ctypes.create_unicode_buffer(300); f(h, b, 300); return b.value
    return [(h, text(u.GetWindowTextW, h), text(u.GetClassNameW, h)) for h in found if u.IsWindowVisible(h)]

env = dict(os.environ, HR_DIR=str(work).replace("\\", "/"), HR_SF2=str((here.parent / "assets/sine.sf2").resolve()),
           SFTP_RELEASE_API="http://127.0.0.1:8765/latest",
           HR_OK=os.environ["LOCALAPPDATA"].replace("\\", "/") + "/SF Tune Player/cores/core-99.0.0.dll.ok")

def start(script): return subprocess.Popen([reaper, "-nosplash", "-newinst", str(here / script)], env=env)

install(old)
p = start("make_project.lua")
for i in range(90):
    time.sleep(1)
    answer()
    if i in (5, 20, 60): print(f"after {i} s"); describe(); shot(f"make{i}.png")
    if (work / "song.rpp").exists(): time.sleep(3); break
p.kill(); p.wait()
print((work / "make.log").read_text() if (work / "make.log").exists() else "no make.log")

install(new)
server = subprocess.Popen([sys.executable, str(here.parent / "release_server.py"), core, asset, "99.0.0", "8765"])
p = start("update.lua")
clicked = False
for i in range(120):
    time.sleep(1)
    answer()
    if i in (6, 15, 40): print(f"after {i} s"); describe(); shot(f"update{i}.png")
    if (work / "click").exists() and not clicked:
        clicked = True
        shot("before.png")
        for h, title, _ in windows():
            if "SF Tune Player" not in title: continue
            juce = [c for c in windows(h) if c[2].startswith("JUCE")]
            print(title, juce)
            if not juce: continue
            u.SetForegroundWindow(h); time.sleep(.3)
            r = wintypes.RECT(); u.GetWindowRect(juce[0][0], ctypes.byref(r)); print("editor", r.left, r.top, r.right, r.bottom)
            u.SetCursorPos(r.right - 67, r.top + 22); time.sleep(.3)
            u.mouse_event(2, 0, 0, 0, 0); time.sleep(.1); u.mouse_event(4, 0, 0, 0, 0)
            break
    if (work / "shot").exists() and not (work / "after.png").exists(): shot("after.png")
    if (work / "done").exists() or p.poll() is not None: break
print("REAPER still running:", p.poll() is None)
shot("end.png")
if p.poll() is None: p.kill()
server.kill()
result = (work / "update.log").read_text() if (work / "update.log").exists() else "no update.log"
print(result)
sys.exit(0 if "ALL PASSED" in result else 1)
