#!/usr/bin/env python3
import datetime
import json
import os
import re
import shutil
import subprocess
import sys
import time
import urllib.request

REPO = "ManuFlosoYT/65c02-SIM"
API_BASE = f"https://api.github.com/repos/{REPO}"
METAINFO_PATH = "flatpak/dev.manufloso.sim_65c02.metainfo.xml"
MANIFEST_SRC_PATH = "flatpak/dev.manufloso.sim_65c02.yml"
GH_CACHE_PATH = "build/.flatpak-gh-cache.json"
GH_CACHE_TTL_SEC = 600


def load_gh_cache(bypass_cache):
    if bypass_cache or not os.path.isfile(GH_CACHE_PATH):
        return {}
    try:
        with open(GH_CACHE_PATH, "r", encoding="utf-8") as f:
            return json.load(f)
    except (OSError, json.JSONDecodeError):
        return {}


def save_gh_cache(cache):
    try:
        os.makedirs(os.path.dirname(GH_CACHE_PATH), exist_ok=True)
        with open(GH_CACHE_PATH, "w", encoding="utf-8") as f:
            json.dump(cache, f, indent=2)
    except OSError:
        pass


def gh_headers():
    headers = {
        "User-Agent": "65c02-SIM-build",
        "Accept": "application/vnd.github+json",
    }
    token = os.environ.get("GITHUB_TOKEN") or os.environ.get("GH_TOKEN")
    if token:
        headers["Authorization"] = f"Bearer {token}"
    return headers


def gh_get(url):
    req = urllib.request.Request(url, headers=gh_headers())
    with urllib.request.urlopen(req, timeout=15) as resp:
        return json.loads(resp.read().decode("utf-8"))


def git_out(args):
    return subprocess.check_output(args, text=True, stderr=subprocess.DEVNULL).strip()


def parse_module_sources(lines, module_name):
    mod_idx = next(
        (i for i, l in enumerate(lines) if re.match(rf"^  - name:\s*{re.escape(module_name)}\b", l)),
        None,
    )
    if mod_idx is None:
        return []

    sources_idx = None
    for i in range(mod_idx + 1, len(lines)):
        if re.match(r"^  - name:", lines[i]):
            break
        if re.match(r"^    sources:\s*(?:#.*)?$", lines[i]):
            sources_idx = i
            break
    if sources_idx is None:
        return []

    sources_end = len(lines)
    for i in range(sources_idx + 1, len(lines)):
        stripped = lines[i].strip()
        if not stripped or stripped.startswith("#"):
            continue
        if len(lines[i]) - len(lines[i].lstrip(" ")) < 6:
            sources_end = i
            break

    starts = [i for i in range(sources_idx + 1, sources_end) if re.match(r"^      - ", lines[i])]
    items = []
    for idx, start in enumerate(starts):
        end = starts[idx + 1] if idx + 1 < len(starts) else sources_end
        while end > start + 1 and (lines[end - 1].strip() == "" or re.match(r"^ {0,6}#", lines[end - 1])):
            end -= 1
        items.append((start, end, "".join(lines[start:end])))
    return items


def update_metainfo(tag):
    version = tag.lstrip("v") or "0.0.0"
    today = datetime.date.today().isoformat()
    with open(METAINFO_PATH, "r", encoding="utf-8") as f:
        xml = f.read()

    new_releases = f'  <releases>\n    <release version="{version}" date="{today}"/>\n  </releases>'
    pattern = re.compile(r"[ \t]*<(?:releases>.*?</releases>|releases\s*/>)", re.DOTALL)
    if pattern.search(xml):
        updated = pattern.sub(lambda _m: new_releases, xml, count=1)
    else:
        updated = xml.replace("</component>", f"{new_releases}\n</component>", 1)

    with open(METAINFO_PATH, "w", encoding="utf-8") as f:
        f.write(updated)


def replace_sim_sources(yml_text, replacement_block):
    lines = yml_text.splitlines(keepends=True)
    items = parse_module_sources(lines, "sim_65c02")
    if not items:
        raise RuntimeError("Could not find 'sim_65c02' sources in Flatpak manifest")

    matched = [
        (s, e)
        for s, e, text in items
        if f"github.com/{REPO.lower()}" in text.lower()
        or (re.search(r"^\s*-\s*type:\s*dir\b", text, re.M) and re.search(r"^\s*path:\s*\.\.\s*$", text, re.M))
    ]
    if not matched:
        raise RuntimeError("Could not find 65c02-SIM or local dir source entries in 'sim_65c02'")

    first_start, last_end = matched[0][0], matched[-1][1]
    while first_start > 0 and re.match(r"^ {6}#", lines[first_start - 1]):
        first_start -= 1
    for s, e, text in items:
        if first_start <= s < last_end and (s, e) not in matched:
            raise RuntimeError(f"Unexpected source inside 65c02-SIM block:\n{text}")

    if not replacement_block.endswith("\n"):
        replacement_block += "\n"
    return "".join(lines[:first_start]) + replacement_block + "".join(lines[last_end:])


def resolve_from_github(bypass_cache):
    cache = load_gh_cache(bypass_cache)
    if (resolved := cache.get("resolved")) and (time.time() - resolved.get("ts", 0)) < GH_CACHE_TTL_SEC:
        return resolved["tag"], resolved["master_commit"]

    tags = gh_get(f"{API_BASE}/tags?per_page=1")
    if not tags:
        raise RuntimeError("No tags found on GitHub")

    tag = tags[0]["name"]
    master_commit = tags[0]["commit"]["sha"]

    cache = load_gh_cache(bypass_cache)
    cache["resolved"] = {
        "ts": time.time(),
        "tag": tag,
        "master_commit": master_commit,
    }
    save_gh_cache(cache)

    return tag, master_commit


def resolve_offline():
    try:
        tag = git_out(["git", "describe", "--tags", "--abbrev=0"])
        master_commit = git_out(["git", "rev-list", "-n", "1", tag])
    except subprocess.CalledProcessError:
        tag = "v0.0.0"
        master_commit = git_out(["git", "rev-parse", "HEAD"])
    return tag, master_commit


def main():
    manifest_out_path = os.environ["MANIFEST_FILE"]
    local_sources = os.environ.get("LOCAL_SOURCES") == "true"
    bypass_gh_cache = os.environ.get("FORCE_CONFIGURE") == "true" or os.environ.get("DO_CLEAN") == "true"

    with open(MANIFEST_SRC_PATH, "r", encoding="utf-8") as f:
        manifest_text = f.read()

    if local_sources:
        try:
            tag = git_out(["git", "describe", "--tags", "--abbrev=0"])
        except subprocess.CalledProcessError:
            tag = "v0.0.0"
        update_metainfo(tag)
        local_block = (
            "      - type: dir\n"
            "        path: ..\n"
            "        skip:\n"
            "          - build\n"
            "          - build_win\n"
            "          - emsdk_local\n"
            "          - .ccache\n"
            "          - output\n"
            "          - .flatpak-builder\n"
        )
        os.makedirs(os.path.dirname(manifest_out_path), exist_ok=True)
        with open(manifest_out_path, "w", encoding="utf-8") as f:
            f.write(replace_sim_sources(manifest_text, local_block))
        shutil.copyfile("flatpak/python3-modules.yml", os.path.join(os.path.dirname(manifest_out_path), "python3-modules.yml"))
        print(f"Prepared local-sources manifest {manifest_out_path} (metainfo version {tag.lstrip('v')})")
    else:
        try:
            tag, master_c = resolve_from_github(bypass_gh_cache)
        except Exception as exc:
            print(f"Warning: GitHub API lookup failed ({exc}); falling back to local git.", file=sys.stderr)
            tag, master_c = resolve_offline()

        update_metainfo(tag)
        remote_block = (
            "      - type: git\n"
            f"        url: https://github.com/{REPO}.git\n"
            f"        tag: {tag}\n"
            f"        commit: {master_c}\n"
            "        disable-lfs: true\n"
            "        x-checker-data:\n"
            "          type: git\n"
            "          tag-pattern: ^v([\\d.]+)$\n"
            "          is-main-source: true\n"
        )
        updated_manifest = replace_sim_sources(manifest_text, remote_block)
        with open(manifest_out_path, "w", encoding="utf-8") as f:
            f.write(updated_manifest)
        print(f"Updated {manifest_out_path} and {METAINFO_PATH} for {tag} (master={master_c[:8]})")


if __name__ == "__main__":
    main()
