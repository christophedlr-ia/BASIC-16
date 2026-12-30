#!/usr/bin/env python3
"""IDE16 in a terminal of Linux: a pseudo-terminal that understands what
IDE16 writes (positions, colors, text). Prints its screens.
   term.py IDE16"""
import fcntl, os, pty, re, select, struct, sys, termios, time

COLS, ROWS = 100, 30
pid, fd = pty.fork()
if pid == 0:
    time.sleep(0.2)                     # (the size is set first)
    os.execv(sys.argv[1], [sys.argv[1], "-INI:/dev/null"])
size = lambda c, r: fcntl.ioctl(fd, termios.TIOCSWINSZ,
                                struct.pack("HHHH", r, c, 0, 0))
size(COLS, ROWS)
grid = [[" "] * 200 for _ in range(60)]
cur = [0, 0]
modes = set()
rest = ""
other = []

def feed(text):
    global rest
    text = rest + text
    pos = 0
    for m in re.finditer(r"\x1b\[(\??)([0-9;]*)([A-Za-z])|([^\x1b])", text):
        if m.start() != pos:
            break
        pos = m.end()
        if m.group(4):
            grid[cur[0]][cur[1]] = m.group(4)
            cur[1] += 1
        elif m.group(3) == "H":
            y, x = m.group(2).split(";")
            cur[:] = [int(y) - 1, int(x) - 1]
        elif m.group(3) in "hl":
            (modes.add if m.group(3) == "h" else modes.discard)(m.group(2))
        elif m.group(3) not in "mJ":
            other.append(m.group(0))
    rest = text[pos:]

raw = b""
def read(quiet=0.15):
    global raw
    while select.select([fd], [], [], quiet)[0]:
        try:
            raw += os.read(fd, 65536)
        except OSError:
            return False
        try:
            text, raw = raw.decode("utf-8"), b""
        except UnicodeDecodeError as e:
            text, raw = raw[:e.start].decode("utf-8"), raw[e.start:]
        feed(text)
    return True

def send(title, keys, rows=ROWS):
    os.write(fd, keys)
    read()
    print("==", title)
    for l in grid[:rows]:
        print("".join(l[:COLS]).rstrip())

read(0.5)
send("start", b"")
print("cursor", "shown" if "25" in modes else "hidden",
      "- mouse", "on" if "1006" in modes else "off")
send("Alt+F", b"\x1bf")
send("Down", b"\x1b[B\x1bOB")
send("Esc; F6", b"\x1b")
send("F6", b"\x1b[17~")
send("Ctrl+F8, Up", b"\x1b[19;5~\x1b[A\x1b[1;1A\r")
x = lambda b, x, y, c: ("\x1b[<%d;%d;%d%s" % (b, x + 1, y + 1, c)).encode()
send("a click on Help", x(0, 94, 0, "M") + x(0, 94, 0, "m"))
send("Keys", b"K")
send("the wheel", x(65, 50, 12, "M"))
size(90, 26)
grid = [[" "] * 200 for _ in range(60)]
send("90 x 26", b"", 26)
os.write(fd, b"\x1b\x1bx")              # Alt+X: nothing
read()
os.write(fd, b"\x1bfx")                 # File, Exit
read(0.5)
_, status = os.waitpid(pid, 0)
print("== end", os.waitstatus_to_exitcode(status), "modes left:",
      sorted(modes), "not understood:", other)
