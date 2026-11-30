import base64
import runpy
m=runpy.run_path("data/wifi-settings")
ssid=base64.b64encode("Test Wi-Fi\tSSID".encode()).decode()
s,n=m["parse"]("station\t/net/connman/iwd/0/1\td2xhbjA=\tconnected\nnetwork\t/net/connman/iwd/0/1/aa_psk\t/net/connman/iwd/0/1\t"+ssid+"\tpsk\t1\t1\n")
assert s["/net/connman/iwd/0/1"]==("wlan0","connected")
assert n[0][2:]==("Test Wi-Fi\tSSID","psk",True,True)
print("Wi-Fi station and SSID framing: OK")
