"""Verify the offline launcher guide uses real owner edits and ships without the parent tree."""
from pathlib import Path
from tempfile import TemporaryDirectory
import hashlib
import json

import launcher_buglog as guide


def unpack(raw):
    line = raw.decode("ascii").splitlines()[1]
    assert line.startswith("window.GOTVR_BUGLOG = ") and line.endswith(";")
    data = json.loads(line.split(" = ", 1)[1][:-1])
    assert data["revision"] == hashlib.sha256(data["text"].encode("utf-8")).hexdigest()
    return data


with TemporaryDirectory() as td:
    home = Path(td)
    root = home / "GPTHANDOFF/build/job/source"
    ui = home / "package/ui"
    ui.mkdir(parents=True)
    (root / "launcher/ui").mkdir(parents=True)
    (root / "docs").mkdir()
    live = home / "docs/GIT-BUGLOG.txt"
    live.parent.mkdir()
    mirror = root / "docs/GIT-BUGLOG.txt"
    mirror.write_text("old", encoding="utf-8")
    one = "A test\n- </script><b>literal & \"plain\"</b>\n- \u3042\n"
    live.write_bytes(one.replace("\n", "\r\n").encode("utf-8-sig"))
    original = live.read_bytes()
    raw = guide.build(ui, root=root).read_bytes()
    assert live.read_bytes() == original and unpack(raw)["text"] == one
    assert b"<" not in raw and b"&" not in raw
    live.write_text("new note", encoding="utf-8")
    changed = guide.build(ui, root=root).read_bytes()
    assert unpack(changed)["revision"] != unpack(raw)["revision"]
    assert unpack(changed)["text"] == "new note"
    # A standalone checkout must not read a similarly named file in a home directory.
    other = home / "standalone"
    (other / "launcher/ui").mkdir(parents=True)
    (other / "launcher/ui" / guide.NAME).write_bytes(changed)
    assert guide.build(ui, root=other).read_bytes() == changed
    assert guide.build(ui, source=mirror, root=other).read_bytes() == guide.encoded("old")
    for bad in (" ", "\0"):
        try:
            guide.encoded(bad)
        except ValueError:
            continue
        raise AssertionError("Empty or binary input replaced the page")
print("First-run buglog updates, revision, standalone fallback, UTF-8 and literal text PASS")
