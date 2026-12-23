"""Check both desktop catalogs and the public language switcher without a network."""
from functools import lru_cache
from html import unescape
from pathlib import Path
import re
from urllib.parse import unquote, urlsplit
from xml.etree import ElementTree

ROOT = Path(__file__).resolve().parents[3]
LIVE = ROOT / "outputs/FrayvuLive/src"
REC = ROOT / "outputs/QingFrame/src"
LANGUAGES = re.findall(r'\{L"(\w\w-\w\w)",\s*L"([^"]+)",', (LIVE / "language.hpp").read_text("utf-8"))
HAN = re.compile(r"[\u3400-\u9FFF]")
LITERAL = r'L"((?:\\.|[^"\\])*)"'
REPO = "https://github.com/fulingmiao/WinkNya"


def require(condition, message):
    if not condition:
        raise ValueError(message)


def keys_for(folder):
    files = list(folder.glob("*.cpp")) + list(folder.glob("*.hpp"))
    if folder == REC:
        files += [LIVE / name for name in ("language.hpp", "feedback.hpp", "gpu.cpp", "common.hpp")]
    keys = set()
    for path in files:
        cpp = path.read_text("utf-8")
        # Use the same literal escapes in the source and strings.tsv.
        keys.update(re.findall(r"(?<!\w)tr\(" + LITERAL + r"\)", cpp))
        # Constants passed to tr() when selected, not at static initialization.
        if path.name in ("focus.cpp", "openxml.cpp"):
            keys.update(re.findall(r"constexpr auto (?:invalid|problem|mediaProblem)\s*=\s*" + LITERAL, cpp))
        if path.name in ("storage.cpp", "views.cpp"):
            for group in re.findall(r"\b(?:modes|qualityNames|corners|sizes|borders)\[\]\s*=\s*\{([^}]+)\}", cpp):
                keys.update(re.findall(LITERAL, group))
    return {key for key in keys if HAN.search(key)}


def catalog(folder):
    table = {}
    resource = folder / "strings.tsv"
    require('103 RCDATA "src\\\\strings.tsv"' in (folder / "app.rc").read_text("utf-8"), resource)
    for n, line in enumerate(resource.read_text("utf-8").splitlines(), 1):
        row = tuple(s.replace(r"\s", " ") for s in line.split("\t"))
        where = f"{resource}:{n}"
        require(len(row) == len(LANGUAGES), f"{where} wrong number of columns")
        require(row[0] not in table, f"{where} duplicate key {row[0]!r}")
        require(not re.search(r"\\(?![ns])|\0|\ufffd", line), f"{where} invalid escape or character")
        for (locale, _), value in zip(LANGUAGES, row):
            require(value.strip(), f"{where} empty {locale} translation")
            if not locale.startswith(("zh-", "ja-")):
                require(not HAN.search(value), f"{where} untranslated {locale} text")
        table[row[0]] = row
    keys = keys_for(folder)
    require(keys == set(table), f"{resource} missing {sorted(keys-table.keys())}, unused {sorted(table.keys()-keys)}")
    return table


@lru_cache(maxsize=None)
def entries(directory):
    return {entry.name for entry in directory.iterdir()}


def local_link(page, href):
    link = urlsplit(unescape(href))
    if link.scheme or not link.path:
        return
    target = page.parent
    for part in Path(unquote(link.path)).parts:
        if part == "..":
            require(target != ROOT, f"{page} path outside repository {href}")
            target = target.parent
        else:
            # Windows can open a miscapitalized filename. GitHub cannot.
            require(part in entries(target), f"{page} invalid link {href}")
            target = target / part
    require(target.is_file() and ROOT in target.resolve().parents, f"{page} invalid path {href}")


def readmes():
    files = {}
    for locale, name in LANGUAGES:
        suffix = locale if locale in ("zh-TW", "pt-BR") else locale[:2]
        files[name] = ROOT / ("README.md" if locale == "zh-CN" else f"docs/README.{suffix}.md")
    versions = (LIVE / "feedback.hpp").read_text("utf-8")
    downloads = {}
    for app, product, prefix in [("recorder", "WinkNya", "v"), ("live", "WinkNyaLive", "live-v")]:
        version = re.search(app + r'Version\[\]=L"([\d.]+)"', versions)[1]
        downloads[app] = f"{REPO}/releases/download/{prefix}{version}/{product}-{version}-x64"
    for current, path in files.items():
        doc = path.read_text("utf-8")
        require(not re.search(r"\{[a-z]+\}|\ufffd", doc), f"{path} unresolved translation")
        links = {unescape(name).replace("\xa0", " "): href for href, name in
                 re.findall(r'<a href="([^"]+\.md)">([^<]+)</a>', doc)}
        for name, target in files.items():
            if current == name:
                active = unescape(doc).replace("\xa0", " ")
                require(f"<strong>{name}</strong>" in active, f"{path} active language")
            else:
                require((path.parent / links.get(name, "")).resolve() == target, f"{path} link to {name}")
        for url in re.findall(r'(?:href|src|srcset)="([^"]+)"|\]\(([^)]+)\)', doc):
            local_link(path, url[0] or url[1])
        for app, base in downloads.items():
            require(f"]({base}.sha256)" in doc and f"]({base}.msi)" in doc, f"{path} {app} downloads")
            badge = re.search(r'<a href="' + re.escape(base) + r'\.msi"><img src="([^"]+)"', doc)
            require(badge is not None, f"{path} {app} download button")
            svg = ElementTree.parse(path.parent / badge[1])
            label = "".join(svg.getroot().itertext())
            require(base.split("-")[-2] in label, f"{path} {app} badge version")
    return len(files)


if __name__ == "__main__":
    require(len(LANGUAGES) == len(set(LANGUAGES)) == 12, "Unexpected language list")
    live, recorder = catalog(LIVE), catalog(REC)
    shared = live.keys() & recorder.keys()
    for key in shared:
        require(live[key] == recorder[key], f"Shared translation differs for {key!r}")
    pages = readmes()
    print(f"PASS {len(recorder)} recorder and {len(live)} Live keys, {len(shared)} shared, "
          f"{pages} pages and {pages*(pages-1)} language links")
