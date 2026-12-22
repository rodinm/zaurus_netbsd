import unittest
from scripts.night_report import analyze

HEADER = "W20 Night auto=1\nBEGIN 1 target=3600 measured=0 unix=100\n"
SAMPLE = """CKEN=10/00/10 SCLK=01/ff/01
PCFR=07 CPR=02/02 GRAPH=00/01/00
Cold step=5 errors=0
HOUR 1 ADC=194 pct=53 unix=3703
LOW BATTERY samples=1 armed=3600 slept=3600 wake=80000000 ADC=202->194 pct=73->53 block=0 CFms=11 IOms=32 retries=0 lost=0
"""


class NightReport(unittest.TestCase):
    def test_low(self):
        report = analyze(HEADER + SAMPLE + "SUMMARY LOW BATTERY 1/8 measured=3600 actual=3600 ADC=202->194 pct=73->53")
        self.assertIn("Падение АЦП 8", report)
        self.assertIn("около 3 с", report)
        self.assertNotIn("проверьте", report)

    def test_interrupted(self):
        report = analyze(HEADER + SAMPLE.replace("LOW BATTERY", "PASS") +
                         "BEGIN 2 target=3600 measured=3600 unix=3704\nPASS samples=1 arm")
        self.assertIn("Нет результата после BEGIN 2", report)
        self.assertIn("Сон 3600 с", report)

    def test_hardware(self):
        report = analyze(HEADER + SAMPLE.replace("10/00/10", "10/00/00").replace("errors=0", "errors=1"))
        self.assertIn("проверьте CKEN", report)
        self.assertIn("VRAM", report)
