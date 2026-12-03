import json, sys, pathlib, re
p=pathlib.Path(sys.argv[1])
for f in sorted(p.glob("*.tsv")):
  frame=None
  for line in f.read_text().splitlines():
    a=line.split("\t");t=a[0]
    if t=="PAGE":
      frame={"n":a[1],"w":int(a[2]),"h":int(a[3]),"s":f.stem,"o":[],"t":[]}
    elif t=="END":
      # Keep each line under log size limits.
      print("FIGMAFRAME "+json.dumps({k:v for k,v in frame.items() if k not in ("o","t")},ensure_ascii=False,separators=(",",":")),flush=True)
      for i in range(0,len(frame["o"]),25):
        print("FIGMAOPS "+json.dumps(frame["o"][i:i+25],ensure_ascii=False,separators=(",",":")),flush=True)
      print("FIGMATARGETS "+json.dumps(frame["t"],ensure_ascii=False,separators=(",",":")),flush=True)
      print("FIGMAEND",flush=True)
    elif frame is not None:
      if t=="RECT":frame["o"].append(["r",*map(int,a[1:])])
      elif t=="CLIPRECT":frame["o"].append(["c",*map(int,a[1:])])
      elif t=="TEXT":frame["o"].append(["t",*map(int,a[1:9]),bytes.fromhex(a[9]).decode(),bytes.fromhex(a[10]).decode()])
      elif t=="PATH":frame["o"].append(["p",int(a[1]),int(a[2]),*[list(map(int,v.split(","))) for v in a[3:]]])
      elif t=="POLY":frame["o"].append(["f",int(a[1]),*[list(map(int,v.split(","))) for v in a[2:]]])
      elif t=="MASK":frame["o"].append(["m",*map(int,a[1:5]),*a[5:]])
      elif t=="TARGET":frame["t"].append([*map(int,a[1:8]),a[8]])
      elif t=="IMAGE":frame["o"].append(["i",*map(int,a[1:5])])
