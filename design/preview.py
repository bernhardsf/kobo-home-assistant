"""Create a local, offline preview preloaded with a supplied tab file."""
import argparse
import json
from pathlib import Path

HERE = Path(__file__).resolve().parent
SLOT = '<script type="application/json" id="initial-tabs"></script>'


def generate(source, target):
    if source.stat().st_size > 65536:
        raise ValueError("Choose a JSON file up to 64 KiB.")
    # Prevent a closing script tag inside a label from ending the JSON block.
    data = json.loads(source.read_text(encoding="utf-8-sig"))
    if not isinstance(data, dict) or data.keys() - {"version", "tabs", "first", "includeViews"}:
        raise ValueError("Use a navigation file, never a full reader profile.")
    if not isinstance(data.get("tabs"), list) or any(
        not isinstance(tab, dict) or tab.keys() - {"name", "path", "icon", "section"}
        for tab in data["tabs"]
    ):
        raise ValueError("Expected a list of tab definitions.")
    payload = json.dumps(data, ensure_ascii=True, allow_nan=False)
    payload = payload.replace("<", r"\u003c")
    page = (HERE / "index.html").read_text(encoding="utf-8")
    if page.count(SLOT) != 1:
        raise ValueError("Missing preview slot")
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text(page.replace(SLOT, SLOT.replace("</script>", payload + "</script>")), encoding="utf-8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("file", type=Path)
    args = parser.parse_args()
    output = HERE.parent / ".local" / "tabs-preview.html"
    generate(args.file, output)
    print(output)
