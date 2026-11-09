#!/usr/bin/env python3
"""Build a minimal Ubuntu 22.04 x86_64 sysroot from .deb packages, on any host.

Matches the SDK's linux-amd64 release: jammy's glibc 2.35 plus libstdc++ 13 from
the ubuntu-toolchain-r PPA. Only the compile/link closure is unpacked; the
game's other shared-library needs are resolved on the player's machine.

Package hashes are checked against the repository indexes, which are fetched
over HTTPS. Windows has no reliable symlinks, so links are stored as copies.

    python -I scripts/make_linux_sysroot.py tools/linux-sysroot
"""
import argparse
import gzip
import hashlib
import io
import json
import posixpath
import shutil
import sys
import tarfile
import urllib.request
from pathlib import Path, PurePosixPath

UBUNTU = "https://archive.ubuntu.com/ubuntu"
PPA = "https://ppa.launchpadcontent.net/ubuntu-toolchain-r/test/ubuntu"
INDEXES = [
    (UBUNTU, "jammy", "main"),
    (UBUNTU, "jammy-updates", "main"),
    (PPA, "jammy", "main"),
]
PACKAGES = [
    "libc6", "libc6-dev", "linux-libc-dev", "libcrypt1", "libcrypt-dev",
    "libgcc-s1", "libgcc-13-dev", "libstdc++6", "libstdc++-13-dev",
]
KEEP = ("lib/", "lib64/", "usr/include/", "usr/lib/", "usr/lib64/")
SKIP_SUFFIX = (".py", ".pyc")


def fetch(url):
    request = urllib.request.Request(url, headers={"User-Agent": "pvz-sysroot/1"})
    with urllib.request.urlopen(request, timeout=120) as response:
        return response.read()


def version_key(version):
    """Enough of dpkg ordering to choose the newest candidate in these indexes."""
    epoch, _, rest = version.rpartition(":")
    parts, token, digit = [], "", None
    for char in rest:
        is_digit = char.isdigit()
        if digit is not None and is_digit != digit:
            parts.append(int(token) if digit else token)
            token = ""
        token, digit = token + char, is_digit
    if token:
        parts.append(int(token) if digit else token)
    return int(epoch or 0), [(isinstance(p, int), p) for p in parts]


def load_index():
    best = {}
    for base, suite, component in INDEXES:
        url = f"{base}/dists/{suite}/{component}/binary-amd64/Packages.gz"
        print("index", url, flush=True)
        for stanza in gzip.decompress(fetch(url)).decode("utf-8").split("\n\n"):
            fields = {}
            for line in stanza.splitlines():
                if line and not line[0].isspace() and ":" in line:
                    key, value = line.split(":", 1)
                    fields[key] = value.strip()
            if "Package" not in fields:
                continue
            fields["_base"] = base
            current = best.get(fields["Package"])
            if not current or version_key(fields["Version"]) > version_key(current["Version"]):
                best[fields["Package"]] = fields
    return best


def read_deb_data(data):
    if data[:8] != b"!<arch>\n":
        raise ValueError("not a .deb archive")
    offset = 8
    while offset + 60 <= len(data):
        header = data[offset:offset + 60]
        name = header[:16].decode().strip().rstrip("/")
        size = int(header[48:58])
        body = data[offset + 60:offset + 60 + size]
        if name.startswith("data.tar"):
            return name, body
        offset += 60 + size + (size & 1)
    raise ValueError("data member missing from .deb")


def safe_relative(name):
    path = PurePosixPath(name.removeprefix("./"))
    if path.is_absolute() or ".." in path.parts or not path.parts:
        return None
    text = path.as_posix()
    return text if text.startswith(KEEP) and not text.endswith(SKIP_SUFFIX) else None


def unpack(data, output, links):
    name, body = read_deb_data(data)
    mode = {"data.tar.zst": "r:zst", "data.tar.xz": "r:xz", "data.tar.gz": "r:gz"}[name]
    with tarfile.open(fileobj=io.BytesIO(body), mode=mode) as archive:
        for member in archive:
            relative = safe_relative(member.name)
            if relative is None:
                continue
            if member.issym():
                links[relative] = posixpath.normpath(
                    posixpath.join(posixpath.dirname(relative), member.linkname)
                ) if not member.linkname.startswith("/") else member.linkname.lstrip("/")
            elif member.islnk():
                links[relative] = member.linkname.removeprefix("./")
            elif member.isfile():
                target = output / relative
                target.parent.mkdir(parents=True, exist_ok=True)
                with archive.extractfile(member) as source, open(target, "wb") as sink:
                    shutil.copyfileobj(source, sink)


def resolve_links(output, links):
    """Copy link targets into place; chains settle over repeated passes."""
    pending = dict(links)
    root = output.resolve()
    while pending:
        progressed = False
        for link, target in list(pending.items()):
            source = (output / target).resolve()
            if not source.is_relative_to(root):
                del pending[link]
                continue
            if target in pending or not source.exists():
                continue
            destination = output / link
            destination.parent.mkdir(parents=True, exist_ok=True)
            if source.is_dir():
                shutil.copytree(source, destination, dirs_exist_ok=True)
            else:
                shutil.copy2(source, destination)
            del pending[link]
            progressed = True
        if not progressed:
            break
    for link, target in sorted(pending.items()):
        print(f"unresolved link {link} -> {target}", file=sys.stderr)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    arguments = parser.parse_args()
    if arguments.output.exists():
        parser.error(f"{arguments.output} already exists; remove it to rebuild")
    index = load_index()
    temporary = arguments.output.with_name(arguments.output.name + ".partial")
    if temporary.exists():
        shutil.rmtree(temporary)
    temporary.mkdir(parents=True)
    links, manifest = {}, []
    for package in PACKAGES:
        fields = index[package]
        url = f"{fields['_base']}/{fields['Filename']}"
        print("package", package, fields["Version"], flush=True)
        data = fetch(url)
        digest = hashlib.sha256(data).hexdigest()
        if digest != fields["SHA256"]:
            raise SystemExit(f"SHA256 mismatch for {url}")
        unpack(data, temporary, links)
        manifest.append({"package": package, "version": fields["Version"], "sha256": digest})
    resolve_links(temporary, links)
    (temporary / "sysroot.lock.json").write_text(json.dumps(manifest, indent=2) + "\n")
    temporary.rename(arguments.output)
    print("sysroot ready:", arguments.output)


if __name__ == "__main__":
    main()
