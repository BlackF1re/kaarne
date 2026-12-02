import runpy
import tempfile
from pathlib import Path
m=runpy.run_path("data/system-settings")
with tempfile.TemporaryDirectory() as root:
    for i,available in enumerate(("performance powersave","performance schedutil")):
        p=Path(root)/f"devices/system/cpu/cpufreq/policy{i}"
        p.mkdir(parents=True)
        (p/"scaling_available_governors").write_text(available)
        (p/"scaling_governor").write_text("performance")
    assert m["governors"](root)==(["performance"],["performance","performance"])
assert m["local_time"]("2026-11-30","12:30:00")=="2026-11-30 12:30:00"
for date in ("2026-02-30","2026-1-1"):
    try: m["local_time"](date,"12:30:00")
    except ValueError: pass
    else: raise AssertionError("Invalid date accepted")
data={"blockdevices":[{"path":"/dev/sda","type":"disk","rm":False,"children":[{"path":"/dev/sda1","type":"part","fstype":"ext4","mountpoints":["/"]}]},{"path":"/dev/sdb","type":"disk","rm":True,"children":[{"path":"/dev/sdb1","type":"part","fstype":"vfat","mountpoints":[None],"size":"8G"},{"path":"/dev/sdb2","type":"part","fstype":"ext4","mountpoints":["/usr"]}]}]}
assert m["removable_devices"](data)==[("/dev/sdb1","","8G",[])]
print("System settings: common governors, valid dates and removable-only storage OK")

for warning,critical in ((5,7),(31,3),(10,1),(10,11)):
    try: m["battery_thresholds"](warning,critical)
    except ValueError: pass
    else: raise AssertionError("Invalid battery thresholds accepted")
assert m["battery_thresholds"](10,3)==("10","3")
assert "auto" in m["DPI_VALUES"] and "144" in m["DPI_VALUES"] and "320" in m["DPI_VALUES"]

assert m["power_key_policy"]("lock","light",350)=="lock light 350"
for args in (("invalid","light",350),("sleep","light",751)):
    try:m["power_key_policy"](*args)
    except ValueError:pass
    else:raise AssertionError("Invalid power key preference")

assert "touch-toggle" in m["BUTTON_ACTIONS"] and "touch-toggle" in m["POWER_ACTIONS"]
assert m["power_key_policy"]("touch-toggle","none",350)=="touch-toggle none 350"


# A provider exposes only its declared operations; unrelated standard actions
# continue through the existing Linux fallback.
import os
from unittest.mock import patch
with tempfile.TemporaryDirectory() as root:
    path=Path(root)/"catalog.tsv"
    path.write_text(
        "button\t0\tLeft\tLeft\nbutton\t1\tRight\tRight\n"
        "button\t2\tHome\tHome\nbutton\t3\tMenu\tMenu\nbutton\t4\tPower\tPower\n"
        "action\tsys-light-on\tLight on\tLight on\tsettings\n"
        "action\tsys-poweroff\tPower off\tPower off\tconfirm\n"
        "operation\tlocale\t1\t1\n",encoding="utf-8")
    with patch.dict(os.environ,{"KAARNE_PLATFORM":"/provider","KAARNE_PLATFORM_OPERATIONS":"locale ntp",
                               "KAARNE_BUTTON_CATALOG":str(path)},clear=True):
        assert m["provider_supports"]("locale") and not m["provider_supports"]("time")
        scope=m["platform"].__globals__
        with patch.dict(scope,{"run":lambda *args:args}):
            assert m["platform"]("ntp","true")==("/provider","ntp","true")
            assert m["platform"]("hostname","reader")==("hostnamectl","hostname","reader")
        keys,actions,settings=m["button_catalog"]()
        assert keys==["Left","Right","Home","Menu","Power"]
        assert set(actions)=={"sys-light-on","sys-poweroff"}
        assert settings=={"sys-light-on":"settings","sys-poweroff":"confirm"}
