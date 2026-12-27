"""Add pictures to Kobo Home Assistant over USB without changing the active set."""
import argparse
import hashlib
from pathlib import Path
import shutil
import subprocess
import sys

DRIVE = Path("/Volumes/KOBOeReader")
SLOT = ".adds/kobrowser/v2"
EXTENSIONS = {".png", ".jpg", ".jpeg"}


def choose():
    # A native picker keeps the transfer offline and avoids exposing a web server.
    script = '''
    set picks to choose file with prompt "Add sleep images to Kobo" of type {"public.png","public.jpeg"} with multiple selections allowed
    set names to {}
    repeat with entryFile in picks
        set end of names to POSIX path of entryFile
    end repeat
    set AppleScript's text item delimiters to linefeed
    return names as text
    '''
    return [Path(name) for name in subprocess.check_output(
        ["/usr/bin/osascript", "-e", script], text=True).splitlines()]


def upload(drive, sources):
    slot = drive / SLOT
    folders = [drive / ".kobo/screensaver", slot / "sleep-images"]
    if not (drive / ".kobo").is_dir() or not slot.is_dir():
        raise ValueError("Connect a Kobo with Kobo Home Assistant installed and tap Connect.")
    if any(p.resolve() != p.absolute() for p in folders):
        raise ValueError("Unexpected storage link. Check the two image folders.")
    existing = {}
    for folder in folders:
        if folder.exists():
            for f in folder.iterdir():
                if f.is_symlink() or f.name.casefold() in existing:
                    raise ValueError("Check duplicate names or links in the image folders.")
                existing[f.name.casefold()] = f
    pending = {}
    skipped = 0
    for f in sources:
        if f.name.startswith(".") or f.suffix.lower() not in EXTENSIONS or not f.is_file() or f.is_symlink():
            raise ValueError(f"Choose a PNG or JPEG file: {f.name}")
        size = f.stat().st_size
        with f.open("rb") as stream:
            prefix = stream.read(8)
        magic = b"\x89PNG\r\n\x1a\n" if f.suffix.lower() == ".png" else b"\xff\xd8\xff"
        if size > 16*1024**2 or not prefix.startswith(magic):
            raise ValueError(f"Check file format or 16 MB limit: {f.name}")
        # sips reads metadata only. Qt checks decoding on the reader.
        if sys.platform == "darwin":
            info = subprocess.check_output(["/usr/bin/sips","-g","pixelWidth","-g","pixelHeight",str(f.resolve())],text=True)
            dims = [int(line.split()[-1]) for line in info.splitlines() if line.strip().startswith(("pixelWidth:", "pixelHeight:"))]
            if len(dims) != 2 or not 0 < dims[0]*dims[1] <= 12000000:
                raise ValueError(f"Check the 12 megapixel limit: {f.name}")
        key = f.name.casefold()
        digest = hashlib.sha256(f.read_bytes()).digest()
        if key in existing:
            old = existing[key]
            if old.stat().st_size != size or hashlib.sha256(old.read_bytes()).digest() != digest:
                raise ValueError(f"Name already used. Rename the new picture: {f.name}")
            skipped += 1
            continue
        existing[key] = f
        pending[f] = digest
    if not pending and not skipped:
        raise ValueError("Select at least one picture.")
    if sum(f.stat().st_size for f in pending) + 16*1024**2 > shutil.disk_usage(drive).free:
        raise ValueError("Insufficient free space.")
    folders[1].mkdir(exist_ok=True)
    for src, digest in pending.items():
        dest = folders[1] / src.name
        with dest.open("xb") as out:
            try:
                with src.open("rb") as stream:
                    shutil.copyfileobj(stream, out)
                out.flush()
                if hashlib.sha256(dest.read_bytes()).digest() != digest:
                    raise ValueError(f"Copy verification failed: {src.name}")
            except BaseException:
                dest.unlink(missing_ok=True)
                raise
    return len(pending), skipped


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("images", nargs="*", type=Path, help="PNG or JPEG files. Omit to open the Mac file picker.")
    args = parser.parse_args()
    try:
        added, skipped = upload(DRIVE, args.images or choose())
    except (OSError, ValueError, subprocess.CalledProcessError) as exc:
        sys.exit(str(exc))
    print(f"Added {added} images. Already on Kobo: {skipped}.")
    print("Eject, then choose Settings → Sleep & power → Sleep screen and save your choice.")
