#!/bin/bash
# RSC Antenna Toolbar — compilazione locale Mac, compatibile con Bash 3.2.
# --check: solo diagnostica. Nessun sudo, nessuna modifica ai permessi privacy.
set -euo pipefail
export PATH="/usr/bin:/bin:/usr/sbin:/sbin:$PATH"
repo="https://github.com/Fabio60/rsc-antenna-toolbar.git"
dest="$HOME/Applications/RSCToolbar-Local.app"
work=""
previous=""
cleanup() {
  local rc=$?
  trap - EXIT
  if [[ -n "$previous" && -d "$previous" && ! -e "$dest" ]]; then
    mv "$previous" "$dest" || echo "Copia precedente disponibile in: $previous"
  fi
  if [[ -n "$work" && -d "$work" ]]; then rm -rf -- "$work"; fi
  if [[ $rc -ne 0 ]]; then
    echo "Operazione interrotta. Copia le ultime righe del Terminale per la diagnosi."
    if [[ -t 0 ]]; then read -r -p "Premi Invio per chiudere. " _ || :; fi
  fi
  exit "$rc"
}
trap cleanup EXIT
trap 'exit 130' INT TERM HUP
fail() { echo "ERRORE: $*" >&2; exit 1; }
[[ "$(uname -s)" == Darwin ]] || fail "Questo script richiede macOS."
case "${1:-}" in
  ""|--check) ;;
  *) fail "Uso: Build_Mac.command [--check]" ;;
esac
echo "RSC Antenna Toolbar | macOS $(sw_vers -productVersion) | $(uname -m)"
if ! xcrun --find clang++ >/dev/null 2>&1 || ! xcrun --sdk macosx --show-sdk-path >/dev/null 2>&1; then
  fail "Apri Xcode e completa il primo avvio, oppure esegui: xcode-select --install"
fi
generator="Unix Makefiles"
if xcodebuild -version >/dev/null 2>&1; then
  generator="Xcode"
  xcodebuild -version
else
  echo "Uso gli strumenti da riga di comando Apple."
fi
git --version
if [[ "$(uname -m)" == arm64 ]]; then
  export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
else
  export PATH="/usr/local/bin:/opt/homebrew/bin:$PATH"
fi
if command -v brew >/dev/null 2>&1; then
  echo "Homebrew: $(brew --prefix)"
else
  echo "Homebrew non trovato. Sito ufficiale: https://brew.sh/it/"
fi
cmake_ok=no
if command -v cmake >/dev/null 2>&1; then
  ver=$(cmake --version | awk 'NR==1 {print $3}')
  echo "CMake: $ver"
  if awk -v v="$ver" 'BEGIN {split(v,a,"."); exit !(a[1]>3 || (a[1]==3 && a[2]>=21))}'; then cmake_ok=yes; fi
fi
qt=""
for prefix in "${QT_PREFIX:-}" "$(brew --prefix qtbase 2>/dev/null || :)" "$(brew --prefix qt 2>/dev/null || :)" /opt/homebrew/opt/qt /usr/local/opt/qt; do
  [[ -n "$prefix" ]] || continue
  if [[ -f "$prefix/lib/cmake/Qt6/Qt6Config.cmake" && -x "$prefix/bin/macdeployqt" ]]; then
    qt="$prefix"
    break
  fi
done
missing=""
if [[ "$cmake_ok" != yes ]]; then missing=" cmake"; fi
if [[ -z "$qt" ]]; then missing="$missing qt"; else echo "Qt 6: $qt"; fi
if [[ -n "$missing" ]]; then
  echo "Dipendenze mancanti o non riconosciute:$missing"
  echo "Con Homebrew: brew install$missing"
  echo "Se hai già Qt 6 in un'altra cartella puoi specificarla con QT_PREFIX."
  exit 1
fi
echo "Controllo preliminare OK."
if [[ "${1:-}" == --check ]]; then exit 0; fi

# Copia temporanea pulita: nessun reset del repository dell'utente.
mkdir -p "$HOME/Applications"
work=$(mktemp -d "$HOME/Applications/.rsc-build.XXXXXXXX")
echo "Scarico main da $repo"
GIT_TERMINAL_PROMPT=0 git clone --quiet --depth 1 --branch main --single-branch "$repo" "$work/src"
git -C "$work/src" log -1 --format='Versione Git: %h %s'
echo "Destinazione: $dest"
echo "Chiudi le copie della toolbar prima di procedere."
read -r -p "Compilare, installare e aprire questa versione? [s/N] " answer || exit 0
case "$answer" in s|S|si|SI|sì|Sì) ;; *) echo "Annullato."; exit 0;; esac
if pgrep -x RSCToolbar >/dev/null; then fail "Chiudi RSCToolbar con Cmd+Q e riprova."; fi

echo "Compilazione Release con $generator..."
cmake -S "$work/src" -B "$work/build" -G "$generator" \
  -DCMAKE_PREFIX_PATH="$qt" -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED=NO \
  -DCMAKE_RUNTIME_OUTPUT_DIRECTORY_RELEASE="$work/out" \
  -DCMAKE_RUNTIME_OUTPUT_DIRECTORY="$work/out"
cmake --build "$work/build" --config Release --target RSCToolbar --parallel
app="$work/out/RSCToolbar.app"
[[ -x "$app/Contents/MacOS/RSCToolbar" ]] || fail "Bundle della toolbar non trovato."
echo "Integro Qt e verifico la firma locale..."
"$qt/bin/macdeployqt" "$app" -codesign=-
[[ -f "$app/Contents/PlugIns/platforms/libqcocoa.dylib" ]] || fail "Plugin grafico macOS mancante."
codesign --verify --deep --strict --verbose=2 "$app"
if pgrep -x RSCToolbar >/dev/null; then fail "Toolbar in esecuzione. Chiudila e riprova."; fi
if [[ -L "$dest" ]]; then fail "La destinazione è un collegamento simbolico."; fi
if [[ -e "$dest" ]]; then
  [[ -x "$dest/Contents/MacOS/RSCToolbar" ]] || fail "Destinazione occupata da un'altra app."
  backup=$(mktemp -d "$HOME/Applications/.rsc-backup.XXXXXXXX")
  previous="$backup/RSCToolbar.app"
  mv "$dest" "$previous"
fi
mv "$app" "$dest"
echo "Installata: $dest"
if [[ -n "$previous" ]]; then echo "Copia precedente: $previous"; fi
open "$dest"
