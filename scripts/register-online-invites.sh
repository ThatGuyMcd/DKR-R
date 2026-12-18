#!/bin/sh
set -eu
desktop_dir="${XDG_DATA_HOME:-$HOME/.local/share}/applications"
desktop="$desktop_dir/dkrr-online-invite.desktop"
if [ -L "$desktop" ] || { [ -e "$desktop" ] && { [ ! -f "$desktop" ] || ! grep -qx 'X-DKR-Invite=true' "$desktop"; }; }; then
    echo 'The existing desktop entry is not owned by DKR-R.' >&2
    exit 1
fi
if [ "$#" -ne 1 ]; then
    echo 'Pass the installed DKR-R AppImage path or --remove.' >&2
    exit 2
fi
if [ "$1" = --remove ]; then
    if [ -f "$desktop" ] && grep -qx 'X-DKR-Invite=true' "$desktop"; then
        rm -- "$desktop"
        if command -v update-desktop-database >/dev/null 2>&1; then
            update-desktop-database "$desktop_dir"
        fi
    fi
    exit 0
fi
app=$(realpath -- "$1")
case "$app" in
    /*DKR-R*.AppImage) ;;
    *) echo 'Select the DKR-R AppImage.' >&2; exit 1 ;;
esac
[ -x "$app" ] && [ -f "$app" ]
if printf '%s' "$app" | LC_ALL=C grep -q '[^a-zA-Z0-9_./ +()-]'; then
    echo 'Choose a simple path without shell or desktop entry control characters.' >&2
    exit 1
fi
[ "$(printf '%s' "$app" | wc -l)" -eq 0 ]
if ! command -v update-desktop-database >/dev/null 2>&1 && ! command -v xdg-mime >/dev/null 2>&1; then
    echo 'No desktop MIME tools are available. Use Copy code in DKR-R Online.' >&2
    exit 1
fi
mkdir -p "$desktop_dir"
tmp=$(mktemp "$desktop.XXXXXX")
trap 'rm -f -- "$tmp"' EXIT
cat > "$tmp" <<EOF
[Desktop Entry]
Name=DKR-R Online
Type=Application
Exec="$app" --online-invite %u
MimeType=x-scheme-handler/dkrr;
NoDisplay=true
Terminal=false
X-DKR-Invite=true
EOF
mv -- "$tmp" "$desktop"
# A registered handler is discoverable without overriding the user's preference.
if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database "$desktop_dir"
else
    xdg-mime default dkrr-online-invite.desktop x-scheme-handler/dkrr
fi
