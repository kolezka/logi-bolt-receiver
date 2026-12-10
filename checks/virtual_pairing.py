"""LE Secure Connections keyboard passkey reference. LocalLink only; no hardware or files."""
import asyncio
import logging
from bumble.controller import Controller
from bumble.device import Device
from bumble.hci import Address
from bumble.keys import MemoryKeyStore
from bumble.link import LocalLink
from bumble.pairing import PairingConfig, PairingDelegate
from bumble.core import ProtocolError


async def trial(wrong):
    lab = LocalLink()
    delivery = asyncio.get_running_loop().create_future()
    actions = []

    class Display(PairingDelegate):
        async def display_number(self, number, digits):
            if digits != 6 or delivery.done():
                raise RuntimeError('unexpected display request')
            actions.append('display')
            delivery.set_result(number)

    class Keyboard(PairingDelegate):
        async def get_number(self):
            number = await asyncio.shield(delivery)
            actions.append('enter')
            return (number + int(wrong)) % 1000000

    devices = []
    for i, delegate in enumerate([Display(PairingDelegate.DISPLAY_OUTPUT_ONLY), Keyboard(PairingDelegate.KEYBOARD_INPUT_ONLY)]):
        addr = Address(f'F0:00:00:00:00:0{i + 1}')
        ctrl = Controller(str(i), link=lab)
        d = Device.with_hci(str(i), addr, ctrl, ctrl)
        d.keystore = MemoryKeyStore()
        d.pairing_config_factory = lambda conn, delegate=delegate: PairingConfig(sc=True, mitm=True, bonding=True, delegate=delegate)
        await d.power_on()
        devices.append(d)
    central, peripheral = devices
    await peripheral.start_advertising()
    conn = await central.connect(peripheral.random_address, timeout=3)
    stored = [asyncio.Event(), asyncio.Event()]
    for device, marker in zip(devices, stored, strict=True):
        device.on(device.EVENT_KEY_STORE_UPDATE, marker.set)
    try:
        await conn.pair()
    except ProtocolError as e:
        if not wrong or e.error_code != 4:  # SMP Confirm Value Failed
            raise
    else:
        if not wrong:
            await asyncio.gather(*(marker.wait() for marker in stored))
        if wrong or not conn.sc:
            raise RuntimeError('unexpected pairing result')
    if actions != ['display', 'enter']:
        raise RuntimeError('passkey method not exercised')
    for d in devices:
        records = await d.keystore.get_all()
        if wrong:
            if records:
                raise RuntimeError('rejected pairing stored a bond')
        elif len(records) != 1 or not records[0][1].ltk or not records[0][1].ltk.authenticated:
            raise RuntimeError('missing authenticated SC bond')
    await conn.disconnect()
    print('wrong passkey: rejected, both stores empty' if wrong else 'correct passkey: SC completed, both stores marked authenticated')


async def main():
    for wrong in (False, True):
        await asyncio.wait_for(trial(wrong), 12)


if __name__ == '__main__':
    logging.disable(logging.CRITICAL)  # Never log the passkey or stack packet dumps.
    asyncio.run(main())
