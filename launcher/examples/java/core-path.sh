#!/usr/bin/env bash
# Resolve o KotonohaLauncherCore nativo para os exemplos Java.
# Preferencia: KOTONOHA_CORE > KOTONOHA_NATIVE_DIR > build brew local > vcpkg.
kotonoha_resolve_core() {
  local name="$1" os="$2" repo="$3"
  if [[ -n "${KOTONOHA_CORE:-}" ]]; then
    printf '%s' "$KOTONOHA_CORE"
    return
  fi
  if [[ -n "${KOTONOHA_NATIVE_DIR:-}" ]]; then
    printf '%s/%s' "${KOTONOHA_NATIVE_DIR%/}" "$name"
    return
  fi
  local -a candidates
  case "$os" in
    mac)
      candidates=(
        "$repo/out/build/macos-arm64-brew/lib/$name"
        "$repo/out/build/macos-arm64-vcpkg/lib/$name"
      )
      ;;
    linux)
      candidates=(
        "$repo/out/build/linux-brew/lib/$name"
        "$repo/out/build/linux-system/lib/$name"
        "$repo/out/build/linux-vcpkg/lib/$name"
      )
      ;;
    *)
      candidates=(
        "$repo/out/build/windows-x64-msvc-vcpkg/bin/$name"
        "$repo/out/build/windows-x64-msvc-vcpkg/lib/$name"
      )
      ;;
  esac
  local candidate
  for candidate in "${candidates[@]}"; do
    if [[ -f "$candidate" ]]; then
      printf '%s' "$candidate"
      return
    fi
  done
  printf '%s' "${candidates[0]}"
}

# Falha cedo quando o core foi compilado sem os entry points JNI.
kotonoha_require_jni_core() {
  local core="$1"
  # Apenas Mach-O tem os simbolos JNI prefixados visiveis via nm -gU;
  # ELF/PE podem ser validados pelo proprio carregador JNI em runtime.
  if [[ "$core" == *.dylib ]] && command -v nm >/dev/null 2>&1; then
    # Evite grep -q com pipefail: ele fecha o pipe e nm termina com SIGPIPE.
    local symbols
    symbols="$(nm -gU "$core" 2>/dev/null || true)"
    if [[ "$symbols" != \
      *Java_me_hirameki_kotonoha_launcher_KotonohaLauncherBridge_nativeScanRootsJson* ]]; then
      echo "[Kotonoha] ERRO: $core nao exporta os simbolos JNI." >&2
      echo "[Kotonoha] Reconfigure com JAVA_HOME apontando para um JDK e" >&2
      echo "[Kotonoha] -DKOTONOHA_JNI_BINDINGS=ON, depois recompile KotonohaLauncherCore." >&2
      return 1
    fi
  fi
}
