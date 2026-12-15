#!/usr/bin/env bash
# Catch QtQuick / Qt 5 QML that Cascades (Qt 4.8, bb.cascades 1.4) cannot load.
# One such line makes main.qml fail to create its root object: the app then shows
# only a black screen on the phone and never exits. Run from the repo root.
set -u
files=$(find . -name '*.qml' -not -path './.git/*' -not -path '*/build/*' | sort)
[ -z "$files" ] && { echo "ok (no QML)"; exit 0; }
fail=0
check() {  # check <regex> <message>
  hits=$(grep -nE "$1" $files 2>/dev/null || true)
  if [ -n "$hits" ]; then
    echo "ERROR: $2"; echo "$hits"; fail=1
  fi
}
check '^\s*import\s+Qt(Quick|\.labs)' 'QtQuick imports do not exist on BB10. Use bb.cascades 1.4.'
check '\bproperty\s+(var|int64|qint64|quint64|long|float)\b' 'Unknown QML property type in Qt 4.8. Use int, real, bool, string, url, date or variant.'
check '\bonLinkActivated\s*:' 'Cascades Label has no onLinkActivated. Use content.flags: TextContentFlag.ActiveText (links open by themselves).'
check '^\s*(MouseArea|Rectangle|Text|Row|Column|Item|Flickable|Repeater|Loader)\s*\{' 'QtQuick element. Cascades uses Container, Label, ImageView, ScrollView, ComponentDefinition.'
check '\banchors\.' 'Cascades has no anchors. Use layouts (StackLayout, DockLayout) and alignment.'
check 'inputField\.inputMode\s*:\s*TextFieldInputMode' 'SystemPrompt inputField takes SystemUiInputMode, not TextFieldInputMode.'
# The same property set twice in one object ("Property value set multiple times").
dups=$(awk '
  FNR==1 { depth=0; delete seen }
  /^[ \t]*\/\// { next }
  {
    if (match($0, /^[ \t]*[A-Za-z_][A-Za-z0-9_.]*[ \t]*:/)) {
      name=substr($0, RSTART, RLENGTH); gsub(/[ \t:]/, "", name)
      key=depth SUBSEP name
      if (key in seen) print FILENAME ":" FNR ": " name " (also line " seen[key] ")"
      else seen[key]=FNR
    }
    line=$0; gsub(/"[^"]*"/, "", line)
    n=split(line, ch, "")
    for (i=1; i<=n; i++) {
      if (ch[i]=="{") depth++
      else if (ch[i]=="}") { for (k in seen) { split(k, a, SUBSEP); if (a[1]+0 >= depth) delete seen[k] } depth-- }
    }
  }' $files)
if [ -n "$dups" ]; then
  echo "ERROR: Property set twice in the same QML object. Cascades refuses to load the page."; echo "$dups"; fail=1
fi
[ "$fail" -eq 0 ] && echo "ok"
exit "$fail"
