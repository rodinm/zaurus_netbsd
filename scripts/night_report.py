"""Read W20 night-* checkpoints on the host, including incomplete runs."""
import argparse
from pathlib import Path
import re


def fields(line):
    return dict(re.findall(r"(\w+)=([^\s]+)", line))


def analyze(text):
    if not text.startswith("W20 Night "):
        raise ValueError("ожидается отчёт W20 Night")
    rows, notes = [], []
    current = summary = None
    previous = None
    total = actual = during = gaps = 0
    first = last = None
    start = end = None
    peak_cf = peak_io = 0
    for line in text.splitlines():
        data = fields(line)
        if line.startswith("SUMMARY "):
            summary = line
        elif line.startswith("BEGIN "):
            if current is not None:
                notes.append("Пропущен результат предыдущего интервала")
            current = line
            registers = {}
            stamp = None
        elif current is not None:
            if line.startswith("HOUR "):
                stamp = int(data["unix"])
            elif " samples=" not in line:
                if line.startswith(("CKEN=", "Cold ", "PCFR=")):
                    registers.update(data)
                continue
            else:
                status = line.split(" samples=", 1)[0]
                try:
                    samples, armed, slept, wake = (data[k] for k in ("samples","armed","slept","wake"))
                    a, b = data["ADC"].split("->")
                    p, q = data["pct"].split("->")
                    block, cf, io, retry, lost = (data[k] for k in ("block","CFms","IOms","retries","lost"))
                except (KeyError, ValueError):
                    notes.append("Неполная строка результата")
                    continue
                step = int(current.split()[1])
                request = fields(current)
                current = None
                peak_cf, peak_io = max(peak_cf, int(cf)), max(peak_io, int(io))
                if status != "PASS" or block != "0" or retry != "0" or lost != "0" or wake != "80000000":
                    notes.append(f"Шаг {step}  {status}  wake={wake} block={block} retries={retry} lost={lost}")
                if samples != "1" or wake != "80000000" or status not in ("PASS", "LOW BATTERY"):
                    continue
                for key in ("CKEN", "SCLK", "CPR", "GRAPH"):
                    parts = registers.get(key, "").split("/")
                    if len(parts) < 2 or parts[0] != parts[-1]:
                        notes.append(f"Шаг {step}  проверьте {key}")
                if registers.get("step") != "5" or registers.get("errors") != "0":
                    notes.append(f"Шаг {step}  проверьте восстановление VRAM")
                if step == 0:
                    continue
                a, b, p, q, armed, slept = map(int, (a,b,p,q,armed,slept))
                if not (0 < a < 255 and 0 < b < 255 and 0 < armed <= slept <= armed + 5):
                    notes.append(f"Шаг {step}  некорректный замер")
                    continue
                if total != int(request["measured"]):
                    raise ValueError("разрыв в последовательности замеров")
                if first is None:
                    first = a,p
                    start = int(request["unix"])
                gap = previous - a if previous is not None else 0
                previous, last = b, (b,q)
                total += armed
                actual += slept
                during += a-b
                gaps += gap
                end = stamp
                cap = " *" if armed < int(request["target"]) else ""
                rows.append(f"{total//60:5} {slept:6}   {a:3} → {b:3}   {p:3} → {q:3}  {a-b:+4}  {gap:+4}{cap}")
    if current is not None:
        notes.append("Нет результата после " + current)
    if not summary or not {"actual","measured","pct"} <= fields(summary).keys():
        notes.append("Нет полного итога, показаны сохранённые интервалы")
    elif fields(summary).get("measured") != str(total) or fields(summary).get("actual") != str(actual):
        notes.append("Длительность расходится с итогом Power Lab")
    out = [summary or "Незавершённая серия", "  Мин  Сон,с      АЦП          %      Сон  Пауза", *rows]
    if first:
        out += [f"Сон {actual} с. Индикатор {first[1]}% → {last[1]}%. Падение АЦП {first[0]-last[0]}",
                f"Изменение АЦП по интервалам сна {during:+}, между ними {gaps:+}. Плюс означает снижение.",
                "* Интервал сокращён ядром. Первые 10 секунд проверки исключены."]
        if end is not None and end >= start + actual:
            out.append(f"Время вне сна по меткам отчёта около {end-start-actual} с")
    out.append(f"Максимум по CF — инициализация {peak_cf} мс, проверка ввода-вывода {peak_io} мс")
    return "\n".join(out + notes)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("logs", nargs="+", type=Path)
    args = parser.parse_args()
    for path in args.logs:
        print(path)
        try:
            print(analyze(path.read_text(errors="replace")))
        except (ValueError, KeyError, IndexError, OSError) as exc:
            parser.error(f"{path} — {exc}")
