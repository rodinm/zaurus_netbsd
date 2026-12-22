"""Exercise the Sharp shell script without access to the real card or apm."""
import subprocess
import tempfile
import unittest
from pathlib import Path


class SharpReference(unittest.TestCase):
    def run_case(self, seconds, ac="0x00", pct="100%", final_ac="0x00", symlink=False, sd=False):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            cf = root / "cf" if symlink else root
            if symlink:
                cf.symlink_to(root, target_is_directory=True)
            (root/"logs").mkdir()
            (root/"mounts").write_text(f"/dev/hda1 {root.resolve() if symlink else root} vfat rw 0 0\n")
            (root/"apm").write_text(f"1.14 1.2 0x02 {ac} 0x00 0x01 {pct} -1 ?\n")
            (root/"clock").write_text("1000\n")
            script = Path("experimental/str/sharp6.sh").read_text()
            script = script.replace("/tmp", tmp).replace("proc=/proc", f"proc={tmp}")
            script = script.replace("/mnt/card" if sd else "/mnt/cf", str(cf))
            script = script.replace("umask 077", f"""umask 077
date() {{ cat {tmp}/clock; }}
sleep() {{ :; }}
sync() {{ :; }}
apm() {{
    echo {1000+seconds} >{tmp}/clock
    echo '1.14 1.2 0x02 {final_ac} 0x00 0x01 88% -1 ?' >{tmp}/apm
}}""")
            (root/"test").write_text(script)
            proc = subprocess.run(["/bin/sh",str(root/"test")],capture_output=True,text=True,timeout=8)
            log = next((root/"logs").glob("sharp6-*.log")).read_text()
            return proc.returncode, log

    def test_window(self):
        rc, log = self.run_case(21600)
        self.assertEqual(rc,0)
        self.assertIn("SUMMARY WINDOW_OK elapsed_s=21600 pct=100->88 drop_pp=12",log)
        self.assertIn(" wake apm=",log)
        self.assertIn(" settled apm=",log)

    def test_sharp_symlink(self):
        rc, log = self.run_case(21600, symlink=True)
        self.assertEqual(rc, 0)
        self.assertIn("SUMMARY WINDOW_OK", log)

    def test_sd(self):
        rc, log = self.run_case(21600, sd=True)
        self.assertEqual(rc, 0)
        self.assertIn("SUMMARY WINDOW_OK", log)

    def test_timing(self):
        for t,label in [(600,"EARLY"),(22500,"LATE"),(0,"NO_CLOCK_GAP")]:
            self.assertIn("SUMMARY "+label,self.run_case(t)[1])

    def test_power(self):
        for ac,pct in [("0x01","100%"),("0x00","50%"),("0x00","-1%")]:
            rc, log = self.run_case(21600,ac,pct)
            self.assertNotEqual(rc,0)
            self.assertNotIn(" wake ",log)
        self.assertIn("INVALID_POWER",self.run_case(21600,final_ac="0x01")[1])
