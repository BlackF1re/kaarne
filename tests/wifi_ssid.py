"""Read-only SSID lookup on a private bus, without hardware or real network services."""
import concurrent.futures
import os
import subprocess
import sys
import time
from gi.repository import Gio, GLib

helper=sys.argv[1]
os.environ["DBUS_SYSTEM_BUS_ADDRESS"]=os.environ["DBUS_SESSION_BUS_ADDRESS"]
bus=Gio.bus_get_sync(Gio.BusType.SESSION,None)
nm="org.freedesktop.NetworkManager"
iwd="net.connman.iwd"
dev="/org/freedesktop/NetworkManager/Devices/1"
ap="/org/freedesktop/NetworkManager/AccessPoint/1"
station="/net/connman/iwd/0/1"
network=station+"/test_psk"

def claim(name):
    result=bus.call_sync("org.freedesktop.DBus","/org/freedesktop/DBus","org.freedesktop.DBus","RequestName",GLib.Variant("(su)",(name,0)),None,Gio.DBusCallFlags.NONE,1000,None)
    assert result.unpack()[0]==1

def register(path,xml,method=None,prop=None):
    info=Gio.DBusNodeInfo.new_for_xml("<node>"+xml+"</node>")
    assert bus.register_object(path,info.interfaces[0],method,prop,None)

claim(nm)
claim(iwd)
def get_device(_c,_s,_p,_i,_m,params,inv):
    if params.unpack()[0]=="wlan0":inv.return_value(GLib.Variant("(o)",(dev,)))
    else:inv.return_dbus_error(nm+".UnknownDevice","Unknown device")
register("/org/freedesktop/NetworkManager",f"<interface name='{nm}'><method name='GetDeviceByIpIface'><arg type='s' direction='in'/><arg type='o' direction='out'/></method></interface>",get_device)
register(dev,f"<interface name='{nm}.Device.Wireless'><property name='ActiveAccessPoint' type='o' access='read'/></interface>",
         prop=lambda *_:GLib.Variant("o",ap))
register(ap,f"<interface name='{nm}.AccessPoint'><property name='Ssid' type='ay' access='read'/></interface>",
         prop=lambda *_:GLib.Variant("ay",list("Test NM".encode())))

def managed(_c,_s,_p,_i,_m,_params,inv):
    data={station:{iwd+".Device":{"Name":GLib.Variant("s","wlan1")},
                   iwd+".Station":{"ConnectedNetwork":GLib.Variant("o",network)}},
          network:{iwd+".Network":{"Name":GLib.Variant("s","Test iwd")}}}
    inv.return_value(GLib.Variant("(a{oa{sa{sv}}})",(data,)))
register("/","<interface name='org.freedesktop.DBus.ObjectManager'><method name='GetManagedObjects'><arg type='a{oa{sa{sv}}}' direction='out'/></method></interface>",managed)

def query(iface):
    ctx=GLib.MainContext.default()
    with concurrent.futures.ThreadPoolExecutor(max_workers=1) as pool:
        future=pool.submit(subprocess.run,[helper,"ssid",iface],capture_output=True,timeout=6)
        while not future.done():
            while ctx.pending():ctx.iteration(False)
            time.sleep(.005)
        return future.result()

for iface,expected in (("wlan0",b"Test NM"),("wlan1",b"Test iwd")):
    result=query(iface)
    assert result.returncode==0 and result.stdout==expected,(iface,result)
result=query("wlan2")
assert result.returncode!=0 and not result.stdout
print("NetworkManager and iwd read-only SSID lookup: OK")
