"""Compare complete W24 Deep and W25 SD runs, raw 10-minute ADC samples only."""
import sys
from pathlib import Path

def samples(path, name, header, count):
    rows=[]
    done=False
    for line in path.read_text(errors="replace").splitlines():
        if line==header:
            rows=[]
            done=False
        if line.startswith("SUMMARY "):
            done=line in (("SUMMARY PASS 5/5","SUMMARY PARTIAL 4/5") if name=="Deep" else ("SUMMARY PASS 3/3",))
        if line.startswith("PASS "+name+" "):
            cols=dict(x.split("=",1) for x in line.split()[2:])
            if cols["target"]!="600": continue
            a,b=map(int,cols["ADC"].split("->"))
            if (cols["wake"]!="80000000" or not 600<=int(cols["slept"])<=605
                    or not 195<=a<255 or not 195<=b<255 or cols["block"]!="0"
                    or cols["errno"]!="0" or cols["PCFR"]!="7"):
                raise ValueError("invalid sample: "+line)
            rows.append((a,b))
    if not done or len(rows)!=count:
        raise ValueError(f"{path}: incomplete run")
    return rows

if __name__=="__main__":
    for name,rows in [
        ("CF",samples(Path(sys.argv[1]),"Deep","W24 RAM survey",1)),
        ("SD",samples(Path(sys.argv[2]),"SD","W25 SD-only Deep RAM",2))]:
        for a,b in rows:
            print(f"{name}  {a} -> {b}   ADC drop {a-b:+d} / 10 min")
    print("Check initial charge and temperature. ADC codes are not current measurements.")
