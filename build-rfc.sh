#!/usr/bin/env bash
# Baut das Internet-Draft aus spec/draft-kahlo-ck521-00.md:
#   kramdown-rfc (Markdown -> xml2rfc v3 XML) -> xml2rfc (.txt + .html)
# Sucht selbst ein Ruby >= 3.2 (kramdown-rfc braucht das; System-Ruby 2.6 reicht nicht).
# Protokolliert alles nach build/build.log, behaelt die XML, prueft die Formatierung.
set -o pipefail
cd "$(dirname "$0")"
SRC="spec/draft-kahlo-ck521-00.md"; OUT="build"; STEM="draft-kahlo-ck521-00"
mkdir -p "$OUT"; LOG="$OUT/build.log"
exec > >(tee "$LOG") 2>&1
echo "== build $(date -u +%FT%TZ) =="
[ -f "$SRC" ] || { echo "FEHLER: $SRC nicht gefunden"; exit 1; }

# --- Ruby >= 3.2 finden ---
ruby_ok() { "$1" -e 'exit((RUBY_VERSION.split(".").map(&:to_i) <=> [3,2,0]) >= 0 ? 0 : 1)' 2>/dev/null; }
RUBY=""
for cand in \
    ruby3.4 ruby3.3 ruby3.2 \
    "$HOME/.homebrew/opt/ruby/bin/ruby" "$HOME/.homebrew/bin/ruby" \
    /opt/homebrew/opt/ruby/bin/ruby /usr/local/opt/ruby/bin/ruby \
    /opt/local/bin/ruby3.4 /opt/local/bin/ruby3.3 /opt/local/bin/ruby3.2 /opt/local/bin/ruby \
    "$HOME/.rbenv/shims/ruby" "$HOME/.asdf/shims/ruby" ruby ; do
  p="$(command -v "$cand" 2>/dev/null || echo "$cand")"
  [ -x "$p" ] || continue
  if ruby_ok "$p"; then RUBY="$p"; break; fi
done
if [ -z "$RUBY" ]; then
  echo "FEHLER: kein Ruby >= 3.2 gefunden (System-Ruby ist $(ruby -v 2>/dev/null))."
  echo "        Installiere eins, z.B.:  brew install ruby   (oder: sudo port install ruby34)"
  echo "        Danach dieses Skript erneut starten."
  exit 1
fi
GEM="$(dirname "$RUBY")/gem"; [ -x "$GEM" ] || GEM="gem"
echo "Ruby : $RUBY ($("$RUBY" -v))"

# --- kramdown-rfc ---
GEMBIN="$("$RUBY" -e 'puts Gem.user_dir' 2>/dev/null)/bin"
export PATH="$GEMBIN:$PATH"
if ! command -v kramdown-rfc >/dev/null 2>&1; then
  echo "== installiere kramdown-rfc (user-install) =="
  "$GEM" install --user-install kramdown-rfc || "$GEM" install kramdown-rfc
fi
command -v kramdown-rfc >/dev/null 2>&1 || { echo "FEHLER: kramdown-rfc nicht im PATH ($GEMBIN)"; exit 1; }
echo "kramdown-rfc: $(command -v kramdown-rfc)"

# --- xml2rfc ---
if ! python3 -c "import xml2rfc" >/dev/null 2>&1; then
  echo "== installiere xml2rfc =="
  python3 -m pip install --user xml2rfc || python3 -m pip install --user --break-system-packages xml2rfc
fi
# xml2rfc wird als Programm aufgerufen (python3 -m xml2rfc geht bei 3.3x nicht)
XML2RFC="$(command -v xml2rfc 2>/dev/null || true)"
if [ -z "$XML2RFC" ]; then
  for d in "$HOME/Library/Python/"*/bin "$HOME/.local/bin" /opt/homebrew/bin /usr/local/bin; do
    [ -x "$d/xml2rfc" ] && XML2RFC="$d/xml2rfc" && break
  done
fi
[ -n "$XML2RFC" ] || { echo "FEHLER: xml2rfc-Programm nicht gefunden"; exit 1; }
echo "xml2rfc: $XML2RFC ($("$XML2RFC" --version 2>&1))"

# --- Markdown -> XML ---
echo "== kramdown-rfc -> $OUT/$STEM.xml =="
kramdown-rfc "$SRC" > "$OUT/$STEM.xml"; RC=$?
if [ $RC -ne 0 ] || [ ! -s "$OUT/$STEM.xml" ]; then echo "FEHLER: kramdown-rfc rc=$RC, XML leer. Abbruch."; exit 1; fi
echo "XML: $(wc -c < "$OUT/$STEM.xml") Bytes"

# --- XML -> .txt + .html ---
echo "== xml2rfc -> $OUT/$STEM.{txt,html} =="
"$XML2RFC" "$OUT/$STEM.xml" --text -o "$OUT/$STEM.txt"
"$XML2RFC" "$OUT/$STEM.xml" --html -o "$OUT/$STEM.html"

# --- Selbstpruefung ---
echo "== Selbstpruefung =="
TXT="$OUT/$STEM.txt"; [ -s "$TXT" ] || { echo "FEHLER: $TXT fehlt/leer"; exit 1; }
fail=0
for pat in b5470918 6638d93d11e3002d 1f30b67b58c9bdac 87d1707a692a0438; do
  grep -q "$pat" "$TXT" || { echo "WARN: Muster $pat nicht im Text"; fail=1; }
done
[ $fail -eq 0 ] && echo "Selbstpruefung: OK (Code-Bloecke und Parameter gerendert)" \
                || echo "Selbstpruefung: AUFFAELLIGKEITEN (siehe WARN)"
echo "== fertig =="; ls -l "$OUT"/$STEM.{xml,txt,html} 2>/dev/null; echo "Log: $OUT/build.log"
