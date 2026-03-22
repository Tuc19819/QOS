#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

clone_repo() {
  local url="$1"
  local dest="$2"

  if [ -d "$dest/.git" ] || [ -f "$dest/.git" ]; then
    printf 'SKIP %s\n' "$dest"
    return 0
  fi

  printf 'CLONE %s -> %s\n' "$url" "$dest"
  git clone --depth 1 "$url" "$dest"
}

download_file() {
  local url="$1"
  local dest="$2"

  if [ -f "$dest" ]; then
    printf 'SKIP %s\n' "$dest"
    return 0
  fi

  printf 'FETCH %s -> %s\n' "$url" "$dest"
  curl -L "$url" -o "$dest"
}

mkdir -p \
  "$ROOT_DIR/freebsd" \
  "$ROOT_DIR/haiku" \
  "$ROOT_DIR/newton" \
  "$ROOT_DIR/archy" \
  "$ROOT_DIR/window-managers" \
  "$ROOT_DIR/darwin" \
  "$ROOT_DIR/templeos" \
  "$ROOT_DIR/debian"

clone_repo "https://github.com/freebsd/freebsd-src" "$ROOT_DIR/freebsd/freebsd-src"
clone_repo "https://github.com/haiku/haiku" "$ROOT_DIR/haiku/haiku"
clone_repo "https://github.com/newtonresearch/newton-framework" "$ROOT_DIR/newton/newton-framework"
clone_repo "https://github.com/davelab6/archy" "$ROOT_DIR/archy/archy"
clone_repo "https://github.com/i3/i3" "$ROOT_DIR/window-managers/i3"
clone_repo "https://github.com/baskerville/bspwm" "$ROOT_DIR/window-managers/bspwm"
clone_repo "https://github.com/danakj/openbox" "$ROOT_DIR/window-managers/openbox"
clone_repo "https://github.com/fluxbox/fluxbox" "$ROOT_DIR/window-managers/fluxbox"
clone_repo "https://github.com/fvwmorg/fvwm" "$ROOT_DIR/window-managers/fvwm"
clone_repo "https://github.com/paperwm/PaperWM" "$ROOT_DIR/window-managers/PaperWM"
clone_repo "https://github.com/xmonad/xmonad" "$ROOT_DIR/window-managers/xmonad"
clone_repo "https://github.com/apple-oss-distributions/xnu" "$ROOT_DIR/darwin/xnu"
clone_repo "https://github.com/cia-foundation/TempleOS" "$ROOT_DIR/templeos/TempleOS"

download_file \
  "https://mirrors.unna.org/www.geocities.com/SiliconValley/Code/5100/newton/npg_2_1.pdf" \
  "$ROOT_DIR/newton/npg_2_1.pdf"

cat <<'EOF'

Debian source is package-oriented rather than a single monorepo.
Use one of these patterns after choosing packages to study:

  apt-get source <package>
  git clone https://salsa.debian.org/<group>/<project>.git

EOF
