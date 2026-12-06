#!/bin/zsh
# Harness headless: exercita TODA a C ABI e lanca cada jogo detectado.
# Uso: ./run-cli.sh [/Volumes/Server/data2/Games ...] [--dry-run] [--headless]
# Sem flags: janela real, cada jogo roda ate' o usuario fechar.
# --dry-run: valida a request sem SDL. --headless: SDL dummy + frame limit.
set -euo pipefail
APP="$(cd "$(dirname "$0")" && pwd)"
export KOTONOHA_REPO="$(cd "$APP/../../.." && pwd)"
JAVA_HOME="${JAVA_HOME:-$(/usr/libexec/java_home -v 21)}"
export JAVA_HOME

# No real launch, the window stays open until the user closes it (no frame cap).
# Use KOTONOHA_LAUNCHER_LAUNCH_FRAMES=N explicitly for a bounded test run.
unset KOTONOHA_LAUNCHER_LAUNCH_DRY_RUN
unset KOTONOHA_LAUNCHER_LAUNCH_HEADLESS
ARGS=()
for arg in "$@"; do
  case "$arg" in
    --dry-run)
      export KOTONOHA_LAUNCHER_LAUNCH_DRY_RUN=1
      ARGS+=("--dry-run")
      ;;
    --headless)
      export KOTONOHA_LAUNCHER_LAUNCH_HEADLESS=1
      ;;
    *)
      ARGS+=("$arg")
      ;;
  esac
done

case "$(uname -s)" in
  MINGW*|MSYS*|CYGWIN*) OS=win; CORE_NAME=KotonohaLauncherCore.dll ;;
  Linux*)               OS=linux; CORE_NAME=libKotonohaLauncherCore.so ;;
  *)                    OS=mac; CORE_NAME=libKotonohaLauncherCore.dylib ;;
esac
# shellcheck source=core-path.sh
source "$APP/core-path.sh"
CORE_LIB="$(kotonoha_resolve_core "$CORE_NAME" "$OS" "$KOTONOHA_REPO")"
kotonoha_require_jni_core "$CORE_LIB"

# O motor procura assets/fonts no diretorio de trabalho da build do core.
BUILD_BIN="$(dirname "$(dirname "$CORE_LIB")")/bin"
[[ -d "$BUILD_BIN" ]] && cd "$BUILD_BIN"

GAME_HOST="$BUILD_BIN/KotonohaGameHost"
[[ -f "$GAME_HOST" ]] && export KOTONOHA_DETACHED_HOST="$GAME_HOST"
unset KOTONOHA_DETACHED_LOG

exec "$JAVA_HOME/bin/java" \
  -Dkotonoha.coreLib="$CORE_LIB" \
  -cp "$APP/out" me.hirameki.kotonoha.bridgetest.BridgeTestCli "${ARGS[@]}"
