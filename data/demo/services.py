# SPDX-License-Identifier: GPL-2.0-or-later
# The pretend desktop of a preview: a music player and a USB stick on the
# sandbox's own bus. The buttons answer; nothing outside the sandbox does.
import gi

gi.require_version("Gio", "2.0")
from gi.repository import Gio, GLib

READY = "/run/user/1000/services-ready"
TRACK = "/demo/track"
LENGTH = 214_000_000
UDISKS = "/org/freedesktop/UDisks2"
DEVICE = UDISKS + "/block_devices/sdb1"
DRIVE = UDISKS + "/drives/Demo"
NO_OBJECT = "/"

XML = """<node>
<interface name="org.mpris.MediaPlayer2">
 <method name="Raise"/><method name="Quit"/>
 <property name="CanQuit" type="b" access="read"/><property name="CanRaise" type="b" access="read"/>
 <property name="HasTrackList" type="b" access="read"/><property name="Identity" type="s" access="read"/>
 <property name="SupportedUriSchemes" type="as" access="read"/>
 <property name="SupportedMimeTypes" type="as" access="read"/>
</interface>
<interface name="org.mpris.MediaPlayer2.Player">
 <method name="Next"/><method name="Previous"/><method name="Pause"/><method name="PlayPause"/>
 <method name="Stop"/><method name="Play"/>
 <method name="Seek"><arg type="x" direction="in"/></method>
 <method name="SetPosition"><arg type="o" direction="in"/><arg type="x" direction="in"/></method>
 <signal name="Seeked"><arg type="x"/></signal>
 <property name="PlaybackStatus" type="s" access="read"/><property name="Rate" type="d" access="readwrite"/>
 <property name="Metadata" type="a{sv}" access="read"/><property name="Volume" type="d" access="readwrite"/>
 <property name="Position" type="x" access="read"/><property name="MinimumRate" type="d" access="read"/>
 <property name="MaximumRate" type="d" access="read"/><property name="CanGoNext" type="b" access="read"/>
 <property name="CanGoPrevious" type="b" access="read"/><property name="CanPlay" type="b" access="read"/>
 <property name="CanPause" type="b" access="read"/><property name="CanSeek" type="b" access="read"/>
 <property name="CanControl" type="b" access="read"/>
</interface>
<interface name="org.freedesktop.DBus.ObjectManager">
 <method name="GetManagedObjects"><arg type="a{oa{sa{sv}}}" direction="out"/></method>
</interface>
<interface name="org.freedesktop.Notifications">
 <method name="GetCapabilities"><arg type="as" direction="out"/></method>
 <method name="GetServerInformation"><arg type="s" direction="out"/><arg type="s" direction="out"/>
  <arg type="s" direction="out"/><arg type="s" direction="out"/></method>
 <method name="Notify"><arg type="s" direction="in"/><arg type="u" direction="in"/><arg type="s" direction="in"/>
  <arg type="s" direction="in"/><arg type="s" direction="in"/><arg type="as" direction="in"/>
  <arg type="a{sv}" direction="in"/><arg type="i" direction="in"/><arg type="u" direction="out"/></method>
 <method name="CloseNotification"><arg type="u" direction="in"/></method>
</interface>
<interface name="org.freedesktop.UDisks2.Filesystem">
 <method name="Mount"><arg type="a{sv}" direction="in"/><arg type="s" direction="out"/></method>
 <method name="Unmount"><arg type="a{sv}" direction="in"/></method>
 <signal name="Unused"/>
</interface>
</node>"""

interfaces = {i.name: i for i in Gio.DBusNodeInfo.new_for_xml(XML).interfaces}
bus = Gio.bus_get_sync(Gio.BusType.SESSION)


def changed(path, interface, values):
    bus.emit_signal(None, path, "org.freedesktop.DBus.Properties", "PropertiesChanged",
                    GLib.Variant("(sa{sv}as)", (interface, values, [])))


class Player:
    path = "/org/mpris/MediaPlayer2"

    def __init__(self):
        self.playing = True
        self.track = 1
        self.volume = 0.7
        self.position = 42_000_000
        self.since = GLib.get_monotonic_time()

    def now(self):
        elapsed = GLib.get_monotonic_time() - self.since if self.playing else 0
        return (self.position + elapsed) % LENGTH

    def metadata(self):
        return GLib.Variant("a{sv}", {
            "mpris:trackid": GLib.Variant("o", f"{TRACK}/{self.track}"),
            "mpris:length": GLib.Variant("x", LENGTH),
            "xesam:title": GLib.Variant("s", f"Demo track {self.track}"),
            "xesam:artist": GLib.Variant("as", ["Big WindowMaker"]),
            "xesam:album": GLib.Variant("s", "DockApp Center"),
            "xesam:trackNumber": GLib.Variant("i", self.track)})

    def status(self):
        return GLib.Variant("s", "Playing" if self.playing else "Paused")

    def get(self, _bus, _sender, _path, _interface, name):
        if name == "Metadata":
            return self.metadata()
        if name == "PlaybackStatus":
            return self.status()
        if name == "Volume":
            return GLib.Variant("d", self.volume)
        if name == "Position":
            return GLib.Variant("x", self.now())
        if name in ("Rate", "MinimumRate", "MaximumRate"):
            return GLib.Variant("d", 1.0)
        if name == "Identity":
            return GLib.Variant("s", "Demo player")
        if name in ("SupportedUriSchemes", "SupportedMimeTypes"):
            return GLib.Variant("as", [])
        return GLib.Variant("b", name in ("CanGoNext", "CanGoPrevious", "CanPlay", "CanPause", "CanSeek",
                                          "CanControl"))

    def set(self, _bus, _sender, _path, interface, name, value):
        if name == "Volume":
            self.volume = min(max(value.get_double(), 0.0), 1.0)
            changed(self.path, interface, {"Volume": GLib.Variant("d", self.volume)})
        return True

    def call(self, _bus, _sender, _path, interface, method, arguments, invocation):
        position = self.now()
        if method in ("Play", "Pause", "Stop", "PlayPause"):
            self.playing = not self.playing if method == "PlayPause" else method == "Play"
            position = 0 if method == "Stop" else position
        elif method in ("Next", "Previous"):
            self.track = (self.track + (1 if method == "Next" else -1) - 1) % 9 + 1
            position = 0
        elif method == "Seek":
            position = max(0, position + arguments[0])
        elif method == "SetPosition":
            position = arguments[1]
        self.position, self.since = position, GLib.get_monotonic_time()
        invocation.return_value(None)
        changed(self.path, interface, {"PlaybackStatus": self.status(), "Metadata": self.metadata()})


class Stick:
    def __init__(self):
        self.mounted = False

    def mount_points(self):
        return GLib.Variant("aay", [b"/run/media/demo/DEMO\0"] if self.mounted else [])

    def objects(self):
        text = {key: GLib.Variant("s", value) for key, value in
                {"IdLabel": "DEMO", "IdType": "vfat", "IdUsage": "filesystem", "IdUUID": "0000-0000",
                 "Id": "by-uuid-0000-0000", "IdVersion": "FAT32", "HintName": "", "HintIconName": "",
                 "HintSymbolicIconName": ""}.items()}
        block = text | {
            "Device": GLib.Variant("ay", b"/dev/sdb1\0"), "PreferredDevice": GLib.Variant("ay", b"/dev/sdb1\0"),
            "Symlinks": GLib.Variant("aay", []), "Size": GLib.Variant("t", 16_000_000_000),
            "Drive": GLib.Variant("o", DRIVE), "CryptoBackingDevice": GLib.Variant("o", NO_OBJECT),
            "ReadOnly": GLib.Variant("b", False), "HintSystem": GLib.Variant("b", False),
            "HintAuto": GLib.Variant("b", False), "HintIgnore": GLib.Variant("b", False),
            "HintPartitionable": GLib.Variant("b", True)}
        # libudisks2 takes every text for granted.
        text = {key: GLib.Variant("s", value) for key, value in
                {"Id": "Demo", "Vendor": "Demo", "Model": "USB", "Revision": "1", "Serial": "0", "WWN": "",
                 "Seat": "seat0", "SortKey": "demo", "ConnectionBus": "usb", "Media": "thumb"}.items()}
        drive = text | {
                 "MediaCompatibility": GLib.Variant("as", ["thumb"]), "Removable": GLib.Variant("b", True), "Ejectable": GLib.Variant("b", True),
                 "MediaRemovable": GLib.Variant("b", True), "MediaAvailable": GLib.Variant("b", True),
                 "CanPowerOff": GLib.Variant("b", True), "Size": GLib.Variant("t", 16_000_000_000)}
        return {
            UDISKS + "/Manager": {"org.freedesktop.UDisks2.Manager": {"Version": GLib.Variant("s", "2.10.1")}},
            DRIVE: {"org.freedesktop.UDisks2.Drive": drive},
            DEVICE: {"org.freedesktop.UDisks2.Block": block,
                     "org.freedesktop.UDisks2.Filesystem": {"MountPoints": self.mount_points()}}}

    def call(self, _bus, _sender, _path, interface, method, _arguments, invocation):
        if method == "GetManagedObjects":
            invocation.return_value(GLib.Variant("(a{oa{sa{sv}}})", (self.objects(),)))
            return
        self.mounted = method == "Mount"
        invocation.return_value(GLib.Variant("(s)", ("/run/media/demo/DEMO",)) if self.mounted else None)
        changed(DEVICE, interface, {"MountPoints": self.mount_points()})


def notify(_bus, _sender, _path, _interface, method, _arguments, invocation):
    invocation.return_value({
        "GetCapabilities": GLib.Variant("(as)", ([],)),
        "GetServerInformation": GLib.Variant("(ssss)", ("Demo", "Big WindowMaker", "1", "1.2")),
        "Notify": GLib.Variant("(u)", (1,))}.get(method))


player, stick = Player(), Stick()
for name in ("org.mpris.MediaPlayer2", "org.mpris.MediaPlayer2.Player"):
    bus.register_object(player.path, interfaces[name], player.call, player.get, player.set)
bus.register_object(UDISKS, interfaces["org.freedesktop.DBus.ObjectManager"], stick.call, None, None)
bus.register_object(DEVICE, interfaces["org.freedesktop.UDisks2.Filesystem"], stick.call, None, None)
bus.register_object("/org/freedesktop/Notifications", interfaces["org.freedesktop.Notifications"], notify, None, None)
for name in ("org.mpris.MediaPlayer2.demo", "org.freedesktop.UDisks2", "org.freedesktop.Notifications"):
    bus.call_sync("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "RequestName",
                  GLib.Variant("(su)", (name, 0)), None, Gio.DBusCallFlags.NONE, -1, None)
with open(READY, "w", encoding="ascii"):
    pass
GLib.MainLoop().run()
