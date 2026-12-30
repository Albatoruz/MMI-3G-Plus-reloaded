"""Build the standalone Audi handset channel test with a RAM-only menu."""
import sys
import zipfile
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
from make_card import autorun, cksum, script
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "carplay/tester"))
from make_fs0_menu import encode_pages

def screen(n):
    im = Image.new("RGB",(800,480),"#10161e")
    d = ImageDraw.Draw(im)
    muted = "#b5c5d5"
    def line(y, text, size, color="#f4f7fa", x=44):
        font = ImageFont.truetype("DejaVuSans.ttf",size)
        assert x+d.textlength(text,font)<766, text
        d.text((x,y),text,color,font)
    line(32,"MMI  3G PLUS     /     CARPLAY DEVELOPMENT",19,muted)
    d.rectangle((44,74,755,76),"#ff574b")
    if n in (0,1):
        line(95,"Bluetooth link test",36)
        line(157,"Connect one iPhone to Audi Bluetooth while parked.",23)
        for i,s in enumerate(("Close","Test iAP2 connection")):
            y=219+i*70
            d.rectangle((44,y,755,y+60),"#b52d29" if i==n else "#243140")
            line(y+11,s,27,x=68)
        line(382,"Turn to choose    /    Press to select    /    BACK to exit",21,muted)
    else:
        title,body,detail = {
            24:("Checking Bluetooth","Reading Audi services and active connections.","Leave the phone connected and the card inserted."),
            21:("Testing the iPhone link","Waiting for a handset request, then trying both services.","The test takes up to one minute."),
            22:("iAP2 link confirmed","The phone completed link negotiation.","This test ends before CarPlay projection."),
            23:("No verified iAP2 link","Check the Bluetooth connection and bluetooth.log.","A paired phone can still lack an iAP2 connection.")
        }.get(n,("","",""))
        line(110,title,36,"#68ddb0" if n==22 else "#f4f7fa")
        line(192,body,23)
        line(242,detail,22,muted)
        line(370,"BACK returns to Audi",22,muted)
    line(430,"Free, non-commercial test build",16,muted)
    return im

def build(binaries,card):
    card.mkdir(parents=True,exist_ok=False)
    sub=card/"bt-test"
    sub.mkdir()
    sums={}
    for key,name in (("VIEW","cp-view"),("LINK","bss-link"),("PAGES","fs0-pages.bin")):
        data=encode_pages(25,screen) if key=="PAGES" else (binaries/name).read_bytes()
        if key!="PAGES":
            assert data[:6]==b"\x7fELF\x01\x01" and data[18:20]==b"*\x00"
            assert b"bss-link" in data if key=="VIEW" else b"/dev/scp_pss" in data
        (sub/name).write_bytes(data)
        sums[key]=cksum(data)
    (card/"fs0-backup.tag").write_text("Menu presence marker only. No flash copy.\n")
    (card/"run.sh").write_bytes(script("bss_card.sh",sums))
    (card/"copie_scr.sh").write_bytes(autorun(script("launcher.sh",{})))
    with zipfile.ZipFile(card.with_suffix(".zip"),"w",zipfile.ZIP_DEFLATED) as z:
        for f in sorted(card.rglob("*")):
            if f.is_file():
                z.write(f,f.relative_to(card))

if __name__=="__main__":
    build(Path(sys.argv[1]),Path(sys.argv[2]))
