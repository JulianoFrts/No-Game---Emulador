"""Read and write the WorldSvr server-data archive format."""

from hashlib import sha256
from pathlib import Path
import re
from tempfile import TemporaryDirectory


HEADER = b"# cabal-server-data-scp-v1"
DIGEST = re.compile(rb"[0-9a-f]{64}")
NAME = re.compile(r"[a-zA-Z_][a-zA-Z_0-9.]*")
ESCAPES = {"\\": "\\", "t": "\t", "r": "\r", "n": "\n"}


def unescape(field):
    def replace(match):
        if match[1] not in ESCAPES:
            raise ValueError("Invalid SCP field escape")
        return ESCAPES[match[1]]

    return re.sub(r"\\(.)?", replace, field)


def read_archive(path):
    header, _, body = Path(path).read_bytes().partition(b"\n")
    fields = header.split(b"\t")
    if (len(fields) != 3 or fields[0] != HEADER or not DIGEST.fullmatch(fields[1])
            or fields[2] != sha256(body).hexdigest().encode() or b"\0" in body
            or not body.endswith(b"\n")):
        raise ValueError(f"Invalid SCP header or checksum: {path}")
    rows = []
    section = None
    for line in body.decode("utf-8", errors="surrogateescape").split("\n"):
        line = line.removesuffix("\r")
        if not line:
            continue
        first, *values = line.split("\t")
        if first.startswith("["):
            section = first[1:-1]
            columns = values[1:]
            if (not first.endswith("]") or values[:1] != ["parent"]
                    or len(columns) > 128 or not all(NAME.fullmatch(key) for key in [section, *columns])
                    or len(set(columns)) != len(columns)):
                raise ValueError(f"Invalid SCP section: {path}")
            continue
        index = len(rows)
        if section is None or first != str(index) or len(values) != len(columns) + 1:
            raise ValueError(f"Invalid SCP row: {path}")
        parent = int(values[0])
        if (index == 0 and parent != -1) or (index > 0 and not 0 <= parent < index):
            raise ValueError(f"Invalid SCP parent: {path}")
        rows.append((section, parent, dict(zip(columns, map(unescape, values[1:])))))
    if not rows:
        raise ValueError(f"Empty SCP archive: {path}")
    return rows


def read_rows(path, tag):
    return [attrs for name, _, attrs in read_archive(path) if name == tag]


def write_archive(path, rows):
    def escape(value):
        return str(value).replace("\\", "\\\\").replace("\t", "\\t").replace("\r", "\\r").replace("\n", "\\n")

    lines = []
    previous = None
    for index, (name, parent, attrs) in enumerate(rows):
        section = (f"[{name}]", "parent", *attrs)
        if section != previous:
            lines.append("\t".join(section))
            previous = section
        lines.append("\t".join([str(index), str(parent), *map(escape, attrs.values())]))
    body = ("\n".join(lines) + "\n").encode("utf-8", errors="surrogateescape")
    header = b"\t".join([HEADER, b"0" * 64, sha256(body).hexdigest().encode()])
    target = Path(path)
    if target.suffix != ".scp":
        raise ValueError(f"Expected a .scp output: {path}")
    with TemporaryDirectory(dir=target.parent) as temp:
        candidate = Path(temp) / target.name
        candidate.write_bytes(header + b"\n" + body)
        read_archive(candidate)
        candidate.replace(target)
