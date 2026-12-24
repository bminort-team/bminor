#!/bin/sh
# Renders the phase 2 documents to PDF. Set CHROME for another browser path.
set -e
cd "$(dirname "$0")"
chrome=${CHROME:-/Applications/Google Chrome.app/Contents/MacOS/Google Chrome}
profile=$(mktemp -d)
for name in phase2-report phase2-grammar; do
	"$chrome" --headless --disable-gpu --user-data-dir="$profile" \
		--no-pdf-header-footer --print-to-pdf="$PWD/../$name.pdf" \
		"file://$PWD/$name.html"
done
rm -rf "$profile"
