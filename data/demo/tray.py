# SPDX-License-Identifier: GPL-2.0-or-later
# Pretend programs in the preview's own system tray: a click changes the icon.
import gi

gi.require_version("Gtk", "3.0")
from gi.repository import Gtk

ICONS = (
    ("mail-unread", "mail-read"),
    ("audio-volume-high", "audio-volume-muted"),
    ("network-wireless", "network-offline"),
)


def toggle(icon, names):
    icon.set_from_icon_name(names[1] if icon.get_icon_name() == names[0] else names[0])


kept = []
for names in ICONS:
    icon = Gtk.StatusIcon.new_from_icon_name(names[0])
    icon.connect("activate", toggle, names)
    kept.append(icon)
Gtk.main()
