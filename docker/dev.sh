#!/bin/bash
# Контейнер розробки DS203: див. docker/README.md
set -e
D="$(cd "$(dirname "$0")" && pwd)"
usage() { cat <<'T'
docker/dev.sh build [core|full]   зібрати образ (full за замовчуванням)
  KICAD=10.0|ubuntu|none docker/dev.sh build   яка KiCad в образі (10.0 — остання з PPA)
docker/dev.sh update              оновити Claude Code в образі
docker/dev.sh [опції]             термінал у контейнері
docker/dev.sh [опції] claude ...  Claude Code у репозиторії
docker/dev.sh [опції] ds ...      збірка й тести (ds help)
Опції: --core          образ core (або змінна DS203_TARGET=core)
       --disk ШЛЯХ     диск DS203 на комп'ютері -> /ds203 (для ds copy)
       --hw ШЛЯХ       тека з проєктами плат -> /hw
       --usb           ST-Link для openocd (Linux)
       --gui           вікна KiCad, gtkwave (Linux, X11)
T
}
F=(-f "$D/compose.yml"); V=()
dir() { [ -d "$1" ] || { echo "Немає теки: $1" >&2; exit 1; }; (cd "$1" && pwd); }
while :; do case "${1:-}" in
  --core) export DS203_TARGET=core; shift;;
  --disk) p=$(dir "${2:-}"); V+=(-v "$p:/ds203"); shift 2;;
  --hw)   p=$(dir "${2:-}"); V+=(-v "$p:/hw"); shift 2;;
  --usb)  F+=(-f "$D/compose.usb.yml"); shift;;
  --gui)  F+=(-f "$D/compose.gui.yml"); shift;;
  -h|--help|help) usage; exit;;
  *) break;;
esac; done
command -v docker >/dev/null || { echo "Немає docker: https://docs.docker.com/engine/install/" >&2; exit 1; }
docker compose version >/dev/null 2>&1 || { echo "Немає docker compose (пакет docker-compose-plugin)" >&2; exit 1; }
case "${1:-}" in
  build) [ -z "${2:-}" ] || export DS203_TARGET="$2"; exec docker compose "${F[@]}" build dev;;
  update)
    v=$(docker compose --progress quiet "${F[@]}" run --rm -T dev npm view @anthropic-ai/claude-code version | tr -d '\r\n ')
    [ -n "$v" ] || { echo "Не вдалося дізнатися версію" >&2; exit 1; }
    echo "Claude Code $v"; export CLAUDE_VERSION="$v"; exec docker compose "${F[@]}" build dev;;
esac
T=(); [ -t 0 ] && [ -t 1 ] || T=(-T)
# порт сторінок уже зайнятий (інший термінал контейнера): цей без порту
P=(--service-ports)
if (exec 3<>"/dev/tcp/127.0.0.1/${DS203_PORT:-8203}") 2>/dev/null; then P=(); fi
exec docker compose --progress quiet "${F[@]}" run --rm "${T[@]}" "${P[@]}" "${V[@]}" dev "$@"
