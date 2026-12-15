"""Pack local XYZ folders into raster MBTiles or rebuild the bundled world atlas."""
import argparse
import io
import json
import math
from pathlib import Path
import sqlite3


def world(source):
    from PIL import Image, ImageDraw, ImageFont
    features = json.loads(source.read_text(encoding="utf8"))["features"]
    for z in range(1, 5):
        size = 256 << z
        def project(lon, lat):
            r = math.radians(min(85.051129, max(-85.051129, lat)))
            return round((lon+180)*size/360), round((1-math.asinh(math.tan(r))/math.pi)*size/2)

        im = Image.new("RGB", (size, size), "#a6d3e3")
        draw = ImageDraw.Draw(im)
        labels = []
        for f in features:
            g, props = f["geometry"], f["properties"]
            polygons = g["coordinates"] if g["type"] == "MultiPolygon" else [g["coordinates"]]
            for poly in polygons:
                for k, ring in enumerate(poly):
                    draw.polygon([project(x,y) for x,y in ring], fill="#e8e6cd" if not k else "#a6d3e3",
                                 outline="#8ba392")
            if props["LABELRANK"] <= z+1:
                labels.append((props["LABELRANK"], props["NAME"], project(props["LABEL_X"], props["LABEL_Y"])))
        boxes = []
        font = ImageFont.load_default()
        for _, name, (x,y) in sorted(labels):
            name = name.encode("ascii","replace").decode()
            w = int(draw.textlength(name,font=font))//2+3
            if any(abs(x-u)<w+v and abs(y-r)<14 for u,r,v in boxes):
                continue
            boxes.append((x,y,w))
            draw.text((x-w+3,y-5),name,fill="#273f43",font=font,stroke_width=1,stroke_fill="#f7f8ed")
        for x in range(1<<z):
            for y in range(1<<z):
                data = io.BytesIO()
                im.crop((x*256,y*256,x*256+256,y*256+256)).save(data,"PNG")
                yield z,x,y,data.getvalue()


def xyz(source):
    for p in sorted(source.glob("*/*/*")):
        if p.suffix.lower() not in (".jpg",".jpeg",".png") or p.name.startswith("."):
            continue
        z,x,y = int(p.parent.parent.name),int(p.parent.name),int(p.stem)
        if not 0<=z<=20 or not 0<=x<1<<z or not 0<=y<1<<z:
            raise ValueError(p)
        data = p.read_bytes()
        if not data.startswith((b"\x89PNG\r\n\x1a\n", b"\xff\xd8")) or len(data)>1048576:
            raise ValueError(p)
        yield z,x,y,data


def pack(source,output,atlas=False):
    output.touch(exist_ok=False)
    try:
        db=sqlite3.connect(output)
        try:
            db.executescript("""
                CREATE TABLE metadata(name TEXT PRIMARY KEY,value TEXT);
                CREATE TABLE tiles(zoom_level INTEGER,tile_column INTEGER,tile_row INTEGER,tile_data BLOB,
                PRIMARY KEY(zoom_level,tile_column,tile_row));
            """)
            bounds={}
            with db:
                for z,x,y,data in (world if atlas else xyz)(source):
                    db.execute("INSERT INTO tiles VALUES(?,?,?,?)",(z,x,(1<<z)-1-y,data))
                    a,b,c,d=bounds.get(z,(x,x,y,y))
                    bounds[z]=min(a,x),max(b,x),min(c,y),max(d,y)
                if not bounds:
                    raise ValueError("No z/x/y raster tiles")
                z=min(bounds)
                a,b,c,d=bounds[z]
                lon=(a+b+1)*180/(1<<z)-180
                lat=math.degrees(math.atan(math.sinh(math.pi*(1-(c+d+1)/(1<<z)))))
                meta=dict(name=output.stem,scheme="tms",minzoom=str(z),maxzoom=str(max(bounds)),
                          center="20,35,2" if atlas else f"{lon},{lat},{z}",
                          format="png" if data.startswith(b"\x89PNG") else "jpg")
                if atlas:
                    meta["attribution"]="Natural Earth 1:110m, 5.1.2"
                db.executemany("INSERT INTO metadata VALUES(?,?)",meta.items())
        finally:
            db.close()
    except BaseException:
        output.unlink()
        raise


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source",type=Path)
    parser.add_argument("output",type=Path)
    parser.add_argument("--world",action="store_true",help="Natural Earth 110m countries GeoJSON input (Pillow)")
    args=parser.parse_args()
    pack(args.source,args.output,args.world)
