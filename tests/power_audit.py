"""Read-only power bring-up inventory of the real C860 kernel. No device access."""
import hashlib
import json
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def main():
    kernel = ROOT / "build/kernels/netbsd-ZAURUS_C860"
    nm = ROOT / "build/tools/bin/arm--netbsdelf-eabi-nm"
    symbols = subprocess.check_output([nm, kernel], text=True)
    names = {line.split()[-1] for line in symbols.splitlines() if line.strip()}
    groups = {
        "power": ("pmf_system_suspend", "pmf_system_resume", "zapm_set_powstate",
                  "xscale_cpu_sleep"),
        "display": ("w100_suspend", "w100_resume", "w100lcd_suspend", "w100lcd_resume"),
        "input": ("zkbd_resume", "ztp_suspend", "ztp_resume"),
        "storage": ("wd_suspend", "wd_resume", "wdc_pcmcia_suspend", "wdc_pcmcia_resume"),
        "audio": ("zaudio_suspend", "zaudio_resume"),
    }
    report = {
        "kernel": kernel.name,
        "sha256": hashlib.sha256(kernel.read_bytes()).hexdigest(),
        "symbols": {group: {name: name in names for name in wanted}
                    for group, wanted in groups.items()},
        "other_candidates": sorted(n for n in names if any(
            word in n.lower() for word in ("cpufreq", "hibernate", "pxa2x0_sleep"))),
        "interpretation": "Inventory only. Symbols may be stubs or use different names.",
        "hardware_tests": ["suspend/resume", "clock transition", "cold hibernate restore"],
        "hardware_tests_run": False,
    }
    output = ROOT / "build/c860-power-audit.json"
    output.write_text(json.dumps(report, indent=2) + "\n")
    print(output)
    print(report["sha256"])


if __name__ == "__main__":
    main()
