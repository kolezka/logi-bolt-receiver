"""Short-lived BlueZ peripheral for bench_link. Does not read keyboard input or register a pairing agent."""
import argparse
import json
from pathlib import Path
import sys
from uuid import UUID, uuid4

import dbus
import dbus.mainloop.glib
import dbus.service
from gi.repository import GLib


PROPS = 'org.freedesktop.DBus.Properties'
OBJECTS = 'org.freedesktop.DBus.ObjectManager'
SERVICE = 'org.bluez.GattService1'
CHAR = 'org.bluez.GattCharacteristic1'
ADV = 'org.bluez.LEAdvertisement1'
APP = '/lab/ble_fixture'
AD = '/lab/ble_advert'


class Properties(dbus.service.Object):
    @dbus.service.method(PROPS, in_signature='s', out_signature='a{sv}')
    def GetAll(self, name):
        if name != self.interface:
            raise dbus.exceptions.DBusException('Unknown interface', name='org.freedesktop.DBus.Error.InvalidArgs')
        return self.props


class Service(Properties):
    interface = SERVICE


class Characteristic(Properties):
    interface = CHAR

    @dbus.service.method(CHAR, in_signature='a{sv}', out_signature='ay')
    def ReadValue(self, options):
        offset = int(options.get('offset', 0))
        print('fixture: read requested', flush=True)
        return dbus.ByteArray(self.data[offset:])


class Application(dbus.service.Object):
    @dbus.service.method(OBJECTS, in_signature='', out_signature='a{oa{sa{sv}}}')
    def GetManagedObjects(self):
        return {o.__dbus_object_path__: {o.interface: o.props} for o in self.members}


class Advert(Properties):
    interface = ADV

    @dbus.service.method(ADV, in_signature='', out_signature='')
    def Release(self):
        pass


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('fixture', type=Path)
    p.add_argument('--adapter', default='hci0')
    p.add_argument('--wrong-service', action='store_true', help='Advertise a different UUID for the negative control')
    args = p.parse_args()
    spec = json.loads(args.fixture.read_text())
    service_id, char_id = (str(UUID(spec[key])) for key in ('service', 'characteristic'))
    token = bytes.fromhex(spec['value'])
    if len(token) != 12:
        sys.exit('Expected a 12-byte test value')
    dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
    bus = dbus.SystemBus()
    adapter = bus.get_object('org.bluez', '/org/bluez/' + args.adapter)
    am = dbus.Interface(adapter, 'org.bluez.LEAdvertisingManager1')
    gm = dbus.Interface(adapter, 'org.bluez.GattManager1')
    props = dbus.Interface(adapter, PROPS)
    if props.Get(am.dbus_interface, 'ActiveInstances') != 0:
        sys.exit('Adapter already advertising; leaving its configuration unchanged')
    app = Application(bus, APP)
    svc = Service(bus, APP + '/service0')
    svc.props = {'UUID': dbus.String(service_id), 'Primary': dbus.Boolean(True)}
    ch = Characteristic(bus, APP + '/service0/char0')
    ch.data = token
    ch.props = {'UUID': dbus.String(char_id), 'Service': dbus.ObjectPath(svc.__dbus_object_path__),
                'Flags': dbus.Array(['read'], signature='s')}
    app.members = [svc, ch]
    adv = Advert(bus, AD)
    adv.props = {'Type': dbus.String('peripheral'), 'ServiceUUIDs': dbus.Array([str(uuid4()) if args.wrong_service else service_id], signature='s'),
                 'Timeout': dbus.UInt16(50)}
    loop = GLib.MainLoop()
    state = {'app': False, 'ad': False, 'error': None}
    def failed(err):
        state['error'] = str(err)
        loop.quit()
    def ready():
        state['ad'] = True
        print('fixture: ready', flush=True)
        GLib.timeout_add_seconds(40, stop)
    def stop():
        loop.quit()
        return False
    def registered():
        state['app'] = True
        am.RegisterAdvertisement(AD, {}, reply_handler=ready, error_handler=failed, timeout=7)
    import signal
    GLib.unix_signal_add(GLib.PRIORITY_DEFAULT, signal.SIGTERM, stop)
    GLib.timeout_add_seconds(49, stop)
    try:
        gm.RegisterApplication(APP, {}, reply_handler=registered, error_handler=failed, timeout=7)
        loop.run()
    finally:
        try:
            if state['ad']:
                am.UnregisterAdvertisement(AD, timeout=5)
        finally:
            if state['app']:
                gm.UnregisterApplication(APP, timeout=5)
    if state['error'] or not state['ad']:
        sys.exit(state['error'] or 'fixture did not become ready')
    print('fixture: released', flush=True)


if __name__ == '__main__':
    main()
