from pathlib import Path
import tempfile
from scripts.w25_compare import samples

with tempfile.TemporaryDirectory() as d:
    path=Path(d)/"test.log"
    header="W25 SD-only Deep RAM"
    row="PASS SD target=600 slept=600 ADC=206->204 wake=80000000 PCFR=7 block=0 errno=0\n"
    complete=header+"\n"+row*2+"SUMMARY PASS 3/3\n"
    path.write_text(complete)
    assert samples(path,"SD",header,2)==[(206,204)]*2
    for text in (complete+header+"\n",complete.replace("PCFR=7","PCFR=1"),
                 complete.replace(row,"",1),complete.replace("slept=600","slept=3")):
        path.write_text(text)
        try:
            samples(path,"SD",header,2)
        except ValueError:
            continue
        raise AssertionError("invalid report accepted")
