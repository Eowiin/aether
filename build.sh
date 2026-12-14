#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"

extra_args=()

case "${1:-debug}" in
  debug) config=Debug; build_dir=Debug ;;
  release) config=Release; build_dir=Release ;;
  sanitize)
    config=Debug
    build_dir=Sanitize
    # Sans le jeu : raylib (du C) serait compilé par le compilateur C par défaut
    # (Apple Clang sur macOS), dont l'instrumentation ASan ne se lie pas avec
    # le runtime de GCC
    extra_args+=(-DAETHER_SANITIZE=ON -DAETHER_BUILD_GAME=OFF)
    # LeakSanitizer se bloque à la sortie avec libasan de GCC sur macOS
    if [[ "$(uname)" == "Darwin" ]]; then
      export ASAN_OPTIONS="${ASAN_OPTIONS:-detect_leaks=0}"
    fi
    ;;
  *) echo "Usage: ./build.sh [debug|release|sanitize]"; exit 1 ;;
esac

# Sur macOS, /usr/bin/c++ est AppleClang : on force g++ de Homebrew sauf si CXX est déjà défini
if [[ "$(uname)" == "Darwin" ]]; then
  export CXX="${CXX:-g++-16}"
fi

echo "==> Configuration ($config) : le premier lancement télécharge raylib, EnTT et Catch2, ça peut prendre quelques minutes"
cmake -S . -B "build/$build_dir" -G Ninja -DCMAKE_BUILD_TYPE="$config" ${extra_args[@]+"${extra_args[@]}"}

echo "==> Compilation"
cmake --build "build/$build_dir" --parallel

echo "==> Build $config terminé"
