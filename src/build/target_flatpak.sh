#!/bin/bash

if [ "$LOCAL_SOURCES" = true ]; then
    MANIFEST_FILE="build/dev.manufloso.sim_65c02.ci.yml"
else
    MANIFEST_FILE="flatpak/dev.manufloso.sim_65c02.yml"
fi

LOCAL_SOURCES="$LOCAL_SOURCES" MANIFEST_FILE="$MANIFEST_FILE" FORCE_CONFIGURE="$FORCE_CONFIGURE" DO_CLEAN="$DO_CLEAN" \
    python3 "$REPO_ROOT/src/build/flatpak_sync.py"

FLATPAK_BUILDER_ARGS=(
    --force-clean
    --delete-build-dirs
    --ccache
    --repo=build/flatpak-repo
    --compose-url-policy=full
    --mirror-screenshots-url=https://dl.flathub.org/media
)
if [ "$LOCAL_SOURCES" = true ] || [ ! -e /dev/fuse ]; then
    FLATPAK_BUILDER_ARGS+=(--disable-rofiles-fuse)
fi

rm -rf .flatpak-builder/build/*
flatpak-builder "${FLATPAK_BUILDER_ARGS[@]}" build/flatpak-build "$MANIFEST_FILE"
if [ -d build/flatpak-build/files/share/app-info/media ]; then
    ostree commit --repo=build/flatpak-repo --canonical-permissions --branch="screenshots/$(flatpak --default-arch)" build/flatpak-build/files/share/app-info/media
fi
mkdir -p output
flatpak build-bundle build/flatpak-repo output/dev.manufloso.sim_65c02.flatpak dev.manufloso.sim_65c02
echo "Flatpak bundle created at output/dev.manufloso.sim_65c02.flatpak"
echo "Run with: flatpak install --user output/dev.manufloso.sim_65c02.flatpak && flatpak run dev.manufloso.sim_65c02"

if command -v desktop-file-validate >/dev/null 2>&1; then
    desktop-file-validate flatpak/dev.manufloso.sim_65c02.desktop
fi
if command -v appstreamcli >/dev/null 2>&1; then
    appstreamcli validate --no-net flatpak/dev.manufloso.sim_65c02.metainfo.xml
fi

LINT_CMD=()
if flatpak info org.flatpak.Builder >/dev/null 2>&1; then
    LINT_CMD=(flatpak run --command=flatpak-builder-lint org.flatpak.Builder)
elif command -v flatpak-builder-lint >/dev/null 2>&1; then
    LINT_CMD=(flatpak-builder-lint)
fi

if [ ${#LINT_CMD[@]} -gt 0 ]; then
    if [ "$LOCAL_SOURCES" = false ]; then
        "${LINT_CMD[@]}" manifest "$MANIFEST_FILE"
    else
        echo "Skipping manifest lint in --local-sources mode ($MANIFEST_FILE uses local dir sources)."
    fi
    "${LINT_CMD[@]}" repo build/flatpak-repo
else
    echo "Warning: flatpak-builder-lint not found. Install org.flatpak.Builder: flatpak install flathub org.flatpak.Builder" >&2
fi

if [ "$DO_RUN" = true ]; then
    flatpak install -y --user --reinstall output/dev.manufloso.sim_65c02.flatpak
    flatpak run dev.manufloso.sim_65c02
fi
